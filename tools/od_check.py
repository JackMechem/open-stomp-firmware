#!/usr/bin/env python3
"""Measure the OD/FX types (firmware/dsp/od_fx.h) through the desktop harness (the firmware's own DSP code).

    python3 -I tools/od_check.py [--di DI.wav] [--out DIR]
    python3 -I tools/od_check.py --calibrate [--di DI.wav]   (rewrites GAIN_COMP in od_fx.h; rebuild the harness, repeat)

Signals: a synthesized plucked bass line (Karplus-Strong, E1/A1/D2 and a few higher notes, about -20 dBFS RMS,
like a DI'd bass), or a real DI recording (--di, mono or left channel); sines for distortion and aliasing; a level
sweep for the compressors. Reports per type at noon (all knobs 0.5): level vs bypass, 2nd/3rd harmonic and THD on a
110 Hz sine, spectral centroid (brightness), aliasing (energy off the harmonics of a 2.5 kHz sine at full gain), and
what each knob does to level and brightness. Compressors: output vs input level (static curve).
"""
import argparse
import os
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
HARNESS = ROOT / "firmware/harness/build/harness"
FS = 48000
TYPES = {1: ("Red Comp", ["Output", "Sensitivity"]), 2: ("RS Comp", ["Sustain", "Level"]),
         3: ("Yellow Dist", ["Output", "Distortion"]), 4: ("Boost RC", ["Gain", "Volume", "Bass", "Treble"]),
         5: ("Boost AC", ["Gain", "Volume", "Bass", "Treble"]), 6: ("Red Drive", ["Drive", "Tone", "Level"]),
         7: ("Cruncher", ["Volume", "Tone", "Gain"]), 8: ("Face Fuzz", ["Gain", "Tone", "Output"]),
         9: ("ST Drive", ["Volume", "Gain", "Filter"]), 0: ("Drive (original)", ["Gain", "Tone", "Blend"])}
LEVEL_KNOB = {1: 0, 2: 1, 3: 0, 4: 1, 5: 1, 6: 2, 7: 0, 8: 2, 9: 0}
TONE_KNOB = {6: 1, 7: 1, 8: 1, 9: 2}


def write(path, x):
    x = np.clip(x, -1, 1)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1); w.setsampwidth(4); w.setframerate(FS)
        w.writeframes((x * 2147483647).astype("<i4").tobytes())


def read(path):
    """mono (first channel) float64 from a PCM 16/24/32-bit or IEEE float 32-bit WAV"""
    b = Path(path).read_bytes()
    p, fmt, ch, bits, data = 12, 1, 1, 16, None
    while p + 8 <= len(b):
        cid, ln = b[p:p + 4], int.from_bytes(b[p + 4:p + 8], "little")
        if cid == b"fmt ":
            fmt, ch = int.from_bytes(b[p + 8:p + 10], "little"), int.from_bytes(b[p + 10:p + 12], "little")
            bits = int.from_bytes(b[p + 22:p + 24], "little")
            if fmt == 0xFFFE:
                fmt = int.from_bytes(b[p + 32:p + 34], "little")
        elif cid == b"data":
            data = b[p + 8:p + 8 + ln]
        p += 8 + ln + (ln & 1)
    if fmt == 3:
        x = np.frombuffer(data, "<f4").astype(np.float64)
    elif bits == 32:
        x = np.frombuffer(data, "<i4").astype(np.float64) / 2**31
    elif bits == 24:
        u = np.frombuffer(data, np.uint8).reshape(-1, 3).astype(np.int32)
        x = ((u[:, 0] << 8) | (u[:, 1] << 16) | (u[:, 2] << 24)).astype(np.float64) / 2**31
    else:
        x = np.frombuffer(data, "<i2").astype(np.float64) / 2**15
    return x[: len(x) // ch * ch].reshape(-1, ch)[:, 0]


def pluck(f, dur, amp, rng):
    """a plucked string, additive: harmonic n at 1/n^1.6, the notches of a pluck at 1/5 of the string, higher
    harmonics dying away faster (like a roundwound bass played with fingers)"""
    n = int(dur * FS)
    t = np.arange(n) / FS
    out = np.zeros(n)
    for k in range(1, 60):
        if k * f > 9000:
            break
        a = k ** -1.6 * abs(np.sin(np.pi * k * 0.2)) * (1 + 0.05 * rng.standard_normal())
        tau = 1.2 / (1 + 0.25 * k)
        out += a * np.exp(-t / tau) * np.sin(2 * np.pi * k * f * t + rng.uniform(0, 2 * np.pi))
    attack = np.minimum(1, t / 0.004)
    return amp * out * attack / np.max(np.abs(out))


def bass_line():
    rng = np.random.default_rng(1)
    notes = [41.2, 41.2, 55.0, 73.4, 41.2, 98.0, 110.0, 146.8, 55.0, 196.0]
    x = np.concatenate([pluck(f, 0.6, 0.45, rng) for f in notes])
    return x * 10 ** (-20 / 20) / np.sqrt(np.mean(x ** 2))


def run(inp, args):
    with tempfile.TemporaryDirectory() as t:
        out = Path(t) / "out.wav"
        r = subprocess.run([str(HARNESS), str(inp), str(out)] + [f"{k}={v}" for k, v in args.items()],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit(f"harness failed: {r.stderr or r.stdout}")
        return read(out)


def rms_db(x): return 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12)


def centroid(x):
    S = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2     # power-weighted: where the energy is
    f = np.fft.rfftfreq(len(x), 1 / FS)
    return float((S * f).sum() / S.sum())


def harmonics(y, f0):
    y = y[len(y) // 2:]
    S = np.abs(np.fft.rfft(y * np.blackman(len(y))))
    f = np.fft.rfftfreq(len(y), 1 / FS)
    h = [S[np.argmin(np.abs(f - k * f0))] for k in range(1, 11)]
    thd = np.sqrt(sum(v * v for v in h[1:])) / h[0]
    return 20 * np.log10(h[1] / h[0] + 1e-12), 20 * np.log10(h[2] / h[0] + 1e-12), 100 * thd


def aliasing(y, f0):
    """energy away from the harmonics of f0 relative to the total, dB"""
    y = y[len(y) // 2:]
    S = np.abs(np.fft.rfft(y * np.blackman(len(y)))) ** 2
    f = np.fft.rfftfreq(len(y), 1 / FS)
    near = np.zeros_like(f, dtype=bool)
    for k in range(1, int(FS / 2 / f0) + 1):
        near |= np.abs(f - k * f0) < 30
    near |= f < 20
    return 10 * np.log10(S[~near].sum() / S.sum() + 1e-20)


OD_FX = ROOT / "firmware/dsp/od_fx.h"
GAIN_KNOB = {3: 1, 6: 0, 7: 2, 8: 0, 9: 1}                # distortion types: which knob is the gain
CAL_POINTS = [0.0, 0.25, 0.5, 0.75, 1.0]


def read_table():
    import re
    src = OD_FX.read_text()
    m = re.search(r"constexpr float GAIN_COMP\[T_COUNT\]\[5\] = \{(.*?)\};", src, re.S)
    rows = re.findall(r"\{([^{}]*)\}", m.group(1))
    tab = [[float(v.strip().rstrip("f")) for v in r.split(",") if v.strip()] or [0.0] * 5 for r in rows]
    tab += [[0.0] * 5] * (10 - len(tab))
    return src, m, [r + [0.0] * (5 - len(r)) for r in tab]


def calibrate(di, base, ref_db):
    src, m, tab = read_table()
    for t, gk in GAIN_KNOB.items():
        for j, g in enumerate(CAL_POINTS):
            k = {f"k{i}": 0.5 for i in range(4)}
            k[f"k{gk}"] = g
            y = run(di, {**base, "od_type": t, **k})
            tab[t][j] -= rms_db(y) - ref_db                # what is still off, taken out
        print(f"  {TYPES[t][0]:12s} " + " ".join(f"{v:+.1f}" for v in tab[t]))
    body = "\n".join(f"    /* {TYPES[t][0] if t else 'Drive (not used)'} */ " +
                     "{" + ", ".join(f"{v:.2f}f" for v in tab[t]) + "}," for t in range(10))
    OD_FX.write_text(src[:m.start()] + "constexpr float GAIN_COMP[T_COUNT][5] = {\n" + body + "\n};" + src[m.end():])
    print(f"wrote {OD_FX}; rebuild the harness (make -C firmware/harness) and run again until the changes are small")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--di")
    ap.add_argument("--out")
    ap.add_argument("--calibrate", action="store_true")
    a = ap.parse_args()
    tmp = Path(a.out or tempfile.mkdtemp())
    tmp.mkdir(parents=True, exist_ok=True)
    di = tmp / "di.wav"
    if a.di:
        x = read(a.di)
        write(di, x)
    else:
        write(di, bass_line())
    sine = tmp / "sine110.wav"
    write(sine, 10 ** (-20 / 20) * np.sqrt(2) * np.sin(2 * np.pi * 110 * np.arange(FS) / FS))
    hi = tmp / "sine2500.wav"
    write(hi, 10 ** (-12 / 20) * np.sqrt(2) * np.sin(2 * np.pi * 2500 * np.arange(FS) / FS))
    base = {"gate": 0, "level": 1}
    ref = run(di, {**base, "bypass": 1})
    ref_db, ref_c = rms_db(ref), centroid(ref)
    print(f"input: {'DI ' + a.di if a.di else 'synthesized bass line'}, bypass {ref_db:.1f} dBFS RMS, centroid {ref_c:.0f} Hz\n")
    if a.calibrate:
        calibrate(di, base, ref_db)
        return
    print(f"{'type':18s} {'level':>7s} {'bright':>7s} {'H2':>6s} {'H3':>6s} {'THD%':>6s} {'alias':>7s}   knobs 0 -> 1 (level dB / centroid Hz)")
    for t, (name, knobs) in TYPES.items():
        k = {f"k{i}": 0.5 for i in range(4)}
        args = {**base, "od_type": t, **k} if t else {**base, "drive": 0.5, "tone": 0.5, "mix": 1}
        y = run(di, args)
        h2, h3, thd = harmonics(run(sine, args), 110)
        gk = {**args}
        gain_knob = {3: 1, 4: 0, 5: 0, 6: 0, 7: 2, 8: 0, 9: 1}.get(t)
        if gain_knob is not None:
            gk[f"k{gain_knob}"] = 1.0
        elif t == 0:
            gk["drive"] = 1.0
        al = aliasing(run(hi, gk), 2500) if t not in (1, 2) else float("nan")
        sweeps = []
        for i, kn in enumerate(knobs if t else []):
            lo = run(di, {**args, f"k{i}": 0.0}); hi_ = run(di, {**args, f"k{i}": 1.0})
            sweeps.append(f"{kn} {rms_db(lo) - ref_db:+.0f}/{rms_db(hi_) - ref_db:+.0f} dB, {centroid(lo):.0f}/{centroid(hi_):.0f} Hz")
        print(f"{name:18s} {rms_db(y) - ref_db:+6.1f}  {centroid(y):6.0f}  {h2:6.1f} {h3:6.1f} {thd:6.1f} {al:7.1f}   " + "; ".join(sweeps))
    print("\ncompressors, 1 kHz sine: input level -> output level (dB, knobs at noon)")
    levels = list(range(-50, 1, 5))
    for t in (1, 2):
        outs = []
        for L in levels:
            s = tmp / f"s{L}.wav"
            write(s, 10 ** (L / 20) * np.sqrt(2) * np.sin(2 * np.pi * 1000 * np.arange(FS // 2) / FS))
            y = run(s, {**base, "od_type": t, "k0": 0.5, "k1": 0.5})
            outs.append(rms_db(y[len(y) // 2:]))
        print(f"  {TYPES[t][0]:10s} " + " ".join(f"{L}:{o:.0f}" for L, o in zip(levels, outs)))
    print(f"\nfiles in {tmp}")


if __name__ == "__main__":
    main()
