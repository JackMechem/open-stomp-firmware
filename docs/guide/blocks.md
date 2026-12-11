# The blocks

Every block's page has the same layout: a card with the block's name, type and an **On** / **Off** pill, then its
controls. Press the card to switch the block on or off.

Knob values: **0 to 10** for gain, tone and similar; percent for mix and depth; dB, Hz or ms where shown.

## Gate

| Control | Range |
|---|---|
| **Threshold** | -80 to -20 dB (default -60 dB). Signal below it is muted. |

## OD/FX

Pick the **Type** first; the controls below change with it.

![The OD/FX page with Face Fuzz](images/odfx-page.png)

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

## Amp (NAM models)

The Amp block plays a Neural Amp Modeler (NAM) capture from one of the 100 amp slots. You load models into the
slots from a computer ([Your own amp models and IRs](amp-models-and-irs.md)).

| Control | What it does |
|---|---|
| **Model** | The amp model. Shows **None** when no model is saved. |
| **Variant** | Only when the model has more than one variant (for example several gain settings of one amp). |
| **Input** | -24 to +24 dB into the model: more drives it harder. |
| **Output** | -36 to +12 dB after the model. |

![The Amp page](images/amp-page.png)

The Amp is by far the heaviest block for the processor ([DSP load](dsp-load.md)).

## Cab (IRs)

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

![The Cab page with an IR, its variant and the cuts](images/cab-page.png)

A preset remembers which slot its model and IR are in. If you replace a slot, every preset that uses it plays the new
one.

## EQ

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

![The Parametric EQ](images/eq-parametric.png) ![The Graphic 10 EQ](images/eq-graphic10.png)

| Type | Presets |
|---|---|
| Parametric | Flat, Mid scoop, Mid boost, Bright, Warm, Tight lows, Clear lows, Bass growl, Slap, Presence, Air, Lo-fi |
| Graphic 6 | Flat, Mid scoop, Mid boost, Bright, Warm, Bass boost, Presence, Lo-fi |
| Graphic 10 | Flat, Mid scoop, Mid boost, Bright, Warm, Bass boost, Rumble cut, Presence, Lo-fi |

## Mod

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

![The Mod page with Detune](images/mod-detune.png)

## Delay

Every type has **Time** (20 to 2000 ms), **Feedback**, **Mix** and **Tap note**.

| Type | Extra controls |
|---|---|
| **Digital** | (none) Clean repeats. |
| **Analog** | **Tone**. Repeats get darker and slightly driven. Feedback goes to 105 %, so it can self-oscillate. |
| **Tape** | **Wow/flutter**, **Age**. Age darkens and drives the repeats; time changes glide (pitch bends). Feedback to 105 %. |
| **Mod** | **Rate** (0.1 to 3 Hz), **Depth**: chorused repeats. |
| **Reverse** | (none) Repeats play backwards; Time is the length of each reversed piece. |

![The Delay page with Tape](images/delay-tape.png)

## Reverb

| Type | Controls |
|---|---|
| **Room** | **Decay**, **Tone**, **Mix** |
| **Hall** | **Decay**, **Pre-delay** (0 to 99 ms), **Tone**, **Mix** |
| **Plate** | **Decay**, **Pre-delay** (0 to 99 ms), **Tone**, **Mix** |
| **Spring** | **Decay**, **Tone**, **Mix** |
| **Shimmer** | **Decay**, **Shimmer** (the octave-up amount), **Tone**, **Mix** |

![The Reverb page with Shimmer](images/reverb-shimmer.png)

## Wah

A wah pedal's sound: a resonant peak that sweeps from low (heel, dark) to high (toe, bright). It is its own block:
first in a Fixed chain (move it like any block; **Settings > Chain > Wah in fixed chains: Off** leaves it out), and
one per Free chain from **+ Add a block**. On a full Dual Stomp the expression pedal's slot B moves it (see
[Expression pedal](controls.md#expression-pedal-full-dual-stomp)); moving the pedal does not mark the preset as edited.

| Model | Sound |
|---|---|
| **Classic** | The common American wah: a strong vocal peak, about 420 Hz to 2.1 kHz. |
| **Vintage** | An early British wah: a smoother, narrower sweep (480 Hz to 1.6 kHz). |
| **Vocal** | A sharper, talkier peak (380 Hz to 2 kHz). |
| **Wide** | A longer sweep, deep at the heel and bright at the toe (280 Hz to 3 kHz). |
| **Bass** | Low (180 Hz to 1.2 kHz) and keeps more of the low end: for bass or a fatter guitar wah. |

Controls: **Model**, **Position** (heel 0 %, toe 100 %), **Mix** (wet / dry), **Level** (-24 to +12 dB).

## Global EQ

A Parametric EQ on the pedal's outputs, after the master volume. It is a setting, not part of presets: use it to fit
the pedal to a room, an amp or headphones. Open it with the G-EQ button or **Settings > Global EQ**; on its page, press
G-EQ (or the card) to switch it on or off. It has the same bands as the Parametric EQ, plus a **Preset** row: Flat,
Rumble cut, Rumble + fizz cut, Boomy room, Bright room, Headphones, Small speaker. It does not affect USB recording.

![The Global EQ](images/global-eq.png)

## Tap tempo

Tap tempo sets the delay time from your taps. Ways to tap:

- a Stomp footswitch set to **Tap tempo** (the left one by default);
- a button with the **Tap tempo** action;
- MIDI CC 64, or MIDI clock (see [MIDI](midi-bluetooth-usb.md#midi)).

The tempo is the average of the last three gaps between taps. Taps must be 0.1 to 2 s apart; a longer gap starts
over. The delay time is the beat times the Delay's **Tap note**: **1/4**, **Dotted 1/8** (default), **1/8**,
**1/8 triplet** or **1/16**. The pedal shows **Tempo N BPM, delay N ms**. The footswitch bar shows **Tap** and the
BPM, and a Tap footswitch's light flashes on the beat. Delay copies in a Free chain follow too, each by its own Tap
note.
