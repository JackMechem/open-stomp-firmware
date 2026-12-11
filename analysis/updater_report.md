# DeviceFirmwareUpdater — static RE report

Target: `analysis/extracted/updater/DeviceFirmwareUpdater.bin` (universal JUCE app; analyzed arm64 slice `firmware_re/upd_arm64`).
Firmware: `~/Desktop/Device Firmware Updater 1.1.1_Mac/JME-EN_V1.1.1_modified.bin` (16,168,609 bytes).
Method: Ghidra 12.1.4 headless decompile (`firmware_re/scripts/Decomp.java`, outputs `decomp_out.txt`/`decomp2_out.txt`) + static file reads. **No device I/O performed.**

Key functions: `DfuFileReader::readDfuFileHeader` @0x100001bf0, `HID_Write_Thread::run` @0x100002944, `HID_Write_Thread::startThread` @0x1000039b0, `MainContentComponent::getValidDeviceInfo` @0x10000708c, `getInfoFromVidPid` @0x100007cd4, `scanDevice` @0x100006368, `MainContentComponent` ctor @0x10000d20c, `NuxLibUSBManager::addSupportedVidPid` @0x100135294, hidapi `hid_open_path`/`hid_read_timeout`/`hid_report_callback`.

---

## 1. .bin parsing (CONFIRMED)

`readDfuFileHeader` loads the file into a struct where **file byte 0 = struct+0x18**.

- Reads first 0x23C bytes; checks magic only: `int@0 == 0x2058554E` ("NUX ") AND `int@3 == 0x55464420` (" DFU") → i.e. "NUX DFU". If mismatch, bails (no flash).
- Reads `byte@7` (format version); must be `== 2` to read the full 0x3BC header and proceed. `0`/other → treated as non-v2.
- Section table @0x224, three 12-byte entries {name[4], u32 size, u32 offset}. Reader seeks to TEXT offset and reads TEXT (release notes); parses `[langKey]…[/langKey]` tags for the on-screen version/notes string. If EXTR size == 0x100 it reads 0x100 EXTR bytes into struct+0x3D4 (used later as a post-write delay in seconds; in this file EXTR is zeros → delay 0).
- **The u32@0x10 "checksum" (0xC1579527) is NOT a checksum and is NOT verified here or anywhere.** It is the target USB **VID/PID** packed little-endian: `0x9527` (VID) + `0xC157` (PID). See §2. Verified against the real file: `magic=NUX DFU\x02`, `u32@8=0xF6B6A1`=filesize, `u32@0xC=2`, `u32@0x10=0xC1579527`, name@0x14="JME STOMPBOX DFU", @0x114="SORAN", @0x214="V1.1.0.x", TEXT size 0x589 off 0xF6B018, BINA size 0xF6AC5C off 0x3BC.
- **No CRC/hash/signature algorithm is computed over the file.** The only CRC in the binary is `juce::zlibNamespace::z_crc32` (zlib, used by PNG image loading). No `verify`/`checksum`/`signature` symbols or strings exist.
- Device-name match: header[0x14] ("JME STOMPBOX DFU") and header[0x114] ("SORAN") are compared **only** in `startThread` against the literals "Cerberus" and "NUX" to set an internal mode flag (struct+0x1E8). For this firmware neither matches, so the flag stays 0 (flag only inserts a `nanosleep` after block 2). It is **not** a gate — flashing proceeds regardless. The real device gate is VID/PID (§2).
- **Section actually sent: BINA only** (streamed from file offset 0x3BC, length = BINA size). TEXT = release notes (display only). EXTR = post-flash delay value only. No decryption / bitwise-NOT / transform is applied — BINA bytes are sent verbatim.

## 2. USB identification (CONFIRMED)

DFU-mode match comes from the firmware header: `getValidDeviceInfo` reads `short@0x10`=0x9527 and `short@0x12`=0xC157 and calls `getInfoFromVidPid(VID=0x9527, PID=0xC157)`; if those header shorts were 0 it falls back to the same 0x9527/0xC157, then to 0x3703/0x0001. Mismatch → "Device and firmware do not match".

`NuxLibUSBManager::addSupportedVidPid` (ctor @0x10000d20c) registers hotplug watch list:
- **0x9527 / 0xC157** — primary (matches this firmware's header; DFU mode)
- **0x0483 / 0x5550** — STMicroelectronics VID + PID (an STM32 DFU/bootloader ID; likely a different/legacy mode, not used by the HID path here)
- **0x3703 / 0x0001** — secondary/fallback

HID report sizes: device opened via hidapi (`IOHIDDeviceOpen`); `MaxInputReportSize` read from the device. Input reads capped to **64 bytes** (`hid_read_timeout` clamps to 0x40). Output writes are 64-byte payloads (report ID 0 → 64 bytes sent; report ID ≠ 0 → 65 bytes incl. the ID byte), via `IOHIDDeviceSetReport(dev, type=1 Output, reportID, data, len)`.

## 3. Update protocol over HID (CONFIRMED from `HID_Write_Thread::run`)

Entered after the user clicks Start (device already physically in DFU mode). Sequence:

1. UI event "StepUpdateStart", progress 0%.
2. `hid_open_path` the matched device. Emit "StepFlashWritting" ("Writting flash").
3. Read `imageSize` = BINA size (struct+0x24C) and `postDelay` = EXTR[0] (struct+0x3D4). Disable system idle.
4. Seek the input file to BINA offset (struct+0x250 = 0x3BC).
5. Drain: `hid_read_timeout` in a loop until it returns 0 (flush stale input reports). No handshake/erase/start command is sent — the device is already in DFU mode and the data stream itself begins the write.
6. Read first **540-byte (0x21C)** block from the file.
7. Main loop, `totalBlocks = imageSize / 0x21C`, block index 1..total:
   - Split the 540-byte block into **9 HID Output reports** (sub-index 0..8), ~60 data bytes each, carried in a 64-byte report (report-ID byte = sub-index). Each report sent with `IOHIDDeviceSetReport(…, type=Output, …)`.
   - **Per-report retry: up to 5 attempts** on non-zero return; still failing → abort to close/fail.
   - Between reports, checks the device-removal flag (hidapi struct+0x10/`+2`); if set → abort.
   - (If mode flag 0x1E8==1 and block==2, a `nanosleep` is inserted — not active for this firmware.)
   - After the 9 reports, read the next 540-byte file block; update progress = block/total %.
   - Continue while file read ≠ 0 and block ≤ total.
8. On completion: close device, re-enable idle. Success → emit "progressStepUpdateFail"→"…Finish" success path (UI "Device successfully updated"). Failure → optional wait `postDelay*1000 ms`, emit StepUpdateFinish/fail (UI "Update failed").

**No address/offset is ever sent to the device.** The host streams BINA sequentially; the device's own DFU bootloader decides placement. **No per-block application ACK is read** — flow control relies solely on `IOHIDDeviceSetReport` return codes and the removal flag. **No erase command** (whole-chip or ranged) is issued by the host; erase, if any, is device-side/implicit.

Separately, `scanDevice` issues a device-info/query command: Output report, ID 0, payload byte `0x56`, 64 bytes, then `hid_read_timeout(…,500ms)` and extracts an ASCII string from response offset +4 (shown as the connected device name/version). This is a status query, not a flash transfer.

## 4. Signature / checksum verification (CONFIRMED)

- The updater performs **no** signature or checksum verification of the firmware file (no CRC/hash computed; the 0x10 field is VID/PID).
- The protocol sends **no** trailing CRC/hash/commit/verify command and **waits for no verify result** from the device. The only post-stream action is an optional fixed delay (EXTR value, =0 here) before showing success.
- Whether the *device* itself validates the image (bootloader-side CRC/signature) cannot be determined from the host app; the host neither sends nor checks one.

## 5. Read-back / dump capability (CONFIRMED: NONE)

There is **no flash read/dump command**. The only inbound traffic is: (a) the `0x56` info-query reply (a short name/version string), and (b) report draining before the write. Flash contents are never requested or returned. **A backup cannot be made with this tool.**

## 6. Bootloader-region writes (CONFIRMED: no explicit addressing)

The host never transmits a destination address — BINA is streamed as an opaque sequential blob. Therefore:
- The updater cannot *deliberately* target a bootloader or sub-application address; there are no address fields to set.
- Where the bytes land (application base vs. bootloader) is entirely controlled by the device's resident DFU bootloader. If that bootloader maps offset 0 of the stream to its own region, a crafted image could reach it — but that is a device-firmware property, outside this app.

---

## Risk-relevant summary
- Host does **no** integrity/signature check on the .bin; magic "NUX DFU" + `byte@7==2` + VID/PID match (0x9527/0xC157) are the only gates. Name fields are cosmetic.
- Flashing = verbatim sequential stream of the BINA section (from file 0x3BC), 540-byte blocks → 9×64-byte Output reports, 5 retries/report, no addressing, no erase command, no ACK, no final verify.
- **No read-back → no backup possible via this updater.**
- Brick risk is governed by the on-device bootloader (does it validate images? can it be overwritten by a sequential stream?), which this static analysis of the host cannot answer. The host offers no safety net (no verify, no address guard, no backup).
