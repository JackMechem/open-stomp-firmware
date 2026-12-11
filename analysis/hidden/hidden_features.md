# SORAN Dual Stomp Lite (JME-02) — hidden-feature / modded-update hunt

Pure static analysis of files on disk. No device touched, updater not run.
Tags: **[C]** CONFIRMED (bytes / decompiled code shown) · **[H]** HYPOTHESIS.

Scope: both apps (master @image 0x0, jme3 @image 0x40000) and m_dfu. Image offset = flash − 0x60040000. For app1 (master) a code address == image offset. For app2 (jme3) code address == image offset − 0x40000.

Prior reports (`firmware_report.md`, `updater_report.md`, `readcmd_report.md`) were read; this report does not re-derive their results, it builds on them.

---

## 0. HEADLINE — the IAR LZ77 .data was decompressed [C]

The interesting content (command-handler table, config defaults, name strings) is not plaintext in flash; it is one IAR-LZ77 block decompressed to RAM at boot. **Both blocks are now fully recovered**, verified by exact decompressed-length match.

IAR init table (`__iar_data_init3`, found by tracing the reset handler):

| | init table | LZ77 entry (fn) | compressed src | dest | decompressed size | verify |
|---|---|---|---|---|---|---|
| app1 master | 0x3068c–0x306d8 | 0x306bc → `FUN_0002c42e` (0x2c42e) | **image 0x30c58, len 0x60b0** | RAM 0x20000000 | **0x1706a (94314)** | exact ✓ |
| app2 jme3 | 0x28b74–0x28bb8 | 0x28b9c → fn 0x2468e | **image(file) 0x29138, len 0x602c** | RAM 0x20000000 | **0x16156 (90454)** | exact ✓ |

The scheme is IAR's position-independent segmented LZ77 (control byte: low 2 bits = literal run, high nibble = match length, bits 2–3 = distance-high, all with byte-extension escapes). A from-scratch Python reimplementation (`iar_lz77_decompress.py`) reproduces both blocks to the exact expected byte count.

Artifacts in this directory:
- `app1_data_decompressed.bin` (94314 B) / `app2_data_decompressed.bin` (90454 B) — the RAM image at 0x20000000; decompressed offset = RAM address − 0x20000000.
- `iar_lz77_decompress.py`, `parse_cmdtable_app1.py`, `parse_cmdtable_app2.py`.

Most of the block is DSP float tables; the identity/UI strings and the command table live in the back half.

---

## 1. The full SysEx command table [C]

Recovered as real function pointers from the decompressed RAM image.

- app1 dispatcher `FUN_00006a78`: read handler = `*(0x20010cbc + cmd*9 + 0x485)`, write = `+0x489` → entry `{read:4, write:4, flag:1}` at decompressed offset `0x11141 + cmd*9`.
- app2 dispatcher `FUN_0000b018`: base `0x20010510`, entry `{flag:1, read:4, write:4}` (read at `+1`, write at `+5`).
- Valid range is **cmd 0x00–0x7f** (entries ≥0x80 are float data past the table). Null/`STUB` handlers fall through to the NAK stub (`FUN_00005680` app1 / `0xa682` app2), which just emits a `70 … 7F 02` ack.

Documented set (per task): `{00,09,0B,0C,10,12,14,15,16,18,19,1B,40,58,6F,7E}`.

**app1 (master) populated commands** (R/W = real handler, `-` = NAK stub):

| cmd | read | write | note |
|---|---|---|---|
| 03 | FUN_005786 | FUN_0000570a | **UNDOCUMENTED** — global 3-byte param R/W (see §7a) |
| 06 | – | FUN_005814 | **UNDOCUMENTED** — preset copy-with-swap (write) |
| 07 | – | FUN_0058e8 | **UNDOCUMENTED** — preset copy (write) |
| 09 | FUN_02e782 | FUN_02e73a | IR-slot variant |
| 0a | FUN_0058e8+0xac | – | **UNDOCUMENTED** — preset read variant |
| 0b | FUN_005b08 | FUN_005b90 | preset transfer (has the 99 cap, §4) |
| 0c | FUN_0058e8+0x1b2 | – | preset read |
| 0d | FUN_005b90+0x156 | FUN_005b90+0x224 | **UNDOCUMENTED** — preset read/write variant |
| 10 | FUN_02e6fe | FUN_02e6be | IR transfer |
| 12 | FUN_005e92 | FUN_005e92+0x32 | config R/W |
| 14 | FUN_005f20 | FUN_005f20+0x138 | **settings struct** R/W (§2) |
| 15 | FUN_005f20+0x260 | FUN_005f20+0x1f8 | settings |
| 16 | – | FUN_02e674 | IR-related write |
| 18 | FUN_005f20+0x2e8 | FUN_005f20+0x38e | settings |
| 19 | FUN_006328 | FUN_006328+0xb8 | state R/W |
| 58 | FUN_00b06a | FUN_00af88 | user-AMP transfer (the unbounded-offset read primitive) |
| 6f | FUN_006328+0x114 | FUN_006328+0x1bc | state R/W |
| 72 | FUN_00670c | FUN_0068e6 | **UNDOCUMENTED** — drum-pattern config R/W (§5) |
| 75 | FUN_006680 | FUN_0000655c | **UNDOCUMENTED** — drum/tempo config R/W |

Slots 08, 11, 57, 7f are reserved-but-NAK (defined, null handlers). 7e is empty.

**app2 (jme3) has the identical command set** (same cmds present, same undocumented ones 03/06/07/0a/0d/72/75) at its own addresses — verified with `parse_cmdtable_app2.py`. No command is exposed by one app and not the other. [C]

**Undocumented commands beyond the documented set + the known 0x40 query: `0x03, 0x06, 0x07, 0x0a, 0x0d, 0x72, 0x75`.** None are a "backdoor" — they are fully-implemented handlers the official editor apparently doesn't use (preset copy/move, a global param, drum config). They are **immediately usable from open-stomp-manager with no patch** (just send the SysEx) — this is the most directly useful result for your project. All read paths share the same clamp-size/unbounded-offset shape as cmd 0x58 (prior `readcmd_report`), so treat offset fields carefully.

---

## 2. Feature gates / hidden toggles [C mechanism / H semantics]

- **Settings struct, RAM 0x20010304**, read/written by cmd 0x14 (`FUN_005f20`) as a 16-byte 8-in-7-packed blob (decompressed-data copy is all-zero → filled at runtime from config). This is exactly the place a "toggle the UI never exposes" would live. Identifying an individual dormant bit requires UI-side RE that was out of budget; flagged as **[H]** target, not a confirmed gate.
- **`BOOT JME=n` (n=1/2/3) at flash 0x60010000** is the real top-level mode selector, parsed by `FUN_0000d178` (compares templates at image 0x30594). This unit reads **`BOOT JME=2`** (confirmed in the 16 MB backup at file 0x10000). The first-stage loader (not in any analysed file) uses it to pick master vs jme3. **This block lives in the reserved region 0x60000000–0x6003FFFF, which is NOT in the update image — a modded type-4 update cannot change it.** Not unlockable by our rules.
- **No "pro/advanced/unlock/license/demo/trial/lock/activate/premium" logic or strings exist in any image** (master, jme3, m_dfu, or the 16 MB flash). [C] There is no licensing/feature-gate scheme to flip.

---

## 3. Hidden modes / screens / key combos [C: none found]

- **No** `factory / test / debug / engineer / calibrat / diag / service / developer / backdoor / secret` strings anywhere (decompressed .data of both apps, all `.bin` images, 16 MB flash). [C]
- No boot-time or runtime footswitch/button combo that enters a special state exists in app1/app2/m_dfu. The only special entry is the documented both-footswitches→DFU, which is decided by the first-stage loader (not in these files). [C, consistent with prior reports]
- `fsl_debug_console`/LPUART are output-only (printf); no `GetChar`/line reader → **no debug-UART command parser**. [C]
- m_dfu's only inbound commands are the `'V'` version query and the 9-report record assembler (prior `firmware_report`); no hidden m_dfu command. [C]

---

## 4. Artificial limits that a patch could raise [C]

| limit | value | where (app1 image offset) | instruction | modded-update patchable? |
|---|---|---|---|---|
| **Presets** | 99 (index ≤ 98) | **0x5b28** | `cmp r0,#0x62` (byte 0x62 @ 0x5b28) in `FUN_00005b08` cmd 0x0b | **YES** — type-4 app data, far from staging block. Risky: factory bank is only 99×0x80 records at 0x60140000; higher indices read past the bank. |
| **IR slots** | 10 | **0xb328** | `cmp r4,#0xa` (byte 0x0a @ 0xb329) in `FUN_0000b30c` (header copy loop, base 0x60e40000 stride 0x3000) | **YES (partial)** — one of several `#0xa` sites; IR region has room (10×0x3000 ends 0x60e5e000; user-AMP starts 0x60ec0000 → ~34 slots of headroom), but the RAM header buffer 0x2001c81c (10×0x24) and the default count byte must also be raised. Multi-site patch. |
| **User-AMP slots** | 10 | FUN near 0xb252/0xb30c family, base 0x60ec0000 | analogous `cmp #0xa` loops | **YES (partial)**, same caveats. |
| default slot-count byte | 0x0a | **decompressed 0x10ba5** (RAM 0x20010ba5) | in the LZ77 .data init | Only via re-compressing the LZ77 block — not a clean single-byte flash patch. Note: runtime code treats `0x20010b88+0x1d` as a live *count of stored items* (incremented on add), so this default is a seed, not a hard cap. |
| preset/edit chunk size | 0x62 bytes | 0x5b38/0x5b44 etc. | `movs r2,#0x62` | do NOT confuse with the preset-count `cmp #0x62` at 0x5b28 — this is the record size. |

- The **IR tap count ("plays first 384/512 taps")** could NOT be isolated to a single clean constant in the budget. The 0x200/0x180 constants that turned up are audio-DMA frame sizes (`FUN` around image 0x2200) and BLE-MIDI packet sizes (`FUN_00016b7e` returns 0x178/0x180/0x188), **not** IR taps. What is confirmed: each IR slot stores a **0x2000-byte payload** (`FUN_0000b32e` erases 3×0x1000 and programs 0x24 header + 0x2000 data at 0x60e40000 + slot*0x3000). The tap/length limit, if it is an app constant, is inside the convolution DSP and needs a dedicated pass. **[H]**
- Looper length / drum-pattern count / sample-rate options were not found as app-region scalar caps in this pass (drum data is reached via cmd 0x72, §5). **[H]**

app2 (jme3) holds the same caps at its own offsets (image base 0x40000); patch both apps if the unit can run either.

---

## 5. Dormant content [C/H]

- **Drum machine**: `FUN_00670c` (cmd 0x72) reads a drum struct at RAM 0x20014958 with sub-command 0–8 selecting blocks at +0x104/+0x144/+0x184/+0x1c4 and buffers 0x2001495c / 0x200149dc. `user\drum\metro.c` is in the build. The data region 0x60240000 (image 0x200000) holds int16 PCM (drum/metronome samples, per prior report). Drum patterns are addressable via cmd 0x72/0x75 — a candidate for more patterns than the UI lists, but the pattern *count* cap wasn't isolated. **[H]**
- **`GUNS&ROSES`** string (app1 decompressed 0x16a24, app2 0x15cbc) — an isolated leftover (a groove/style label or dev placeholder), not referenced by nearby tables. Easter-egg/leftover. **[C it exists / H meaning]**
- **Audio routing labels** present in both apps: `UAC IN`, `UAC OUT`, `OUT-L/R`, `AUX-L/R`, `DRUM`, plus 14 blank `-------` slots — a USB-Audio-Class routing matrix with empty (dormant) entries. **[C]**
- **`USER AMP 01`** single template string — user-amp naming.
- No extra languages or unused font/asset tables were identified as *selectable-but-hidden*; the big low-entropy regions (prior report) are UI bitmaps/fonts and DSP IR floats.

---

## 6. app1 (master) vs app2 (jme3) differences [C]

They are **near-identical builds**: same identity strings (`JME-01`, `Soran Dual Stomp`, `V1.1.1`, build tag `202305180101`), same SysEx command table, same undocumented commands, same caps, same drum/audio content. The only material differences are addresses and the preset-bank base each uses (jme3 0x60140000, master 0x60148000, per prior report). **Neither app exposes a feature the other hides.** The two-app arrangement is redundancy / A-B selection via `BOOT JME=n`, not a feature tier. [C]

---

## 7. Easter eggs / dev strings / build flags / URLs / credentials [C]

- **Build path**: `Y:\Studio\GIO\JME\JME\{master,jme3,m_dfu}\...` (IAR project; many `fsl_*.c` driver asserts). Developer tag "GIO". [C]
- **Internal product id is `JME-01`** even though the device markings / backup are **JME-02** — a stale ID string in both apps. [C]
- Build/serial tag **`202305180101`** (2023-05-18). [C]
- **AT commands (MCU→BLE module, not host-reachable):** `AT+SETBLENAME=`, `AT+SETLOCALNAME=`, `AT+GETBLENAME`, `AT+MINFO`, `AT+RESET`, **`AT+SETDACENABLE=1`**. The DAC-enable string exists only in the `=1` form. [C]
- **(a) 3-byte global param — cmd 0x03** (`FUN_005786` read / `FUN_0000570a` write): reads/writes bytes at RAM `*(0x200101f4)+0x43/0x44/0x45`. Bytes 0x44/0x45 are combined as a 14-bit value elsewhere (`(b45) | (b44)<<7`, image 0x1756) — most likely a global tempo/tap value; 0x44 also doubles as a dirty flag. Undocumented but benign R/W. [C mechanism / H meaning]
- **No URLs, no credentials, no tokens, no passwords** anywhere. [C]
- `D4 00 50` "CSF-looking" hits are inside PCM data (prior report) — not crypto. No secure-boot/crypto constants exist. [C]

---

## Ranking — cool/useful AND actually achievable

1. **Undocumented SysEx commands 0x03 / 0x06 / 0x07 / 0x0a / 0x0d / 0x72 / 0x75 — [C], NO PATCH NEEDED.** Already live in both apps. Preset copy/move (06/07), preset read variants (0a/0c/0d), a global param (03), and **drum-pattern config R/W (72/75)**. Directly wire these into open-stomp-manager. Highest value, zero risk, no flashing.
2. **Full decompressed RAM image + command table — [C].** Enables building correct packets for every command (documented and not) and is the base for any further RE. Artifacts saved here.
3. **Preset cap 99 → raise via 1-byte patch at image 0x5b28 (`cmp #0x62`) — [C], patchable, risky.** Stays in type-4 app data, outside the m_dfu staging block. Storage-limited beyond 99; test carefully.
4. **IR / user-AMP slot cap 10 → `cmp #0xa` at image 0xb328 (+ sibling sites and RAM buffer sizes) — [C], partially patchable.** Region has headroom; needs a coordinated multi-site patch, so medium effort/risk.
5. **Settings-struct hidden bits (cmd 0x14 @ 0x20010304) — [H].** Plausible hidden toggles; needs UI-side RE to confirm which bits do anything.
6. **Drum-pattern / IR-tap count caps — [H], not isolated.** Reachable data, cap constants not yet pinned; a focused DSP pass could find them.

Not achievable by a modded update: `BOOT JME=n` and all name/unit config (reserved region, not in the image); there is no license/feature-gate to flip; no reset-to-DFU or ROM-loader path (prior reports).

### Patch-safety notes (so `tools/safety_check.py` passes)
- All app-region offsets above are type-4 image data and are **far below the m_dfu staging block [image 0x140000,0x150000)** — do not touch that block (app copies it unvalidated over the real DFU at boot).
- Never emit type-2 records (they hit the 0x60010000 config).
- Patch the **same logical constant in both app1 (image ≥0x0) and app2 (image ≥0x40000)** since either may run.
- No host or device checksum covers the image (prior reports), so a raw byte edit needs no fix-up — but map image offset → file offset through the 0x21C-record framing: `file_off = 0x3BC + (io//0x200 + 1)*0x21C + 0x1C + io%0x200`.
