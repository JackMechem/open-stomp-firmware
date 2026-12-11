# Mod, Delay and Reverb types (v34)

Not a copy of stock's lists: what is useful on bass and guitar, within the DSP budget. Code: `firmware/dsp/fx_types.h`
(public-domain designs written for this project). UI: Type row, then that type's controls (`apps/v7-ui/blocks.h`);
each type keeps its own settings; holding the knob on Type opens the list.

## Mod
| Type | Controls | How |
|---|---|---|
| Chorus | Rate, Depth, Mix | the v13 chorus (two voices, 8 ms +- 4 ms, wet high-passed) |
| Vibrato | Rate, Depth | pitch only: 5 ms +- 3 ms, 100 % wet |
| Flanger | Rate, Depth, Feedback, Mix | 0.3..5.8 ms sweep with feedback |
| Phaser | Rate, Depth, Feedback, Mix | 6 first-order allpasses swept 150 Hz..3.4 kHz (log), feedback |
| Uni-Vibe | Rate, Intensity, Mode (Chorus / Vibrato) | 4 staggered allpass stages; a lamp-cubed, lagging "photocell" sweep; slight AM |
| Tremolo | Rate, Depth, Shape | sine to square |
| Rotary | Speed (Slow / Fast), Depth, Mix | horn above 800 Hz (Doppler + AM) and drum below (AM); the horn reaches speed in about 1 s, the drum in about 4 s |
| Envelope filter | Sensitivity, Range, Resonance, Mode (Low-pass / Band-pass), Mix | an auto-wah: TPT state-variable filter swept 120 Hz..~11 kHz by the playing level |
| Detune | Detune (cents), Mix | doubler: two delay-line pitch shifters, up and down |

## Delay (up to 2 s; the line is 5.46 s in SDRAM)
| Type | Controls | How |
|---|---|---|
| Digital | Time, Feedback, Mix | the v5 delay |
| Analog | Time, Feedback (to 105 %), Mix, Tone | darkening low-pass and a soft saturator in the loop; may self-oscillate, bounded |
| Tape | Time, Feedback (to 105 %), Mix, Wow/flutter, Age | wow 0.55 Hz + flutter 6.3 Hz; Age darkens and drives the loop; time changes glide slowly (pitchy) |
| Mod | Time, Feedback, Mix, Rate, Depth | chorused repeats (+- 3 ms) |
| Reverse | Time, Feedback, Mix | two heads reading backwards, crossfaded (the time = the reversed chunk) |
Every type has **Tap note** (1/4, dotted 1/8, 1/8, 1/8 triplet, 1/16). **Tap tempo**: Settings > Footswitches > Left / Right
= Tap tempo. The beat is the average of the last three taps (0.1..2 s apart; a longer gap starts over); delay time =
beat x Tap note. The footswitch bar shows "Tap" and the BPM; the footswitch's light flashes the beat.

## Reverb
| Type | Controls | How |
|---|---|---|
| Room | Decay, Tone, Mix | the v13 Freeverb |
| Hall | Decay (0.8..8 s), Pre-delay, Tone, Mix | 4 input diffusers, 8-line FDN with Hadamard mixing, per-line damping, two modulated lines |
| Plate | Decay, Pre-delay, Tone, Mix | Dattorro (1997), scaled to 48 kHz, modulated tank allpasses |
| Spring | Decay, Tone, Mix | 10 stretched (z^-4) allpasses for the chirp into two damped, cross-fed loops; a slow wobble for the drip |
| Shimmer | Decay, Shimmer, Tone, Mix | the plate with an octave-up shifter (high-passed) in its tank; the tank output saturates gently |

## Switching and safety
- A type change fades the effect out (10 ms), switches, and fades back in. Mod: the new type first runs silently for
  25 ms to fill its line. Delay: keeps its line; what is written dips with the fade, so the change of writer comes
  back as a soft dip, not a step. Reverb: the arena (184 KB OCRAM, shared by the types) is cleared 4096 floats per
  block while faded out (cleared whole once at start-up), then the new type starts.
- While a type fades out it keeps its own knobs (the new type's would otherwise reach it: an envelope filter turned
  band-pass mid-fade).
- Off: Mod fades to dry (bit-exact); Delay and Reverb stop being fed and ring out; a silent reverb is skipped.

## Tests
- `harness/build/fx_check`: every type at mid and at every knob corner finite and below +12 dBFS; tails die at mid
  settings; mod off bit-exact; type changes within each block: worst discontinuity below -40 dB re the level; arena
  fits (45.3k of 46k floats); Chorus / Room / Digital vs the v33 engines: -38 / -116 / -82 dB (old presets sound
  the same).
- `tests/emu_dsp.py` (args `mod_type mk0..4 delay_type dk0..3 rev_type rk0..3`): ARM vs desktop -80..-110 dB for
  every type. Cost above the 48.8k-instruction baseline (32-sample block, budget 400k): Mod +1.8..4.8k, Delay
  +1.1..1.4k, Hall +13.5k (3.4 %), Shimmer +7.8k, Plate +5.5k, Spring / Room ~0. A type change costs at most one
  4096-float clear per block. One-time first block ~88k.
- `tests/emu_flash.py` (130): 154 keys, the DSP gets each type and its knobs, tap tempo (4 taps at 120 BPM, dotted
  1/8 = 375 ms), Mod > Rotary's Speed list.
- Emulator note: an IT block that ends a function (`cmp; itte; ...; bx lr`) made Unicorn skip the caller's next
  instruction (the Mod page's Type label); the label functions now index with `% N` (no condition). Hardware unaffected.
- Size: the app is 216 KB of 252 KB (the effect code ~30 KB, Mod::run the largest at 12.8 KB).
