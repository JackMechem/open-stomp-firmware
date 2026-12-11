# UI speed and missed presses (v35)

Reported on v34: the UI is slow (scrolling through the EQ rows or Settings draws visibly), and buttons sometimes
need a second press.

## Why
- **The main loop gets ~15 % of the CPU.** The audio runs in an interrupt and takes 82..90 % (the DSP meter), so every
  millisecond of drawing work in the main loop takes ~6..10 ms of wall time.
- **The framebuffer was uncached.** The boot program's MPU makes all of 0x80000000..0xBFFFFFFF *Device* memory
  (region 1, TEX 010; `tests/emu_mpu.py`), and our app kept it, so every pixel the UI drew was one bus access to the
  SDRAM, every pixel sent was one SDRAM read plus a panel write, all with the CPU waiting. (Stock's app adds region 8:
  its SDRAM write-back cached, `analysis/r_app1_master.c` FUN_0000c2f0. The D-cache itself is on: the boot program's
  SystemInit, FUN_600047e2, enables both caches.) v34's delay line (in SDRAM) was uncached too.
- **The panel was sent by the CPU**: ~190 ns per pixel on the 8080 bus (6 + 6 SEMC cycles a byte, near the
  ST7789V's 66 ns write cycle), ~15 ms of bus time for the whole screen, stretched ~6x by the audio interrupt.
- **Redraws sent everything they drew**, changed or not: scrolling Settings repaints the list, the EQ page repaints its
  curve when the selected row moves.
- **Missed presses**: the main loop read the buttons every 10 ms and wanted two equal reads in a row; a pass that spent
  100+ ms drawing could miss a short press completely.

## What v35 does
1. **Buttons in the audio interrupt** (`main.c` `bt_sample`, with the knob's `enc_tick`): every button read each audio
   block (0.67 ms), debounced (6 equal reads, 4 ms), every press counted with its time. The main loop takes the
   presses whenever it gets to them: none are lost, however long a redraw. Tap tempo uses the press's time. If the
   interrupt ever stops sampling, the main loop samples instead (every 10 ms).
2. **SDRAM cached** (`drivers/mem.c`): MPU region 8 = the framebuffer's 1 MB, region 9 = the delay line's (`.sdram`),
   each Device / uncached / write-through / write-back. Default write-back (read / write allocate). A change cleans and
   invalidates the D-cache around it with interrupts off, so nothing is lost either way.
3. **Only changed pixels** (`drivers/lcd.c`): a pixel that already has its colour is not written and not marked, so a
   redraw of the same thing sends nothing (with the cache, the compare costs almost nothing).
4. **The panel by DMA** (eDMA channel 0, software started, one minor loop per run of changed 8-line bands, whole
   lines so the source is contiguous; the D-cache is cleaned over them first). `lcd_flush()` starts the next run if
   the last is done and returns: the main loop goes on (inputs, USB) while the panel fills. At start a 32-byte
   SDRAM-to-SDRAM copy checks that the DMA works; a transfer that reports an error or takes over 200 ms drops back to
   the CPU for good (and sends everything again). Crash screens and the start-up screen use `lcd_flush_sync()` (CPU).
5. **The EQ curve's response** is computed only when the values change, not when the selected row moves.

## Settings (USB only, saved)
`fb_mem 0..3`, `dly_mem 0..3` (0 Device as the boot program leaves it, 1 uncached, 2 write-through, 3 write-back),
`lcd_dma 0|1`, `lcd_diff 0|1`. `perf` shows the state (`lcd_dma=on(works)` / `(absent)` / `(FAILED)`);
`perf bench [n]` turns the knob n times on the screen shown (alternately, so it ends where it started), each drawn
then sent, and prints the average and longest draw and send times (wall clock, the audio running), the DSP's
maximum and overloads meanwhile. The status line adds `ui_ms_max`, `pass_ms_max`, `dma_ms_max`, `cpu_send_ms_max`,
`px_dma`, `px_cpu`. Use these to compare the options on the pedal; the defaults are the expected best.

## Tests
- `tests/emu_lcd.py` models the eDMA (channel 0 as lcd.c programs it); `--no-dma` leaves it unmodelled (the
  start-up check fails, the CPU sends). Both render the same screen.
- `tests/emu_flash.py`: the framebuffer on, a panel model and the DMA model; after each of the ~370 UI calls the
  sends are run to the end and the panel must equal the framebuffer (nothing changed is left unsent).
- Not testable in the emulator: the MPU and cache themselves (no cache model), real bus timings, and whether the
  eDMA reaches the SEMC's DBI window (its start-up check covers SDRAM to SDRAM). Hence the switches and `perf bench`.

## Measured on the pedal (v35, 2026-12-07; DSP ~76 %)
`perf bench 20`, ms per knob step (draw + send), wall clock:

| Screen | v35 defaults | lcd_diff off | CPU send (lcd_dma off) |
|---|---|---|---|
| Home | 30.5 + 13.1 = 43.6 | 5.9 + 13.9 = 19.9 | send 21.1 |
| Preset list | 112 + 22.5 = 135 | 10.8 + 24.5 = 35.4 | |
| Settings group | 29.3 + 7.3 = 36.6 | 3.9 + 7.3 = 11.3 | |

- The DMA works on the hardware (start-up check passes, no failures), and sends ~40 % faster than the CPU.
- `fb_mem` 0 (Device) and 3 (write-back) measured the same, and comparing pixels made drawing ~5x slower: **the
  D-cache was off**. The boot program turns both caches off before starting the app (`FUN_60004bf4` calls
  `FUN_60004b7e`: CCR.IC off, and `FUN_60004ba0`: CCR.DC off + invalidate) and never turns them on again, so the
  app's every OCRAM / SDRAM access was uncached, the DSP's too (reverb / mod arenas in OCRAM, the delay line).
  `lcd_diff 0` was set on the pedal (saved) until the cache is on.

## v36: the D-cache on
`mem.c dcache_set()` (invalidate, then CCR.DC), from `perf_apply()` at start-up (setting `dcache`, default on;
also Settings > Display > CPU data cache, a way back without USB). Before it, MPU region 10 makes the first 4 KB of
OCRAM Normal uncached: that's `.usbram`, all of TinyUSB's DMA buffers (`app.ld` asserts they fit there), so the
USB controller and the cache never disagree. Flash is read through FlexSPI IP commands (copied by the CPU), never
over the AHB window, so it needs nothing. The LCD DMA cleans its source lines first (v35). The emulator has no cache:
the hardware decides, with `perf bench` and the DSP meter.

## Measured on the pedal (v37 = v36's cache + packs, 2026-12-07)
`perf bench 20`, ms per knob step (draw + send):

| Screen | v35 defaults | v35, lcd_diff off | **v37** (cache on, diff off) | v37, diff on | v37, cache off (diff on) |
|---|---|---|---|---|---|
| Home | 43.6 | 19.9 | **5.4 + 13.9 = 19.3** | 7.7 + 13.5 = 21.2 | 31.0 + 13.2 = 44.3 |
| Preset list | 135 | 35.4 | **9.8 + 24.6 = 34.5** | 20.2 + 23.1 = 43.3 | |
| Settings | 36.6 | 11.3 | **3.4 + 7.2 = 10.7** | 5.1 + 7.5 = 12.6 | |

- The cache works (comparing pixels: 31 -> 7.7 ms on Home) and the DSP drops from ~76-77 % to 74.3 %.
- Comparing pixels still costs more than it saves (the DMA sends whole changed bands anyway): `lcd_diff` default
  is now off.
- **The send is now the limit**: ~14 ms on Home, ~25 ms on the preset list, more than a whole screen's ~15 ms of
  bus time: the list sends more than the screen per step (redrawn twice, or the DMA slowed by the SDRAM traffic of
  the DSP). Next lead if the list should be faster.
- v44: the "dark lines" on fast turns were mostly not refresh tearing but the DMA reading the framebuffer while the
  next frame was drawn into it. Drawing now waits for a send in flight (Settings > Display > Screen updates: Whole
  frames / Faster). What may remain is plain refresh tearing (below).
- Fast knob turns show some tearing (sends not synced to the panel's refresh). The maintainer is fine with it (2026-12-07);
  fix if ever wanted: start each send on the ST7789V's TE pulse if that pin reaches a GPIO, else send faster than a
  refresh (needs the preset-list fix above).
