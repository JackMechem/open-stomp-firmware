"""Run the ARM-compiled tuner (dsp/tuner.cpp) from a firmware ELF in Unicorn: feed it audio in 32-frame blocks as the
audio interrupt does, poll it as the main loop does, check the readings, and report its cost in instructions
(feed: per 32-frame block, in the interrupt; poll: per analysis, in the main loop).

    python3 -I tests/emu_tuner.py firmware/build39/v7-ui.elf [in.wav]

The tuner sums in double precision (the pedal's FPv5-D16 has it: the stock app runs .f64 code too, e.g. its pow()),
which Unicorn's Cortex-M7 model lacks; so this runs the same ELF code on Unicorn's "max" A-profile CPU (ARMv8 AArch32: Thumb-2, the FPv5 instructions, double precision): the
tuner uses nothing M-profile-specific, and the instruction counts are the M7's (the same instructions).

Without a WAV: a synthetic plucked low E (41.2 Hz, bass E1, 10 cents flat, stiff-string partials) and a 440 Hz
sine. With one: its first 2 s, and the readings are printed.
"""
import math, os, struct, sys
import numpy as np
from elftools.elf.elffile import ELFFile
from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB, Uc
from unicorn.arm_const import (UC_CPU_ARM_MAX, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_S0, UC_ARM_REG_SP,
                               UC_ARM_REG_LR, UC_ARM_REG_C1_C0_2, UC_ARM_REG_FPEXC, UC_ARM_REG_PC)

elf_path = sys.argv[1]
wav = sys.argv[2] if len(sys.argv) > 2 else None
elf = ELFFile(open(elf_path, 'rb'))
syms = {s.name: s['st_value'] for s in elf.get_section_by_name('.symtab').iter_symbols()}
mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
mu.ctl_set_cpu_model(UC_CPU_ARM_MAX)
for base, size in ((0, 0x40000), (0x20000000, 0x40000), (0x20200000, 0x80000), (0xE0000000, 0x100000),
                   (0x80000000, 0x400000)):                     # SDRAM: framebuffer, .sdram, .tuner (0x80200000)
    mu.mem_map(base, size)
mu.mem_map(0x600C0000, 0x40000)                         # v48: the resource area (fonts), read in place (v68: 0x600C0000)
for seg in elf.iter_segments():
    if seg['p_type'] == 'PT_LOAD' and seg['p_filesz']:
        mu.mem_write(seg['p_paddr'], seg.data())
for sec in elf.iter_sections():
    if sec.name == '.data':
        mu.mem_write(sec['sh_addr'], sec.data())
    if sec.name == '.bss':
        mu.mem_write(sec['sh_addr'], bytes(sec['sh_size']))
    if sec.name == '.tuner':
        mu.mem_write(sec['sh_addr'], bytes([0xA5]) * sec['sh_size'])   # (NOLOAD, not zeroed on the pedal: garbage)
mu.reg_write(UC_ARM_REG_C1_C0_2, mu.reg_read(UC_ARM_REG_C1_C0_2) | 0xF << 20)   # CPACR: cp10 / cp11
mu.reg_write(UC_ARM_REG_FPEXC, 0x40000000)                                         # FPEXC.EN
STOP = 0x3FF00
mu.mem_write(STOP, b'\x00\xbf\x00\xbf')
count = [0]
def on_code(uc, a, s, d):
    count[0] += 1
mu.hook_add(UC_HOOK_CODE, lambda uc, a, s, d: uc.emu_stop(), begin=STOP, end=STOP)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

_h = [None]
def call(fn, r=(), s0=None, measure=False):
    """Run fn; with measure, count its instructions (a Python hook on every instruction: slow, so only a sample of
    the calls is measured; the rest run at full speed with a wall-clock hang guard)."""
    for reg, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1), r):
        mu.reg_write(reg, v)
    if s0 is not None:
        mu.reg_write(UC_ARM_REG_S0, struct.unpack('<I', struct.pack('<f', s0))[0])
    mu.reg_write(UC_ARM_REG_SP, 0x2003F000)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    count[0] = 0
    if measure and _h[0] is None:              # the sample starts: count from here (flush: code translated before
        _h[0] = mu.hook_add(UC_HOOK_CODE, on_code)   # the hook was added wouldn't be counted)
        mu.ctl_flush_tb()
    elif not measure and _h[0] is not None:    # it ends: full speed again (flush: else the counting stays compiled in)
        mu.hook_del(_h[0]); _h[0] = None
        mu.ctl_flush_tb()
    mu.emu_start(fn | 1, STOP, timeout=60_000_000)
    if mu.reg_read(UC_ARM_REG_PC) != STOP:
        sys.exit(f"{fn:#x}: did not return (pc {mu.reg_read(UC_ARM_REG_PC):#x})")
    return count[0]

fails = 0
def check(ok, what):
    global fails
    print(("PASS  " if ok else "FAIL  ") + what)
    fails += not ok

IN, RD = 0x20240000, 0x20241000
NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
def run(x, label):
    call(syms['tuner_reset'])
    feeds, polls, reads = [], [], []
    for b in range(len(x) // 32):
        mu.mem_write(IN, x[b * 32:(b + 1) * 32].astype(np.float32).tobytes())
        m = 0.30 <= b * 32 / 48000 < 0.35                  # (cost: measured over 50 ms, ~5 analyses: counting is slow)
        n = call(syms['tuner_feed'], (IN, 32), measure=m)
        if m: feeds.append(n)
        n = call(syms['tuner_poll'], (RD,), s0=440.0, measure=m)
        if mu.reg_read(UC_ARM_REG_R0):
            if m: polls.append(n)
            v, live, note, cents, hz, lev = struct.unpack('<BBhfff', bytes(mu.mem_read(RD, 16)))
            reads.append(((b + 1) * 32 / 48000, v, live, note, cents, hz))
    f, p = max(feeds), max(polls)
    print(f"{label}: feed {np.mean(feeds):.0f} / max {f} instructions per 32 frames "
          f"({100 * f / (600e6 * 32 / 48000):.2f} % of a 600 MHz core at 1 instr/cycle); "
          f"analysis mean {np.mean(polls):.0f} / max {p} instructions (~{p / 600:.0f} us), {len(polls)} analyses")
    return reads, f, p

t = np.arange(int(48000 * 1.5)) / 48000
if wav:
    import soundfile as sf
    x, fs = sf.read(wav, dtype='float32')
    x = (x[:, 0] if x.ndim > 1 else x)[:96000]
    reads, f, p = run(x, os.path.basename(wav))
    for r in reads[::10]:
        print(f"  {r[0]:5.2f} s  " + (f"{NAMES[r[3] % 12]}{r[3] // 12 - 1} {r[4]:+6.2f} cents {r[5]:8.3f} Hz" + ("" if r[2] else " (held)") if r[1] else "-"))
else:
    f0 = 41.2034 * 2 ** (-10 / 1200)                            # E1, 10 cents flat
    B = 2.5e-4
    x = sum(0.3 / k * np.sin(2 * np.pi * f0 * k * math.sqrt(1 + B * k * k) * t) * np.exp(-t * (1.5 + 0.8 * k)) for k in range(1, 13))
    reads, f, p = run(x, "plucked E1 -10 cents")
    late = [r for r in reads if r[0] > 0.4 and r[1] and r[2]]
    ok = late and all(r[3] == 28 for r in late) and max(abs(r[4] + 10) for r in late) < 0.5
    check(ok, f"ARM: plucked E1 -10 cents reads E1 -10 +-0.5 after 0.4 s "
              f"({min(r[4] for r in late):+.2f} .. {max(r[4] for r in late):+.2f})" if late else "ARM: plucked E1: no reading")
    first = next((r[0] for r in reads if r[1] and r[3] == 28), 9)
    check(first < 0.25, f"ARM: first E1 reading after {first * 1000:.0f} ms (< 250)")
    check(100 < f < 2500, f"ARM: feed at most {f} instructions per 32 frames (counted: > 100; < 2500: < 0.2 % of the interrupt's budget)")
    check(100_000 < p < 2_500_000, f"ARM: an analysis at most {p} instructions (counted: > 100 k; < 2.5 M: ~4 ms at 600 MHz, every 10 ms of audio; the main loop runs it)")
    x = 0.1 * np.sin(2 * np.pi * 440 * t)
    reads, f, p = run(x, "sine 440 Hz")
    late = [r for r in reads if r[0] > 0.3 and r[1]]
    check(late and all(r[3] == 69 and abs(r[4]) < 0.1 for r in late),
          f"ARM: 440 Hz reads A4 +-0.1 cents ({min(r[4] for r in late):+.3f} .. {max(r[4] for r in late):+.3f})")
    print("\nall pass" if not fails else f"\n{fails} FAILED")
sys.exit(1 if fails else 0)
