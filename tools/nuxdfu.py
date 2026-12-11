"""SORAN / NUX "NUX DFU" update files and the pedal's update loader (m_dfu), modelled offline.

Everything here comes from static analysis of the V1.1.1 firmware (see analysis/boot/README.md and
analysis/firmware_report.md):

* The container holds a BINA section of 0x21C-byte records: 0x1C header + 0x200 data.
  Header: [0] progress %, [2:4] type (BE u16: 1 info, 2 config, 4 image), [0xC:0x10] block (BE u32;
  0 first, 0xFFFFFFFF last).
* The host sends each record as 9 HID output reports of 64 bytes: 01, seq(0..8), 00, 00, then 60
  data bytes. m_dfu has no report IDs; report 8 completes the record and triggers processing.
* m_dfu writes type-4 data from 0x60040000 up, erasing each 64 KB block as it reaches it. The last
  record also erases the 4 KB sector at 0x6003E000 and programs one 256-byte page there from its
  RAM at 0x2000008C: the 9-byte version, then m_dfu's own runtime data (USB descriptors). Its
  program routine works in whole pages, so "write 9 bytes" really writes 0x100 (confirmed by
  read-back 2026-12-06). Bytes 9..0xFF of that page can't be predicted and are masked
  (VERSION_UNMODELLED).

`MdfuSim` replays the exact reports a flasher would send against a copy of the pedal's flash and
returns the flash as it would look afterwards. `gate()` runs every brick check against that
prediction.
"""
from __future__ import annotations

import hashlib
import struct
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STOCK = ROOT / "stock" / "JME-EN_V1.1.1_modified.bin"
BACKUP = ROOT / "backup" / "JME-02_flash_full_16MB.bin"

VID, PID = 0x9527, 0xC157
REC, HDR, DATA = 0x21C, 0x1C, 0x200
CHUNK, NREP, REPORT = 60, 9, 64
T_INFO, T_CONFIG, T_IMAGE = 1, 2, 4
LAST_BLOCK = 0xFFFFFFFF
MODEL = b"AE-100X"

# The container our files are written in, from constants: identifiers only, nothing copied from SORAN's file.
# The values are those of the official V1.1.1 file (mkupdate.py selftest rebuilds it byte for byte from them plus
# its own TEXT, which proves they are exact). Only the info record reaches the pedal: m_dfu reads the model and the
# version from it (the version is what it writes at 0x6003E000). Bytes 25..26 are in the official record, meaning
# unknown, unread by m_dfu as modelled; kept as they are so the record is the one the pedal has always been sent.
HEADER_LEN = 0x3BC
FILE_NAME, FILE_BRAND, FILE_VERSION = b"JME STOMPBOX DFU", b"SORAN", b"V1.1.0.x"
FILE_HDR_0C = 2                # header word at 0xC, meaning unknown
INFO_VERSION = b"V1.1.0.x"
INFO_EXTRA = {25: 0x16, 26: 0x1F}
EXTR_LEN = 0x100               # an all-zero section

FLASH_BASE, FLASH_SIZE = 0x60000000, 0x1000000
APP_BASE = 0x60040000          # type-4 data lands here; the boot program copies it to ITCM 0x0
APP_COPY = 0x3F000             # bytes the boot program copies (and the most an app can be)
LOADER = 0x60020000            # installed m_dfu
STAGING = 0x60180000           # staged m_dfu inside the update (image 0x140000)
LOADER_LEN = 0xFB58
CONFIG = 0x60010000            # per-unit config, only type-2 records write it
VERSION = 0x6003E000           # m_dfu writes the version page here at the end
VERSION_UNMODELLED = (VERSION + 9, VERSION + 0x100)  # rest of that page: m_dfu RAM contents
PROTECTED = (FLASH_BASE, APP_BASE)
DTCM = (0x20000000, 0x20040000)

# Named flash regions for diff reports (from analysis/firmware_report.md).
REGIONS = [
    (0x60000000, 0x60010000, "boot program (FCFB/IVT/first stage)"),
    (0x60010000, 0x60020000, "unit config (BOOT JME)"),
    (0x60020000, 0x6003E000, "installed update loader (m_dfu)"),
    (0x6003E000, 0x60040000, "version sector"),
    (0x60040000, 0x60080000, "app 'master' slot (boots on the Dual Stomp / Lite)"),
    (0x60080000, 0x600AF162, "app 'jme3' slot (boots on the Tiny Stomp)"),
    (0x600AF162, 0x600C0000, "DSP/data tables"),
    (0x600C0000, 0x60100000, "DSP/data tables (Open Stomp: its fonts)"),
    (0x60100000, 0x60140000, "DSP/data tables"),
    (0x60140000, 0x60180000, "factory presets"),
    (0x60180000, 0x60190000, "staged m_dfu copy"),
    (0x60190000, 0x60E40000, "tables / built-in data"),
    (0x60E40000, 0x60EC0000, "user IR slots"),
    (0x60EC0000, 0x60EE0000, "user AMP (NAM) slots"),
    (0x60EE0000, 0x61000000, "unused tail"),
]


def region_name(addr: int) -> str:
    for a, b, name in REGIONS:
        if a <= addr < b:
            return name
    return "?"


@dataclass
class Record:
    index: int
    progress: int
    type: int
    block: int
    header: bytes
    data: bytes

    @property
    def raw(self) -> bytes:
        return self.header + self.data


@dataclass
class DfuFile:
    path: Path
    buf: bytes
    sections: dict = field(default_factory=dict)
    records: list = field(default_factory=list)

    @classmethod
    def load(cls, path) -> "DfuFile":
        path = Path(path)
        f = cls(path, path.read_bytes())
        f._parse()
        return f

    def _parse(self):
        b = self.buf
        if b[:7] != b"NUX DFU":
            raise ValueError("not a NUX DFU file (bad magic)")
        for i in range(3):
            name, size, off = struct.unpack_from("<4sII", b, 0x224 + i * 12)
            self.sections[name.decode("latin-1")] = (off, size)
        if "BINA" not in self.sections:
            raise ValueError("no BINA section")
        off, size = self.sections["BINA"]
        if off + size > len(b):
            raise ValueError("BINA section runs past end of file")
        for k in range(size // REC):
            r = b[off + k * REC: off + (k + 1) * REC]
            self.records.append(Record(
                index=k, progress=r[0], type=(r[2] << 8) | r[3],
                block=struct.unpack_from(">I", r, 0xC)[0], header=r[:HDR], data=r[HDR:]))

    @property
    def sha256(self) -> str:
        return hashlib.sha256(self.buf).hexdigest()

    @property
    def bina(self) -> bytes:
        off, size = self.sections["BINA"]
        return self.buf[off:off + size]

    def header_fields(self) -> dict:
        b = self.buf
        vid, pid = struct.unpack_from("<HH", b, 0x10)
        cstr = lambda o, n: b[o:o + n].split(b"\0")[0].decode("latin-1")
        return {
            "format": b[7], "file_size": struct.unpack_from("<I", b, 8)[0], "vid": vid, "pid": pid,
            "name": cstr(0x14, 0x100), "brand": cstr(0x114, 0x100), "version": cstr(0x214, 0x10),
        }

    def info(self) -> dict:
        r = self.records[0]
        inv = bytes(~x & 0xFF for x in r.data[:0x20])
        clean = lambda x: x.replace(b"\xff", b"\0").split(b"\0")[0]
        # m_dfu compares only len("AE-100X") bytes; the padding after it inverts to 0xFF.
        return {"model": inv[:len(MODEL)], "model_field": clean(inv[:8]),
                "version": clean(inv[8:20])}


def info_record() -> bytes:
    """The type-1 record every file starts with (stored inverted: m_dfu reads ~byte)."""
    plain = bytearray(b"\xff" * DATA)
    plain[:len(MODEL)] = MODEL
    plain[8:8 + len(INFO_VERSION)] = INFO_VERSION
    for i, v in INFO_EXTRA.items():
        plain[i] = v
    hdr = bytearray(HDR)
    hdr[0] = 1                                  # progress
    hdr[2:4] = struct.pack(">H", T_INFO)
    return bytes(hdr) + bytes(~x & 0xFF for x in plain)


def container(bina: bytes, text: bytes, extr: bytes = bytes(EXTR_LEN)) -> bytes:
    """A whole "NUX DFU" file around the BINA records. Sections in file order BINA, TEXT, EXTR; table order
    TEXT, BINA, EXTR (as the official file has them). TEXT is the release-notes text an updater app shows."""
    hdr = bytearray(HEADER_LEN)
    hdr[:8] = b"NUX DFU\x02"
    toff = HEADER_LEN + len(bina)
    eoff = toff + len(text)
    total = eoff + len(extr)
    struct.pack_into("<III", hdr, 8, total, FILE_HDR_0C, VID | PID << 16)
    hdr[0x14:0x14 + len(FILE_NAME)] = FILE_NAME
    hdr[0x114:0x114 + len(FILE_BRAND)] = FILE_BRAND
    hdr[0x214:0x214 + len(FILE_VERSION)] = FILE_VERSION
    for i, (name, size, off) in enumerate(((b"TEXT", len(text), toff), (b"BINA", len(bina), HEADER_LEN),
                                           (b"EXTR", len(extr), eoff))):
        struct.pack_into("<4sII", hdr, 0x224 + i * 12, name, size, off)
    out = bytes(hdr) + bina + text + extr
    assert len(out) == total
    return out


def reports(record: bytes):
    """The 9 HID output reports (64 bytes each, no report ID) that carry one 540-byte record."""
    assert len(record) == REC
    for seq in range(NREP):
        yield bytes([0x01, seq, 0, 0]) + record[seq * CHUNK:(seq + 1) * CHUNK]


class MdfuSim:
    """Behavioural model of m_dfu's receive path (FUN_0000ca50 / cad2 / cc3a)."""

    def __init__(self, flash: bytes):
        assert len(flash) == FLASH_SIZE
        self.flash = bytearray(flash)
        self.rec = bytearray(REC)
        self.have_info = False
        self.offset = 0
        self.status = 0
        self.version = b""
        self.log: list[str] = []
        self.erased: list[tuple[int, int]] = []
        self.unerased_writes = 0

    def _erase(self, addr: int, size: int):
        a = addr - FLASH_BASE
        self.flash[a:a + size] = b"\xff" * size
        self.erased.append((addr, size))

    def _program(self, addr: int, data: bytes):
        a = addr - FLASH_BASE
        cur = self.flash[a:a + len(data)]
        if cur != b"\xff" * len(data):
            self.unerased_writes += 1
            data = bytes(x & y for x, y in zip(cur, data))  # NOR program can only clear bits
        self.flash[a:a + len(data)] = data

    def feed(self, report: bytes):
        if report[0] == 0x01:
            seq = report[1]
            self.rec[seq * CHUNK:(seq + 1) * CHUNK] = report[4:4 + CHUNK]
            if seq == 8:
                self._record(bytes(self.rec))

    def _record(self, r: bytes):
        rtype = (r[2] << 8) | r[3]
        block = struct.unpack_from(">I", r, 0xC)[0]
        payload = r[HDR:]
        if rtype == T_INFO:
            model = bytes(~x & 0xFF for x in payload[:len(MODEL)])
            if model != MODEL:
                self.status = 2
                self.log.append(f"info record rejected: model {model!r}")
                return
            self.version = bytes(~x & 0xFF for x in payload[8:20])
            self.have_info = True
            return
        if not (2 <= rtype <= 4 and self.have_info):
            self.log.append(f"record type {rtype} ignored (info seen: {self.have_info})")
            return
        if rtype == T_CONFIG:
            # Modelled so a bad file shows up in the prediction; gate() refuses these anyway.
            if block == 0:
                self._erase(CONFIG, 0x1000)
                self.offset = 0
            elif self.offset & 0xFFF == 0:
                self._erase(CONFIG + self.offset, 0x1000)
            self._program(CONFIG + self.offset, payload)
            if block != LAST_BLOCK:
                self.offset += DATA
            return
        if rtype == T_IMAGE:
            if block == 0:
                self._erase(APP_BASE, 0x10000)
                self.offset = 0
            elif self.offset & 0xFFFF == 0:
                self._erase(APP_BASE + self.offset, 0x10000)
            self._program(APP_BASE + self.offset, payload)
            self.offset += DATA
            if block == LAST_BLOCK:
                self._erase(VERSION, 0x1000)
                self._program(VERSION, self.version[:9].ljust(9, b"\0"))
                self.status = 2


def simulate(f: DfuFile, flash: bytes) -> MdfuSim:
    sim = MdfuSim(flash)
    for r in f.records:
        for rep in reports(r.raw):
            sim.feed(rep)
    return sim


def diff_regions(before: bytes, after: bytes):
    """[(start_addr, end_addr, region_name)] of changed ranges, merged per 4 KB and per region."""
    out = []
    for a, b, name in REGIONS:
        lo, hi = a - FLASH_BASE, b - FLASH_BASE
        if before[lo:hi] == after[lo:hi]:
            continue
        first = last = None
        for s in range(lo, hi, 0x1000):
            if before[s:s + 0x1000] != after[s:s + 0x1000]:
                first = s if first is None else first
                last = s + 0x1000
        out.append((FLASH_BASE + first, FLASH_BASE + last, name))
    return out


@dataclass
class GateResult:
    ok: bool
    failures: list
    notes: list
    predicted: bytes
    sim: MdfuSim


def gate(f: DfuFile, backup: bytes, stock: DfuFile | None = None) -> GateResult:
    """Every check that stands between a file and the pedal. ok=False means do not flash."""
    fail, notes = [], []
    h = f.header_fields()
    if h["format"] != 2:
        fail.append(f"container format {h['format']} (the updater only streams format 2)")
    if (h["vid"], h["pid"]) != (VID, PID):
        fail.append(f"target USB id {h['vid']:04x}:{h['pid']:04x}, expected {VID:04x}:{PID:04x}")
    if h["file_size"] != len(f.buf):
        fail.append(f"header file size {h['file_size']} != actual {len(f.buf)}")
    off, size = f.sections["BINA"]
    if size % REC:
        fail.append(f"BINA size {size:#x} is not a whole number of 0x21C records")
    recs = f.records
    if not recs or recs[0].type != T_INFO:
        fail.append("record 0 is not the info record")
    elif f.info()["model"] != MODEL:
        fail.append(f"info record model {f.info()['model']!r} != {MODEL!r} (m_dfu would reject it)")
    if recs and recs[0].raw != info_record():
        fail.append("info record differs from the official one (it sets the version string m_dfu writes)")
    others = [r for r in recs[1:] if r.type != T_IMAGE]
    if others:
        fail.append(f"{len(others)} non-image record(s), first #{others[0].index} type {others[0].type}"
                    " (type 2 overwrites the unit config and can run into the update loader)")
    blocks = [r.block for r in recs[1:]]
    if blocks and (blocks[-1] != LAST_BLOCK or blocks[:-1] != list(range(len(blocks) - 1))):
        fail.append("image block indices are not 0,1,2,... ending in 0xFFFFFFFF")
    nb = len(blocks)                         # every image header exactly as mkupdate writes it (the official file's are)
    for k, r in enumerate(recs[1:]):
        last = k == nb - 1
        want = bytearray(HDR); want[0] = 100 if last else 1 + (k + 1) * 99 // nb; want[2:4] = T_IMAGE.to_bytes(2, "big")
        want[0xC:0x10] = (LAST_BLOCK if last else k).to_bytes(4, "big")
        if bytes(r.raw[:HDR]) != bytes(want):
            fail.append(f"image record #{r.index} has a header other than the standard one")
            break
    end = APP_BASE + len(blocks) * DATA
    if end > FLASH_BASE + FLASH_SIZE:
        fail.append(f"image runs past the end of flash ({end:#x})")

    boot = boot_source(backup)
    if boot is None:
        fail.append("this unit's boot program copies the app from neither 0x60040000 nor 0x60080000: unknown unit")
        boot = APP_BASE
    elif boot != APP_BASE:
        notes.append(f"this unit's boot program copies the app from {boot:#x} (Tiny Stomp layout)")

    sim = simulate(f, backup)
    p = bytes(sim.flash)
    if sim.status != 2 or sim.log:
        fail.append(f"simulated loader did not finish cleanly: status {sim.status}, {sim.log[:3]}")
    if sim.unerased_writes:
        fail.append(f"{sim.unerased_writes} simulated writes hit unerased flash")
    # Below the app, only the version sector may change (stock m_dfu behaviour).
    if p[:VERSION - FLASH_BASE] != backup[:VERSION - FLASH_BASE]:
        fail.append("predicted flash changes the boot program / unit config / update loader")
    vs = VERSION - FLASH_BASE
    if p[vs + 0x100:vs + 0x1000] != b"\xff" * 0xF00:
        fail.append("unexpected data in the version sector")
    inst = p[LOADER - FLASH_BASE:LOADER - FLASH_BASE + LOADER_LEN]
    stag = p[STAGING - FLASH_BASE:STAGING - FLASH_BASE + LOADER_LEN]
    if inst != stag:
        fail.append("BRICK TRAP: staged m_dfu copy != installed loader; stock firmware would copy it"
                    " over the update loader on the next boot")
    sp, reset = struct.unpack_from("<II", p, boot - FLASH_BASE)
    if not (DTCM[0] < sp <= DTCM[1] and sp % 8 == 0):
        fail.append(f"app initial SP {sp:#x} is not in DTCM")
    if not (reset & 1 and 0x40 <= (reset & ~1) < APP_COPY):
        fail.append(f"app reset vector {reset:#x} is not a Thumb address inside the copied 0x3F000 bytes")
    notes.append(f"app vectors: SP {sp:#010x}, reset {reset:#010x}")
    solo = any(struct.unpack_from("<I", p, a - FLASH_BASE + 28)[0] == 0x5746534F   # "OSFW" in either app slot
               for a in (APP_BASE, APP_BASE + SOLO_SLOT))
    if solo:
        s_fail, s_notes = check_solo(p, backup)
        fail += s_fail
        notes += s_notes
    elif boot != APP_BASE:
        # The Tiny Stomp layout: only the official image (stock jme3 at 0x60080000) or a solo file; the selector
        # layouts (install / dev) would put an app where this unit boots it, without the selector.
        a0, a1 = APP_BASE - FLASH_BASE, 0xC0000
        simg = b"".join(r.data for r in stock.records[1:]) if stock is not None else b""
        if stock is None or p[a0:a1] != simg[:a1 - a0]:
            fail.append(f"on a unit that boots {boot:#x} only the official file or an Open Stomp (solo) file may be flashed")
        else:
            notes.append("official firmware: the boot program copies stock's jme3 app")
    elif stock is not None:
        sel_fail, sel_notes = check_selector(p, stock)
        fail += sel_fail
        notes += sel_notes
    notes.append(f"version string m_dfu will write: {sim.version[:9].rstrip(bytes(1))!r}")
    # Which records rewrite the staged loader copy: if a stock-firmware flash dies inside this
    # window, the next power-on must be into update mode, never into the app.
    s0 = (STAGING - APP_BASE) // DATA + 1
    s1 = (STAGING + 0x10000 - APP_BASE) // DATA + 1
    if s0 < len(recs):
        notes.append(f"staged-loader window: records {s0}..{min(s1, len(recs))} of {len(recs)}"
                     f" ({100 * s0 / len(recs):.1f}%..{100 * min(s1, len(recs)) / len(recs):.1f}%)")
    else:
        notes.append("short update: never reaches the staged-loader copy")
    return GateResult(not fail, fail, notes, p, sim)


def _vectors_ok(img: bytes, length: int) -> bool:
    sp, rst = struct.unpack_from("<II", img, 0)
    return (DTCM[0] < sp <= DTCM[1] and sp % 8 == 0 and rst & 1 and 0x40 <= (rst & ~1) < length)


def stand_in(boot: int = APP_BASE, model: int = 2) -> bytes:
    """A flash that stands in for a pedal nobody backed up (as flasher/src/gate.rs `stand_in`): erased, but the boot
    program's copy-source literal naming `boot` (0x60040000 Dual Stomp / Lite, 0x60080000 Tiny Stomp) and a unit
    config naming the model ("BOOT JME=n": 1 full Dual Stomp, 2 Lite, 3 Tiny). For the tests when the maintainer's flash
    read-backs (backup/, logs/) aren't there: none of SORAN's code or the unit's identifiers is in it."""
    s = bytearray(b"\xff" * FLASH_SIZE)
    s[0x2000:0x2004] = boot.to_bytes(4, "little")
    s[0x10000:0x10000 + 10] = b"BOOT JME=%d" % model
    return bytes(s)


def need(path, what: str) -> Path:
    """A file a command can't do without (SORAN's official update, a pedal's backup: never in the repository): its
    path, or the command stops with what it is and how to give it."""
    p = Path(path)
    if not p.is_file():
        raise SystemExit(f"{p}: not found. {what}")
    return p


def have_vendor_files() -> bool:
    """SORAN's official update file and a pedal's backup (private: not in the public repository)."""
    return STOCK.exists() and BACKUP.exists()


def boot_source(backup: bytes) -> int | None:
    """Where this unit's boot program copies the app from, from the literals in its code (0x60002000..0x60010000): the
    Dual Stomp / Lite build holds 0x60040000 ("master"), the Tiny Stomp's 0x60080000 ("jme3",
    analysis/boot/README.md). None: neither, or both."""
    lits = {struct.unpack_from("<I", backup, o)[0] for o in range(0x2000, 0x10000, 4)}
    have = [a for a in (APP_BASE, APP_BASE + 0x40000) if a in lits]
    return have[0] if len(have) == 1 else None


def app_version(img: bytes) -> str | None:
    """The version an Open Stomp app carries in its vector table (firmware/include/rt.h, build 63 on): word 10 =
    MAJOR << 16 | MINOR << 8 | PATCH, word 13 = the build number. Older apps hold the fault handler in words 10..13
    (all equal): None."""
    w10, w11, _, w13 = struct.unpack_from("<4I", img, 40)
    if w10 == w11 == w13 or w10 >> 24:
        return None
    return f"{w10 >> 16}.{w10 >> 8 & 0xFF}.{w10 & 0xFF} build {w13}"


SOLO_SLOT = 0x40000                    # v68: the app in both slots (0x60040000 Dual / Lite, 0x60080000 Tiny)
SOLO_WINDOW = (APP_BASE, APP_BASE + 0xC0000)   # what a solo update owns: both slots, then the fonts at 0x600C0000


def check_solo(p: bytes, backup: bytes):
    """Custom firmware only (mkupdate solo, v68 layout: one file for every model): the Open Stomp app at 0x60040000,
    where the Dual Stomp / Lite boot program copies from, and the same 256 KB again at 0x60080000, where the Tiny
    Stomp's does. Its header (size, CRC) must hold within the 0x3F000-byte copy, the rest of the slot erased. At
    0x600C0000 its resource area (fonts): magic "OSRS", size, CRC, made for this very app (its CRC). Nothing outside
    0x60040000..0x60100000 may change apart from the version sector m_dfu always rewrites. Files from before build
    68 (one per model) are refused."""
    import zlib
    fail, notes = [], []
    lo, hi = SOLO_WINDOW[0] - FLASH_BASE, SOLO_WINDOW[1] - FLASH_BASE
    s2, r0 = lo + SOLO_SLOT, lo + 2 * SOLO_SLOT
    ra = FLASH_BASE + r0
    if p[lo:s2] != p[s2:r0]:
        fail.append("not the one-file-for-every-model layout: the two app slots differ (an Open Stomp file made "
                    "for one model, build 67 or older, or a damaged one): use build 68 or newer")
        return fail, notes
    size, crc = struct.unpack_from("<II", p, lo + 32)
    if not (0x100 <= size <= APP_COPY):
        fail.append(f"custom-only app size {size:#x} is not within the boot program's {APP_COPY:#x}-byte copy")
    else:
        img = bytearray(p[lo:lo + size])
        img[36:40] = bytes(4)
        if zlib.crc32(img) & 0xFFFFFFFF != crc or not _vectors_ok(bytes(img), size):
            fail.append("custom-only app CRC / vectors invalid")
        else:
            notes.append(f"custom only: the Open Stomp app ({size} bytes) at {APP_BASE:#x} and {APP_BASE + SOLO_SLOT:#x}"
                         " (every model's boot program copies one of them)")
            notes.append(f"Open Stomp version: {app_version(bytes(img)) or 'none recorded (before build 63)'}")
    if p[lo + APP_COPY:s2] != b"\xff" * (SOLO_SLOT - APP_COPY):
        fail.append(f"data in the app slot past the boot program's {APP_COPY:#x}-byte copy")
    magic, rsize, rcrc, rapp = struct.unpack_from("<4I", p, r0)
    ok_size = 16 <= rsize <= hi - r0
    body = bytearray(p[r0:r0 + rsize]) if ok_size else bytearray()
    if ok_size:
        body[8:12] = bytes(4)
    if magic != 0x5352534F or not ok_size or zlib.crc32(body) & 0xFFFFFFFF != rcrc:
        fail.append(f"no valid resource area (fonts) at {ra:#x}: header / CRC")
    elif rapp != crc:
        fail.append(f"the resource area at {ra:#x} was made for another app build (app CRC differs)")
    elif p[r0 + rsize:hi] != b"\xff" * (hi - r0 - rsize):
        fail.append(f"the resource area at {ra:#x} has data past its size")
    else:
        notes.append(f"resources (fonts): {rsize} bytes at {ra:#x}, made for this app, CRC holds")
    vs = VERSION - FLASH_BASE
    for x, y in ((0, vs), (vs + 0x1000, lo), (hi, len(backup))):
        if p[x:y] != backup[x:y]:
            first = next(i for i in range(x, y) if p[i] != backup[i])
            fail.append(f"custom-only update changes flash outside 0x60040000..0x60100000 (at {FLASH_BASE + first:#x})")
    if not fail:
        notes.append("invariant: nothing outside 0x60040000..0x60100000 changes (version sector aside)")
    return fail, notes


def check_selector(p: bytes, stock: "DfuFile"):
    """If the predicted flash boots the Open Stomp selector stub (v3), replay its decisions and
    check that every byte outside the stub, the redirected vector and the custom slot is exactly
    the official image (user IR/AMP slots and the version page excepted)."""
    import zlib
    fail, notes = [], []
    at = lambda a, n: p[a - FLASH_BASE:a - FLASH_BASE + n]
    simg = b"".join(r.data for r in stock.records[1:])
    vec1 = struct.unpack_from("<I", p, APP_BASE - FLASH_BASE + 4)[0]
    stub_flash = APP_BASE + 0x3E000
    magic, ver, entry, pad0, pad1, caddr, cmax = struct.unpack_from("<7I", at(stub_flash + 0x40, 28))
    if magic != 0x4C53534F:
        if any(0x4C53534F == struct.unpack_from("<I", p, o)[0] for o in range(APP_BASE - FLASH_BASE, APP_BASE - FLASH_BASE + 0x40000, 4)):
            fail.append("an older selector layout is present; only v3 is supported")
        return fail, notes
    notes.append(f"selector v{ver}: stub at {stub_flash:#x}, custom at {caddr:#x} (max {cmax:#x})")
    if ver != 3 or (pad0, pad1) != (0x3E000, 0x3F000):
        fail.append("unexpected selector version/config")
        return fail, notes
    stock_vec1 = struct.unpack_from("<I", simg, 4)[0]
    if entry != stock_vec1:
        fail.append(f"stub's stock entry {entry:#x} != stock reset vector {stock_vec1:#x}")
    if not (vec1 & 1 and 0x3E000 <= (vec1 & ~1) < 0x3F000):
        fail.append(f"redirected reset vector {vec1:#x} does not point into the stub")
    # Invariant: everything else is the official image.
    allowed = [(0x60040004, 0x60040008), (stub_flash, stub_flash + 0x1000), (caddr, caddr + cmax),
               (0x60E40000, 0x60E5E000), (0x60EC0000, 0x60EDE000)]
    end = APP_BASE + len(simg)
    bad = []
    for a in range(APP_BASE, end, 0x1000):
        n = min(0x1000, end - a)
        if p[a - FLASH_BASE:a - FLASH_BASE + n] == simg[a - APP_BASE:a - APP_BASE + n]:
            continue
        for i in range(n):
            x = a + i
            if p[x - FLASH_BASE] != simg[x - APP_BASE] and not any(lo <= x < hi for lo, hi in allowed):
                bad.append(x)
                break
        if len(bad) > 8:
            break
    if bad:
        fail.append("stock data changed outside the stub/custom slot at " + ", ".join(hex(b) for b in bad[:8]))
    else:
        notes.append("invariant: every byte outside the stub, vector and custom slot is official")
    if at(STAGING, LOADER_LEN) != at(LOADER, LOADER_LEN):
        fail.append("stub would refuse to boot stock: staged loader != installed")
    mapped = FLASH_BASE + struct.unpack_from("<I", p, 0x50)[0]
    for name, a, n in (("custom app", caddr, cmax), ("staged loader", STAGING, LOADER_LEN), ("loader", LOADER, LOADER_LEN)):
        if a + n > mapped:
            fail.append(f"stub reads {name} at {a:#x}..{a + n:#x}, beyond the {mapped - FLASH_BASE:#x}-byte boot flash window")
    if not (caddr + cmax <= 0x600AF162 + 0x1000 and caddr >= 0x60080000):
        fail.append("custom slot leaves the jme3 code area")
    hdr = at(caddr, 0x40)
    cmagic, csize, ccrc = struct.unpack_from("<3I", hdr, 7 * 4)
    if cmagic != 0x5746534F or not (0x100 <= csize <= cmax):
        fail.append("custom image header invalid (SYS would show error 2)")
    else:
        img = bytearray(at(caddr, csize))
        img[36:40] = bytes(4)
        if zlib.crc32(img) & 0xFFFFFFFF != ccrc or not _vectors_ok(bytes(img), csize):
            fail.append("custom image CRC / vectors invalid (SYS would show error 2)")
        else:
            notes.append(f"stub, SYS held: boots custom image ({csize} bytes)")
    notes.append("stub, no button: enters stock at its original reset vector, stock app in place")
    return fail, notes
