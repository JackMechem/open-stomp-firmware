/* Custom pixel-crisp RGB565 Home & Chain View screens and modal overlays (320x240).
 * Kept completely decoupled from firmware internals so upstream rebases only touch a minimal
 * #ifdef OPENSTOMP_CUSTOM_HOME hook in ui.c and CUSTOM_HOME=1 in Makefile. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui.h"
#include "lcd.h"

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
#define UI_CUSTOM_FAST  __attribute__((noinline))          /* in ITCM: the Homes and what every screen draws with (the
                                                              resource area is full; ITCM keeps its module reserve) */
#define UI_CUSTOM_RO    __attribute__((section(".res.rodata")))
#define UI_CUSTOM_OCRAM __attribute__((section(".ocram"), aligned(4)))
#define UI_CUSTOM_SDRAM __attribute__((section(".sdram"), aligned(8)))
#else
#define UI_CUSTOM_COLD
#define UI_CUSTOM_FN
#define UI_CUSTOM_FAST
#define UI_CUSTOM_RO
#define UI_CUSTOM_OCRAM
#define UI_CUSTOM_SDRAM
#endif

/* the warning colour (a high load, almost in tune, unsaved, waiting), apart from the theme's accent: amber; orange where the
 * accent is amber; darker on light colours */
#define UI_WARN          UI_RGB565(0xF5, 0x9E, 0x0B)
#define UI_WARN_ORANGE   UI_RGB565(0xFF, 0x7A, 0x2E)
#define UI_WARN_BG       UI_RGB565(0x3B, 0x27, 0x06)
#define UI_WARN_LIGHT    UI_RGB565(0x8A, 0x4B, 0x08)
#define UI_WARN_LIGHT_BG UI_RGB565(0xFB, 0xEB, 0xCB)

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
    UI_CTHEME_COUNT           = 20,
    UI_CTHEME_AUTO            = 20   /* Settings > Theme's own colours */
};

enum ui_custom_style_id {
    UI_CSTYLE_AEON   = 0,
    UI_CSTYLE_GHIBLI = 1,
    UI_CSTYLE_BRUTAL = 3,        /* (2: a copy of the original UI; now that UI itself, "new_ui" 0) */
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
    UI_CTOAST_RED,
    UI_CTOAST_MUTED
};

typedef struct {
    const char *name;
    bool is_light;
    bool is_mono;
    uint16_t bg, surface, surface2, border;
    uint16_t accent, warn, warn_bg;
    uint16_t text, muted, dim;
    uint16_t green, red;
} ui_custom_theme_t;

/* what every top bar shows on its right */
typedef struct {
    int8_t pct;                /* the battery: -1 when unknown, else 0..100 */
    uint8_t bat_mode;          /* Settings > Battery: 0 % in the icon, 1 icon, 2 %, 3 icon and % */
    bool charging;
    bool bt, usb;              /* something is connected */
    const char *exp;           /* the expression pedal's slot; NULL: none */
} ui_custom_stat_t;

/* a level meter: the part lit and the peak, 0..UI_CMTR (-48..0 dBFS) */
#define UI_CMTR 120
typedef struct { uint8_t lit, peak; } ui_custom_meter_t;

typedef struct {
    char id[6];      /* "Gate", "OD", "Dly 2": the short name, on Home's strip and the chain view's tiles */
    char name[16];   /* the block's name */
    char model[24];  /* selected model / type / IR */
    char info[16];   /* the tile's second line (Settings > Chain Tiles Show) */
    uint16_t color;  /* its colour, and a tint of it to fill with */
    uint16_t bg;
    uint8_t icon;    /* enum ui_custom_icon_id */
    uint8_t num;     /* a copy's number (0: the only one) */
    uint8_t lane;    /* 0: main chain, 1: Split Row A, 2: Split Row B */
    bool active;
    bool empty;      /* an Amp with no model, a Cab with no IR (active is false then) */
    bool is_post;    /* true when placed after the Split block on the main lane */
    ui_custom_meter_t in, out;
} ui_custom_block_t;

typedef struct {
    char label[28];     /* what a press does: "03 Clean Chorus", "Scene 2", "Delay 2" */
    char st[16];        /* its state after it: "On", a Per Preset job's value */
    uint16_t led_color; /* exact physical footswitch LED colour */
} ui_custom_fs_card_t;

enum ui_custom_chain_focus {
    UI_CF_BLOCK = 0,
    UI_CF_PRESET,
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
    bool preset_edited;
    bool preset_pending;       /* true while ph_pend >= 0 (waiting to load after knob turn) */
    char name[24];             /* the whole preset name */
    /* Settings > Appearance, every style */
    uint8_t name_size;         /* 0 auto (the largest that fits), 1 large, 2 medium */
    const char *edited_txt;    /* the edited mark: "*" or "Edited"; while the saved preset is compared, "Saved"; NULL: none */
    char vol[10];              /* the preset's volume when it isn't 0 dB */
    bool live;                 /* the Performance Home as the Live view */
    char scene_name[4][12];    /* "Solo", or "Scene 2" */
    bool show_bar, show_dsp;   /* the footswitch bar, the DSP load */
    bool names;                /* Settings > Tile Labels: names, not icons */
    uint8_t tiles;             /* Settings > Chain Tiles Show: 2 nothing */
    bool meters;               /* Settings > Level Meters */
    ui_custom_meter_t mtr_out;

    uint16_t bpm;
    uint8_t loop_state;        /* sounding or about to: ui_looper.state 1 recording, 2 playing, 3 overdub, 5 armed; else 0 */
    bool drums_run;
    uint8_t dsp_load;          /* 0..100 % */
    ui_custom_stat_t stat;
    bool is_tiny_stomp;
    bool has_menu_icon;        /* UI_KO_ICON */
    bool has_preset_page;      /* PG != NULL (Gear / Preset Settings stop) */
    bool show_scenes;          /* prefs->scene != 0 */

    uint8_t active_scene;      /* 0..3 */
    uint8_t perf_focus;        /* Performance Home knob stop (0 hidden, 1 preset, 2/3 scenes, 4 gear, 5 menu, 6 chain) */

    bool free_chain;           /* false: FIXED (8 blocks), true: FREE (up to 12 blocks + Split) */
    bool has_split;            /* true when Split routing is active in FREE mode */
    bool split_active;         /* false when Split block is bypassed (rows wait) */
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
    char fs_mode[2][16];       /* over them: the mode; in Looper mode the looper's state and its seconds */
    uint8_t fs_pos;            /* where the loop plays: 1..64; 0: it doesn't */
    uint8_t theme_idx;         /* enum ui_custom_theme_id, UI_CTHEME_AUTO */

    /* Modal & transient RGB565 overlays */
    #define UI_CUSTOM_MENU_ITEMS 11
    bool menu_open;
    uint8_t menu_idx;          /* 0..UI_CUSTOM_MENU_ITEMS-1 */
    char menu_pills[UI_CUSTOM_MENU_ITEMS][14];

    char popup_text[48];       /* empty when hidden */
    uint8_t popup_level;       /* enum ui_custom_toast_level */

    uint8_t hold_pct;          /* 1..100; 0 when hidden */
    char hold_label[24];       /* "Hold: Home", "Hold: Save" */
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
    uint8_t hint;              /* the line about the knob: 1 it changes the preset, 2 it is on something; 0: none */
} ui_fw_view_t;

/* What ui.c works out for both interfaces, for this one's screens (ui_custom_snapshot.inc) */
uint16_t ui_c_color(int b);                    /* block b's colour (the theme's, or its own) */
void ui_c_tile(int b, char *o, int w);         /* what its tile says (Settings > Chain Tiles Show), cut to w */
int ui_c_model(int b, char *o);                /* its type, model or IR; 1: an Amp or a Cab with nothing loaded */
int ui_c_copy(int b);                          /* a copy's number */
void ui_c_value(const struct ui_param *p, char *o);
const char *ui_c_loop(int right);              /* what a press of the looper's footswitches does now */
const char *ui_c_loop_st(void);
int ui_c_step(int dir);                        /* the preset a footswitch goes to */
void ui_c_vol(char *o);                        /* the preset's volume when it isn't 0 dB, else "" */
bool ui_c_meter(int m, ui_custom_meter_t *o);  /* meter m; false: Level Meters is off */
void ui_c_stat(ui_custom_stat_t *o);
uint8_t ui_c_level(const char *msg);           /* a message's enum ui_custom_toast_level: red for what went wrong */
void ui_c_dial_tab(int R, uint8_t *ang, uint8_t *cov);
void ui_c_dial_dir(int a, int *x, int *y);

char *c_put_pad2(char *o, uint32_t v);

/* Pure RGB565 rendering routines (ui_home_custom.c) */
const ui_custom_theme_t *ui_custom_get_theme(uint8_t idx);
uint16_t ui_custom_ink(const ui_custom_theme_t *t, uint16_t c);
uint16_t ui_custom_block_color(const ui_custom_theme_t *t, int b, uint16_t *bg);
void ui_render_performance_home(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_render_chain_view(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_draw_floating_menu(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t);
void ui_menu_btn(uint16_t *fb, int x, bool foc, const ui_custom_theme_t *t);   /* top left on every screen: 24 wide */
void ui_back_btn(uint16_t *fb, int x, bool foc, const ui_custom_theme_t *t);   /* "<<", after it: 26 wide */
void ui_draw_strip(uint16_t *fb, const ui_custom_theme_t *t, int y, const char *txt, uint8_t level, int pct);
void ui_custom_present(const ui_custom_home_state_t *st, bool force_full);
uint16_t *ui_custom_framebuffer(void);          /* the SDRAM backbuffer the screens render into */
void ui_custom_flush(void);                    /* all of it to the panel */
bool ui_custom_pass(int pass, bool force_full);   /* draws a frame: only the bands that changed */
void ui_custom_check_failed(int x, int y);     /* (UI_CUSTOM_CHECK: the preview's) */

/* Firmware state adapter and overlay controllers (ui_home_custom_adapter.c) */
bool ui_custom_handles_view(int page, int mode, int ppage);
void ui_custom_adapter_build(const ui_fw_view_t *fw, ui_custom_home_state_t *out);
void ui_custom_adapter_render(const ui_fw_view_t *fw, bool force_full);
void ui_custom_set_hold_overlay(uint8_t pct, const char *label);
uint8_t ui_custom_hold_pct(void);
const char *ui_custom_hold_label(void);
void ui_custom_force_theme(int idx); /* -1: follow firmware ui_theme, >= 0: override theme index */
uint8_t ui_custom_get_style(void);
void ui_custom_set_style(uint8_t idx);
void ui_custom_force_style(int idx);
void ui_custom_set_font(int choice);                   /* 0 the style's own, 1 pixel, 2 smooth (then ui_set_theme) */
bool ui_custom_pixel_font(void);
void ui_custom_auto_theme(const struct ui_theme *t);   /* Auto's colours: these */
uint8_t ui_custom_theme_idx(void);                     /* the colours in use */
const ui_custom_theme_t *ui_custom_auto(void);
bool ui_custom_fill_theme(struct ui_theme *t);         /* the chosen colours for the screens both interfaces share (Settings);
                                                          false: Auto, t as it is */
