"""Custom firmware only (mkupdate solo): boot what the boot program would boot after the update.

    python3 -I tests/emu_solo.py builds/os3-solo-vNN.bin firmware/build/v7-ui.bin [logs/current-flash.bin]

1. The gate's prediction of the pedal's flash after the update (stompflash's simulator of the update loader).
2. What the boot program copies to ITCM (analysis/boot/README.md): 0x3F000 bytes from 0x60040000, or from 0x60080000
   when the backup's boot program is the Tiny Stomp's (v68: one file for every model, the app in both slots, the fonts
   at 0x600C0000). It must start with the app exactly as built (with mkupdate's size / CRC in vector words 8 / 9)
   and hold nothing else but 0xFF; and both slots must be the same.
3. That copy runs in tests/emu_lcd.py (display, audio, USB bring-up, register checks) and must draw the same screen
   as the app run directly.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import nuxdfu as nd  # noqa: E402

upd, app_bin = Path(sys.argv[1]), Path(sys.argv[2])
backup = Path(sys.argv[3]) if len(sys.argv) > 3 else ROOT / "logs" / "current-flash.bin"
if len(sys.argv) <= 3 and not backup.exists():               # (a pedal's read-back, private): a stand-in instead
    import os
    import tempfile
    model = int(os.environ.get("EMU_MODEL", "2"))
    t = tempfile.NamedTemporaryFile(suffix=".bin", delete=False)
    t.write(nd.stand_in(nd.APP_BASE + (0x40000 if model == 3 else 0), model)); t.close()
    backup = Path(t.name)
    print(f"note: no logs/current-flash.bin: a stand-in flash (model {model})")
ok = True


def check(name, cond, info=""):
    global ok
    ok &= bool(cond)
    print(f"{'PASS' if cond else 'FAIL'}  {name} {info}")


g = nd.gate(nd.DfuFile.load(upd), backup.read_bytes(), nd.DfuFile.load(nd.STOCK) if nd.STOCK.exists() else None)
check("gate passes", g.ok, "; ".join(g.failures))
p = g.predicted
boot = nd.boot_source(backup.read_bytes()) or nd.APP_BASE
res_at = 0x600C0000                                                    # the fonts: after both app slots (v68)
print(f"      the boot program copies from {boot:#x}; resources at {res_at:#x}")
copy = p[boot - nd.FLASH_BASE:boot - nd.FLASH_BASE + nd.APP_COPY]
app = bytearray(app_bin.read_bytes())
app += b"\0" * (-len(app) % 4)
size, crc = struct.unpack_from("<II", copy, 32)
want = bytearray(app)
struct.pack_into("<II", want, 32, len(app), 0)
check("the boot copy is the app as built (size in word 8)", copy[:len(app)][:36] == bytes(want[:36])
      and copy[40:len(app)] == bytes(want[40:]) and size == len(app), f"({size} bytes)")
img = bytearray(copy[:size]); img[36:40] = bytes(4)
check("its CRC (word 9) holds", zlib.crc32(img) & 0xFFFFFFFF == crc)
check("the rest of the copy is erased (0xFF)", copy[len(app):] == b"\xff" * (len(copy) - len(app)))
a0 = nd.APP_BASE - nd.FLASH_BASE
check("both app slots are the same (one file for every model)", p[a0:a0 + 0x40000] == p[a0 + 0x40000:a0 + 0x80000])

build = app_bin.resolve().parent                                  # (the ELF beside the .bin given)
work = Path(tempfile.mkdtemp(prefix="emu_solo-"))                 # (its own: the Tiny run goes in parallel)
boot_bin = work / "boot-copy.bin"
boot_bin.write_bytes(copy)
r0 = res_at - nd.FLASH_BASE                                       # v48: the resource area as the update leaves it
(work / "boot-copy-res.bin").write_bytes(p[r0:r0 + 0x40000])
shutil.copyfile(build / "v7-ui.elf", work / "boot-copy.elf")      # emu_lcd's IT-block workaround needs the ELF
args = ["none", "--audio", "--usb", "--lights=Gate,OD/FX,Amp,Cab"]
env = dict(os.environ)
if boot != nd.APP_BASE:
    env["EMU_MODEL"] = "3"                                        # the Tiny Stomp's unit config
r1 = subprocess.run([sys.executable, "-I", str(ROOT / "tests" / "emu_lcd.py"), str(boot_bin), str(work / "lcd-boot.png")] + args,
                    capture_output=True, text=True, env=env)
r2 = subprocess.run([sys.executable, "-I", str(ROOT / "tests" / "emu_lcd.py"), str(app_bin), str(work / "lcd-app.png")] + args,
                    capture_output=True, text=True, env=env)
last = lambda r: (r.stdout.strip().splitlines() or [(r.stderr.strip().splitlines() or ["?"])[-1]])[-1]
check("the boot copy runs (emu_lcd: display, audio, USB, register checks)", r1.returncode == 0 and last(r1) == "PASS", last(r1))
same = r1.returncode == 0 and r2.returncode == 0 and \
    (work / "lcd-boot.png").read_bytes() == (work / "lcd-app.png").read_bytes()
check("and draws the same screen as the app run directly", same)
shutil.rmtree(work)
sys.exit(0 if ok else 1)
