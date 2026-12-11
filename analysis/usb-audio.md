# USB audio: what stock offers, and the plan for the custom firmware

## Stock (captured 2026-12-07 from the pedal running V1.1.1)

Raw descriptors: `logs/stock-usb-descriptors.bin`, decoded `logs/stock-usb-descriptors.txt`
(`tools/usbdesc.py`). The descriptor tables are in IAR's compressed init data in the image, so they were read
from the live device (sysfs) instead.

- Device `3962:2000`, "SORAN" / "JME STOMPBOX", USB 2.0 high speed, self-powered, 10 mA. NXP MCUXpresso SDK
  USB stack (`usb/osa` paths in the image).
- **USB Audio Class 2.0**, one IAD over interfaces 0..2, plus a **MIDI streaming** interface (number 4; there
  is no interface 3). No CDC.
  - Clock source id 16: internal fixed clock; frequency control read/write (0x07). Only **48000 Hz**.
  - Capture: input terminal 1 (microphone, 2 ch) → feature unit 2 (mute + volume, master and per channel) →
    output terminal 3 (USB streaming). Interface 1 alt 1: EP 0x83 isochronous IN, **sync type "synchronous"**,
    max 392 bytes, every 1 ms.
  - Playback: input terminal 4 (USB streaming, 2 ch) → feature unit 5 (mute + volume) → output terminal 6
    (speaker). Interface 2 alt 1: EP 0x01 isochronous OUT, **asynchronous** with an explicit **feedback EP
    0x81** (4 bytes, every 1 ms), max 392 bytes.
  - Format: PCM, 4-byte subslots, 24 bits declared (ALSA: S32_LE). The captured data uses all 32 bits (the low
    byte is not always 0).
  - 392 = 49 frames x 2 ch x 4 bytes: room for 48 ± 1 frames per 1 ms packet.
- ALSA (`/proc/asound/cardN/stream0`): capture 2 ch 48 kHz SYNC; playback 2 ch 48 kHz ASYNC with sync EP 0x81.
  Mixer: "Mic Capture" and "PCM Playback" switch + volume (0..64 = -64..0 dB).

### What the capture carries (`logs/stock-usb-capture.wav`, 30 s, bass on a "DI Drive" preset)

Left and right are the same signal: correlation 1.000, L−R at −97 dB (the noise floor), zero lag. It is the
processed sound (spectral centroid 0.7–2 kHz on a bass through drive), peaks around −10 dBFS, RMS around −19 dBFS.
So stock records its **processed mono output on both channels**. Whether the master knob changes the USB level
was not tested.

## Plan for the custom firmware (match stock, then improve)

- UAC2, 48 kHz, 2 in / 2 out, 24-bit in 32-bit subslots, 1 ms packets, playback async + feedback EP: the same
  shape as stock, so hosts treat it the same. Feature units with mute/volume like stock.
- Composite with the existing CDC serial (status/commands), so `oslink.py` keeps working. MIDI: later.
- Capture = the processed output, mono on both channels like stock, taken **before the master level** (the knob
  sets monitoring volume, not recording level). Later option: processed + dry DI (for re-amping).
- Playback is mixed into the outputs, after the guitar's processing, both scaled by the master level.
- Capture endpoint async (the pedal's SAI clock is the master): packets of 47/48/49 frames from the ring's fill.
- Timing: audio packets must move every 1 ms, which the main loop can't promise (LCD redraws, flash writes). Not
  needed after all: on this port TinyUSB's audio class completes isochronous transfers in the USB interrupt
  (`audiod_xfer_isr`); only control requests (stream start/stop, volume) wait for the main loop's `tud_task`.

## Implementation (v20, `builds/os3-dev-v20-usbaudio.bin`)

- `usb/tusb_config.h`: TinyUSB UAC2 class (vendored `class/audio/audio_device.c`), EP sizes 392, capture FIFO
  2048 bytes with flow control, playback FIFO 8 packets with the FIFO-count feedback method. On this port
  (`TUP_USBD_XFER_ISR` = 1) isochronous transfers complete in the USB interrupt.
- `apps/v7-ui/usb_descriptors.c`: one configuration, audio on interfaces 0..2 (same entities and IDs as stock,
  EPs 0x83 capture, 0x01 playback, 0x81 feedback), CDC on 3..4 (EPs 0x84, 0x02/0x82). bcdDevice 0x0008.
  Capture EP async (stock says "synchronous"; the pedal's clock is the master either way).
- `usb/usb_audio.c`: clock and feature-unit requests (48 kHz only; volume -64..0 dB in 1 dB steps, mute), stream
  start/stop, and the DSP-side calls. Playback starts (and restarts after running dry) once its FIFO is half full.
- `drivers/audio.c`: left and right output rings (`audio_set_processor2`); the mono API is unchanged.
- `dsp/os_dsp.*`: `dsp_params.tap` (optional): the chain's output before the level, with its own peak limiter.
- `apps/v7-ui/main.c`: `proc` is stereo: chain to both sides; tap → USB (mono on both channels); USB playback
  mixed in, scaled by the master level (ramped per sample). Status line: `ua_rec ua_play ua_fifo ua_under
  ua_blocks ua_db`.
- Memory: code +5 KB (129 KB of 188 KB); DTCM: TinyUSB's software FIFOs (5 KB); OCRAM: unchanged (EP buffers fit
  the existing USB area).

### Tests

`tests/emu_usb_audio.py` (26 checks): a fake host enumerates (descriptors decoded with `tools/usbdesc.py`),
exercises the controls (rate get/range/set, 44.1 kHz refused, clock valid, volume range/set/get, mute), opens both
streams, then streams 300 ms at 48 kHz and 2 s with the pedal 0.1 % fast and a host that follows the feedback:
every captured frame arrives once and in order (packets 47..49 frames, mean 48.041 for 48.048), every played frame
reaches the DSP in order, the playback FIFO stays at 169..231 frames (half = 196), no underruns, feedback 6.0056
(expected 6.006).

`tests/thumb_it.py`: the Unicorn IT-block bug struck inside TinyUSB (`audiod_open` looped forever: the branch
after an all-false `itt eq` ran 167294 times, the descriptor advance before it 8). The workaround hooks the
instruction after each of the binary's IT blocks (308) and re-enters it once, so Unicorn translates it with a
clean state. Instructions are untouched; real hardware is unaffected.

Latency estimate: capture FIFO ~140 frames (2.9 ms) + playback FIFO ~196 frames (4.1 ms), on top of the SAI/DSP
path (2 blocks + 16 frames, ~1.7 ms). Both FIFOs can be made smaller once the hardware behaves.

### On hardware (v20d, 2026-12-07)

- v20..v20c crashed as soon as the host asked for the sample-rate range: an unaligned store to the stack, in the
  upper half of DTCM, which the boot program's MPU marks Device (see docs/PROJECT.md). v20d fixes the MPU.
- Enumerates like stock: ALSA `stream0` shows the same formats; capture is ASYNC (stock: SYNC). Mixer controls work
  (the desktop set playback to 41/64 = -23 dB on arrival; set to 64 for the tests).
- Capture: 5 s test, exact length, L == R. 20 s with bass playing (`logs/v20d-bass-capture.wav`): peaks -5..-18 dBFS,
  RMS ~-24 dBFS (stock's capture: peaks ~-10, RMS ~-19), no zero runs, no click candidates.
- Playback: a -20 dBFS 440 Hz tone heard at the output (user); FIFO 140..156 frames while streaming, no underruns.
- DSP load 62 % (one preset) and 81.6 % (preset 1) with USB audio running; the counter showed 16 starved output
  frames once, between the playback test and the bass recording (possibly a preset change), never again.
- 2-minute soak, recording and playing at once (`logs/v20d-soak.log`): capture exactly 120.0 s; no new starved
  frames, underruns, SAI errors or late DSP blocks; DSP max 85.4 % on preset 1 (headroom is getting small).
- Not tested yet: Windows, macOS; long sessions in a DAW; latency measurement.

### On hardware: to check

Enumeration (`tools/usbdesc.py`, `/proc/asound/cardN/stream0`), `arecord`/`aplay` at 48 kHz S32_LE 2 ch, the
status line's `ua_*` fields (underruns stay 0 over minutes), no clicks, DSP load unchanged.
