"""USB audio offline: the firmware's real USB stack (TinyUSB, audio + CDC, our glue) in Unicorn with a fake host
that enumerates it like a computer and then streams both ways.

    python3 -I tests/emu_usb_audio.py firmware/build/v7-ui.elf

The controller model completes whatever the stack primes: a transfer descriptor's remaining byte count is
written back and the endpoint's completion bit raised, then the USB interrupt and usb_task() run, as on the
pedal. Checks:
  1. enumeration: device and configuration descriptors (decoded with tools/usbdesc.py), SET_ADDRESS, SET_CONFIG
  2. the audio controls a host uses: sample rate (cur, range, set 48 kHz; 44.1 kHz refused), clock valid,
     volume range, volume and mute set/get
  3. streaming 300 ms: the "DSP" (usb_audio_record / usb_audio_play, called like the DSP interrupt does) sends
     a ramp to the host and plays the host's ramp; the host must receive every frame once, in order, in packets of
     47..49 frames, and the DSP must get the host's frames in order after the playback FIFO primes; the
     feedback endpoint must report ~48 frames per ms.
"""
import struct
import sys
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import (UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS,
                     UC_MODE_THUMB, Uc, UcError)
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M7

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import usbdesc  # noqa: E402
import thumb_it  # noqa: E402

USB = 0x402E0000
R = {"USBCMD": 0x140, "USBSTS": 0x144, "USBINTR": 0x148, "DEVICEADDR": 0x154, "ENDPTLISTADDR": 0x158,
     "PORTSC1": 0x184, "USBMODE": 0x1A8, "SETUPSTAT": 0x1AC, "PRIME": 0x1B0, "FLUSH": 0x1B4, "STAT": 0x1B8,
     "COMPLETE": 0x1BC}
CAPS = {0x000: 0xE4A1FA05, 0x004: 0x35, 0x008: 0x10020001, 0x00C: 0x11, 0x100: 0x01000040,
        0x104: 0x00010011, 0x120: 0x1, 0x124: 0x188}       # read-only values from the stock snapshot
SCRATCH = 0x20230000                                       # OCRAM, past the app's: float buffers for the DSP calls

elf = ELFFile(open(sys.argv[1], "rb"))
sym = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()}
mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
for base, size in ((0, 0x40000), (0x20000000, 0x40000), (0x20200000, 0x80000), (0x40000000, 0x10000000),
                   (0xE0000000, 0x100000), (0x80000000, 0x200000)):   # SDRAM (v34: the delay line)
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
st = {"pending": 0, "stall": False, "cyc": 0}


def on_read(uc, acc, a, size, v, d):
    if a == 0xE0001004:
        st["cyc"] += 50_000
        wr(a, st["cyc"])
    elif a == 0x400D8010:
        wr(a, rd(a) | 1 << 31)                       # PLL_USB1 locked
    elif a == USB + R["USBCMD"]:
        wr(a, rd(a) & ~2)                            # controller reset completes at once
    elif a in (USB + R["PRIME"], USB + R["FLUSH"]):
        wr(a, 0)                                     # prime/flush complete at once


def on_write(uc, acc, a, size, v, d):
    if a == USB + R["PRIME"]:
        st["pending"] |= v
    elif a == USB + R["FLUSH"]:
        st["pending"] &= ~v
    elif USB + 0x1C0 <= a < USB + 0x1E0 and v & ((1 << 0) | (1 << 16)):
        st["stall"] = True                           # ENDPTCTRLn RXS / TXS


STOP = 0x3FF00
mu.mem_write(STOP, b"\x00\xbf\x00\xbf")
mu.hook_add(UC_HOOK_MEM_READ, on_read)
mu.hook_add(UC_HOOK_MEM_WRITE, on_write, begin=USB, end=USB + 0x200)
mu.hook_add(UC_HOOK_CODE, lambda uc, a, s, d: uc.emu_stop() if a == STOP else None, begin=STOP, end=STOP)
print(f"Unicorn IT-block workaround on {thumb_it.install(mu, elf)} instructions (tests/thumb_it.py)")


def call(name, *args):
    for reg, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R0 + 1, UC_ARM_REG_R0 + 2), args):
        mu.reg_write(reg, v & 0xFFFFFFFF)
    mu.reg_write(UC_ARM_REG_SP, 0x2003F000)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    try:
        mu.emu_start(sym[name] | 1, STOP, timeout=30_000_000)     # (a hang guard: no count=, tests/thumb_it.py)
    except UcError as e:
        sys.exit(f"{name}: {e} at pc {mu.reg_read(UC_ARM_REG_PC):#x}")
    if mu.reg_read(UC_ARM_REG_PC) != STOP:
        pcs = {}                                     # where it loops: sample the next 20000 instructions
        h = mu.hook_add(UC_HOOK_CODE, lambda uc, ad, sz, dd: pcs.__setitem__(ad, pcs.get(ad, 0) + 1))
        mu.ctl_flush_tb()                            # (else code translated earlier isn't seen by the hook)
        try:
            mu.emu_start(mu.reg_read(UC_ARM_REG_PC) | 1, STOP, count=20000)
        except UcError:
            pass
        mu.hook_del(h)
        hot = sorted(pcs, key=pcs.get, reverse=True)[:12]
        sys.exit(f"{name}: did not return (stuck at pc {mu.reg_read(UC_ARM_REG_PC):#x}); hottest pcs "
                 + " ".join(f"{a:#x}" for a in sorted(hot)))
    return mu.reg_read(UC_ARM_REG_R0)


ok = True


def check(name, cond, detail=""):
    global ok
    ok &= bool(cond)
    print(f"{'PASS' if cond else 'FAIL'}  {name} {detail}")


for i in range((sym["__init_array_end"] - sym["__init_array_start"]) // 4):
    mu.reg_write(UC_ARM_REG_SP, 0x2003F000)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    mu.emu_start(rd(sym["__init_array_start"] + 4 * i) | 1, STOP, timeout=10_000_000)

call("usb_init")
QH = rd(USB + R["ENDPTLISTADDR"])


def irq(sts, task=True, **regs):
    for k, v in regs.items():
        wr(USB + R[k], v)
    wr(USB + R["USBSTS"], sts)
    call("USB_OTG1_IRQHandler")
    for k in ("USBSTS", "SETUPSTAT", "COMPLETE"):
        wr(USB + R[k], 0)
    if task:
        for _ in range(3):
            call("usb_task")


def bit(ep, din): return 1 << (ep + (16 if din else 0))


def complete(ep, din, data=b"", task=True):
    """Finish the transfer primed on ep: IN -> the bytes sent; OUT -> deliver data."""
    st["pending"] &= ~bit(ep, din)
    qtd = rd(QH + 64 * (2 * ep + din) + 8) & ~0x1F
    tok = rd(qtd + 4)
    total, buf = (tok >> 16) & 0x7FFF, rd(qtd + 8)
    out = b""
    if din:
        out = bytes(mu.mem_read(buf, total)) if total else b""
        remaining = 0
    else:
        mu.mem_write(buf, data[:total])
        remaining = total - min(len(data), total)
    wr(qtd + 4, (tok & ~((0x7FFF << 16) | (1 << 7))) | (remaining << 16))
    irq(1 << 0, task=task, COMPLETE=bit(ep, din))
    return out


def control(setup, data_out=b""):
    """One control transfer; returns the IN data (bytes), True for an OUT/no-data success, None if stalled."""
    st["stall"] = False
    mu.mem_write(QH + 0x28, setup)
    irq(1 << 0, SETUPSTAT=1)
    din, wlen = setup[0] & 0x80, struct.unpack_from("<H", setup, 6)[0]
    got, sent = b"", False
    for _ in range(64):
        if st["stall"]:
            return None
        p = st["pending"]
        if din:
            if p & bit(0, 1):
                got += complete(0, 1)
            elif p & bit(0, 0):
                complete(0, 0)                       # status
                return got
        else:
            if wlen and not sent and p & bit(0, 0):
                complete(0, 0, data_out); sent = True
            elif p & bit(0, 1):
                complete(0, 1)                       # status (zero length)
                return True
        if not p & (bit(0, 0) | bit(0, 1)):
            irq(0)                                   # let the task run
    return None if st["stall"] else "timeout"


def get_desc(t, idx, n): return control(struct.pack("<BBHHH", 0x80, 6, (t << 8) | idx, 0, n))


# ---- 1. enumeration -------------------------------------------------------------------------------
irq((1 << 6) | (1 << 2), PORTSC1=(2 << 26) | 0x5)      # bus reset + port change, high speed
dev = get_desc(1, 0, 64)
# build 70: the pedal's own ID 3962:2000 (stock's), with a device version other than stock's 0x0101
check("device descriptor", isinstance(dev, bytes) and dev[:2] == b"\x12\x01" and dev[8:12] == b"\x62\x39\x00\x20"
      and dev[12:14] != b"\x01\x01",
      dev.hex(" ") if isinstance(dev, bytes) else repr(dev))
check("SET_ADDRESS 5", control(struct.pack("<BBHHH", 0x00, 5, 5, 0, 0)) is True)
head = get_desc(2, 0, 9)
total = struct.unpack_from("<H", head, 2)[0] if isinstance(head, bytes) else 0
cfg = get_desc(2, 0, total)
check("configuration descriptor in full (v41: 7 interfaces, MIDI 5..6)", isinstance(cfg, bytes) and len(cfg) == total and cfg[4] == 7,
      f"{len(cfg) if isinstance(cfg, bytes) else cfg} of {total} bytes, {cfg[4] if isinstance(cfg, bytes) else '?'} interfaces")
if isinstance(cfg, bytes):
    usbdesc.decode(dev + cfg)
check("SET_CONFIGURATION 1 (MIDI OUT endpoint 0x05 armed)", control(struct.pack("<BBHHH", 0x00, 9, 1, 0, 0)) is True
      and st["pending"] & bit(5, 0))
# Linux (snd-usb-audio) puts each streaming interface in alt 0 while probing, before anything else
for itf in (1, 2):
    check(f"SET_INTERFACE {itf} alt 0 (as Linux does at probe)", control(struct.pack("<BBHHH", 0x01, 11, 0, itf, 0)) is True)

# ---- 2. audio controls ------------------------------------------------------------------------------
CLOCK, FU_REC, FU_PLAY = 16, 2, 5


def aget(entity, sel, req, n, ch=0):
    return control(struct.pack("<BBHHH", 0xA1, req, (sel << 8) | ch, (entity << 8) | 0, n))


def aset(entity, sel, data, ch=0):
    return control(struct.pack("<BBHHH", 0x21, 1, (sel << 8) | ch, (entity << 8) | 0, len(data)), data)


r = aget(CLOCK, 1, 1, 4)
check("clock: sample rate = 48000", r == struct.pack("<I", 48000), repr(r))
r = aget(CLOCK, 1, 2, 14)
check("clock: rate range = one subrange 48000..48000", r == struct.pack("<HIII", 1, 48000, 48000, 0), repr(r))
check("clock: valid", aget(CLOCK, 2, 1, 1) == b"\x01")
check("clock: set 48000 accepted", aset(CLOCK, 1, struct.pack("<I", 48000)) is True)
check("clock: set 44100 refused (stall)", aset(CLOCK, 1, struct.pack("<I", 44100)) is None)
for fu, name in ((FU_REC, "capture"), (FU_PLAY, "playback")):
    r = aget(fu, 2, 2, 8)
    check(f"{name} volume range = -64..0 dB, 1 dB steps", r == struct.pack("<Hhhh", 1, -64 * 256, 0, 256), repr(r))
check("playback volume set -10 dB, read back", aset(FU_PLAY, 2, struct.pack("<h", -2560)) is True
      and aget(FU_PLAY, 2, 1, 2) == struct.pack("<h", -2560))
check("capture mute set, read back", aset(FU_REC, 1, b"\x01") is True and aget(FU_REC, 1, 1, 1) == b"\x01")
aset(FU_REC, 1, b"\x00")
aset(FU_PLAY, 2, struct.pack("<h", 0))
check("unknown entity refused", aget(9, 1, 1, 4) is None)

# ---- 3. streaming -------------------------------------------------------------------------------------
EP_IN, EP_OUT, EP_FB = 3, 1, 1
check("start capture (SET_INTERFACE 1 alt 1): EP 0x83 primed",
      control(struct.pack("<BBHHH", 0x01, 11, 1, 1, 0)) is True and st["pending"] & bit(EP_IN, 1))
check("start playback (SET_INTERFACE 2 alt 1): EP 0x01 and feedback 0x81 primed",
      control(struct.pack("<BBHHH", 0x01, 11, 1, 2, 0)) is True and st["pending"] & bit(EP_OUT, 0) and
      st["pending"] & bit(EP_FB, 1))

L, Rr, PL, PR, STATS = SCRATCH, SCRATCH + 0x400, SCRATCH + 0x800, SCRATCH + 0xC00, SCRATCH + 0x1000
S = {"rec_next": 0, "host_next": 0, "received": [], "played": [], "dsp_frac": 0.0, "host_frac": 0.0, "fb": 6.0}


def stream(n_ms, dsp_rate=48000.0, host_follows_fb=False):
    """n_ms of streaming. The DSP makes/uses dsp_rate frames per s in blocks of 32; the host sends 48 frames per
    ms, or, like a real one, as many as the feedback says (6.0 per microframe = 48 per ms)."""
    sizes, fbs, levels = [], [], []
    for _ in range(n_ms):
        S["dsp_frac"] += dsp_rate / 1000.0
        while S["dsp_frac"] >= 32:
            S["dsp_frac"] -= 32
            r = S["rec_next"]
            vals = [((r + i) % 4096 - 2048) / 4096.0 for i in range(32)]   # a ramp, exact in float and S32
            mu.mem_write(L, struct.pack("<32f", *vals))
            mu.mem_write(Rr, struct.pack("<32f", *[-v for v in vals]))
            call("usb_audio_record", L, Rr, 32)
            S["rec_next"] += 32
            call("usb_audio_play", PL, PR, 32)
            S["played"] += list(struct.unpack("<32f", mu.mem_read(PL, 128)))
        if st["pending"] & bit(EP_IN, 1):
            pkt = complete(EP_IN, 1, task=False)
            sizes.append(len(pkt) // 8)
            S["received"] += [struct.unpack_from("<ii", pkt, 8 * k) for k in range(len(pkt) // 8)]
        if st["pending"] & bit(EP_OUT, 0):
            S["host_frac"] += S["fb"] * 8 if host_follows_fb else 48.0
            n = int(S["host_frac"])
            S["host_frac"] -= n
            h = S["host_next"]
            frames = b"".join(struct.pack("<ii", (h + k) << 8, -((h + k) << 8)) for k in range(n))
            S["host_next"] += n
            complete(EP_OUT, 0, frames, task=False)
        if st["pending"] & bit(EP_FB, 1):
            fb = complete(EP_FB, 1, task=False)
            if len(fb) == 4:
                S["fb"] = struct.unpack("<I", fb)[0] / 65536.0
                fbs.append(S["fb"])
        call("usb_audio_get_stats", STATS)
        levels.append(rd(STATS + 8))
    return sizes, fbs, levels


def check_streams(tag, sizes, fbs, levels, want_mean, tol=0.05):
    rec = S["received"]
    exp = lambda i: (int(((i % 4096 - 2048) / 4096.0) * 2**31), -int(((i % 4096 - 2048) / 4096.0) * 2**31))
    bad = next((i for i, v in enumerate(rec) if v != exp(i)), None)
    check(f"{tag} capture: every frame once, in order (left ramp, right its negative)",
          len(rec) > S["rec_next"] - 400 and bad is None,
          f"{len(rec)} frames received of {S['rec_next']} made" + (f"; first difference at {bad}" if bad is not None else ""))
    steady = sizes[20:]
    mean = sum(steady) / len(steady) if steady else 0
    check(f"{tag} capture packets: 47..49 frames, mean {want_mean:.3f}",
          steady and min(steady) >= 47 and max(steady) <= 49 and abs(mean - want_mean) < tol,
          f"sizes {sorted(set(steady))}, mean {mean:.3f}")
    pl = S["played"]
    start = next((i for i, v in enumerate(pl) if v != 0.0), None)
    vals = [round(v * 2**31) >> 8 for v in pl[start:]] if start is not None else []
    gaps = [i for i in range(1, len(vals)) if vals[i] != vals[i - 1] + 1]
    check(f"{tag} playback: every host frame in order, no gaps", start is not None and not gaps,
          f"started after {start} frames, {len(vals)} frames, gaps at {gaps[:5]}")
    under = rd(STATS + 12)
    half = CFG_OUT_FRAMES // 2
    lv = levels[50:]
    check(f"{tag} playback FIFO stays near half full ({half} frames), no underruns",
          under == 0 and lv and min(lv) > half - 100 and max(lv) < half + 100,
          f"underruns {under}, FIFO min/max {min(lv) if lv else None}/{max(lv) if lv else None}")
    return fbs


CFG_OUT_FRAMES = 8 * 392 // 8
sizes, fbs, levels = stream(300)
# (the first 300 ms also fill the capture FIFO to its threshold, ~140 frames: a slightly lower mean)
fbs = check_streams("48 kHz both:", sizes, fbs, levels, 48.0, tol=0.15)
check("feedback: ~48 frames per ms (6.0 per microframe in 16.16)", fbs and all(5.9 < f < 6.1 for f in fbs[5:]),
      f"{len(fbs)} values, last {fbs[-1] if fbs else None}")
# the pedal's clock 0.1 % fast for 2 s; a host that follows the feedback
sizes, fbs, levels = stream(2000, dsp_rate=48048.0, host_follows_fb=True)
check_streams("pedal +0.1 %:", sizes, fbs, levels, 48.048)
tail = fbs[-500:]
check("feedback follows the pedal: ~6.006 per microframe", tail and abs(sum(tail) / len(tail) - 6.006) < 0.002,
      f"mean of the last 500: {sum(tail) / len(tail):.4f}" if tail else "none")

# ---- 4. MIDI (v41) ---------------------------------------------------------------------------------------------
# the host sends two USB-MIDI packets on 0x05; the app reads them one at a time; what it writes goes out on 0x85
MB = 0x2003D000
sent = bytes([0x0B, 0xB0, 80, 0, 0x0C, 0xC0, 3, 0])
complete(5, 0, sent)
got = []
for _ in range(3):
    got.append(bytes(mu.mem_read(MB, 4)) if call("usb_midi_read", MB) else None)
check("MIDI in: two packets from the host, read one at a time, then none", got == [sent[:4], sent[4:], None], str(got))
check("MIDI in: the OUT endpoint is armed again", st["pending"] & bit(5, 0))
mu.mem_write(MB, bytes([0x0B, 0xB4, 68, 127]))
w = call("usb_midi_write", MB)
for _ in range(3): call("usb_task")
out = complete(5, 1) if st["pending"] & bit(5, 1) else None
check("MIDI out: a packet the app writes goes out on 0x85", w == 1 and out == bytes([0x0B, 0xB4, 68, 127]), f"{w} {out}")
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
