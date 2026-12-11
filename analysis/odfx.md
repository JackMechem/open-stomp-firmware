# OD/FX block: stock-style types (v21)

Stock's Dual Stomp Lite OD/FX list (open-stomp-lib `catalog.rs`, which also has the Dual Stomp's 16): Red Comp, RS
Comp, Yellow Dist, Boost RC, Boost AC, Red Drive, Cruncher, Face Fuzz, ST Drive, with stock's knob names and order.
v21 implements all nine with its own DSP (`firmware/dsp/od_fx.h`, written from how these circuit styles behave; no
SORAN code or data), plus the original custom drive as type 0 ("Drive"), so old presets load unchanged.

## Engines
- Drive engine (Yellow Dist, Boost RC/AC, Red Drive, Cruncher, Face Fuzz, ST Drive): one-pole high-pass keeping part of
  the lows -> gain -> op-amp low-pass -> 4x oversampled waveshaper (knee per polarity, negative ceiling, bias) -> DC
  blocker -> two biquads (low-pass sweep, bass/treble shelves at 100 Hz / 3.5 kHz, or a tilt) -> fixed low-pass ->
  level; ST Drive adds a clean band below 120 Hz.
- Compressor engine (Red Comp, RS Comp): peak detector, soft knee in dB (branch-free), make-up, a gentle low-pass.
- A type change glides to the clean signal (8 ms), switches, glides back. A compressor starts from the input's running
  peak level, so it doesn't burst with make-up gain.
- Loudness: for the distortion types, a measured table (`GAIN_COMP`, `tools/od_check.py --calibrate`) makes the level
  knob at noon equal bypass at any gain setting (on a -20 dBFS RMS synthetic bass); level knobs give -15..+15 dB.

## Measurements (`tools/od_check.py`, `harness/build/od_check`, `tests/emu_dsp.py`)
- Level at noon vs bypass: distortion types 0.0 dB; compressors +0.5 / +1.3; boosts +1.4 / -0.5; the gain knob doesn't
  change loudness. Compressors: Red Comp flat above about -25 dBFS (high ratio), RS Comp softer.
- Aliasing at full gain (energy off the harmonics): <= -79 dB on 113 Hz; -72 (Cruncher) / -82 (Face Fuzz) and better on
  413 Hz; on 1013 Hz -48 (Cruncher), -53 (Fuzz), others -65..-82 (the original drive: -49 on 2.5 kHz).
- Type switching on a steady note, at noon and at full settings: no step larger than the steady sound's or the clean
  signal's. Every type at every knob corner (144 runs, silence / loud bass / full-scale square / impulses): finite,
  below 0 dBFS, silent (< -90 dBFS) after the input stops.
- ARM (Unicorn) vs desktop: -83..-117 dB for all types except the boosts (-56..-79 dB): the 100 Hz low shelf is
  rounding-sensitive in float32; the existing EQ's 100 Hz shelf shows the same (-57 dB). Inaudible.
- CPU: ~47k instructions per 32-sample block with only OD/FX on (12 % of the budget), about the original drive's.
- Emulator notes: the compressor's first soft knee (if/else if/else) ran wrong in Unicorn (conditional VFP code); the
  branch-free version matches to -117 dB. `tests/emu_dsp.py` now installs `tests/thumb_it.py` too.

## UI / presets
- `ui_block.variant`: a block's parameters may depend on a setting; OD/FX shows Type, then that type's knobs. Block
  pages scroll (6 rows visible) with a scroll bar. Each type keeps its own knob settings (`od_k[type]`).
- Preset keys: `od_type` and 26 per-type knobs (`redcomp_output` .. `stdrive_filter`); PRESET_MAX 64 -> 96. The status
  line shows only the selected type's knobs.
- Not yet heard on the pedal: the tuning (curves, filter corners, ranges) is a first pass by measurement.
