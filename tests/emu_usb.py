"""Drive the firmware's real USB stack (TinyUSB + our board glue) in Unicorn with a fake host.

    python3 -I tests/emu_usb.py firmware/build/v6-usb.elf

Calls usb_init(), then injects what the controller would report: a bus reset + port change at
high speed, then a GET_DESCRIPTOR(device) setup packet in the EP0 queue head, calling the USB
interrupt handler and usb_task() like the main loop does. Passes if the stack asks for the device
descriptor and primes EP0 IN with an 18-byte transfer.
"""
import struct
import sys

from elftools.elf.elffile import ELFFile
from unicorn import (UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS,
                     UC_MODE_THUMB, Uc, UcError)
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M7

USB = 0x402E0000
R = {"USBCMD": 0x140, "USBSTS": 0x144, "USBINTR": 0x148, "DEVICEADDR": 0x154, "ENDPTLISTADDR": 0x158,
     "PORTSC1": 0x184, "USBMODE": 0x1A8, "SETUPSTAT": 0x1AC, "PRIME": 0x1B0, "FLUSH": 0x1B4, "STAT": 0x1B8,
     "COMPLETE": 0x1BC}
CAPS = {0x000: 0xE4A1FA05, 0x004: 0x35, 0x008: 0x10020001, 0x00C: 0x11, 0x100: 0x01000040,
        0x104: 0x00010011, 0x120: 0x1, 0x124: 0x188}       # read-only values from the stock snapshot

elf = ELFFile(open(sys.argv[1], "rb"))
sym = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()}
mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
for base, size in ((0, 0x40000), (0x20000000, 0x40000), (0x20200000, 0x80000), (0x40000000, 0x10000000),
                   (0xE0000000, 0x100000)):
    mu.mem_map(base, size)
mu.mem_map(0x600C0000, 0x40000)                         # v48: the resource area (fonts), read in place (v68: 0x600C0000)
mu.mem_map(0x80200000, 0x100000)                        # v48: the tuner's SDRAM (also the Bluetooth rings)
mu.mem_map(0x80400000, 0x1C00000)                       # v58: .looper (the looper; the extra delays' lines)
for seg in elf.iter_segments():
    if seg["p_type"] == "PT_LOAD" and seg["p_filesz"]:
        mu.mem_write(seg["p_paddr"], seg.data())
for sec in elf.iter_sections():
    if sec.name == ".data":
        mu.mem_write(sec["sh_addr"], sec.data())
    if sec.name in (".bss", ".usbram"):
        mu.mem_write(sec["sh_addr"], bytes(sec["sh_size"]))
mu.mem_write(0xE000ED88, struct.pack("<I", 0xF << 20))
for off, v in CAPS.items():
    mu.mem_write(USB + off, struct.pack("<I", v))

rd = lambda a: struct.unpack("<I", mu.mem_read(a, 4))[0]
wr = lambda a, v: mu.mem_write(a, struct.pack("<I", v & 0xFFFFFFFF))
log, cyc = [], [0]


def on_read(uc, acc, a, size, v, d):
    if a == 0xE0001004:
        cyc[0] += 50_000
        wr(a, cyc[0])
    elif a == 0x400D8010:
        wr(a, rd(a) | 1 << 31)                       # PLL_USB1 locked
    elif a == USB + R["USBCMD"]:
        wr(a, rd(a) & ~2)                            # controller reset completes at once
    elif a in (USB + R["PRIME"], USB + R["FLUSH"]):
        wr(a, 0)                                     # prime/flush complete at once


def on_write(uc, acc, a, size, v, d):
    if USB <= a < USB + 0x200:
        name = next((k for k, o in R.items() if USB + o == a), hex(a - USB))
        log.append((name, v))


STOP = 0x3FF00
mu.mem_write(STOP, b"\x00\xbf\x00\xbf")
mu.hook_add(UC_HOOK_MEM_READ, on_read)
mu.hook_add(UC_HOOK_MEM_WRITE, on_write, begin=USB, end=USB + 0x200)
mu.hook_add(UC_HOOK_CODE, lambda uc, a, s, d: uc.emu_stop() if a == STOP else None, begin=STOP, end=STOP)


def call(name, *args):
    for reg, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R0 + 1, UC_ARM_REG_R0 + 2), args):
        mu.reg_write(reg, v)
    mu.reg_write(UC_ARM_REG_SP, 0x2003F000)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    try:
        mu.emu_start(sym[name] | 1, STOP, timeout=30_000_000)     # (a hang guard: no count=, tests/thumb_it.py)
    except UcError as e:
        sys.exit(f"{name}: {e} at pc {mu.reg_read(UC_ARM_REG_PC):#x}")
    if mu.reg_read(UC_ARM_REG_PC) != STOP:
        sys.exit(f"{name}: did not return (stuck at pc {mu.reg_read(UC_ARM_REG_PC):#x})")


for i in range((sym["__init_array_end"] - sym["__init_array_start"]) // 4):
    mu.reg_write(UC_ARM_REG_SP, 0x2003F000)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    mu.emu_start(rd(sym["__init_array_start"] + 4 * i) | 1, STOP, timeout=10_000_000)

call("usb_init")
qh = rd(USB + R["ENDPTLISTADDR"])
print(f"after usb_init: USBCMD {rd(USB + R['USBCMD']):#x} USBINTR {rd(USB + R['USBINTR']):#x} "
      f"USBMODE {rd(USB + R['USBMODE']):#x} ENDPTLISTADDR {qh:#x}")


def irq(sts, **regs):
    for k, v in regs.items():
        wr(USB + R[k], v)
    wr(USB + R["USBSTS"], sts)
    call("USB_OTG1_IRQHandler")
    wr(USB + R["USBSTS"], 0)
    wr(USB + R["SETUPSTAT"], 0)
    for _ in range(4):
        call("usb_task")


irq((1 << 6) | (1 << 2), PORTSC1=(2 << 26) | 0x5)      # URI + PCI, high speed, enabled
print("after bus reset:   events", [rd(sym[n]) for n in ("ev_rst_start", "ev_rst_end", "ev_setup", "ev_other")]
      if "ev_rst_start" in sym else "")
log.clear()
mu.mem_write(qh + 0x28, bytes.fromhex("8006000100004000"))  # GET_DESCRIPTOR(device, 64)
irq(1 << 0, SETUPSTAT=1)                                    # USBINT + setup on EP0
ndev = rd(sym["usb_n_devdesc"])
primes = [v for n, v in log if n == "PRIME"]
in_qtd = rd(qh + 64 + 8)                                    # qhd[0][1] (EP0 IN) overlay.next
tok = rd((in_qtd & ~0x1F) + 4) if in_qtd & 1 == 0 else None
print(f"after GET_DESCRIPTOR: devdesc callback {ndev}, ENDPTPRIME writes {[hex(p) for p in primes]}, "
      f"EP0 IN next dTD {in_qtd:#x}" + (f" token {tok:#x} (bytes {tok >> 16 & 0x7FFF})" if tok is not None else ""))
buf = rd((in_qtd & ~0x1F) + 8) if in_qtd & 1 == 0 else 0
data = bytes(mu.mem_read(buf, 18)) if buf else b""
print(f"EP0 IN buffer {buf:#x}: {data.hex(' ')}")
print("USB register writes after the setup:", [(n, hex(v)) for n, v in log][:20])
ok = ndev >= 1 and any(p & (1 << 16) for p in primes) and data[:2] == b"\x12\x01" and buf >= 0x20000000
print("PASS" if ok else "FAIL: the stack did not answer GET_DESCRIPTOR")
sys.exit(0 if ok else 1)
