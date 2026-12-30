#!/usr/bin/env python3
"""The shell SDK (firmware/sdk/shell) and tools/osshell.py.

  - the example shells: built, drawn on this computer and in the emulated sandbox (osshell.py build: every picture the
    same, no memory but their own), nothing over other text or off the screen; and through the pedal's own loader
    (drivers/shell.c) on a Cortex-M7 with a real MPU (QEMU), whole and painting only what changed;
  - the New Interface's file, the same way;
  - osshell.py: a new shell builds as it is; wrong shells get a message that says what is wrong."""
import os, re, shutil, struct, subprocess, sys, tempfile, zlib

TOP = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FW = os.path.join(TOP, "firmware")
sys.path.insert(0, os.path.join(TOP, "tools"))
import osfx, osshell as O  # noqa: E402,E401

bad = 0


def check(name, ok, detail=""):
    global bad
    bad += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name} {detail}", flush=True)


def tool(*a, cwd=None):
    r = subprocess.run([sys.executable, "-I", os.path.join(TOP, "tools/osshell.py"), *a], capture_output=True, text=True, cwd=cwd)
    return r.returncode, r.stdout + r.stderr


with tempfile.TemporaryDirectory() as t:
    files = [open(O.fonts_file(), "rb").read()]
    for name in ("stage", "dashboard"):
        src = os.path.join(FW, "sdk/shell/shells", name + ".h")
        try:
            f, inf, cost, small, used, p, (js, notes, steps), given, px = O.make(src)
        except SystemExit as ex:
            check(f"{name}: builds and draws the same in the emulated sandbox", False, str(ex))
            continue
        check(f"{name}: builds and draws the same in the emulated sandbox", True, f"{len(f):,} bytes, {len(js)} pictures, stack {used:,}")
        wrong = [n for l in notes.values() for n in l if not n.startswith("cut")]
        check(f"{name}: no text over other text or off the screen", not wrong, str(wrong[:3]) if wrong else "")
        check(f"{name}: painting only what changed gives the same pictures", not steps, str(steps[:3]) if steps else "")
        most = max(cost.values())
        check(f"{name}: a whole screen under 1.5 M instructions", 100_000 < most[0] < 1_500_000, f"{most[0]:,} ({most[1]})")
        check(f"{name}: a draw where nothing changed under 0.1 M", 5_000 < small["nothing"] < 100_000, f"{small['nothing']:,}")
        files += [f, b"".join(g + struct.pack("<I", zlib.crc32(i.tobytes()) & 0xFFFFFFFF) for g, i in zip(given, px))]

    # ---- the pedal's loader
    qemu = shutil.which("qemu-system-arm")
    elf, q = os.path.join(t, "shots.elf"), os.path.join(FW, "harness/qemu_modfx")
    r = subprocess.run(["arm-none-eabi-gcc", *osfx.make_var("CFLAGS").split(), "-DQEMU_SHOTS", "-DFXMODS_NO_COLD", "-DSHELL_NO_LOOPER",
                        "-DSHELL_BASE=0x60280000u", "-T", os.path.join(q, "qemu.ld"), os.path.join(q, "main.c"), "drivers/modfx.c",
                        "drivers/shell.c", "drivers/shell_file.c", "drivers/mem.c", "apps/common/mini_libc.c", "-lgcc",
                        "-Wl,--no-warn-rwx-segments", "-o", elf], cwd=FW, capture_output=True, text=True)
    made = r

    def loader(name, files):
        pack, off = bytearray(struct.pack("<I", len(files))), (4 + 8 * len(files) + 31) & ~31
        for f in files:
            pack += struct.pack("<II", off, len(f))
            off += (len(f) + 31) & ~31
        pack += bytes(-len(pack) % 32)
        for f in files:
            pack += f + bytes(-len(f) % 32)
        open(os.path.join(t, "pack.bin"), "wb").write(pack)
        out = made.stderr
        if not made.returncode and qemu:
            try:
                r = subprocess.run([qemu, "-M", "mps2-an500", "-nographic", "-monitor", "none", "-serial", "stdio",
                                    "-semihosting-config", "enable=on,target=native", "-icount", "shift=0,align=off,sleep=off",
                                    "-kernel", elf, "-device", f"loader,file={os.path.join(t, 'pack.bin')},addr=0x60800000,force-raw=on"],
                                   capture_output=True, text=True, timeout=300)
                out = r.stdout + r.stderr
            except subprocess.TimeoutExpired as ex:
                out = (ex.stdout or b"").decode(errors="replace") + "\n(timed out)"
        print(out.rstrip())
        check(name, "all ok" in out and "FAIL" not in out, "" if qemu else "qemu-system-arm not found")

    loader("the pedal's loader and sandbox (QEMU)", files)

    # ---- the New Interface, the file the firmware is shipped with: every kind of screen in every style, in memory of its own only.
    # (The letters it asks for besides the six are stand-ins: the pedal makes those itself. What it looks like: ui_preview, emu_flash)
    b = os.path.join(t, "b")
    r = subprocess.run(["make", "-C", FW, f"OUT={b}", f"{b}/newui.S"], capture_output=True, text=True)
    check("the New Interface's file is made", r.returncode == 0, r.stderr[-400:])
    if not r.returncode:
        f, fonts = open(f"{b}/newui.osshell", "rb").read(), bytearray(files[0])
        for to, of in ((6, 0), (8, 0), (9, 1), (10, 2), (11, 3), (12, 4), (14, 0)):
            fonts[16 * to:16 * to + 16] = fonts[16 * of:16 * of + 16]
        try:
            p, shots = O.Pedal(f, bytes(fonts)), b""
            for k, g in enumerate(given):
                g = g[:O.DESC + 24] + struct.pack("<12i", (q := k // 12) % 5, q % 21, q % 3, *[0] * 9) + g[O.DESC + 72:]
                if not k and p.run(1, g)[0] != 1:
                    raise O.Bad("it refused to start")
                p.run(2, g)
                if p.run(3, g, 1)[0] != 1:
                    raise O.Bad(f"picture {k}: declined")
                shots += g + struct.pack("<I", zlib.crc32(p.shot().tobytes()) & 0xFFFFFFFF)
            room = struct.unpack_from("<I", f, 36)[0]
            check("the New Interface: touches its own memory only; stack", p.stack_used() + 1024 <= room, f"{len(given)} pictures, {p.stack_used():,} of {room:,}")
            loader("the New Interface in the pedal's loader and sandbox (QEMU)", [bytes(fonts), f, shots])
        except O.Bad as ex:
            check("the New Interface: touches its own memory only", False, str(ex))

    # ---- the tool
    rc, o = tool("new", "My First Shell", "--author", "Test", cwd=t)
    src = os.path.join(t, "my_first_shell.h")
    rc2, o2 = tool("build", src, "-o", os.path.join(t, "a.osshell"))
    check("a new shell builds as it is", rc == 0 and rc2 == 0 and "checked in the emulator" in o2, "" if rc2 == 0 else o + o2)
    rc, o = tool("preview", src, "-o", os.path.join(t, "p"), "--only", "home-split")
    check("preview writes its pictures and a page", rc == 0 and os.path.exists(os.path.join(t, "p/index.html")) and
          os.path.exists(os.path.join(t, "p/lite/home-split.png")), o if rc else "")
    text = open(src).read()

    def wrong(name, want, *edits, cmd="build"):
        s = text
        for a, b in edits:
            assert a in s, a
            s = s.replace(a, b, 1)
        p_ = os.path.join(t, "wrong.h")
        open(p_, "w").write(s)
        rc, o = tool(cmd, p_, "-o", os.path.join(t, "w.osshell"))
        check(f"wrong: {name}", rc != 0 and re.search(want, o), "" if rc and re.search(want, o) else f"{rc} {o[-400:]}")
    draw = "        oss::Box all = oss::SCREEN.inset(8, 6);\n"
    wrong("no id", "has no id", ('.id("test.my-first-shell")', ""))
    wrong("a bad id", "only, at most 24", ('.id("test.my-first-shell")', '.id("Test Shell")'))
    wrong("two settings with one key", "another one's too", ('"Show the Chain", 2', '"Show the Chain", 1'))
    wrong("no screen", "draws no screen", ("void home(oss::Canvas &g, const oss_home &h)", "void house(oss::Canvas &g, const oss_home &h)"))
    wrong("no OS_SHELL", "exactly one OS_SHELL", ("OS_SHELL(MyFirstShell)", ""))
    wrong("a typing mistake: the compiler's message", "error:.*nonsense", (draw, draw + "        nonsense();\n"))
    # (only the pedal's build does these: on this computer they would end the preview)
    arm = "\n#ifdef __arm__\n        {}\n#endif\n"
    wrong("writes where it may not", r"touched something that isn't its own \(.*wrong\.h:\d+", (draw, draw + arm.format("*(volatile int *)0x20000000 = 1;")))
    wrong("never ends", "takes too long", (draw, draw + arm.format("while (h.preset) asm volatile(\"\");")))
    wrong("too much stack", "ran out of stack", (draw, draw + arm.format("volatile char big[90000]; for (int i = 90000; i--;) big[i] = 1; g.fill({0, 0, big[h.preset], 1}, 0);")))
    wrong("too much memory", "memory", (draw, draw + arm.format("static int big[60000]; big[h.preset] = 1; asm volatile(\"\" :: \"r\"(big));")))
    wrong("another picture there than here", "not as on this computer", (draw, draw + arm.format("g.fill({0, 0, 9, 9}, 0xFFFF);")))
    wrong("a picture that depends on what was drawn before", "painting only what changed", (draw, draw + "        g.fill({0, 0, 9, 9}, (uint16_t)n++);\n"),
          ("    int at_preset = 0,", "    int n = 0;\n    int at_preset = 0,"), cmd="preview")
print("all ok" if not bad else f"{bad} FAILED")
sys.exit(bad != 0)
