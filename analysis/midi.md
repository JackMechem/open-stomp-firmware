# USB MIDI (v41)

The pedal is a USB MIDI 1.0 device (one port, "Open Stomp MIDI") next to the audio interface and the serial port:
interfaces 5..6 in an IAD, bulk endpoints 0x05 / 0x85. No driver needed on Linux, macOS or Windows.

## What it understands (MIDI in)

On the channel set in Settings > MIDI > Receive on (default: all channels).

| Message | Does |
|---|---|
| Program change N (0..99) | loads preset N + 1 (an empty slot: nothing) |
| CC 80..87 | blocks in chain order: Gate, OD/FX, Amp, Cab, EQ, Mod, Delay, Reverb. Value >= 64 on, < 64 off |
| CC 64, value >= 64 | tap tempo (a momentary switch's release, value 0, is ignored) |
| CC 68 | tuner: >= 64 on, < 64 off |
| CC 69, value 0..3 | scene 1..4 (v42; after a program change it waits for the preset) |
| CC 71 / 72, value >= 64 | previous / next saved preset (Wrap around as the footswitches) |
| Clock (0xF8) | with Settings > MIDI > Clock sets the tempo on (off by default): the tempo follows like tap tempo, the delay follows its Tap note |
| Start / Stop | start the clock count over |

Clock: the beat is measured over the last 4 beats (24 ticks each) and applied when it moves by 2 % (at once) or
by 2 ms (once 4 beats are in). The ticks are read in the main loop, a few ms of jitter each: averaged out.

## What it sends (MIDI out)

Settings > MIDI > Send the pedal's changes (on by default): the same numbers, for changes made on the pedal, from
USB commands or the UI (not the ones MIDI made: no echo): a preset load -> program change, a block on / off ->
CC 80..87 (127 / 0), the tuner -> CC 68, a scene -> CC 69 (0..3). Channel: the receive channel (all: channel 1).

## How it is built

`main.c`: the control layer (v40, `ctl_*`): MIDI, the footswitches and USB commands all change things through it,
each with its source; `ctl_feed()` notices every change once per main-loop pass and sends it on (USB `ev` lines,
MIDI out) except back to its source. `midi_in()` handles one USB-MIDI packet; the main loop reads up to 32 a pass.
Status line: `midi=` (mounted), `midi_rx=`, `midi_tx=` (packets), `bpm=`.

TinyUSB: `CFG_TUD_MIDI 1`, endpoint buffers 512 (high speed bulk), RX FIFO 512 (must hold one packet: smaller and
the OUT endpoint is never armed, SET_CONFIGURATION stalls). `.usbram` grew to 0x11C8 bytes: MPU region 10
(uncached) is now 8 KB; the controller's queue heads are placed first (2 KB alignment, no hole).

Tests: emu_flash 8g (channel filter, CCs, program change, taps, clock with jitter, MIDI out, no echo),
emu_usb_audio 4 (enumeration with 7 interfaces, packets in and out through the controller model).

## Later

- Assignable CCs (any parameter), expression pedal over MIDI.
- Looper.
- Bluetooth MIDI (the module on LPUART5).

## Assignable CCs (v55)

`firmware/apps/v7-ui/ccmap.h`. Any CC number to any control, in two layers:

- **The global map** (Settings > MIDI CCs, up to 32 entries): saved with the pedal's settings.
- **The preset's map** (up to 8): saved in the preset (SAVE). While that preset is loaded, its entries for a CC
  replace all of the global map's for that CC; an entry with no target ("none") just silences the global one there.

One CC may drive several controls (one knob for gain and level). A CC that has an entry no longer does its fixed job
(80..87, 64, 68, 69, 71 / 72, 60..63); a CC nobody assigned works as before.

| Target kind | CC 0..127 gives |
|---|---|
| switches (block On / Off, Global EQ, `drums`, `looper`, Tempo follows tap) | off below 64, on from 64 |
| lists (types, Tap note, Mode, Speed, drum pattern / tempo) | the range, rounded |
| frequencies, Q, rates, delay time (low end > 0, high >= 10 x low) | the range on a log scale |
| everything else | the range, linear |

The range is in percent of the control's own (default 0..100; 100..0 turns it round). `volume`: a level after the
chain, times the master knob (1 at power-on). When MIDI out is on, a mapped preset parameter changed on the pedal or
over USB is sent as its CC (the value worked back through the range).

**MIDI learn**: Settings > MIDI CCs > MIDI learn (or USB `cc learn on`), then select the control on the screen (a
block page's row or its On / Off card, the Looper / Drums pages, a Settings row) and move a knob: the first CC that
comes is assigned to it, into the global map or (Learn into: This preset) the preset's. A minute without a CC ends it.
The same group lists every entry; set one to This preset / Global to move it, or Remove.

USB: `cc` (list: `cc n=<g>/<p> g,<cc>,<target>,<lo>,<hi> ... p,...`), `cc targets`, `cc set g|p <cc> <target|none> [lo
hi]`, `cc del g|p <cc> [target]`, `cc clear g|p`, `cc learn [on|off]`. Status: `cc=<g>/<p> cc_learn=0|1`.

Storage: entries `@<target>` (or `@-`) whose value is `cc + 128 lo + 16384 hi`; older firmware ignores them.
