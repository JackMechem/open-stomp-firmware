#!/usr/bin/env python3
"""The SDK's PolyShift (firmware/sdk/os/pitch.h, #13) on sounds whose shifted version is known: chords and a low string
made of sine partials, and picked notes.

  clean     what isn't at the wanted pitches, in dB under the sound: well below os::Shifter's (two blind heads)
  picks     how far behind it plays 20 ms after a pick, shifting down (on its own a head falls up to 38 ms behind)
  steady    any ratio, moving or still: finite, no louder than it should be, no jump in the wave
Needs g++ (or $CXX) and numpy."""
import ctypes as ct
import os
import subprocess
import sys
import tempfile

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SR = 48000
SRC = r'''
#include <vector>
#include "os/core.h"
#include "os/math.h"
#include "os/pitch.h"
/* poly: PolyShift, else Shifter; r: a ratio per block of 32; d: PolyShift's delay after each */
extern "C" int shift(int poly, const float *x, float *y, int n, const float *r, float *d)
{
    std::vector<float> m(16384);
    os::Host h; h.mem = m.data(); h.size = (uint32_t)m.size();
    os::PolyShift p; os::Shifter s; os::Ring line;
    if (!(poly ? p.init(h, 48000.0f) : line.init(h, 2048))) return -1;
    if (poly) { p.set(r[0]); p.reset(); }
    for (int i = 0; i + 32 <= n; i += 32) {
        if (poly) { p.set(r[i / 32]); p.run(x + i, y + i, 32); d[i / 32] = p.delay(); }
        else { s.set(r[i / 32]); for (int j = 0; j < 32; j++) { line.push(x[i + j]); y[i + j] = s.tick(line); } }
    }
    return (int)h.used_floats();
}
'''
fails = 0


def check(name, ok, detail=""):
    global fails
    fails += not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail else ""))


def shifted(x, r, poly=1):
    x = np.ascontiguousarray(x[:len(x) // 32 * 32], np.float32)
    nb = len(x) // 32
    r = np.ascontiguousarray(np.broadcast_to(np.asarray(r, np.float32), nb))
    y, d = np.zeros_like(x), np.zeros(nb, np.float32)
    p = lambda a: a.ctypes.data_as(ct.c_void_p)
    used = LIB.shift(poly, p(x), p(y), len(x), p(r), p(d))
    assert used > 0
    return y, d, used


def tones(freqs, seconds=2.0):
    t = np.arange(int(seconds * SR)) / SR
    return 0.1 * sum(a * np.sin(2 * np.pi * f * t + i) for i, (f, a) in enumerate(freqs))


def stray(y, freqs):
    n = 65536
    z = np.abs(np.fft.rfft(y[SR // 2:SR // 2 + n] * np.blackman(n))) ** 2
    m = np.zeros(len(z), bool)
    for f in freqs:
        c = int(round(f * n / SR))
        m[max(0, c - 8):c + 9] = True
    return 10 * np.log10(z[~m].sum() / z.sum())


def string(f, seconds, level):
    t = np.arange(int(seconds * SR)) / SR
    y = sum(np.sin(np.pi * h / 7) / h * np.exp(-t * (0.7 + 0.35 * h * (f / 110) ** 0.5)) * np.sin(2 * np.pi * f * h * t + 1.3 * h)
            for h in range(1, int(7000 / f) + 1))
    y *= np.minimum(1, t / 0.001) * np.minimum(1, (seconds - t) / 0.01)
    return level * y / np.abs(y).max()


with tempfile.TemporaryDirectory() as tmp:
    src, lib = os.path.join(tmp, "p.cpp"), os.path.join(tmp, "p.so")
    open(src, "w").write(SRC)
    subprocess.run([os.environ.get("CXX", "g++"), "-O2", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
                    "-I" + os.path.join(ROOT, "firmware/sdk"), src, "-o", lib], check=True)
    LIB = ct.CDLL(lib)

E = 82.41
SOUNDS = {"low E": [(E * h, 1 / h) for h in range(1, 25)], "fifth": [(E, 1), (E * 1.4983, 1)],
          "chord": [(E * k * h, 1 / h) for k in (1, 1.4983, 2, 2.5198, 2.9966, 4) for h in range(1, 7)]}
# (the most stray sound allowed: 2 dB or more over what was measured on 2026-12-23. A six-note chord a semitone down is
# no cleaner than with two blind heads, which waver little at so small a shift: no comparison there)
LIMIT = {"low E": -38, "fifth": -42, "chord": -17}
for semis in (-1, -2, -5, -12, 5, 12):
    r = 2 ** (semis / 12)
    for name, fr in SOUNDS.items():
        x, want = tones(fr), [f * r for f, _ in fr]
        y, _, used = shifted(x, r)
        a, b = stray(y, want), stray(shifted(x, r, 0)[0], want)
        lv = 20 * np.log10(np.sqrt((y[SR // 2:] ** 2).mean() / (x[SR // 2:] ** 2).mean()))
        check(f"{semis:+d} semitones, {name}: clean, at its level", a < LIMIT[name] and (a < b - 4 or (semis, name) == (-1, "chord")) and abs(lv) < 1.0,
              f"stray {a:.1f} dB, two blind heads {b:.1f}; level {lv:+.2f} dB")
check("memory: 5,120 floats", used == 5120, str(used))

rng = np.random.default_rng(1)
x, at = np.zeros(SR * 8), []
for i, k in enumerate(rng.choice([1, 1.189, 1.335, 1.498, 1.782, 2, 2.67], 24)):
    s, a = string(E * k, 0.6, 0.3), int((0.3 + 0.3 * i) * SR)    # (each over the one before, still ringing)
    x[a:a + len(s)] += s
    at.append(a)
for semis in (-2, -5):
    d = shifted(x, 2 ** (semis / 12))[1]
    late = np.array([d[(a + 960) // 32] for a in at]) / 48
    check(f"{semis:+d} semitones, picks over ringing notes: heard at once", np.median(late) < 9 and (late < 10).mean() >= 0.8,
          f"20 ms after: median {np.median(late):.1f} ms, {(late < 10).mean() * 100:.0f} % under 10")

nb = len(x) // 32
for name, r in (("a pedal swept over two octaves and back", 2 ** (2 * np.sin(np.arange(nb) / 90))),
                ("random ratios", 4.0 ** rng.uniform(-1, 1, nb)), ("still at 1", np.ones(nb)), ("past its limits", np.full(nb, 9.0))):
    y = shifted(x, r)[0]
    check(f"{name}: finite, in level", np.isfinite(y).all() and np.abs(y).max() < 2.0 * np.abs(x).max(), f"peak {np.abs(y).max() / np.abs(x).max():.2f} x")
y = shifted(np.zeros(SR), 0.8)[0]
check("silence stays silent", not y.any())
print("all ok" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
