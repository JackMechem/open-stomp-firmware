#!/usr/bin/env python3
"""Build a patched update from the stock one by image-offset byte edits.

    build_patch.py <patchname> <out.bin>

Each patch is a list of (image offset, expected stock bytes, new bytes). The builder refuses to
write anything unless the stock bytes at every site are exactly the expected ones, so a wrong
offset can't silently patch the wrong instruction. Run safety_check.py on the output before flashing.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from safety_check import STOCK, HDR, parse  # noqa: E402

APP2 = 0x40000  # jme3 app: image offset = code address + 0x40000

PATCHES = {
    # Let the pedal charge while on and connected to a computer. See analysis/charging_report.md.
    # Both apps, two sites each: the charge-enable pin (GPIO2 pin 15) and the "charging" flag that
    # drives the low-battery auto power-off.
    "charge-on-usb": [
        # master FUN_00007892: `cbnz r0` on usb_host_connected (0x200283f4) -> nop
        (0x790e, "18b9", "00bf"),
        # master FUN_0000e730: `ldr r0,[r2]` of usb_host_connected -> `movs r0,#0` (flag = ext_power)
        (0xe746, "1068", "0020"),
        # jme3 FUN_0000218a: same pin branch (usb_host_connected = 0x20015e24) -> nop
        (APP2 + 0x21f6, "18b9", "00bf"),
        # jme3 battery fn @0x7fd0: same flag load -> `movs r0,#0`
        (APP2 + 0x7fe4, "1068", "0020"),
    ],
}


def image_to_file(records, image_starts):
    """Map an image offset to its file offset via the type-4 record that holds it."""
    m = {}
    for (t, dstart), s in zip(records, image_starts):
        if s is not None:
            m[s // 0x200] = dstart
    return lambda off: m[off // 0x200] + off % 0x200


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in PATCHES:
        sys.exit(f"usage: build_patch.py <{'|'.join(PATCHES)}> <out.bin>")
    if not STOCK.is_file():
        sys.exit(f"{STOCK}: not found. The old byte patches are made from SORAN's official update file (not in the "
                 "repository): put your own copy there.")
    stock = STOCK.read_bytes()
    records, image_starts, image, _ = parse(stock)
    to_file = image_to_file(records, image_starts)
    out = bytearray(stock)
    for off, want, new in PATCHES[sys.argv[1]]:
        want, new = bytes.fromhex(want), bytes.fromhex(new)
        assert len(want) == len(new), f"{off:#x}: size change"
        assert off // 0x200 == (off + len(want) - 1) // 0x200, f"{off:#x}: straddles a record"
        f = to_file(off)
        if image[off:off + len(want)] != want or stock[f:f + len(want)] != want:
            sys.exit(f"!! {off:#x}: stock bytes {image[off:off + len(want)].hex()} != expected "
                     f"{want.hex()} — wrong offset, refusing to build")
        out[f:f + len(new)] = new
        print(f"   image {off:#08x} (file {f:#08x}): {want.hex()} -> {new.hex()}")
    Path(sys.argv[2]).write_bytes(out)
    print(f"wrote {sys.argv[2]}")


if __name__ == "__main__":
    main()
