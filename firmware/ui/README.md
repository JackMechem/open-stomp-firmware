# Custom UI

The firmware has both UIs (`CUSTOM_HOME=0` builds it with the original one only). The pedal starts in the original one. **Settings → Appearance → Shell** chooses: Original, New Interface, or an installed shell; the chosen one's settings follow (the New Interface's: Style, Colours, Font). Settings has the same pages in all of them, in the shell's colours.

In the code, `UI_NEW` (`ui.h`) says that a shell is on; it is 0 in a build without the option. `new_view()` (`ui.c`) says whether the shell draws the current screen: a screen it doesn't list or declines is drawn as in the original interface.

| File | What |
|---|---|
| `ui_desc.inc` (part of `ui.c`) | The screen now, as a flat description (`struct oss_desc`, [`osshell_abi.h`](../sdk/shell/osshell_abi.h)): the one loadable shells get. Says nothing about how it is drawn |
| `ui_shell.c` | Between `ui.c` and the shell: keeps the description, the fonts and the settings; asks for a picture when something changed and sends the changed lines. The shell is a loaded file (`drivers/shell.h`), or, in the browser's and desktop's builds and with `NEWUI_BUILTIN=1`, the New Interface called as a function |
| `ui_home_custom.c`, `ui_custom_screens.c` | The New Interface's drawing: from the description and its settings (`ui_new_set.h`) and nothing else of the firmware. `make` links them alone (`newui.elf`), so it fails otherwise |
| `ui_new_file.h` | The New Interface's file header: its name, id, settings and their choices. `tools/uinew.py` makes the `.osshell` file and packs it into the resource area |
| `../apps/v7-ui/shells.h` | Which shell is chosen, its settings, starting it, what happens when it fails |

## Firmware

From the repository root, with the [development environment](../../CONTRIBUTING.md#setting-up) installed:

```sh
cd firmware
nix develop -c make build/v7-ui.bin
nix develop -c python3 -I ../tools/mkupdate.py solo build/v7-ui.bin -o build/open-stomp.bin
```

This build compresses the fonts: `make` runs [`tools/fontpack.py`](../../tools/fontpack.py) on `drivers/font_data.h`, and the pedal unpacks them into SDRAM before the first text. Text looks the same. The pixel letters are made there too, from one 475-byte table. The resource area is nearly full (`arm-none-eabi-size -A build/v7-ui.elf`: `.res`, of 262,144 bytes). `UI_BOTH` marks code that only this build moves to flash.

Give a `CUSTOM_HOME=0` build its own directory (`OUT=build-original`), so make keeps the two builds' objects apart.

## Desktop preview

From the repository root:

```sh
make -B -C firmware/harness CUSTOM_HOME=1 build/ui_preview
mkdir -p /tmp/open-stomp-ui-preview
firmware/harness/build/ui_preview /tmp/open-stomp-ui-preview
```

The preview writes PNGs of the scripted UI states in the original UI; `UI_STYLE=0` (or 1, 3, 4, 5) draws them in the new one, in that style. `UI_FONT=1` (pixel) or `2` (smooth) sets the font, else it is the style's. `UI_DIALS=1`, `UI_NAMES=1` and `UI_METERS=1` turn on the dials, names on the tiles and level meters. See the [style guide](NEW_STYLE_GUIDE.md) for renderer entry points and memory limits.
