#!/usr/bin/env python3
"""The New Interface as a shell's file (.osshell, firmware/sdk/shell/osshell_abi.h), compressed for the resource area:

    python3 -I tools/uinew.py ELF FRONT OUT          (from firmware/: make does this)

ELF: its code, linked with sdk/shell/shell.ld; FRONT: its header, settings and labels (ui/ui_new_file.h, as bytes). Writes
OUT/newui.osshell, OUT/newui.z (u32 magic "UINW", the file's size, its CRC-32, the stream's size, then the LZMA stream, as
tools/fxmods.py's, of the file with its calls made absolute: thumb()) and OUT/newui.S (symbol newui_z), for apps/v7-ui/shells.h."""
import os, struct, sys, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fxmods, osshell_pack  # noqa: E402,E401

MAGIC = 0x574E4955


def thumb(d, back=False):
    """Every BL's distance as the place it goes to (the same call then looks the same everywhere, and packs better: 1 KB), or
    back (apps/v7-ui/shells.h calls_back)"""
    b, i = bytearray(d), 0
    while i + 4 <= len(b):
        if b[i + 1] & 0xF8 == 0xF0 and b[i + 3] & 0xF8 == 0xF8:
            v = (b[i + 1] & 7) << 19 | b[i] << 11 | (b[i + 3] & 7) << 8 | b[i + 2]
            v = v - (i >> 1) if back else v + (i >> 1)
            b[i], b[i + 1], b[i + 2], b[i + 3] = v >> 11 & 255, 0xF0 | v >> 19 & 7, v & 255, 0xF8 | v >> 8 & 7
            i += 2
        i += 2
    return bytes(b)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    elf, front, out = sys.argv[1:]
    f = osshell_pack.assemble(open(front, "rb").read(), osshell_pack.image(elf))
    if len(f) > 0x20000 - 64:
        sys.exit(f"uinew: {len(f):,} bytes: more than a shell's file may have")
    z = fxmods.lz(thumb(f))
    if thumb(fxmods.unlz(z, len(f)), True) != f:
        sys.exit("uinew: the compressed file doesn't unpack to the file")
    zf = struct.pack("<4I", MAGIC, len(f), zlib.crc32(f) & 0xFFFFFFFF, len(z)) + z
    open(os.path.join(out, "newui.osshell"), "wb").write(f)
    p = os.path.abspath(os.path.join(out, "newui.z"))
    open(p, "wb").write(zf)
    open(os.path.join(out, "newui.S"), "w").write(
        '/* tools/uinew.py: the New Interface, compressed in the resource area */\n'
        f'    .section .res.newui,"a"\n    .balign 8\n    .global newui_z\nnewui_z:\n    .incbin "{p}"\n')
    print(f"New Interface: {len(f):,} bytes, compressed {len(zf):,}")


if __name__ == "__main__":
    main()
