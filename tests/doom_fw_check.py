"""The firmware's side of Doom (apps/v7-ui/doom.h) in the emulator: the USB commands, then the game run by the firmware's own
loop, with buttons and the knob, to a restart. (The MPU isn't there: doom_check.py has the game's memory rights.)

    python3 -I tests/doom_fw_check.py firmware/BUILD/v7-ui.elf OUT/doom.bin GAME.wad PICTURE.png"""
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
import emu_guest  # noqa: E402
import guide_screens as gs  # noqa: E402
from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_WRITE  # noqa: E402
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1  # noqa: E402

elf, image, wad, pic = Path(sys.argv[1]), Path(sys.argv[2]).read_bytes(), Path(sys.argv[3]).read_bytes(), Path(sys.argv[4])
nam = subprocess.run([str(ROOT / "tests" / "test_nam.sh")], capture_output=True, text=True, check=True).stdout.strip()
p = gs.Pedal(elf, nam, tiny=True)
mu, sym = p.mu, p.sym
if not getattr(p, "guest", 0) and "emu_guest" not in Path(gs.__file__).read_text():
    emu_guest.install(mu, sym)
FBAT, CODE, WAD = 0x80908000, 0x80800000, 0x80B00000


def usb(line):
    p.usb_out.clear()
    p.wr(gs.SCR, 0)
    mu.mem_write(gs.SCR, line.encode() + b"\0")
    p.call_addr(sym["command"], gs.SCR)
    return bytes(p.usb_out).decode().strip()


p.usb_host = True
mu.mem_write(0x2003F000, struct.pack("<II", 0x10000, sym["loop_pre"]))   # (main() does this: looper_init's fifth and sixth)
p.call_addr(sym["looper_init"], sym["LP"], sym["loop_mem"], 2 * 0x637000, sym["loop_bk"])
p.wr(sym["fx_sandbox"], 0)
r = usb(f"doom {len(wad)}")
assert r.startswith("err doom"), r
r = usb("doom load")
print(r)
base = int(r.split("base=")[1])
assert base == sym["loop_mem"] and not (CODE - base) & 1
r = usb(f"doom {len(wad)}")
assert r.startswith("err doom"), "started without a game: " + r
r = usb(f"loopwrite {(WAD - base) // 2 + len(wad) // 2 - 512} 1024 1")
assert r == "ready", r                                     # (all of it is within reach)
mu.mem_write(CODE, image)
mu.mem_write(WAD, wad)
r = usb(f"doom {len(wad)}")
assert r == "ok doom", r

ret = lambda v: lambda uc, a, s, d: (uc.reg_write(UC_ARM_REG_R0, v), uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR)))
state = {"n": 0, "quit": False, "restart": False}
script = [(120, 4, 0), (130, 0, 0), (150, 4, 0), (156, 0, 0), (170, 4, 0), (176, 0, 0), (190, 4, 0), (196, 0, 0),   # new game
          (300, 1, 0), (330, 0, 5), (350, 4, 0), (380, 0, 0)]


def flush(uc, a, s, d):
    uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))


def blit(uc, a, s, d):
    """a picture: what the player does next"""
    state["n"] += 1
    n = state["n"]
    for at, b, turn in script:
        if at == n:
            p.wr(sym["bt_down"], b)
            p.wr(sym["enc_steps"], turn)
    if n == 395:
        fb = bytes(mu.mem_read(FBAT, 153600))
        import importlib.util
        rows = b"".join(b"\0" + bytes(c for x in range(320) for v in [fb[2 * (y * 320 + x)] | fb[2 * (y * 320 + x) + 1] << 8]
                                      for c in ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)) for y in range(240))
        import zlib
        ch = lambda t, q: struct.pack(">I", len(q)) + t + q + struct.pack(">I", zlib.crc32(t + q))
        pic.write_bytes(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", 320, 240, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(rows)) + ch(b"IEND", b""))
        state["quit"] = True
    uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))


def line(uc, a, s, d):
    """usb_read_line: nothing, then doom stop"""
    ask = state["n"] == 200 and not state.get("asked")
    if ask:
        state["asked"] = True
        p.usb_out.clear()
        uc.mem_write(uc.reg_read(UC_ARM_REG_R0), b"doom\0")
    elif state["quit"]:
        state["said"] = bytes(p.usb_out).decode().strip()
        uc.mem_write(uc.reg_read(UC_ARM_REG_R0), b"doom stop\0")
    ret(int(ask or state["quit"]))(uc, a, s, d)


def restart(uc, a, s, d):
    state["restart"] = True
    uc.emu_stop()


hooks = {"usb_task": ret(0), "lcd_flush": flush, "lcd_idle": ret(1), "adc_read": ret(2000), "power_update": ret(0), "lcd_blit": blit,
         "usb_read_line": line, "usb_host_present": ret(1), "settings_all_save": ret(0), "doom_restart": restart, "lcd_text": flush}
for name, fn in hooks.items():
    at = sym[name] & ~1
    mu.ctl_remove_cache(at, at + 2)
    mu.hook_add(UC_HOOK_CODE, fn, begin=at, end=at)
died = []
mu.hook_add(UC_HOOK_CODE, lambda *a: died.append(1), begin=sym["lcd_fill"] & ~1, end=sym["lcd_fill"] & ~1)
try:
    p.call_addr(sym["doom_run"])
except (Exception, SystemExit) as e:  # noqa: BLE001   (a restart doesn't return)
    if not state["restart"]:
        msg = bytes(mu.mem_read(0x80900020, 96)).split(b"\0")[0]
        raise SystemExit(f"doom_run: {e!r} pc={mu.reg_read(UC_ARM_REG_PC):#x} after {state['n']} pictures; {msg}")
assert state["restart"] and not died, (state, died)
assert state["said"].startswith("ok doom ms=") and " pictures=200 stopped=0 lost=0 " in state["said"], state["said"]
print(state["said"])
print(f"ok: {state['n']} pictures, then a restart; level={struct.unpack('<f', mu.mem_read(sym['level'], 4))[0]:.3f}")
