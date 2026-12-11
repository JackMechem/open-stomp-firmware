# Open Stomp effect SDK

A small C++ library for writing pedal effects: one struct per effect, knobs as members, building blocks for the
DSP. Header-only, no heap, no libm. The same source is meant to build into the firmware, into a loadable module
for the pedal, into a desktop tool and into the browser demo. So far it builds into the firmware's test harness and
for the pedal's processor (status below).

```cpp
#include "os/osfx.h"

struct Tremolo : os::Effect<Tremolo> {
    static constexpr os::Info info{"Tremolo", os::Kind::Mod};
    os::Knob rate{"Rate", 0.5f, 15, 5, os::Unit::Hz, os::Taper::Log};
    os::Knob depth{"Depth", 0, 1, 0.6f, os::Unit::Percent};
    os::Lfo lfo;

    void block() { lfo.block(rate, n(), fs()); }
    float sample(float x) { return x * (1 - depth * (0.5f + 0.5f * lfo.next())); }
};
OS_EFFECT(Tremolo)
```

## Writing an effect

| You write | When it runs |
|---|---|
| `void init(os::Host &h)` | Once. Take memory here (`os::Ring line; line.init(h, 2048);`), set fixed filters |
| `void knobs_changed()` | At a block's start, when a knob has moved more than 0.2 % of its range (and before the first block). Work out coefficients here |
| `void block()` | At every block's start (LFOs, per-block values) |
| `float sample(float x)` | Per sample. Or instead: |
| `void run(const float *x, float *y, int n)` | The whole block (n ≤ 64, `y` may be `x`). Use it for oversampling or hand-tuned loops |

- **Knobs.** Declare them in the order the pedal shows them, up to 8. Each has a name, range, default and unit, a
  taper, and optionally `os::Glide::None` (a time knob the effect glides itself). For a switch, give a list of
  labels instead.
  - A knob reads as a float: the value glided once per block toward where the knob is.
  - `ramp(knob)` slides from the last block's value to this one's across the samples, for gains that must not
    step.
- **Info.** The name and kind (Drive, Mod, Delay, Reverb), plus options chained on:
  - `.ring_out()`: the effect returns only its wet part. When switched off it stops being fed, and what it holds
    rings out (delays, reverbs).
  - `.warm(ms)`: after a restart, run this long silently before fading in, while the delay lines fill.
- **The host does the rest** (`os/slot.h`): On / Off fades, the restart, a tail ringing out, skipping an effect
  that is off. It does these the same way the firmware's own blocks do, folded into the effect's loop.
- **Rules.**
  - Floats only, with no `double` and no libm: use `os::` maths.
  - No heap, exceptions, RTTI or standard containers.
  - Memory beyond the struct comes from `Host::alloc`.
- **Speed.** Inside `sample()`, take ramps and other per-sample values before writing a delay line: after a write,
  the compiler re-reads the effect's members from memory.

## Building blocks

| Header | What's in it |
|---|---|
| `os/math.h` | `exp2 log2 sin cos tan pow10 sqrt`, `db_to_gain`, `lin`, `exp_map`, `table` (a curve over 0..1), pot tapers, `rc_hz(R, C)`, `note_ms(bpm, Note)`; shapers `sat soft_clip hard_clip knee_clip asym_clip`; `Noise` |
| `os/filters.h` | `LowPass1` (with `hp()` for the high part of the split), `HighPass1`, `Biquad` (low/high/band-pass, notch, all-pass, peak, shelves), `Svf`, `Allpass1`, `DcBlock` |
| `os/delay.h` | `Ring` (power of two, linear and cubic reads), `DelayLine` (fixed length with taps), `Comb`, `allpass()` |
| `os/mod.h` | `Lfo` (sine, triangle, square, saw; phase offset), `Envelope`, `Smooth` |
| `os/dynamics.h` | `Compressor` (peak follower, soft knee, make-up; `prime()` starts it at the playing level), `Gate` |
| `os/pitch.h` | `Heads` (two crossfading read heads: reverse delays), `Shifter` (pitch by a ratio: detune and small intervals; at an octave its pitch wavers, see the header) |
| `os/reverb.h` | `Fdn<N>` (feedback delay network: Hadamard mixing, damping, decay time, wobbling lines), `hadamard<N>`, `decay_gain` |
| `os/oversample.h` | `Oversample4`: 4x around a shaper, with the firmware's anti-alias filter |
| `os/slot.h` | The host's side (the firmware uses it; effects don't) |

## Status

The library covers every effect block: eight of the firmware's effects are rewritten on it in `effects/`, at least
one per block. Two checks compare them with the firmware's own code, and both are in `tests/run_all.sh`:

- **Sound** (`harness/sdk_check`): the same plucks and noise, with the knobs moved at random for 12 s.
  - Every effect but Red Drive matches the firmware's own bit for bit; Chorus and Analog Delay also when switched on
    and off through `os::Slot`.
  - Red Drive matches to -143 dB: the same maths, with a few roundings in a different order.
- **Cost on the pedal's processor** (`tests/sdk_cost.py`): built with the firmware's flags and run in the
  emulator. Instructions per 32-sample block, knobs still, including the host's side:

  | Block | Effect | Firmware's own | SDK |
  |---|---|---|---|
  | OD/FX | Red Drive | 31,668 | 30,566 (-3.5 %) |
  | OD/FX | Red Comp | 3,963 | 3,857 (-2.7 %) |
  | Mod | Chorus | 3,072 | 2,859 (-6.9 %) |
  | Mod | Phaser | 3,612 | 3,651 (+1.1 %) |
  | Mod | Detune | 5,353 | 5,542 (+3.5 %) |
  | Delay | Analog Delay | 3,471 | 3,619 (+4.3 %) |
  | Delay | Reverse Delay | 3,832 | 3,919 (+2.3 %) |
  | Reverb | Hall | 23,880 | 24,097 (+0.9 %) |

  The check fails above +5 %. Each effect compiles to 1.2 to 4.5 KB of code.

Next:
- desktop tools (`osfx run / compare / bench`), the docs page and more examples (the rest of phase 2);
- the module file and loader on the pedal (phase 3);
- the Manager (phase 4).

Licence: for now the firmware's, GPL-3.0. Whether the SDK headers get a permissive licence, so that module authors
can choose their own, is still open.
