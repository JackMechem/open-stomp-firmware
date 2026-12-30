# Bluetooth (v47)

The pedal's Bluetooth is an external BLE-MIDI module on a UART. Stock (master app) drives it as below; v47's
`firmware/drivers/ble.c` does the same.

## Hardware, from stock

| What | Stock | Where |
|---|---|---|
| UART | LPUART5, base 0x40194000, IRQ 24 | `FUN_0000e144` |
| Pins | GPIO_B1_12 = TX, GPIO_B1_13 = RX (ALT1); daisy `LPUART5_TX/RX_SELECT_INPUT` (0x401F854C / 0x401F8548) = 1 | `FUN_0000c9bc` |
| Clock gates | CCGR3 CG1 (LPUART5), CCGR4 CG1 (IOMUXC) | `FUN_0000c9bc`, NXP `LPUART_Init` |
| Format | 115200 8N1 (`config.baudRate = 0x1C200`), RX and TX FIFOs | `FUN_0000e144` → `FUN_0001548c` (NXP `LPUART_Init`) |
| Power | GPIO2_10 output, starts low (off); **high = module on** (measured on the pedal: v47 had it backwards). Stock sets it high while flag `+0x7e` is 0 | `FUN_0000c500` (dir), `FUN_00007816` |
| DMA (stock only) | eDMA ch 3 ← DMAMUX src 7 (LPUART5 RX) into a 2 KB ring at 0x20037800; ch 2 ← src 6 (TX) | `FUN_0000e1da`, `FUN_0000e2b6` |

v47 uses the receive interrupt (4-byte FIFO, priority 0x80: below the audio, above the DSP) and a 1 KB ring in OCRAM
instead of DMA: eDMA channel 0 belongs to the display, and the rates here are tiny.

## The module's protocol

The module is a bridge in its normal (MIDI) mode: BLE-MIDI from a phone or computer comes out of its UART as plain
MIDI bytes (timestamps stripped), and MIDI bytes sent to it go out as BLE-MIDI.

- **0xFF** switches it to AT commands, **0xFE** back to MIDI.
- AT commands are text ending in `\r\n`. These are seen in stock: `AT+SETBLENAME=`, `AT+SETLOCALNAME=`, `AT+SETDACENABLE=1`, plus
  `AT+GETBLENAME`, `AT+MINFO` and `AT+RESET`, which are strings only.
- **Its own messages** come as 0xF5 0xF4, text, `\r\n` (stock's byte parser `FUN_0000eedc`; the text is read by
  `FUN_0000a254`):
  - `+IND=BLECONNECTED` / `+IND=BLEDISCONNECTED`: a device connected / gone (flag `+0x7f`);
  - `+IND=AC` / `+IND=AD`: probably Bluetooth audio connected / disconnected (flag `+0x80`; AC also starts a 200 ms
    timer);
  - `OK=AT` / `OK=MIDI`: the mode switch was done (flag `+0x7c`).
- **Set-up at start** (`FUN_0000b894`, run from the main loop, timer in 48 kHz samples):
  1. wait 400 ms;
  2. send 0xFF, wait 100 ms;
  3. send `AT+SETBLENAME=<name>\r\n`, wait 400 ms;
  4. send `AT+SETLOCALNAME=<name>\r\n`, wait 100 ms;
  5. send `AT+SETDACENABLE=1\r\n`, wait 100 ms;
  6. send 0xFE, wait 100 ms;
  7. done.

  The name is "Soran Dual Stomp" (stock's default, `.data` init at 0x3526E). The local name is probably the classic
  Bluetooth name used for audio, and `SETDACENABLE` the module's audio output.
- **What stock does with the bytes:**
  - SysEx (`F0 … F7`) goes to the same dispatcher as USB-MIDI;
  - CC 0xB0 and PC 0xC0 are handled;
  - received bytes are dropped while no device is connected;
  - TX happens only while connected (`FUN_0000f068` copies up to 256 bytes a pass to the TX DMA).

## v47

- **Settings > MIDI > Bluetooth** (on by default; skey `ble`):
  - Off drives GPIO2_10 low, so the module is off. This is also the way back to the old behaviour: before v47 the
    module stayed off (the boot program leaves the pin low).
  - On powers the module and runs stock's set-up.
- **In:** the same as USB-MIDI. Program change selects presets; the CCs work as in `analysis/midi.md`; MIDI clock
  works if enabled.
  - The parser keeps running status.
  - Real-time bytes are taken anywhere, even inside a message.
  - SysEx is skipped.
  - The module's 0xF5 lines are read for the connection.
- **Out:** what the pedal sends on USB (Settings > MIDI > Send the pedal's changes) is also sent over Bluetooth while a
  device is connected.
- **Status:** `ble=off|start|ready|linked`, `ble_rx`, `ble_tx`, `ble_msgs` (the module's lines) and `ble_err`
  (framing / overrun / ring full). USB `ble at <AT command>` sends one AT command (0xFF, it, 0xFE; ~0.5 s) and
  `ble log` shows the module's last 4 lines, for bring-up.
- **Tests:** `tests/emu_flash.py` 8k checks:
  - the power pin and the set-up bytes and timing;
  - connect / disconnect;
  - the parser (CC, running status, clock inside a message, SysEx and module lines skipped, PC);
  - sending only while linked;
  - turning it off.

  `tests/emu_lcd.py` allows the LPUART5 / pin / clock-gate writes and GPIO2_10.

## On the pedal (v47, 2026-12-08)

- v47 drove the pin the wrong way: `ble=ready` and all 87 set-up bytes sent, but no reply and nothing advertising.
  `ble 0` (pin high) made the module advertise at once: BLE `xx:xx:xx:xx:xx:57` and classic `…:56` (address redacted), both named
  "JME STOMPBOX". The classic side offers Serial Port, A2DP Audio Sink and AVRCP, so Bluetooth audio is real. The
  module also sent 192 bytes right after power-on. v47b fixes the pin.
- v47c's `ble raw` showed the replies, at the right baud: each line is **F5 F4**, text, CR LF (stock's parser
  takes the F4 too). After stock's set-up: `+IND=Enter AT Cmd mode` (0xFF), `OK` (SETBLENAME), `OK`
  (SETLOCALNAME), `ERROR` (SETDACENABLE=1: this module has no such command, stock sends it anyway), `OK=MIDI` (0xFE).
  Before them, the end of its boot text (`...bled`). v47c's parser stopped at the F4, so nothing was read; v47d
  fixes it.
- **v47d works (flashed 2026-12-08):** `ble log` = `OK | OK | ERROR | OK=MIDI` after start. Connected from Linux
  (BlueZ BLE-MIDI, `bluetoothctl connect` the BLE address): `ble=linked`, lines `IND=BLECONNECTED`, `IND=MTU,514`;
  ALSA port "Soran Dual Stomp Bluetooth". Program change 2 sent over it -> preset 2; `preset 1` over USB -> the
  pedal's program change 0 arrived over Bluetooth; disconnect -> `IND=BLEDISCONNECTED`, `ble=ready`.
- The new name applies from the module's next power-on: after one power-cycle it advertises as "Soran Dual Stomp"
  (BLE and classic).

## v48: editing over Bluetooth (the tunnel)

The Manager's USB serial byte stream, carried in SysEx over BLE-MIDI, so every command and upload works unchanged:
`F0 7D 4F 53 <type> <payload> F7` (7D: the non-commercial manufacturer ID, then "OS").

- **04, host → pedal:** bytes, 7-bit packed. Each group is a byte of high bits (bit k = the MSB of the group's byte k),
  then up to 7 bytes. At most 320 bytes after F0 (252 raw bytes a frame). They go to the same line and upload readers as
  USB's (`ble_read_line` / `ble_read_raw`); a command's replies go back the way it came (`out_ble`).
- **02, pedal → host:** text, a piece of what USB would have sent: replies, `ev` events, and the status line once a
  second (USB: 5 a second; skipped while the send ring is too full).
- **05, pedal → host:** credit. The count of tunnel bytes taken (3 × 7 bits, low first, mod 2^21), sent every
  256 taken. The host keeps what it sent minus this under a window: the module's BLE side is faster than the
  115200-baud UART, and nothing else would stop an upload overrunning it.
- The tunnel opens (`ble_host=1`) on the first 04 frame after connecting, and closes on `+IND=BLEDISCONNECTED`.
- Sending goes through an 8 KB ring the UART interrupt empties (TIE), so a long reply doesn't stall the main loop.
  The rings (4 KB in, 8 KB out, 4 KB tunnel) are in the tuner's cached SDRAM: DTCM and OCRAM were full.
- The module is named **"Open Stomp"** (v47: "Soran Dual Stomp"). The Manager's stock-pedal code takes any
  SORAN / JME / STOMPBOX name, and this name tells the custom firmware apart.
- Room for it: the fonts (58 KB) moved out of the app into the resource area at flash 0x60080000 (stock's unused
  "jme3" slot), written by `mkupdate solo` with the app and checked by the flash gate and at boot.
- Status `in4=` gives the four inputs' peaks (SAI1 L/R, SAI3 L/R), to find where Bluetooth audio arrives.

## v48b / v48c: on the pedal

- **v48b:** this computer (paired) reconnected during the set-up; `+IND=BLECONNECTED` ended it after the first name
  command, so the module never got 0xFE (back to MIDI) and the tunnel was dead. The connection is now kept apart from
  the set-up state. On v48b: full set-up, and a `ble log` sent in a 04 frame from Linux (`aseqsend` to the BlueZ
  MIDI port) came back in 02 frames, with the status line once a second.
- **Bluetooth audio** (A2DP sink at the classic address …:56; `bluetoothctl connect`, then `pw-play --target
  bluez_output.07_36_9A_05_1E_56.1`): the module plays into the **second codec's inputs, SAI3 left and right**
  (`in4=`: a −20 dBFS 440 Hz tone at full volume read −28.2 dB on both; silence ~−80). The module logs
  `+IND=AC` / `+IND=A2DP Play`. There is no A2DP source, so the pedal can't send audio to a phone (no recording).
- **v48c:** SAI3's frames go to a ring (`aux_ring`, 256 frames); the DSP interrupt hands the processor each block's
  worth (`audio_aux`), ~16 frames behind (same clock as SAI1: no drift, re-aligned if it strays outside 4..48). The
  app mixes them into both outputs like USB playback: the Playback level, "Playback follows knob", +6 dB
  (`BT_GAIN`), only once the module is set up (its power-on thump is −8.5 dB on SAI3). Settings → Audio →
  "Bluetooth audio" (`bt_audio`) turns it off. Verified on v48c: the tone heard from the outputs.

## v49: Settings and the status bar

Settings → Bluetooth (on / off, Bluetooth audio). The status bar's Bluetooth logo shows while `ble=linked` (a BLE
MIDI connection). An audio-only (A2DP) connection doesn't show it yet: the module's lines for that are
`+IND=AC` and `+IND=A2DP Play` on connecting and playing; what it sends on disconnecting is still to be seen.
On `+IND=BLECONNECTED` the tunnel's consumed-byte count and its input restart, so every host's first credit is 256.

## v49b: the module's real rate

With the Manager on Bluetooth (v49) everything was slow and replies came garbled: the preset list missed P01,
NAM names showed in the preset list, "the pedal didn't answer slots". A capture of the pedal's 02 frames on
the BlueZ port (`aseqdump`) showed why: the module delivered only **~1.8 KB/s** over BLE and dropped the rest.
The text had replies cut and spliced into status lines (`ok loaded 2 Bass Stu_tone=t=590.8 …`), and two
status lines (~2 KB each, one a second) came through in 12 s. It has no flow control the pedal can see.

- The UART interrupt sends only what has been allowed: **1,500 B/s** (`BLE_TX_BPS`), with a burst of up to 64 bytes
  (a MIDI message goes at once). `pump()` counts the allowance from the cycle counter, in the main loop and while
  `put` waits (up to 300 ms) for room.
- Over Bluetooth the status line carries only the fields that changed since the last one sent (`t=` always). The
  whole line goes to a new host and every 20 s, and nothing is sent while the send ring has less than 4 KB free.
  The Manager merges these lines.

## v50: numbered frames and resends (ARQ)

Pacing alone wasn't enough: at any rate the module corrupted or lost 1–10 % of frames (a test of 150 numbered lines:
bad checksums up to 39 a run, whole frames missing). So the pedal's text now goes as

    F0 7D 4F 53 06 <seq 0..127> <text, up to 200 bytes> <a> <b> F7

where a, b are a Fletcher sum mod 127 of the seq and the text. The pedal keeps the last 64 frames (`hist[]`, SDRAM).
The host checks each frame; at the first gap or bad sum it sends `07 <seq>` (resend from there) and drops what follows
until that frame comes again. A seq the pedal no longer holds gets `08 <seq>` (lost: carry on from there). `09`
(host) asks for the next seq; the pedal answers `0A <seq>` behind everything already queued, so the host starts
in step. Host→pedal is unchanged (04, 7-bit packed, with 05 credits).

- v50b: the history doubled as the queue, so a burst of new frames pushed out ones not yet acknowledged and the
  7-bit seq aliased (22 / 150 on the pedal). Now at most 24 frames wait unsent, at most 256 bytes sit in the send
  ring, and a short line joins the last unsent frame (a 100-line list is ~20 frames, not 100).
- v50c: 3,000 B/s (the module kept up at 6,000 in the test, but the Manager's data is bursty). 150 / 150 at
  3,000–6,000 B/s.
- v50d: a resend rewound the send position, and new text then waited behind the whole resend and was dropped after
  300 ms (1,467 dropped bytes in one test). New frames are now counted from the first never-sent one (`h_new`), not
  from the send position; a new frame never takes the slot of one a resend still has to send, and text only joins a
  frame never sent. `ble_txdrop=` counts drops (no longer part of `ble_err=`).

## v51 (review fixes, not yet on the pedal)

- Text goes whole or not at all: `ble_text` waits (up to 300 ms) for room for the whole line first. Cut short, a line
  had no gap for the host to ask about and ran into the next line.
- `ble_tick()` from the 1.5 kHz audio tick tops up the send allowance. With only the main loop calling `pump()`, each
  pass added at most the 16-byte burst: a 15–20 ms pass meant ~1 KB/s.
- Asked for a frame made but no longer kept, the pedal answers `08 <the oldest kept>` and sends from there (it
  skipped to the send position, losing frames it still had).
- A connection resets `host` (a lost DISCONNECTED line left SysEx going to a new device).

## Build 178: Disconnect All

No disconnect command is known: stock has none, and no manual for this command set was found. So `ble_drop` (Settings >
USB and Bluetooth > Connected Devices > Disconnect All, USB `ble drop`) turns the module's power off for 2 s and sets it
up again. `+IND=AC` / `+IND=A2DP Play` count as audio connected and `+IND=AD` as disconnected (AD from stock's use of
it, not yet seen on the pedal). The module gives no device names.

On the Tiny Stomp (build 178): the module says `WLT3266HJ`, `SV:W2_V64.03.04` (`AT+MINFO`; Wi-Linktech, a BK3266; its
AT command list isn't public). Off to ready again: ~4 s. A computer paired for audio connected again (`+IND=AC`) ~2 s
after that. `AT+GETBLENAME` / `AT+GETLOCALNAME` answer `+OK=<name>`.

**The name after a short power-off:** the module wasn't in AT mode yet when the first `AT+SETBLENAME` came (one `OK`
fewer in the log, the old name kept), so build 179 sends it again at the end of the set-up.

## Not yet known or not done

- (Done, see above.) The first test was that `status` shows `ble=ready` a second after start, with `ble_msgs` > 0 if the
  module answers the AT commands (`OK=...` lines). Then connect from a phone (any BLE-MIDI app, or a DAW: the device
  is "Soran Dual Stomp"), check that `ble=linked`, and send a program change.
- If `ble_rx` stays 0, the likely causes are the baud clock (v47 computes it from CSCDR1: 80 MHz PLL3 / 6 or the
  24 MHz oscillator) or the power pin's sense.
- Bluetooth audio (`+IND=AC`, the module's DAC): how its audio reaches the output (analog mix or I2S into the codec) is
  unknown.
- The Manager and the text commands are USB only. A SysEx tunnel for the command channel would make wireless editing
  possible.
- The name is fixed, not a setting.
