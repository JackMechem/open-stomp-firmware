"""Work around a Unicorn bug with Thumb-2 IT blocks (see docs/PROJECT.md, "Unicorn quirk").

When an IT block ends with condition-false instructions, Unicorn can carry the stale IT state into the
code it translates next and skip instructions that are not conditional at all (seen: tests/emu_flash.py,
twice; tests/emu_usb_audio.py: TinyUSB's audiod_open looped forever because the descriptor-advance after
`itt eq; ldrbeq; strbeq.w; b.n` never ran; a hook counted 167294 runs of the branch and 8 of the advance).
Real hardware is not affected.

Hooks added mid-run (2026-12-08): Unicorn applies a code hook only to code translated after it was added; a stub
on a function that has already run is silently skipped, an instruction counter counts 0. Flush after adding:
mu.ctl_remove_cache(addr, addr + 4) for one address, mu.ctl_flush_tb() for all (emu_flash stub(), emu_tuner). The
old per-pass retranslation here used to hide this.

Speed (2026-12-08): the hook used to restart translation on every pass after every IT block, so Python ran millions of
times: emu_flash took ~16 minutes, each emu_lcd boot ~90 s. Now it steps in only when IT state is actually left over,
and only the suites that need it install it by default. Measured with EMU_IT_STATS=1: emu_usb_audio 2366 times (TinyUSB's
code: without it, audiod_open loops); emu_flash, emu_lcd, emu_overload 0 times. Those run without it (emu_flash 4 s,
an emu_lcd boot 1 s). EMU_IT=on / off overrides the default; if a suite without it ever misbehaves (instructions
skipped: wrong values, a loop that never ends), run it with EMU_IT=on EMU_IT_STATS=1 and install it there.

Cause (found 2026-12-08): emu_start(..., count=N). With an instruction count Unicorn instruments every instruction,
and that is what leaves the IT state stale; without it the bug doesn't occur (emu_flash: 143/143 with neither count
nor this workaround, 4 s instead of ~16 min). So tests that call firmware functions use a wall-clock timeout as their
hang guard and don't install this; only runs that need an exact instruction count (emu_lcd's run from reset,
emu_dsp's cost figures) still need it.

install(mu, elf) finds every IT block in the ELF's code (the $t / $d mapping symbols separate code from
literal pools) and hooks the instruction right after each one: the first time it is reached, the hook clears any
IT bits left in xPSR and restarts emulation at that same address (writing PC), so Unicorn translates from there
with a clean state; the second time, it lets it run. The instructions themselves are untouched.
"""
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_PC, UC_ARM_REG_XPSR

IT_BITS = (3 << 25) | (0x3F << 10)                        # xPSR ICI/IT fields


def _code_ranges(elf):
    """(start, end) of Thumb code in .text, from the ARM mapping symbols."""
    text = elf.get_section_by_name(".text")
    lo, hi = text["sh_addr"], text["sh_addr"] + text["sh_size"]
    marks = sorted((s["st_value"], s.name[:2]) for s in elf.get_section_by_name(".symtab").iter_symbols()
                   if s.name[:2] in ("$t", "$d", "$a") and lo <= s["st_value"] < hi)
    out = []
    for i, (a, kind) in enumerate(marks):
        end = marks[i + 1][0] if i + 1 < len(marks) else hi
        if kind == "$t" and end > a:
            out.append((a, end))
    return out, text.data(), lo


def post_it_addresses(elf):
    ranges, data, base = _code_ranges(elf)
    hw = lambda a: data[a - base] | data[a - base + 1] << 8
    is32 = lambda h: (h >> 11) in (0b11101, 0b11110, 0b11111)
    out = set()
    for a, end in ranges:
        while a + 2 <= end:
            h = hw(a)
            if (h & 0xFF00) == 0xBF00 and h & 0x000F:          # IT{x{y{z}}}: mask in the low nibble
                n = 4 - ((h & 0xF) & -(h & 0xF)).bit_length() + 1   # instructions in the block
                b = a + 2
                for _ in range(n):
                    if b + 2 > end:
                        break
                    b += 4 if is32(hw(b)) else 2
                if b < end:
                    out.add(b)
                a += 2
                continue
            a += 4 if is32(h) else 2
    return sorted(out)


STATS = {"stale": 0}                                     # times it had to step in


def install(mu, elf, default=True):
    import os
    on = {"on": True, "off": False}.get(os.environ.get("EMU_IT", ""), default)
    if not on:
        return 0
    if os.environ.get("EMU_IT_STATS"):                    # at exit: how often it had to step in
        import atexit
        atexit.register(lambda: print(f"thumb_it: stale IT state fixed {STATS['stale']} times"))
    addrs = post_it_addresses(elf)
    armed = set()

    def hook(uc, addr, size, data):
        if addr in armed:
            armed.discard(addr)
            return
        x = uc.reg_read(UC_ARM_REG_XPSR)                 # past the block: no IT state may be left (seen left
        if x & IT_BITS:                                  # over in name_cell: an `ite eq` made the two stores
            STATS["stale"] += 1                          # after it conditional, and they were skipped)
            armed.add(addr)
            uc.reg_write(UC_ARM_REG_XPSR, x & ~IT_BITS)
            uc.reg_write(UC_ARM_REG_PC, addr | 1)      # re-enter here: fresh translation, clean IT state

    for a in addrs:
        mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
    return len(addrs)
