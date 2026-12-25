# Adding a style to the custom UI

How to add a visual style (a skin) to the `CUSTOM_HOME=1` build without breaking the layout or the memory limits. To build and preview, see the [README](README.md).

## 1. Structure

- A style is a **variant on the existing engine** in `ui_home_custom.c` and `ui_custom_screens.c`. Don't add a second renderer, and don't bring back the drawing code of `ui.c` / `tuner_ui.c`, which this build leaves out.
- Screens, navigation and the order of the knob's stops are the same in every style.

## 2. Limits

- **Resource area (`.res`)**: 262,144 B. **ITCM**: 258,048 B, of which at least 48 KB stay free for the effect modules. `apps/common/app.ld` checks both.
- A new style should cost 1 KB of `.res` or less: reuse the drawing functions and the fonts.
- `-Wall -Wextra -Werror`, no heap, no libc, integer arithmetic.
- Cold code goes in `.res` (`UI_CUSTOM_FN`, `UI_CUSTOM_COLD`); what every frame draws with can go in ITCM (`UI_CUSTOM_FAST`). Nothing an interrupt can reach may be in `.res` (`tests/res_check.py`).
- The screen is 320 x 240, RGB565.

## 3. Layout rules

- **Top bar**: 30 px (`y = 0..29`). Content starts at `y = 33`, or 34 if the style draws a shadow under the bar.
- **Bottom line**: `y = 217..239`. It says what the knob does now (`cs_hint` in `ui_custom_snapshot.inc`), or a Settings row's help. Never an action the firmware doesn't do.
- **Home**: AEON and LOFI have their own. BRUTAL, SOFT, GLASS and later styles share `render_polished_perf_home`; each only changes the boxes and the blocks. `render_live_view` is common to all.
- **Preset Name Size, Edited Mark, Footswitch Bar and DSP Load** work in every style.
- **Messages and holds**: a strip at the bottom (`ui_draw_strip`). `fb_dim_screen` only behind a dialog or the menu.
- **Selection**: `sel_edge(t)`; while editing, the background is filled.
- **Text**: write literals in capitals and pass them through `ui_case()`: BRUTAL, SOFT and GLASS show them in sentence case. Use the anti-aliased fonts and respect `t->is_light` and `t->is_mono` (`ink_on`).
- **Colour themes**: `custom_themes`, saved by index in `scheme`, so new ones go last. Contrast on `bg`, `surface` and `surface2`: `text` 7:1; `muted`, `accent`, `amber`, `green` and `red` 4.5:1. `dim` (off): 3:1 on `bg` and `surface`. The blocks' colours (`block_cats`, `block_cats_light`): 4.5:1.

## 4. What to edit

1. `ui_home_custom.h`: `UI_CSTYLE_<NAME>` with the next free id, before `UI_CSTYLE_COUNT`. Ids are saved in the pedal's settings: never renumber them.
2. `apps/v7-ui/main.c`: its name in `lab_ui_style()` and its id in `style_rows`, in the list's order.
3. `ui_home_custom.c`, most of the style:
   - `fb_fill_rrect`, `fb_draw_rrect`: corner radius.
   - `fb_card_box`: border and shadow.
   - `draw_top_bar_frame`: the top bar's edge.
   - `ui_render_performance_home`, `draw_perf_split_strip`, `draw_block_tile`, `draw_inspector_block`: blocks on and off.
   - `fb_scanlines`: only for dark, retro styles.
4. `ui_custom_screens.c`, only if needed: `draw_bar_pct` (bars), `render_rows_screen` (row height), `ui_render_screen` and `ui_render_tuner` (whole-screen effects).

## 5. The styles

| Id | Name | Look |
|---|---|---|
| 0 | AEON | 1 px borders, small radius, bitmap preset name, smooth bars |
| 1 | LOFI | 8-bit: solid shadow, solid blocks, dithered when off, segmented bars, scanlines in dark themes |
| 2 | Not used | It was a copy of the original UI, which the pedal now has itself |
| 3 | BRUTAL | Grid, square corners, strong borders |
| 4 | SOFT | Rounded cards, soft accents |
| 5 | GLASS | Translucent panels |
