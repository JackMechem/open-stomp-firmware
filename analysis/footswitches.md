# Footswitch modes (v43)

Two footswitches, three modes; both together switch between them, a longer hold opens the tuner.

| Mode | Left | Right |
|---|---|---|
| Presets | previous preset | next preset |
| Scenes | previous scene | next scene (both wrap) |
| Stomp | Settings > Footswitches > Stomp: left | Stomp: right (any job: a block on / off, tap tempo, presets, scenes) |

- **Both tapped** (pressed within 80 ms, one let go before the hold time): the next mode in the cycle. Home's
  footswitch bar shows the mode (PRESETS / SCENES / STOMP) between the two jobs; no message (v43b: it covered the bar).
- **Both held** (Settings: 0.5 / 0.8 / 1.2 s, default 0.8): the tuner opens while still held; letting go leaves it
  open; any press closes it.
- **Single presses** act as before: after 80 ms (or on release), so there is no added lag.

Settings > Footswitches:

| Row | Default | Key |
|---|---|---|
| Mode | Presets (remembered) | `fs_mode` 0 / 1 / 2 |
| Tap both | Next mode (or Tuner, Nothing) | `fs_both_tap` 0 / 1 / 2 |
| Hold both | Tuner (or Next mode, Nothing; Nothing makes a tap act at once: Tap Tuner + Hold Nothing = v39..v42) | `fs_both_hold` 0 / 1 / 2 |
| Hold time | 0.8 s (0.5 / 1.2) | `fs_hold_time` 0 / 1 / 2 |
| Cycle: Presets / Scenes / Stomp | all on | `fs_cyc_presets` `fs_cyc_scenes` `fs_cyc_stomp` |
| After a preset: Scenes | off: on, a preset picked in Presets mode switches to Scenes | `fs_to_scenes` |
| Looper (v46b) | EQ + Mod buttons / Footswitch cycle (v45) / Both | `loop_via` |
| Stomp: left / right | Tap tempo / Delay on/off (fresh settings; saved ones keep theirs) | `fs_left` `fs_right` (names kept for the Manager) |

Every preset has its four scenes (they start as copies of scene 1), so Scenes mode is never skipped (v43b dropped
"Skip Scenes if none": it left no way to reach scenes on a preset without any).

v45 adds a fourth mode, **Looper** (`fs_mode` 3; `analysis/looper.md`).

USB: `ui fsboth` = Tap both, `ui fshold` = Hold both (v43c: split in two settings; the old one-row label overlapped); status `fs_mode=`.

A preset or scene change from the footswitches (or MIDI) doesn't put a message over Home's bar: the preset name and
the scene boxes show it (v43c). On other pages it still shows briefly.

## Also in v43

- **Scenes with the knob:** on Home, the scene boxes are a stop for the edit knob between the preset name and the
  chain: press, turn = scene (1..4, switched as you turn), press or HOME = done. Settings > Display > Scenes on Home:
  *Always* (default, v43b: so a preset without scenes can get some) / *When the preset has them*. Key `show_scenes`.
- **List settings** (Settings > Controls): *Press opens the list* (default): a press on a list row (amp / IR model
  and variant, types, EQ presets, Settings lists ...) opens it as a list, a hold edits it in place; *Hold opens the
  list*: as before v43. Key `list_hold`.

Tests: emu_flash 8i (7 checks): jobs per mode, tap cycling with skip, hold timing (0.79 / 0.8 / 0.5 s), USB
gestures, jump to Scenes, the Home tag and the scene stop, press-opens-list. ui_preview `t1`..`t4`.

## Light colours (v56b, tested on the pedal 2026-12-09)

Each footswitch light is a two-colour LED; stock's light table (image 0x2EFF4, `FUN_0000ba28`) drives both channels and
keeps a value 0..3 per side (off, A, B, both: per preset in its mode 8, bytes 0x19 / 0x1a; also tempo / tuner states).

| | Left | Right | Colour |
|---|---|---|---|
| Channel A | GPIO2_7 (entry 12) | GPIO2_9 (entry 10) | **blue** |
| Channel B | GPIO2_4 (entry 13) | GPIO2_11 (entry 11) | **yellow** (the only one used up to v56) |
| A + B | | | **white** |

All active-high, already GPIO outputs (IOMUX ALT5) after the boot program: `fslight` reported `gpio2_4=mux5,out,high
gpio2_7=mux5,out,low gpio2_9=mux5,out,low gpio2_11=mux5,out,high`. On / off only (no PWM in stock); fast switching in
the audio interrupt (0.67 ms) could make in-between shades. USB test: `fslight <l> <r>` (0..3) for 20 s, `fslight off`.

v56c (tested): the two LEDs switched for d of every 8 audio ticks (0.67 ms: 187 Hz) mix and dim with no visible
flicker: blue 8 + yellow 2 = light blue, yellow 8 + blue 2 = slightly yellow (warm white), both at 2/8 = clearly
dimmer. The two other stock light-table entries: 8 = GPIO2_3 (a GPIO output, but driving it lit nothing visible), 9 =
GPIO3_25 (not GPIO on this board: IOMUX ALT0). So blue, yellow and their mixes are all the colours there are. v57
uses this (lights.h).
