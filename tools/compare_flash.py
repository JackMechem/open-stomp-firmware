#!/usr/bin/env python3
"""Compare two 16 MB flash images region by region (named regions from nuxdfu.REGIONS).

    compare_flash.py A.bin B.bin [--mask-version]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nuxdfu as nd  # noqa: E402

args = [x for x in sys.argv[1:] if not x.startswith("--")]
a, b = (bytearray(Path(p).read_bytes()) for p in args[:2])
if "--mask-version" in sys.argv:  # bytes m_dfu fills from its RAM; the simulator can't predict them
    lo, hi = (x - nd.FLASH_BASE for x in nd.VERSION_UNMODELLED)
    a[lo:hi] = b[lo:hi]
    print(f"(masked {nd.VERSION_UNMODELLED[0]:#x}..{nd.VERSION_UNMODELLED[1]:#x}: m_dfu RAM page)")
assert len(a) == len(b) == nd.FLASH_SIZE, "both images must be 16 MB"
total = sum(x != y for x, y in zip(a, b)) if a != b else 0
print(f"{sys.argv[1]} vs {sys.argv[2]}: {'IDENTICAL' if total == 0 else f'{total} byte(s) differ'}")
for lo, hi, name in nd.REGIONS:
    s, e = lo - nd.FLASH_BASE, hi - nd.FLASH_BASE
    if a[s:e] == b[s:e]:
        continue
    diffs = [i for i in range(s, e) if a[i] != b[i]]
    print(f"  {name}: {len(diffs)} byte(s), {nd.FLASH_BASE + diffs[0]:#010x}..{nd.FLASH_BASE + diffs[-1]:#010x}")
sys.exit(0 if total == 0 else 1)
