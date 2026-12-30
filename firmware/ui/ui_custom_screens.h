/* The New Interface's screens other than Home and the chain (ui_custom_screens.c):
 *   - a page (a block, the looper, the drums, the mixer): a panel when it has one, then its controls as cards
 *     (2 x 2; 3 x 2 without a panel and with more than 4);
 *   - an EQ: the response, its bands and the band's controls, or a graphic EQ's sliders;
 *   - rows (Settings, lists, pickers), the name page, the tuner;
 * and what they share with ui_home_custom.c. */
#pragma once

#include "ui_home_custom.h"

#define UI_SCR_MAX_PARAMS 6     /* cards on a page: 3 x 2 */
#define UI_SCR_MAX_ROWS   6     /* rows visible on Settings, lists, pickers */
#define UI_SCR_NAME_LEN   23    /* a preset's name */

void ui_render_performance_home(uint16_t *fb, const struct oss_desc *st, const ui_custom_theme_t *t);
void ui_render_chain_view(uint16_t *fb, const struct oss_desc *st, const ui_custom_theme_t *t);
void ui_draw_floating_menu(uint16_t *fb, const struct oss_desc *st, const ui_custom_theme_t *t);
void ui_render_screen(uint16_t *fb, const struct oss_desc *d, const ui_custom_theme_t *t);
void ui_render_tuner(uint16_t *fb, const struct oss_desc *d, const ui_custom_theme_t *t);

/* Shared primitives from ui_home_custom.c */
char *c_put(char *o, const char *s);
char *c_put_u(char *o, uint32_t v);
char *c_put_pad2(char *o, uint32_t v);
int c_strlen(const char *s);
char *c_dsp(char *o, uint16_t tenths, bool one);   /* a block's share of the DSP: "12%"; one: "2.4%" below 10; returns o */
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
void fb_draw_text(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale);
int fb_measure_text(const char *s, int scale);
void fb_draw_text_centered(uint16_t *fb, int cx, int y, const char *s, uint16_t c, int scale);
void fb_draw_aa_max(uint16_t *fb, int x, int y, const char *s, uint16_t fg, const struct oss_font *f, int max_px);
void fb_draw_aa(uint16_t *fb, int x, int y, const char *s, uint16_t fg, const struct oss_font *f);
int fb_measure_aa(const char *s, const struct oss_font *f);
void fb_draw_aa_centered(uint16_t *fb, int cx, int y, const char *s, uint16_t fg, const struct oss_font *f);
int fb_aa_vcenter_y(int by, int bh, const struct oss_font *f);
void fb_scanlines(uint16_t *fb);
void fb_dim_screen(uint16_t *fb, bool is_light);
void draw_top_bar_frame(uint16_t *fb, const ui_custom_theme_t *t);
void draw_bottom_hint(uint16_t *fb, const ui_custom_theme_t *t, const char *txt);
void fb_box_text(uint16_t *fb, int x, int y, int w, int h, const char *s, uint16_t fg, const struct oss_font *f);
void fb_meter(uint16_t *fb, int x, int y, int len, int th, bool vert, const struct oss_meter *m, const ui_custom_theme_t *t);
void fb_dial(uint16_t *fb, int cx, int cy, int R, int pct, int p0, uint16_t arc, const ui_custom_theme_t *t);
int draw_battery(uint16_t *fb, const struct oss_head *s, const ui_custom_theme_t *t);
int draw_connected(uint16_t *fb, const struct oss_head *s, const ui_custom_theme_t *t, int xl, int xr);
uint16_t ink_on(const ui_custom_theme_t *t);
int draw_dsp_text(uint16_t *fb, int x, int xr, uint8_t load, const ui_custom_theme_t *t);
