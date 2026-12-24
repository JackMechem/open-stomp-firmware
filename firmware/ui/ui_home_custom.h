/* Custom pixel-crisp RGB565 Home & Chain View screens and modal overlays (320x240).
 * Kept completely decoupled from firmware internals so upstream rebases only touch a minimal
 * #ifdef OPENSTOMP_CUSTOM_HOME hook in ui.c and CUSTOM_HOME=1 in Makefile. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui.h"

#define UI_CUSTOM_W 320
#define UI_CUSTOM_H 240

#define UI_RGB565(r, g, b) ((uint16_t)(((((uint16_t)(r)) & 0xF8u) << 8) | \
                                       ((((uint16_t)(g)) & 0xFCu) << 3) | \
                                       ((((uint16_t)(b)) & 0xF8u) >> 3)))

/* Place cold code and read-only tables in the XIP resource area (.res at 0x600C0000) so the
 * custom UI leaves the 48 KB ITCM effect-module code budget and 24 KB DTCM stack intact.
 * Nothing here is ever called from an audio or peripheral interrupt (checked by res_check.py). */
#if defined(__arm__) && !defined(OS_SIM)
#define UI_CUSTOM_COLD  __attribute__((section(".res.code"), noinline))
#define UI_CUSTOM_FN    __attribute__((section(".res.code")))
#define UI_CUSTOM_RO    __attribute__((section(".res.rodata")))
#define UI_CUSTOM_OCRAM __attribute__((section(".ocram"), aligned(4)))
#define UI_CUSTOM_SDRAM __attribute__((section(".sdram"), aligned(8)))
#else
#define UI_CUSTOM_COLD
#define UI_CUSTOM_FN
#define UI_CUSTOM_RO
#define UI_CUSTOM_OCRAM
#define UI_CUSTOM_SDRAM
#endif

enum ui_custom_theme_id {
    /* Dark themes (0..5 original + 12..16 new) */
    UI_CTHEME_OBSIDIAN_CYAN   = 0,
    UI_CTHEME_STUDIO_AMBER    = 1,
    UI_CTHEME_OLED_MONO       = 2,
    UI_CTHEME_EMERALD_STAGE   = 3,
    UI_CTHEME_CRIMSON_NIGHT   = 4,
    UI_CTHEME_NORDIC_SLATE    = 5,
    /* Light themes (6..11 original + 17..21 new) */
    UI_CTHEME_DAYLIGHT_PURE   = 6,
    UI_CTHEME_TWEED_PAPER     = 7,
    UI_CTHEME_BRAUN_LAB       = 8,
    UI_CTHEME_RETRO_LCD       = 9,
    UI_CTHEME_SOLARIZED       = 10,
    UI_CTHEME_EINK_MONO       = 11,
    /* 5 New Dark themes */
    UI_CTHEME_MIDNIGHT_VIOLET = 12,
    UI_CTHEME_TOKYO_NEON      = 13,
    UI_CTHEME_VINTAGE_TUBE    = 14,
    UI_CTHEME_CYBER_LIME      = 15,
    UI_CTHEME_ABYSSAL_GOLD    = 16,
    /* 5 New Light themes */
    UI_CTHEME_STUDIO_MINT     = 17,
    UI_CTHEME_NORDIC_ICE      = 18,
    UI_CTHEME_SUNSET_SAND     = 19,
    UI_CTHEME_LAVENDER_MIST   = 20,
    UI_CTHEME_DESERT_SAGE     = 21,
    /* 4 Catppuccin official themes (1 light + 3 dark) */
    UI_CTHEME_CATPPUCCIN_LATTE     = 22,
    UI_CTHEME_CATPPUCCIN_FRAPPE    = 23,
    UI_CTHEME_CATPPUCCIN_MACCHIATO = 24,
    UI_CTHEME_CATPPUCCIN_MOCHA     = 25,
    /* 2 Lofi 8-bit palettes */
    UI_CTHEME_COZY_CRT             = 26,
    UI_CTHEME_DMG_OLIVE            = 27,
    UI_CTHEME_COUNT                = 28,
    UI_CTHEME_STOCK_AUTO           = UI_CTHEME_COUNT /* internal, never saved as a palette */
};

enum ui_custom_style_id {
    UI_CSTYLE_AEON   = 0,
    UI_CSTYLE_GHIBLI = 1,
    UI_CSTYLE_STOCK  = 2,
    UI_CSTYLE_BRUTAL = 3,
    UI_CSTYLE_SOFT   = 4,
    UI_CSTYLE_GLASS  = 5,
    UI_CSTYLE_COUNT  = 6
};

enum ui_custom_icon_id {
    UI_CICON_GAT = 0,
    UI_CICON_OD,
    UI_CICON_NAM,
    UI_CICON_CAB,
    UI_CICON_EQ,
    UI_CICON_MOD,
    UI_CICON_DLY,
    UI_CICON_RVB,
    UI_CICON_WAH,
    UI_CICON_SPL,
    UI_CICON_COUNT
};

enum ui_custom_toast_level {
    UI_CTOAST_NONE = 0,
    UI_CTOAST_ACCENT,
    UI_CTOAST_GREEN,
    UI_CTOAST_AMBER,
    UI_CTOAST_RED,
    UI_CTOAST_MUTED
};

typedef struct {
    const char *name;
    bool is_light;
    bool is_mono;
    uint16_t bg, surface, surface2, border;
    uint16_t accent, amber, amber_dark;
    uint16_t text, muted, dim;
    uint16_t green, red;
} ui_custom_theme_t;

typedef struct {
    char label[8];
    char value[10];
    uint8_t pct;     /* 0..100 integer bar fill */
    bool valid;
} ui_custom_param_t;

typedef struct {
    char id[5];      /* 3-char tag ("GAT", "OD", "NAM", "DLY", "DL2"...) */
    char name[16];   /* uppercase block title */
    char model[20];  /* uppercase selected model / type / IR */
    uint16_t color;  /* category border and icon colour */
    uint16_t bg;     /* dark tinted category fill */
    uint8_t icon;    /* enum ui_custom_icon_id */
    uint8_t lane;    /* 0: main chain, 1: Split Row A, 2: Split Row B */
    bool active;
    bool is_post;    /* true when placed after the Split block on the main lane */
    ui_custom_param_t params[3];
} ui_custom_block_t;

typedef struct {
    char label[20];     /* target action ("PRESET 03", "SC: LEAD", "OD: ON") */
    char mode[10];      /* "PRESETS", "SCENES", "STOMP", "LOOPER" */
    uint16_t led_color; /* exact physical footswitch LED colour */
} ui_custom_fs_card_t;

enum ui_custom_chain_focus {
    UI_CF_BLOCK = 0,
    UI_CF_PRESET,
    UI_CF_PRESET_NAME,
    UI_CF_SCENE,
    UI_CF_SCENE_PICK,
    UI_CF_GEAR,
    UI_CF_MENU,
    UI_CF_SPLIT,
    UI_CF_ADD0,
    UI_CF_ADD,
    UI_CF_ADDA,
    UI_CF_ADDB,
    UI_CF_BACK
};

#define UI_CUSTOM_MAX_BLOCKS 12

typedef struct {
    bool chain_view;           /* false: Performance Home, true: Chain View */
    bool is_perf_mode;         /* true when firmware prefs->perf is enabled */
    uint8_t preset_num;        /* 1..100 (0 when no preset is loaded) */
    uint8_t preset_total;      /* total preset slots (100, or 20 in preview) */
    bool preset_edited;
    bool preset_pending;       /* true while ph_pend >= 0 (waiting to load after knob turn) */
    char name_line1[16];       /* 3x uppercase Hero line 1 */
    char name_line2[16];       /* 3x uppercase Hero line 2 */
    char stock_name[24];       /* full preset name for Stock */
    uint8_t stock_name_size;
    bool stock_edited_word;
    bool stock_show_bar, stock_show_dsp;
    uint16_t stock_fs_tag_bg;
    char short_name[16];       /* 1x compact preset name for Chain View header */
    char subtitle[48];         /* "NAM: ... | IR: ..." */

    uint16_t bpm;
    uint8_t dsp_load;          /* 0..100 % */
    bool bt_connected;
    bool usb_connected;
    int8_t battery_pct;        /* -1 when unknown, else 0..100 */
    bool battery_charging;
    uint8_t battery_mode;      /* 0=% in icon, 1=icon, 2=%, 3=icon+% */
    bool is_tiny_stomp;
    bool has_menu_icon;        /* UI_KO_ICON */
    bool has_tiny_btns;        /* UI_KO_BTNS (Settings + Save pills on Performance Home) */
    bool has_preset_page;      /* PG != NULL (Gear / Preset Settings stop) */
    bool show_scenes;          /* prefs->scene != 0 */

    uint8_t active_scene;      /* 0..3 */
    uint8_t perf_focus;        /* Performance Home knob stop (0 hidden, 1 name, 2/3 scenes, 4 gear, 5 menu, 6 strip, 7 settings, 8 save) */

    bool free_chain;           /* false: FIXED (8 blocks), true: FREE (up to 12 blocks + Split) */
    bool has_split;            /* true when Split routing is active in FREE mode */
    bool split_active;         /* false when Split block is bypassed (rows wait) */
    bool split_view;           /* true while editing inside Split View (sv != 0) */
    bool has_add0;             /* '+' tile before chain in FREE mode */
    bool has_add;              /* '+' tile after chain in FREE mode */
    bool split_add_a;          /* '+' tile at end of Split Row A */
    bool split_add_b;          /* '+' tile at end of Split Row B */
    uint8_t chain_focus;       /* enum ui_custom_chain_focus */
    uint8_t move_pos;          /* 1-based position inside current lane while moving_block */
    uint8_t move_total;        /* total blocks in current lane while moving_block */
    uint8_t block_count;       /* 0..UI_CUSTOM_MAX_BLOCKS */
    int8_t selected_block;     /* 0..block_count-1, or -1 */
    bool moving_block;         /* true while reordering a block in MODE_MOVE */
    ui_custom_block_t blocks[UI_CUSTOM_MAX_BLOCKS];
    ui_custom_block_t split_block; /* Split block details when has_split */

    ui_custom_fs_card_t fs[2];
    uint8_t theme_idx;         /* enum ui_custom_theme_id */

    /* Modal & transient RGB565 overlays */
    #define UI_CUSTOM_MENU_ITEMS 9
    bool menu_open;
    uint8_t menu_idx;          /* 0..UI_CUSTOM_MENU_ITEMS-1 */
    char menu_pills[UI_CUSTOM_MENU_ITEMS][10];

    char popup_text[40];       /* empty when hidden */
    uint8_t popup_level;       /* enum ui_custom_toast_level */

    uint8_t hold_pct;          /* 0..100 (400 ms progress); 0 when hidden */
    char hold_label[20];       /* "HOLD: BACK", "HOLD: BYPASS", "HOLD: TUNER" */
} ui_custom_home_state_t;

/* Read-only snapshot of ui.c's internal state passed across the minimal hook boundary so
 * ui.c keeps all of its static variables private. */
typedef struct {
    const struct ui_block *blocks;
    int nb;
    int ni;
    const struct ui_chain *chain;
    const volatile float *pos;
    const struct ui_presets *presets;
    const struct ui_prefs *prefs;
    const struct ui_theme *theme;
    const struct ui_power *power;
    const struct ui_looper *looper;
    const struct ui_drums *drums;
    int page;
    int mode;
    int sel;
    int on_preset;
    int cv;
    int sv;
    int ph_pend;
    int dsp_pct;
    int ppage;
    int ssel;
    const char *msg;
    int msg_ticks;
    uint32_t ui_ticks;
    uint8_t has_preset_page;
} ui_fw_view_t;

/* Pure RGB565 rendering routines (ui_home_custom.c) */
const ui_custom_theme_t *ui_custom_get_theme(uint8_t idx);
void ui_render_performance_home(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_render_chain_view(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_draw_floating_menu(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_draw_popup_toast(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_draw_hold_overlay(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_custom_present(const ui_custom_home_state_t *st, bool force_full);
uint16_t *ui_custom_framebuffer(void);          /* the SDRAM backbuffer the screens render into */
void ui_custom_flush(bool force_full);          /* push the changed 8-line bands of it to the panel */

/* Firmware state adapter and overlay controllers (ui_home_custom_adapter.c) */
bool ui_custom_handles_view(int page, int mode, int ppage);
void ui_custom_adapter_build(const ui_fw_view_t *fw, ui_custom_home_state_t *out);
void ui_custom_adapter_render(const ui_fw_view_t *fw, bool force_full);
void ui_custom_adapter_notify_msg(const char *a, const char *b);
void ui_custom_trigger_toast(const char *text, uint8_t level, uint8_t ticks);
void ui_custom_set_hold_overlay(uint8_t pct, const char *label);
void ui_custom_set_floating_menu(bool open, uint8_t idx);
void ui_custom_force_theme(int idx); /* -1: follow firmware ui_theme, >= 0: override theme index */
uint8_t ui_custom_get_style(void);
void ui_custom_set_style(uint8_t idx);
void ui_custom_force_style(int idx);
void ui_custom_get_chrome(bool *is_tiny, int8_t *bat_pct);
