#!/usr/bin/env python3
"""The New Interface as a shell's file (.osshell, firmware/sdk/shell/osshell_abi.h), compressed for the resource area:

    python3 -I tools/uinew.py ELF FRONT OUT          (from firmware/: make does this)

ELF: its code, linked with sdk/shell/shell.ld; FRONT: its header, settings and labels (ui/ui_new_file.h, as bytes). Writes
OUT/newui.osshell, OUT/newui.z (u32 magic "UINW", the file's size, its CRC-32, the stream's size, then the LZMA stream, as
tools/fxmods.py's) and OUT/newui.S (symbol newui_z), for apps/v7-ui/shells.h."""
import os, struct, sys, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fxmods, osshell_pack  # noqa: E402,E401

MAGIC = 0x574E4955


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    elf, front, out = sys.argv[1:]
    f = osshell_pack.assemble(open(front, "rb").read(), osshell_pack.image(elf))
    if len(f) > 0x20000 - 64:
        sys.exit(f"uinew: {len(f):,} bytes: more than a shell's file may have")
    z = fxmods.lz(f)
    if fxmods.unlz(z, len(f)) != f:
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
