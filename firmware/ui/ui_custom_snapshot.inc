/* Included by ui.c under #ifdef OPENSTOMP_CUSTOM_HOME. Translates every screen besides Home / Chain
 * View into a ui_scr_t and hands it to ui_custom_screen_present(). Placed in .res (UI_COLD). */
#include "ui_custom_screens.h"

UI_COLD static void cs_zero(void *p, unsigned n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--) *b++ = 0;
}

UI_COLD static void cs_copy_up(char *dst, int cap, const char *src)
{
    int i = 0;
    if (src && cap > 0) {
        bool upper = ui_custom_get_style() < UI_CSTYLE_STOCK;   /* (AEON, LOFI) */
        for (; src[i] && i < cap - 1; i++) {
            char c = src[i];
            bool ratio = c == 'x' && i && src[i - 1] >= '0' && src[i - 1] <= '9' && src[i + 1] >= '0' && src[i + 1] <= '9';   /* 4x12 */
            if (upper && c >= 'a' && c <= 'z' && !ratio) c = (char)(c - ('a' - 'A'));
            dst[i] = c;
        }
    }
    if (cap > 0) dst[i] = '\0';
}

UI_COLD static void cs_fmt_param_val(char *dst, int cap, const struct ui_param *p, float v)
{
    char tmp[36];
    fmt_value(tmp, p, v);
    cs_copy_up(dst, cap, tmp);
}

UI_COLD static uint8_t cs_pct(const struct ui_param *p, float v)
{
    float f = frac(p, v);
    int pct = iround(f * 100.0f);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return (uint8_t)pct;
}

UI_COLD static void cs_fill_chrome(ui_scr_t *s)
{
    s->theme_idx = ui_custom_theme_of(&T);
    s->is_tiny_stomp = KO(UI_KO_ON) != 0;
    s->back_sel = back_on() != 0;
    s->dsp_load = (dsp_pct >= 0 && dsp_pct <= 100) ? (uint8_t)dsp_pct : 0u;
    s->dsp_show = PF.show_dsp != 0 && dsp_pct >= 0;
    s->bt_connected = pw.bt != 0;
    s->usb_connected = pw.host != 0;
    s->battery_pct = (int8_t)pw.pct;
    s->battery_charging = pw.charging != 0;
    s->bpm = PF.bpm ? PF.bpm : (DRU.bpm ? DRU.bpm : 120u);
    if (msg_ticks && msg[0]) {
        cs_copy_up(s->popup_text, (int)sizeof(s->popup_text), msg);
        s->popup_level = UI_CTOAST_ACCENT;
    }
    s->hold_pct = ui_custom_hold_pct();
    cs_copy_up(s->hold_label, (int)sizeof(s->hold_label), ui_custom_hold_label());
}

UI_COLD static int cs_same(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
/* a row's own help instead of the knob's hint */
UI_COLD static void cs_help(ui_scr_t *s, const char *h)
{
    int i = 0;
    for (; h[i] && i < (int)sizeof(s->hint) - 1; i++) s->hint[i] = h[i];
    s->hint[i] = 0;
}

/* what the knob does here, for the bottom bar: turning; pressing (press); going back */
UI_COLD static void cs_hint(ui_scr_t *s, const char *press, bool edit)
{
    char *o = s->hint;
    if (edit) { put(o, "TURN: CHANGE    PRESS: DONE"); return; }
    o = put(put(put(o, "TURN: SELECT   PRESS: "), press), "   ");
    put(o, KO(UI_KO_ON) ? "HOLD: BACK" : "HOME: BACK");
}
/* what pressing an action does, from its name: "Save / rename": SAVE */
UI_COLD static const char *cs_act(const char *nm)
{
    static const char *const UI_CUSTOM_RO v[10] = {"SAVE", "COMPARE", "DISCARD", "CLEAR", "DELETE", "RESET", "ADD", "REMOVE", "CANCEL", "START"};
    for (int i = 0; i < 10; i++) {
        int k = 0;
        while (v[i][k] && (nm[k] & 0xDF) == v[i][k]) k++;
        if (!v[i][k] && (!nm[k] || nm[k] == ' ')) return v[i];
    }
    return cs_same(nm, "Chain type") ? "SWITCH" : "OK";
}
/* a button on a page (Learn Normalize) has a value: it is what the button is doing now, and a press stops it */
UI_COLD static const char *cs_run(const struct ui_param *p)
{
    const char *l = p->v ? rlab(p, 0) : 0;
    return l && l[0] ? l : 0;
}
UI_COLD static const char *cs_verb(const struct ui_param *p)
{
    return p->readonly & UI_RO ? "-" : p->fmt == UI_ONOFF ? "SWITCH" : p->fmt == UI_ACTION ? (!p->v ? cs_act(p->name) : cs_run(p) ? "STOP" : "START")
         : p->fmt == UI_GO || (p->fmt == UI_LIST && !PF.list_hold && !LONG_LIST(p)) ? "OPEN" : "EDIT";
}

UI_COLD static void cs_card(ui_scr_param_t *d, const struct ui_param *p, bool selected)
{
    cs_copy_up(d->label, (int)sizeof(d->label), p->name);
    d->selected = selected;
    d->valid = true;
    if (p->fmt == UI_ACTION) {                             /* (no value or range of its own) */
        const char *l = cs_run(p);
        while (l && *l && !(*l >= '0' && *l <= '9')) l++;   /* "Learning 45 %": 45 % and its bar */
        cs_copy_up(d->value, (int)sizeof(d->value), l ? l : "Start");
        d->bar = l != 0;
        for (; l && *l >= '0' && *l <= '9'; l++) d->pct = (uint8_t)(d->pct * 10 + (*l - '0'));
        for (int i = 0; d->label[i]; i++) if (d->label[i] == ' ') d->label[i] = 0;   /* "Learn", beside Normalize: it fits */
        return;
    }
    cs_fmt_param_val(d->value, (int)sizeof(d->value), p, *p->v);
    d->pct = cs_pct(p, *p->v);
    d->bar = is_dialf(p->fmt) || LONG_LIST(p);
    d->editing = selected && editing;
    d->readonly = (p->readonly & UI_RO) != 0;
}

UI_COLD static void cs_fill_eq(ui_scr_t *s, int b, const struct ui_param *prm, int np, int sp)
{
    static uint8_t last;                                   /* the band shown while the knob is on Type, Preset or Level */
    const struct ui_curve *c = B[b].curve;
    s->kind = UI_SCR_EQ;
    cv_init();
    c->response(cv_hz, CV_W, cv_db);
    for (int i = 0; i < UI_SCR_EQ_PTS; i++) {
        float db = cv_db[i < 146 ? i * (CV_W - 1) / 145 : CV_W - 1];
        s->eq_curve_y[i] = (int16_t)(92 - iround((db > 15.0f ? 15.0f : db < -15.0f ? -15.0f : db) * 1.8f));
    }
    float hz = 0.0f;
    uint8_t p0 = 0, p1 = 0, f0 = 0, f1 = 0;
    int first = np, end = 0, n = 0;
    s->eq_graphic = true;
    for (; n < UI_SCR_EQ_BANDS && c->band && c->band(n, &hz, &p0, &p1); n++) {
        if (n == 0) first = p0;
        end = p1 + 1;
        if (p1 != p0) s->eq_graphic = false;
        if (sp >= p0 && sp <= p1) { last = (uint8_t)n; s->eq_in = true; }
        int x = 14 + iround(cv_x(hz) / (float)(CV_W - 1) * 290.0f);
        s->eq_x[n] = (int16_t)(x < 14 ? 14 : x > 304 ? 304 : x);
    }
    s->eq_n = (uint8_t)n;
    if (last >= n) last = 0;
    s->eq_band = last;
    static const char *const UI_CUSTOM_RO tag[7] = {"LO CUT", "BASS", "LO MID", "MID", "HI MID", "TREBLE", "HI CUT"};
    for (int i = 0; i < n; i++) {
        c->band(i, &hz, &p0, &p1);
        if (i == last) { f0 = p0; f1 = p1; }
        if (!s->eq_graphic) { put(s->eq_tag[i], i < 7 ? tag[i] : ""); continue; }
        const char *nm = prm[p0].name;                     /* "1.2 kHz": "1.2K" */
        int k = 0;
        for (; nm[k] && nm[k] != ' ' && k < 5; k++) s->eq_tag[i][k] = nm[k];
        if (nm[k] == ' ' && nm[k + 1] == 'k') s->eq_tag[i][k] = 'K';
        int v = iround(*prm[p0].v);
        char *o = s->eq_val[i];
        if (v) *o++ = v < 0 ? '-' : '+';
        put_u(o, (uint32_t)(v < 0 ? -v : v));
        s->eq_pct[i] = cs_pct(&prm[p0], *prm[p0].v);
    }
    for (int i = f0; n && i <= f1 && s->nparams < 3; i++) {
        ui_scr_param_t *d = &s->params[s->nparams++];
        cs_card(d, &prm[i], sp == i);
        put(d->label, ui_case(prm[i].fmt == UI_DB ? "GAIN" : prm[i].fmt == UI_Q ? "WIDTH (Q)" : "FREQUENCY"));
    }
    for (int i = 0; i < np && s->nhdr < 3; i++)            /* what is in no band */
        if (i < first || i >= end) cs_card(&s->hdr[s->nhdr++], &prm[i], sp == i);
}

/* "None" as an Amp's model or a Cab's IR: said in full (0: something is loaded, or another block) */
UI_COLD static const char *cs_none(int b, const char *v)
{
    int k = B[b].kind ? B[b].kind - 1 : b;
    if ((k != 2 && k != 3) || (v[0] & 0xDF) != 'N' || (v[1] & 0xDF) != 'O' || (v[2] & 0xDF) != 'N' || (v[3] & 0xDF) != 'E' || v[4]) return 0;
    return k == 2 ? "No model loaded" : "No IR loaded";
}

UI_COLD static void cs_fill_block(ui_scr_t *s)
{
    int b = page;
    ui_fw_view_t fw = {B, NB, NI, &CH, POS, P, &PF, &T, &pw, &LPU, &DRU,
                       page, mode, sel, on_preset, cv, sv, ph_pend,
                       dsp_pct, ppage, ssel, msg, msg_ticks, ui_ticks, (uint8_t)(PG != 0)};
    uint8_t icon = 0;
    ui_custom_block_look(&fw, b, &s->cat_fg, &s->cat_bg, &icon);
    s->has_on = has_on(b) != 0;
    s->block_active = is_on(b) != 0;
    s->kind = UI_SCR_BLOCK;
    cs_copy_up(s->top_pill, (int)sizeof(s->top_pill), B[b].abbr && B[b].abbr[0] ? B[b].abbr : B[b].name);
    cs_copy_up(s->top_sub, (int)sizeof(s->top_sub), B[b].name);

    int np = NP(b), sp = row_param(b, sel);
    const struct ui_param *prm = PRM(b);
    s->on_sel = s->has_on && sp < 0 && !s->back_sel;
    s->rm_sel = has_rm(b) && sp == np;
    const char *verb = s->back_sel ? "BACK" : s->on_sel ? "SWITCH" : s->rm_sel ? "REMOVE" : sp >= 0 && sp < np ? cs_verb(&prm[sp]) : "EDIT";
    if (has_curve(b)) {
        cs_fill_eq(s, b, prm, np, sp);
        cs_hint(s, verb, editing != 0);
        return;
    }

    if (b == XP && !s->has_on) { s->cat_fg = ui_custom_get_theme(s->theme_idx)->accent; s->cat_bg = ui_custom_get_theme(s->theme_idx)->surface2; }
    int start = 0;
    const char *none = 0;                                  /* an Amp or a Cab with nothing loaded */
    if (B[b].panel == UI_PANEL_LOOPER) {
        s->panel = UI_SCR_P_LOOPER;
        s->lp_state = LPU.state;
        s->lp_pos = LPU.pos;
        s->lp_tenths = LPU.tenths;
        s->lp_max = LPU.max;
        s->lp_peak = LPU.peak; s->lp_npeak = LPU.npeak; s->lp_gen = LPU.peak_gen;
    } else if (B[b].panel == UI_PANEL_DRUMS) {
        s->panel = UI_SCR_P_DRUMS;
        s->bpm = DRU.bpm;
        s->dr_run = DRU.run != 0;
        s->dr_beats = (uint8_t)(DRU.per_beat ? DRU.steps / DRU.per_beat : 4);
        s->dr_beat = (uint8_t)(DRU.per_beat ? DRU.now / DRU.per_beat : 0);
        cs_fmt_param_val(s->dr_name, (int)sizeof(s->dr_name), &prm[0], *prm[0].v);
    } else if (M && M->rows && PRM0(b) == M->rows) {
        static const uint8_t UI_CUSTOM_RO src[2] = {UI_MTR_OUT, UI_MTR_PLAY};
        s->panel = UI_SCR_P_MIXER;
        for (int i = 0; i < 2; i++) {                      /* (tenths of a dB: -48 .. 0) */
            int l = (M->lv[src[i]] + 480) * 28 / 480, k = (M->hold[src[i]] + 480) * 28 / 480;
            s->mtr[i] = (uint8_t)(l < 0 ? 0 : l > 28 ? 28 : l);
            s->mtr_pk[i] = (uint8_t)(k < 0 ? 0 : k > 27 ? 27 : k);
        }
    } else {
        if (np > 0 && prm[0].fmt == UI_LIST) {             /* the type / model: a row of its own */
            s->has_model_row = true;
            cs_copy_up(s->model_lbl, (int)sizeof(s->model_lbl), prm[0].name);
            cs_fmt_param_val(s->model_val, (int)sizeof(s->model_val), &prm[0], *prm[0].v);
            none = cs_none(b, s->model_val);
            if (none) cs_copy_up(s->model_val, (int)sizeof(s->model_val), none);
            s->sub_sel = sp == 0;
            start = 1;
        }
        if (icon == UI_CICON_CAB) {
            for (int i = start; i < np; i++) {
                int k = prm[i].fmt == UI_LCUT ? 0 : prm[i].fmt == UI_HCUT ? 1 : -1;
                if (k < 0) continue;
                s->panel = UI_SCR_P_CAB;
                float v = *prm[i].v;
                bool off = k ? v >= prm[i].max * 0.9999f : v <= prm[i].min * 1.0001f;
                s->cut_x[k] = (int16_t)(off ? -1 : iround(cv_x(v) / (float)(CV_W - 1) * 288.0f));
                cs_fmt_param_val(s->cut_txt[k], (int)sizeof(s->cut_txt[k]), &prm[i], v);
            }
        }
    }

    /* the cards: four to a page with a panel or when four are all (Remove then on a page of its own); else six */
    int nc = np - start, rm = has_rm(b) != 0;
    s->wide = s->panel || (nc <= 4 && ui_custom_get_style() != UI_CSTYLE_STOCK);
    int per = s->wide ? 4 : UI_SCR_MAX_PARAMS, rel = sp - start;
    int pg = rel > 0 ? rel / per : 0, pages = (nc + rm + per - 1) / per;
    for (int i = pg * per; i < (pg + 1) * per && i < nc + rm; i++) {
        ui_scr_param_t *d = &s->params[s->nparams++];
        if (i < nc) { cs_card(d, &prm[start + i], rel == i && sp >= start); continue; }
        cs_copy_up(d->label, (int)sizeof(d->label), "Chain");
        cs_copy_up(d->value, (int)sizeof(d->value), "Remove");
        d->selected = s->rm_sel;
        d->is_remove = d->valid = true;
    }
    if (pages > 1 && cs_same(s->top_sub, s->top_pill)) s->top_sub[0] = 0;   /* (LOOPER 1/3) */
    if (pages > 1) {                                       /* which of them, after the name */
        char *o = s->top_sub;
        int k = 0;
        while (o[k]) k++;
        if (k > (int)sizeof(s->top_sub) - 8) k = (int)sizeof(s->top_sub) - 8;
        o += k;
        if (k) *o++ = ' ';
        o = put_u(o, (uint32_t)pg + 1u);
        *o++ = '/';
        put_u(o, (uint32_t)pages);
    }
    if (s->on_sel && s->panel >= UI_SCR_P_LOOPER) verb = s->panel == UI_SCR_P_LOOPER ? (s->block_active ? "TURN OFF" : "TURN ON")
                                                             : s->block_active ? "STOP" : "START";
    if (s->panel == UI_SCR_P_LOOPER && s->block_active) {  /* (Looper mode: the footswitches are its) */
        char l[48];
        put(put(put(put(l, "FS1: "), loop_label(0)), "    FS2: "), loop_label(1));
        cs_copy_up(s->lp_fs, (int)sizeof(s->lp_fs), l);
        if (LPU.state && !editing) { cs_help(s, s->lp_fs); return; }
    }
    if (none && !editing && sp <= 0) {
        cs_help(s, s->nparams > 2 || s->panel ? "Press: choose one. Add more over USB."   /* (two lines would cover the cards) */
                : "Press: choose one. Add more from a computer with Open Stomp Manager (USB).");
        return;
    }
    if (sp >= 0 && sp < np && !s->back_sel && !editing) {
        if (prm[sp].readonly & UI_MODEL) { cs_help(s, "Saved to the model, for all presets."); return; }
        if (prm[sp].fmt == UI_ACTION) { cs_help(s, cs_run(&prm[sp]) ? "Keep playing. Press to stop." : "Press, then play for 8 seconds."); return; }
    }
    cs_hint(s, verb, editing != 0);
}

UI_COLD static void cs_fill_settings(ui_scr_t *s)
{
    s->kind = UI_SCR_SETTINGS;
    cs_copy_up(s->top_pill, (int)sizeof(s->top_pill), ui_case(ppage ? "PRESET" : "SETTINGS"));
    cs_copy_up(s->top_sub, (int)sizeof(s->top_sub), sgrp < 0 ? "" : G[sgrp].name);

    int use_cards = (sgrp < 0 && ncards() > 0);
    int total = (sgrp < 0) ? (use_cards ? ncards() : NG) : s_rows();
    s->total_rows = (uint16_t)total;
    s->sel_row = (uint16_t)(ssel >= 0 ? ssel : 0);

    /* (its own scroll: every row is as high here); a heading stays with its first row */
    static int top;
    int lo = ssel > 0 && sgrp >= 0 && !is_info() && s_head(ssel - 1) ? ssel - 1 : ssel;
    if (is_info()) top = stop;
    else {
        if (lo < top) top = lo;
        if (ssel >= top + UI_SCR_MAX_ROWS) top = ssel - UI_SCR_MAX_ROWS + 1;
    }
    if (top > total - UI_SCR_MAX_ROWS) top = total - UI_SCR_MAX_ROWS;
    if (top < 0) top = 0;
    s->top_row = (uint16_t)top;

    for (int i = 0; i < UI_SCR_MAX_ROWS && top + i < total; i++) {
        int r = top + i;
        ui_scr_row_t *dst = &s->rows[s->nrows++];
        dst->selected = (ssel == r);
        dst->editing = (ssel == r && sedit != 0);
        if (sgrp < 0) {
            int g = use_cards ? card_g(r) : r;
            cs_copy_up(dst->key, (int)sizeof(dst->key), g >= 0 ? G[g].name : "");
            if (g >= 0 && G[g].page && G[g].page->on)
                cs_copy_up(dst->value, (int)sizeof(dst->value), *G[g].page->on > 0.5f ? "On" : "Off");
            else
                cs_copy_up(dst->value, (int)sizeof(dst->value), "Open");
        } else if (is_info()) {
            char l[48], v[48];
            if (s_line() && s_line()(r, l, v) != UI_INFO_END) {
                cs_copy_up(dst->key, (int)sizeof(dst->key), l);
                cs_copy_up(dst->value, (int)sizeof(dst->value), v);
            }
        } else if (s_head(r)) {
            cs_copy_up(dst->key, (int)sizeof(dst->key), s_param(r)->name);
            dst->head = true;
        } else {
            const struct ui_param *p = s_param(r);
            cs_copy_up(dst->key, (int)sizeof(dst->key), p->name);
            dst->dimmed = s_dim(r) != 0;
            if (p->fmt == UI_ACTION || p->fmt == UI_GO) {
                const char *l = rlab(p, 0);
                dst->danger = (p->readonly & UI_DANGER) != 0;
                cs_copy_up(dst->value, (int)sizeof(dst->value), l ? l : "");
            } else {
                cs_fmt_param_val(dst->value, (int)sizeof(dst->value), p, *p->v);
            }
        }
    }
    const char *h = sgrp >= 0 && G[sgrp].help && !sedit && !s->back_sel ? G[sgrp].help[is_info() ? 0 : ssel] : 0;
    if (sgrp < 0 && use_cards && ssel >= 0 && !s->back_sel) h = G[card_g(ssel)].desc;   /* (what is in it) */
    if (h) cs_help(s, h);
    else cs_hint(s, s->back_sel ? "BACK" : sgrp < 0 ? "OPEN" : is_info() ? "BACK" : cs_verb(s_param(ssel)), sedit != 0);
}

UI_COLD static void cs_fill_list_or_pick(ui_scr_t *s)
{
    bool is_pick = (mode == MODE_PICK);
    s->kind = is_pick ? UI_SCR_PICK : UI_SCR_LIST;
    cs_copy_up(s->top_pill, (int)sizeof(s->top_pill),
               ui_case(is_pick ? "SELECT" : mode == MODE_LOAD ? "PRESETS" : "SAVE TO"));
    cs_copy_up(s->top_sub, (int)sizeof(s->top_sub),
               is_pick ? pick_p()->name : ui_case(mode == MODE_SAVE ? "CHOOSE SLOT" : "LOAD PRESET"));

    int n = is_pick ? pick_n() : (P ? P->count : 0);
    s->total_rows = (uint16_t)n;
    s->sel_row = (uint16_t)(lsel >= 0 ? lsel : 0);
    int top = ltop;
    if (lsel >= top + UI_SCR_MAX_ROWS) top = lsel - UI_SCR_MAX_ROWS + 1;
    if (lsel >= 0 && lsel < top) top = lsel;
    if (top < 0) top = 0;
    s->top_row = (uint16_t)top;

    for (int i = 0; i < UI_SCR_MAX_ROWS && top + i < n; i++) {
        int idx = top + i;
        ui_scr_row_t *dst = &s->rows[s->nrows++];
        dst->selected = (lsel == idx);
        two(dst->num, idx + 1);
        if (is_pick) {
            const struct ui_param *p = pick_p();
            ui_label_p = p;
            const char *l = p->label ? p->label(idx + iround(p->min)) : "?";
            char clean[32];
            lab_cut(clean, l);
            cs_copy_up(dst->key, (int)sizeof(dst->key), pick_empty(idx) ? ui_case("EMPTY") : clean);
            dst->current = (iround(*p->v - p->min) == idx);
            if (dst->current) cs_copy_up(dst->value, (int)sizeof(dst->value), ui_case("ACTIVE"));
        } else {
            const char *nm = P ? P->name(idx) : 0;
            cs_copy_up(dst->key, (int)sizeof(dst->key), nm ? nm : ui_case("EMPTY"));
            dst->dimmed = (nm == 0);
            dst->current = (P && P->current() == idx);
            if (dst->current)
                cs_copy_up(dst->value, (int)sizeof(dst->value), (P->edited && P->edited()) ? ui_case("EDITED") : ui_case("LOADED"));
        }
    }
    cs_hint(s, s->back_sel ? "BACK" : is_pick ? "CHOOSE" : mode == MODE_LOAD ? "LOAD" : "SAVE", false);
    if (is_pick && lsel >= 0) {
        ui_label_p = pick_p();
        const char *l = ui_label_p->label ? lab_help(ui_label_p->label(lsel + iround(ui_label_p->min))) : 0;
        if (l) cs_help(s, l);
        else if (n == 1 && pick_empty(0))
            cs_help(s, "Nothing here yet. Add models and IRs from a computer with Open Stomp Manager (USB).");
    }
}

UI_COLD static void cs_fill_name(ui_scr_t *s)
{
    s->kind = UI_SCR_NAME_PAGE;
    char slot[6] = "P";
    two(slot + 1, nslot + 1);
    cs_copy_up(s->top_sub, (int)sizeof(s->top_sub), slot);
    int len = name_len();
    s->nm_len = (uint8_t)len;
    s->nm_cur = (uint8_t)ncur;
    for (int i = 0; i < UI_SCR_NAME_LEN; i++) s->nm[i] = nbuf[i];
    s->nm[UI_SCR_NAME_LEN] = '\0';
}

UI_COLD static int custom_other_draw(int full)
{
    if (ui_custom_handles_view(page, mode, ppage)) return 0;
    ui_scr_t scr;
    cs_zero(&scr, (unsigned)sizeof(scr));
    cs_fill_chrome(&scr);

    if (mode == MODE_NAME) cs_fill_name(&scr);
    else if (mode == MODE_SETTINGS) cs_fill_settings(&scr);
    else if (mode == MODE_PICK || mode == MODE_LOAD || mode == MODE_SAVE) cs_fill_list_or_pick(&scr);
    else if (page >= 0) { dl_update(); cs_fill_block(&scr); }
    else return 0;

    ui_custom_screen_present(&scr, full != 0);
    return 1;
}

UI_COLD void custom_splash_draw(const char *line)
{
    ui_custom_splash_present(line, ui_custom_theme_of(&T));
}
