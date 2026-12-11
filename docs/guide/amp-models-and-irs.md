# Your own amp models and IRs

The pedal has 100 amp slots for NAM models and 100 cab slots for IRs. You fill them from a computer with
[Open Stomp Manager](https://open-stomp.dev/manager/open-stomp), over USB or Bluetooth: it imports `.nam` model files
and WAV impulse responses, converts them for the pedal and saves them into free slots.

## Which files work

- **NAM models: the A2 kind.** The pedal plays a model's **A2-Lite** version, the size its processor can run (about
  half of it). NAM's A2 files carry that version inside them, and the Manager picks it out. Older NAM files (the
  standard WaveNet sizes, LSTM) can't be converted: the Manager says so and leaves the slot as it was.
- **Cab IRs: any WAV.** The Manager takes the first channel, converts it to 48 kHz and keeps the first 85 ms (4096
  samples), longer than most cab IRs; it tells you when it had to shorten one. Silence at the start of an IR is
  trimmed off when it loads, so it adds no delay.

## Packs

A set of captures (one amp at several gain settings, or one cab with several mics) can be imported in one go and
shows on the pedal as one **Model** (or **IR**) with a **Variant** row. A slot named `Model | Variant` (with spaces
around the bar) is treated as a variant of that model; any other name is a model of its own.

On the pedal, the Amp page's **Model** and the Cab page's **IR** list each model once, in the order of their first
slot, without slot numbers or empty slots.

![The Cab page: an IR and its variant](images/cab-page.png)

A preset remembers which slot its model and IR are in. If you replace a slot, every preset that uses it plays the new
one.
