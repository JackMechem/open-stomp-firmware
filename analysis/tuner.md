# Tuner (v39)

A rewrite; nothing from the stock tuner. Code: `firmware/dsp/tuner.cpp` (detector), `firmware/ui/tuner_ui.c`
(screen), `firmware/apps/v7-ui/main.c` (footswitches, audio routing, settings). Tests: `firmware/harness/tuner_check.cpp`
(desktop, 29 cases), `tests/emu_tuner.py` (the ARM build), `tests/emu_flash.py` section 8e (footswitches, audio).

## Use

- **Both footswitches together** open it (pressed within 80 ms of each other). Any footswitch or HOME leaves.
- Knob: reference A4 430..450 Hz. Knob press: mute / unmute. Module, SYS, SAVE, G-EQ do nothing while tuning.
- Footswitch lights: left = flat, right = sharp, both = in tune (within 2 cents). Module lights off.
- Settings > Tuner: *Output while tuning* (Dry signal (DI) / Mute; key `tuner_out`), *Reference A4* (`tuner_ref`).
- USB: `tuner on|off|toggle`, `ui fsboth`; status `tuner=`, and while it is up `tun_note= tun_cents= tun_hz= tun_live=
  tun_idle=`; `tun_us=` the slowest analysis so far.

Cost of the chord: a footswitch's own job now waits until the other footswitch could still make a chord: 80 ms, or
less if the footswitch is released sooner (a quick tap fires on release). Tap tempo uses the press time, so taps
stay exact. The Name page's footswitch cursor is immediate (no chord there).

## Audio while tuning

`proc()` crossfades (12 ms) the outputs from the chain to the dry input (as it arrives, before the input trim) at the
master level (glided), or to silence with Mute; the chain's input fades out at the same time. Once fully in the tuner
the chain rests: `dsp_process` is not called (`tun_idle`), so the main loop gets nearly the whole CPU. USB Record
gets the same dry signal (or silence). On the way out the main loop calls `dsp_reset()` while the chain still rests
(every block's history and delay / reverb tails cleared, the NAM model re-primed with silence), then the crossfade
runs back: the preset comes back clean, not with echoes of what was played before the tuner.

## Detector

`tuner_feed` (interrupt, ~1.2k instructions per 32 frames): DC block (5 Hz), 4th-order Butterworth low-pass at
2 kHz, a 48 kHz ring (16384) and a 12 kHz ring (every 4th sample). `tuner_poll` (main loop) analyses every 10 ms of
audio:

1. Level of the newest 85 ms; gate at -66 dBFS. An attack (the newest 10 ms 8 dB above the loudest of the 40 ms
   before) restarts the windows 25 ms after it, so the pick transient never enters the analysis.
2. Coarse: McLeod NSDF at 12 kHz over up to 1024 samples (lags 9..480: 1333..25 Hz), the autocorrelation by FFT
   (2048 points); key maxima, the first within 0.9 of the highest; clarity >= 0.8.
3. Fine, at 48 kHz: the window (4096, or 8192 below ~47 Hz) low-passed at 1.3 x the coarse f0 (two 2nd-order
   sections, double precision), so only the fundamental is left: stiff-string partials are sharp and would pull the
   pitch sharp by several cents. The NSDF (sums in double) is maximised near the period, then near 4, 16, 64 and
   the most periods that fit; a parabola at each. The error of a period over m periods is m times smaller.
4. Tracking: median of the last 3 estimates; the shown note changes after 2 analyses beyond 0.6 semitone; cents
   smoothed over 25 ms (jumps over 8 cents snap); a reading is held (dimmed) 1.5 s after the note stops.

Measured (desktop, `tuner_check`): sines B0..D#6 within 0.054 cents; plucked bass / guitar (B0..E5, with
inharmonicity, weak-fundamental cases) within 0.4 cents, first reading 137..147 ms, no wrong notes; note changes
77..117 ms; no reading from silence or -45 dBFS noise. `logs/tone-440-m20.wav` (a real capture) reads A4 -0.01.

ARM build (`tests/emu_tuner.py`; Unicorn's M7 has no double precision, so the same code runs on its ARMv8-A model; the
pedal's FPv5-D16 has it, and the stock app runs .f64 code too): same readings; an analysis 1.4..1.8 M instructions
(~3 ms at 600 MHz) every 10 ms of audio, while the chain rests. Buffers: `.tuner` (118 KB) at 0x80200000, SDRAM,
MPU region 11 write-back.

## To check on the pedal

- The chord feels right (80 ms), and the delay before a single footswitch's job isn't noticed.
- Readings against a reference tuner, open strings; `tun_us=` (real analysis time, with cache misses).
- No click entering / leaving; the preset sounds the same after (NAM re-primed, tails gone).
