# Free chain (v58)

A preset's chain is **Fixed** (the eight blocks, each on or off, in any order: as before v58) or **Free**:

- up to 12 blocks (`DSP_CHAIN`) in any order, starting from an empty chain;
- one Gate, Amp and Cab; up to 3 OD/FX, EQ, Mod and Delay; up to 2 Reverbs.

## Instances

`dsp/os_dsp.h`: instances 0..7 are the eight blocks. 8..16 (`DSP_X0 + i`) are the extra copies:

| i | 0 1 | 2 3 | 4 5 | 6 7 | 8 |
|---|---|---|---|---|---|
| kind | OD/FX 2, 3 | EQ 2, 3 | Mod 2, 3 | Delay 2, 3 | Reverb 2 |

Each copy is `dsp_params.x[i] = {on, type, k[16]}`. The k slots follow `xslot()` in `apps/v7-ui/chain.h`: a copy
holds only its current type's controls. A delay copy's k4 is the time in ms, and k5 is the tap note. When a copy's
type changes, its knobs go to that type's defaults (the main block's defaults for that type).

The chain is `chain_n` + `chain[12]` (instance ids). `chain_n` -1 is an empty chain; 0 is the legacy `order[8]`.

## Memory

- DTCM and OCRAM are full.
- The copies' DSP state (`XMem`: drives, EQs, mods, delays, reverb, mod and reverb buffers) lives in `.tuner.dsp`
  (cached SDRAM).
- The copies' delay lines live in `.looper.dly`, so the looper lost 2 MB (152 s to 140 s).
- The UI tables (`xrows`, `ublk`, names) live in `.tuner.keys`.

## Leaving and coming back

A block that leaves the chain is not run. When it is back:

- its state is reset (`came_in`);
- its delay or reverb line is cleared one 2048-float slice per audio block while it is out;
- if it comes back before that clearing is done, the rest is cleared at once.

## Keys

- `chain_free`.
- `pos_<name>` for all 17 instances; -1 means not in the chain.
- `<name>`, `<name>_type`, `<name>_k0..k15` for drive2 drive3 eq2 eq3 mod2 mod3 delay2 delay3 rev2.

None of these are per scene: the chain is the preset's. Presets now store only values that differ from the
defaults, and a load starts from the defaults.

## Overload guard

`ovl_guard()` runs in the audio interrupt, before the switches are read.

- A block switched on (or added on) is kept off when the load just measured, plus what was switched on since, plus
  its cost, would pass 92 %.
- The main loop shows "X: kept off, the DSP would be at N %".
- The costs (`ovl_cost`) are measured on the pedal (v59h, 2026-12-09), by kind and type. The v58 estimates
  (Amp 25, OD/FX 3, Cab 6) were far too low.
- A preset change is not guarded (v59h): the preset ran when it was saved, and the sum of the per-block costs is above
  its real load (preset 1 here: the sum ~92 %, measured 84 %), so the guard would switch off blocks of a preset that
  works.
- Settings > Chain > Overload guard turns it off.

### Measured costs (v59h)

USB `prof` (a profiling counter around each instance in `dsp_process`): each instance's share of the worst block in a
second, % of the 32-sample block (667 µs at 600 MHz). One block on at a time in a 12-block free chain, the Amp off
except for its own line. Script: `tools/dsp_bench.sh`.

| Block | Type | % |
|---|---|---|
| Gate | | 0.6 |
| OD/FX | Drive, Yellow Dist, Boost RC / AC, Red Drive, Cruncher, Face Fuzz, ST Drive | 9.9 - 10.4 |
| OD/FX | Red Comp, RS Comp | 2.3 - 2.4 |
| OD/FX copy | (Drive, Yellow Dist, ST Drive) | 11.4 - 11.7 |
| Amp | any NAM model (A2-Lite) | 47.5 |
| Cab | | 20.0 |
| EQ | Parametric / 6-band / 10-band | 0.7 / 0.6 / 1.0 (copy ~1.1) |
| Mod | Chorus, Vibrato, Flanger, Phaser, Vibe, Tremolo, Rotary, Envelope, Detune | 0.9, 0.6, 0.8, 1.4, 1.7, 0.7, 1.1, 0.8, 2.0 (copies ~1.4x) |
| Delay | Digital, Analog, Tape, Mod, Reverse | 0.7, 1.6, 1.8, 0.8, 1.7 (copies ~1.1x) |
| Reverb | Room, Hall, Plate, Spring, Shimmer | 3.1, 6.4, 5.1, 2.7, 6.1 |
| Reverb copy | (arena in SDRAM) | 6.5, 9.7, 11.6, 3.5, 12.6 |
| Everything else | (input, level, limiter, global EQ off) | ~1.7 |

During a preset change a new Mod costs ~7 % for its first 25 ms (it fills its line), and a Cab ~16 % while its IR
starts. Off blocks cost nothing (OD/FX since v59f; Gate, EQ and a delay whose repeats have died away since v59h).
- Overload relief (`audio.c`'s overload) now also switches copies off: within a kind, the last copy first.

## UI

- **Home:** with fewer tiles, each tile shows more:
  - up to 4: 2x2, with a name and two lines;
  - up to 6: 3x2;
  - up to 8: 4x2;
  - more: 4x3, with the name on the block's colour.
- **Add tile:** "+ Add" opens a list of the eight kinds, e.g. "Delay (2 of 3)" or "Amp (in the chain)".
- **Removing:** a block page's last row is "Remove from chain".
- **Module buttons:** a module button opens the first instance of its kind in chain order, and the next one on each
  press after that.
- **Preset page (v59):** the gear right of the preset name on Home opens it: Chain (Fixed / Free), Clear the chain,
  Save / rename. Settings > Chain keeps only Overload guard.
- **Order lines (v59):** an arrow across each gap between tiles, and at a row's end a line down, back and into the
  next row.

## USB

`chain` replies `chain fixed|free a,b,...`. The other commands:

- `chain free` and `chain fixed` convert the chain.
- `chain clear` empties a free chain.
- `chain a,b,...` sets the order. A free chain takes any subset, up to 12.
