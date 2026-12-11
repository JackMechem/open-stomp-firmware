"""Run a custom app binary in the emulator and record every GPIO write it makes.

    python3 -I tests/emu_app.py firmware/build/v0-lights.bin [footswitch: none|left|right|both]
Passes if the app only ever writes GPIO2 DR_SET/DR_CLEAR with bits 4 and/or 11 (the two
footswitch lights) and touches no other peripheral.
"""
import struct
import sys

from unicorn.arm_const import UC_CPU_ARM_CORTEX_M7
from unicorn import UC_ARCH_ARM, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS, UC_MODE_THUMB, Uc

app = open(sys.argv[1], "rb").read()
fs = sys.argv[2] if len(sys.argv) > 2 else "none"
mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
for base, size in ((0, 0x40000), (0x20000000, 0x40000), (0x40000000, 0x10000000), (0xE0000000, 0x100000)):
    mu.mem_map(base, size)
mu.mem_write(0, app)
gpio1 = 0xFFFFFFFF & ~({"left": 1 << 20, "right": 1 << 19, "both": 3 << 19}.get(fs, 0))
mu.mem_write(0x401B8000, struct.pack("<I", gpio1))
cyc = [0]
writes = {}
bad = []

def on_read(uc, access, addr, size, value, data):
    if addr == 0xE0001004:
        cyc[0] = (cyc[0] + 3_000_000) & 0xFFFFFFFF
        uc.mem_write(addr, struct.pack("<I", cyc[0]))

def on_write(uc, access, addr, size, value, data):
    if 0x40000000 <= addr < 0x50000000:
        if addr in (0x401BC084, 0x401BC088) and value & ~((1 << 4) | (1 << 11)) == 0:
            writes[(hex(addr), hex(value))] = writes.get((hex(addr), hex(value)), 0) + 1
        else:
            bad.append((hex(addr), hex(value)))

mu.hook_add(UC_HOOK_MEM_READ, on_read)
mu.hook_add(UC_HOOK_MEM_WRITE, on_write)
mu.reg_write(13 + 0, 0) if False else None
reset = struct.unpack("<I", app[4:8])[0]
mu.emu_start(reset, 0xFFFFFFFF, count=2_000_000)
print(f"footswitch {fs}: light writes {writes}")
print("PASS" if not bad else f"FAIL: other peripheral writes {bad[:5]}")
sys.exit(1 if bad else 0)
