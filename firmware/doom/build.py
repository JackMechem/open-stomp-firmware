#!/usr/bin/env python3
"""Build the game's image: python3 -I doom/build.py SOURCES OUT   (from firmware/, with the firmware's compiler)

SOURCES: third_party/doomgeneric (https://github.com/ozkl/doomgeneric at e257a09527062bfb986b6e5e0780839b6cbd5b71)
OUT: gets doom.elf, and doom.bin, which goes to the pedal."""
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
src, out = Path(sys.argv[1]), Path(sys.argv[2])
CPU = "-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard".split()
FLAGS = CPU + ("-O2 -g -ffunction-sections -fdata-sections -fno-strict-aliasing -fwrapv -std=gnu11 -DFEATURE_SOUND "
               "-DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -DNORMALUNIX -D_DEFAULT_SOURCE").split()
STRICT = ["-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers"]
OURS = ("i_video.c", "i_input.c", "icon.c")                # (port.c has these, or nothing needs them)
SKIP = ("doomgeneric_", "i_allegro", "i_sdl")              # (other systems')
# an error ends the game with its message, before anything that asks the operating system for a window
EDITS = {"i_system.c": [("    // Shutdown. Here might be other errors.\n",
                         "    extern void port_fail(const char *);\n    port_fail(msgbuf);\n")]}

tree = out / "src"
FLAGS += [f"-ffile-prefix-map={tree}/=", f"-ffile-prefix-map={HERE}/="]      # (the same image wherever it is built)
tree.mkdir(parents=True, exist_ok=True)
jobs = [(HERE / "port.c", STRICT), (HERE / "files.c", STRICT)]
for f in sorted(src.glob("*.[ch]")):
    if f.name in OURS or f.name.startswith(SKIP):
        continue
    text = f.read_text(encoding="latin-1")
    for old, new in EDITS.get(f.name, []):
        if text.count(old) != 1:
            sys.exit(f"build.py: {f.name}: {old!r} is there {text.count(old)} times, not once")
        text = text.replace(old, new)
    (tree / f.name).write_text(text, encoding="latin-1")
    if f.suffix == ".c":
        jobs.append((tree / f.name, ["-w"]))


def compile_(job):
    f, warn = job
    o = out / (f.stem + ".o")
    r = subprocess.run(["arm-none-eabi-gcc", *FLAGS, *warn, f"-I{tree}", f"-I{HERE}", f"-I{HERE}/include", "-c", str(f), "-o", str(o)],
                       capture_output=True, text=True)
    return o, r.returncode, r.stderr


with ThreadPoolExecutor(8) as ex:
    done = list(ex.map(compile_, jobs))
bad = [e for _, c, e in done if c]
if bad:
    sys.exit("\n".join(bad))
elf = out / "doom.elf"
r = subprocess.run(["arm-none-eabi-gcc", *CPU, "--specs=nano.specs", "-nostartfiles", "-T", str(HERE / "doom.ld"), "-Wl,--gc-sections",
                    "-Wl,--no-warn-rwx-segments", *[str(o) for o, _, _ in done], "-lm", "-o", str(elf)], capture_output=True, text=True)
if r.returncode:
    sys.exit(r.stderr)
subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", str(elf), str(out / "doom.bin")], check=True)
print(f"{out / 'doom.bin'}: {(out / 'doom.bin').stat().st_size} bytes")
