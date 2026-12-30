#!/usr/bin/env python3
"""Doom on a pedal over USB, as Open Stomp Manager does it (firmware/doom/README.md):

    python3 tools/doom.py OUT/doom.bin GAME.wad      (Open Stomp Manager closed)
    python3 tools/doom.py stop"""
import re
import sys
import time
import zlib
from pathlib import Path

import oslink

CODE, WAD, PIECE = 0x80800000, 0x80B00000, 32704           # (firmware/doom/doom_abi.h; the most one loopwrite takes)


def write(l, base, at, data, what):
    data += b"\0" * (len(data) % 2)
    for k in range(0, len(data), PIECE):
        d = data[k:k + PIECE]
        for _ in range(3):
            r = l.command(f"loopwrite {(at + k - base) // 2} {len(d)} {zlib.crc32(d)}", ("ready", "err"), 2)
            if not r or not r[-1].startswith("ready"):
                raise SystemExit(f"{what}: {r[-1] if r else 'no answer'}")
            l.write(d)
            r = l.read(5, ("ok loopwrite", "err"))
            if r and r[-1].startswith("ok"):
                break
        else:
            raise SystemExit(f"{what}: {r[-1] if r else 'no answer'}")
        print(f"\r{what}: {(k + len(d)) * 100 // len(data)} %", end="", flush=True)
    print()


def main():
    l = oslink.Link()
    try:
        if sys.argv[1] == "stop":
            print(l.command("doom stop", ("ok", "err"), 2))
            return
        image, wad = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes()
        r = l.command("doom load", ("ok", "err", "?"), 3)
        m = re.search(r"base=(\d+)", r[-1] if r else "")
        if not m:
            raise SystemExit(f"this pedal can't: {r[-1] if r else 'no answer'}")
        t = time.time()
        write(l, int(m[1]), CODE, image, "the game")
        write(l, int(m[1]), WAD, wad, "its data")
        print(f"{(len(image) + len(wad)) / 1e6:.1f} MB in {time.time() - t:.1f} s")
        print(l.command(f"doom {len(wad)}", ("ok", "err"), 3))
    finally:
        l.close()


if __name__ == "__main__":
    main()
