"""Calls into the sandbox (firmware/drivers/modfx.c) in the Unicorn tests: Unicorn takes no exceptions, so what SVC_Handler
does for a call from the main loop is done here. There is no MPU: that a shell or an effect gets at nothing else is
shell_check.py's and modfx_check.py's (QEMU). A test's shell says how it wants to be ended: svc #1: as if it had faulted,
svc #2: as if it had taken too long.

    import emu_guest; emu_guest.install(mu, sym)"""
import struct

from unicorn import UC_HOOK_CODE, UC_HOOK_INTR
from unicorn.arm_const import (UC_ARM_REG_BASEPRI, UC_ARM_REG_CONTROL, UC_ARM_REG_FPSCR, UC_ARM_REG_MSP, UC_ARM_REG_PC, UC_ARM_REG_PSP,
                               UC_ARM_REG_R0, UC_ARM_REG_R3)

FAULT, TIME = 1, 2                                         # MODFX_FAULT, MODFX_TIME


def install(mu, sym):
    if "modfx_cur" not in sym:
        return
    rd = lambda a: struct.unpack("<I", mu.mem_read(a, 4))[0]
    wr = lambda a, v: mu.mem_write(a, struct.pack("<I", v))
    wr(0xE000ED90, 16 << 8)                                # MPU_TYPE: 16 regions
    at = sym["modfx_enter"] & ~1                           # (privileged, but on its own stack: unprivileged, Unicorn would not let
    k = at + 2 + bytes(mu.mem_read(at, 256)).index(bytes.fromhex("032383f31488"))   # this module write CONTROL either)
    mu.hook_add(UC_HOOK_CODE, lambda uc, a, n, d: uc.reg_write(UC_ARM_REG_R3, 2), begin=k, end=k)   # (movs r3, #3; msr CONTROL, r3)

    def svc(uc, intno, data):
        pc, c = uc.reg_read(UC_ARM_REG_PC), rd(sym["modfx_cur"])
        if intno != 2 or not c:
            raise AssertionError(f"exception {intno} at {pc:#x}")
        n = uc.mem_read(pc - 2, 1)[0]
        if n:
            wr(c + 44, FAULT if n == 1 else TIME)          # (struct ctx: why)
        wr(sym["modfx_cur"], rd(c + 36))
        uc.reg_write(UC_ARM_REG_PSP, rd(c + 20))
        uc.reg_write(UC_ARM_REG_CONTROL, rd(c + 24))
        uc.reg_write(UC_ARM_REG_BASEPRI, rd(c + 28))
        uc.reg_write(UC_ARM_REG_FPSCR, rd(c + 40))
        uc.reg_write(UC_ARM_REG_MSP, rd(c + 16))
        uc.reg_write(UC_ARM_REG_R0, c)
        uc.reg_write(UC_ARM_REG_PC, sym["modfx_resume"] | 1)
    mu.hook_add(UC_HOOK_INTR, svc)
