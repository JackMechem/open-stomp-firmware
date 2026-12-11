# Display (2026-12-06)

**Panel:** Sitronix ST7789V, 240x320 used as **320x240 landscape** (MADCTL 0x60), RGB565 (COLMOD
0x05), inversion on. Init sequence identical in m_dfu (`FUN_0000d3b2`) and master (`FUN_0000d398`);
the bytes were recovered from disassembly (the decompiler folds repeated stores) and are reproduced
in `firmware/drivers/lcd.c`.

**Bus:** SEMC DBI (8080), 8-bit port, memory-mapped: **data `0x9C000000`, command `0x9C020000`**
(address bit 17 = D/C). Pixels are 16-bit stores to the data address. `0x04` (read ID) is
issued before init.

**SEMC config** (NXP `SEMC_ConfigureDBI`, the same struct in m_dfu and master): CSX0 pin, base
0x9C000000, 1 MB, column bits 0, burst 6, 8-bit, timings CES 1 / CEH 1 / WEL 35 / WEH 35 / REL 70 /
REH 100 / CEITV 10 ns. Resulting registers: IOCR.MUX_CSX0 = 7, **BR7 = 0x9C000011, DBICR0 = 0x60,
DBICR1 = 0x13CB5500** (SEMC clock 158.4 MHz = PLL2 PFD2 316.8 MHz / 2, from the boot DCD:
CBCDR 0x00010D40, PFD_528 frac 30), IPCR1 = 1, IPCR2 = 0xE.
- SORAN's code calls `SEMC_Init` first, which resets SEMC and clears BR0..BR8, then reconfigures
  SDRAM itself. Our driver doesn't reset SEMC; it only adds the DBI bank, so the boot DCD's SDRAM
  setup (BR0 0x8000001B, 32 MB at 0x80000000) stays valid.

**Address-decode trap (found on hardware 2026-12-06):** the boot DCD leaves NXP's template SEMC
windows valid, including **BR4 = NOR at 0x90000000/256 MB, which covers 0x9C000000**. The first v1
build only programmed BR7, so its panel accesses decoded as NOR: the backlight was on but the screen
stayed blank. A live register read of the running stock app (`tools/fwread` `regs`, read-only,
`logs/regs-stock.txt`) showed stock with BR1..BR6 and BR8 = 0 (SORAN resets SEMC) and IOCR, BR7,
DBICR0/1 identical to ours. The fix clears BR1..BR6 and BR8 and keeps BR0 (SDRAM). The emulator now
loads the DCD's BRs and fails if any window other than BR7 covers the panel addresses.

**Reset:** GPIO2_12, active low. The boot program leaves it low (panel held in reset). Sequence:
low ~1 ms, high, 20 ms, then SLPOUT (0x11), 120 ms, init, display on (0x29), 50 ms.

**Backlight:** no PWM or dedicated GPIO found in m_dfu, whose pin setup is identical to the boot
program's, yet its progress screen is lit. So the backlight is on in whatever state the boot program
leaves it (always on, or GPIO2_8, which boot already drives high). To be confirmed on hardware.

**Framebuffer in SORAN's code:** OCRAM 0x20200000, 320x240x2 = 0x25800 bytes per frame, pushed
pixel by pixel (`m_dfu FUN_0000d574`).

**Verification:** `tests/emu_lcd.py` runs an app in Unicorn, allows only the SEMC DBI registers,
the LCD reset pin and the footswitch lights, models the ST7789 (CASET/RASET/RAMWR) and renders the
expected screen to PNG.
