/* The custom UI's screens other than Home and the chain (320x240), from a snapshot of ui.c's state:
 *   - a page (a block, the looper, the drums, the mixer): a panel when it has one, then its controls as cards
 *     (2 x 2; 3 x 2 without a panel and with more than 4);
 *   - an EQ: the response, its bands and the band's controls, or a graphic EQ's sliders;
 *   - rows (Settings, lists, pickers), the name page, the tuner, the splash. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui_home_custom.h"

#define UI_SCR_MAX_PARAMS 6     /* 2x3 grid per page on Block Edit */
#define UI_SCR_MAX_ROWS   6     /* 6 rows visible on Settings / Lists / Pickers */
#define UI_SCR_EQ_PTS     152   /* EQ response curve samples across 308 px (step 2 px) */
#define UI_SCR_EQ_BANDS   10    /* (graphic; the parametric one has 7) */
#define UI_SCR_NAME_LEN   23    /* presets.h PRESET_NAME - 1 */

enum ui_scr_kind {
    UI_SCR_NONE = 0,
    UI_SCR_BLOCK,       /* a page: a panel (enum ui_scr_panel), cards */
    UI_SCR_EQ,          /* an EQ with a response curve */
    UI_SCR_SETTINGS,    /* Screen 6: 4 tabs + 6 rows + 2px scrollbar */
    UI_SCR_LIST,        /* Preset Load / Save list (6 crisp rows) */
    UI_SCR_PICK,        /* Picker list (6 crisp rows) */
    UI_SCR_NAME_PAGE    /* Preset Name editor */
};

enum ui_scr_panel { UI_SCR_P_NONE, UI_SCR_P_CAB, UI_SCR_P_LOOPER, UI_SCR_P_DRUMS, UI_SCR_P_MIXER };

typedef struct {
    char label[18];
    char value[20];
    uint8_t pct;        /* 0..100 */
    bool bar;           /* a slider: its bar shows */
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
    bool head;          /* a heading */
    bool danger;        /* it deletes something: in red */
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
    uint8_t panel;              /* enum ui_scr_panel */
    bool has_model_row;         /* the type / model on a row of its own */
    char model_lbl[12];         /* "TYPE", "MODEL", "IR" */
    char model_val[28];

    ui_scr_param_t params[UI_SCR_MAX_PARAMS];   /* the cards of this page of them (an EQ's: the band's) */
    uint8_t nparams;
    bool wide;                  /* 2 x 2 (else 3 x 2) */

    /* a cab: its cuts */
    int16_t cut_x[2];           /* 0..288, log frequency; -1: off */
    char cut_txt[2][10];

    /* an EQ */
    ui_scr_param_t hdr[3];      /* its Type, Preset, Level */
    uint8_t nhdr;
    bool eq_graphic;
    uint8_t eq_n, eq_band;      /* its bands, the one shown */
    bool eq_in;                 /* the knob is on that band */
    int16_t eq_curve_y[UI_SCR_EQ_PTS];
    int16_t eq_x[UI_SCR_EQ_BANDS];
    char eq_tag[UI_SCR_EQ_BANDS][8];
    char eq_val[UI_SCR_EQ_BANDS][8];   /* graphic: its dB */
    uint8_t eq_pct[UI_SCR_EQ_BANDS];

    /* the looper, the drums */
    uint8_t lp_state;           /* 0 empty, 1 rec, 2 play, 3 dub, 4 stopped, 5 armed */
    uint8_t lp_pos;             /* 0..255 */
    uint16_t lp_tenths, lp_max;
    uint16_t lp_gen;            /* (the waveform changed) */
    const uint8_t *lp_peak;
    uint16_t lp_npeak;
    char lp_fs[48];             /* what the footswitches do in Looper mode; empty: another mode */
    bool dr_run;
    uint8_t dr_beat, dr_beats;
    char dr_name[20];

    /* the mixer's meters (out, USB): 0..28 lit, the peak */
    uint8_t mtr[2], mtr_pk[2];

    /* Screen 6 / Lists / Pickers */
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
    char hint[112];

    char popup_text[48];
    uint8_t popup_level;
    uint8_t hold_pct;
    char hold_label[20];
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
void ui_custom_qsave_present(uint8_t sel, int n, int slot, const char *name, uint8_t theme_idx);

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
void fb_draw_rle_aa(uint16_t *fb, int x, int y, const char *s, uint16_t fg, const struct lcd_font *f, int max_px);
void fb_dim_screen(uint16_t *fb, bool is_light);
void draw_top_bar_frame(uint16_t *fb, const ui_custom_theme_t *t);
void draw_bottom_hint(uint16_t *fb, const ui_custom_theme_t *t, const char *txt);
uint16_t ink_on(const ui_custom_theme_t *t);
int draw_dsp_text(uint16_t *fb, int x, uint8_t load, const ui_custom_theme_t *t, bool center);
uint16_t dsp_load_color(uint8_t load, const ui_custom_theme_t *t);
uint16_t *ui_custom_framebuffer(void);
void ui_custom_flush(bool force_full);
extern const uint8_t icon8_bat[8];
