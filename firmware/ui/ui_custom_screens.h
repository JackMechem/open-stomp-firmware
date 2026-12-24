/* Custom pixel-crisp RGB565 renderer for all remaining screens (320x240), matching the exact
 * geometry, colours and layout of the 6 reference screens:
 *   1. Block Edit (NAM Amp 2x3 grid / IR Cab filter curve + 2x2 grid / generic blocks)
 *   2. Parametric EQ (frequency response curve + 4 band pills + 3 FREQ/GAIN/Q cards with bipolar bar)
 *   3. Chromatic Tuner (6x note + 21-segment cents meter + 6 string pills)
 *   4. Looper & Drums (looper card with progress/playhead + UNDO/REDO/CLEAR + drum 4-beat card)
 *   5. Mixer & Audio I/O (28-segment L/R VU meters with peak hold + 2x2 channel cards)
 *   6. Preset & Settings (4-tab pill row + 6 rows + 2px right scrollbar)
 * Plus Preset Load/Save lists, Name page and Splash in the same pixel-crisp style. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui_home_custom.h"

#define UI_SCR_MAX_PARAMS 6     /* 2x3 grid per page on Block Edit */
#define UI_SCR_MAX_ROWS   6     /* 6 rows visible on Settings / Lists / Pickers */
#define UI_SCR_EQ_PTS     152   /* EQ response curve samples across 308 px (step 2 px) */
#define UI_SCR_EQ_BANDS   4
#define UI_SCR_NAME_LEN   23    /* presets.h PRESET_NAME - 1 */

enum ui_scr_kind {
    UI_SCR_NONE = 0,
    UI_SCR_BLOCK,       /* Screen 1: Amp / Generic 2x3 grid, or IR Cab curve + 2x2 grid */
    UI_SCR_EQ,          /* Screen 2: Parametric EQ curve + 4 band pills + 3 cards */
    UI_SCR_LOOPER_DRUM, /* Screen 4: Looper + Drum Machine */
    UI_SCR_MIXER,       /* Screen 5: Stereo L/R 28-seg VU + 2x2 channel cards */
    UI_SCR_SETTINGS,    /* Screen 6: 4 tabs + 6 rows + 2px scrollbar */
    UI_SCR_LIST,        /* Preset Load / Save list (6 crisp rows) */
    UI_SCR_PICK,        /* Picker list (6 crisp rows) */
    UI_SCR_NAME_PAGE    /* Preset Name editor */
};

typedef struct {
    char label[16];
    char value[16];
    char badge[6];      /* optional amber badge ("EXP", "SC", etc.) */
    uint8_t pct;        /* 0..100 */
    bool selected;
    bool editing;
    bool readonly;
    bool is_remove;
    bool valid;
} ui_scr_param_t;

typedef struct {
    char key[28];
    char value[24];
    char num[4];        /* "04", "U" for list items */
    bool selected;
    bool editing;
    bool current;       /* active preset / active picker choice */
    bool dimmed;
    bool is_remove;
} ui_scr_row_t;

typedef struct {
    uint8_t kind;               /* enum ui_scr_kind */
    uint8_t theme_idx;          /* enum ui_custom_theme_id */
    bool is_tiny_stomp;
    bool back_sel;
    bool on_sel;                /* ON / BYP pill highlighted */
    bool sub_sel;               /* Top bar model/type selector highlighted */
    bool rm_sel;                /* Remove-from-chain highlighted (e.g. EQ) */

    /* Shared Top Bar & Status */
    char top_pill[12];          /* "AMP", "CAB", "EQ", "LOOP+DRUM", "MIXER", "SETTINGS"... */
    uint16_t top_pill_color;
    char top_sub[28];           /* "NAM: JCM 800", "IR: 1960A 4x12", "PARAMETRIC 4-B", "SYSTEM" */
    uint8_t dsp_load;
    bool dsp_show;
    bool bt_connected;
    bool usb_connected;
    int8_t battery_pct;
    bool battery_charging;
    uint16_t bpm;

    /* Block status & theme colours */
    uint16_t cat_fg;
    uint16_t cat_bg;
    bool has_on;
    bool block_active;
    bool is_cab_mode;           /* Screen 1: true = IR Cab curve + 2x2, false = 2x3 grid */
    bool has_amp_cab_toggle;    /* Screen 1: show AMP|CAB pill */
    char amp_cab_label[10];     /* "AMP|CAB" or "CAB|AMP" */
    bool has_model_row;         /* Screen 1: prominent type/model selector row below top bar */
    char model_lbl[12];         /* e.g. "TYPE", "MODEL", "IR" */
    char model_val[28];         /* e.g. "RED COMP", "JCM800" */

    /* Screen 1: Block Edit params (up to 6 visible per page) */
    ui_scr_param_t params[UI_SCR_MAX_PARAMS];
    uint8_t nparams;
    uint8_t param_page;
    uint8_t param_pages;
    uint16_t lcut_hz;
    uint8_t hcut_khz_x10;       /* e.g. 65 = 6.5 kHz */

    /* Screen 2: Parametric EQ */
    int16_t eq_curve_y[UI_SCR_EQ_PTS]; /* pixel Y in [32..120], mid = 76 */
    uint8_t eq_band_x[UI_SCR_EQ_BANDS];
    int16_t eq_band_y[UI_SCR_EQ_BANDS];
    char eq_band_tags[UI_SCR_EQ_BANDS][10];
    uint8_t eq_band;            /* 0..3 */
    uint8_t eq_param_sel;       /* 0: FREQ, 1: GAIN, 2: Q, 0xFF: none */
    char eq_vals[3][10];        /* formatted FREQ, GAIN, Q */
    uint8_t eq_pcts[3];         /* 0..100; GAIN maps 0..100 around 50 = 0 dB */
    int8_t eq_gain_norm;        /* -100..+100 for bipolar bar */

    /* Screen 4: Looper & Drums */
    uint8_t lp_state;           /* 0 empty, 1 rec, 2 play, 3 dub, 4 stopped, 5 armed */
    bool lp_post;               /* POST vs PRE */
    uint16_t lp_cur_tenths;
    uint16_t lp_max_secs;
    uint8_t lp_pos_pct;         /* 0..100 */
    uint8_t lp_lvl_pct;         /* 0..100 */
    uint8_t lp_layers;
    bool dr_run;
    uint8_t dr_pat_idx;         /* 1..15 */
    uint8_t dr_pat_total;
    char dr_pat_name[18];
    uint8_t dr_beat;            /* 0..3 */
    uint8_t dr_vol_pct;         /* 0..100 */
    bool is_drums_page;
    bool ld_editing;
    uint8_t ld_focus;           /* 0:none, 1:lp_on, 2:lp_lvl, 3:lp_pos, 4:lp_extra, 5:dr_on, 6:dr_pat, 7:dr_bpm, 8:dr_vol, 9:dr_extra */
    char ld_extra_lbl[18];
    char ld_extra_val[14];

    /* Screen 5: Mixer & Audio I/O */
    bool mix_stereo;
    bool mix_usb_wet;
    uint8_t mix_vu_l;           /* 0..28 segments */
    uint8_t mix_vu_r;           /* 0..28 segments */
    uint8_t mix_pk_l;           /* 0..27 */
    uint8_t mix_pk_r;           /* 0..27 */

    /* Screen 6 / Lists / Pickers */
    char tabs[4][10];
    uint8_t ntabs;
    uint8_t active_tab;
    bool show_save_pill;
    ui_scr_row_t rows[UI_SCR_MAX_ROWS];
    uint8_t nrows;
    uint16_t sel_row;
    uint16_t total_rows;
    uint16_t top_row;

    /* Name page */
    char nm[UI_SCR_NAME_LEN + 1];
    uint8_t nm_cur;
    uint8_t nm_len;

    /* Bottom Hint & Transient Popup */
    char hint[56];
    char popup_text[40];
    uint8_t popup_level;
} ui_scr_t;

typedef struct {
    bool valid;
    bool live;
    bool mute;
    char note[4];               /* "E", "A", "F#", etc. */
    int16_t cents;              /* -50..+50 */
    uint16_t hz_x10;            /* 1100 = 110.0 Hz */
    uint16_t a4_hz;             /* 440 */
    uint8_t string_idx;         /* 0..5 (E2..E4) */
    uint8_t theme_idx;
    bool is_tiny_stomp;
    int8_t battery_pct;
} ui_custom_tuner_t;

/* Pure RGB565 rendering routines (ui_custom_screens.c) */
void ui_render_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t);
void ui_render_tuner(uint16_t *fb, const ui_custom_tuner_t *tn, const ui_custom_theme_t *t);
void ui_render_splash(uint16_t *fb, const char *line, const ui_custom_theme_t *t);

void ui_custom_screen_present(const ui_scr_t *s, bool force_full);
void ui_custom_tuner_present(const ui_custom_tuner_t *tn, bool force_full);
void ui_custom_splash_present(const char *line, uint8_t theme_idx);
void ui_custom_qsave_present(uint8_t sel, int slot, const char *name, uint8_t theme_idx);

/* Adapter helpers (ui_home_custom_adapter.c) */
struct ui_theme;
uint8_t ui_custom_theme_of(const struct ui_theme *t);
void ui_custom_block_look(const ui_fw_view_t *fw, int b, uint16_t *color, uint16_t *bg, uint8_t *icon);

/* Shared primitives from ui_home_custom.c */
#include "lcd.h"
char *c_put(char *o, const char *s);
char *c_put_u(char *o, uint32_t v);
char *c_put_pad2(char *o, uint32_t v);
int c_strlen(const char *s);
void fb_px(uint16_t *fb, int x, int y, uint16_t c);
void fb_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c);
void fb_hline(uint16_t *fb, int x, int y, int w, uint16_t c);
void fb_vline(uint16_t *fb, int x, int y, int h, uint16_t c);
void fb_fill_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c);
void fb_draw_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c, int thick);
void fb_rbox_aa(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c);
void fb_rframe_aa(uint16_t *fb, int x, int y, int w, int h, int r, int thick, uint16_t edge, uint16_t bg);
uint16_t blend565(uint16_t dst, uint16_t src, int alpha256);
void fb_glass_panel(uint16_t *fb, int x, int y, int w, int h, int r,
                    uint16_t tint, int alpha, bool bright_rim, bool focus_ring, uint16_t acc);
void ui_style_backdrop(uint16_t *fb, const ui_custom_theme_t *t);
void fb_card_box(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t fill, uint16_t edge, int thick);
void fb_draw_text_max(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale, int max_px);
void fb_draw_text(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale);
int fb_measure_text(const char *s, int scale);
void fb_draw_text_centered(uint16_t *fb, int cx, int y, const char *s, uint16_t c, int scale);
void fb_draw_aa_max(uint16_t *fb, int x, int y, const char *s, uint16_t fg, const struct lcd_font *f, int max_px);
void fb_draw_aa(uint16_t *fb, int x, int y, const char *s, uint16_t fg, const struct lcd_font *f);
int fb_measure_aa(const char *s, const struct lcd_font *f);
void fb_draw_aa_centered(uint16_t *fb, int cx, int y, const char *s, uint16_t fg, const struct lcd_font *f);
int fb_aa_vcenter_y(int by, int bh, const struct lcd_font *f);
void fb_draw_icon8(uint16_t *fb, int x, int y, const uint8_t rows[8], uint16_t c);
void fb_draw_battery_big(uint16_t *fb, int x, int y, int8_t pct, bool chg, const ui_custom_theme_t *t);
void fb_scanlines(uint16_t *fb);
void fb_dim_screen(uint16_t *fb, bool is_light);
void draw_top_bar_frame(uint16_t *fb, const ui_custom_theme_t *t);
void draw_bottom_hint(uint16_t *fb, const ui_custom_theme_t *t, const char *txt);
int draw_dsp_text(uint16_t *fb, int x, uint8_t load, const ui_custom_theme_t *t, bool center);
uint16_t dsp_load_color(uint8_t load, const ui_custom_theme_t *t);
uint16_t *ui_custom_framebuffer(void);
void ui_custom_flush(bool force_full);
extern const uint8_t icon8_bat[8];
