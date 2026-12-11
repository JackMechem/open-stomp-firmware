#!/usr/bin/env python3
"""Gate a patched firmware update before flashing.

Byte-diffs a candidate update file against the stock one and REFUSES it unless every change is a
safe one: a data byte inside a type-4 (image) record, in the app area, and NOT in the m_dfu staging
block. Any change to the container header, a record header, a type-1/2 record, or the m_dfu staging
block is a brick risk and fails the check.

    safety_check.py <patched.bin> [--stock <stock.bin>]

Exit 0 = safe to flash, non-zero = do NOT flash. The checker first reconstructs the stock image
from the stock file's records and asserts it equals images/image.bin; if that self-check fails the
record parsing is wrong and the tool refuses to judge anything.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
STOCK = ROOT / "stock" / "JME-EN_V1.1.1_modified.bin"
IMAGE = ROOT / "images" / "image.bin"

BINA_OFF = 0x3BC
REC = 0x21C          # record size
HDR = 0x1C           # record header size
DATA = 0x200         # record data size
T_INFO, T_CONFIG, T_IMAGE = 1, 2, 4
# m_dfu staging block in IMAGE space (flash 0x60180000). Copied over the live DFU loader at boot
# with no validation -> never change it. Guard the whole 64 KB erase block it sits in.
STAGING = (0x140000, 0x150000)
FLASH_APP = 0x60040000   # image offset 0 maps here


def rtype(hdr):
    return (hdr[2] << 8) | hdr[3]


def bina_bounds(buf):
    """Read the section table (@0x224, 3×{name[4], u32 size LE, u32 off LE}) and return BINA's
    (offset, size). Falls back to the known constants if the table doesn't parse."""
    import struct
    for i in range(3):
        name, size, off = struct.unpack_from("<4sII", buf, 0x224 + i * 12)
        if name == b"BINA":
            return off, size
    return BINA_OFF, 0xF6AC5C


def parse(buf):
    """Return (records, image_starts, image, n). records[k]=(type, file_off_of_data);
    image_starts[k]=image offset of this record's data (type-4 only); image = concatenated type-4
    data. Records are confined to the BINA section (not the TEXT/EXTR sections after it)."""
    off0, size = bina_bounds(buf)
    assert off0 == BINA_OFF, f"unexpected BINA offset {off0:#x}"
    n = size // REC
    records = []
    image = bytearray()
    image_starts = []
    for k in range(n):
        off = BINA_OFF + k * REC
        hdr = buf[off:off + HDR]
        t = rtype(hdr)
        dstart = off + HDR
        image_starts.append(len(image) if t == T_IMAGE else None)
        if t == T_IMAGE:
            image += buf[dstart:dstart + DATA]
        records.append((t, dstart))
    return records, image_starts, bytes(image), n


def classify(i, records, image_starts, n):
    """Where does file byte i fall, and is a change there allowed? Returns (allowed, reason, imgoff)."""
    if i < BINA_OFF or i >= BINA_OFF + n * REC:
        return False, "outside BINA (container header / section table / TEXT / EXTR)", None
    k = (i - BINA_OFF) // REC
    within = (i - BINA_OFF) % REC
    t, dstart = records[k]
    if within < HDR:
        return False, f"record #{k} header (type/index/progress)", None
    if t != T_IMAGE:
        kind = {T_INFO: "info", T_CONFIG: "config"}.get(t, f"type-{t}")
        return False, f"record #{k} is a {kind} record (not image data)", None
    imgoff = image_starts[k] + (within - HDR)
    if STAGING[0] <= imgoff < STAGING[1]:
        return False, f"m_dfu staging block (image {imgoff:#08x}) — would corrupt the recovery loader", imgoff
    return True, "", imgoff


def main():
    args = sys.argv[1:]
    stock_path = STOCK
    if "--stock" in args:
        j = args.index("--stock")
        stock_path = Path(args[j + 1]); del args[j:j + 2]
    if not args:
        sys.exit(__doc__)
    patched = Path(args[0]).read_bytes()
    if not Path(stock_path).is_file():
        sys.exit(f"{stock_path}: not found. This check needs SORAN's official update file (not in the repository): "
                 "give it with --stock FILE.")
    stock = Path(stock_path).read_bytes()

    # self-check: our record parsing must reproduce the known-good image
    records, image_starts, recon, n = parse(stock)
    if IMAGE.exists():
        want = IMAGE.read_bytes()
        # image.bin is trimmed to the real image; the final record is padding + the 2-byte end
        # trailer. The parsing is proven if the reconstruction matches image.bin over its length.
        if recon[:len(want)] != want:
            print(f"!! REFUSING TO JUDGE: reconstructed stock image does not match images/image.bin "
                  f"({len(want):#x} B) over its length. Record parsing is wrong.")
            sys.exit(3)
        print(f"parse self-check OK: stock reconstructs to images/image.bin ({len(want):#x} B) "
              f"+ {len(recon) - len(want):#x} trailing (pad/end-trailer)")
    else:
        print("!! images/image.bin missing — cannot self-check parsing; proceeding with caution")

    if len(patched) != len(stock):
        print(f"!! FAIL: size {len(patched)} != stock {len(stock)}. A patch must not change the file size.")
        sys.exit(1)

    # no record may change type (new type-2 config records are a brick risk)
    pr, _, _, pn = parse(patched)
    bad_type = [k for k in range(min(n, pn)) if pr[k][0] != records[k][0]]
    if bad_type:
        print(f"!! FAIL: {len(bad_type)} record(s) changed type, first #{bad_type[0]} "
              f"{records[bad_type[0]][0]}->{pr[bad_type[0]][0]}")
        sys.exit(1)

    diffs = [i for i in range(len(stock)) if patched[i] != stock[i]]
    if not diffs:
        print("No differences from stock — nothing to flash.")
        sys.exit(2)

    allowed, forbidden = [], []
    for i in diffs:
        ok, reason, imgoff = classify(i, records, image_starts, n)
        (allowed if ok else forbidden).append((i, reason, imgoff, stock[i], patched[i]))

    # group allowed changes into contiguous image runs for a readable report
    allowed.sort(key=lambda x: x[2])
    print(f"\n{len(diffs)} byte(s) changed: {len(allowed)} safe, {len(forbidden)} forbidden")
    if allowed:
        print("\nSafe changes (type-4 image data, app area, outside m_dfu staging):")
        runs = []
        for i, _, imgoff, a, b in allowed:
            if runs and imgoff == runs[-1][1] + 1:
                runs[-1][1] = imgoff
            else:
                runs.append([imgoff, imgoff])
        for s, e in runs:
            print(f"   image {s:#08x}..{e:#08x}  (flash {FLASH_APP + s:#010x})  {e - s + 1} byte(s)")
    if forbidden:
        print("\n*** FORBIDDEN changes — DO NOT FLASH ***")
        for i, reason, imgoff, a, b in forbidden[:40]:
            print(f"   file {i:#09x}: {a:02X}->{b:02X}  — {reason}")
        if len(forbidden) > 40:
            print(f"   … {len(forbidden) - 40} more")
        print("\nFAIL: this update could brick the pedal. Fix the patch so it only touches image data.")
        sys.exit(1)

    print("\nPASS: every change is a safe app-area image edit. OK to flash.")
    sys.exit(0)


if __name__ == "__main__":
    main()
