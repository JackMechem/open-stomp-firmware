# UI redesign (v24) and colour themes

The design chosen from three mockups combines one's big preset name with another's information. Research behind it: HX Stomp (Play/Edit views, knobs mapped to the parameters above
them), FM3 users (big fonts readable from 2-3 m), Mooer GE150 (one knob picks a module, press toggles; battery on the
main screen), Boss GX-10 (chain in the middle, the selected effect's parameters below). This pedal has one edit knob
and lit module buttons, so the screen shows one thing well instead of everything small.

## Layout (320 x 240, `firmware/ui/ui.c`)
- Status bar on every page (y 0..18): Home: preset number + "Edited"; other pages also the preset name. Right: DSP %
  (red from 90 %), USB (computer connected), a bolt (charging), battery % and icon. The old footer (input meter, DSP,
  power) and the master level are gone (the knob shows the level).
- Home: the preset name in font_big (48 px line); too wide -> font_title, then cut with "...". Selected (turn left of
  the chain): an accent underline. The chain as 2 x 4 tiles in chain order (colour strip, name, the block's first
  setting: OD/FX type, amp model and cab IR without their slot number, gate threshold, delay time, ...; "Off" dimmed).
  Bottom bar: where each footswitch goes (previous / next saved preset); messages and "Moving X: n of 8" use it too.
- Block page: a header card (row 0: press = on/off; colour strip, block name, its type / model / IR; an On/Off pill),
  then the controls as rows with bars; the row being edited is highlighted in the accent colour with a thicker bar;
  lists show < value >. No Back row and no hint line: HOME goes back. Up to 5 rows visible (scrolls beyond).
- Preset list / Save list: a title line, 6 rows (number, name, a dot + "edited" on the current one). Name page and
  Settings in the same style; Settings rows: Charge from computer, Theme; then battery / USB / charging info.
- Drawing: each region (status, name, each tile, the bar, the card, each row, list, settings) keeps a hash of what it
  shows and is redrawn when that changes; with the SDRAM framebuffer (v22) clearing before drawing is invisible.

## Themes
- `struct ui_theme`: bg, panel, sel, accent, text, dim, off, track (RGB565) + 8 block colours (0 = the block's own).
- Built in (all dark): Midnight (the old look), Graphite, Ocean, Forest, Ember, Violet, Amber Terminal (recolours the
  blocks too), Slate. Plus Custom.
- Settings > Theme (turn = next theme, live). Saved as the setting `theme` (0..7 built-in, 8 = Custom).
- Custom over USB: `theme_color <role> <RRGGBB>` (roles: bg panel sel accent text dim off track gate od amp cab eq
  mod delay rev); the first edit copies the theme in use into Custom and selects it. `theme_copy` copies without
  changing anything; `theme_colors` prints the theme in use in the same form; `themes` lists them; `theme <n>`
  selects. Custom colours are settings `tc_<role>` (0xRRGGBB as a float, exact), saved 1 s after the last change.

## Settings (v27)
SYS opens a list of groups; press opens one, HOME goes back up (and closes from the list), SYS closes from anywhere.
Messages inside Settings go in the title line (a toast would cover the last row). Every setting is also a USB
`settings` key (name in brackets), saved 1 s after a change; "Reset all settings" (press twice within 3 s) restores
the power-on defaults (themes and custom colours included).
- **Display:** Theme (`theme`), Preset name size Auto / Large / Medium (`name_size`), Chain tiles show Setting /
  On-Off / Name only (`tiles`), Footswitch bar (`fs_bar`), DSP load (`show_dsp`), Battery Icon and % / Icon / %
  (`battery`), Message time 1 / 1.5 / 3 / 5 s (`msg_time`).
- **Controls:** Knob direction (`knob_rev`), Fast turning Off / Normal / High (`accel`), Hold to move a block
  Off / 0.3-1.2 s (`hold_move`), Preset list loads On press / As you turn (`list_load`), Module buttons Open the page /
  Switch on-off (`module_btn`).
- **Footswitches:** Left / Right = Previous preset, Next preset or any block on/off (`fs_left`, `fs_right`; the bar
  and the footswitch light show the block's state), Wrap around (`fs_wrap`), Lights (`fs_lights`), At power-on
  Last used / First saved / None (`boot_preset`).
- **Audio:** Input trim -12..+12 dB before the chain (`in_trim`), Overload protection (`ovl_auto`; off: the overload
  is only reported), Pedal sound to outputs (`monitor`; off for monitoring through a computer).
- **Global EQ (v29):** a Parametric EQ after the output level, on the outputs only; its own page with the response
  curve (`analysis/eq.md`; keys `geq`, `geq_lcut` ... `geq_level`).
- **USB:** Record Processed / Dry (DI) / Both (processed left, dry right: re-amping) (`rec_src`), Record level
  (`rec_db`), Playback level (`play_level`), Playback follows knob (`play_knob`).
- **Power:** Charge from computer (`charge_usb`), Low battery warning Off / 5 / 10 / 20 % (`low_bat`; repeats every
  5 minutes while low).
- **Info:** firmware build, uptime, battery, charging, USB power, computer, USB audio, DSP load (now and max),
  overloads, input peak, presets saved, amp model, cab IR, theme, flash, audio errors.
- Left out on purpose: screen brightness (no backlight control found, analysis/display.md); lower latency (a 16-sample
  block would skip the cab, which needs whole 32-sample blocks).

## Lists as lists (v28)
Any list setting (UI_LIST: amp model, cab IR, OD/FX type; in Settings: theme, footswitch assignments, ...) opens as a
scrolling list when the edit knob is held on its row (MODE_PICK; a short press still edits in place). The current
entry has a dot; entries labelled "None" (empty slots) show as "Empty" and can't be picked. Press picks and goes
back, HOME cancels. The preset list loads on press and goes back to Home.

## Tests
- `harness/build/ui_preview <dir>`: a walk-through of every screen and Home in every theme (the screenshots are what
  the panel shows, since the firmware only sends finished frames).
- `tests/emu_flash.py` (105): the UI driven through its API on the ARM build (Home, presets, naming, Settings with the
  Theme row, moving blocks), theme commands and saving.
- Emulator: Unicorn's IT-block bug also left IT bits in xPSR (an `ite eq` made the next two stores conditional, so a
  call got a null font); `tests/thumb_it.py` now clears them, and emu_flash / emu_lcd use it too.
