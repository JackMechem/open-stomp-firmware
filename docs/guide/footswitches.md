# Footswitch modes and lights

The two footswitches change job with the mode, which the footswitch bar at the bottom of Home shows in the middle.
The footswitches have four modes:

| Mode | Left | Right |
|---|---|---|
| **Presets** | Previous saved preset | Next saved preset |
| **Scenes** | Previous scene | Next scene |
| **Stomp** | **Stomp: left** job (default **Tap tempo**) | **Stomp: right** job (default **Delay on/off**) |
| **Looper** | Record / play / overdub | Stop / play |

Presets mode skips empty slots and wraps from the last preset to the first (**Wrap around** turns that off). Scenes
always wrap. The footswitch bar shows the mode and where each switch goes.

![Presets mode: the previous and next presets](images/mode-presets.png) ![Stomp mode: Tap tempo and Delay on/off](images/mode-stomp.png)

**Both footswitches:**

- **Tapped** (pressed together, let go before the hold time): the next mode in the cycle.
- **Held** for the hold time (0.8 s by default): the tuner opens while you still hold them.

**Settings > Footswitches** sets what tap and hold do, the hold time, which modes are in the cycle, and the Stomp
jobs ([Settings > Footswitches](settings.md#footswitches)). Looper mode is in the cycle only when **Looper** there is **Footswitch cycle** or
**Both**; by default you reach it with EQ + Mod ([Looper](tuner-looper-drums.md#looper)).

**Stomp jobs** (each side can be any one of): **Previous preset**, **Next preset**, **Gate on/off** ... **Reverb
on/off**, **Tap tempo**, **Previous scene**, **Next scene**, **Scene 1** ... **Scene 4**, **Looper: rec / play / dub**,
**Looper: stop / play**.

**After a preset: Scenes** (off by default): when on, picking a preset in Presets mode switches the footswitches to
Scenes mode, so you can go straight to the scenes of the preset you picked.

## Footswitch lights

The Tiny Stomp has no footswitch lights; this is for the Dual Stomp Lite and the Dual Stomp.

Each footswitch light can be blue, yellow, white, light blue or warm white. By default the colour shows the mode:

| Mode | Default colour |
|---|---|
| Presets | Yellow |
| Scenes | Blue |
| Stomp | White |
| Looper | Light blue (and by state, below) |

What a light means:

- Presets and Scenes: lit; it blinks off briefly when pressed.
- Stomp: lit while its block is on, lit while its scene is the current one, or flashing on the beat for **Tap tempo**.
- Looper (**Looper lights: By state**, the default): each switch is lit in the colour of what it is doing and dim in
  the colour of what a press will do (record blue, play yellow, overdub white). Left: empty dim blue, recording
  flashing blue, playing dim white, overdubbing white, stopped dim yellow. Right: playing or overdubbing yellow,
  stopped dim yellow, empty off.
- Tuner: left lit when flat (blue), right lit when sharp (yellow), both white when in tune (within 2 cents).

The mode tag in the middle of the footswitch bar sits on a box of the lights' colour. Brightness, dim unlit lights,
and the colours are in **Settings > Footswitch lights**.

The module button lights show which blocks are on. They are off in the tuner.
