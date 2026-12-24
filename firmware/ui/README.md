# Custom UI

Build with `CUSTOM_HOME=1` for a firmware with both UIs. The pedal starts in the original one. **Settings → Appearance → Use New Interface** switches to the new one and back; **Style** (AEON, LOFI, BRUTAL, SOFT or GLASS) and **Colours** are its look. Settings itself is the same in both.

In the code, `UI_NEW` (`ui.h`) says which UI is on; it is 0 in a build without the option. `new_view()` (`ui.c`) says whether the new renderer draws the current screen.

## Firmware

From the repository root, with the [development environment](../../CONTRIBUTING.md#setting-up) installed:

```sh
cd firmware
nix develop -c make CUSTOM_HOME=1 OUT=build-custom build-custom/v7-ui.bin
nix develop -c python3 -I ../tools/mkupdate.py solo build-custom/v7-ui.bin -o build-custom/open-stomp-custom-styles.bin
```

This build compresses the fonts: `make` runs [`tools/fontpack.py`](../../tools/fontpack.py) on `drivers/font_data.h`, and the pedal unpacks them into SDRAM before the first text. Text looks the same. About 6 KB of the resource area and 2.5 KB of ITCM are left. `UI_BOTH` marks code that only this build moves to flash.

Use a dedicated build directory for the custom UI so make can keep its objects separate from the default build.

## Desktop preview

From the repository root:

```sh
make -B -C firmware/harness CUSTOM_HOME=1 build/ui_preview
mkdir -p /tmp/open-stomp-ui-preview
firmware/harness/build/ui_preview /tmp/open-stomp-ui-preview
```

The preview writes PNGs of the scripted UI states in the original UI; `UI_STYLE=0` (or 1, 3, 4, 5) draws them in the new one, in that style. See the [style guide](NEW_STYLE_GUIDE.md) for renderer entry points and memory limits.
