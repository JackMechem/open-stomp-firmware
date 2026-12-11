"""Run the real selector stub (v3) in a Cortex-M emulator against a predicted flash image.

    nix shell --impure --expr 'with import <nixpkgs> {}; python3.withPackages (p: [p.unicorn])' \
        --command python3 -I tests/emu_selector.py builds/os3-install-v1-display.bin [base-flash.bin]

Boots the way the boot program does: ITCM 0 holds the 0x3F000-byte window from flash 0x60040000,
IRQs off, call *(u32 *)4 (the redirected vector). Only the FCFB-declared 4 MB of flash are mapped,
as on the chip before the stock app widens FlexSPI. Checks:
  * SYS up:   enters the stock reset vector, and ITCM 0..0x3F000 equals the OFFICIAL stock window
              byte for byte (stub padding re-zeroed, vector restored);
  * SYS held: enters the custom app, and ITCM starts with it;
  * corrupted staged loader / custom image: refuses with a blink code.
"""
import struct
import sys
from pathlib import Path

from unicorn.arm_const import UC_CPU_ARM_CORTEX_M7
from unicorn import (UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE,
                     UC_MODE_MCLASS, UC_MODE_THUMB, Uc, UcError)
from unicorn.arm_const import UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R2, UC_ARM_REG_SP

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import nuxdfu as nd  # noqa: E402

ITCM, DTCM, FLASH = 0x0, 0x20000000, 0x60000000
GPIO2, GPIO3 = 0x401BC000, 0x401C0000
JUMPS = {0x3F81C: UC_ARM_REG_R0, 0x3F838: UC_ARM_REG_R2}   # blx in tramp_copy / tramp_stock


def run(flash: bytes, sys_held: bool, max_insns=400_000_000):
    mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
    mu.mem_map(ITCM, 0x40000)
    mu.mem_map(DTCM, 0x40000)
    mapped = struct.unpack_from("<I", flash, 0x50)[0]      # FCFB sflashA1Size
    mu.mem_map(FLASH, mapped)
    mu.mem_map(0x401B8000, 0x10000)
    mu.mem_map(0xE0000000, 0x100000)
    mu.mem_write(FLASH, flash[:mapped])
    mu.mem_write(ITCM, flash[nd.APP_BASE - FLASH:nd.APP_BASE - FLASH + nd.APP_COPY])
    mu.mem_write(0x401B8000, struct.pack("<I", 0xFFFFFFFF))
    mu.mem_write(GPIO3, struct.pack("<I", 0xFFFFFFFF & ~((1 << 26) if sys_held else 0)))
    st = {"cyc": 0, "led": 0, "entry": None}

    def on_read(uc, access, addr, size, value, data):
        if addr == 0xE0001004:
            st["cyc"] = (st["cyc"] + 5_000_000) & 0xFFFFFFFF
            uc.mem_write(addr, struct.pack("<I", st["cyc"]))

    def on_write(uc, access, addr, size, value, data):
        if addr in (GPIO2 + 0x84, GPIO2 + 0x88):
            st["led"] += 1
            if st["led"] > 40:
                uc.emu_stop()

    def on_code(uc, addr, size, data):
        st["entry"] = uc.reg_read(JUMPS[addr])
        uc.emu_stop()

    mu.hook_add(UC_HOOK_MEM_READ, on_read, begin=0xE0001004, end=0xE0001007)
    mu.hook_add(UC_HOOK_MEM_WRITE, on_write, begin=0x401B8000, end=0x401C8000)
    for j in JUMPS:
        mu.hook_add(UC_HOOK_CODE, on_code, begin=j, end=j)
    reset = struct.unpack("<I", mu.mem_read(4, 4))[0]
    mu.reg_write(UC_ARM_REG_SP, 0x20020000)
    try:
        mu.emu_start(reset, 0xFFFFFFFF, count=max_insns)
    except UcError as e:
        return {"error": f"{e} at pc {mu.reg_read(UC_ARM_REG_PC):#x}"}
    return {"entry": st["entry"], "itcm": bytes(mu.mem_read(ITCM, nd.APP_COPY)), "blinks": st["led"]}


def main():
    f = nd.DfuFile.load(sys.argv[1])
    base = Path(sys.argv[2]).read_bytes() if len(sys.argv) > 2 else nd.BACKUP.read_bytes()
    pred = bytes(nd.simulate(f, base).flash)
    stock = nd.DfuFile.load(nd.STOCK)
    stock_window = b"".join(r.data for r in stock.records[1:])[:nd.APP_COPY]
    cfg = struct.unpack_from("<7I", pred, nd.APP_BASE - FLASH + 0x3E000 + 0x40)
    caddr = cfg[5]
    csize = struct.unpack_from("<I", pred, caddr - FLASH + 8 * 4)[0]
    custom = pred[caddr - FLASH:caddr - FLASH + csize]
    ok = True

    def check(name, cond, detail=""):
        nonlocal ok
        ok &= bool(cond)
        print(f"{'PASS' if cond else 'FAIL'}  {name} {detail}")

    r = run(pred, sys_held=False)
    want = struct.unpack_from("<I", stock_window, 4)[0]
    check("SYS up -> stock entry", r.get("entry") == want,
          f"(entry {r.get('entry') and hex(r['entry'])}, want {want:#x} {r.get('error', '')})")
    check("SYS up -> ITCM == official stock window, byte for byte", r.get("itcm") == stock_window)

    r = run(pred, sys_held=True)
    check("SYS held -> custom entry", r.get("entry") == struct.unpack_from("<I", custom, 4)[0],
          f"(entry {r.get('entry') and hex(r['entry'])} {r.get('error', '')})")
    check("SYS held -> ITCM starts with custom app", r.get("itcm", b"")[:csize] == custom)

    for name, addr, held in (("corrupt staged loader", nd.STAGING + 0x100, False),
                             ("corrupt custom image", caddr + 0x80, True)):
        bad = bytearray(pred)
        bad[addr - FLASH] ^= 0x01
        r = run(bytes(bad), sys_held=held)
        check(f"refuses: {name}", r.get("entry") is None and r.get("blinks", 0) > 0,
              f"(entry {r.get('entry')}, {r.get('error', '')})")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
