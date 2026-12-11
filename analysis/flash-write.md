# Writing the QSPI flash from custom firmware (2026-12-06)

## What stock does (master app, verified in the decompile)
- **Setup** (`FUN_0000bde6`): loads its own 8-sequence LUT at index 0 (`FUN_00010f6c`, table at image
  `0x2FD1C`), sets the FlexSPI clock divider to /8 = 60 MHz (`FUN_0000bce4`: CSCMR1[25:23] = 7) and
  `FLSHA1CR0 = 16384` (16 MB; the boot FCFB declares 4 MB).
- **LUT**: 0 read `0x0B` (1-1-1, 8 dummy), 1 erase 4K `0x20`, 2 erase 64K `0xD8`, 3 page program `0x02`,
  4 write enable `0x06`, 5 read status `0x05`, 6 JEDEC id `0x9F`. The boot FCFB LUT has only read
  `0xEB` (quad), status, WREN and write-status: no erase or program.
- **Transfers**: NXP SDK `FLEXSPI_TransferBlocking` (`FUN_000112e4`): FLSHCR2 CLRINSTRPTR, clear INTR
  errors, IPCR0 = address, clear IP FIFOs, IPCR1 = size | seq << 16, IPCMD = 1, FIFO at the watermark
  (`FUN_00010ffc` write / `FUN_00011108` read), wait STS0 idle, check INTR 0x80A.
- **Erase/program** (`FUN_0000be94`, `FUN_0000bfac`/`bf2c`): WREN, the command, poll status until WIP
  clears (`FUN_0000c018`), then `MCR0.SWRESET`.

## Our driver (`firmware/drivers/flash.c`, `slots.c`)
- Same LUT (byte-identical, checked against the stock image), clock, size, transfer and erase/program
  sequence. `flash_init` only enables the driver if the chip answers a 16 MB JEDEC id.
- **Guard**: erase and program refuse anything outside `0x00EE0000..0x01000000` (the free tail), checking
  the whole request before the first command. Reads may go anywhere.
- **Slots**: NAM 10 x 16 KB at `0xEE0000`, IR 10 x 32 KB at `0xF08000` (ends `0xF58000`). A slot holds a
  slot image (72-byte header with CRCs, then the payload). Saving erases, programs, then reads back and
  compares. The leftover stock copy from the v1 install (`0xEE0000..0xF1F000`) has no valid header, so
  those slots read as empty until saved.
- **Tests** (`tests/emu_flash.py`, 36 checks): the real firmware driver against an emulated FlexSPI +
  NOR chip (WREN, erase to FF, program only clears bits, page wrap): stock LUT installed; reads equal
  the pedal's image; 12 out-of-range erase/program attempts (boot, loader, app, staging, both edges)
  all refused with zero commands issued; save/load/delete/info; corrupted, oversize and wrong-kind
  images refused before erasing; the app's own upload -> `save 3` -> `delete 3` path; and afterwards
  the whole 16 MB differs only inside the tail.

## Hardware rollout (each step needs the user's OK)
1. **Read-only first**: capture stock's live FlexSPI state (`fwread regs ... flexspi`) and compare with
   ours. Flash `builds/os3-dev-v9-storage.bin`, then `oslink.py flash` (JEDEC id), `oslink.py flash
   0xEE0000` / `0x40000` etc. against the saved read-back, and `oslink.py slots` (all empty).
2. **First write**, in the free tail: `oslink.py save <model> 10` (slot 10 = `0xF04000`), check `slots`,
   power-cycle, check it loads. Then boot stock and take a full read-back with `fwread dump`: only
   `0xF04000..0xF06000` may differ from the previous read-back.
3. Normal use.

## Stock's live state (logs/stock-flexspi.txt, captured 2026-12-06 over MIDI, read-only)
- LUT 0..7 is stock's **quad** table at image `0x2FF1C` (read `0x6B` 1-1-4, program `0x32` 1-1-4,
  6 = write status `0x01`, 7 = read status 2 `0x35`), not the generic one at `0x2FD1C`. Stock keeps four
  tables (`0x2FD1C`, `0x2FD9C`, `0x2FE9C`, `0x2FF1C`); the generic 1-line one (with JEDEC `0x9F`) is what
  we load: standard SPI that any NOR accepts, QE set or not.
- CSCMR1 FLEXSPI_CLK_SEL = 3 (PLL3 PFD0, 360 MHz), PODF = 3 (/4, 90 MHz) once up. Our `|= 7 << 23`
  only slows it (/8).
- FLSHA1CR0 = 16384 (as ours), FLSHA1CR2 = 0 (AHB reads use sequence 0), IP FIFO watermarks 0.
- Because stock issues write-status, the `flash` USB command reports SR1/SR2 (sequence 7 added, read
  only) so the protection bits (BP0-2/TB/SEC in SR1, CMP in SR2) are seen before the first write.
