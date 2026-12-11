# Boot selector: feasibility checks (2026-12-06)

Plan: a small selector in the app slot (`0x60040000`). It boots the stock app, relocated to free
flash, by default, and custom firmware when a power-on combo is held. Update mode is untouched (the
boot program decides it first).

## 1. Free flash: `0x60EE0000`–`0x61000000` (1152 KB) [C]
Empty (all 0xFF) on this unit's read-back, and the stock app never writes it. Its only flash
writes, found by tracing every caller of its erase (`FUN_0000be94`, 4 KB) and program
(`FUN_0000bfac`) routines, are:
- `FUN_000076b0`: m_dfu install, `0x60020000` from `0x60180000` (only if they differ);
- user AMP: `0x60EC0000 + slot*0x3000` (+0x1000, +0x2000), slot bounds-checked < 10, so the top
  is `0x60EDE000`;
- user IR: `0x60E40000 + slot*0x3000`, 10 slots, top `0x60E5E000`.

The 64 KB erase (`FUN_0000bee0`) has no callers. Reads beyond `0x60EE0000` do happen: AMP-name reads
for model index 40–63 (`0x60E66000 + idx*0x3000`, 32 bytes). They're harmless, and would at worst
show junk names if a preset referenced such an index.

## 2. Stock app is position-independent in flash [C]
- No literal in master points into its own slot (`0x60040000`–`0x6007FFFF`) or into jme3
  (`0x60080000`). Its flash constants are config `0x60010000`, loader `0x60020000`, presets
  `0x60148000`, staging `0x60180000`, tables `0x60240000`/`0x60260000` (copied to SDRAM
  `0x80100000`/`0x80120000`), `0x60640000`–`0x606C0000`, `0x60C40000`, and the IR/AMP slots.
- Reset handler (`0x30618`): `cpsid i`, `VTOR = 0`, `MSP = *(u32*)0`, SystemInit, `cpsie i`, then
  IAR startup. It reads nothing the boot program leaves in RAM.
- So copying the same `0x3F000` bytes into ITCM 0 from any flash address and jumping through
  `*(u32*)4` with IRQs off reproduces a normal boot exactly.

## 3. Inputs and lights [C pins / H functions]
Keys (master `FUN_000004d6`, pin table `0x2fc9c`; debounce shift registers at `0x2000fc2c+0xa8+2i`):

| key | pin | key | pin |
|---|---|---|---|
| 0 | GPIO2_24 | 8 | GPIO2_22 |
| 1 | GPIO1_20 (footswitch, boot check) | 9 | GPIO1_18 |
| 2 | GPIO1_19 (footswitch, boot check) | 10 | GPIO2_31 |
| 3 | GPIO3_26 | 11 | GPIO2_21 |
| 4 | GPIO2_1 | 12 | GPIO1_22 |
| 5 | GPIO2_2 | 13 | GPIO1_16 |
| 6 | GPIO2_0 | 14 | GPIO2_30 |
| 7 | GPIO2_25 | 15 | GPIO1_15 |
| 16 | GPIO2_20 (boot: must be high for update mode), at `0x2000fc2c+0x98` | | |

GPIO1_9/10 are polled separately (`FUN_00008e24`): probably the rotary encoder.

Lights (pin table `0x2eff4`, mask at `0x2001d0b0`, written by `FUN_0000b9e0`'s loop): 14 entries,
polarity per entry. Active-low: GPIO2_23, GPIO1_21, GPIO2_27, GPIO3_17, GPIO1_17, GPIO1_11,
GPIO2_26, GPIO2_3, GPIO3_25. Active-high: GPIO2_14, GPIO2_9, GPIO2_11, GPIO2_7, GPIO2_4. At power-on
the app lights all 14 briefly. GPIO3_25 is never configured, so it's probably unused on this board.

The firmware is shared by Dual Stomp, Dual Stomp Lite and Tiny Stomp, so not every key or light
exists on the Lite.

**Physical mapping, Dual Stomp Lite (live with `peek`, read-only, 2026-12-06, `logs/peek-1.log`):**

| Control | Key | Pin |
|---|---|---|
| Left footswitch | 1 | GPIO1_20 |
| Right footswitch | 2 | GPIO1_19 |
| Edit dial press | 0 | GPIO2_24 |
| G-EQ | 6 | GPIO2_0 |
| SYS | 3 | GPIO3_26 |
| SAVE | 4 | GPIO2_1 |
| HOME | 5 | GPIO2_2 |
| GATE | 10 | GPIO2_31 |
| OD/FX | 8 | GPIO2_22 |
| AMP | 7 | GPIO2_25 |
| CAB | 11 | GPIO2_21 |
| EQ | 9 | GPIO1_18 |
| MOD | 12 | GPIO1_22 |
| DEL | 13 | GPIO1_16 |
| REV | 14 | GPIO2_30 |
| (none on the Lite) | 15 | GPIO1_15: reads LOW permanently; maybe a model strap or a Dual Stomp-only input |
| (none on the Lite) | 16 | GPIO2_20: reads high permanently, so the boot program's "must be high" condition is always met |

Edit dial rotation is on GPIO1_9/10 (not watched); master volume is analogue (ADC).

Lights: the left footswitch light is 13 (**GPIO2_4, active-high**), the right is 11 (**GPIO2_11,
active-high**). Each blinks off briefly on its footswitch press, and both go off on the G-EQ page.
Lights 0/1/2/4/6 (GPIO2_23, GPIO1_21, GPIO2_27, GPIO1_17, GPIO2_14) stayed on throughout:
probably module-button lights for the active preset (unconfirmed).

**Module lights (from stock code, 2026-12-06):** the light table at image 0x2EFF4 is {port, pin,
active_high, 0} x 14 in index order: 0 GPIO2_23, 1 GPIO1_21, 2 GPIO2_27, 3 GPIO3_17, 4 GPIO1_17,
5 GPIO1_11, 6 GPIO2_14 (high), 7 GPIO2_26, 8 GPIO2_3, 9 GPIO3_25, 10 GPIO2_9 (high), 11 GPIO2_11 (high),
12 GPIO2_7 (high), 13 GPIO2_4 (high); all others active-low. `FUN_0000ba28` lights entries
0,1,2,4,5,6,7,3 for the preset head bytes 0..7 (OD/FX, Amp, Cab, Mod, Delay, Reverb, Gate, EQ;
on = bit 0x40 clear). So: OD/FX GPIO2_23, AMP GPIO1_21, CAB GPIO2_27, MOD GPIO1_17, DEL GPIO1_11,
REV GPIO2_14, GATE GPIO2_26, EQ GPIO3_17. Used by v15; confirmed on hardware 2026-12-06.

## 4. Hand-off state [C]
The boot program's pin setup (`FUN_60002484`) configures exactly the same GPIO pins, directions
and levels as the stock app's (pin-by-pin comparison: identical). Its SystemInit enables the FPU,
disables WDOG1, WDOG2 and RTWDOG, and disables SysTick. `FUN_60004dd0` starts the DWT cycle
counter. Clocks, SEMC (SDRAM) and FlexRAM (256K ITCM / 256K DTCM) are set before the app copy.
Neither the boot program nor the apps touch a watchdog afterwards.

So a selector that only reads GPIO data registers, keeps IRQs off, and copies and jumps the same way
leaves the hardware exactly as the boot program would have.

## Selector design notes
- Runs from ITCM 0 (copied by the boot program). Puts its copy routine at ITCM `0x3F800`, which
  the boot program never fills, copies the target's `0x3F000` bytes to 0, DSB/ISB, then jumps.
- Before booting stock, check the staged m_dfu (`0x60180000`) == installed (`0x60020000`); if not,
  don't boot stock (closes the interrupted-update brick window).
- Combo: to be chosen after the live mapping. Must not involve both footswitches (update mode).
