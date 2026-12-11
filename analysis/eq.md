# EQ and global EQ (v29)

The v28 EQ (bass / mid / mid Hz / treble as bars) was hard to read: a number per row doesn't show what the sound
does. v29 draws the response curve and adds two more EQ types, plus a global EQ for the outputs.

## Types (`firmware/dsp/eq_design.h`)
- **Parametric** (default): Low cut (Off, 20 Hz..1 kHz, 12 dB/oct), Bass (low shelf, +-15 dB, 40..500 Hz), Low mid /
  Mid / High mid (peaks: +-15 dB, 50 Hz..1 kHz / 150 Hz..5 kHz / 800 Hz..12 kHz, Q 0.3..6), Treble (high shelf,
  1..10 kHz), High cut (1..20 kHz, Off), Level +-12 dB. The v28 EQ is exactly this type with the low / high mid at 0 dB
  and the cuts off (same keys `eq_bass`, `eq_mid`, `eq_mid_hz`, `eq_treble`; bass 100 Hz, mid Q 0.9, treble 3 kHz),
  so old presets sound the same (checked: `harness/eq_check`, 4e-8 dB).
- **Graphic 6**: stock's bands 100, 220, 500, 1.2k, 2.5k, 6.4k Hz (+-12 dB, Q 1.2), Level.
- **Graphic 10**: 31 Hz .. 16 kHz octaves (+-12 dB, Q 1.41), Level.
- Each type keeps its own settings. Filters: RBJ "Audio EQ Cookbook" biquads (public-domain formulas), one CMSIS
  df2T cascade for the peaks and shelves, the cuts on their own.

## Presets (v31)
A Preset row after Type (and first on the Global EQ page). Turning it applies a curve at once, so you hear each one;
holding the knob opens the list. "Flat" (first in every list) is the reset. The row shows the preset the values
match, or "Custom" once edited (not pickable). Not stored: `eq_presets_poll()` (main loop) applies a moved row and
otherwise names the values. Tables in `apps/v7-ui/blocks.h`:
- Parametric: Flat, Mid scoop, Mid boost, Bright, Warm, Tight lows, Clear lows, Bass growl, Slap, Presence, Air, Lo-fi.
- Graphic 6: Flat, Mid scoop, Mid boost, Bright, Warm, Bass boost, Presence, Lo-fi.
- Graphic 10: Flat, Mid scoop, Mid boost, Bright, Warm, Bass boost, Rumble cut, Presence, Lo-fi.
- Global EQ: Flat, Rumble cut, Rumble + fizz cut, Boomy room, Bright room, Headphones, Small speaker.
Starting points by ear-free design (typical moves for each name); to be tuned by listening.

## Global EQ
Settings > Global EQ (between Audio and USB): the Parametric EQ after the output level, on the pedal's outputs only
(not the USB recording, which is taken before the level). For fitting the pedal to a room, headphones or an amp.
The **G-EQ button** (v30) opens its page from anywhere (HOME goes back), and pressed on that page switches it on /
off (with Settings > Controls > Module buttons = Switch on-off it only switches). A setting, not part of presets (USB keys `geq`, `geq_lcut`, `geq_bass`, `geq_bass_hz`, ... `geq_level`, saved 1 s
after a change). The Settings list shows its On / Off; press opens its page; HOME returns to Settings.

## The curve
- Block page with a curve (EQ, Global EQ): the header card, then a panel 20 Hz..20 kHz (log) by +-18 dB with lines at
  0 / +-6 / +-12 dB and 100 Hz / 1 kHz / 10 kHz, the area between 0 dB and the curve shaded, the curve anti-aliased,
  a dot per band; the band the selected row edits is the accent dot. Then 3 control rows (scrolling).
- Home: the EQ tile shows a small curve instead of a value (Settings > Chain tiles show: Setting).
- The curve is computed by `eqd_response`, from the same band layout and clamps the audio uses, evaluated as the
  analog prototypes at the pre-warped frequency (exact for the bilinear-transformed RBJ filters, and free of the
  float cancellation that evaluating the coefficients has for narrow low peaks: up to 1 dB). Matches a libm
  double-precision reference to 0.0002 dB.

## No clicks
- Every band glides per block (the 10 ms control rate) with each step at most 0.1 dB of gain, 2 % of a Q, an octave
  step that keeps a peak's flanks within about 0.1 dB, and 1/50 octave for a cut.
- A cut switches on by crossfading in at the edge of its range (10 Hz / 0.4995 fs) over 10 ms, then glides to its
  frequency; off is the reverse. (Switching a filter in or out directly jumps: even a 10 Hz high-pass moves a 220 Hz
  tone by 4 degrees, a 6 % step; a low-pass started from a cleared state at 0.45 fs jumps 20 %.)
- A type change takes every band to flat first, swaps the layout while it is the identity, then glides to the new
  settings (about 0.2..0.5 s with drastic settings).
- `harness/eq_check`: 60 random drastic changes (type, settings, on / off) on a steady 220 Hz tone: the worst
  discontinuity is -42 dB below the signal. Off, and on but flat: the input passes bit-exact.

## Tests and cost
- `harness/build/eq_check` (desktop): curve vs reference (0.0002 dB), settled audio vs reference (0.02 dB, sines),
  Parametric = v28 EQ, switching, bypass, NaN / huge values stay finite.
- `tests/emu_flash.py` (121): keys, the EQ Type row and its band rows, Settings > Global EQ (page, card, a value, HOME
  back), the DSP getting the type, its knobs and the global EQ (proc with dsp_process stubbed).
- `tests/emu_dsp.py` (new args `eq_type`, `eq0..15`, `geq`, `geq0..15`): ARM vs desktop -50..-57 dB with low cuts and
  shelves (float32 low-frequency biquads round differently with the M7's fused multiply-add; the v28 EQ's 100 Hz shelf
  showed the same, -57 dB), -111 dB with the EQs off. CPU: EQ + global EQ about +5.5k instructions per 32-sample
  block (1.4 % of the budget), up to +8k while gliding.
- Presets: PRESET_MAX 96 -> 200 (an image of 200 is 4040 bytes of the 4 KB sector); NKEYS 96.
- Size: the app is 177.6 KB of the 188 KB ITCM limit (was 168 KB): about 15 KB left. More effect types (Mod, Delay,
  Reverb) will need room: candidates are moving fonts or cold code out of ITCM.
