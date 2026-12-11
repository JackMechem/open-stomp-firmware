# Scenes (v42)

Four sounds inside one preset, switched without loading anything: the values change in place, so there's no gap,
delay / reverb tails ring on, and the NAM model and IR stay loaded.

## Using them

- Footswitches (v43, `analysis/footswitches.md`): Scenes mode = previous / next scene (tap both footswitches to
  get there); in Stomp mode a side can also be **Scene 1..4** (lit while in it).
- The knob (v43): on Home, turn past the preset name to the scene boxes, press, turn to pick, press when done.
- Home shows the scenes (1 2 3 4, the current one filled) next to the preset name once the preset has scenes, one
  other than 1 is in use, or a footswitch is set to scenes. The footswitch bar shows where each switch goes.
- To add scenes to a preset that has none: on Home turn the knob left onto the 1 2 3 4 boxes, press, turn to 2,
  press (or tap both footswitches to Scenes mode and step to 2); change the sound; SAVE.
- To make one: go to scene 2 (it starts as a copy of scene 1), change what you want (blocks on / off, gain, delay
  mix, types, ...), press SAVE: it says "Saved to NN: name, scene 2". SAVE always stores all four scenes, the
  current sound as the current scene.
- Edits: an edit in scene 1 to a value no scene changes goes to all four (a preset without scenes stays one sound);
  an edit in scenes 2..4, or to a value some scene changes, is that scene's. Unsaved edits stay with their scene
  until another preset loads (switch away and back: still there; "Edited" shows).
- Not in scenes (the same in all four, they'd mean a gap): the amp model / NAM, the IR, the chain order.
- MIDI: CC 69 value 0..3 = scene 1..4 (as Helix's snapshots); program change then CC 69 at once works (the scene
  waits for the preset). MIDI out sends CC 69 on a scene change made on the pedal.
- USB: `scene 1..4|next|prev`; status `scene=` and `scene_vals=` (values stored for scenes 2..4); events
  `ev scene=N`.

## Storage

In the preset's own 4 KB record: the preset's values (scene 1) as before, then for scenes 2..4 only the values that
differ from scene 1, under the key with the scene's digit in front (`2drive`, `3delay`). Older firmware and the
Manager ignore those keys. Room: the record holds 200 values, the preset uses 156, so scenes 2..4 share 44 changed
values; past that SAVE refuses ("Not saved: the scenes change too many values") and the preset is untouched.

## Tests

emu_flash 8h (9 checks): copies, edit rules, shared IR, unsaved-edit tracking, the stored record, reload with a
pending scene, MIDI CC 69, footswitch jobs and labels, the size limit. ui_preview `s1`, `s2`.
