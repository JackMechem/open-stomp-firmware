"""Negative tests for the flash gate: each deliberately broken update must be refused.

    python3 -I tests/test_gate.py [SOLO.bin]

With a custom-only update (mkupdate solo, v68: one file for every model), also: it passes on the Lite and on a Tiny
Stomp, and each broken app / resource area and the old one-model layouts are refused.

The official-file cases need SORAN's file and a pedal's backup (stock/, backup/: private, not in the public
repository); without them they are skipped and the solo cases run on stand-in flashes (nuxdfu.stand_in).
"""
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import nuxdfu as nd  # noqa: E402

VENDOR = nd.have_vendor_files()
if VENDOR:
    stock = nd.DfuFile.load(nd.STOCK)
    backup = nd.BACKUP.read_bytes()
    BINA = stock.sections["BINA"][0]
else:
    stock, backup = None, nd.stand_in(nd.APP_BASE, 2)


def rec_off(k):
    return BINA + k * nd.REC


def img_off(io):  # file offset of image byte io
    return BINA + (io // nd.DATA + 1) * nd.REC + nd.HDR + io % nd.DATA


def mutate(fn):
    b = bytearray(stock.buf)
    fn(b)
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as t:
        t.write(b)
    return nd.DfuFile.load(t.name)


def set_type(b, k, t):
    b[rec_off(k) + 2:rec_off(k) + 4] = struct.pack(">H", t)


CASES = {
    "staged m_dfu byte changed": lambda b: b.__setitem__(img_off(0x140100), b[img_off(0x140100)] ^ 1),
    "type-2 config record added": lambda b: set_type(b, 5, 2),
    "wrong model": lambda b: b.__setitem__(rec_off(0) + nd.HDR, b[rec_off(0) + nd.HDR] ^ 0xFF),
    "info record version changed": lambda b: b.__setitem__(rec_off(0) + nd.HDR + 8, 0),
    "block index skipped": lambda b: b.__setitem__(rec_off(10) + 0xF, 0x55),
    "bad app reset vector": lambda b: b.__setitem__(slice(img_off(4), img_off(4) + 4), struct.pack("<I", 0x60040001)),
    "bad app stack pointer": lambda b: b.__setitem__(slice(img_off(0), img_off(0) + 4), struct.pack("<I", 0x81000000)),
    "wrong USB id": lambda b: b.__setitem__(0x10, 0x28),
    "format byte": lambda b: b.__setitem__(7, 1),
}

ok = True
if VENDOR:
    g = nd.gate(stock, backup, stock)
    print(f"{'PASS' if g.ok else 'FAIL'}  stock file accepted")
    ok &= g.ok

    # The container our files are built in comes from constants (nuxdfu.info_record / container), not from the official
    # file: with the official file's own TEXT and EXTR it must rebuild that file byte for byte.
    toff, tsize = stock.sections["TEXT"]
    eoff, esize = stock.sections["EXTR"]
    same = (nd.info_record() == stock.records[0].raw and
            nd.container(stock.bina, stock.buf[toff:toff + tsize], stock.buf[eoff:eoff + esize]) == stock.buf)
    ok &= same
    print(f"{'PASS' if same else 'FAIL'}  info record and container constants rebuild the official file exactly")
    for name, fn in CASES.items():
        g = nd.gate(mutate(fn), backup, stock)
        refused = not g.ok
        ok &= refused
        print(f"{'PASS' if refused else 'FAIL'}  refuses: {name}  -> {g.failures[:1]}")

    # A unit whose boot program copies the app from 0x60080000 (the Tiny Stomp): this backup with its copy-source literal
    # changed. The official file passes on it (stock boots jme3 there).
    tiny = bytearray(backup)
    lit = struct.pack("<I", nd.APP_BASE)
    at = [o for o in range(0x2000, 0x10000, 4) if tiny[o:o + 4] == lit]
    tiny[at[0]:at[0] + 4] = struct.pack("<I", 0x60080000)
    tiny = bytes(tiny)
    g = nd.gate(stock, tiny, stock)
    good = len(at) == 1 and nd.boot_source(tiny) == 0x60080000 and nd.boot_source(backup) == nd.APP_BASE and g.ok
    ok &= good
    print(f"{'PASS' if good else 'FAIL'}  a unit that boots 0x60080000 (Tiny Stomp): the official file accepted  {g.failures[:1]}")
    both = bytearray(tiny); both[0xFFFC:0x10000] = lit            # (its code names both slots: an unknown unit)
    g = nd.gate(stock, bytes(both), stock)
    ok &= not g.ok
    print(f"{'PASS' if not g.ok else 'FAIL'}  refuses: a boot program that names both slots (unknown unit)  -> {g.failures[:1]}")
else:
    print("SKIP  the official file's cases (need stock/JME-EN_V1.1.1_modified.bin and a pedal's backup)")
    tiny = nd.stand_in(nd.APP_BASE + 0x40000, 3)

if len(sys.argv) > 1:   # v68: one solo file for every model (the app at 0x60040000 and 0x60080000, fonts at 0x600C0000)
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
    import mkupdate as mk  # noqa: E402
    solo = nd.DfuFile.load(sys.argv[1])
    SB = solo.sections["BINA"][0]
    s_off = lambda io: SB + (io // nd.DATA + 1) * nd.REC + nd.HDR + io % nd.DATA
    for unit, bk in (("the Lite", backup), ("the Tiny Stomp", tiny)):
        g = nd.gate(solo, bk, stock)
        print(f"{'PASS' if g.ok else 'FAIL'}  solo update (app twice + resources) accepted on {unit}  {g.failures[:1]}")
        ok &= g.ok
    unknown = bytearray(nd.stand_in(nd.APP_BASE + 0x40000, 3))   # (a boot program naming both slots: an unknown unit)
    unknown[0xFFFC:0x10000] = struct.pack("<I", nd.APP_BASE)
    g = nd.gate(solo, bytes(unknown), stock)
    ok &= not g.ok
    print(f"{'PASS' if not g.ok else 'FAIL'}  refuses the solo update on a unit whose boot program names both slots  -> {g.failures[:1]}")
    rsize = struct.unpack_from("<I", solo.buf, s_off(0x80004))[0]

    def load(b):
        with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as t:
            t.write(b)
        return nd.DfuFile.load(t.name)

    def smut(fn):
        b = bytearray(solo.buf)
        fn(b)
        return load(b)
    flip = lambda *ios: lambda b: [b.__setitem__(s_off(io), b[s_off(io)] ^ 1) for io in ios]
    SOLO_CASES = {
        "resources: a font byte changed (CRC)": flip(0x80000 + 0x100),
        "resources: made for another app (app CRC field)": flip(0x80000 + 12),
        "resources: data past their size": flip(0x80000 + rsize + 4),
        "app: a byte changed in one slot only": flip(0x40000 + 0x200),
        "app: a byte changed in both slots (CRC)": flip(0x200, 0x40000 + 0x200),
        "app: data past the boot copy in both slots": flip(nd.APP_COPY + 4, 0x40000 + nd.APP_COPY + 4),
    }
    if len(solo.records) - 1 > 0xC0000 // nd.DATA:
        SOLO_CASES["a byte past the resource area"] = flip(0xC0000 + 4)
    for name, fn in SOLO_CASES.items():
        for unit, bk in (("", backup), (" (Tiny Stomp)", tiny)):
            g = nd.gate(smut(fn), bk, stock)
            ok &= not g.ok
            print(f"{'PASS' if not g.ok else 'FAIL'}  refuses{unit}: {name}  -> {g.failures[:1]}")
    # the files of build 67 and before (one per model: app in one slot, fonts in the other): refused on both models
    window = b"".join(r.data for r in solo.records[1:])
    app, res = window[:0x40000], window[0x80000:0xC0000]
    for name, img in (("an old Dual / Lite-layout file", app + res), ("an old Tiny-layout file", res + app)):
        old = load(mk.build_file(img, mk.notes_text(None, "old layout")))
        for unit, bk in (("", backup), (" (Tiny Stomp)", tiny)):
            g = nd.gate(old, bk, stock)
            ok &= not g.ok
            print(f"{'PASS' if not g.ok else 'FAIL'}  refuses{unit}: {name}  -> {g.failures[:1]}")
sys.exit(0 if ok else 1)
