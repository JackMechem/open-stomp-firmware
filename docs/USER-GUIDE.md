# Open Stomp user guide

Open Stomp is custom firmware for the SORAN Dual Stomp Lite, Dual Stomp and Tiny Stomp (the Tiny Stomp's knob-only
controls: [`OTHER-PEDALS.md`](OTHER-PEDALS.md)). This guide is for playing the pedal once the
firmware is on it: the controls, the screens, and every feature. Names in **bold** are what the screen shows.

When the pedal starts, it shows **Open Stomp** and the firmware build, then loads your last preset.

## Contents

1. [The controls](#1-the-controls)
2. [The Home screen](#2-the-home-screen)
3. [Presets and scenes](#3-presets-and-scenes)
4. [Footswitch modes and lights](#4-footswitch-modes-and-lights)
5. [The blocks](#5-the-blocks)
6. [Tuner, Looper and Drums](#6-tuner-looper-and-drums)
7. [MIDI, Bluetooth and USB audio](#7-midi-bluetooth-and-usb-audio)
8. [Settings](#8-settings)
9. [DSP load and overloads](#9-dsp-load-and-overloads)
10. [Your own amp models and IRs](#10-your-own-amp-models-and-irs)

---

## 1. The controls

| Control | What it does |
|---|---|
| Master knob | Output volume. It is not part of presets. |
| Edit knob (turn) | Moves the selection, or changes the value being edited. |
| Edit knob (press) | Opens or selects what is highlighted; on a value being edited, finishes the edit. |
| Edit knob (hold) | On Home: picks up a block to move it. On a list setting: edits it in place. |
| Left / right footswitches | Depend on the footswitch mode (Presets, Scenes, Stomp, Looper). See [section 4](#4-footswitch-modes-and-lights). |
| Both footswitches | Tapped: the next footswitch mode. Held: the tuner. |
| **HOME**, **SYS**, **SAVE**, **G-EQ** | Back, Settings, Save, Global EQ (by default). |
| Eight module buttons | **Gate**, **OD/FX**, **Amp**, **Cab**, **EQ**, **Mod**, **Delay**, **Reverb**: open that block's page. Each button is lit while its block is on. |
| Expression pedal (full Dual Stomp only) | Volume, or the Wah block, or any control you map to it. Its button switches between slot A and slot B. See [Expression pedal](#expression-pedal-full-dual-stomp). |

### Expression pedal (full Dual Stomp)

The full Dual Stomp has a built-in expression pedal with a button at its top. The pedal has two slots, and the button switches between them, as on the stock firmware:

- **Slot A** is a volume pedal (heel: silent, toe: full; on top of the master knob).
- **Slot B** is the Wah: the pedal moves the **Wah** block's Position (heel: dark, toe: bright). The button switches the
  Wah block on and off, and slot B goes with it: Wah on, the pedal is a wah; Wah off, it is a volume pedal again. If
  the chain has no Wah block, the button switches between the slots and slot B does nothing until you map it.

Either slot can control anything else instead: map it like a MIDI CC (Settings > MIDI CCs > **MIDI learn**, select a control on its page, then rock the pedal through about a quarter of its travel). The mapping replaces the slot's volume or wah. Mappings can be global or for one preset (**Learn into**), and the range can be set as for a CC: heel = "at 0", toe = "at 127". Over USB and in the Manager, slots A and B are CCs 128 and 129.

The pedal does not use the full range of its sensor, so calibrate it once: Settings > Expression pedal > **Calibrate**, rock it fully back and press, then fully forward and press. **Position** shows where it reads now. The ends have a small dead zone, so fully back and fully forward reach 0 % and 100 %.

The status bar shows what the pedal does now, left of the DSP load: **VOL**, **WAH**, or **EXP A** / **EXP B** when that slot is mapped (or slot B with no Wah
in the chain).

On a Dual Stomp Lite the pedal settings are hidden. The Wah block is there all the same: drive its **Position** with a
MIDI expression pedal (map a CC to it with MIDI learn) or turn it with the knob.

### Default button layout

| Button(s) | Action |
|---|---|
| HOME | **Back**: one step back (a value being edited, a page, a list). |
| SYS | **Settings**: opens and closes Settings. On the Name page it deletes a letter. |
| SAVE | **Save**: opens the save list. |
| G-EQ | **Global EQ**: opens the Global EQ page. Pressed on that page: switches the global EQ on or off. |
| A module button | Opens its block's page. Pressed again on that page: switches the block on or off. |
| EQ + Mod together | **Looper**: opens the Looper page. |
| Delay + Reverb together | **Drums**: opens the Drums page. |

When a button is part of a combination (like EQ + Mod), a press on it alone waits up to 80 ms for the other
button, or acts as soon as you let go. You should not notice the wait.

### Remapping the buttons: Settings > Buttons

Every action below can go on any of HOME, SYS, SAVE, G-EQ and the eight module buttons, alone or as a combination
of buttons pressed together. The knob and the footswitches are not remapped here (the footswitches are set in
**Footswitches**).

Actions: **Back**, **Settings**, **Save**, **Global EQ**, **Home page** (straight to Home), **Looper**, **Drums**,
**Tuner**, **Tap tempo**, **Previous preset**, **Next preset**, **Previous scene**, **Next scene**, **Footswitch mode**
(the next mode in the cycle), **Gate page** ... **Reverb page**, and **Gate on/off** ... **Reverb on/off**.
**Home page**, **Tuner**, **Tap tempo**, the preset and scene steps, **Footswitch mode** and the on/off actions have
no buttons until you give them some.

To set one:

1. Press its row. It shows **Press buttons...**.
2. Press the button, or the buttons for a combination (all at once, or one after another before you let go of the
   last). When all are up, they belong to that action.
3. If another action had exactly those buttons, the two actions swap.

Turning the knob cancels. Pressing the knob leaves the action with no buttons (not allowed for **Back** and
**Settings**: they always keep a button). After 15 s with no press, it cancels. **Reset the buttons** (last row) puts
everything back as the pedal came.

**Block buttons**: **Open the page** (default) or **Switch on/off**. With **Switch on/off**, a module button switches its
block on or off without leaving the screen you are on, and G-EQ only switches the global EQ.

In the tuner, only **Back** and **Tuner** do anything (they close it).

---

## 2. The Home screen

From top to bottom:

- **Status bar**: the preset number (on other pages, its name too). A preset with unsaved changes shows an orange
  **\*** after its name. On the right: **DSP** load in
  percent (red from 90 %), the drum tempo with a dot on each beat while the drums play, **USB** while a computer is
  connected, a Bluetooth logo while a Bluetooth MIDI device is connected, a bolt while charging, and the battery.
  On other pages the status bar also shows the preset name.
- **Preset name** in large letters. To its right, a **gear** that opens the Preset page.
- **Scene boxes** **1 2 3 4**, the current scene filled.
- **The chain**: one tile per block, in signal order, joined by arrows. Each tile shows the block's name and
  colour and, by default, its main setting (OD/FX type, amp model, IR, delay time, and so on; the EQ tile draws its
  curve). A block that is off is dimmed and shows **Off**.
- **Footswitch bar**: what each footswitch does now (for example the preset it will load), with the mode
  (**PRESETS**, **SCENES**, **STOMP**, or the looper state) in the middle. Messages appear here too.

### Moving around Home

Turn the edit knob to move through, in order: the preset name, the gear, the scene boxes, then the blocks. Press to
open what is selected:

| Selected | Press |
|---|---|
| Preset name | Opens the **Presets** list. |
| Gear | Opens the **Preset** page. |
| Scene boxes | Turn to switch scenes (they switch as you turn); press or HOME when done. |
| A block | Opens its page. |
| **+** | Adds a block (Free chain only). |

### A block's page

The top card shows the block's name, its type, model or IR, and an **On** / **Off** pill. Press the knob on the card
to switch the block on or off. Below are its controls:

- A number row: press to edit, turn to change, press again when done. Fast turns move further (**Fast turning** in
  Settings).
- A list row (type, model, IR, preset): a press opens it as a list; turn and press to pick, HOME to cancel. Holding
  the knob on the row edits it in place instead. (**Knob and lists > List settings** swaps press and hold.)

HOME goes back to Home. Each type keeps its own settings: switching Mod from Chorus to Phaser and back returns your
Chorus settings. Type changes and block switching fade smoothly, without clicks. When you switch Delay or Reverb off,
the echoes and tail ring out.

### Fixed and Free chains

Each preset has its own chain, of one of two kinds:

- **Fixed**: the eight blocks, always all there, each on or off, plus the **Wah** first (see [Wah](#wah)). You can
  change their order.
- **Free**: up to 12 blocks in any order, starting from an empty chain. One Gate, one Amp and one Cab; up to 3 OD/FX,
  3 EQ, 3 Mod and 3 Delay; up to 2 Reverb. With more than one of a kind, they are named **Delay 1**, **Delay 2**, and
  so on.

Change it on the Preset page (gear) with the **Chain** row:

- Fixed to Free keeps the blocks that were on, in their order (**Free chain: the blocks that were on**).
- Free to Fixed brings back all eight (the ones that were missing come back off) and removes the extra copies
  (**Fixed chain (copies removed)**).

The chain (which blocks, their order, Fixed or Free) belongs to the preset, not to a scene.

**Adding a block (Free chain).** An empty chain shows **+ Add a block**. Otherwise there is a small **+** before the
first tile (adds at the start) and one after the last tile (adds at the end). Select it, press, and pick a kind from
the list. The list shows what is already used, for example **Delay (2 of 3)** or **Amp (in the chain)**. The last kind is
the **Wah** (one per chain). A new block
comes in switched on.

**Removing a block (Free chain).** The last row of its page is **Remove from chain**. **Clear the chain** on the
Preset page empties the whole chain.

**Moving a block (both kinds).** On Home, select the block and hold the edit knob (0.5 s by default). Turn to move it
along the chain, press to put it down. HOME puts it back where it was. **Knob and lists > Hold to move a block** sets
the hold time, or **Off**.

**Copies.** In a Free chain an extra copy (for example **Delay 2**) works like the first one, with one difference:
it keeps only its current type's settings. When you change a copy's type, its controls start from that type's
defaults. A module button opens the first block of its kind in the chain; each further press opens the next one.

**Tiles.** The fewer the blocks, the bigger the tiles: up to 4 blocks in a 2 x 2 grid with two lines of detail, up to
6 in 3 x 2, up to 8 in 4 x 2, a Fixed chain with the Wah in 5 x 2, more in 4 x 3. **Display > Chain tiles show** picks what a tile shows.

---

## 3. Presets and scenes

### Presets

There are 100 preset slots. At power-on the pedal loads the last preset you used (**Footswitches > At power-on**).

**Loading.** On Home, turn to the preset name and press. The **Presets** list opens on the current preset (a dot
marks it, with a **\*** after the name if it has unsaved changes). Turn to a preset and press: it loads and you are back on Home.
With **Knob and lists > Preset list loads: As you turn**, each preset loads as you scroll to it. You can also step
through presets with the footswitches in Presets mode, and with MIDI.

Unsaved changes are lost when you load another preset. The **\*** after the name warns you.

**Saving and renaming.**

1. Press SAVE (or **Save / rename** on the Preset page). The **Save to** list opens on the current slot.
2. Turn to a slot and press SAVE again (or press the knob). The Name page opens with the current name.
3. Edit the name (below), then press SAVE to store it. HOME goes back to the list.

The pedal says **Saved to NN: name**. To rename, save onto the same slot with a new name. Saving into a slot that
holds another preset replaces it.

**Deleting.** On the Preset page (the gear on Home), press **Delete preset**, then press it again within 3 seconds.
The preset in use is deleted and its slot becomes **Empty**; the sound stays as it is, with no preset loaded, until
you load or save one. Its preset MIDI CC mappings go with it.

The Name page has 23 letters. Turn the knob to change the letter, press it for the next letter, use the footswitches
to move the cursor, and SYS to delete a letter. Letters available: A-Z, a-z, 0-9, space and `- _ . ' & + / # ( ) !`.
An empty name saves as **Preset NN**.

**New preset from an empty slot.** In the **Presets** list, press an **Empty** slot. The pedal asks **New preset NN**:
pick **Free chain (empty)** or **Fixed chain (the eight blocks)**. It makes the preset from the defaults, saves it as
**Preset NN** and loads it. HOME instead goes back to the list. A new Fixed preset starts with Gate, OD/FX, Amp and Cab
on.

The master volume, the global EQ and all Settings are not part of presets.

### Scenes

Each preset has four scenes: four versions of its sound that switch instantly. Nothing is loaded when you change
scene, so there is no gap, delay and reverb tails ring on, and the amp model and IR stay as they are.

What a scene can change: blocks on and off, every knob, and effect types. What it cannot change (the same in all four):
the amp model, the IR, and the chain (its blocks and their order).

**Switching scenes:**

- On Home, turn to the scene boxes, press, turn to pick (it switches as you turn), press or HOME when done.
- Footswitches in Scenes mode (previous / next, wrapping), or a Stomp footswitch set to **Scene 1** ... **Scene 4**.
- Button actions **Previous scene** / **Next scene**, or MIDI CC 69.

**Making a scene:**

1. Switch to scene 2. It starts as a copy of scene 1.
2. Change what you want: blocks on or off, gain, delay mix, types.
3. Press SAVE and save the preset. The message ends with **scene 2**.

SAVE always stores all four scenes. An edit in scene 1 to something no other scene changes applies to all four, so a
preset without scenes stays one sound. Edits in scenes 2 to 4, or to a value some scene changes, belong to that
scene. Unsaved scene edits stay with their scene until you load another preset.

If the scenes differ from scene 1 in too many values, SAVE refuses with **Not saved: the scenes change too many
values** and the saved preset is left as it was.

---

## 4. Footswitch modes and lights

The footswitches have four modes:

| Mode | Left | Right |
|---|---|---|
| **Presets** | Previous saved preset | Next saved preset |
| **Scenes** | Previous scene | Next scene |
| **Stomp** | **Stomp: left** job (default **Tap tempo**) | **Stomp: right** job (default **Delay on/off**) |
| **Looper** | Record / play / overdub | Stop / play |

Presets mode skips empty slots and wraps from the last preset to the first (**Wrap around** turns that off). Scenes
always wrap. The footswitch bar shows the mode and where each switch goes.

**Both footswitches:**

- **Tapped** (pressed together, let go before the hold time): the next mode in the cycle.
- **Held** for the hold time (0.8 s by default): the tuner opens while you still hold them.

**Settings > Footswitches** sets what tap and hold do, the hold time, which modes are in the cycle, and the Stomp
jobs ([section 8](#footswitches)). Looper mode is in the cycle only when **Looper** there is **Footswitch cycle** or
**Both**; by default you reach it with EQ + Mod ([section 6](#looper)).

**Stomp jobs** (each side can be any one of): **Previous preset**, **Next preset**, **Gate on/off** ... **Reverb
on/off**, **Tap tempo**, **Previous scene**, **Next scene**, **Scene 1** ... **Scene 4**, **Looper: rec / play / dub**,
**Looper: stop / play**.

**After a preset: Scenes** (off by default): when on, picking a preset in Presets mode switches the footswitches to
Scenes mode, so you can go straight to the scenes of the preset you picked.

### Footswitch lights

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

---

## 5. The blocks

Knob values: **0 to 10** for gain, tone and similar; percent for mix and depth; dB, Hz or ms where shown.

### Gate

| Control | Range |
|---|---|
| **Threshold** | -80 to -20 dB (default -60 dB). Signal below it is muted. |

### OD/FX

Pick the **Type** first; the controls below change with it.

| Type | Kind | Controls |
|---|---|---|
| **Drive** | The original Open Stomp drive | **Gain**, **Tone**, **Blend** (dry / driven mix) |
| **Red Comp** | Compressor, strong | **Output**, **Sensitivity** |
| **RS Comp** | Compressor, softer | **Sustain**, **Level** |
| **Yellow Dist** | Distortion | **Output**, **Distortion** |
| **Boost RC** | Boost with bass and treble | **Gain**, **Volume**, **Bass**, **Treble** |
| **Boost AC** | Boost with bass and treble | **Gain**, **Volume**, **Bass**, **Treble** |
| **Red Drive** | Overdrive | **Drive**, **Tone**, **Level** |
| **Cruncher** | Distortion | **Volume**, **Tone**, **Gain** |
| **Face Fuzz** | Fuzz | **Gain**, **Tone**, **Output** |
| **ST Drive** | Drive that keeps the low end clean (good on bass) | **Volume**, **Gain**, **Filter** |

For the drive, distortion and fuzz types, the level control at noon is about as loud as the block switched off,
whatever the gain; the level control gives -15 to +15 dB around that.

### Amp (NAM models)

The Amp block plays a Neural Amp Modeler (NAM) capture from one of the 100 amp slots. You load models into the
slots from a computer ([section 10](#10-your-own-amp-models-and-irs)).

| Control | What it does |
|---|---|
| **Model** | The amp model. Shows **None** when no model is saved. |
| **Variant** | Only when the model has more than one variant (for example several gain settings of one amp). |
| **Input** | -24 to +24 dB into the model: more drives it harder. |
| **Output** | -36 to +12 dB after the model. |

The Amp is by far the heaviest block for the processor ([section 9](#9-dsp-load-and-overloads)).

### Cab (IRs)

The Cab block plays an impulse response (IR) from one of the 100 IR slots.

| Control | What it does |
|---|---|
| **IR** | The cab IR. |
| **Variant** | Only when the IR has more than one variant (for example mics or positions). |
| **Level** | -24 to +12 dB. |
| **Low cut** | 20 Hz (**Off**) to 1 kHz, 12 dB/octave, after the IR. |
| **High cut** | 1 kHz to 20 kHz (**Off**), 12 dB/octave, after the IR. |

When you change **Model** (or **IR**), the pedal keeps the same variant name if the new one has it (the same mic on
another cab); otherwise it keeps the same place in the list. Silence at the start of an IR is trimmed off when it
loads, so it adds no delay.

A preset remembers which slot its model and IR are in. If you replace a slot, every preset that uses it plays the new
one.

### EQ

The EQ page draws the response curve; the band you are editing is the highlighted dot. Rows: **Type**, then
**Preset**, then the type's bands.

**Type:**

- **Parametric**: **Low cut** (Off, 20 Hz to 1 kHz), **Bass** and **Bass Hz** (shelf, 40 to 500 Hz), **Low mid**
  (50 Hz to 1 kHz), **Mid** (150 Hz to 5 kHz) and **High mid** (800 Hz to 12 kHz), each with its **Hz** and **Q**
  (0.3 to 6), **Treble** and **Treble Hz** (shelf, 1 to 10 kHz), **High cut** (1 to 20 kHz, Off), **Level**. Gains are
  +/-15 dB, Level +/-12 dB.
- **Graphic 6**: **100 Hz**, **220 Hz**, **500 Hz**, **1.2 kHz**, **2.5 kHz**, **6.4 kHz** (+/-12 dB each), **Level**.
- **Graphic 10**: **31 Hz** to **16 kHz** in octaves (+/-12 dB each), **Level**.

**Preset** sets all bands to a starting curve as you turn, so you hear each one. **Flat** resets the EQ. The row
shows **Custom** once you have changed a band.

| Type | Presets |
|---|---|
| Parametric | Flat, Mid scoop, Mid boost, Bright, Warm, Tight lows, Clear lows, Bass growl, Slap, Presence, Air, Lo-fi |
| Graphic 6 | Flat, Mid scoop, Mid boost, Bright, Warm, Bass boost, Presence, Lo-fi |
| Graphic 10 | Flat, Mid scoop, Mid boost, Bright, Warm, Bass boost, Rumble cut, Presence, Lo-fi |

### Mod

| Type | Controls |
|---|---|
| **Chorus** | **Rate** (0.1 to 5 Hz), **Depth**, **Mix** |
| **Vibrato** | **Rate** (0.2 to 10 Hz), **Depth** (pitch only, fully wet) |
| **Flanger** | **Rate** (0.05 to 5 Hz), **Depth**, **Feedback** (to 95 %), **Mix** |
| **Phaser** | **Rate** (0.05 to 5 Hz), **Depth**, **Feedback** (to 90 %), **Mix** |
| **Uni-Vibe** | **Rate** (0.2 to 8 Hz), **Intensity**, **Mode** (**Chorus** / **Vibrato**) |
| **Tremolo** | **Rate** (0.5 to 15 Hz), **Depth**, **Shape** (sine to square) |
| **Rotary** | **Speed** (**Slow** / **Fast**; the speakers speed up and slow down gradually), **Depth**, **Mix** |
| **Envelope filter** | **Sensitivity**, **Range**, **Resonance**, **Mode** (**Low-pass** / **Band-pass**), **Mix**: an auto-wah that follows how hard you play |
| **Detune** | **Detune** (0 to 30 cents), **Mix**: a doubler, one voice up and one down |

### Delay

Every type has **Time** (20 to 2000 ms), **Feedback**, **Mix** and **Tap note**.

| Type | Extra controls |
|---|---|
| **Digital** | (none) Clean repeats. |
| **Analog** | **Tone**. Repeats get darker and slightly driven. Feedback goes to 105 %, so it can self-oscillate. |
| **Tape** | **Wow/flutter**, **Age**. Age darkens and drives the repeats; time changes glide (pitch bends). Feedback to 105 %. |
| **Mod** | **Rate** (0.1 to 3 Hz), **Depth**: chorused repeats. |
| **Reverse** | (none) Repeats play backwards; Time is the length of each reversed piece. |

### Reverb

| Type | Controls |
|---|---|
| **Room** | **Decay**, **Tone**, **Mix** |
| **Hall** | **Decay**, **Pre-delay** (0 to 99 ms), **Tone**, **Mix** |
| **Plate** | **Decay**, **Pre-delay** (0 to 99 ms), **Tone**, **Mix** |
| **Spring** | **Decay**, **Tone**, **Mix** |
| **Shimmer** | **Decay**, **Shimmer** (the octave-up amount), **Tone**, **Mix** |

### Wah

A wah pedal's sound: a resonant peak that sweeps from low (heel, dark) to high (toe, bright). It is its own block:
first in a Fixed chain (move it like any block; **Settings > Chain > Wah in fixed chains: Off** leaves it out), and
one per Free chain from **+ Add a block**. On a full Dual Stomp the expression pedal's slot B moves it (see
[Expression pedal](#expression-pedal-full-dual-stomp)); moving the pedal does not mark the preset as edited.

| Model | Sound |
|---|---|
| **Classic** | The common American wah: a strong vocal peak, about 420 Hz to 2.1 kHz. |
| **Vintage** | An early British wah: a smoother, narrower sweep (480 Hz to 1.6 kHz). |
| **Vocal** | A sharper, talkier peak (380 Hz to 2 kHz). |
| **Wide** | A longer sweep, deep at the heel and bright at the toe (280 Hz to 3 kHz). |
| **Bass** | Low (180 Hz to 1.2 kHz) and keeps more of the low end: for bass or a fatter guitar wah. |

Controls: **Model**, **Position** (heel 0 %, toe 100 %), **Mix** (wet / dry), **Level** (-24 to +12 dB).

### Global EQ

A Parametric EQ on the pedal's outputs, after the master volume. It is a setting, not part of presets: use it to fit
the pedal to a room, an amp or headphones. Open it with the G-EQ button or **Settings > Global EQ**; on its page, press
G-EQ (or the card) to switch it on or off. It has the same bands as the Parametric EQ, plus a **Preset** row: Flat,
Rumble cut, Rumble + fizz cut, Boomy room, Bright room, Headphones, Small speaker. It does not affect USB recording.

### Tap tempo

Tap tempo sets the delay time from your taps. Ways to tap:

- a Stomp footswitch set to **Tap tempo** (the left one by default);
- a button with the **Tap tempo** action;
- MIDI CC 64, or MIDI clock (see [section 7](#midi)).

The tempo is the average of the last three gaps between taps. Taps must be 0.1 to 2 s apart; a longer gap starts
over. The delay time is the beat times the Delay's **Tap note**: **1/4**, **Dotted 1/8** (default), **1/8**,
**1/8 triplet** or **1/16**. The pedal shows **Tempo N BPM, delay N ms**. The footswitch bar shows **Tap** and the
BPM, and a Tap footswitch's light flashes on the beat. Delay copies in a Free chain follow too, each by its own Tap
note.

---

## 6. Tuner, Looper and Drums

### Tuner

**Opening it:** hold both footswitches (0.8 s by default). It opens while you still hold them. Also: a button with
the **Tuner** action, or MIDI CC 68.

**The screen** shows the note, a cents meter, a strobe and the frequency in Hz.

| Control | In the tuner |
|---|---|
| Edit knob (turn) | Reference A4, 430 to 450 Hz (default 440). |
| Edit knob (press) | Mute / unmute the output. |
| Any footswitch, or HOME | Closes the tuner. |
| The other buttons | Nothing. |

While tuning, the outputs play your dry signal at the master volume (or nothing:
**Settings > Tuner > Output while tuning: Mute**). The effects rest meanwhile. When you leave the tuner, delay and
reverb tails from before are cleared, so the preset starts clean.

### Looper

One mono loop of up to about 140 seconds, with one level of undo / redo. The loop is not saved: it is gone when you
power off.

**Getting to it.** Press **EQ + Mod** together: the **Looper** page opens. Press EQ + Mod again (or press the knob on
the page's card) to switch **On**: the footswitches now run the looper. Leave the page (HOME) and the footswitches go
back to their previous mode; the loop keeps playing. Press EQ + Mod to come back.

The Looper page shows the state, the time, where the loop is (or how full a recording is), and what each
footswitch does now. Its rows: **Loop level**, **Position**, **After recording**.

**The footswitches in Looper mode:**

| State | Left (rec / play / dub) | Right (stop / play) |
|---|---|---|
| Empty | Record | (nothing) |
| Recording | Play (or Overdub, see **After recording**) | Stop (the loop is kept) |
| Playing | Overdub | Stop |
| Overdubbing | Play (the overdub is kept) | Stop (kept) |
| Stopped | Play from the start | Play from the start |
| **Held** (0.8 s) | Undo / redo the last overdub | Clear the loop |

Holding the left switch while recording drops the recording. A press that starts an overdub and is then held drops
that overdub. The pedal confirms with **Looper: undone**, **Looper: redone**, **Looper: dropped** or **Looper:
cleared**.

The footswitch bar shows what each press does, the state in the middle (**REC** and the seconds, **PLAY**, **DUB**,
**STOPPED**) and a line under the bar for where the loop is.

**Position** (**Settings > Looper**):

- **After the effects** (default): records what you hear and plays it back after the chain. The loop follows the
  master knob.
- **Before the effects**: records your dry input and plays it into the chain, so the loop goes through the current
  preset. Change presets and the loop changes sound.

Other ways in: a Stomp footswitch set to **Looper: rec / play / dub** or **Looper: stop / play**; MIDI CC 60 to 63;
or, with **Footswitches > Looper: Footswitch cycle** (or **Both**), Looper mode in the tap-both cycle.

In the tuner, a loop after the effects keeps playing; a loop before the effects is silent.

### Drums

A drum machine with synthesised kick, snare, hi-hats and rim, mixed into the outputs.

**Getting to it.** Press **Delay + Reverb** together: the **Drums** page opens. Press them again there (or press the
knob on the card) to start or stop. The page shows the pattern as a grid with the step playing lit. Rows:
**Pattern**, **Tempo**, **Level**, **Tempo follows tap**. You can also start and stop the drums from the **Drums** row
in **Settings > Drums**.

**Patterns:** Metronome, Rock (default), Rock 16ths, Pop, Half-time, Funk, Disco, Hip-hop, Metal, Shuffle, Blues 12/8,
Waltz, Country, Reggae, Bossa nova.

- **Tempo**: 40 to 240 BPM (default 100).
- **Level**: -24 to +6 dB (default -6 dB), times the master volume.
- **Tempo follows tap** (on by default): one tempo shared with tap tempo and MIDI clock. A tap changes the drum tempo;
  changing the drum tempo changes the tap tempo but not the delay time.

The drums are not recorded by the looper or into USB recording, and they are muted in the tuner. While they play,
the status bar shows the tempo and a dot on each beat (green on the first beat of the bar).

---

## 7. MIDI, Bluetooth and USB audio

### MIDI

The pedal is a MIDI device over USB (the port is **Open Stomp MIDI**; no driver needed) and over Bluetooth. Both
work the same way.

**Settings > MIDI:**

- **Receive on**: **All channels** (default) or **Channel 1** to **Channel 16**.
- **Clock sets the tempo** (off by default): MIDI clock sets the tap tempo; the delay follows its Tap note.
- **Send the pedal's changes** (on by default): the pedal sends what you change on it (see below), on the receive
  channel (channel 1 when receiving on all).

**What the pedal understands:**

| Message | Does |
|---|---|
| Program change 0 to 99 | Loads preset 1 to 100 (an empty slot: nothing). |
| CC 60 / 61 (value 64 or more) | Looper left (rec / play / dub) / right (stop / play). |
| CC 62 / 63 (value 64 or more) | Looper undo / redo (62), clear (63). |
| CC 64 (value 64 or more) | Tap tempo. |
| CC 68 | Tuner: 64 or more on, below 64 off. |
| CC 69, value 0 to 3 | Scene 1 to 4. Sent right after a program change, it waits for the preset. |
| CC 71 / 72 (value 64 or more) | Previous / next saved preset. |
| CC 80 to 87 | Gate, OD/FX, Amp, Cab, EQ, Mod, Delay, Reverb: 64 or more on, below 64 off. |
| Clock, Start, Stop | Tempo, with **Clock sets the tempo** on. |

**What the pedal sends** (with **Send the pedal's changes** on): a program change when a preset loads, CC 80 to 87
when a block goes on (127) or off (0), CC 68 for the tuner, CC 69 for a scene, and the CC of any mapped control
(below). It does not echo back what MIDI itself changed.

#### Your own CC map: Settings > MIDI CCs

Any CC can drive any control: a block's knob or on/off, the global EQ, the drums (on/off, pattern, tempo, level), the
loop level, Looper mode, or **volume** (a level after the chain, times the master knob). Not available: the chain
order, the amp model and the IR. One CC can drive several controls. A CC you assign no longer does its fixed job from
the table above; CCs you don't assign keep theirs.

There are two maps:

- **Global** (up to 32 entries): saved with the pedal's settings.
- **This preset** (up to 8): saved in the preset when you SAVE it. While that preset is loaded, its entries for a CC
  replace the global ones for that CC.

**MIDI learn:**

1. **Settings > MIDI CCs**: set **Learn into** to **Global** or **This preset**.
2. Press **MIDI learn**. It says **Select a control, move a knob**.
3. Go to the control: a row on a block page or its On / Off card, a row on the Looper or Drums page, or a Settings
   row. Select it (no need to start editing).
4. Move a knob or press a switch on your MIDI controller. The pedal shows **CC N > control**, and learning ends.

Learning stops by itself after a minute with no CC. A learned entry uses the control's full range; a range can be set
from Open Stomp Manager. Switches turn on from value 64. Lists step through their entries. Frequencies, rates and
times follow a log scale.

Below **Learn into**, **Settings > MIDI CCs** lists every entry. Set an entry to **Global** or **This preset** to move
it, or **Remove** to delete it.

### Bluetooth

The pedal has Bluetooth for MIDI and for audio from a phone. It appears as **Open Stomp**.

**Settings > Bluetooth:**

- **Bluetooth** (on by default): off powers the Bluetooth module down.
- **Bluetooth audio** (on by default): plays audio streamed to the pedal (for example from a phone) through the
  outputs, mixed with your sound.

Bluetooth MIDI works like USB MIDI, in and out. The status bar shows a Bluetooth logo while a Bluetooth MIDI device is
connected. Open Stomp Manager can also edit the pedal over Bluetooth.

Bluetooth audio follows **USB > Playback level** and **Playback follows knob**. The pedal only receives Bluetooth
audio; it cannot send its sound to a phone.

### USB audio interface

Connected to a computer, the pedal is a USB audio interface: 2 inputs and 2 outputs, 48 kHz only.

**Settings > USB:**

| Row | Options |
|---|---|
| **Record** | **Processed** (default: your sound, the same on both channels), **Dry (DI)** (your dry input), **Both (L/R)** (processed left, dry right, for re-amping later) |
| **Record level** | -12 to +12 dB |
| **Playback level** | 0 to 100 %: the computer's audio in the pedal's outputs |
| **Playback follows knob** | On: the master knob also sets the playback volume |
| **Screen sharing** | Off (default). On: the Open Stomp Manager's **Screen** page shows the pedal's screen live, with its controls and screenshots (build 65 on) |

The recording is taken before the master volume and the global EQ, so the master knob only sets what you hear. The
drums are not in the recording; neither is the looper when its **Position** is **After the effects**.

To monitor only through the computer, turn off **Settings > Audio > Pedal sound to outputs**.

---

## 8. Settings

Press SYS to open Settings. Turn to a group and press to open it. HOME goes back up one level (and closes Settings from
the group list); SYS closes Settings from anywhere. In a group:

- On / Off rows: a press switches them.
- List rows: a press opens the list (a hold edits in place, or the other way round: **Knob and lists > List settings**).
- Number rows: press, turn, press again.
- Action rows (like **Reset the buttons**): a press runs them.

Settings are saved by themselves about a second after a change. Below, defaults are in brackets. The groups are
listed in their default order (**Display > Settings order: Most used first**).

### Footswitches

- **Mode** [Presets]: Presets, Scenes, Stomp, Looper.
- **Tap both** [Next mode]: what tapping both footswitches does: Next mode, Tuner, Nothing.
- **Hold both** [Tuner]: what holding both does: Next mode, Tuner, Nothing. With Nothing, tapping both acts at once.
- **Hold time** [0.8 s]: 0.5 / 0.8 / 1.2 s, for Hold both and the looper's holds.
- **Cycle: Presets**, **Cycle: Scenes**, **Cycle: Stomp** [On]: which modes the tap-both cycle visits.
- **Looper** [EQ + Mod buttons]: how you reach Looper mode: EQ + Mod buttons, Footswitch cycle, Both.
- **After a preset: Scenes** [Off]: picking a preset in Presets mode switches to Scenes mode.
- **Stomp: left** [Tap tempo] and **Stomp: right** [Delay on/off]: the Stomp mode jobs.
- **Wrap around** [On]: preset steps wrap from the last preset to the first.
- **At power-on** [Last used]: Last used, First saved, None.

### Footswitch lights

- **Lights** [On]: off leaves the footswitch lights dark (the tuner still uses them).
- **Colours** [By mode]: By mode, or Yellow (as before).
- **Presets colour** [Yellow], **Scenes colour** [Blue], **Stomp colour** [White], **Looper colour** [Light blue]:
  Yellow, Blue, White, Light blue, Warm white.
- **Looper lights** [By state]: Mode colour, or By state.
- **Tuner lights** [Colours]: Yellow, or Colours (flat blue, sharp yellow, in tune white).
- **Brightness** [Full]: Full, Half, Low.
- **Unlit lights** [Off]: Off, or Dim.

### Buttons

The button actions, **Block buttons** and **Reset the buttons**: see [Remapping the buttons](#remapping-the-buttons-settings--buttons).

### Chain

- **Overload guard** [On] and **Overload: wait after switch** [On]: see [section 9](#9-dsp-load-and-overloads).
- **Wah in fixed chains** [On]: Fixed chains hold the Wah block (first, until you move it). Off: the eight only.

(The preset's own chain settings are on the Preset page: the gear on Home.)

### Expression pedal

Shown only on a full Dual Stomp (or with **Expression pedal: On**). See [Expression pedal](#expression-pedal-full-dual-stomp).

- **Expression pedal** [Auto]: Auto (on only on a full Dual Stomp), Off (the pedal and its button do nothing), On.
- **Now on** [A (Volume)]: the slot the pedal drives; the button switches it (with a Wah in the chain: the Wah's on / off). A row reads "(mapped)" when a mapping replaces its volume / wah.
- **Position**: where the pedal is now, in %, and the raw reading.
- **Calibrate**: press, rock the pedal fully back (heel), press, fully forward (toe), press.
- **Pedal button** [Switch A / B]: or Tuner, Tap tempo, Previous / Next preset, Previous / Next scene, Footswitch mode, Looper, Nothing.
- **Reset the calibration**: back to the factory ends.

### Looper

- **Position** [After the effects]: After the effects, Before the effects.
- **After recording** [Play]: what the left switch does to end a recording: Play, or Overdub.
- **Loop level** [0 dB]: -12 to +6 dB.
- **Buttons open the page** [On]: off makes EQ + Mod switch Looper mode on and off directly, with no page.
- **Footswitches** [On its page only]: On its page only (leaving the page ends Looper mode), or Until switched off.
- **Start on opening** [Off]: on makes EQ + Mod switch Looper mode on as the page opens.

### Drums

- **Drums**: press to start or stop (shows Playing / Stopped).
- **Pattern** [Rock], **Tempo** [100 BPM], **Level** [-6 dB], **Tempo follows tap** [On].
- **Delay + Reverb buttons** [Start / stop drums]: or Their blocks only (no drums combination; the two buttons act at
  once).
- **Buttons open the page** [On]: off makes Delay + Reverb start and stop the drums directly.
- **Start on opening** [Off]: on starts the drums as the page opens.

### Tuner

- **Output while tuning** [Dry signal (DI)]: Dry signal (DI), or Mute.
- **Reference A4** [440 Hz]: 430 to 450 Hz.

### Global EQ

Opens the Global EQ page ([section 5](#global-eq)). The list shows whether it is on.

### Display

- **Theme** [Midnight]: Midnight, Graphite, Ocean, Forest, Ember, Violet, Amber Terminal, Slate, Custom (colours set
  from a computer). All are dark.
- **Preset name size** [Auto]: Auto, Large, Medium.
- **Chain tiles show** [Setting]: Setting, On / Off, Name only.
- **Footswitch bar** [On]: the bar at the bottom of Home.
- **DSP load** [On]: the DSP percentage in the status bar.
- **Battery** [% in the icon]: % in the icon, Icon, %, Icon and % (as before).
- **Edited mark** [\* by the name]: or **The word (as before)**: "Edited" in the status bar, "edited" in the preset list.
- **Message time** [1.5 s]: 1 / 1.5 / 3 / 5 s.
- **Scenes on Home** [Always]: Always, or When the preset has them.
- **Screen updates** [Whole frames]: Whole frames, or Faster (may show lines across the screen on fast knob turns).
- **CPU data cache** [On]: leave on; it is there for troubleshooting.
- **Settings order** [Most used first]: Most used first, or As before (Display, Knob and lists, Buttons, Footswitches,
  Footswitch lights, Tuner, Audio, Global EQ, USB, Bluetooth, MIDI, MIDI CCs, Looper, Drums, Power, Chain, Info,
  Reset).

### Knob and lists

- **Knob direction** [Normal]: Normal, Reversed.
- **Fast turning** [Normal]: Off, Normal, High.
- **Hold to move a block** [0.5 s]: Off, 0.3 / 0.5 / 0.8 / 1.2 s.
- **Preset list loads** [On press]: On press, or As you turn.
- **List settings** [Press opens the list]: or Hold opens the list.

### Audio

- **Input trim** [0 dB]: -12 to +12 dB before the chain.
- **Overload protection** [On]: see [section 9](#9-dsp-load-and-overloads).
- **Pedal sound to outputs** [On]: off when you monitor through a computer.

### MIDI, MIDI CCs, Bluetooth, USB

See [section 7](#7-midi-bluetooth-and-usb-audio).

### Power

- **Charge from computer** [Off]: off pauses charging while a computer is connected (Info shows **Paused
  (computer)**); a plain USB charger always charges.
- **Low battery warning** [10%]: Off, 5%, 10%, 20%. The warning repeats every 5 minutes while the battery is low.

### Info

Read only: **Firmware**, **Uptime**, **Battery**, **Charging**, **USB power**, **Computer**, **USB audio**, **DSP load**
(now and highest), **Overloads**, **Input peak**, **Presets saved**, **Amp model**, **Cab IR**, **Theme**, **Flash**,
**Audio errors**. Turn to scroll.

### Reset all settings

Press **Reset all settings**, then again within 3 s (**Press again to confirm**). This puts every setting back to its
default, including the buttons, the lights, the theme and the global MIDI CC map. Presets are not touched.

### Switches back to the old way

Where a feature changed how the pedal behaves, a setting brings back the earlier behaviour:

| Setting | Old way |
|---|---|
| Footswitches > **Tap both: Tuner** and **Hold both: Nothing** | Both footswitches open the tuner at once. |
| Footswitches > **Looper: Footswitch cycle** | Looper mode in the tap-both cycle; EQ and Mod act alone. |
| Looper > **Buttons open the page: Off** | EQ + Mod switch Looper mode with no page. |
| Looper > **Footswitches: Until switched off** | Looper mode stays on after you leave the page. |
| Looper > **Start on opening: On** | Opening the page also switches Looper mode on. |
| Drums > **Delay + Reverb buttons: Their blocks only** | No drums combination. |
| Drums > **Buttons open the page: Off**, **Start on opening: On** | As for the looper. |
| Footswitch lights > **Colours: Yellow (as before)** | Yellow lights only. |
| Footswitch lights > **Looper lights: Mode colour**, **Tuner lights: Yellow** | One colour for the looper and tuner. |
| Display > **Scenes on Home: When the preset has them** | Scene boxes hidden on presets without scenes. |
| Display > **Screen updates: Faster** | Faster drawing, with possible lines on fast turns. |
| Display > **Settings order: As before** | The earlier group order. |
| Knob and lists > **List settings: Hold opens the list** | A press edits a list row in place. |
| Chain > **Overload guard: Off**, **Overload: wait after switch: Off** | No guard; overloads after a preset change are handled like any other. |
| Preset page > **Chain: Fixed** | The eight blocks, each on or off. |
| Display > **Battery: Icon and % (as before)** | The percentage beside the battery icon. |
| Display > **Edited mark: The word (as before)** | "Edited" in the status bar instead of a \* after the name. |
| Chain > **Wah in fixed chains: Off** | Fixed chains of the eight blocks, no Wah. |
| Expression pedal > **Expression pedal: Off** | The full Dual Stomp's pedal and its button do nothing (as before v60). |

---

## 9. DSP load and overloads

The pedal's processor has a fixed amount of time to work on each slice of sound. **DSP** in the status bar shows how
much of it the current preset uses; **Info** shows the highest so far. It turns red from 90 %.

If a preset needs more than 100 %, the sound falls behind: that is an **overload**. The pedal then mutes for about
50 ms, catches up and fades back in. You hear a short dropout.

The heaviest block by far is the **Amp** (NAM model): about half of the processor. The **Cab** comes next (about a
fifth), then the OD/FX drive and fuzz types and the reverbs (Hall and Shimmer more than Room or Spring). The
compressors, EQ, Mod, Delay and Gate cost little. Blocks that are off cost next to nothing. A copy in a Free chain
costs a little more than the first block of its kind; a second Reverb about twice as much.

Three settings decide what happens:

- **Overload protection** (Settings > Audio, on): after an overload, the pedal switches off the heaviest block that is
  on, in this order: Amp, Cab, Reverb, Mod, Delay, OD/FX, EQ, Gate (copies before the first of their kind). It shows
  **DSP overload: switched off** and the block. It does this at most once a second, so the load can settle. Off: the
  pedal only shows **DSP overload** and switches nothing off.
- **Overload guard** (Settings > Chain, on): before a block you switch on (or add) starts, the pedal estimates its
  cost. If the load would pass 92 %, the block stays off and the pedal says **Block: kept off, the DSP would be at
  N %**. Loading a preset is not guarded: a saved preset comes up as it was saved. Off: blocks always switch on.
- **Overload: wait after switch** (Settings > Chain, on): for 1.5 s after a preset change, an overload only mutes
  briefly (**DSP overload (preset change)**) and nothing is switched off, because a preset change can cause a short
  peak that is not a real problem. Off: overloads right after a preset change are handled like any other.

If a preset keeps overloading: switch off or remove a block, pick a lighter reverb type, or use a smaller amp model.

---

## 10. Your own amp models and IRs

The pedal has 100 amp slots for NAM models and 100 cab slots for IRs. You fill them from a computer with **Open
Stomp Manager**, a separate app (see its own documentation). It connects over USB or Bluetooth, imports `.nam` model
files and WAV impulse responses, converts them for the pedal and saves them into free slots. It also edits presets
and settings.

**Packs.** A set of captures (one amp at several gain settings, or one cab with several mics) can be imported in one
go and shows on the pedal as one **Model** (or **IR**) with a **Variant** row. A slot named `Model | Variant` (with
spaces around the bar) is treated as a variant of that model; any other name is a model of its own.

On the pedal, the Amp page's **Model** and the Cab page's **IR** list each model once, in the order of their first
slot, without slot numbers or empty slots.

<!--
Open points (not covered above, or left out because unsure):
- Deleting a preset on the pedal: no delete found in the UI (only over USB). Left out.
- Which NAM files fit the pedal (the engine runs an "A2-Lite" submodel and rejects models too big for its pools) and
  the IR length limit (4096 samples, ~85 ms): left out; the Manager's own docs should say.
- Open Stomp Manager support for the custom firmware is still in progress (README); its import steps are not
  described here.
- Bluetooth name: the module was renamed "Open Stomp"; notes say a new name applies from the module's next power-on.
  How pairing for Bluetooth audio looks on a phone was not checked.
- USB audio on Windows and macOS is untested per analysis/usb-audio.md; no OS claims made.
- Looper length: notes say 151 / 152 s, but the code (LOOP_CAP after the free chain) gives about 140 s; the guide
  says about 140 s.
- MIDI CC 80..87 switch the first block of each kind; behaviour with copies in a Free chain not described.
- The physical labels of the two knobs (called "master knob" and "edit knob" here) were not checked.
- Custom theme colours: set over USB (theme_color) or possibly the Manager; guide just says "from a computer".
- Power-on with both footswitches held enters the boot program's update mode; not described (flashing is out of
  scope).
-->
