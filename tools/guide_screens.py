#!/usr/bin/env python3
"""Pictures of the pedal's screen for the user guide (docs/guide/images), drawn by the real UI code.

    cd firmware && nix develop -c python3 -I ../tools/guide_screens.py           # write the images
    cd firmware && nix develop -c python3 -I ../tools/guide_screens.py --check   # CI: are they up to date?

It builds the screen preview (firmware/harness/ui_preview: ui/ui.c drawing into a framebuffer, driven by scripted
knob and button events), runs it, and saves the states listed in SCREENS as PNGs at twice the screen's 320 x 240.
The PNGs are written by this script (zlib, no metadata), so the same code always gives the same bytes. The preview's
presets, models and IRs are made up, and so is its Settings group list: don't take a picture of that one.
"""
import os
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FW = os.path.join(ROOT, "firmware")
OUT = os.path.join(ROOT, "docs", "guide", "images")

# the guide's name <- the preview's state (harness/ui_preview.c)
SCREENS = {
    "home": "01-home",
    "home-block-selected": "02-home-od-selected",
    "home-name-selected": "07-home-name-selected",
    "home-moving": "13-move",
    "home-scene-3": "s2-home-scene-3-lit",
    "home-free-6": "h5-free-6",
    "home-free-12": "h8-free-12-selected",
    "home-free-empty": "h1-free-empty",
    "add-block-list": "h3-free-add-list",
    "odfx-page": "03-odfx-page",
    "odfx-editing": "04-odfx-editing-gain",
    "amp-page": "06-amp-page",
    "cab-page": "g1-cab-cuts",
    "eq-parametric": "e1-eq-parametric",
    "eq-graphic10": "e5-eq-graphic10",
    "mod-detune": "f2-mod-envelope-filter",
    "delay-tape": "f3-delay-tape",
    "reverb-shimmer": "f4-reverb-shimmer",
    "global-eq": "e8-global-eq",
    "presets": "08-presets",
    "save-list": "09-save",
    "name-page": "10-name",
    "preset-page": "p2-preset-page",
    "mode-presets": "t1-home-mode-presets",
    "mode-stomp": "t4-home-mode-stomp",
    "tuner": "u2-tuner-E1-in-tune",
    "tuner-flat": "u3-tuner-A1-flat",
    "looper-recording": "x2-looper-recording",
    "looper-playing": "x3-looper-playing",
    "drums": "y1-drums-page-rock",
    "drums-blues": "y3-drums-blues-12-8",
    "tiny-home": "k1-menu-icon-selected",
    "tiny-menu": "k2-menu",
    "theme-midnight": "t0-Midnight",
    "theme-graphite": "t1-Graphite",
    "theme-ocean": "t2-Ocean",
    "theme-forest": "t3-Forest",
    "theme-ember": "t4-Ember",
    "theme-violet": "t5-Violet",
    "theme-amber-terminal": "t6-Amber-Terminal",
    "theme-slate": "t7-Slate",
}


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    parts = data.split(maxsplit=4)
    if parts[0] != b"P6" or parts[3] != b"255":
        raise SystemExit(f"{path}: not an 8-bit P6 PPM")
    w, h = int(parts[1]), int(parts[2])
    return w, h, parts[4][: w * h * 3]


def png(w, h, rgb, scale=2):
    rows = []
    for y in range(h):
        line = rgb[y * w * 3 : (y + 1) * w * 3]
        wide = b"".join(line[x * 3 : x * 3 + 3] * scale for x in range(w))
        rows.extend([b"\0" + wide] * scale)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    head = struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")


def main():
    check = "--check" in sys.argv[1:]
    made = subprocess.run(["make", "-s", "-C", os.path.join(FW, "harness"), "build/ui_preview"], capture_output=True, text=True)
    if made.returncode:
        sys.exit(made.stdout + made.stderr + "could not build the screen preview")
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([os.path.join(FW, "harness", "build", "ui_preview"), tmp], check=True, stdout=subprocess.DEVNULL)
        os.makedirs(OUT, exist_ok=True)
        stale = []
        for name, state in SCREENS.items():
            src = os.path.join(tmp, state + ".ppm")
            if not os.path.exists(src):
                raise SystemExit(f"the preview no longer draws {state} (for {name}.png): update SCREENS")
            img = png(*read_ppm(src))
            dst = os.path.join(OUT, name + ".png")
            old = open(dst, "rb").read() if os.path.exists(dst) else None
            if old == img:
                continue
            stale.append(name)
            if not check:
                with open(dst, "wb") as f:
                    f.write(img)
        extra = sorted(f for f in os.listdir(OUT) if f.endswith(".png") and f[:-4] not in SCREENS)
    if check:
        if stale or extra:
            print("docs/guide/images is out of date: run tools/guide_screens.py", file=sys.stderr)
            for n in stale:
                print(f"  changed or missing: {n}.png", file=sys.stderr)
            for f in extra:
                print(f"  not in SCREENS: {f}", file=sys.stderr)
            sys.exit(1)
        print(f"docs/guide/images: all {len(SCREENS)} screens up to date")
    else:
        print(f"docs/guide/images: {len(stale)} of {len(SCREENS)} written" + (f"; not in SCREENS: {', '.join(extra)}" if extra else ""))


if __name__ == "__main__":
    main()
