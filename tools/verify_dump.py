#!/usr/bin/env python3
"""Check a 16 MB dump of the pedal's firmware flash (IC6, ZB25VQ128) against the V1.1.1 update.

The update writes its image (fw/image.bin, reassembled from the .bin) to flash offset 0x40000
(0x60040000). The first 0x40000 bytes (boot header, unit config, installed DFU loader) exist only
in the dump. If the update area matches, the read is trustworthy, and so is that first region.

    verify_dump.py dump_a.bin [dump_b.bin]

With two dumps it also checks they are identical (a stable read). Regions the pedal itself
rewrites (presets, user IR/NAM slots) may differ from the update image; those are listed.
"""
import hashlib
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
IMAGE = HERE.parent / "images" / "image.bin"
FLASH = 16 * 1024 * 1024
APP_BASE = 0x40000
DFU_INSTALLED = (0x20000, 0xFB58)  # installed m_dfu (flash 0x60020000)
DFU_STAGING = APP_BASE + 0x140000  # its copy inside the update image


def sha(b):
    return hashlib.sha256(b).hexdigest()[:16]


def ranges(a, b, base, block=0x1000):
    """Differing regions between a and b, in `block` steps, as (start, end) flash offsets."""
    out = []
    for off in range(0, min(len(a), len(b)), block):
        if a[off:off + block] != b[off:off + block]:
            s = base + off
            if out and out[-1][1] == s:
                out[-1] = (out[-1][0], s + block)
            else:
                out.append((s, s + block))
    return out


def main():
    dumps = [Path(p).read_bytes() for p in sys.argv[1:3]]
    if not dumps:
        sys.exit(__doc__)
    d = dumps[0]
    ok = True
    print(f"dump: {len(d):#x} bytes, sha256 {sha(d)}")
    if len(d) != FLASH:
        print(f"!! expected {FLASH:#x} bytes (16 MB)")
        ok = False
    if len(dumps) == 2:
        same = dumps[0] == dumps[1]
        print(f"two reads identical: {same}")
        if not same:
            r = ranges(dumps[0], dumps[1], 0)
            print(f"!! reads differ in {len(r)} regions, first {[(hex(a), hex(b)) for a, b in r[:5]]}")
            ok = False
    if d.count(0xFF) == len(d) or d.count(0x00) == len(d):
        print("!! dump is all 0xFF or all 0x00: the clip or wiring is not reading the chip")
        sys.exit(1)

    img = IMAGE.read_bytes()
    area = d[APP_BASE:APP_BASE + len(img)]
    diff = ranges(img, area, APP_BASE)
    nbytes = sum(b - a for a, b in diff)
    print(f"update area {APP_BASE:#x}..{APP_BASE + len(img):#x}: "
          f"{len(img) - nbytes:#x} of {len(img):#x} bytes match the V1.1.1 image")
    for a, b in diff[:20]:
        print(f"   differs {a:#09x}..{b:#09x} ({(b - a) // 1024} KB)")
    if len(diff) > 20:
        print(f"   … {len(diff) - 20} more")
    # the two app images are the strongest check: the pedal never rewrites them
    for name, start, size in [("master app", 0x0, 0x40000), ("jme3 app", 0x40000, 0xC0000)]:
        m = d[APP_BASE + start:APP_BASE + start + size] == img[start:start + size]
        print(f"{name} matches: {m}")
        ok &= m

    s, n = DFU_INSTALLED
    inst = d[s:s + n]
    stage = img[DFU_STAGING - APP_BASE:DFU_STAGING - APP_BASE + n]
    print(f"installed DFU loader (0x60020000) equals the update's staging copy: {inst == stage}")
    print(f"boot region 0x0..0x40000 sha256 {sha(d[:APP_BASE])} "
          f"(FCFB at 0x0: {d[0:4] == b'FCFB'})")
    print("OK: keep this dump safe" if ok else "NOT OK: re-read before trusting this dump")


if __name__ == "__main__":
    main()
