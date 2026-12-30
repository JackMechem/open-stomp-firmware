"""Doom (firmware/doom) in the emulator, without the firmware: its image and a game file where the firmware puts them, called as
the firmware does. Plays a list of button presses and keeps pictures.

    python3 -I tests/doom_check.py OUT/doom.elf GAME.wad PICTURES"""
import struct
import sys
import zlib
from pathlib import Path

from unicorn import UC_ARCH_ARM, UC_HOOK_BLOCK, UC_HOOK_INTR, UC_MODE_MCLASS, UC_MODE_THUMB, Uc, UcError
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_MSP, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M7)

CODE, RAM, WAD, END = 0x80800000, 0x80900000, 0x80B00000, 0x82000000
FB, STACK, SND = RAM + 0x8000, RAM + 0x2F000, 4096
LEFT, RIGHT, KNOB, HOME = 1, 2, 4, 8


def png(path, fb):
    rows = bytearray()
    for y in range(240):
        rows.append(0)
        for x in range(320):
            v = fb[2 * (y * 320 + x)] | fb[2 * (y * 320 + x) + 1] << 8
            rows += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
    ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", 320, 240, 8, 2, 0, 0, 0)) +
                     ch(b"IDAT", zlib.compress(bytes(rows))) + ch(b"IEND", b""))


class Game:
    def __init__(self, image, wad):
        mu = self.mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
        mu.mem_map(CODE, 0x100000, 5)                      # read, run: a write is an error
        mu.mem_map(RAM, END - RAM, 3)                      # read, write
        mu.mem_map(0x1000, 0x1000, 5)
        mu.mem_write(0x1000, b"\x00\xdf\xfe\xe7")          # where a call returns to: svc 0
        mu.mem_map(0xE000E000, 0x1000)
        mu.mem_write(CODE, image)
        mu.mem_write(RAM, b"\xa5" * (WAD - RAM))           # (what the memory held before: nothing to rely on)
        mu.mem_write(RAM, b"\0" * 0x8000)
        mu.mem_write(WAD, wad)
        self.image = image
        self.size, self.entry = struct.unpack("<II", image[8:16])
        self.wad, self.ms, self.n, self.rd = len(wad), 0, 0, 0
        self.frames, self.sound, self.cost = 0, bytearray(), []
        mu.reg_write(UC_ARM_REG_MSP, STACK)
        mu.mem_write(0xE000ED88, struct.pack("<I", 0xF << 20))
        mu.hook_add(UC_HOOK_INTR, lambda uc, i, d: uc.emu_stop())
        self.bytes = 0                                     # of code run: about three an instruction
        mu.hook_add(UC_HOOK_BLOCK, self._block)

    def _block(self, uc, at, size, d):
        self.bytes += size

    def call(self, buttons=0, turn=0, took=None):
        mu = self.mu
        mu.mem_write(RAM, struct.pack("<IIIiII", self.ms, buttons, self.wad, turn, 0, self.rd))
        mu.reg_write(UC_ARM_REG_SP, STACK)
        mu.reg_write(UC_ARM_REG_R0, RAM)
        mu.reg_write(UC_ARM_REG_LR, 0x1001)
        self.bytes = 0
        mu.emu_start(self.entry | 1, 0)
        self.cost.append((self.bytes // 3, self.ms, struct.unpack("<I", mu.mem_read(RAM + 24, 4))[0]))
        assert mu.reg_read(UC_ARM_REG_SP) == STACK, "the stack isn't back where it was"
        state, wr = struct.unpack("<II", mu.mem_read(RAM + 24, 8))
        if state == 3:
            raise SystemExit("the game stopped: " + bytes(mu.mem_read(RAM + 32, 96)).split(b"\0")[0].decode())
        if state == 1:
            self.frames += 1
        self.ms += took or (28 if state == 1 else 1)
        want = self.ms * 48
        while self.rd < min(wr, want):                     # what the pedal plays meanwhile
            k = self.rd % SND
            self.sound += mu.mem_read(RAM + 128 + 4 * k, 4)
            self.rd += 1
        return state


def main():
    elf, wad, out = Path(sys.argv[1]), Path(sys.argv[2]).read_bytes(), Path(sys.argv[3])
    out.mkdir(parents=True, exist_ok=True)
    g = Game(elf.with_suffix(".bin").read_bytes(), wad)
    shots = 0

    def run(ms, buttons=0, turn=0, name=None):
        nonlocal shots
        end = g.ms + ms
        while g.ms < end:
            if g.call(buttons, turn) == 2:
                return True
            turn = 0
        if name:
            shots += 1
            png(out / f"{shots:02d}-{name}.png", g.mu.mem_read(FB, 153600))
            print(f"{name}: {g.ms} ms, {g.frames} pictures", flush=True)

    press = lambda b, t=60: (run(t, b), run(200))
    run(3000, name="title")
    press(KNOB); run(600, name="menu")
    press(KNOB); press(KNOB); run(300, name="skill")
    press(KNOB); run(2500, name="level")
    run(900, LEFT, name="forward")
    run(300, 0, 6); run(400, name="turned")
    run(500, KNOB, name="fire")
    run(200); run(600, RIGHT); run(100, name="back")
    run(900, LEFT | RIGHT); run(300, name="menu-again")
    press(LEFT | RIGHT, 900) if False else None
    for _ in range(2):
        run(60, 0, 1); run(150)
    run(100, name="menu-turned")
    # save the game (fourth in the menu; it is on the third), look at the options, load it again, and quit
    run(60, 0, 1); run(150); press(KNOB); run(300, name="save"); press(KNOB); run(200, name="save-name"); press(KNOB); run(1500, name="saved")
    run(1500, LEFT, name="walked-on")
    press(HOME); run(60, 0, -1); run(150); press(KNOB); run(300, name="load"); press(KNOB); run(2500, name="loaded")
    run(300, RIGHT | 0); run(200)
    for w in (16, 32):
        press(w); run(900, name=f"weapon-{w}")
    press(HOME); run(60, 0, 3); run(300, name="quit"); press(KNOB); run(400, name="quit-ask")
    assert run(60, KNOB) or run(4000), "Quit Game didn't end it"
    # the title and the demos of the data, for four minutes
    g2 = Game(g.image, wad)
    while g2.ms < 240000:
        g2.call()
    print("demos:", g2.frames, "pictures")
    for bad in (b"PWAD" + wad[4:], wad[:200000], b"IWAD" + bytes(5000), wad[:4] + b"\xff" * 8 + wad[12:]):
        b = Game(g.image, bad)
        try:
            while b.ms < 5000:
                b.call()
            print("a bad file wasn't refused")
        except SystemExit as e:
            print(e)
        except UcError as e:
            print("a bad file ends in the sandbox:", e)
    g.cost += g2.cost
    c = sorted(x for x in g.cost if x[2] == 1)
    print("instructions, about: a picture usually", c[len(c) // 2][0], "the most", c[-1][:2], "; the longest call", max(g.cost)[:2])
    (out / "sound.s16").write_bytes(g.sound)
    print("loud:", max((abs(v[0]) for v in struct.iter_unpack("<h", bytes(g.sound))), default=0), "seconds:", len(g.sound) / 192000)


main()
