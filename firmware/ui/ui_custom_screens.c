/* The custom UI's screens (ui_custom_screens.h). Integer arithmetic, no heap, no libc; in .res (UI_CUSTOM_*). */
#include "ui_custom_screens.h"

/* ---- Integer primitives ------------------------------------------------------------------------ */
UI_CUSTOM_FN static int i_abs(int v) { return v < 0 ? -v : v; }

UI_CUSTOM_FN static void fb_draw_line(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t c)
{
    int dx = i_abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -i_abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        fb_px(fb, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

UI_CUSTOM_COLD static void fb_draw_pill(uint16_t *fb, int x, int y, int w, int h, const char *s,
                                         uint16_t fill, uint16_t edge, uint16_t ink)
{
    uint8_t sty = ui_custom_get_style();
    int r = (sty == UI_CSTYLE_BRUTAL) ? 0 : (sty == UI_CSTYLE_SOFT || sty == UI_CSTYLE_GLASS) ? (h / 2) : 3;
    if (edge != fill)
        fb_card_box(fb, x, y, w, h, r, fill, edge, 1);
    else if (sty == UI_CSTYLE_SOFT)
        fb_rbox_aa(fb, x, y, w, h, r, fill);
    else if (sty == UI_CSTYLE_GLASS)
        fb_glass_panel(fb, x, y, w, h, r, fill, 235, true, false, fill);
    else
        fb_fill_rrect(fb, x, y, w, h, r, fill);
    fb_box_text(fb, x + 2, y, w - 4, h, s, ink, &font_small);
}

#define draw_card_box fb_card_box

UI_CUSTOM_COLD static void draw_bar_pct(uint16_t *fb, int x, int y, int w, int h, uint8_t pct, uint8_t pct0,
                                        uint16_t fg, uint16_t bg)                /* (lit from pct0 to pct) */
{
    int p = pct > 100u ? 100 : (int)pct;
    const int at = (w * p + 50) / 100, from = (w * pct0 + 50) / 100;
    int a = at < from ? at : from, fw = at < from ? from - at : at - from;
    uint8_t sty = ui_custom_get_style();
    if (sty == UI_CSTYLE_GHIBLI && w >= 12) {
        fb_fill_rect(fb, x, y, w, h, bg);
        int seg_step = 6, seg_w = 4;
        int nseg = (w + 2) / seg_step;
        if (nseg < 1) nseg = 1;
        int lo = (nseg * (p < pct0 ? p : pct0) + 50) / 100, hi = (nseg * (p < pct0 ? pct0 : p) + 50) / 100;
        if (p > 0 && hi < 1) hi = 1;
        if (pct0 && hi == lo) lo = hi - 1;                 /* (in the middle: a mark there) */
        for (int i = 0; i < nseg; i++) {
            int sx = x + i * seg_step;
            if (sx + seg_w > x + w) break;
            if (i >= lo && i < hi) fb_fill_rect(fb, sx, y, seg_w, h, fg);
            else fb_px(fb, sx, y, fg);
        }
        return;
    }
    if (sty == UI_CSTYLE_BRUTAL && w >= 12) {
        int my = y + h / 2;
        fb_fill_rect(fb, x, my, w, 2, bg);
        if (fw > 0) fb_fill_rect(fb, x + a, my, fw, 2, fg);
        int hx = x + at - 2;
        if (hx < x) hx = x;
        if (hx > x + w - 4) hx = x + w - 4;
        fb_fill_rect(fb, hx, y, 4, h, fg);
        return;
    }
    int r = (sty == UI_CSTYLE_SOFT || sty == UI_CSTYLE_GLASS) ? (h / 2) : 2;
    if (pct0 && fw < 3) { a = a > 1 ? a - 1 : 0; fw = 3; }     /* (in the middle: a mark there) */
    if (p > 0 && fw < 2) fw = 2;
    if (sty == UI_CSTYLE_SOFT || sty == UI_CSTYLE_GLASS) {
        fb_rbox_aa(fb, x, y, w, h, r, bg);
        if (fw > 0) {
            fb_rbox_aa(fb, x + a, y, fw, h, r, fg);
            if (sty == UI_CSTYLE_GLASS && fw >= 6 && h >= 4)
                fb_hline(fb, x + a + 2, y + 1, fw - 4, UI_RGB565(0xFF, 0xFF, 0xFF));
        }
        return;
    }
    fb_fill_rrect(fb, x, y, w, h, r, bg);
    if (fw > 0) fb_fill_rrect(fb, x + a, y, fw, h, r, fg);
}

/* ---- Shared Top Bar, Mini DSP, Bottom Hint Bar & Popup Toast ----------------------------------- */
/* The top bar: the page's name on its colour, which of its pages, the preset; at the right the battery, a block's switch,
 * then what fits of the DSP load and what is connected. Returns where the room at the right ends. h->flags: its buttons */
UI_CUSTOM_FN static int draw_top_bar(uint16_t *fb, const struct oss_head *h, const struct oss_page *s, const char *title,
                                     const ui_custom_theme_t *t, uint16_t pill_col)
{
    draw_top_bar_frame(fb, t);
    int px = 6;
    if (s && (h->flags & OSS_F_MENU_ICON)) { ui_menu_btn(fb, px, h->flags & OSS_F_MENU_SEL, t); px += 28; }
    if (s && (h->flags & OSS_F_KNOB_ONLY)) { ui_back_btn(fb, px - 2, h->flags & OSS_F_BACK_SEL, t); px += 28; }

    int pw = fb_measure_aa(title, &font_small) + 12;
    fb_draw_pill(fb, px, 5, pw, 19, title, pill_col, pill_col, ink_on(t));
    px += pw + 6;
    for (int i = 0; i < 2 && s; i++) {
        const char *x = i ? s->preset : s->pages;
        if (!x[0]) continue;
        fb_draw_aa(fb, px, fb_aa_vcenter_y(0, 29, &font_small), x, i ? t->text : t->muted, &font_small);
        px += fb_measure_aa(x, &font_small) + 6;
    }

    if (s && s->dsp && !(s->flags & OSS_G_MODEL)) {        /* the block's share of the DSP: here on a page without a model */
        char v[8];
        fb_draw_aa(fb, px, fb_aa_vcenter_y(0, 29, &font_small), c_dsp(v, s->dsp, true), t->muted, &font_small);
        px += fb_measure_aa(v, &font_small) + 6;
    }

    int xr = draw_battery(fb, h, t);
    if (s && (s->flags & OSS_G_HAS_ON)) {
        const bool on = s->flags & OSS_G_ON, sel = s->flags & OSS_G_ON_SEL;
        fb_draw_pill(fb, xr - 32, 5, 34, 19, on ? "On" : "Off",
                        sel ? t->accent : on ? s->bg : t->surface2,
                        sel ? t->accent : on ? s->color : t->dim,
                        sel ? ink_on(t) : on ? s->color : t->muted);
        xr -= 40;
    }
    if (h->flags & OSS_F_SHOW_DSP) xr = draw_dsp_text(fb, px, xr, h->dsp_load, t);
    return draw_connected(fb, h, t, px, xr);
}

/* ---- A page's controls ------------------------------------------------------------------------- */
/* One of a page's boxes: a name and a value; with a bar, or a dial: at its left with room beside it, else between them */
UI_CUSTOM_COLD static void draw_param_card(uint16_t *fb, const struct oss_param *p, int x, int y, int w, int h,
                                           uint16_t fg, bool active, const ui_custom_theme_t *t)
{
    bool hl = (p->flags & OSS_P_SEL) || (p->flags & OSS_P_EDIT);
    uint16_t fill = !hl ? t->surface : (p->flags & OSS_P_EDIT) ? blend565(t->surface2, t->accent, 64) : t->surface2;
    uint16_t vc = (p->flags & OSS_P_REMOVE) ? t->red : (p->flags & OSS_P_EDIT) ? t->text : !active ? t->muted : t->text;
    draw_card_box(fb, x, y, w, h, 5, fill,
                  !hl ? t->border : (p->flags & OSS_P_REMOVE) ? t->red : t->accent, hl ? 2 : 1);
    if ((p->flags & OSS_P_METER)) { fb_meter(fb, x + 8, y + h - 5, w - 16, 2, false, &p->meter, t); h -= 4; }
    if (!active) fg = t->dim;
    const struct oss_font *f = &font_small;
    if ((p->flags & OSS_P_DIAL) && w >= 140) {
        int R = (h - 10) / 2;
        if (R > 22) R = 22;
        fb_dial(fb, x + 9 + R, y + h / 2 + 1, R, p->pct, p->pct0, fg, t);
        x += 2 * R + 11; w -= 2 * R + 11;
    } else if ((p->flags & OSS_P_DIAL)) {
        int R = (h - 38) / 2;
        if (R > 22) R = 22;
        fb_dial(fb, x + w / 2, y + 21 + R, R, p->pct, p->pct0, fg, t);
        fb_box_text(fb, x + 5, y + 3, w - 10, 17, p->label, t->muted, f);
        fb_box_text(fb, x + 5, y + h - 19, w - 10, 17, p->value, vc, f);
        return;
    }
    int by = y + h - 12, vy = y + 19, vh = ((p->flags & OSS_P_BAR) && !(p->flags & OSS_P_DIAL) ? by : y + h - 4) - vy;
    if (vh < 16) {                                         /* (low: the value on the label's line) */
        int lw = fb_measure_aa(p->label, f), vw = fb_measure_aa(p->value, f);
        if (lw > (w - 24) * 2 / 3) lw = (w - 24) * 2 / 3;
        if (vw > w - 24 - lw) vw = w - 24 - lw;
        fb_draw_aa_max(fb, x + 8, y + 3, p->label, t->muted, f, lw);
        fb_draw_aa_max(fb, x + w - 8 - vw, y + 3, p->value, vc, f, vw);
    } else {
        fb_draw_aa_max(fb, x + 8, y + 3, p->label, t->muted, f, w - 14);
        if (vh >= 20 && fb_measure_aa(p->value, &font_body) <= w - 14) f = &font_body;
        if (vh >= 26 && fb_measure_aa(p->value, &font_title) <= w - 14) f = &font_title;
        if ((p->flags & OSS_P_DIAL)) fb_draw_aa_max(fb, x + 8, fb_aa_vcenter_y(vy, vh, f), p->value, vc, f, w - 14);
        else fb_box_text(fb, x + 6, vy, w - 12, vh, p->value, vc, f);
    }
    if ((p->flags & OSS_P_BAR) && !(p->flags & OSS_P_DIAL)) draw_bar_pct(fb, x + 8, by, w - 16, 6, p->pct, p->pct0, fg, hl ? t->bg : t->surface2);
}

UI_CUSTOM_FN static int at_freq(int x, int w) { return (x * w + OSS_FREQ / 2) / OSS_FREQ; }   /* a place on an axis w long */
UI_CUSTOM_COLD static void draw_cab_panel(uint16_t *fb, const struct oss_page *s, int y, int h, bool active, const ui_custom_theme_t *t)
{
    const int x0 = 16, x1 = 304, top = y + 24, bot = y + h - 7;
    uint16_t c = active ? s->color : t->dim;
    int lc = s->cut_x[0] < 0 ? x0 : x0 + at_freq(s->cut_x[0], 288), hc = s->cut_x[1] < 0 ? x1 : x0 + at_freq(s->cut_x[1], 288);
    if (hc < lc) hc = lc;
    int py = bot;
    for (int x = x0; x <= x1; x++) {
        int d = x < lc ? lc - x : x > hc ? x - hc : 0;
        int cy = top + d * (bot - top) / 22;
        if (cy > bot) cy = bot;
        if (cy < bot) fb_vline(fb, x, cy, bot - cy, active ? s->bg : t->surface2);
        if (x == x0) py = cy;
        fb_draw_line(fb, x > x0 ? x - 1 : x, py, x, cy, c);
        py = cy;
    }
    fb_draw_aa(fb, x0, y + 3, "Low Cut", t->muted, &font_small);
    fb_draw_aa(fb, x0 + fb_measure_aa("Low Cut ", &font_small), y + 3, s->cut[0], t->text, &font_small);
    int vw = fb_measure_aa(s->cut[1], &font_small);
    fb_draw_aa(fb, x1 - vw, y + 3, s->cut[1], t->text, &font_small);
    fb_draw_aa(fb, x1 - vw - fb_measure_aa("High Cut ", &font_small), y + 3, "High Cut", t->muted, &font_small);
}

static char *put_time(char *o, uint32_t tenths, bool frac)
{
    uint32_t sec = tenths / 10u;
    o = c_put_u(o, sec / 60u);
    *o++ = ':';
    o = c_put_pad2(o, sec % 60u);
    if (frac) { *o++ = '.'; o = c_put_u(o, tenths % 10u); }
    *o = '\0';
    return o;
}

UI_CUSTOM_COLD static void draw_looper_panel(uint16_t *fb, const struct oss_page *s, int y, int h, const ui_custom_theme_t *t)
{
    char buf[24];
    int st = s->lp_state % 6;
    uint16_t c = st == 1 || st == 5 ? t->red : st == 2 ? t->green : st == 3 ? t->warn : t->muted;
    fb_draw_aa(fb, 16, fb_aa_vcenter_y(y + 4, 22, &font_body), s->text, c, &font_body);
    put_time(c_put(put_time(buf, s->lp_tenths, true), " / "), s->lp_max * 10u, false);
    fb_draw_aa(fb, 304 - fb_measure_aa(buf, &font_small), fb_aa_vcenter_y(y + 4, 22, &font_small), buf, t->text, &font_small);
    /* the loop's waveform, where it plays */
    const int x0 = 16, w = 288, my = y + (h + 26) / 2, amp = (h - 34) / 2;
    int at = x0 + w * s->lp_pos / 255;
    if (!st) {                                             /* empty: how to begin */
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, my - font_small.height / 2,
                            s->lp_fs[0] ? s->lp_fs : "Turn it on to use the footswitches", t->text, &font_small);
        return;
    }
    fb_hline(fb, x0, my, w, t->dim);
    if (st && s->lp_peaks)
        for (int i = 0; i < w; i += 2) {
            int a = s->peaks[i * s->lp_peaks / w] * amp / 255;
            if (a) fb_vline(fb, x0 + i, my - a, 2 * a + 1, x0 + i <= at || st == 1 ? c : t->muted);
        }
    if (st >= 2 && st != 5) fb_fill_rect(fb, at - 1, my - amp - 1, 2, 2 * amp + 3, t->text);
}

UI_CUSTOM_COLD static void draw_drums_panel(uint16_t *fb, const struct oss_page *s, int bpm, int y, int h, const ui_custom_theme_t *t)
{
    char buf[12];
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(y + 4, 22, &font_body), s->dr_name, t->text, &font_body, 200);
    c_put(c_put_u(buf, (uint32_t)bpm), " BPM");
    fb_draw_aa(fb, 304 - fb_measure_aa(buf, &font_body), fb_aa_vcenter_y(y + 4, 22, &font_body), buf, t->accent, &font_body);
    int n = s->dr_beats ? s->dr_beats : 4, w = (288 - (n - 1) * 6) / n;
    for (int i = 0; i < n; i++) {
        bool on = (s->flags & OSS_G_DRUMS) && i == s->dr_beat;
        int x = 16 + i * (w + 6);
        draw_card_box(fb, x, y + 30, w, h - 38, 4, on ? (i ? t->accent : t->warn) : t->surface2, t->border, 1);
        c_put_u(buf, (uint32_t)i + 1u);
        fb_draw_aa_centered(fb, x + w / 2, fb_aa_vcenter_y(y + 30, h - 38, &font_body), buf, on ? ink_on(t) : t->muted, &font_body);
    }
}

UI_CUSTOM_COLD static void draw_mixer_panel(uint16_t *fb, const struct oss_page *s, int y, int h, const ui_custom_theme_t *t)
{
    static const char *const UI_CUSTOM_RO lbl[2] = {"Out", "USB"};
    static const char *const UI_CUSTOM_RO db[5] = {"-48", "-36", "-24", "-12", "0"};
    for (int m = 0; m < 2; m++) {
        int ry = y + 8 + m * (h - 14) / 3, lit = s->mix[m].lit * 28 / OSS_METER, pk = s->mix[m].peak * 28 / OSS_METER;
        if (pk > 27) pk = 27;
        fb_draw_aa(fb, 14, fb_aa_vcenter_y(ry, 14, &font_small), lbl[m], t->muted, &font_small);
        for (int i = 0; i < 28; i++)                       /* (as the bars elsewhere: yellow from -12, red from -3) */
            fb_fill_rect(fb, 52 + i * 9, ry, 7, 14, i >= lit ? t->surface2 : i >= 26 ? t->red : i >= 21 ? t->warn : t->green);
        if (pk) fb_fill_rect(fb, 57 + pk * 9, ry - 1, 2, 16, t->text);
    }
    for (int i = 0; i < 5; i++) fb_draw_text_centered(fb, 52 + i * 62, y + h - 13, db[i], t->muted, 1);
}

/* Level Meters: the block's input (left) and output, between the top bar and the page */
UI_CUSTOM_COLD static void draw_io_meters(uint16_t *fb, const struct oss_page *s, const ui_custom_theme_t *t)
{
    if (!(s->flags & OSS_G_METERS)) return;
    fb_meter(fb, 8, 30, 149, 2, false, &s->in, t);
    fb_meter(fb, 163, 30, 149, 2, false, &s->out, t);
}

UI_CUSTOM_COLD static void render_page(uint16_t *fb, const struct oss_head *hd, const struct oss_page *s, const ui_custom_theme_t *t)
{
    bool active = !(s->flags & OSS_G_HAS_ON) || (s->flags & OSS_G_ON) || s->panel >= OSS_PANEL_LOOPER;
    draw_top_bar(fb, hd, s, s->title, t, s->color);
    draw_io_meters(fb, s, t);
    int y = 33;
    if ((s->flags & OSS_G_MODEL)) {
        const struct oss_param p = {.flags = s->flags & OSS_G_MODEL_SEL ? OSS_P_SEL : 0};
        draw_param_card(fb, &p, 6, y, 308, 24, s->color, active, t);
        int vx = 14 + fb_measure_aa(s->model_label, &font_small) + 10;
        const struct oss_font *f = fb_measure_aa(s->model, &font_body) <= 294 - vx ? &font_body : &font_small;
        fb_draw_aa(fb, 14, fb_aa_vcenter_y(y, 24, &font_small), s->model_label, t->muted, &font_small);
        int vr = 294;
        if (s->dsp) {                                      /* the block's share of the DSP */
            char v[12];
            c_dsp(c_put(v, "DSP "), s->dsp, true);
            vr -= fb_measure_aa(v, &font_small);
            fb_draw_aa(fb, vr, fb_aa_vcenter_y(y, 24, &font_small), v, t->muted, &font_small);
            vr -= 8;
        }
        fb_draw_aa_max(fb, vx, fb_aa_vcenter_y(y, 24, f), s->model, active ? t->text : t->muted, f, vr - vx);
        fb_draw_text(fb, 301, y + 9, ">", (s->flags & OSS_G_MODEL_SEL) ? t->accent : t->muted, 1);
        y += 28;
    }
    if (s->panel) {
        const int h = (s->flags & OSS_G_MODEL) ? 62 : 78;
        draw_card_box(fb, 6, y, 308, h, 5, t->surface, t->border, 1);
        if (s->panel == OSS_PANEL_CAB) draw_cab_panel(fb, s, y, h, active, t);
        else if (s->panel == OSS_PANEL_LOOPER) draw_looper_panel(fb, s, y, h, t);
        else if (s->panel == OSS_PANEL_DRUMS) draw_drums_panel(fb, s, hd->bpm, y, h, t);
        else draw_mixer_panel(fb, s, y, h, t);
        y += h + 5;
    }
    const int nc = (s->flags & OSS_G_WIDE) ? 2 : 3, gap = 5, w = (308 - (nc - 1) * gap) / nc, h = (213 - y - gap) / 2;
    for (int i = 0; i < s->nparams; i++)
        draw_param_card(fb, &s->params[i], 6 + (i % nc) * (w + gap), y + (i / nc) * (h + gap), w, h, s->color, active, t);
    draw_bottom_hint(fb, t, s->hint);
}

/* ---- An EQ --------------------------------------------------------------------------------------- */
UI_CUSTOM_FN static int eq_at(const struct oss_page *s, int i)   /* the response's y: 1.8 pixels a dB */
{
    int d = s->eq_db[i] * 18;
    return 92 - (d + (d < 0 ? -50 : 50)) / 100;
}
#ifdef SHELL_TEST                                          /* (the test build's resource area has no room for it) */
UI_CUSTOM_FAST
#else
UI_CUSTOM_COLD
#endif
static void render_eq(uint16_t *fb, const struct oss_head *hd, const struct oss_page *s, const ui_custom_theme_t *t)
{
    bool active = !(s->flags & OSS_G_HAS_ON) || (s->flags & OSS_G_ON);
    uint16_t c = active ? s->color : t->dim;
    draw_top_bar(fb, hd, s, s->title, t, s->color);
    draw_io_meters(fb, s, t);

    /* its Type, Preset and Level (or: leaving the chain) */
    if ((s->flags & OSS_G_REMOVE_SEL)) {
        draw_card_box(fb, 6, 33, 308, 22, 4, t->surface2, t->red, 2);
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(33, 22, &font_small), "Remove From Chain", t->red, &font_small);
    } else if (s->nhdr) {
        int w = (308 - (s->nhdr - 1) * 4) / s->nhdr;
        for (int i = 0; i < s->nhdr; i++) {
            const struct oss_param *p = &s->hdr[i];
            int x = 6 + i * (w + 4);
            bool hl = (p->flags & OSS_P_SEL);
            draw_card_box(fb, x, 33, w, 22, 4, (p->flags & OSS_P_EDIT) ? blend565(t->surface2, t->accent, 64) : hl ? t->surface2 : t->surface,
                          hl ? t->accent : t->border, hl ? 2 : 1);
            const char *v = p->value;
            uint16_t vc = (p->flags & OSS_P_EDIT) || active ? t->text : t->muted;
            if ((p->flags & OSS_P_BAR)) {                                  /* (Level: its name too) */
                fb_draw_aa(fb, x + 7, fb_aa_vcenter_y(33, 22, &font_small), p->label, t->muted, &font_small);
                fb_draw_aa(fb, x + w - 7 - fb_measure_aa(v, &font_small), fb_aa_vcenter_y(33, 22, &font_small), v, vc, &font_small);
            } else fb_box_text(fb, x + 5, 33, w - 10, 22, v, vc, &font_small);
        }
    }

    if ((s->flags & OSS_G_EQ_GRAPHIC)) {                                   /* sliders, 0 dB in the middle */
        const int y = 59, h = 154, bw = 296 / s->eq_n, top = y + 18, bh = h - 38, mid = top + bh / 2;
        draw_card_box(fb, 6, y, 308, h, 5, t->surface, t->border, 1);
        fb_hline(fb, 12, mid, 296, t->border);
        for (int i = 0; i < s->eq_n; i++) {
            int cx = 12 + i * bw + bw / 2, ky = top + bh - bh * s->eq_pct[i] / 100;
            bool on = (s->flags & OSS_G_EQ_IN) && i == s->eq_band;
            fb_fill_rect(fb, cx - 2, top, 4, bh, t->surface2);
            fb_fill_rect(fb, cx - 2, ky < mid ? ky : mid, 4, i_abs(ky - mid), c);
            if (on) draw_card_box(fb, cx - bw / 2 + 1, y + 3, bw - 2, 12, 2, (s->params[0].flags & OSS_P_EDIT) ? t->accent : t->surface2, t->accent, 1);
            fb_rbox_aa(fb, cx - 8, ky - 4, 16, 8, ui_custom_get_style() == UI_CSTYLE_BRUTAL ? 0 : 3, on ? t->accent : t->text);
            fb_draw_text_centered(fb, cx, y + 6, s->eq_val[i], on && (s->params[0].flags & OSS_P_EDIT) ? ink_on(t) : on ? t->text : t->muted, 1);
            fb_draw_text_centered(fb, cx, y + h - 13, s->eq_tag[i], on ? t->text : t->muted, 1);
        }
        draw_bottom_hint(fb, t, s->hint);
        return;
    }

    /* the response */
    const int gx = 6, gy = 59, gw = 308, gh = 74, mid_y = gy + 33;
    fb_card_box(fb, gx, gy, gw, gh, 5, t->surface, t->border, 1);
    static const int UI_CUSTOM_RO fx[4] = {14 + 68, 14 + 136, 14 + 165, 14 + 224};
    static const char *const UI_CUSTOM_RO fl[4] = {"100", "500", "1K", "4K"};
    for (int i = 0; i < 4; i++) {
        fb_vline(fb, fx[i], gy + 4, gh - 15, t->surface2);
        fb_draw_text_centered(fb, fx[i], gy + gh - 9, fl[i], t->muted, 1);
    }
    fb_hline(fb, gx + 4, mid_y, gw - 8, t->border);
    int py = eq_at(s, 0);
    for (int i = 0; i < OSS_EQ_PTS; i++) {                 /* (a point every 2 pixels) */
        int x = gx + 8 + i * 2, y = eq_at(s, i);
        if (active && y != mid_y) fb_vline(fb, x, y < mid_y ? y : mid_y, i_abs(y - mid_y), s->bg);
        fb_draw_line(fb, i ? x - 2 : x, py, x, y, c);
        py = y;
    }
    for (int i = 0; i < s->eq_n; i++) {
        int x = gx + 8 + at_freq(s->eq_x[i], 290), y = eq_at(s, (x - gx - 8) / 2);
        bool on = i == s->eq_band;
        if (on) fb_fill_rect(fb, x - 5, y - 5, 11, 11, t->text);
        fb_fill_rect(fb, x - 3, y - 3, 7, 7, on ? t->accent : c);
    }

    /* its bands, then the controls of the one chosen */
    const int bw = 308 / s->eq_n;
    for (int i = 0; i < s->eq_n; i++) {
        bool on = i == s->eq_band;
        fb_card_box(fb, 6 + i * bw, 137, bw - 2, 18, 3, on ? ((s->flags & OSS_G_EQ_IN) ? t->accent : t->surface2) : t->surface, on ? t->accent : t->border, 1);
        uint16_t tc = on ? ((s->flags & OSS_G_EQ_IN) ? ink_on(t) : t->text) : t->muted;
        fb_box_text(fb, 6 + i * bw, 137, bw - 2, 18, s->eq_tag[i], tc, &font_small);
    }
    int n = s->nparams ? s->nparams : 1, w = (308 - (n - 1) * 5) / n;
    for (int i = 0; i < s->nparams; i++) draw_param_card(fb, &s->params[i], 6 + i * (w + 5), 159, w, 54, s->color, active, t);
    draw_bottom_hint(fb, t, s->hint);
}

/* ---- The tuner ----------------------------------------------------------------- */
UI_CUSTOM_COLD void ui_render_tuner(uint16_t *fb, const struct oss_desc *d, const ui_custom_theme_t *t)
{
    static const char *const UI_CUSTOM_RO str_lbl[6] = {"E2", "A2", "D3", "G3", "B3", "E4"};
    const struct oss_tuner *tn = &d->u.tuner;
    const bool valid = tn->flags & 1u, mute = tn->flags & 4u;
    char buf[36], *o;

    ui_style_backdrop(fb, t);
    int xr = draw_top_bar(fb, &d->h, 0, "Tuner", t, t->accent);
    c_put(c_put_u(c_put(buf, "A "), tn->a4_hz ? tn->a4_hz : 440u), " Hz");
    fb_draw_aa(fb, 64, fb_aa_vcenter_y(0, 29, &font_small), buf, t->text, &font_small);
    const uint16_t mc = mute ? t->red : t->green;      /* what comes out meanwhile */
    fb_draw_pill(fb, xr - 58, 5, 60, 19, mute ? "Muted" : "Dry (DI)", blend565(t->surface, mc, 40), mc, mc);

    int cents = tn->cents;
    if (cents < -50) cents = -50;
    if (cents > 50) cents = 50;
    bool in_tune = valid && i_abs(cents) <= 2;
    bool close_tune = valid && i_abs(cents) <= 12;
    uint16_t note_col = !valid ? t->muted
                      : (in_tune ? t->green : (close_tune ? t->warn : t->red));

    /* Giant 6x centered note letter */
    fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 38, valid && tn->note[0] ? tn->note : "--", note_col, 6);

    if (valid) {
        if (in_tune) {
            fb_draw_text(fb, 98, 52, "[", t->green, 3);
            fb_draw_text(fb, 206, 52, "]", t->green, 3);
        } else if (cents < 0) {
            fb_draw_text(fb, 58, 54, ">>>", note_col, 2);
        } else {
            fb_draw_text(fb, 226, 54, "<<<", note_col, 2);
        }
    }

    /* Numeric cents + Hz readout */
    if (!valid) {
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 98, "Play a Note", t->muted, &font_small);
    } else {
        o = buf;
        if (in_tune) {
            o = c_put(o, "In Tune  |  ");
        } else {
            if (cents > 0) *o++ = '+';
            else { *o++ = '-'; }
            o = c_put_u(o, (uint32_t)i_abs(cents));
            o = c_put(o, " cents  |  ");
        }
        o = c_put_u(o, tn->hz_x10 / 10u);
        *o++ = '.';
        o = c_put_u(o, tn->hz_x10 % 10u);
        c_put(o, " Hz");
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 98, buf, in_tune ? t->green : t->text, &font_small);
    }

    /* 21-Segment High-Contrast Cents Meter (y = 124..160) */
    const int bars = 21, bw = 10, bgap = 4;
    const int total_w = bars * bw + (bars - 1) * bgap;
    const int mx0 = (UI_CUSTOM_W - total_w) / 2;
    const int active_idx = ((cents + 50) * (bars - 1) + 50) / 100;
    const int center_idx = 10;

    for (int i = 0; i < bars; i++) {
        int bx = mx0 + i * (bw + bgap);
        bool is_center = (i == center_idx);
        int bh = is_center ? 36 : 24;
        int by = is_center ? 124 : 130;

        bool lit = false;
        if (valid) {
            if (in_tune && is_center) lit = true;
            else if (!in_tune) {
                if (cents < 0 && i >= active_idx && i <= center_idx) lit = true;
                if (cents > 0 && i <= active_idx && i >= center_idx) lit = true;
            }
        }
        uint16_t col = t->surface2;
        if (lit) {
            if (is_center) col = in_tune ? t->green : t->text;
            else if (i_abs(i - center_idx) <= 3) col = t->warn;
            else col = t->red;
        }
        fb_fill_rrect(fb, bx, by, bw, bh, 2, col);
        if (is_center && !lit) fb_draw_rrect(fb, bx, by, bw, bh, 2, t->border, 1);
    }

    /* 6 String Reference Pills (y = 178..204) */
    const int sw = 46, sgap = 5, sx0 = 10;
    for (int i = 0; i < 6; i++) {
        int x = sx0 + i * (sw + sgap);
        bool sel = valid && (i == (int)tn->string);
        fb_card_box(fb, x, 178, sw, 26, 4, sel ? t->surface2 : t->surface, sel ? t->accent : t->surface2, sel ? 2 : 1);
        fb_draw_aa_centered(fb, x + sw / 2, fb_aa_vcenter_y(178, 26, &font_small),
                            str_lbl[i], sel ? t->text : t->muted, &font_small);
    }

    draw_bottom_hint(fb, t, "Turn: A4    Press: Mute    Footswitch: Exit");
    if (ui_custom_get_style() == UI_CSTYLE_GHIBLI && !t->is_light) fb_scanlines(fb);
}

/* ---- Rows: Settings, lists, pickers ---------------- */
UI_CUSTOM_FN static void render_rows_screen(uint16_t *fb, const struct oss_head *hd, const struct oss_page *s, const ui_custom_theme_t *t)
{
    draw_top_bar(fb, hd, s, s->title, t, t->accent);
    const bool gh = ui_custom_get_style() == UI_CSTYLE_GHIBLI;
    const int y0 = 34, rh = gh ? 26 : 28, pitch = 30;
    int tot = (int)s->rows;
    bool need_sb = (tot > UI_SCR_MAX_ROWS);

    for (int i = 0; i < (int)s->nrows && i < UI_SCR_MAX_ROWS; i++) {
        const struct oss_row *r = &s->row[i];
        int rx = 6, ry = y0 + i * pitch, rw = need_sb ? 300 : 308;
        bool sel = (r->flags & OSS_R_SEL);
        if ((r->flags & OSS_R_HEAD)) {                                     /* a heading: text and a line, no box */
            fb_draw_aa(fb, rx + 4, fb_aa_vcenter_y(ry + 6, rh - 6, &font_small), r->key, t->accent, &font_small);
            int hx = rx + 12 + fb_measure_aa(r->key, &font_small);
            fb_hline(fb, hx, ry + rh / 2 + 3, rx + rw - hx, t->border);
            continue;
        }
        bool is_open = r->value[0] == '>';
        bool is_on   = r->value[0] == 'O' && r->value[1] == 'n' && !r->value[2];
        bool is_off  = r->value[0] == 'O' && r->value[1] == 'f' && !r->value[3];

        draw_card_box(fb, rx, ry, rw, rh, 4, sel ? t->surface2 : t->surface,
                      (r->flags & OSS_R_EDIT) ? t->accent : (sel ? (r->flags & OSS_R_DANGER) ? t->red : t->accent : ((r->flags & OSS_R_CURRENT) ? t->green : t->border)),
                      (sel || (r->flags & OSS_R_EDIT)) ? 2 : 1);
        if (sel) fb_fill_rect(fb, rx + 1, ry + 3, 3, rh - 6, (r->flags & OSS_R_DANGER) ? t->red : t->accent);
        else if ((r->flags & OSS_R_CURRENT)) fb_fill_rect(fb, rx + 1, ry + 3, 3, rh - 6, t->green);

        int ty = fb_aa_vcenter_y(ry, rh, &font_small);
        int lx = rx + 10;
        if (r->num[0]) {
            fb_draw_aa(fb, lx, ty, r->num, sel ? t->accent : ((r->flags & OSS_R_CURRENT) ? t->green : t->muted), &font_small);
            lx += 26;
        }
        uint16_t kc = (r->flags & OSS_R_DIM) ? t->dim : (r->flags & OSS_R_DANGER) ? t->red : t->text;
        int avail_row = rw - (lx - rx) - 10;
        int pw = 0;
        if (r->value[0] && !is_open) {
            int kw_aa = fb_measure_aa(r->key, &font_small);
            int vw_aa = fb_measure_aa(r->value, &font_small);
            pw = vw_aa + 12;
            if (pw > 158) pw = 158;
            if (kw_aa + pw + 8 > avail_row && avail_row - kw_aa - 8 >= 80)
                pw = avail_row - kw_aa - 8;
        } else if (is_open) {
            pw = 12;
        }
        int vw = r->value[0] ? (pw + 8) : 0;
        int kmax = avail_row - vw;
        fb_draw_aa_max(fb, lx, ty, r->key, kc, &font_small, kmax);

        if (is_open) {
            fb_draw_text(fb, rx + rw - 14, ry + (rh - 7) / 2, ">", sel ? t->accent : t->muted, 1);
        } else if (r->value[0]) {
            int vx = rx + rw - pw - 6;
            uint16_t vc = (r->flags & OSS_R_EDIT) ? ink_on(t) : (r->flags & OSS_R_WARN) ? t->warn : is_on ? t->green : (is_off ? t->muted : ((r->flags & OSS_R_CURRENT) ? t->green : (sel ? t->accent : t->text)));
            uint16_t ve = (r->flags & OSS_R_EDIT) ? t->accent : (r->flags & OSS_R_WARN) ? t->warn : (is_on ? t->green : (sel ? t->accent : t->border));
            draw_card_box(fb, vx, ry + 3, pw, rh - 6, 3, (r->flags & OSS_R_EDIT) ? t->accent : sel ? t->bg : t->surface2, ve, 1);
            fb_box_text(fb, vx + 4, ry + 3, pw - 8, rh - 6, r->value, vc, &font_small);
        } else if ((r->flags & OSS_R_CURRENT)) {
            fb_fill_rrect(fb, rx + rw - 14, ry + (rh - 6) / 2, 6, 6, 2, t->green);
        }
    }

    /* 2px Right Scrollbar Track + Thumb (only when content scrolls) */
    if (need_sb) {
        int sb_y = y0 + 2;
        int sb_h = (UI_SCR_MAX_ROWS * pitch) - 6;
        fb_fill_rect(fb, 311, sb_y, 2, sb_h, t->surface2);
        int th = (sb_h * UI_SCR_MAX_ROWS) / tot;
        if (th < 14) th = 14;
        if (th > sb_h) th = sb_h;
        int max_top = tot - UI_SCR_MAX_ROWS;
        int pos = (int)s->top_row;
        if (pos > max_top) pos = max_top;
        int ty = sb_y + ((sb_h - th) * pos) / max_top;
        fb_fill_rect(fb, 311, ty, 2, th, t->accent);
    }

    draw_bottom_hint(fb, t, s->hint);
}

/* ---- PRESET NAME PAGE -------------------------------------------------------------------------- */
UI_CUSTOM_FN static void render_name_screen(uint16_t *fb, const struct oss_head *hd, const struct oss_page *s, const ui_custom_theme_t *t)
{
    draw_top_bar(fb, hd, s, s->title, t, t->accent);
    draw_card_box(fb, 6, 34, 308, 42, 5, t->surface, t->border, 1);
    fb_draw_aa(fb, 14, 36, "Preset Name", t->muted, &font_small);
    if (s->len > 0) {
        char buf[UI_SCR_NAME_LEN + 1];
        for (int i = 0; i < (int)s->len && i < UI_SCR_NAME_LEN; i++) buf[i] = s->text[i];
        buf[s->len] = '\0';
        fb_draw_aa_max(fb, 14, 52, buf, t->text, &font_body, 292);
    } else {
        fb_draw_aa(fb, 14, 52, "(No Name)", t->dim, &font_body);
    }

    const int step = 13, x0 = (UI_CUSTOM_W - UI_SCR_NAME_LEN * step) / 2 + 1, y = 100;
    for (int i = 0; i < UI_SCR_NAME_LEN; i++) {
        bool cur = (i == (int)s->cursor), used = (i < (int)s->len);
        int cx = x0 + i * step;
        draw_card_box(fb, cx, y, step - 1, 24, 3, cur ? t->accent : (used ? t->surface2 : t->surface),
                      cur ? t->accent : t->border, 1);
        if (s->text[i] != ' ' && s->text[i] != '\0') {
            char ch[2] = {s->text[i], '\0'};
            fb_box_text(fb, cx - 2, y, step + 3, 24, ch, cur ? ink_on(t) : t->text, &font_small);
        }
    }
    /* Crisp up/down indicator triangles around active character */
    int acx = x0 + (int)s->cursor * step + (step - 1) / 2;
    fb_fill_rect(fb, acx,     y - 6, 1, 1, t->accent);
    fb_fill_rect(fb, acx - 1, y - 5, 3, 1, t->accent);
    fb_fill_rect(fb, acx - 2, y - 4, 5, 1, t->accent);
    fb_fill_rect(fb, acx - 2, y + 27, 5, 1, t->accent);
    fb_fill_rect(fb, acx - 1, y + 28, 3, 1, t->accent);
    fb_fill_rect(fb, acx,     y + 29, 1, 1, t->accent);

    fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 152,
                        (hd->flags & OSS_F_KNOB_ONLY) ? "Footswitches: Move    Hold: Store, Delete"
                                         : "Footswitches: Move   SYS: Delete   SAVE: Store",
                        t->muted, &font_small);

    draw_bottom_hint(fb, t, (hd->flags & OSS_F_KNOB_ONLY) ? "Turn: Letter    Press: Next    Hold: Options"
                                              : "Turn: Letter    Press: Next    Home: Back");
}

/* ---- Dispatch ---------------------------------------------------------------------------------- */
UI_CUSTOM_COLD void ui_render_screen(uint16_t *fb, const struct oss_desc *d, const ui_custom_theme_t *t)
{
    const struct oss_head *hd = &d->h;
    const struct oss_page *s = &d->u.page;
    ui_style_backdrop(fb, t);
    switch (hd->kind) {
    case OSS_PAGE: render_page(fb, hd, s, t); break;
    case OSS_EQ:   render_eq(fb, hd, s, t); break;
    case OSS_NAME: render_name_screen(fb, hd, s, t); break;
    default:       render_rows_screen(fb, hd, s, t); break;
    }
    if (hd->hold_pct) ui_draw_strip(fb, t, 212, hd->hold, OSS_MSG_ACCENT, hd->hold_pct);
    else if (hd->msg[0]) ui_draw_strip(fb, t, 212, hd->msg, hd->msg_level, -1);
    if (ui_custom_get_style() == UI_CSTYLE_GHIBLI && !t->is_light) fb_scanlines(fb);
}
