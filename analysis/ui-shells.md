# UI shells: plan (2026-12-29)

A shell is a loadable file (`.osshell`) that decides how the pedal's screens look and are laid out. Anyone can write
one in C++ with an SDK, as with effects. The two interfaces the firmware has become the first two shells.
Status: stages 0 to 4 are done on the pedal's side: shells are installed and chosen on the pedal, and the New Interface is
one, a file inside the firmware. All of it is tested in emulators; a pedal has only run `shelltest` (below). Facts marked (code) were read in build 180's source.

## What makes it possible

- The New Interface already draws from a description of the screen (code): `ui_custom_home_state_t` and `ui_scr_t` go
  in, 320x240 RGB565 pixels come out. Navigation, editing and saving stay in `ui.c`. That line is the shell boundary.
- Effects already run in a sandbox (code: `drivers/modfx.c`): unprivileged, on their own stack, ended on a fault or when
  too long. It can be called from the main loop with the DSP interrupting it, which is what a shell needs.
- `0x60900000..0x60E9E000` is the stock app's old resources, like the range the installed effects use (code: `flash.h`).

## Who does what

| The firmware (always) | The shell |
|---|---|
| Sound, presets, saving, MIDI, footswitches, Bluetooth | Draws the screens it says it supports |
| What the knob is on, editing a value, menus, save questions | Says which items Home has and in which order the knob visits them |
| Reading and storing each shell's settings | Declares its settings: up to 12 (list, switch, number) |
| Any screen the shell doesn't draw | |
| Crash screen, update mode, choosing the shell | Can't touch these |

A shell never writes a parameter. It asks for an action from a fixed list (open the chain, next scene, tap tempo).

## The file and the call

- `sdk/shell/osshell_abi.h`: a header with id, name, author, version, ABI number, screens supported, models
  supported, settings; then code, data, relocations, CRC. Separate from `osfx_abi.h`: effects don't change.
- Operations: START (settings, model), LAYOUT (its focus order), DRAW (the screen's description).
- The description is flat: fixed sizes, no pointers (today's structs hold a few `const char *`), a size field first,
  and new fields only at the end, so an old shell keeps working on newer firmware.
- The SDK holds the drawing code (boxes, text, dials, meters, icons), compiled into the shell. Fonts are the firmware's,
  readable by the shell; a shell may bring its own.
- Drawing goes to a back buffer in the shell's memory. The firmware sends only changed parts to the display.

## Settings per shell

Settings > Appearance > Shell picks one; its own settings (Style, Colours, Font ...) follow below it. Values are kept
by shell id, so switching back finds them again. The Manager shows the same rows from the same list.

## Safety

- A shell that faults or takes too long is ended; the original interface comes up with a message. Audio isn't affected.
- Three failures, or a restart while it was starting: it stays off until chosen again.
- A fixed button hold at power-on starts the original interface.
- The original interface stays inside the firmware. It shows in the list like any shell but can't be deleted: with
  no shell installed, or a broken one, the pedal must still work.

## Stage 0: the answers

**Go on with stage 1.** Protection holds, a shell fits, and nothing found makes it too slow. What is missing is real
time on a pedal: run `shelltest` (below) before stage 3 makes the New Interface depend on it.

Each statement says where it comes from: **measured** (in QEMU or Unicorn, not on a pedal), **code** (read), **estimate**.

### 1. Where shell code runs: SDRAM, copied there

- Measured: the boot programs of the Lite, the Dual Stomp and the Tiny Stomp leave the same MPU regions (0 to 6), and
  the app adds 7 to 15: all 16 in use (`tests/emu_mpu.py`).
- The looper's three regions (12, 13, 14) become one: 32 MB at 0x80000000 with the first eighth switched off. Measured:
  no address outside the shells' 768 KB (512 KB until stage 3) changes its type or rights. This frees 13 and 14, one for a shell's code and one
  for its memory. `shell_init` does it only when a shell is wanted.
- The room: 0x80080000..0x80140000, after the framebuffer. 128 KB of code, read-only to the shell, and 640 KB of memory that
  never runs as code (384 KB until stage 3).
- Not the ITCM: a 36 KB interface would take it from the effects. In place from flash also works (the test does it), but
  is slower while effects run (2), and an erase of the flash stops it.

### 2. Speed: no obstacle in the emulator, and the pedal agrees

Measured, one full Home (not the same picture: the test shell's is simpler), counted in Unicorn with a model of the two
32 KB caches. "Evicted" empties both caches every 80,000 cycles, about what the DSP at 80 % would do at worst:

| | Instructions | Code lines missed, cold | Code lines missed, evicted |
|---|---|---|---|
| New Interface (most of it runs from flash) | 751,000 | 185 from flash | 1,243 from flash |
| Test shell, SDRAM | 521,000 | 53 from SDRAM | 434 from SDRAM |
| Test shell, in place from flash | 521,000 | 53 from flash | 1,113 from flash |

Estimate: a missed line costs about 3,000 cycles from flash (60 MHz, one data line) and 150 from SDRAM, an instruction
one cycle. The New Interface's own Home is then about 14 ms of processor time in the evicted case, and the same drawing
from SDRAM about 6 ms. With idle effects both are 5 to 6 ms, mostly writing pixels. At 80 % DSP a frame takes about
five times its processor time. These figures are for choosing a memory, not a promise.

Not in them: the sandbox's call (two interrupts-off region changes) and filling the description. `shelltest` times both.
Redrawing only changed bands is the larger saving. The SDK must keep that (DRAW answers a mask of bands).

**Measured on a pedal** (Tiny Stomp, `SHELL_TEST=1` from ac98358, 2026-12-29): a full Home, on average, with the sound running:

| DSP load | New Interface, built in | test shell, from SDRAM |
|---|---|---|
| 45 % | 21.7 ms | 3.0 ms |
| 71 % | 42.6 ms | 6.1 ms |
| 81 % | 66.9 ms | 9.1 ms |

The test shell is about as fast from SDRAM, ITCM, OCRAM and flash, and no block was late (`ovl=0`). So SDRAM it is. (The test
shell draws a much simpler Home: the columns don't compare the two ways to run the same code.) The `starve` counter rose by 16
frames twice early on, and not again in 15 runs at 81 %: cause unknown. `shelltest show` and `crash` haven't run on a pedal yet.

### 3. Shells and effects: neither reaches the other's memory

They don't share a region. `modfx_guest` closes the effects' memory while a shell runs. When the DSP interrupts the
shell and calls an effect, `call()` closes the shell's and opens the effects', then swaps back. Measured
(`tests/shell_check.py`, QEMU's Cortex-M7 with an MPU):

- 60 draws, each interrupted by at least 3 blocks of a chorus: every picture the same, the chorus's output bit for bit
  what it plays alone.
- An effect that reads or writes the shell's memory is switched off, and the shell's pixels are intact. The same the
  other way round.
- 18 misbehaving draws (writing outside, jumping into nowhere, hanging, no stack left, masking interrupts ...): only the
  shell is ended, or it is harmless. The effect plays on unchanged.
- With the protections taken out one at a time the test fails or hangs, so it does test them.

Found on the way: a module whose stack pointer is bad while it uses floats could crash the pedal, because the interrupt
saves those floats later (lazy stacking). This was so for effects too. `modfx_fault` now ends the module instead.

### 4. Room: tight, but it fits

The estimate before stage 3. What came of it: "Sizes", under stage 3.

- Measured, build 180: `.res` 255,868 of 262,144 bytes. The loader isn't in a normal build yet (nothing calls it): that
  build grew by 48 bytes of `.res` and 224 of `.text`. The loader itself is 1.5 KB of `.res.code`.
- Measured: the New Interface is 35.6 KB of code and constants (29.9 KB in `.res`, 5.7 KB in the ITCM) and packs to
  26.2 KB (LZMA). Its adapter (4.2 KB) stays in the firmware and fills the description.
- Estimate: as a packed factory shell it leaves about 3.7 KB more in `.res` than now, less the loader's 1.5 KB and what
  position-independent code and the SDK add. The ITCM gets 5.7 KB back. The new fonts take 1.5 KB of `.res`. If it gets
  too tight, the factory shell moves out of `.res` to its own place in flash.
- Memory: 384 KB holds the pixels (150 KB), the fonts (about 120 KB) and 100 KB more. The Glass style needs a second
  picture (150 KB): too much as it is. When the New Interface is a shell, the 300 KB of its two buffers in `.sdram` are
  free, and the shells' memory can grow into them.

### A place for installed shells (stage 2)

Used since stage 2: `0x00900000..0x00A80000` of the flash (1.5 MB; 3 MB before build 184). From the code and notes: the boot program copies the app from
0x20000, 0x40000 or 0x80000 only, the update loader writes only what an update file holds, and this firmware never
touched the range before. It holds the stock app's resources, like the effects' store.
"Restore to stock" and an official update write them again, which removes the shells. The rest up to 0x00E9E000 is
better left alone: the stock app's cabinet IRs (from 0x00C40000) and user IR slots (from 0x00E40000) are there.
Measured again for stage 2: in the dumps of all three pedals (Lite, Dual Stomp, Tiny Stomp) and in the last read-back,
all 768 sectors of the range are byte for byte the official file's. Units differ from it elsewhere only
(0x00E40000..0x00EDD000). No address into the range is in the boot program, the unit config or the update loader.

### Trying it on a pedal

`make SHELL_TEST=1 OUT=build-shelltest build-shelltest/v7-ui.bin` is a test build with the small shell in it. Nothing
differs until one of these USB commands comes:

- `shelltest 20`: average / fastest / slowest / cold time in µs of a Home drawn by the New Interface and by the test shell
  from each memory. Run it with an empty chain, then with one at about 80 % DSP. Look for `sdram` no slower than
  `native`, and `ovl=0`.
- `shelltest show`: the shell's Home for 3 seconds, then the screen as it was.
- `shelltest crash`: must answer `write=fault hang=time jump=fault`, with the sound going on.

## Stage 1: the New Interface draws from the description

`ui/ui_desc.inc` (part of `ui.c`) fills a `struct oss_desc` for every screen kind. `ui/ui_shell.c` keeps it with the pixels,
the fonts and the settings, and calls `ui_new_shell(struct oss_call *)`, the New Interface's only entry. Its two files
include the ABI, their own headers and nothing else. `make` links them alone with the shells' linker script and fails when a
symbol is missing.

Measured: the file linked alone, run in an empty emulated machine (its code, its memory, the call, the description and the
fonts readable, the pixels, a stack; anything else is an error), draws 1,660 descriptions taken from the running firmware
pixel for pixel, whole and changed parts only. It uses at most 1 KB of stack.

### ABI changes, and why

| Change | Why |
|---|---|
| `OSS_F_KNOB_ONLY` | The Tiny Stomp has a Back button on the screen and other hints. The model alone doesn't say it |
| `OSS_H_STOP_ON` | A stop pressed (`OSS_A_TURN`: choosing a scene) is drawn differently from one the knob is only on |
| `page.text` holds the looper's state in words | The words were the firmware's table; a shell shouldn't need a copy |
| `OSS_EQ_PTS` 152 to 146 | The New Interface's graph: a point every 2 pixels. With other points its curve would move |
| `OSS_OP_LOOK`, `OSS_T_*` | The pedal draws Settings, and picks the blocks' readable colours, so it must know what the shell draws in. The answer is a theme and flags: light, mono, own colours, pixel letters |
| Fonts TINY and `OSS_FONT_PIXEL` + id, `OSS_FONTS` 16 | The Font setting is the shell's own, and it mixes the two: the battery's digits are pixel letters in both |
| LAYOUT is asked again when the head's flags change too | The menu button is one of them (Tiny Stomp) |

Frequencies in 1000 steps and an EQ in tenths of a dB are finer than the pixels, but rounding twice can move a point by
one. The description takes the neighbouring value when that would happen on the New Interface's graph (`ds_freq`, `ds_eq`).

### LAYOUT

The New Interface answers it: menu (Tiny Stomp), preset, scenes, Preset page (not in the Live view), chain. The knob's walk
on Home runs from the answer (`ph_stops`). `ui.c` runs only the actions the New Interface uses: `NEXT_STOP` and `SCENE` for a
turn, `MENU`, `PRESETS`, `TURN` (a scene), `PRESET_PAGE` and `CHAIN` for a press. Other stops are left out of the walk. Still the firmware's rules, not in the ABI:
the outline shows after the first press and hides by itself; without an outline a turn changes the preset and a press puts the outline on the
preset; on the chain screen the stops are the firmware's (`chain_focus` says where).

### Room

Bytes, limit of `.res` 262,144:

| Build | `.res` | `.text` | OCRAM |
|---|---|---|---|
| Before stage 1 | 257,452 | 199,896 | 223,216 |
| Stage 1, without the store | 257,796 | 199,528 | 224,456 |
| Stage 1 with the store | 261,584 (560 left) | 199,712 | 224,460 |

The UI's files are compiled with three more options for size (`UI_SMALL`), which makes up for the description. Drawing costs the same.

### What stage 3 started from

- As a file: 37,512 bytes of code and constants, 4.7 KB of memory, and 150 KB more for the Glass style's second picture.
- Shell memory is 384 KB: pixels 150, all fonts 181 (smooth 122, pixel 59), description and stack 8. It fits without Glass; with it, about 120 KB are missing.
  The firmware's `shell_fb` and `glass_bg` (300 KB of SDRAM) are free then.
- Don't give every shell all the fonts: with the pixel set and TINY (63 KB more) the 96 KB of its own memory that the
  store allows no longer fit. Give TINY and the pixel set only to the New Interface, or by a flag in the header.
  `tools/osshell.py` gives the six smooth ones: a shell must expect `px` 0 for the others.
- The entry is C (`ui_new_shell`); the loader wants `oss_entry`: the Makefile's `newui.elf` shows how to link it.
- The settings are `set[0]` Style (0, 1, 3, 4, 5: not a list's row, 2 is unused), `set[1]` Colours (0 Auto, 1..20), `set[2]` Font (0 Auto, 1 pixel, 2
  smooth). The saved `ui_style` holds the id: the list needs a migration or a label for 2.
- `main.c` lists the names itself (`ui_new_set.h`). In the file they are `oss_setting` labels (16 characters: all fit).
- One thing outlives a picture besides what was drawn: `s_chain_scroll`, how far a long chain is scrolled.
- `ui.c` still draws Settings, in the colours and letters LOOK answers.
- Old and unchanged: a DSP load over 100 % shows as 0 % on pages, and as 100 % on Home.

## Stage 2: the SDK, the tool and the store

Writing a shell: `firmware/sdk/shell/README.md`. Tests: `tests/shell_sdk_check.py`, `tests/shell_check.py`, and the
"shells" part of `tests/emu_flash.py`.

### What changed in the ABI, and why

`OSS_ABI` stays 0, the draft. All of this is before any shell is out.

| Change | Why |
|---|---|
| A question is beside the screen (`oss_desc.q.ask`, `n` 0: none), not a kind of its own | A shell draws the screen and the question on it from one description. A picture depends on nothing drawn before |
| `OSS_ASK` is only a bit in `screens` | The pedal draws questions for a shell without it. SDK shells always have it |
| `oss_theme` has `good`, `warn`, `bad` | The pedal's themes have them, light ones with darker values. 0, 0, 0: the SDK picks |
| Fonts HUGE and NOTE, room for 8 | The New Interface uses those sizes. A font missing (`px` 0): the next smaller one is used |
| The menu's rows have a name and a value (`oss_item`), the head is 512 bytes | The New Interface's menu shows both |
| Places on a frequency axis are 0..1000 (`OSS_FREQ`), an EQ's response is in tenths of a dB, levels are `oss_meter` | They were in the New Interface's own pixels, which fit only its layout |
| LAYOUT is asked again when the settings or Home's flags, preset or number of blocks change | Its stops depend on them |

### How the SDK redraws only what changed

A drawing function runs twice. First each call only adds itself (what, where, colours, text) to the sums of the cells it
covers, 32 x 8 pixels each. Then it runs again for at most three areas whose sums differ from the last draw's, clipped to
them. So the shell does nothing for it, and must not depend on anything but the description and the settings.
Measured (Unicorn, instructions): a whole Home is 0.3 to 1.1 million, one where nothing changed 36,000 to 49,000, one where a
level moved about 100,000.

The same source draws the same picture on a computer and on the pedal's processor. That needs `-ffp-contract=off` and
`-fno-math-errno` on both. `osshell.py build` compares every picture.

### The store

`drivers/shellstore.h`: 12 places of 128 KB (24 before build 184). Place 0 has the chosen shell and the settings' values (stage 4).
Places 1 to 11 hold a shell each: a 64-byte record, then the file. At most 10 are installed, so an update always has a
free place. Order of an install: erase, file, check, record, check, erase the old version's record. The emulator cuts
the power after and in the middle of each flash operation: always the old version or the new one, whole.

The store checks a file before it writes: whole, for this ABI, for this pedal, its parts and settings add up, at most 128 KB of code
and 96 KB of its own memory. Whether it runs is only known by starting it.

### USB commands

As the effects' (`analysis/modules-install.md`): text, strings percent-encoded, USB only for `shput`.

| Command | Reply |
|---|---|
| `shlist` | `shlist n=<count>/<most> max=<largest file> format=<n> abi=<n> sum=<changes with the list> cur=<num>` |
| `shinfo <i>` (0..n-1) | `shinfo i= num= factory=<0\|1> off=<0\|1> hidden=<0\|1> ver= abi= state=ok\|older\|newer\|model size= screens= models= id= name= author= settings=<n> s0=<name>,<key>,<type>,<lo>,<hi>,<default>,<step>,<unit>,<choices joined by ;> s1=...` |
| `shput <len> <crc32>` | `ready`, then the file's bytes, then `ok shput num= id=` or `err shput <why>` |
| `shdel <num>` | `ok shdel` or `err shdel <why>`. The New Interface (its name on the pedal: Experimental): off the lists (`hidden=1`), its settings at their defaults; an update or Reset Settings leaves it so |
| `shrestore <num>` | `ok shrestore` or `err shrestore no such shell`: the New Interface back in the lists |
| `shsel <num>` | `ok shsel num=` or `err shsel <why>`: choose one; 0: the original interface. Why also: `failed` |
| `shget <num>` | `shget num= <key>=<value> ...`: all its settings |
| `shset <num> <key> <value>` | `ok shset num= <key>=<value>` or `err shset <why>` (`no such shell`, `no such setting`, `range`, `flash`): saved, and shown at once if it is chosen |

`n` counts the New Interface (always `shinfo 0`), `most` only the installed ones. `cur` is what really draws: 0 for the
original interface, also when the chosen shell was stopped. `off=1`: stopped after a failure; `shsel` clears it. The
status line's `sgen=` changes when a shell is chosen, stopped, installed, deleted or one of its settings changes.
An upload that is cut off ends when the port closes, or after 3 s.

state: `older` / `newer` made for another firmware (its settings aren't told then), `model` for another pedal. type: 0 a list, 1 a
switch, 2 a number. screens, models: bits (`enum oss_kind`, `oss_model`). `num` is made from the id as an effect's. The
same id again replaces the shell. Why: `size`, `crc`, `not a shell`, `made for older firmware`, `made for newer
firmware`, `length`, `damaged`, `too big`, `bad id`, `code too big`, `needs too much memory`, `not made for this pedal`,
`id clash`, `full`, `flash`, `no such shell`.

### Room

Build 180, measured: `.res` 255,916 to 259,524 bytes of 262,144 (+3,608), ITCM +88 bytes, `.sdram` +100,608 (the upload buffer holds a shell now).
The new fonts add about 1.5 KB of `.res`. What is then left, about 1 KB, doesn't hold the loader (1.5 KB) and
the code to choose a shell. So **the next stage needs more room first**: move something out of `.res`, or let the resource area
grow (0x60100000 up to the staged copy at 0x60180000: to be checked with the updaters). The `SHELL_TEST=1` build
leaves the store and its commands out, or it wouldn't fit.

## Stage 3: the New Interface as a file

- **The file**: `ui/ui_new_file.h` has its header, settings and their choices, `make` links its drawing alone and
  `tools/uinew.py` puts the two together: `newui.osshell`, 38,728 bytes, 27,342 packed (LZMA, as the effects) in the resource
  area. When it is needed the pedal unpacks it into SDRAM, checks its CRC and loads it like any other shell.
- **`ui/ui_shell.c`** calls the shell that is loaded, whichever it is. A screen the shell doesn't list, or declines, is
  drawn by `ui.c` as in the original interface. The same for a question, and for Home's stops when it gives none.
- **Memory**: the shells' area is 768 KB now, 0x80080000..0x80140000: 128 KB of code, 640 KB of memory (Glass needs a second
  picture, 150 KB). `.sdram` starts after it and has 768 KB. The memory's MPU region is 2 MB with five eighths switched off:
  effects, looper and framebuffer stay out of a shell's reach (`tests/emu_mpu.py`, `tests/shell_check.py`).
- **Fonts**: `OSS_HF_ALL_FONTS` in the header's flags asks for TINY and the pixel letters. The New Interface sets it.
- **Room**: the New Interface's code left `.res` and the ITCM; the loader and `apps/v7-ui/shells.h` went into the ITCM, where
  the freed room was. The effects' code pool is 256 bytes smaller.
- **`NEWUI_BUILTIN=1`** builds the New Interface in as before, to compare speeds on a pedal (`perf bench` in both builds).
  It fits, but without the USB commands for shells, and it runs no other shell. `SHELL_TEST=1` leaves those commands out too.

Checked: 7,935 pictures (five styles, three fonts, 21 colours, all kinds of screen, Dual Stomp and Tiny Stomp) against the commit before: no pixel
differs. 9,000 random steps with the knob and buttons: the same states and pictures. In QEMU with a real MPU it draws 301
screens and touches only its own memory. It uses 1 KB of its 8 KB of stack.

### Sizes, bytes

| | Before (ac98358) | After | Limit |
|---|---|---|---|
| `.res` | 261,584 | 260,228 | 262,144 |
| ITCM (`.text`) | 199,712 | 199,992 | |
| Room for effects' code | 53,632 | 53,376 | at least 49,152 |
| `.bss` | 233,340 | 233,356 | |
| OCRAM | 224,460 | 220,268 | |
| `.sdram` | 1,023,832 | 720,144 | 786,432 (was 1 MB) |

### Drawing, instructions

Counted in Unicorn: 280 cases, five styles, every kind of screen. The sandbox's call is in it, waiting for memory isn't.

| | Built in | From the file | Median |
|---|---|---|---|
| Nothing changed | 2.93 M | 2.94 M | +0.2 % |
| DSP load changed | 17.83 M | 18.65 M | +7.9 % |
| One turn of the knob | 64.02 M | 65.05 M | +2.7 % |
| A full picture | 153.85 M | 154.95 M | +1.2 % |

The original interface: the same (10 instructions more). The pedal hasn't timed the file yet. Its code now comes from SDRAM
instead of flash, which was no slower for the test shell.

## Stage 4: choosing one

Settings > Appearance: the row **Shell** where **Use New Interface** was: Original, New Interface, then the installed ones that
run here. The chosen one's settings follow, then Ask Before Losing Edits. Code: `apps/v7-ui/shells.h`.

Decisions, with the reason:

| Decision | Why |
|---|---|
| The row changes the shell when its list is closed, not as it is turned | Loading each one passed would write the flash and stop the menu |
| Ask Before Losing Edits and Home Screen: Live work with every shell | They are the firmware's. A shell may draw Live as its normal Home |
| A shell keeps its values until it is deleted, also through updates | By key, as the SDK says |
| `new_ui`, `ui_style`, `scheme`, `ui_font` stay in the settings image and over USB, both ways | An older Manager, an older firmware and old backups go on working. With another shell chosen, `new_ui` reads 0 |
| Power-on hold: **the edit knob, until Home appears** | Every pedal has it. Both footswitches is update mode, and nothing else reads the knob then. It is read after the outputs settled, about a second after power-on |
| That hold also saves Original as the choice | Else the next power-on would start the same shell again |
| A shell is started only when the sound runs | The audio interrupt is what ends one that hangs |

### Place 0

`drivers/shellval.h`: 32 sectors, each save a whole copy in the next one (a number that counts up, a CRC). The newest whole
copy counts. It has the chosen shell, every value that was set, how often a shell failed, and the four old settings as they
were. At start, an old setting that is not as in the copy was changed by something else since (an older firmware, a
restored backup), and counts. With no copy at all, the settings image is taken over: this is the update from build 180 or 181.
The copy is written before the settings image, and a byte behind it says when that one followed, so that a power cut between
the two isn't taken for a change.

Behind each copy, one byte is cleared when a shell starts and another once it has drawn for 0.1 s. Only the first: the pedal
restarted while it was starting.

### When a shell fails

It is ended (the sandbox does that), the original interface shows "<name> stopped" (or "can't start", "is off"; its message line has room for about 30 characters), and the choice stays: the next power-on
tries again. After the third time since it was chosen, or a restart while it was starting, it stays off until it is chosen again.

Tests: `tests/emu_flash.py`, 8j. Power is cut after and in the middle of every flash operation of seven changes: always the old
state or the new one.

## Stages

0. Proof: a tiny shell loaded and drawing in the emulator; a hanging and a crashing one ended with the audio running;
   the four answers above. **Stop here if speed or protection doesn't work out.**
1. The boundary: `osshell_abi.h` and the flat description. The New Interface, still built in, draws from it; every
   screen identical to before.
2. Host and SDK: loader, store, USB commands, `tools/osshell.py`, example shells, docs. **Done.**
3. The New Interface becomes a real shell file, shipped with the firmware. Its settings and saved values carry over. **Done.**
4. The original interface listed as the built-in shell; the switch "Use New Interface" becomes the Shell list, with
   old settings migrated. It must look exactly as now. **Done.**
5. The Manager (web and desktop): install, choose, remove, settings. Later: a shared library of shells like the
   effects one.

Each stage is its own commits, with run_all, and screens compared with the stage before. A pedal test after 0 and 3.
Stages 1 to 4 edit the same files, so one agent at a time there; the SDK tool and docs (2) and the Manager (5) can go in
parallel once the ABI is fixed.
