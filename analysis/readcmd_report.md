# Host-reachable read / bootloader-entry paths in the STOCK firmware

Scope: pure static analysis of files already on disk (no device I/O; the connected pedal was not touched).
Targets: `../fw/r_app1_master.c` / `app1.elf` / `app1_master.bin` (app "master"), `../fw/r_app2_jme3.c` / `app2*.{elf,bin}` (app "jme3"), `../fw/r_m_dfu.c` / `m_dfu.bin` (HID DFU loader). Cross-checked against the raw `.bin` images with a byte scanner.
Tags: **[C] CONFIRMED** = shown in decompiled code and/or binary bytes. **[H] HYPOTHESIS** = inference.

Which app runs is chosen by "BOOT JME=n" in the per-unit config at 0x60010000; both apps were analysed. **The SysEx protocol code in app1 (master) and app2 (jme3) is structurally identical** (same framing builders, same dispatcher, same transfer helpers at different addresses), so unless noted a finding applies to both.

---

## BOTTOM LINE (answers Q5 first)

| Goal | Possible with no hardware / no flashing? | How | Confidence |
|---|---|---|---|
| (a) Read boot region 0x60000000–0x6003FFFF | **YES** | SysEx "chunk read" with an unbounded host offset (below) | **[C]** code path is unambiguous; **[H]** untested on HW (not tested per instructions) |
| (b) Read whole 16 MB QSPI 0x60000000–0x60FFFFFF | **YES** | same primitive, sweep the offset | **[C]/[H]** as above |
| (c) Read the AT45 DataFlash (512 KB SPI) | **NO** | it is not memory-mapped; reachable only via the LPSPI driver, which no host command drives with an address | **[C]** |
| (d) Enter a RAM-load / ROM serial-downloader mode | **NO path in these images** | no reset of any kind, no ROM API, no SRC/boot-config write exists in app1/app2/m_dfu | **[C]** |

**Headline [C]:** both apps contain a generic memory-read primitive reachable from the USB-MIDI / BLE-MIDI SysEx interface. The "chunk read" helper copies `memcpy(reply, BASE + offset, size)` where `size` is clamped to ≤ 0x88 (136) bytes **but the 32-bit `offset` is taken verbatim from the host payload and is never bounded**. `BASE` is a fixed RAM address, so `BASE + offset` (32-bit wrap) can address anything, including memory-mapped QSPI flash at 0x60000000. It is **read-only** (the matching write helper *is* bounded to a 0x2000 buffer), so it cannot write or erase memory. This is exactly what a backup needs.

**Headline [C]:** there is NO software path to reboot into the i.MX RT ROM serial downloader or any RAM-load mode. No `AIRCR`/`0x05FA0004`, no SRC (0x400F8000) register access, no ROM API tree use (0x0020001C), no watchdog, no self-reset instruction, and no "enter DFU" command anywhere in app1, app2, or m_dfu. Entry to m_dfu is a power-on decision made by the first-stage loader at 0x60000000 (not present in these files; the documented both-footswitches combo).

---

## Q1. The SysEx command dispatcher(s)

### Framing and classifier [C]
- Reply builder `app1 FUN_0000a0dc` writes `F0 00 21 7A <b>`; full builders `FUN_00005248` / `FUN_000052d4` emit `F0 00 21 7A 70 <cmd> <dir> <payload…> F7`. (app2: `FUN_...` at r_app2 lines 20838/20874.)
- Incoming classifier `app1 FUN_0000a1b8`: requires `F0`, then `00 21 7A` (manufacturer, `0x21='!' 0x7A='z'`) and returns the next byte; it also recognises a second family `F0 4E 55 58` ("NUX"), used only for BLE-module AT replies (see Q4).

### Top-level handler `app1 FUN_0000a1f2` [C] — switch on the byte after `7A`
| byte after `00 21 7A` | meaning | host message |
|---|---|---|
| `0x00` | firmware version reply (builds a `…7A 10 …` reply) | `F0 00 21 7A 00 F7` (documented) |
| `0x40` | **device-state/info reply** (reads RAM state at 0x200101f4+0x1c; replies as cmd `0x10`) — **not in the known short-request list** | `F0 00 21 7A 40 F7` [C], benign (returns fixed state fields) |
| `0x60` | product reply | `F0 00 21 7A 60 F7` (documented) |
| `0x70` | **the main command dispatcher** → `FUN_00006a78(buf, len, cmd=byte[5], dir=byte[6])` | `F0 00 21 7A 70 <cmd> <dir> …` |
| `0xF0` | NUX/AT family return | handled via `FUN_0000a254` |
| other | 6-byte NAK/ack | — |

### Main dispatcher `app1 FUN_00006a78` [C]
```c
if (dir == 1) h = *(code**)(0x20010cbc + cmd*9 + 0x489);   // write handler
else          h = *(code**)(0x20010cbc + cmd*9 + 0x485);   // read  handler
if (h == 0) h = 0x5681;                                     // default/NAK
(*h)(buf, len, replyctx);
```
A per-command table of 9-byte entries `{u32 read_handler, u32 write_handler, u8 flag}` indexed by `cmd` (0..~0x7f), with separate read/write handlers. app2 is identical with table base `0x20010510` (`r_app2_jme3.c:13211`, `cmd*9 + 0x20010510`).

**Limitation [C/H]:** the handler table lives in SRAM and is produced from an IAR-LZ77-compressed `.data` initialiser decompressed at boot (no runtime registrar writes it; no `*9` store exists outside the dispatcher). It therefore cannot be dumped as function pointers from the static image without reproducing IAR's LZ77. I could not emit a byte-exact cmd→function table purely statically. What I *can* confirm: the dispatch mechanism above; and every command that uses the 8-in-7 packed bulk transfer (the only commands relevant to reading memory), by finding all callers of the unpacker `FUN_000053a6` and of the transfer helpers. The documented command set (0x09,0x0B,0x0C,0x10,0x12,0x14,0x15,0x16,0x18,0x19,0x1B,0x58,0x6F,0x7E) is consistent with the code; I found **no additional dangerous command id** beyond the read-direction behaviour and the 0x40 short query noted above. [H] that the table contains nothing else dangerous.

### Bulk-transfer handlers (the security-relevant ones) [C]
Callers of the unpacker `FUN_000053a6` / transfer helpers in app1:
- `FUN_00005b08` / `FUN_00005b90` — preset / edit-buffer transfer, chunk size 0x62 (cmd **0x0B/0x0C**).
- `FUN_0000af88` (write dir) / `FUN_0000b06a` (read dir) — **user AMP (cmd 0x58)**, chunks 0x2000 / 0x1000 / 0x80.
- `FUN_0002e6be` (write) / `FUN_0002e6fe` (read) — **IR (cmd 0x10)**, chunk 0x2000, RAM buffer 0x20002974.

All of them call the **shared** read helper `FUN_000053d0` and write helper `FUN_00005448`. app2 equivalents: read `FUN_0000a4e2`, write `FUN_0000a554`, callers at `r_app2_jme3.c:13043` (preset) and `:21338` (AMP/IR).

---

## Q2. Handlers that read flash / memory from a host-supplied field

### 2a. The arbitrary read primitive — `app1 FUN_000053d0` / `app2 FUN_0000a4e2` [C]
```c
memcpy(hdr, payload, 0xC);                 // hdr = payload[0..0xB]
if (*(int*)(payload+4) == 0) total = param4;   // only on the FIRST chunk (offset==0)
size = 0x88;
if (total < 0x88)            size = total;
if (total - offset < size)   size = total - offset;      // offset = payload[4..7]
memcpy(stack, BASE + *(int*)(payload+4), size);          // <-- BASE + host offset, UNCHECKED
pack_8in7_and_reply(..., size + 0xC);
```
`FUN_00004dd8` / `FUN_00001d90` are plain `memcpy` [C]. The clamps limit only `size` (≤0x88) using host-supplied `total` and `total−offset`; **nothing bounds `offset` against the real buffer length**. For any `offset ≠ 0` the handler trusts both `offset` (payload bytes 4–7) and `total` (bytes 8–11). `BASE` is a fixed RAM buffer:
- cmd 0x58 read: `BASE = 0x20023b2c` (app1), via `FUN_0000b06a` cVar1==0.
- cmd 0x10 (IR) read: `BASE = 0x20002974`.
- cmd 0x0B/0x0C read: preset RAM buffer.

Because `BASE + offset` is 32-bit pointer arithmetic, choosing `offset = TARGET − BASE` returns 0x88 bytes from any `TARGET`. Reaching memory-mapped QSPI at 0x60000000 needs `offset = 0x60000000 − 0x20023b2c = 0x3FFDC4D4` (fits as a positive int). The boot region 0x60000000–0x6003FFFF and the whole 16 MB are memory-mapped and readable this way. **Read-only** (memcpy *from* memory into the reply); no side effect on flash.

Caveat for a backup: offsets that land in the peripheral window (0x40000000–0x4FFFFFFF) could hit read-clearing status/FIFO registers and disturb the running app. A safe backup restricts the swept range to 0x60000000–0x60FFFFFF (and, for ITCM/RAM, 0x00000000 / 0x20000000).

### 2b. The write path IS bounded [C]
`app1 FUN_00005448` / `app2 FUN_0000a554`: `if (param4 < host_total) return 0xFF;` with `param4 = 0x2000`, and for `offset ≠ 0` it computes `size = total − offset` and bails if negative — so `offset < total ≤ 0x2000`. Writes are confined to the 0x2000 staging buffer; there is **no arbitrary write/erase via this interface**.

### 2c. User-AMP / IR record reads (the "intended" read-back) [C]
- cmd 0x58 sub-commands actually handled: write dir — `0x01` data chunk (0x2000), `0x03` write info (0x80), `0x06` delete/erase (`FUN_0000af88`); read dir — `0x00` read 0x2000 sample data, `0x02` read 0x80, `0x04` read 0x80 info (`FUN_0000b06a`). So the read sub-commands `0x00`/`0x02` (return the model/sample data and header) are **beyond the documented "1/3/4/6"** — user-AMP content can be read back. Slot index is **bounds-checked**: `slot < count@[0x20010b88+0x1d]`; address `0x60ec0000 + slot*0x3000`. Within intended use this cannot reach the boot region.
- cmd 0x10 / 0x09 IR: same shape, base `0x60e40000 + slot*0x3000` (`FUN_0000b3cc`, `FUN_0000b30c` iterates 10 slots). Read-back of the 0x2000 IR sample exists (`FUN_0002e6fe`). Bounded to the IR region.
- All intended flash erase/program calls (`FUN_0000be94` erase, `FUN_0000bfac` program) take `region_base + slot*0x3000` with region bases ≥ 0x60E40000 — far above the boot area. No app erase/program targets < 0x60040000 [C]; the apps hold no 0x60040000 literal (consistent with `../fw/firmware_report.md`).

The **unbounded** reach is solely via 2a (the raw offset), not via the intended slot indexing.

---

## Q3. Reboot into ROM downloader / RAM-load mode — NONE [C]

Binary scan of all three `.bin` images (LE literal-pool constants):

| constant | app1 | app2 | m_dfu |
|---|---|---|---|
| AIRCR 0xE000ED0C | 0 | 0 | 0 |
| reset key 0x05FA0004 / 0x05FA0000 | 0 | 0 | 0 |
| SRC base 0x400F8000 / SRC_GPR 0x400F8020 | 0 | 0 | 0 |
| ROM API tree 0x0020001C | 1 (unaligned→data) | 1 (unaligned) | 1 (unaligned) |

- No `NVIC_SystemReset`, no AIRCR write, no SRC_SCR/SRC_GPR/SRC_SBMR access, no `runBootloader`/ROM API call. The single `0x0020001C` hit in each image is at a non-4-aligned offset (0x1fefd / 0x198cd / 0xe305) → coincidental data bytes, not a used literal.
- No WDOG (0x400B8000/0x400BC000) access → no watchdog-forced reset.
- Apps never write the boot-config at 0x60010000 — it is **read-only** in both (`FUN_0000d178`: `strncmp` of "BOOT JME=1/2/3", then read config fields at 0x60010060). So no host command can set a "boot to DFU" flag for the first stage to act on.
- Hand-off to m_dfu: both apps *copy* the staged m_dfu image to 0x60020000 at boot if it differs (`app1 FUN_000076b0`; literal 0x60020000 present, aligned) but contain **no branch/jump** to it (confirmed: 0x60020000 appears only as a copy target). Entry into m_dfu is therefore a power-on first-stage decision (not in these files).
- Consequence: even a hypothetical "enter update mode" command could not reboot the MCU — the running app has no reset capability at all.

---

## Q4. Other host-reachable interfaces

- **USB (apps):** USB-MIDI (+ USB-Audio) class. m_dfu's device descriptor is present at `m_dfu.bin:0xE900` with the DFU-mode VID/PID 0x9527/0xC157 [C]. The HID DFU interface belongs to **m_dfu only**; the running app does not expose it. No vendor-specific or HID command interface was found in the apps, and there is no USB control/vendor request handler beyond the MIDI/Audio classes [C/H].
- **Debug console (LPUART):** `fsl_lpuart.c` / `fsl_debug_console` present for *output* (printf). No `GetChar`/`scanf`/line-reader → the console does **not** accept input commands [C].
- **BLE AT path:** the AT strings (`AT+GETBLENAME`, `AT+MINFO`, `AT+RESET`, `AT+SETBLENAME=`, `AT+SETLOCALNAME=`, `AT+SETDACENABLE=`) are commands the MCU **sends to** an external BLE module; `FUN_0000a254` only parses the module's unsolicited `IND_…`/`OK` replies. `AT+RESET` resets the BLE module, not the MCU. This is not a host→MCU command channel; host BLE traffic is BLE-MIDI into the same SysEx dispatcher [C].
- **Factory/test/debug mode:** no "factory", "test mode", "debug", "engineer", "calibrat", "diag", "service", "backdoor" strings exist in either app image [C]. No key/footswitch runtime combo that resets or enters a service mode was found (the only footswitch-boot logic is the first stage, outside these files).

---

## Q5. Exact bytes, confidence, risk

### (a)+(b) Read the boot region / whole 16 MB — the "chunk read" primitive
A single crafted SysEx message returns 0x88 (136) bytes from `BASE + offset`. Using **cmd 0x58, read direction**, `BASE = 0x20023b2c` (app1 "master"):

Unpacked payload (before 8-in-7 packing), 12-byte header + don't-care body:
```
[0]  = 0x00            status (must be 0)
[1]  = slot            a VALID slot, e.g. 0x00 (checked slot < count@0x20010b88+0x1d)
[2]  = 0x00            sub-command = read sample data
[3]  = 0x00
[4..7]  = offset  (LE) = TARGET - 0x20023b2c   e.g. 0x3FFDC4D4 for TARGET=0x60000000
[8..11] = total   (LE) = offset + 0x88
```
On the wire the whole thing is 8-in-7 packed into:
```
F0 00 21 7A 70 58 00  <8-in-7(payload)>  F7
```
Sweep `offset` in steps of 0x88 across `0x3FFDC4D4 .. 0x3FFDC4D4 + 0x1000000` to dump 0x60000000–0x60FFFFFF (boot region is the first 0x40000). The device replies with cmd `0x58`, dir `2`, 8-in-7-packed data; the reply echoes the header so the host can re-order. The preset read (cmd 0x0B/0x0C, chunk param 0x62) and the IR read (cmd 0x10, `BASE=0x20002974`) are alternative entry points to the same helper.
- **Confidence:** [C] the code path (unbounded offset → `memcpy` from `BASE+offset` → packed reply) is unambiguous and identical in both apps. [H] exact packing/field order of the header vs. the first data byte, and real-hardware behaviour — **not tested** per instructions. Validate the field offsets against one known-content read (e.g. `offset` landing inside the user-AMP buffer) before trusting a full dump.
- **Risk:** **read-only.** The write helper is separately bounded and cannot be driven out of its 0x2000 buffer, so this cannot write or erase anything. Only operational risk: sweeping into the peripheral window (0x40000000–0x4FFFFFFF) may read-clear status registers and disturb audio/USB — **keep the swept range inside 0x60000000–0x60FFFFFF** (and RAM/ITCM if wanted). No erase/program is invoked on the read path.

### (c) AT45 DataFlash — not reachable without hardware [C]
The 512 KB Adesto AT45DB041E is on LPSPI (regs at 0x40394000), not memory-mapped. The chunk-read primitive reads only the CPU address space; it cannot reach the AT45 contents. No SysEx command drives LPSPI reads with a host address. To back up the AT45 you would need a custom command or SWD — outside the no-hardware constraint.

### (d) RAM-load mode — not possible from these images [C]
See Q3. No reset, no ROM API, no boot-config write. Recovery into a RAM loader requires the ROM serial downloader (SDP) entered via hardware (BOOT_MODE pins / fuses) or SWD — not reachable from the host through the stock firmware.

---

## Summary
- You can back up the **entire 16 MB QSPI flash, including the un-updatable boot region 0x60000000–0x6003FFFF**, over USB-MIDI (or BLE-MIDI) with no hardware and no flashing, using the stock firmware's own chunk-read handler and an out-of-range offset. [C] mechanism; verify field layout on a small known read first; **not tested here**.
- It is **read-only** and cannot brick the device by writing/erasing (the write helper is bounded). Confine the offset sweep to the 0x60000000 flash window to avoid read-sensitive peripheral registers.
- You **cannot** read the AT45 DataFlash or enter a RAM-load / ROM-downloader mode through the stock firmware — those need SWD or the hardware boot pins.
- There is **no** command that reboots the pedal into DFU; m_dfu is entered only by the power-on first-stage loader (documented both-footswitches combo), which is not in the updater image.
