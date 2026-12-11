#!/usr/bin/env python3
"""Convert a cabinet IR (.wav) into the Open Stomp firmware's IR format (dsp/ir_conv.h).

    ir2os.py IR.wav -o OUT.osir [--name "Display Name"]

Reads any WAV a cab IR comes as: 16/24/32-bit PCM, 32/64-bit float, mono or stereo (left channel),
any sample rate (resampled to 48 kHz with a windowed-sinc filter). Trims to IR_MAX samples (85 ms) with
a short fade, and level-matches it: the average power gain over 60 Hz..6 kHz (log-spaced) is set to
0 dB, so switching the cab on keeps roughly the same loudness. Pure Python, no dependencies.
"""
import argparse
import cmath
import math
import struct
from pathlib import Path

IR_MAX = 4096
FS = 48000
FADE = 240                      # 5 ms fade-out at the trim point


def read_wav(data: bytes):
    """(samples of the first channel as floats, sample rate). Raises ValueError."""
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("not a WAV file")
    pos, fmt, raw = 12, None, None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack_from("<I", data, pos + 4)[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            fmt = body
        elif cid == b"data":
            raw = body
        pos += 8 + size + (size & 1)
    if fmt is None or raw is None:
        raise ValueError("WAV without fmt/data")
    tag, ch, sr, _, align, bits = struct.unpack_from("<HHIIHH", fmt)
    if tag == 0xFFFE and len(fmt) >= 26:                 # WAVE_FORMAT_EXTENSIBLE: real tag in the GUID
        tag = struct.unpack_from("<H", fmt, 24)[0]
    if ch < 1 or align < ch * (bits // 8):
        raise ValueError("bad WAV header")
    n = len(raw) // align
    w = bits // 8
    out = []
    for i in range(n):
        b = raw[i * align:i * align + w]
        if tag == 1 and bits == 16:
            v = struct.unpack("<h", b)[0] / 32768.0
        elif tag == 1 and bits == 24:
            v = int.from_bytes(b, "little", signed=True) / 8388608.0
        elif tag == 1 and bits == 32:
            v = struct.unpack("<i", b)[0] / 2147483648.0
        elif tag == 1 and bits == 8:
            v = (b[0] - 128) / 128.0
        elif tag == 3 and bits == 32:
            v = struct.unpack("<f", b)[0]
        elif tag == 3 and bits == 64:
            v = struct.unpack("<d", b)[0]
        else:
            raise ValueError(f"unsupported WAV format (tag {tag}, {bits} bit)")
        out.append(v)
    if not out:
        raise ValueError("empty WAV")
    return out, sr


def resample(x, sr_in, sr_out=FS, half_taps=32):
    """Windowed-sinc (Blackman) resampling; low-passes at the lower Nyquist."""
    if sr_in == sr_out:
        return list(x)
    ratio = sr_out / sr_in
    cutoff = min(1.0, ratio)                             # relative to the input Nyquist
    n_out = min(int(math.ceil(len(x) * ratio)), IR_MAX + 1)   # only what can be kept
    y = []
    width = half_taps / cutoff
    for j in range(n_out):
        t = j / ratio
        c = int(math.floor(t))
        acc = 0.0
        for k in range(c - int(width) + 1, c + int(width) + 1):
            if 0 <= k < len(x):
                d = t - k
                if abs(d) >= width:
                    continue
                s = cutoff * (math.sin(math.pi * cutoff * d) / (math.pi * cutoff * d) if d else 1.0)
                win = 0.42 + 0.5 * math.cos(math.pi * d / width) + 0.08 * math.cos(2 * math.pi * d / width)
                acc += x[k] * s * win
        y.append(acc)
    return y


def band_gain_db(h, lo=60.0, hi=6000.0, points=96):
    """Average power gain (dB) of h over log-spaced frequencies lo..hi."""
    total = 0.0
    for i in range(points):
        f = lo * (hi / lo) ** (i / (points - 1))
        w = -2j * math.pi * f / FS
        z = sum(v * cmath.exp(w * k) for k, v in enumerate(h))
        total += abs(z) ** 2
    return 10 * math.log10(total / points + 1e-30)


def convert(data: bytes):
    """(blob, info) for a WAV file's bytes."""
    x, sr = read_wav(data)
    h = resample(x, sr)
    info = {"sr_in": sr, "len_in": len(h)}
    peak = max((abs(v) for v in h), default=0.0)           # leading silence only delays the sound: start 2 samples
    on = next((i for i, v in enumerate(h) if abs(v) >= peak * 0.01), 0)   # before the first within 40 dB of the peak
    skip = max(0, on - 2)                                   # (the firmware does the same at load, v38)
    h = h[skip:]
    info["skip"] = skip
    if len(h) > IR_MAX:
        h = h[:IR_MAX]
        for i in range(FADE):
            h[IR_MAX - FADE + i] *= 0.5 * (1 + math.cos(math.pi * (i + 1) / FADE))
    while len(h) > 1 and h[-1] == 0.0:                   # trailing silence costs DSP for nothing
        h.pop()
    g = band_gain_db(h)
    if g < -120:
        raise ValueError("IR is silent")
    k = 10 ** (-g / 20)
    h = [v * k for v in h]
    info.update(len=len(h), gain_db=-g, ms=len(h) / FS * 1000)
    blob = b"OSIR" + struct.pack("<IIf", 1, len(h), float(FS)) + struct.pack(f"<{len(h)}f", *h)
    return blob, info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ir")
    ap.add_argument("-o", required=True)
    a = ap.parse_args()
    blob, info = convert(Path(a.ir).read_bytes())
    Path(a.o).write_bytes(blob)
    print(f"{Path(a.ir).name}: {info['sr_in']} Hz -> 48 kHz, {info['len']} samples ({info['ms']:.0f} ms), "
          f"level {info['gain_db']:+.1f} dB, {info['skip']} samples of leading silence dropped "
          f"({info['skip'] / FS * 1000:.2f} ms) -> {a.o}")


if __name__ == "__main__":
    main()
