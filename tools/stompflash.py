#!/usr/bin/env python3
"""Linux flasher for SORAN Dual Stomp / Dual Stomp Lite / Tiny Stomp update files.

Speaks the same USB-HID protocol as SORAN's macOS/Windows Device Firmware Updater, through the
kernel's hidraw driver (no libraries needed).

    stompflash.py check FILE      offline: every safety check + what would change on the pedal
    stompflash.py info            talk to a pedal in update mode (read-only version query)
    stompflash.py flash FILE      check, then flash (asks you to type FLASH)

Update mode: hold BOTH footswitches while powering the pedal on. The boot program decides this
before any app runs, so update mode always works as long as flash below 0x60040000 is intact.

Safety: `flash` refuses any file that fails `check`. The prediction is made against
backup/JME-02_flash_full_16MB.bin (pass --backup for a different unit's backup).
"""
from __future__ import annotations

import argparse
import errno
import os
import select
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nuxdfu as nd  # noqa: E402

HID_ID = f"0003:{nd.VID:08X}:{nd.PID:08X}"

RECOVERY = """
If the update did not finish:
  * Do NOT just turn the pedal on. Power it on with BOTH footswitches held, so it starts in update
    mode instead of the half-written app, then run the flash again (stock file to go back to stock).
  * Update mode lives below 0x60040000, which an update never writes, so this always works."""


def find_dfu() -> list[Path]:
    out = []
    for d in sorted(Path("/sys/class/hidraw").glob("hidraw*")):
        try:
            ue = (d / "device" / "uevent").read_text()
        except OSError:
            continue
        if f"HID_ID={HID_ID}" in ue.upper():
            out.append(Path("/dev") / d.name)
    return out


def open_dfu() -> int:
    devs = find_dfu()
    if not devs:
        sys.exit("No pedal in update mode (USB 9527:c157). Power it on with both footswitches held.")
    if len(devs) > 1:
        sys.exit(f"More than one update-mode device: {', '.join(map(str, devs))}. Connect just one.")
    try:
        return os.open(devs[0], os.O_RDWR)
    except PermissionError:
        sys.exit(f"No permission for {devs[0]}. On NixOS add to configuration.nix:\n"
                 '  services.udev.extraRules = \'\'\n'
                 '    SUBSYSTEM=="hidraw", ATTRS{idVendor}=="9527", ATTRS{idProduct}=="c157", '
                 'TAG+="uaccess"\n  \'\';\n'
                 "or run this one command with sudo.")


def write_report(fd: int, rep: bytes):
    assert len(rep) == nd.REPORT
    n = os.write(fd, b"\x00" + rep)  # report ID 0 = "no report IDs"; the kernel strips it
    if n != nd.REPORT + 1:
        raise OSError(errno.EIO, f"short write ({n} bytes)")


def drain(fd: int):
    while select.select([fd], [], [], 0.05)[0]:
        os.read(fd, 64)


def query(fd: int) -> bytes | None:
    drain(fd)
    write_report(fd, b"V" + bytes(63))
    if select.select([fd], [], [], 0.5)[0]:
        return os.read(fd, 64)
    return None


def load_inputs(args):
    f = nd.DfuFile.load(args.file)
    backup = nd.need(args.backup, "Give this pedal's full 16 MB flash backup with --backup FILE.").read_bytes()
    stock = nd.DfuFile.load(args.stock) if Path(args.stock).exists() else None
    return f, backup, stock


def report_check(f, backup, stock) -> nd.GateResult:
    h = f.header_fields()
    print(f"file:    {f.path}")
    print(f"sha256:  {f.sha256}")
    print(f"header:  {h['name']} / {h['brand']} / {h['version']}, USB {h['vid']:04x}:{h['pid']:04x}")
    info = f.info()
    print(f"info:    model {info['model'].decode(errors='replace')}, version "
          f"{info['version'].decode(errors='replace')}")
    print(f"records: {len(f.records)} ({len(f.records) * nd.NREP} HID reports)")
    if stock is not None:
        print("vs stock: " + ("IDENTICAL (this is the official V1.1.1 update)" if f.buf == stock.buf
                              else "modified"))
    g = nd.gate(f, backup, stock)
    for n in g.notes:
        print(f"note:    {n}")
    print("\nPredicted changes to the pedal's flash (vs the backup):")
    changes = nd.diff_regions(backup, g.predicted)
    for a, b, name in changes:
        print(f"  {a:#010x}..{b:#010x}  {name}")
    if not changes:
        print("  none")
    if g.ok:
        print("\nPASS: safe to flash.")
    else:
        print("\n*** FAIL: DO NOT FLASH ***")
        for x in g.failures:
            print(f"  - {x}")
    return g


def cmd_check(args):
    f, backup, stock = load_inputs(args)
    sys.exit(0 if report_check(f, backup, stock).ok else 1)


def cmd_info(args):
    fd = open_dfu()
    try:
        r = query(fd)
    finally:
        os.close(fd)
    if r is None:
        sys.exit("Pedal in update mode found, but it did not answer the version query.")
    print(f"reply: {r.hex(' ')}")
    print(f"text:  {r[3:11].split(bytes(1))[0].decode('latin-1', errors='replace')!r}")


def cmd_flash(args):
    f, backup, stock = load_inputs(args)
    g = report_check(f, backup, stock)
    if not g.ok:
        sys.exit(1)
    fd = open_dfu()
    try:
        r = query(fd)
        print(f"\npedal answered: {r.hex(' ') if r else '(no reply)'}")
        print("\nBefore flashing: use a direct USB cable and wall power, and don't touch the pedal")
        print("until this says done. A flash takes a few minutes.")
        if args.confirm:
            if not f.sha256.startswith(args.confirm.lower()) or len(args.confirm) < 8:
                sys.exit("--confirm must be at least the first 8 hex digits of the file's sha256.")
        else:
            if input("Type FLASH to write this file to the pedal: ").strip() != "FLASH":
                sys.exit("Not flashed.")
        drain(fd)
        total = len(f.records)
        t0 = time.monotonic()
        try:
            for i, rec in enumerate(f.records):
                for rep in nd.reports(rec.raw):
                    write_report(fd, rep)
                if i % 64 == 0 or i == total - 1:
                    el = time.monotonic() - t0
                    eta = el / (i + 1) * (total - i - 1)
                    print(f"\r  record {i + 1}/{total}  {100 * (i + 1) / total:5.1f}%  "
                          f"{el:5.0f}s elapsed, ~{eta:4.0f}s left", end="", flush=True)
        except (OSError, KeyboardInterrupt) as e:
            print(f"\n\n*** FLASH STOPPED at record {i + 1}/{total}: {e!r}")
            print(RECOVERY)
            sys.exit(1)
        print(f"\n\nDone in {time.monotonic() - t0:.0f}s. The pedal shows the update as finished;"
              " power-cycle it normally.")
    finally:
        os.close(fd)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--backup", default=str(nd.BACKUP), help="full 16 MB flash backup of this unit")
    ap.add_argument("--stock", default=str(nd.STOCK), help="official update file (reference)")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("check"); p.add_argument("file"); p.set_defaults(fn=cmd_check)
    p = sub.add_parser("info"); p.set_defaults(fn=cmd_info)
    p = sub.add_parser("flash"); p.add_argument("file")
    p.add_argument("--confirm", help="non-interactive confirm: first 8+ hex digits of the file's sha256")
    p.set_defaults(fn=cmd_flash)
    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
