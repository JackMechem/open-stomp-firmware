#!/usr/bin/env python3
"""Shells in the sandbox (firmware/drivers/shell.c, modfx.c's modfx_guest) on a Cortex-M7 with a real MPU: QEMU's
mps2-an500, set up as in tests/modfx_check.py (firmware/harness/qemu_modfx/shells.h).

  - a tiny shell draws Home into its buffer: the same picture from a copy, in place, and with the DSP interrupt running a
    chorus in the middle of every draw; the chorus plays exactly what it plays alone;
  - an effect that reads or writes the shell's memory, and a shell that does anything it may not (writing outside,
    jumping nowhere, hanging, a bad stack pointer, masking interrupts ...): it alone is ended, for the right reason;
  - damaged files are refused.
QEMU has no caches and no real memory speeds: nothing here says how fast a shell is on a pedal."""
import os, shutil, struct, subprocess, sys, tempfile

TOP = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FW = os.path.join(TOP, "firmware")
sys.path.insert(0, os.path.join(TOP, "tools"))
import osfx, osshell_pack  # noqa: E402,E401

QEMU = shutil.which("qemu-system-arm")
if not QEMU:
    sys.exit("shell_check: qemu-system-arm not found")
BASE = "0x60280000u"

with tempfile.TemporaryDirectory() as tmp:
    t = sys.argv[sys.argv.index("--keep") + 1] if "--keep" in sys.argv else tmp
    os.makedirs(t, exist_ok=True)
    files = []
    for name, h in (("chorus", os.path.join(FW, "sdk/effects/chorus.h")), ("poke", os.path.join(TOP, "tests/data/shell/poke.h"))):
        out = os.path.join(t, name + ".osfx")
        r = subprocess.run([sys.executable, "-I", os.path.join(TOP, "tools/osfx.py"), "build", h, "-o", out, "--unchecked"],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit(f"shell_check: building {name}: {r.stdout}{r.stderr}")
        files.append(open(out, "rb").read())
    tiny, crimes = os.path.join(FW, "sdk/shell/test/tiny_home.cpp"), os.path.join(TOP, "tests/data/shell/crimes.cpp")
    for name, src, pie in (("tiny", tiny, False), ("tiny-pie", tiny, True), ("crimes", crimes, False)):
        elf = os.path.join(t, name + ".elf")
        osshell_pack.build(src, elf, pie)
        files.append(osshell_pack.pack(elf, "test." + name, name, stack=2048, pie=pie))
    pack, off = bytearray(struct.pack("<I", len(files))), (4 + 8 * len(files) + 31) & ~31
    for f in files:
        pack += struct.pack("<II", off, len(f))
        off += (len(f) + 31) & ~31
    pack += bytes(-len(pack) % 32)
    for f in files:
        pack += f + bytes(-len(f) % 32)
    open(os.path.join(t, "pack.bin"), "wb").write(pack)

    elf = os.path.join(t, "qemu_shell.elf")
    q = os.path.join(FW, "harness/qemu_modfx")
    r = subprocess.run(["arm-none-eabi-gcc", *osfx.make_var("CFLAGS").split(), "-DQEMU_SHELLS", "-DFXMODS_NO_COLD", "-DSHELL_NO_LOOPER",
                        f"-DSHELL_BASE={BASE}", "-T", os.path.join(q, "qemu.ld"), os.path.join(q, "main.c"), "drivers/modfx.c",
                        "drivers/shell.c", "drivers/shell_file.c", "drivers/mem.c", "apps/common/mini_libc.c", "-lgcc", "-Wl,--no-warn-rwx-segments", "-o", elf],
                       cwd=FW, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"shell_check: building the test firmware:\n{r.stderr}")
    try:
        r = subprocess.run([QEMU, "-M", "mps2-an500", "-nographic", "-monitor", "none", "-serial", "stdio",
                            "-semihosting-config", "enable=on,target=native", "-icount", "shift=0,align=off,sleep=off",
                            "-kernel", elf, "-device", f"loader,file={os.path.join(t, 'pack.bin')},addr=0x60800000,force-raw=on"],
                           capture_output=True, text=True, timeout=180)
        out = r.stdout + r.stderr
    except subprocess.TimeoutExpired as ex:
        out = (ex.stdout or b"").decode(errors="replace") + "\n(timed out)"

print(out.rstrip())
sys.exit(1 if "FAIL" in out or "all ok" not in out else 0)
