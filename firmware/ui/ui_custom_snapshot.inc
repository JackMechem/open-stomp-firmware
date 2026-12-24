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
        bool upper = ui_custom_get_style() != UI_CSTYLE_STOCK;
        for (; src[i] && i < cap - 1; i++) {
            char c = src[i];
            if (upper && c >= 'a' && c <= 'z' && c != 'x') c = (char)(c - ('a' - 'A'));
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

    int np = NP(b);
    const struct ui_param *prm = PRM(b);
    int sp = row_param(b, sel);
    s->on_sel = (s->has_on && sp < 0 && !s->back_sel);
    s->rm_sel = (has_rm(b) && sp == np);

    /* 1) Parametric EQ / Response Curve screen */
    if (has_curve(b)) {
        s->kind = UI_SCR_EQ;
        cs_copy_up(s->top_pill, (int)sizeof(s->top_pill), "EQ");
        cs_copy_up(s->top_sub, (int)sizeof(s->top_sub), B[b].name);

        cv_init();
        const struct ui_curve *c = B[b].curve;
        c->response(cv_hz, CV_W, cv_db);
        const int mid_y = 76;
        for (int i = 0; i < UI_SCR_EQ_PTS; i++) {
            int idx = (i * (CV_W - 1)) / (UI_SCR_EQ_PTS - 1);
            float db = cv_db[idx];
            if (db > 12.0f) db = 12.0f;
            if (db < -12.0f) db = -12.0f;
            s->eq_curve_y[i] = (int16_t)(mid_y - iround((db / 12.0f) * 34.0f));
        }

        static const char *const UI_CUSTOM_RO btags[4] = {"B1 LOW", "B2 LMID", "B3 HMID", "B4 HIGH"};
        for (int i = 0; i < UI_SCR_EQ_BANDS; i++)
            cs_copy_up(s->eq_band_tags[i], (int)sizeof(s->eq_band_tags[i]), btags[i]);

        int bsel = 0;
        uint8_t sel_p0 = 0, sel_p1 = 0;
        if (c->band) {
            float hz = 100.0f;
            uint8_t p0 = 0, p1 = 0;
            for (int i = 0; i < UI_SCR_EQ_BANDS && c->band(i, &hz, &p0, &p1); i++) {
                int cx = 8 + iround((cv_x(hz) / (float)(CV_W - 1)) * 292.0f);
                if (cx < 8) cx = 8;
                if (cx > 300) cx = 300;
                int ci = ((cx - 8) * (UI_SCR_EQ_PTS - 1)) / 292;
                if (ci < 0) ci = 0;
                if (ci >= UI_SCR_EQ_PTS) ci = UI_SCR_EQ_PTS - 1;
                s->eq_band_x[i] = (uint8_t)cx;
                s->eq_band_y[i] = s->eq_curve_y[ci];
                if (i == 0 || (sp >= (int)p0 && sp <= (int)p1 + 1)) {
                    bsel = i;
                    sel_p0 = p0;
                    sel_p1 = p1;
                }
            }
        }
        s->eq_band = (uint8_t)bsel;

        int eq_pis[3] = {(int)sel_p0, (sel_p1 > sel_p0) ? (int)sel_p1 : -1,
                         (sel_p1 > sel_p0) ? (int)sel_p1 + 1 : -1};
        if (!c->band) {
            int base = sp >= 0 ? (sp / 3) * 3 : 0;
            eq_pis[0] = base; eq_pis[1] = base + 1; eq_pis[2] = base + 2;
        }
        s->eq_param_sel = 0xFFu;
        for (int k = 0; k < 3; k++) {
            int pi = eq_pis[k];
            if (sp >= 0 && sp < np && sp == pi) s->eq_param_sel = (uint8_t)k;
            if (pi >= 0 && pi < np) {
                cs_fmt_param_val(s->eq_vals[k], (int)sizeof(s->eq_vals[k]), &prm[pi], *prm[pi].v);
                s->eq_pcts[k] = cs_pct(&prm[pi], *prm[pi].v);
                if (k == 1) {
                    float f = frac(&prm[pi], *prm[pi].v);
                    s->eq_gain_norm = (int8_t)iround((f - 0.5f) * 200.0f);
                }
            } else {
                cs_copy_up(s->eq_vals[k], (int)sizeof(s->eq_vals[k]), "--");
                s->eq_pcts[k] = 0u;
            }
        }
        return;
    }

    /* 2) Looper & Drums screen */
    if (B[b].panel == UI_PANEL_LOOPER || B[b].panel == UI_PANEL_DRUMS) {
        s->kind = UI_SCR_LOOPER_DRUM;
        s->is_drums_page = (B[b].panel == UI_PANEL_DRUMS);
        s->ld_editing = (editing != 0);
        s->lp_state = LPU.state;
        s->lp_post = true;
        s->lp_cur_tenths = LPU.tenths;
        s->lp_max_secs = LPU.max ? LPU.max : 135u;
        s->lp_pos_pct = (LPU.state == 1u && LPU.max)
            ? (uint8_t)((uint32_t)LPU.tenths * 10u / LPU.max)
            : (uint8_t)((LPU.pos * 100u) / 255u);
        s->lp_lvl_pct = 80u;
        s->lp_layers = (LPU.state >= 2u && LPU.state <= 4u) ? 1u : 0u;
        s->dr_run = DRU.run != 0;
        s->dr_pat_idx = (uint8_t)(DRU.pat + 1u);
        s->dr_pat_total = 15u;
        s->dr_beat = DRU.per_beat ? (uint8_t)(DRU.now / DRU.per_beat) : 0u;
        s->dr_vol_pct = 72u;
        cs_copy_up(s->dr_pat_name, (int)sizeof(s->dr_pat_name), "PATTERN");
        for (int i = 0; i < np; i++) {
            if (prm[i].name && prm[i].name[0] == 'L' && prm[i].name[1] == 'e')
                s->lp_lvl_pct = cs_pct(&prm[i], *prm[i].v);
            else if (prm[i].name && prm[i].name[0] == 'P' && prm[i].name[1] == 'o' && prm[i].v)
                s->lp_post = (*prm[i].v > 0.5f);
            else if (prm[i].name && prm[i].name[0] == 'P' && prm[i].name[1] == 'a')
                cs_fmt_param_val(s->dr_pat_name, (int)sizeof(s->dr_pat_name), &prm[i], *prm[i].v);
            else if (prm[i].name && prm[i].name[0] == 'V' && prm[i].name[1] == 'o')
                s->dr_vol_pct = cs_pct(&prm[i], *prm[i].v);
        }
        if (s->is_drums_page) {
            if (s->on_sel) s->ld_focus = 5u;
            else if (sp == 0) s->ld_focus = 6u;
            else if (sp == 1) s->ld_focus = 7u;
            else if (sp == 2) s->ld_focus = 8u;
            else if (sp >= 3 && sp < np) {
                s->ld_focus = 9u;
                cs_copy_up(s->ld_extra_lbl, (int)sizeof(s->ld_extra_lbl), prm[sp].name);
                cs_fmt_param_val(s->ld_extra_val, (int)sizeof(s->ld_extra_val), &prm[sp], *prm[sp].v);
            }
        } else {
            if (s->on_sel) s->ld_focus = 1u;
            else if (sp == 0) s->ld_focus = 2u;
            else if (sp == 1) s->ld_focus = 3u;
            else if (sp >= 2 && sp < np) {
                s->ld_focus = 4u;
                cs_copy_up(s->ld_extra_lbl, (int)sizeof(s->ld_extra_lbl), prm[sp].name);
                cs_fmt_param_val(s->ld_extra_val, (int)sizeof(s->ld_extra_val), &prm[sp], *prm[sp].v);
            }
        }
        return;
    }

    /* 3) Mixer & Audio I/O screen */
    if (M && M->rows && PRM0(b) == M->rows) {
        s->kind = UI_SCR_MIXER;
        s->mix_stereo = true;
        s->mix_usb_wet = true;
        int lv_l = M->lv[UI_MTR_OUT];
        int lv_r = M->lv[UI_MTR_PLAY];
        int pk_l = M->hold[UI_MTR_OUT];
        int pk_r = M->hold[UI_MTR_PLAY];
        int seg_l = lv_l <= -480 ? 0 : (lv_l >= 0 ? 28 : ((lv_l + 480) * 28) / 480);
        int seg_r = lv_r <= -480 ? 0 : (lv_r >= 0 ? 28 : ((lv_r + 480) * 28) / 480);
        int pseg_l = pk_l <= -480 ? 0 : (pk_l >= 0 ? 27 : ((pk_l + 480) * 27) / 480);
        int pseg_r = pk_r <= -480 ? 0 : (pk_r >= 0 ? 27 : ((pk_r + 480) * 27) / 480);
        s->mix_vu_l = (uint8_t)seg_l;
        s->mix_vu_r = (uint8_t)seg_r;
        s->mix_pk_l = (uint8_t)pseg_l;
        s->mix_pk_r = (uint8_t)pseg_r;

        int page_idx = sp >= 0 ? (sp / 4) : 0;
        int start = page_idx * 4;
        for (int k = 0; k < 4 && start + k < np; k++) {
            int pi = start + k;
            ui_scr_param_t *dst = &s->params[k];
            cs_copy_up(dst->label, (int)sizeof(dst->label), prm[pi].name);
            cs_fmt_param_val(dst->value, (int)sizeof(dst->value), &prm[pi], *prm[pi].v);
            dst->pct = cs_pct(&prm[pi], *prm[pi].v);
            dst->selected = (sp == pi);
            dst->editing = (sp == pi && editing != 0);
            dst->valid = true;
            s->nparams++;
        }
        return;
    }

    /* 4) Block Edit (NAM Amp 2x3 grid / IR Cab filter curve + 2x2 grid / all other blocks) */
    s->kind = UI_SCR_BLOCK;
    cs_copy_up(s->top_pill, (int)sizeof(s->top_pill),
               B[b].abbr && B[b].abbr[0] ? B[b].abbr : B[b].name);

    cs_copy_up(s->top_sub, (int)sizeof(s->top_sub), B[b].name);

    int start_pi = 0;
    if (np > 0 && prm[0].fmt == UI_LIST) {
        s->has_model_row = true;
        cs_copy_up(s->model_lbl, (int)sizeof(s->model_lbl),
                   (prm[0].name && prm[0].name[0]) ? prm[0].name : "TYPE");
        cs_fmt_param_val(s->model_val, (int)sizeof(s->model_val), &prm[0], *prm[0].v);
        start_pi = 1;
        s->sub_sel = (sp == 0);
    }

    s->is_cab_mode = (icon == UI_CICON_CAB);
    s->lcut_hz = 85u;
    s->hcut_khz_x10 = 65u;
    if (s->is_cab_mode) {
        for (int i = start_pi; i < np; i++) {
            if (prm[i].fmt == UI_LCUT) s->lcut_hz = (uint16_t)iround(*prm[i].v);
            else if (prm[i].fmt == UI_HCUT) s->hcut_khz_x10 = (uint8_t)iround(*prm[i].v / 100.0f);
        }
    }

    int per_page = s->is_cab_mode ? 4 : 6;
    int rm_extra = has_rm(b) ? 1 : 0;
    int avail = np - start_pi + rm_extra;
    if (avail < 0) avail = 0;
    int rel_sp = sp - start_pi;
    int pg = (rel_sp >= 0) ? (rel_sp / per_page) : 0;
    int first = start_pi + pg * per_page;
    s->param_page = (uint8_t)pg;
    s->param_pages = (uint8_t)((avail + per_page - 1) / per_page);

    for (int k = 0; k < per_page && first + k < np + rm_extra; k++) {
        int pi = first + k;
        ui_scr_param_t *dst = &s->params[k];
        if (pi < np) {
            cs_copy_up(dst->label, (int)sizeof(dst->label), prm[pi].name);
            cs_fmt_param_val(dst->value, (int)sizeof(dst->value), &prm[pi], *prm[pi].v);
            dst->pct = cs_pct(&prm[pi], *prm[pi].v);
            dst->selected = (sp == pi);
            dst->editing = (sp == pi && editing != 0);
            dst->readonly = (prm[pi].readonly & UI_RO) != 0;
        } else {
            cs_copy_up(dst->label, (int)sizeof(dst->label), "CHAIN");
            cs_copy_up(dst->value, (int)sizeof(dst->value), "REMOVE");
            dst->selected = (sp == np);
            dst->is_remove = true;
        }
        dst->valid = true;
        s->nparams++;
    }
}

UI_COLD static void cs_fill_settings(ui_scr_t *s)
{
    s->kind = UI_SCR_SETTINGS;
    cs_copy_up(s->top_pill, (int)sizeof(s->top_pill), ppage ? "PRESET" : "SETTINGS");
    cs_copy_up(s->top_sub, (int)sizeof(s->top_sub), sgrp < 0 ? "SYSTEM" : G[sgrp].name);
    s->show_save_pill = false;
    s->ntabs = 0;
    s->active_tab = 0u;

    int use_cards = (sgrp < 0 && ncards() > 0);
    int total = (sgrp < 0) ? (use_cards ? ncards() : NG) : s_rows();
    s->total_rows = (uint16_t)total;
    s->sel_row = (uint16_t)(ssel >= 0 ? ssel : 0);

    int top = stop;
    if (sgrp < 0) top = (ssel >= UI_SCR_MAX_ROWS) ? (ssel - UI_SCR_MAX_ROWS + 1) : 0;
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
                cs_copy_up(dst->value, (int)sizeof(dst->value), *G[g].page->on > 0.5f ? "ON" : "OFF");
            else
                cs_copy_up(dst->value, (int)sizeof(dst->value), "OPEN");
        } else if (is_info()) {
            char l[48], v[48];
            if (s_line() && s_line()(r, l, v) != UI_INFO_END) {
                cs_copy_up(dst->key, (int)sizeof(dst->key), l);
                cs_copy_up(dst->value, (int)sizeof(dst->value), v);
            }
        } else if (s_head(r)) {
            cs_copy_up(dst->key, (int)sizeof(dst->key), s_param(r)->name);
            dst->dimmed = true;
        } else {
            const struct ui_param *p = s_param(r);
            cs_copy_up(dst->key, (int)sizeof(dst->key), p->name);
            dst->dimmed = s_dim(r) != 0;
            if (p->fmt == UI_ACTION || p->fmt == UI_GO) {
                const char *l = rlab(p, 0);
                cs_copy_up(dst->value, (int)sizeof(dst->value), l ? l : "");
            } else {
                cs_fmt_param_val(dst->value, (int)sizeof(dst->value), p, *p->v);
            }
        }
    }
}

UI_COLD static void cs_fill_list_or_pick(ui_scr_t *s)
{
    bool is_pick = (mode == MODE_PICK);
    s->kind = is_pick ? UI_SCR_PICK : UI_SCR_LIST;
    cs_copy_up(s->top_pill, (int)sizeof(s->top_pill),
               is_pick ? "SELECT" : (mode == MODE_LOAD ? "PRESETS" : "SAVE TO"));
    cs_copy_up(s->top_sub, (int)sizeof(s->top_sub),
               is_pick ? pick_p()->name : (mode == MODE_SAVE ? "CHOOSE SLOT" : "LOAD PRESET"));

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
            cs_copy_up(dst->key, (int)sizeof(dst->key), pick_empty(idx) ? "EMPTY" : clean);
            dst->current = (iround(*p->v - p->min) == idx);
            if (dst->current) cs_copy_up(dst->value, (int)sizeof(dst->value), "ACTIVE");
        } else {
            const char *nm = P ? P->name(idx) : 0;
            cs_copy_up(dst->key, (int)sizeof(dst->key), nm ? nm : "EMPTY");
            dst->dimmed = (nm == 0);
            dst->current = (P && P->current() == idx);
            if (dst->current)
                cs_copy_up(dst->value, (int)sizeof(dst->value), (P->edited && P->edited()) ? "EDITED" : "LOADED");
        }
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
