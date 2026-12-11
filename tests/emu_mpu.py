"""The custom app's MPU fix (apps/common/startup.c mpu_fix_tcm) against the boot program's real MPU setup.

    python3 -I tests/emu_mpu.py firmware/build/v7-ui.elf

The MPU registers are modelled (RNR selects the region RBAR/RASR read and write) and loaded with the regions the
boot program writes (decoded from backup/bootregion: FUN_60004bf4). Passes if regions 4 and 5 (ITCM, DTCM) become
256 KB, every other field and region is unchanged, and MPU_CTRL ends as it started. Also: a layout that differs
from the expected one is left alone.
"""
import struct
import sys

from elftools.elf.elffile import ELFFile
from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M7

BOOT = {0: (0xC0000000, 0x03100039), 1: (0x80000000, 0x0310003B), 2: (0x60000000, 0x03030039),
        3: (0x00000000, 0x0310003B), 4: (0x00000000, 0x03030021), 5: (0x20000000, 0x03030021),
        6: (0x20200000, 0x03030023)}
elf = ELFFile(open(sys.argv[1], "rb"))
sym = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()}
ok = True


def run(regions, ctrl=0x5):
    mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
    for base, size in ((0, 0x40000), (0x20000000, 0x40000), (0xE0000000, 0x100000)):
        mu.mem_map(base, size)
    mu.mem_map(0x600C0000, 0x40000)                         # v48: the resource area (fonts), read in place (v68: 0x600C0000)
    mu.mem_map(0x80200000, 0x100000)                        # v48: the tuner's SDRAM (also the Bluetooth rings)
    mu.mem_map(0x80400000, 0x1C00000)                       # v58: .looper (the looper; the extra delays' lines)
    for seg in elf.iter_segments():
        if seg["p_type"] == "PT_LOAD" and seg["p_filesz"] and (seg["p_paddr"] < 0x40000 or seg["p_paddr"] >= 0x600C0000):
            mu.mem_write(seg["p_paddr"], seg.data())
    mpu = {"ctrl": ctrl, "rnr": 0, "r": {k: list(v) for k, v in regions.items()}}
    put = lambda a, v: mu.mem_write(a, struct.pack("<I", v))

    def on_read(uc, acc, a, size, v, d):
        reg = mpu["r"].setdefault(mpu["rnr"], [0, 0])
        val = {0xE000ED94: mpu["ctrl"], 0xE000ED98: mpu["rnr"],
               0xE000ED9C: reg[0] | (mpu["rnr"] & 0xF), 0xE000EDA0: reg[1]}.get(a)
        if val is not None:
            put(a, val)

    def on_write(uc, acc, a, size, v, d):
        reg = mpu["r"].setdefault(mpu["rnr"], [0, 0])
        if a == 0xE000ED94: mpu["ctrl"] = v
        elif a == 0xE000ED98: mpu["rnr"] = v
        elif a == 0xE000ED9C: reg[0] = v & ~0x1F
        elif a == 0xE000EDA0: reg[1] = v

    mu.hook_add(UC_HOOK_MEM_READ, on_read, begin=0xE000ED94, end=0xE000EDA3)
    mu.hook_add(UC_HOOK_MEM_WRITE, on_write, begin=0xE000ED94, end=0xE000EDA3)
    STOP = 0x3FF00
    mu.mem_write(STOP, b"\x00\xbf\x00\xbf")
    mu.hook_add(UC_HOOK_CODE, lambda uc, a, s, d: uc.emu_stop(), begin=STOP, end=STOP)
    mu.reg_write(UC_ARM_REG_SP, 0x2003F000)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    mu.emu_start(sym["mpu_fix_tcm"] | 1, STOP, timeout=10_000_000)   # (a hang guard: no count=, tests/thumb_it.py)
    if mu.reg_read(UC_ARM_REG_PC) != STOP:
        sys.exit(f"mpu_fix_tcm: did not return (pc {mu.reg_read(UC_ARM_REG_PC):#x})")
    return mpu


def check(name, cond, detail=""):
    global ok
    ok &= bool(cond)
    print(f"{'PASS' if cond else 'FAIL'}  {name} {detail}")


m = run(BOOT)
want = {k: list(v) for k, v in BOOT.items()}
want[4][1] = 0x03030023; want[5][1] = 0x03030023
want[7] = [0x00000000, 0x06030023]                                  # the code read-only (AP 110), 256 KB
check("regions 4 (ITCM) and 5 (DTCM) widened to 256 KB, 7 = the code read-only, nothing else changed", m["r"] == want,
      " ".join(f"{k}:{v[0]:#x}/{v[1]:#x}" for k, v in sorted(m["r"].items())))
check("MPU_CTRL restored (enabled, PRIVDEFENA)", m["ctrl"] == 0x5, hex(m["ctrl"]))
odd = dict(BOOT); odd[5] = (0x20000000, 0x03030023)               # already 256 KB: left alone
m = run(odd)
check("a different layout is left alone", m["r"][5][1] == 0x03030023 and m["r"][4][1] == 0x03030023)
odd = dict(BOOT); odd[4] = (0x10000000, 0x03030021)               # unexpected base: region 4 untouched
m = run(odd)
check("unexpected base: that region untouched", m["r"][4] == [0x10000000, 0x03030021] and m["r"][5][1] == 0x03030023)
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
