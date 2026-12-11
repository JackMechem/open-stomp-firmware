# JME STOMPBOX (Soran Dual Stomp Lite) firmware V1.1.1: static analysis

Input: `~/Desktop/Device Firmware Updater 1.1.1_Mac/JME-EN_V1.1.1_modified.bin` (16,168,609 B).
Method: file reads, Python, `objdump` (llvm, thumbv7em), and Ghidra 12.1.4 headless on the extracted images. **No device I/O, no updater run.**
Tags: **[C]** = CONFIRMED (bytes or decompiled code shown), **[H]** = HYPOTHESIS.

Artifacts (all in this directory):
- `BINA.bin`: raw BINA section.
- `image.bin`: the reassembled flash image (headers stripped).
- `app1_master.bin`, `app2_jme3.bin`, `m_dfu.bin`: the three code images.
- `r_*.c`: Ghidra decompilation with literal-pool values resolved.
- `scripts/`: `mkelf.py`, `cksum.c`, `resolve.py`.
- `ghidra_scripts/`: `PreVec`, `FwDump`, `DumpAll`.

---

## 1. BINA structure

**[C] BINA is not one blob.** It is a stream of 29,937 fixed **0x21C-byte records** (0xF6AC5C / 0x21C = 29937, remainder 0). Each record has a 0x1C-byte header followed by a 0x200-byte payload. This is exactly what the host sends: 9 HID reports × 60 B = 540 B per record.

Record header layout, as parsed by `m_dfu` `FUN_0000cad2` / `FUN_0000cc3a`:

| off | size | meaning |
|---|---|---|
| 0x00 | u8 | progress % (01..64h). Only drives the progress display and LEDs |
| 0x01 | u8 | unused (0) |
| 0x02 | u16 BE | record type: 1 = info, 2 = config-area data, 4 = image data |
| 0x04 | 8 | zero, unused |
| 0x0C | u32 BE | block index (0 = first data block, 0xFFFFFFFF = final block) |
| 0x10 | 12 | zero, unused |
| 0x1C | 0x200 | payload |

- Record 0 (`01 00 00 01`) is **type 1, the info record**. Its payload holds:
  - +0x00: `~"AE-100X"` (bitwise NOT). The DFU compares this with `"AE-100X"` at m_dfu 0xF8CC and rejects a mismatch with status 2.
  - +0x08: `~"V1.1.0.x"`, the version. It is saved to flash 0x6003E000.
  - +0x14: BE u32 = 0.
  - +0x18: BE u32 = **0x00E9E000** (image size rounded up to 4 KB). It is stored but never used.
  - +0x1C: BE u32 = 0.
- Records 1..29935 are `NN 00 00 04`, type 4, block index 0..0x74EE, contiguous. NN is the progress % (1..99).
- Record 29936 is `64 00 00 04`, block 0xFFFFFFFF. Its payload is zero except for the last 2 bytes, `80 3F`.
- **Only the record-0 strings are bitwise-NOT'd. All other payloads are plain** [C].
- The concatenated type-4 payloads form `image.bin` (0xE9DE00 B). **m_dfu writes it to flash at 0x60040000.** The proof is in §2.

**Flash image map** (flash address = 0x60040000 + image offset):

| image off | flash | content |
|---|---|---|
| 0x000000–0x036D07 | 0x60040000 | **app "master"** [C]. IAR, Thumb-2, vector table at +0. LZ77-compressed `.data` initialisers at ~0x34000–0x37000 |
| 0x040000–0x06F162 | 0x60080000 | **app "jme3"** [C]. Same structure, vector table at +0 |
| 0x080000–0x0C0000 | 0x600C0000 | float32 tables, entropy 7.0 [H: DSP coefficients/IRs] |
| 0x100000 / 0x108000 | 0x60140000 / 0x60148000 | **factory presets** [C]: 99 × 0x80-byte records, name at +0x52 ("BIackface CL", "Studio35 Drive", "Plexi Lead", …). The two copies are identical. jme3 uses 0x60140000, master uses 0x60148000 |
| 0x140000–0x14FB57 | 0x60180000 | **m_dfu staging copy** [C]. SP 0x20020000, reset 0xF2BD, built Aug 26 2025 |
| 0x180000–0x1BC000 | 0x601C0000 | 30 × 8 KB float32 blocks; master's literal pool holds 0x601C0000..0x601FA000 in 0x2000 steps [H: cab/IR slots] |
| 0x200000–0x490000 | 0x60240000 | int16 PCM-like data [H: drum/metronome samples; jme3 has `user\drum\metro.c`] |
| 0x600000–0x6C0000 | 0x60640000 | offset/index tables [H: graphics/font index] |
| 0x688000–0xA7C000 | 0x606C8000 | 4 MB of low-entropy structured data [H: RLE UI bitmaps/fonts for the 320×240 SEMC LCD] |
| 0xC00000–0xDDC000 | 0x60C40000 | **the "7.4 entropy" region: float32 LE samples, magnitudes ~1e-4..1e-2. Not encrypted or compressed** [C: >75% of words have float exponents]. [H: built-in cab IRs] |
| 0xE00000 / 0xE80000 | 0x60E40000 / 0x60EC0000 | slot tables, stride 0x3000. The app erases and programs these with a 0x80 header plus 0x2000 of floats (`FUN_0000b252`). [H: user IR slots, so an update resets them] |

Code is **plain Thumb-2** [C]. Example: master reset handler at image 0x30618:
`cpsid i; ldr r0,=0xE000ED08; ldr r1,=0; str r1,[r0]` (VTOR = 0); then `ldr r2,[r1]; msr msp,r2; blx SystemInit; cpsie i; bx __iar_program_start`.
Default handler at 0x30C54: `b.w .`.

## 2. Vector tables, link address, bootloader

| image off | SP | Reset | project |
|---|---|---|---|
| 0x000000 | 0x2003B000 | 0x00030619 | `JME\JME\master` |
| 0x040000 | 0x2003B000 | 0x00028B01 | `JME\JME\jme3` |
| 0x140000 | 0x20020000 | 0x0000F2BD | `JME\JME\m_dfu` |

- **[C] All three are linked to run from ITCM at 0x00000000**, with stack in DTCM, and each sets VTOR = 0. They are not XIP images, so something must copy them from flash into ITCM.
- **[C] Nothing in the update file is ROM-bootable.** There is no FCFB or IVT anywhere in the image. Flash 0x60000000–0x6003FFFF is **not** in the update.
- That reserved region contains:
  - 0x60010000: per-unit config block [C]. It starts with "BOOT JME=1/2/3", followed by fields at +0x20/+0x40/+0x60/+0xA0/+0x120/+0x1A0. All three images read it.
  - 0x60020000: **installed copy of m_dfu** [C].
  - 0x6003E000: 8-byte version string written by m_dfu [C].
  - [H] 0x60000000/0x60001000: FCFB, IVT and a small first-stage loader. This stage copies the app or m_dfu into ITCM and almost certainly does the both-footswitches DFU check. No image in the update contains a jump to another image.
- **[C] Image placement at 0x60040000 is proven three ways:**
  1. m_dfu `FUN_0000cc3a`: type-4 block 0 → `erase64K(0x60040000)`, `program(0x60040000 + off, 0x200)`.
  2. The app's literal addresses line up exactly with the region boundaries (0x601C0000 ↔ image 0x180000; 0x60EC0000 ↔ image 0xE80000; and others).
  3. The app's m_dfu install routine (below) reads from 0x60180000, which is image 0x140000.
- **[C] m_dfu (the USB-HID DFU bootloader) is in the update, but only as a staging copy.** Both apps run this at boot (`master FUN_000076b0`, `jme3` at 0x22xx):

  ```c
  if (memcmp(0x60020000, 0x60180000, 0xFB58) != 0)
      for (off = 0; off < 0xFB58; off += 0x1000) {
          erase4K(0x60020000 + off);
          copy(0x60180000 + off → RAM);
          program(0x60020000 + off);
      }
  ```

  So the update replaces the real DFU loader indirectly, on the first app boot, with **no CRC or validation**. 0xFB58 is exactly the m_dfu image length (its last non-zero byte is at +0xFB57).

## 3. Integrity

- **Header u32@0x10 = 0xC1579527 is not a checksum.** It is USB VID 0x9527 / PID 0xC157 as two LE u16s. This is confirmed by the parallel updater RE (`../updater_report.md`, `getInfoFromVidPid(…,0x9527,0xc157)`). I also brute-forced it independently, and nothing matched [C]. Algorithms tried (tool `scripts/cksum.c`, validated against the 123456789 check values):
  - CRC32 with 7 polys × init 0/FFFFFFFF × refin/refout × xorout;
  - CRC16 with 13 polys;
  - sum8/16/32 LE/BE, xor32, adler32, and their negations.

  Ranges tried: 0x14..end, 0x3BC..end, BINA, BINA−2, BINA without record 0, BINA NOT'd, image, image + last payload, header 0x14..0x3BC, the whole file with the field zeroed, TEXT, EXTR.
- **The 2-byte trailer `80 3F`** (end of the final record, so flash 0x60EDDFFE) matched none of the same algorithms.
  - [C] m_dfu simply programs it to flash like any other payload.
  - [C] No code in master, jme3 or m_dfu references 0x60EDDE00/0x60EDDFFE, 0xE9DE00 or 0xE9E000, so nothing in the shipped code checks it.
  - [H] The unseen first stage could check it, but it is most likely unused.
- **There is no per-record CRC** [C]. Record header bytes 4–11 and 16–27 are always zero and unused. The block index is only tested for ==0 and ==−1: the write address is a running offset (+0x200 per record), not taken from the index.
- **No CRC tables** (CRC32 0x77073096, CCITT, Modbus) exist in the image [C].
- **What m_dfu does check** [C]:
  - the model string "AE-100X" in the info record;
  - that types 2 and 4 arrive only after a valid info record (flag at +0x13).

  That is all.

## 4. Secure boot / crypto

[C] None of the following appear anywhere in the 15 MB image:
- SHA-256 K/H constants, SHA-1, MD5;
- AES S-box, inverse S-box, Te tables;
- P-256 prime, X.509 (30 82), "HAB", CSF, FCFB, IVT, "BEE", "OTFAD", mbedtls.

[C] No literal references to the DCP (0x402FC000), BEE (0x403EC000), OCOTP (0x401F4000), SRC or SNVS in any image.

The two `D4 00 50` hits at 0x2A18C6 and 0x2D60C6 sit inside PCM data, so they are not a CSF.

**[H] The firmware is not signed or encrypted. Whether HAB is closed in the fuses cannot be known statically.** The images in this file are plain and unsigned, but the unseen first stage at 0x60000000 is what the ROM authenticates, if anything.

## 5. Small, concrete modification targets

File offset for image offset `io`: `0x3BC + (io//0x200 + 1)*0x21C + 0x1C + io%0x200`.

| what | image off | flash | **file off** | bytes |
|---|---|---|---|---|
| Preset 3 name (jme3 copy) | 0x100152 | 0x60140152 | **0x10E746** | "Plexi Lead" |
| Preset 3 name (master copy) | 0x108152 | 0x60148152 | **0x116E46** | "Plexi Lead" |
| Preset 2 name | 0x1000D2 | 0x601400D2 | 0x10E6C6 | "Studio35 Drive" |
| Preset 1 params | 0x100000.. | | 0x10E5F4.. | `43 00 00 40 40 03 40 40 02 14 32 …`, 0x80-B records, name at +0x52 |
| BLE name init (master) | 0x3526E | 0x6007526E | 0x386DE | "Soran Dual Stomp", **inside an IAR LZ77-compressed `.data` initialiser** |
| BLE AT cmd (rodata, plain) | 0x30268 | | 0x33278 | "AT+SETBLENAME=" |

- Preset, IR and string edits can be made in place. No checksum needs fixing, because neither host nor device checks one [C].
- Strings in `.data` are LZ77-compressed by IAR (`__iar_lz77_init`, master `FUN_0002c42e`, called from the init table at 0x3068C) [C]. Edit those only inside literal runs and keep the length the same [H], or re-compress.
- Any code patch is plain Thumb-2 at ITCM address = image offset (master) or image offset − 0x40000 (jme3).

## 6. DFU and update handling in code

- **m_dfu main** (`FUN_0000c562`) [C]:
  1. clock and log init;
  2. reads "BOOT JME=n" from 0x60010000;
  3. initialises SEMC, SDRAM and the LCD (8080 at 0x9C000000) and shows a DFU screen;
  4. reads the version at 0x6003E000;
  5. starts USB HID (EHCI0) and loops.
- **Receive path** (`FUN_0000ca50`) [C]: a report starting with `01, seq` holds 0x3C data bytes; seq 0..8 are assembled into a 0x21C record, and seq 8 triggers processing. A report starting with `'V'` (0x56) returns the version, which is the updater's scan query.
- **Write path** (`FUN_0000cc3a`) [C]:
  - Type 4: on block 0, erase64K(0x60040000); after that, erase each new 64 KB boundary and program 0x200 per record.
  - Type 2: same scheme with 4 KB erases, based at **0x60010000** (the unit config block).
  - Final block 0xFFFFFFFF: program it, write the version to 0x6003E000, status = done.
  - There are no bounds checks, because the offset is a running counter. **No path writes below 0x60010000** [C].
- **[C] The apps contain no code that rewrites the app area.** There is no 0x60040000 literal in either app. The apps do contain FlexSPI erase/program code, used for presets, IR slots and the m_dfu install described in §2.
- [C] The apps contain no reset-to-DFU (no AIRCR 0x05FA0004, no SNVS or SRC GPR flag).
- **[H] The both-footswitches-at-boot check is in the first-stage loader**, which is not in this file. It is not in m_dfu or either app; none of them branch into another image.

## Brick-risk summary

**Safe, by the code** [C]:
- An interrupted or bad app update leaves 0x60000000–0x6003FFFF untouched, because m_dfu writes only from 0x60040000 upward.
- The installed DFU at 0x60020000 is untouched by the DFU itself.
- [H] So recovery through DFU mode should survive an interrupted update.

**Dangerous**:
1. **Keep image 0x140000..0x14FB57 (file offsets 0x151DF4..0x1626F7, record headers included) byte-identical to stock.** Otherwise the app copies your bytes, unvalidated, over the real DFU loader at 0x60020000 on the next boot. A broken DFU plus a broken app is a brick, short of SWD/serial-downloader recovery.
2. **Never include type-2 records.** They overwrite the unit config at 0x60010000 ("BOOT JME", per-unit data), and their unbounded offset can run on into 0x60020000.
3. Keep the info record exactly as it is: model "AE-100X", the NOT'd fields.
4. Keep the record count and order contiguous; the index is not used for addressing.
5. Updates appear to rewrite the user-IR and slot areas (0x60EC0000) [H].
