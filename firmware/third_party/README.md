# Third-party code (vendored, unmodified)

| Library | Licence | Upstream | Commit |
|---|---|---|---|
| CMSIS-DSP (Include, PrivateInclude, selected Source/ dirs) | Apache-2.0 | https://github.com/ARM-software/CMSIS-DSP | 9f64ba31591e527c505951943b4b95b0eb2f834b |
| CMSIS-Core (CMSIS_6 CMSIS/Core/Include) | Apache-2.0 | https://github.com/ARM-software/CMSIS_6 | a35b6f64798d97779c69eac3f6d2a37c17455a12 |
| TinyUSB (src/) | MIT | https://github.com/hathach/tinyusb | a84d7fd95abf865f41d0ff916fed83975ecb8ee2 |
| DaisySP (Source/) | MIT | https://github.com/electro-smith/DaisySP | 2c72eaf9eac5fc0dca1919d65d606da907832618 |
| doomgeneric (the files the pedal's build uses; not part of the firmware: `../doom/`) | GPL-2.0-or-later, sha1.c GPL-3.0-or-later | https://github.com/ozkl/doomgeneric | e257a09527062bfb986b6e5e0780839b6cbd5b71 |

The screen font is **Barlow** (https://github.com/jpt/barlow), SIL Open Font License 1.1: `tools/mkfont.py` renders
its glyphs into the firmware's resources. Its licence and copyright are in `Barlow-OFL.txt`, which goes with every
copy of the firmware's source or release files.

The small 8x16 font (`include/font8x16.h`: start-up messages and the LCD driver's text) is rendered from **DejaVu
Sans Mono** 2.37 (https://dejavu-fonts.github.io/) by `tools/mkfont.py`: Bitstream Vera licence, DejaVu changes in
the public domain. Its licence is in `DejaVu-LICENSE.txt`.

Only files listed in firmware/Makefile and firmware/harness are compiled. Host builds define
`__GNUC_PYTHON__` so CMSIS-DSP uses its portable C paths without CMSIS-Core.

## Local patches

- `tinyusb/src/portable/chipidea/ci_hs/ci_hs_imxrt.h`: `CI_HS_SET_AHB_BURST` wrapped in `#ifndef` so
  `usb/tusb_config.h` can set the RT1040's bus configuration (SBUSCFG = 2 and USBMODE.SLOM, as SORAN's
  stock firmware runs it; TinyUSB's INCR16 default did not work on this pedal).
