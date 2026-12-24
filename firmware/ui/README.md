# Custom UI

Build with `CUSTOM_HOME=1` to enable the RGB565 UI engine. On the pedal, open **Settings → Screen → Style** to choose Original, AEON, LOFI, BRUTAL, SOFT or GLASS. **Colours** selects the colour palette independently. A first install starts in AEON with Tokyo Neon.

## Firmware

From the repository root, with the [development environment](../../CONTRIBUTING.md#setting-up) installed:

```sh
cd firmware
nix develop -c make CUSTOM_HOME=1 OUT=build-custom build-custom/v7-ui.bin
nix develop -c python3 -I ../tools/mkupdate.py solo build-custom/v7-ui.bin -o build-custom/open-stomp-custom-styles.bin
```

This build packs the fonts tighter: `make` runs [`tools/fontpack.py`](../../tools/fontpack.py) on `drivers/font_data.h`. Text looks the same, and it leaves about 22 KB of the resource area free.

Use a dedicated build directory for the custom UI so make can keep its objects separate from the default build.

## Desktop preview

From the repository root:

```sh
make -B -C firmware/harness CUSTOM_HOME=1 build/ui_preview
mkdir -p /tmp/open-stomp-ui-preview
firmware/harness/build/ui_preview /tmp/open-stomp-ui-preview
```

The preview writes PNGs of the scripted UI states. See the [style guide](NEW_STYLE_GUIDE.md) for renderer entry points and memory limits.
