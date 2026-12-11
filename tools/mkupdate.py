#!/usr/bin/env python3
"""Build NUX DFU update files for the Open Stomp selector + custom firmware.

    mkupdate.py selftest
        rebuild the official file from its own image; must be byte-identical.
    mkupdate.py install STUB.bin APP.bin -o OUT.bin
        full update: the official image with the stock reset vector redirected to the selector stub
        (in the stock app's zero padding at 0x6007E000) and the custom app in the jme3 code slot
        (0x60080000); every other byte official.
    mkupdate.py dev STUB.bin APP.bin -o OUT.bin
        the same, but only 0x60040000..0x600B0000 (~1.5 s). Check it against the pedal's current
        flash (stompflash --backup).
    mkupdate.py solo APP.bin -o OUT.bin
        custom firmware only (v32 on): the app replaces the stock app at 0x60040000, where the boot program
        copies 0x3F000 bytes from (analysis/boot/README.md), so no selector and up to 0x3F000 bytes of app.
        v68 on: one file for every model, like SORAN's: the app at 0x60040000 (the Dual Stomp / Lite boot it) and
        the same bytes again at 0x60080000 (the Tiny Stomp boots it), the app's resources (fonts) at 0x600C0000,
        written as 0x60040000..0x60100000 (unused space 0xFF). Everything else stays as it is, including the update
        loader and its staged copy (0x60180000); flashing the official file brings stock back.

Every file carries the official info record (rebuilt from constants in nuxdfu.py) and only type-4 records, so
stompflash's gate applies as usual. solo files are built without SORAN's file and contain none of it (our app,
our resources, the container's identifiers and our own release notes), so they can be published; install / dev
files embed the stock image and must not be. Run `stompflash.py check` on the output before flashing.
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nuxdfu as nd  # noqa: E402

# Layout v3 (2026-12-06): the stock app stays where SORAN put it. Its reset vector is redirected to
# a stub placed in its zero padding (ITCM/image 0x3E000, flash 0x6007E000); the custom app replaces
# the never-run jme3 code (flash 0x60080000..0x600AF162). Every other byte is the official image.
STUB_OFF, STUB_END = 0x3E000, 0x3F000      # image offsets == ITCM addresses of the stub region
APP_ADDR = 0x60080000
APP_MAX = 0x2F000                          # jme3 code ends at 0x600AF162; data follows
DEV_END = 0x600B0000                       # dev updates rewrite 0x60040000..0x600B0000
SEL_MAGIC, APP_MAGIC = 0x4C53534F, 0x5746534F  # "OSSL", "OSFW"
CFG_OFF = 0x40
VEC_MAGIC, VEC_SIZE, VEC_CRC = 7, 8, 9
# What a v3 install may change relative to the official image (flash ranges), besides user slots.
ALLOWED_CHANGES = [(0x60040004, 0x60040008), (0x6007E000, 0x6007F000), (APP_ADDR, APP_ADDR + APP_MAX)]


def img_off(addr: int) -> int:
    return addr - nd.APP_BASE


def stock_image(stock: nd.DfuFile) -> bytes:
    return b"".join(r.data for r in stock.records[1:])


def build_file(image: bytes, text: bytes, extr: bytes = bytes(nd.EXTR_LEN)) -> bytes:
    """A complete update file: the info record, then `image` as type-4 records, in the container (nd.container).
    Built from constants only: no byte of SORAN's file is copied. `text` is the release notes an updater shows."""
    assert len(image) % nd.DATA == 0 and image
    n = len(image) // nd.DATA
    recs = [nd.info_record()]
    for k in range(n):
        last = k == n - 1
        hdr = bytearray(nd.HDR)
        hdr[0] = 100 if last else 1 + (k + 1) * 99 // n
        hdr[2:4] = struct.pack(">H", nd.T_IMAGE)
        hdr[0xC:0x10] = struct.pack(">I", nd.LAST_BLOCK if last else k)
        recs.append(bytes(hdr) + image[k * nd.DATA:(k + 1) * nd.DATA])
    return nd.container(b"".join(recs), text, extr)


def notes_text(notes: str | None, what: str) -> bytes:
    """Our TEXT section, in the official layout ([en]...[/en], CRLF line ends)."""
    body = notes if notes is not None else (
        f"Open Stomp custom firmware ({what}).\n\nNot made or supported by SORAN. To go back to the stock firmware, "
        "flash SORAN's official update for your pedal.")
    return ("[en]" + body.replace("\r\n", "\n").replace("\n", "\r\n") + "[/en]\r\n\r\n").encode("utf-8")


def crc32_skip(data: bytes, skip: int | None) -> int:
    if skip is not None:
        data = data[:skip] + b"\0\0\0\0" + data[skip + 4:]
    return zlib.crc32(data) & 0xFFFFFFFF


def prep_selector(sel: bytes, stock_entry: int, stub_entry: int) -> bytes:
    if len(sel) > STUB_END - STUB_OFF:
        sys.exit(f"selector stub is {len(sel):#x} bytes, max {STUB_END - STUB_OFF:#x}")
    sel = bytearray(sel)
    magic, ver, _entry, pad0, pad1, caddr, cmax = struct.unpack_from("<7I", sel, CFG_OFF)
    if magic != SEL_MAGIC or ver != 3:
        sys.exit("selector v3 config block not found at +0x40")
    if (pad0, pad1, caddr, cmax) != (STUB_OFF, STUB_END, APP_ADDR, APP_MAX):
        sys.exit("selector config disagrees with mkupdate's layout")
    struct.pack_into("<I", sel, CFG_OFF + 8, stock_entry)
    if struct.unpack_from("<I", sel, 4)[0] != stub_entry:
        sys.exit("selector reset vector unexpected")
    return bytes(sel)


def prep_app(app: bytes) -> bytes:
    app = bytearray(app)
    app += b"\0" * (-len(app) % 4)
    if len(app) > APP_MAX:
        sys.exit(f"app is {len(app):#x} bytes, max {APP_MAX:#x}")
    if struct.unpack_from("<I", app, VEC_MAGIC * 4)[0] != APP_MAGIC:
        sys.exit("app has no OSFW magic in vector word 7")
    struct.pack_into("<I", app, VEC_SIZE * 4, len(app))
    struct.pack_into("<I", app, VEC_CRC * 4, crc32_skip(bytes(app), VEC_CRC * 4))
    return bytes(app)


def place(image: bytearray, addr: int, data: bytes):
    o = img_off(addr)
    image[o:o + len(data)] = data


NEED_STOCK = "This command needs SORAN's official update file (not in the repository): give it with --stock FILE."


def cmd_selftest(args):
    stock = nd.DfuFile.load(nd.need(args.stock, NEED_STOCK))
    toff, tsize = stock.sections["TEXT"]
    eoff, esize = stock.sections["EXTR"]
    rebuilt = build_file(stock_image(stock), stock.buf[toff:toff + tsize], stock.buf[eoff:eoff + esize])
    ok = rebuilt == stock.buf
    print("selftest:", "PASS (byte-identical to the official file)" if ok else "FAIL")
    sys.exit(0 if ok else 1)


def cmd_build(args, full: bool):
    stock = nd.DfuFile.load(nd.need(args.stock, NEED_STOCK))
    simg = stock_image(stock)
    if simg[STUB_OFF:STUB_END] != bytes(STUB_END - STUB_OFF):
        sys.exit("stock image has no zero padding at the stub location")
    stock_entry = struct.unpack_from("<I", simg, 4)[0]
    raw = Path(args.selector).read_bytes()
    stub_entry = struct.unpack_from("<I", raw, 4)[0]
    sel = prep_selector(raw, stock_entry, stub_entry)
    app = prep_app(Path(args.app).read_bytes())
    image = bytearray(simg if full else simg[:img_off(DEV_END)])
    struct.pack_into("<I", image, 4, stub_entry)                 # redirect the stock reset vector
    image[STUB_OFF:STUB_OFF + len(sel)] = sel
    a = img_off(APP_ADDR)
    image[a:a + APP_MAX] = b"\xff" * APP_MAX                     # jme3 code -> custom app slot
    image[a:a + len(app)] = app
    image += b"\xff" * (-len(image) % nd.DATA)
    out = build_file(bytes(image), notes_text(None, "selector " + ("install" if full else "dev")))
    Path(args.o).write_bytes(out)
    print(f"wrote {args.o}: {len(out)} bytes, {len(image) // nd.DATA} image records "
          f"({'install' if full else 'dev'}); stub {len(sel)} B, app {len(app)} B")


SOLO_MAX = 0x3F000                         # what the boot program copies
SLOT = 0x40000                             # v68: the app in both slots: 0x60040000 (Dual / Lite), 0x60080000 (Tiny)
RES_ADDR, RES_MAX = 0x600C0000, 0x40000    # v48: the app's resources (fonts), read in place; v68: after both slots
SOLO_END = RES_ADDR + RES_MAX              # solo updates rewrite 0x60040000..0x60100000
RES_MAGIC = 0x5352534F                     # "OSRS" (firmware/drivers/lcd_text.c res_hdr)


def cmd_solo(args):
    """Needs no official file: the output holds our app and resources and the container's identifiers only."""
    app = bytearray(Path(args.app).read_bytes())
    app += b"\0" * (-len(app) % 4)
    if len(app) > SOLO_MAX:
        sys.exit(f"app is {len(app):#x} bytes, max {SOLO_MAX:#x} (the boot program's copy)")
    if struct.unpack_from("<I", app, VEC_MAGIC * 4)[0] != APP_MAGIC:
        sys.exit("app has no OSFW magic in vector word 7")
    struct.pack_into("<I", app, VEC_SIZE * 4, len(app))
    struct.pack_into("<I", app, VEC_CRC * 4, crc32_skip(bytes(app), VEC_CRC * 4))
    res_path = Path(args.res) if args.res else Path(args.app).with_name(Path(args.app).stem + "-res.bin")
    if not res_path.exists():
        sys.exit(f"{res_path}: the app's resource area (fonts) is needed (firmware/Makefile makes APP-res.bin)")
    res = bytearray(res_path.read_bytes())
    res += b"\0" * (-len(res) % 4)        # the fonts at 0x600C0000, their header filled in
    if len(res) > RES_MAX or struct.unpack_from("<I", res, 0)[0] != RES_MAGIC:
        sys.exit(f"{res_path}: not a resource area (magic / size)")
    struct.pack_into("<III", res, 4, len(res), 0, struct.unpack_from("<I", app, VEC_CRC * 4)[0])
    struct.pack_into("<I", res, 8, crc32_skip(bytes(res), 8))
    image = bytearray(b"\xff" * img_off(SOLO_END))
    for at in (nd.APP_BASE, nd.APP_BASE + SLOT):     # where each model's boot program copies from
        image[img_off(at):img_off(at) + len(app)] = app
    image[img_off(RES_ADDR):img_off(RES_ADDR) + len(res)] = res
    ver = nd.app_version(bytes(app))
    if ver is None:
        sys.exit("the app carries no version (vector words 10 / 13): build it with firmware/version.mk")
    notes = Path(args.notes).read_text(encoding="utf-8") if args.notes else None
    out = build_file(bytes(image), notes_text(notes, f"{ver}, every model"))
    Path(args.o).write_bytes(out)
    print(f"wrote {args.o}: {len(out)} bytes, {len(image) // nd.DATA} image records "
          f"(solo, every model: the app at 0x60040000 and 0x60080000, resources at 0x600C0000); "
          f"app {len(app)} B of {SOLO_MAX} B; resources {len(res)} B of {RES_MAX} B")
    print(f"Open Stomp {ver}; release name: open-stomp-{ver.split()[0]}.bin")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--stock", default=str(nd.STOCK))
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("selftest").set_defaults(fn=cmd_selftest)
    for name, full in (("install", True), ("dev", False)):
        p = sub.add_parser(name)
        p.add_argument("selector"); p.add_argument("app"); p.add_argument("-o", required=True)
        p.set_defaults(fn=lambda a, full=full: cmd_build(a, full))
    p = sub.add_parser("solo")
    p.add_argument("app"); p.add_argument("-o", required=True)
    p.add_argument("--res", help="the resource area (default: APP-res.bin beside the app, if there)")
    p.add_argument("--notes", help="release notes for the file's TEXT section (UTF-8 text; default: a short notice)")
    p.set_defaults(fn=cmd_solo)
    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
