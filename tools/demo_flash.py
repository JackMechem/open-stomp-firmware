#!/usr/bin/env python3
"""The flash for the pedal in the browser (firmware/sim): a full Dual Stomp with the user guide's presets and slots.

    cd firmware && nix develop -c sh -c 'make OUT=build build/v7-ui.bin && python3 -I ../tools/demo_flash.py OUT'

It makes them the way tools/guide_screens.py does (the firmware itself, in the emulator: the same presets, the same
made-up model and IR names), and writes OUT: the flash's 4 KB pages that aren't erased, gzipped, each as its offset
(u32, little-endian) and its 4096 bytes after the magic "OSDF". Nothing in it is SORAN's (tools/nuxdfu.py stand_in).
"""
import gzip
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import guide_screens  # noqa: E402
import nuxdfu  # noqa: E402


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    elf = ROOT / "firmware" / "build" / "v7-ui.elf"
    if not elf.exists():
        sys.exit(f"no {elf}: build the firmware first (cd firmware && make OUT=build build/v7-ui.bin)")
    nam = subprocess.run([str(ROOT / "tests" / "test_nam.sh")], capture_output=True, text=True, check=True).stdout.strip()
    p = guide_screens.Pedal(elf, nam)
    guide_screens.presets(p)
    p.cmd("preset 4")                                        # it starts on Big Lead (the last preset loaded)
    flash = bytearray(p.flash)
    flash[0x10000:0x10000 + 10] = b"BOOT JME=1"               # a full Dual Stomp: the expression pedal
    out = bytearray(b"OSDF")
    for off in range(0, nuxdfu.FLASH_SIZE, 0x1000):
        page = flash[off:off + 0x1000]
        if page.count(0xFF) != len(page):
            out += struct.pack("<I", off) + page
    Path(sys.argv[1]).write_bytes(gzip.compress(bytes(out), 9, mtime=0))
    print(f"{sys.argv[1]}: {(len(out) - 4) // 0x1004} pages, {Path(sys.argv[1]).stat().st_size} bytes gzipped")


if __name__ == "__main__":
    main()
