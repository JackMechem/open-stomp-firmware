#!/usr/bin/env python3
"""Decode a USB device's raw descriptors (Linux sysfs) with USB Audio Class 1/2 detail. Read-only.

    python3 -I tools/usbdesc.py                 list USB devices
    python3 -I tools/usbdesc.py 1-4             decode /sys/bus/usb/devices/1-4/descriptors
    python3 -I tools/usbdesc.py FILE.bin        decode a saved copy (device + configuration descriptors)
"""
import struct
import sys
from pathlib import Path

SYS = Path("/sys/bus/usb/devices")
EP_TYPE = ["control", "isochronous", "bulk", "interrupt"]
ISO_SYNC = ["none", "async", "adaptive", "sync"]
ISO_USAGE = ["data", "feedback", "implicit feedback data", "reserved"]
UAC1_AC = {1: "HEADER", 2: "INPUT_TERMINAL", 3: "OUTPUT_TERMINAL", 4: "MIXER_UNIT", 5: "SELECTOR_UNIT",
           6: "FEATURE_UNIT", 7: "PROCESSING_UNIT", 8: "EXTENSION_UNIT"}
UAC2_AC = {1: "HEADER", 2: "INPUT_TERMINAL", 3: "OUTPUT_TERMINAL", 4: "MIXER_UNIT", 5: "SELECTOR_UNIT",
           6: "FEATURE_UNIT", 7: "EFFECT_UNIT", 8: "PROCESSING_UNIT", 9: "EXTENSION_UNIT", 10: "CLOCK_SOURCE",
           11: "CLOCK_SELECTOR", 12: "CLOCK_MULTIPLIER", 13: "SAMPLE_RATE_CONVERTER"}
TERM = {0x0101: "USB streaming", 0x0201: "microphone", 0x0301: "speaker", 0x0302: "headphones",
        0x0401: "headset", 0x0603: "line connector", 0x0605: "SPDIF", 0x0600: "external", 0x0602: "digital audio",
        0x0710: "synthesizer", 0x0713: "instrument", 0x0201 + 0: "microphone"}


def strings(dev: Path):
    out = {}
    for n in ("manufacturer", "product", "serial"):
        p = dev / n
        if p.exists():
            out[n] = p.read_text().strip()
    return out


def decode(raw: bytes):
    i, cur_class, cur_sub, uac = 0, None, None, 1
    while i + 2 <= len(raw):
        ln, ty = raw[i], raw[i + 1]
        if ln < 2:
            print(f"  ! bad length {ln} at {i}")
            return
        d = raw[i:i + ln]
        if ty == 1:
            bcd, cls, sub, proto, mps0, vid, pid, rel = struct.unpack_from("<HBBBBHHH", d, 2)
            print(f"DEVICE  usb {bcd >> 8}.{bcd & 0xFF:02x}  class {cls:02x}/{sub:02x}/{proto:02x}  ep0 {mps0}  "
                  f"{vid:04x}:{pid:04x}  rel {rel:04x}  configs {d[17]}")
        elif ty == 2:
            tl, nif, val, _s, attr, mp = struct.unpack_from("<HBBBBB", d, 2)
            print(f"CONFIG  total {tl}  interfaces {nif}  value {val}  attrs {attr:02x}  max power {mp * 2} mA")
        elif ty == 11:
            print(f"  IAD  first interface {d[2]}  count {d[3]}  class {d[4]:02x}/{d[5]:02x}/{d[6]:02x}")
        elif ty == 4:
            cur_class, cur_sub = d[5], d[6]
            if cur_class == 1:
                uac = 2 if d[7] == 0x20 else 1
            kind = {1: "AUDIO", 2: "CDC", 0x0A: "CDC-DATA", 3: "HID", 0xFF: "VENDOR"}.get(cur_class, f"{cur_class:02x}")
            sub = {1: "control", 2: "streaming", 3: "MIDI streaming"}.get(cur_sub, f"{cur_sub:02x}") if cur_class == 1 else f"{cur_sub:02x}"
            print(f" INTERFACE {d[2]} alt {d[3]}  endpoints {d[4]}  {kind} {sub}  protocol {d[7]:02x}")
        elif ty == 5:
            addr, attr, mps, interval = d[2], d[3], struct.unpack_from("<H", d, 4)[0], d[6]
            t = attr & 3
            extra = f"  sync {ISO_SYNC[(attr >> 2) & 3]}  usage {ISO_USAGE[(attr >> 4) & 3]}" if t == 1 else ""
            more = f"  (x{((mps >> 11) & 3) + 1} per microframe)" if mps >> 11 else ""
            sync_ext = f"  refresh {d[7]} synchaddr {d[8]:02x}" if ln >= 9 else ""
            print(f"   ENDPOINT {addr & 0x0F} {'IN ' if addr & 0x80 else 'OUT'}  {EP_TYPE[t]}  max packet {mps & 0x7FF}{more}"
                  f"  interval {interval}{extra}{sync_ext}")
        elif ty == 0x24 and cur_class == 1 and cur_sub == 1:
            st = d[2]
            name = (UAC2_AC if uac == 2 else UAC1_AC).get(st, f"{st:02x}")
            info = ""
            if st == 1:
                info = f"bcdADC {struct.unpack_from('<H', d, 3)[0]:04x}"
            elif st == 2:
                tt = struct.unpack_from("<H", d, 4)[0]
                nch = d[8] if uac == 1 else d[8]
                info = f"id {d[3]} type {tt:04x} ({TERM.get(tt, '?')}) channels {d[7] if uac == 1 else d[8]}"
            elif st == 3:
                tt = struct.unpack_from("<H", d, 4)[0]
                info = f"id {d[3]} type {tt:04x} ({TERM.get(tt, '?')}) source {d[7]}"
            elif st == 6:
                info = f"id {d[3]} source {d[4]}"
            elif st == 10 and uac == 2:
                info = f"id {d[3]} attrs {d[4]:02x} controls {d[5]:02x}"
            print(f"   AC {name}  {info}  [{d.hex(' ')}]")
        elif ty == 0x24 and cur_class == 1 and cur_sub == 2:
            st = d[2]
            if st == 1:
                if uac == 1:
                    print(f"   AS GENERAL  terminal {d[3]}  delay {d[4]}  format {struct.unpack_from('<H', d, 5)[0]:04x}")
                else:
                    print(f"   AS GENERAL  terminal {d[3]}  channels {d[10]}  formats {struct.unpack_from('<I', d, 6)[0]:08x}")
            elif st == 2:
                if uac == 1:
                    nfr = d[7]
                    rates = [int.from_bytes(d[8 + 3 * k:11 + 3 * k], "little") for k in range(nfr)] if nfr else \
                            [int.from_bytes(d[8:11], "little"), int.from_bytes(d[11:14], "little")]
                    print(f"   FORMAT TYPE {d[3]}  channels {d[4]}  subframe {d[5]} bytes  {d[6]} bits  "
                          f"rates {rates}{' (continuous)' if not nfr else ''}")
                else:
                    print(f"   FORMAT TYPE {d[3]}  subslot {d[4]} bytes  {d[5]} bits")
            else:
                print(f"   AS {st:02x}  [{d.hex(' ')}]")
        elif ty == 0x25:
            print(f"   CS ENDPOINT  [{d.hex(' ')}]")
        else:
            print(f"  desc type {ty:02x}  [{d.hex(' ')}]")
        i += ln


def main():
    a = sys.argv[1:]
    if not a:
        for dev in sorted(SYS.iterdir()):
            if (dev / "idVendor").exists():
                print(dev.name, (dev / "idVendor").read_text().strip() + ":" + (dev / "idProduct").read_text().strip(),
                      (dev / "product").read_text().strip() if (dev / "product").exists() else "")
        return
    p = Path(a[0])
    if p.is_file():
        raw = p.read_bytes()
    else:
        dev = SYS / a[0]
        raw = (dev / "descriptors").read_bytes()
        print(strings(dev))
        for f in sorted(dev.glob(f"{a[0]}:*/interface")):
            print(f"  interface string {f.parent.name}: {f.read_text().strip()}")
    decode(raw)


if __name__ == "__main__":
    main()
