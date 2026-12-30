# Doom on the pedal

The game from [doomgeneric](https://github.com/ozkl/doomgeneric) (`../third_party/doomgeneric/`), and what makes it run on the
pedal. It isn't in the firmware: Open Stomp Manager sends the game's image and the player's own data file (a WAD) to the
looper's memory over USB, and it is gone when the pedal restarts.

| File | What |
|---|---|
| `doom_abi.h` | What the firmware and the image share: where things are, and `struct doom_call` |
| `port.c` | The game's side: its own stack, the picture, controls, sound effects |
| `files.c` | The WAD and saved games as files in memory, and the C library's needs |
| `build.py`, `doom.ld` | Build `doom.elf` and `doom.bin` |
| `../apps/v7-ui/doom.h` | The firmware's side: the USB commands, the loop that runs the game, the sound |

## Build

From `firmware/`, with its compiler:

    python3 -I doom/build.py third_party/doomgeneric OUT

`doom.bin` goes into Open Stomp Manager (`app/src-tauri/doom/`). Or send it from a computer: `python3 tools/doom.py OUT/doom.bin GAME.wad`.

## Over USB

| Command | Answer | |
|---|---|---|
| `doom load` | `ok doom base=<address>` | Empties the looper. `loopwrite <sample> <bytes> <crc32>` then writes at base + 2 × sample |
| `doom <bytes>` | `ok doom` | Starts it: the image is at `DOOM_CODE`, a WAD of that many bytes at `DOOM_WAD` |
| `doom` while it runs | `ok doom ms= pictures= stopped= lost= semc= at=` | How it goes |
| `doom stop` | (the pedal restarts) | |

While it runs, every other command gets `err doom is running`.

## How it runs

- **In the sandbox that shells use** (`drivers/modfx.h`): the game can write only from `DOOM_RAM` to `DOOM_END`. If it fails, the
  screen says so, and the knob restarts the pedal.
- **As a coroutine.** Doom expects to own the computer. It has its own stack and gives control back at each picture and each wait.
- **The sound goes on.** The DSP interrupt plays the preset as always, then adds the game's effects. There is no music.
- **It ends with a restart**, so nothing has to be put back.

## Known: lost writes

On a pedal, the first picture of a level can bring an imprecise bus error (CFSR 0x400): a write the memory bus refused, reported too late to say
which. In four minutes of demos there were two, at the same instruction, whose own writes are valid. In the emulator, which allows writes to
the game's memory only, there are none. The cause isn't known. The game goes on (`modfx_lost`) and `lost=` counts them. Shells and effect modules still end on one.

## Checks

Both need a WAD, so they aren't in `run_all.sh`:

    python3 -I tests/doom_check.py OUT/doom.elf GAME.wad PICTURES
    python3 -I tests/doom_fw_check.py firmware/BUILD/v7-ui.elf OUT/doom.bin GAME.wad PICTURE.png

## Licence

The image as a whole is GPL-3.0: the port is, like the firmware. Doom's source is GPL-2.0-or-later (id Software, Simon Howard and others), and
`sha1.c` GPL-3.0-or-later. The game's data is not free: never add a WAD here.
