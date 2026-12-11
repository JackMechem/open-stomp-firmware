# Boot program (flash 0x60000000–0x6000FFFF)

Only in `backup/` (no update file contains it). Decompiled with Ghidra 12.2 headless:

```sh
python3 -I tools/mkelf.py backup/bootregion_0x0-0x40000.bin analysis/boot/first_stage.elf 0 0x10000 0x60000000
ghidra-analyzeHeadless ghidra/proj boot -import analysis/boot/first_stage.elf -overwrite \
  -processor ARM:LE:32:Cortex -scriptPath ghidra/scripts \
  -preScript VecAt.java 60002000 128 -postScript DumpAll.java analysis/boot/first_stage_decomp.c
```

(`nix build nixpkgs#ghidra nixpkgs#gcc-arm-embedded` provides Ghidra and `arm-none-eabi-objdump`.)

**Tiny Stomp (model 3): a different build**, in `tinystomp/first_stage_decomp.c` (same commands, from
`backup/tinystomp/dump1.bin`). `main` = `FUN_600047a0`. It is the same program with two changes: normal boot copies
`0x3F000` bytes from **`0x60080000`** ("jme3"), and update mode reads **`GPIO1_19` + `GPIO1_14`** (low) with GPIO2_20
high. Everything below describes the Lite / Dual Stomp build.

## Layout (confirmed)

| Flash | What |
|---|---|
| `0x60000000` | FCFB (FlexSPI config) |
| `0x60001000` | IVT: entry `0x60002000`, DCD `0x60001030`, boot data `0x60001020`, **CSF = 0** |
| `0x60001030` | DCD (SDRAM/clock register writes, ~1.2 KB) |
| `0x60002000`–`0x60005400` | first stage, XIP, IAR. Vector table at `0x60002000` (SP `0x20020000`, reset `0x6000501D`) |

**No secure boot.** The IVT has no CSF pointer, and the ROM boots this image. With HAB closed, the
ROM would refuse an unsigned image, so HAB is open on this unit.

## What it does (`main` = `FUN_60004c98`)

1. Clock, pin and SEMC setup (`FUN_60004bf4`, `FUN_60003408`, `FUN_60004a78`, `FUN_60004dd0`).
2. FlexRAM: `IOMUXC_GPR17 = 0xAAAAFFFF`, `GPR16 |= 4`, so **256 KB ITCM at 0x0, 256 KB DTCM at
   0x20000000**, no FlexRAM OCRAM.
3. **Update-mode check** (`FUN_60004d08`): samples 16 times, 10 ms apart (≈160 ms):
   - `GPIO1_DR` bit 20 and `GPIO1_DR` bit 19: the two footswitches (active low);
   - `GPIO2_DR` bit 20: must read high the whole time.

   Update mode = both footswitch bits low in all 16 samples **and** GPIO2 bit 20 high in all 16.
4. Copies into ITCM at `0x0`:
   - update mode: `0x30000` bytes from `0x60020000` (installed m_dfu);
   - otherwise: **`0x3F000` bytes from `0x60040000`** (app "master").
5. Disables interrupts and calls the copied image's reset vector (`*(u32 *)0x4`). It does **not**
   set SP or VTOR; the image's own startup does (stock IAR startup writes VTOR and MSP).

## Consequences for custom firmware

- The update-mode decision happens here, before any app code, and nothing ever writes this region
  (updates start at `0x60040000`; type-2 records start at `0x60010000`; the stock app's m_dfu
  install writes `0x60020000`). **Any app at `0x60040000` can be recovered from** with both
  footswitches at power-on, unless the app itself erases flash below `0x60040000`.
- App contract: image at `0x60040000`, at most `0x3F000` bytes; linked to run from ITCM `0x0`;
  vector table at offset 0 (initial SP in DTCM, reset vector Thumb and inside the copy); reset
  handler sets MSP and VTOR; entered with IRQs disabled; clocks, SDRAM and FlexRAM already set up.
- The stock apps copy the staged m_dfu (`0x60180000`) over `0x60020000` at boot if they differ. A
  custom app doesn't, but the gate still keeps the staged copy identical to the installed loader so
  reverting to stock is safe at every step.
- If any flash is interrupted, power on into update mode next (both footswitches), never into the
  half-written app: a stock app with a half-written staged copy would overwrite the loader.

## Custom firmware only (v32)
From v32 the Open Stomp app itself sits at `0x60040000` (`tools/mkupdate.py solo`), relying only on this contract:
the boot program copies `0x3F000` bytes to ITCM `0x0` and calls the reset vector; the app's startup sets MSP and
VTOR. No selector. Update mode is unaffected (decided above, before the copy). The gate's `check_solo` and
`tests/emu_solo.py` check the predicted copy and boot it in the emulator.

