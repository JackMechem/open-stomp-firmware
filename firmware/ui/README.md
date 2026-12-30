# Custom UI

The firmware has both UIs (`CUSTOM_HOME=0` builds it with the original one only). The pedal starts in the original one. **Settings → Appearance → Use New Interface** switches to the new one and back; **Style** (AEON, LOFI, BRUTAL, SOFT or GLASS) and **Colours** are its look. Settings has the same pages in both, in the new look's colours.

In the code, `UI_NEW` (`ui.h`) says which UI is on; it is 0 in a build without the option. `new_view()` (`ui.c`) says whether the new renderer draws the current screen.

## Firmware

From the repository root, with the [development environment](../../CONTRIBUTING.md#setting-up) installed:

```sh
cd firmware
nix develop -c make build/v7-ui.bin
nix develop -c python3 -I ../tools/mkupdate.py solo build/v7-ui.bin -o build/open-stomp.bin
```

This build compresses the fonts: `make` runs [`tools/fontpack.py`](../../tools/fontpack.py) on `drivers/font_data.h`, and the pedal unpacks them into SDRAM before the first text. Text looks the same. The pixel letters are made there too, from one 475-byte table. About 5 KB of the resource area and 5 KB of ITCM are left. `UI_BOTH` marks code that only this build moves to flash.

Give a `CUSTOM_HOME=0` build its own directory (`OUT=build-original`), so make keeps the two builds' objects apart.

## Desktop preview

From the repository root:

```sh
make -B -C firmware/harness CUSTOM_HOME=1 build/ui_preview
mkdir -p /tmp/open-stomp-ui-preview
firmware/harness/build/ui_preview /tmp/open-stomp-ui-preview
```

The preview writes PNGs of the scripted UI states in the original UI; `UI_STYLE=0` (or 1, 3, 4, 5) draws them in the new one, in that style. `UI_FONT=1` (pixel) or `2` (smooth) sets the font, else it is the style's. `UI_DIALS=1`, `UI_NAMES=1` and `UI_METERS=1` turn on the dials, names on the tiles and level meters. See the [style guide](NEW_STYLE_GUIDE.md) for renderer entry points and memory limits.
