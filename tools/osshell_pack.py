#!/usr/bin/env python3
"""Compile and pack a .osshell file (firmware/sdk/shell/osshell_abi.h): what tools/osshell.py, the tool for writing
shells, builds with. By itself: a shell written without the SDK (the sandbox's test shells).

    python3 -I tools/osshell_pack.py SHELL.cpp OUT.osshell --id a.b --name N [--stack 4096] [--arena 0] [--pie] [--asm OUT.S]

--pie: no address in the code, so it can run in place from flash (needs a shell without statics: checked).
--asm: also an assembler file that puts the shell in the firmware's resource area (symbols shell_test, shell_test_end)."""
import argparse, os, struct, subprocess, sys, zlib

TOP = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FW = os.path.join(TOP, "firmware")
HDR = "<IHHIIIIIIIIIIIIHBB24s24s16sI64s"
MAGIC, FORMAT, ABI, DATA_BASE, DESC_SIZE = 0x4853534F, 1, 0, 0x10000000, 4096
R_ABS32, R_TARGET1 = 2, 38
PC_REL = {0, 3, 10, 11, 30, 40, 42, 51, 53, 54, 102, 103}         # (as tools/osfx.py)
assert struct.calcsize(HDR) == 192


def var(name):
    return subprocess.run(["make", "-s", "-C", FW, f"print-{name}"], capture_output=True, text=True, check=True).stdout.split()


def cc(cmd, what):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"osshell: {what}:\n{r.stderr}")


def build(src, elf, pie=False, defs=(), opt="-Os"):
    common = [*var("CPU"), *opt.split(), "-g", "-ffunction-sections", "-fdata-sections", "-ffreestanding",
              *(["-fpie", "-fvisibility=hidden"] if pie else [])]
    cc(["arm-none-eabi-gcc", *common, "-fno-builtin", "-c", os.path.join(FW, "apps/common/mini_libc.c"), "-o", elf + ".libc.o"],
       "compiling mini_libc.c")
    cc(["arm-none-eabi-g++", *common, "-std=c++17", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
        "-fno-use-cxa-atexit", "-Wall", "-Wextra", "-Werror", "-Wdouble-promotion", *defs, "-I" + os.path.join(FW, "sdk/shell"), "-nostdlib", "-Wl,-q", "-Wl,--gc-sections",
        "-Wl,--no-warn-rwx-segments", "-T", os.path.join(FW, "sdk/shell/shell.ld"), src, elf + ".libc.o", "-lgcc", "-o", elf],
       f"compiling {src}")


def image(elf, pie=False):
    """(code, data, bss, entry, relocations) of a linked shell, as the file has them"""
    from elftools.elf.elffile import ELFFile
    from elftools.elf.relocation import RelocationSection
    e = ELFFile(open(elf, "rb"))
    sec = {s.name: s for s in e.iter_sections()}
    if ".init_array" in sec and sec[".init_array"]["sh_size"]:
        sys.exit("osshell: static objects with constructors: not supported")
    text = sec[".text"].data()
    data = bytearray(sec[".data"].data()) if ".data" in sec else bytearray()
    bss = sec[".bss"]["sh_size"] if ".bss" in sec else 0
    if bss:
        data += bytes(sec[".bss"]["sh_addr"] - DATA_BASE - len(data))
    syms = e.get_section_by_name(".symtab")
    entry = next(s["st_value"] for s in syms.iter_symbols() if s.name == "oss_entry")
    rel = []
    for rs in e.iter_sections():
        if not isinstance(rs, RelocationSection) or not e.get_section(rs["sh_info"])["sh_flags"] & 2:
            continue
        in_data = e.get_section(rs["sh_info"]).name == ".data"
        for r in rs.iter_relocations():
            t, sym = r["r_info_type"], syms.get_symbol(r["r_info_sym"])
            if t in (R_ABS32, R_TARGET1):
                o = r["r_offset"] - (DATA_BASE if in_data else 0)
                v = struct.unpack_from("<I", data if in_data else text, o)[0]
                rel.append(in_data << 31 | (v >= DATA_BASE) << 30 | o)
            elif t in PC_REL:
                shndx = sym["st_shndx"]
                if shndx == "SHN_UNDEF":
                    sys.exit(f"osshell: {sym.name}: not in the shell")
                if isinstance(shndx, int) and (e.get_section(shndx).name in (".data", ".bss")) != in_data:
                    sys.exit(f"osshell: {sym.name}: a relative reference between code and data, which load apart")
            else:
                sys.exit(f"osshell: relocation type {t} ({sym.name}): not supported")
    if pie and (rel or data or bss):
        sys.exit(f"osshell: --pie: {len(rel)} addresses, {len(data) + bss} bytes of statics: none allowed")
    return bytes(text), bytes(data), bss, entry | 1, rel


def assemble(front, im):
    """the file: `front`, a struct oss_header with its settings and labels behind it (their sizes not filled in yet), then im"""
    text, data, bss, entry, rel = im
    h = list(struct.unpack_from(HDR, front))
    body = front[192:] + bytes(-len(front) % 32) + text + data + b"".join(struct.pack("<I", r) for r in rel)
    h[3], h[4], h[5], h[6], h[7], h[8], h[9] = 192 + len(body), 0, len(text), len(data), bss, entry, len(rel)
    f = bytearray(struct.pack(HDR, *h) + body)
    struct.pack_into("<I", f, 12, zlib.crc32(f) & 0xFFFFFFFF)
    return bytes(f)


def pack(elf, ident, name, author="Open Stomp", stack=4096, arena=0, screens=1 << 1, models=0xE, version=1, pie=False,
         settings=(), flags=0):
    """settings: dicts of name, key, type (0 list, 1 switch, 2 number), lo, hi, def, step, unit, labels; flags: OSS_HF_*"""
    rows = b"".join(struct.pack("<20sBB2xhhhh4sI8x", s["name"].encode(), s["type"], len(s["labels"]), s["lo"], s["hi"], s["def"],
                                s["step"], s["unit"].encode(), s["key"]) for s in settings)
    labels = [l for s in settings for l in s["labels"]]
    rows += b"".join(struct.pack("<16s", l.encode()) for l in labels)
    return assemble(struct.pack(HDR, MAGIC, FORMAT, ABI, 0, 0, 0, 0, 0, 0, 0, stack, arena, screens, models, flags, version, len(settings),
                                len(labels), ident.encode(), name.encode(), author.encode(), DESC_SIZE, b"") + rows, image(elf, pie))


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("src"); a.add_argument("out"); a.add_argument("--id", required=True); a.add_argument("--name", required=True)
    a.add_argument("--stack", type=int, default=4096); a.add_argument("--arena", type=int, default=0)
    a.add_argument("--pie", action="store_true"); a.add_argument("--asm")
    a = a.parse_args()
    out = os.path.abspath(a.out)
    build(os.path.abspath(a.src), out + ".elf", a.pie)
    f = pack(out + ".elf", a.id, a.name, stack=a.stack, arena=a.arena, pie=a.pie)
    open(out, "wb").write(f)
    if a.asm:
        open(a.asm, "w").write('/* tools/osshell_pack.py: a shell in the resource area */\n    .section .res.shell,"a"\n    .balign 32\n'
                               f'    .global shell_test, shell_test_end\nshell_test:\n    .incbin "{out}"\nshell_test_end:\n')
    print(f"{os.path.basename(out)}: {len(f)} bytes")
