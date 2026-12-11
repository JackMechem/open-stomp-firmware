"""The Rust safety check (flasher/, `osflash check --json`) against the Python one (tools/nuxdfu.py `gate`).

    python3 -I tests/test_flash_parity.py SOLO.bin

(v68: SOLO.bin is the one file for every model; the old one-model layouts are made from it and must be refused.)

Every case runs through both, against several pedals' backups: they must predict the same flash (CRC-32 of all
16 MB) and reach the same verdict. Allowed differences, by design: a restore of a pedal's own backup passes only in
Rust (Python has no such kind), and a file that is neither an Open Stomp update nor the official file passes only in
Python (the old selector layouts, and an altered official file that still keeps the invariants; Rust accepts the
official file only byte for byte). Needs the private files (official update, backups): skipped
without them.
"""
import json
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import nuxdfu as nd  # noqa: E402
import mkupdate as mk  # noqa: E402

OSFLASH = ROOT / "flasher" / "target" / "release" / "osflash"
BACKUPS = {"Lite": ROOT / "logs" / "current-flash.bin", "Lite (first backup)": nd.BACKUP,
           "Dual Stomp": ROOT / "backup" / "dualstomp" / "dump1.bin", "Tiny Stomp": ROOT / "backup" / "tinystomp" / "dump1.bin"}
if not nd.STOCK.exists() or not all(p.exists() for p in BACKUPS.values()) or len(sys.argv) < 2:
    print("SKIP: needs the official file, the backups and a solo file")
    sys.exit(0)
subprocess.run(["cargo", "build", "--release", "-q"], cwd=ROOT / "flasher", check=True)

_tmp = tempfile.TemporaryDirectory(prefix="parity-")      # (copies of the private backups: removed at exit)
tmp = Path(_tmp.name)
backups = {k: v.read_bytes() for k, v in BACKUPS.items()}
lit = struct.pack("<I", nd.APP_BASE)
tiny_like = bytearray(backups["Lite (first backup)"])        # (test_gate's synthetic Tiny Stomp and unknown unit)
at = [o for o in range(0x2000, 0x10000, 4) if tiny_like[o:o + 4] == lit][0]
tiny_like[at:at + 4] = struct.pack("<I", 0x60080000)
unknown = bytearray(tiny_like); unknown[0xFFFC:0x10000] = lit
backups["synthetic Tiny"] = bytes(tiny_like)
backups["unknown unit"] = bytes(unknown)
after_tiny = nd.gate(nd.DfuFile.load(sys.argv[1]), backups["Tiny Stomp"], nd.DfuFile.load(nd.STOCK)).predicted
backups["Tiny Stomp on Open Stomp"] = bytes(after_tiny)    # (the same build again, and its own restore)
for k, b in backups.items():
    (tmp / f"backup-{k}.bin").write_bytes(b)

stock = nd.DfuFile.load(nd.STOCK)
files = {"official": nd.STOCK, "solo": Path(sys.argv[1])}
_win = b"".join(r.data for r in nd.DfuFile.load(sys.argv[1]).records[1:])   # the old one-model layouts (build <= 67)
for k, img in (("old dual layout", _win[:0x40000] + _win[0x80000:0xC0000]),
               ("old tiny layout", _win[0x80000:0xC0000] + _win[:0x40000])):
    (tmp / f"{k}.bin").write_bytes(mk.build_file(img, mk.notes_text(None, k)))
    files[k] = tmp / f"{k}.bin"
for k in ("Lite", "Dual Stomp", "Tiny Stomp", "Tiny Stomp on Open Stomp"):   # restores, made by the Rust tool
    out = tmp / f"restore-{k}.bin"
    subprocess.run([str(OSFLASH), "restore-file", "--backup", str(tmp / f"backup-{k}.bin"), "-o", str(out)], check=True,
                   stdout=subprocess.DEVNULL)
    files[f"restore {k}"] = out
legacy = sorted((ROOT / "builds").glob("os3-install-*.bin"))
if legacy:
    files["legacy install"] = legacy[0]


def mutate(base: Path, name: str, fn) -> Path | None:
    f = nd.DfuFile.load(base)
    b = bytearray(f.buf)
    BI = f.sections["BINA"][0]
    rec = lambda k: BI + k * nd.REC
    img = lambda io: BI + (io // nd.DATA + 1) * nd.REC + nd.HDR + io % nd.DATA
    try:
        fn(b, rec, img, f)
    except IndexError:
        return None
    p = tmp / f"{base.stem}-{name.replace(' ', '_').replace('/', '_')}.bin"
    p.write_bytes(b)
    return p


def flip(b, at):
    b[at] ^= 1


MUTATIONS = {
    "staged loader byte": lambda b, rec, img, f: flip(b, img(0x140100)) if len(f.records) > 0x140100 // nd.DATA + 1 else (_ for _ in ()).throw(IndexError),
    "type-2 record": lambda b, rec, img, f: b.__setitem__(slice(rec(5) + 2, rec(5) + 4), struct.pack(">H", 2)),
    "wrong model": lambda b, rec, img, f: b.__setitem__(rec(0) + nd.HDR, b[rec(0) + nd.HDR] ^ 0xFF),
    "info version": lambda b, rec, img, f: b.__setitem__(rec(0) + nd.HDR + 8, 0),
    "block skipped": lambda b, rec, img, f: b.__setitem__(rec(10) + 0xF, 0x55),
    "reset vector": lambda b, rec, img, f: b.__setitem__(slice(img(4), img(4) + 4), struct.pack("<I", 0x60040001)),
    "stack pointer": lambda b, rec, img, f: b.__setitem__(slice(img(0), img(0) + 4), struct.pack("<I", 0x81000000)),
    "usb id": lambda b, rec, img, f: b.__setitem__(0x10, 0x28),
    "format": lambda b, rec, img, f: b.__setitem__(7, 1),
    "app byte": lambda b, rec, img, f: flip(b, img(0x200)),
    "app byte (second slot only)": lambda b, rec, img, f: flip(b, img(0x40200)),
    "app byte (both slots)": lambda b, rec, img, f: (flip(b, img(0x200)), flip(b, img(0x40200))),
    "resource byte": lambda b, rec, img, f: flip(b, img(0x80100)),
    "resources for another app": lambda b, rec, img, f: flip(b, img(0x8000C)),
    "header progress byte": lambda b, rec, img, f: b.__setitem__(rec(7), 0xFF),
    "header reserved byte": lambda b, rec, img, f: b.__setitem__(rec(7) + 0x14, 1),
    "last record dropped": lambda b, rec, img, f: b.__setitem__(slice(rec(len(f.records) - 1) + 0xC, rec(len(f.records) - 1) + 0x10), b"\0\0\0\0"),
}
for base in ("official", "solo"):
    for name, fn in MUTATIONS.items():
        p = mutate(files[base], name, fn)
        if p:
            files[f"{base}: {name}"] = p


def python_verdict(fp: Path, backup: bytes):
    try:
        g = nd.gate(nd.DfuFile.load(fp), backup, stock)
    except Exception as e:                                  # (a file it can't even read)
        return False, None, f"error {e!r}"
    return g.ok, zlib.crc32(g.predicted) & 0xFFFFFFFF, (g.failures or [""])[0]


def rust_verdict(fp: Path, bk: str):
    r = subprocess.run([str(OSFLASH), "check", str(fp), "--backup", str(tmp / f"backup-{bk}.bin"), "--json"],
                       capture_output=True, text=True)
    j = json.loads(r.stdout)
    return j["ok"], j["predicted_crc32"], j["kind"], (j["failures"] or [""])[0]


bad = 0
n = 0
for fname, fp in files.items():
    for bk, backup in backups.items():
        if ":" in fname and bk not in ("Lite", "Tiny Stomp", "synthetic Tiny"):
            continue                                       # (mutations: against one unit of each layout)
        n += 1
        pok, pcrc, pwhy = python_verdict(fp, backup)
        rok, rcrc, kind, rwhy = rust_verdict(fp, bk)
        same_pred = pcrc is None or rcrc is None or pcrc == rcrc
        allowed = (rok and not pok and fname.startswith("restore")) or \
                  (pok and not rok and (fname == "legacy install" or fname.startswith("official: ")
                                        or (fname.startswith("restore") and bk != fname[8:])))
        good = same_pred and (pok == rok or allowed)
        if not good:
            bad += 1
        if True:                                           # (one line per case: tests/run_all.sh counts them)
            print(f"{'PASS' if good else 'FAIL'}  {fname:34} on {bk:20} python {'ok' if pok else 'refuses'}, rust "
                  f"{'ok ' + kind if rok else 'refuses'}{'' if same_pred else '  PREDICTIONS DIFFER'}  {rwhy[:70]}")
print(f"{n - bad} of {n} cases agree (predictions identical; verdicts the same or differing only by design)")
sys.exit(1 if bad else 0)
