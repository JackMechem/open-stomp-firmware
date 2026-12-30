/* The New Interface's own settings (its .osshell file's: ui_new_file.h), in their order: oss_call.set for what draws, and
 * for the firmware the numbers it saved for them before there were shells (main.c: "ui_style", "scheme", "ui_font"). */
#pragma once

enum { UI_NSET_STYLE, UI_NSET_COLOURS, UI_NSET_FONT, UI_NSETS };   /* oss_call.set[] */
enum { UI_NFONT_AUTO, UI_NFONT_PIXEL, UI_NFONT_SMOOTH };           /* Auto: the style's own */
/* Colours: 0 Auto (Settings > Theme's), else 1 + one of these */
enum ui_custom_theme_id {   /* (28 before; saved choices move to the nearest one: main.c palette_migrate) */
    UI_CTHEME_OBSIDIAN_CYAN   = 0,
    UI_CTHEME_STUDIO_AMBER    = 1,
    UI_CTHEME_OLED_MONO       = 2,
    UI_CTHEME_EMERALD_STAGE   = 3,
    UI_CTHEME_MIDNIGHT_VIOLET = 4,
    UI_CTHEME_COZY_CRT        = 5,
    UI_CTHEME_ABYSSAL_GOLD    = 6,
    UI_CTHEME_TOKYO_NEON      = 7,
    UI_CTHEME_TOKYO_NIGHT     = 8,
    UI_CTHEME_CYBER_LIME      = 9,
    UI_CTHEME_DAYLIGHT_PURE   = 10,
    UI_CTHEME_TWEED_PAPER     = 11,
    UI_CTHEME_EINK_MONO       = 12,
    UI_CTHEME_STUDIO_MINT     = 13,
    UI_CTHEME_LAVENDER_MIST   = 14,
    UI_CTHEME_ROSE_QUARTZ     = 15,
    UI_CTHEME_PORCELAIN       = 16,
    UI_CTHEME_SOLARIZED_LIGHT = 17,
    UI_CTHEME_BRAUN_LAB       = 18,
    UI_CTHEME_RETRO_LCD       = 19,
    UI_CTHEME_COUNT           = 20
};
#define UI_NEW_COLOUR_NAMES \
    "Obsidian Cyan", "Studio Amber", "OLED Mono", "Emerald Stage", "Midnight Violet", \
    "Cozy CRT", "Abyssal Gold", "Tokyo Neon", "Tokyo Night", "Cyber Lime", \
    "Daylight Pure", "Tweed Paper", "E-Ink Mono", "Studio Mint", "Lavender Mist", \
    "Rose Quartz", "Porcelain", "Solarized Light", "Braun Lab", "Retro LCD"

/* Style is a row of its list; the styles' own numbers, as "ui_style" saves them: */
#define UI_CSTYLE_ROWS 5
#define UI_CSTYLE_OF_ROW {UI_CSTYLE_AEON, UI_CSTYLE_GHIBLI, UI_CSTYLE_BRUTAL, UI_CSTYLE_SOFT, UI_CSTYLE_GLASS}
enum ui_custom_style_id {
    UI_CSTYLE_AEON   = 0,
    UI_CSTYLE_GHIBLI = 1,
    UI_CSTYLE_BRUTAL = 3,        /* (2: a copy of the original UI; now that UI itself, "new_ui" 0) */
    UI_CSTYLE_SOFT   = 4,
    UI_CSTYLE_GLASS  = 5,
    UI_CSTYLE_COUNT  = 6
};

/* The call (oss_call.op), as a loaded shell's: the only way in */
struct oss_call;
void ui_new_shell(struct oss_call *c);
