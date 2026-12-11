# Looper (v45)

One mono loop, up to **151 s**, with one level of undo / redo. Code: `firmware/dsp/looper.[ch]` (desktop check
`harness/looper_check.c`, 19 checks), wired in `apps/v7-ui/main.c` (`proc`, `loop_do`, `fs_action`, `fs_input`).

## Footswitches

Looper mode: press the **EQ and Mod module buttons together** (v46; again: back to the mode the footswitches were in).
Either button alone waits up to 80 ms for the other (or acts when let go), then does its own job. Settings >
Footswitches > Looper (v46b, `loop_via`): **EQ + Mod buttons** (default) / **Footswitch cycle** (tap both footswitches,
as v45; EQ and Mod then don't wait) / **Both**. In Stomp mode a side can also be
"Looper: rec / play / dub" or "Looper: stop / play". (The Tiny Stomp has other buttons: later.)

| | Left (rec / play / dub) | Right (stop / play) |
|---|---|---|
| Empty | Record | - |
| Recording | Play (or Overdub: Settings > Looper > After recording) | Stop (the loop is kept) |
| Playing | Overdub | Stop |
| Overdubbing | Play (the overdub is kept) | Stop (kept) |
| Stopped | Play from the top | Play from the top |
| **Held** (Hold time: 0.8 s) | **Undo / redo** the last overdub (a press that began an overdub: that one is dropped first; while recording: the recording is dropped) | **Clear** |

Lights: left flashes while recording, is on while overdubbing; right is on while the loop plays. The bar shows what
each press does, the state in the middle (REC and the seconds / PLAY / DUB / STOPPED) and a line under it for where
the loop is. Undo / redo / clear show a short message.

MIDI: CC 60 = left, 61 = right, 62 = undo, 63 = clear (value 64..127). USB: `loop a|b|undo|clear`; status `loop=`
`loop_len_ms=` `loop_pos_ms=` `loop_undo=` (bit 0 undo, 1 redo, 2.. the layer state).

## Settings > Looper

| Row | Default | Key |
|---|---|---|
| Position | After the effects: records what you hear (without the master level, so the loop follows the knob), plays after the chain; Before the effects: records the input, plays into the chain (the loop goes through the current preset) | `loop_pos` |
| After recording | Play / Overdub | `loop_after` |
| Loop level | 0 dB (-12..+6) | `loop_level` |

## How it works

- Memory: two 13.9 MB int16 buffers in the SDRAM (`.looper` at 0x80400000, MPU regions 12..14 write-back) plus a
  128 KB backup. int16 = -96 dB noise floor; overdubs saturate at full scale.
- The loop plays from buffer `cur`. An overdub writes `cur + input` into the other buffer from where it began; after
  one lap the buffers swap and later laps add in place. So one overdub (press to press) is one layer, however long,
  and the other buffer keeps the loop as it was: undo / redo swap back and forth.
- Stopping an overdub within its first lap: the layer finishes its lap without input (copying), so it is heard from
  where it began; stopped, the main loop copies the rest (`looper_poll`).
- A press that starts an overdub and is then held (undo) has written over the undo copy: the first 1.37 s it writes
  over are kept (`bk`) and put back when it is dropped, so the undo still works.
- Commands run in the main loop with interrupts off (a few fields, the 64-sample fade at a recording's end); the DSP
  interrupt does the per-sample work. Gains ramp over a block: no clicks at starts / stops / clear; a recording fades
  in over a block and out over 64 samples, so the loop point doesn't click.
- The tuner: after the effects the loop keeps playing; before them it is silent while the chain rests (its time runs on).
- Not in the USB recording when after the effects (the recording taps the chain before the master level).

## Not done (ideas)

Stereo, more undo levels, half speed / reverse, a fixed length from the tap tempo, quantised start / stop, MIDI clock
sync, the loop saved to flash.
