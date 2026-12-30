/* Translates Open Stomp's internal UI structures (ui_fw_view_t) into the decoupled
 * ui_custom_home_state_t used by ui_home_custom.c, and manages transient hold / menu
 * overlay state without touching preset keys, settings keys or USB/MIDI protocol code. */
#include "ui_home_custom.h"

#define MODE_MOVE_ID     4
#define MODE_SETTINGS_ID 5

/* the blocks' short names, by kind (as enum ui_custom_icon_id): Home's strip, the chain's tiles */
static const char UI_CUSTOM_RO block_id[UI_CICON_COUNT][6] = {"Gate", "OD", "Amp", "Cab", "EQ", "Mod", "Dly", "Rev", "Wah", "Split"};

/* Persistent adapter state in OCRAM (zeroed at boot, zero DTCM cost) */
static struct {
    uint32_t last_frame_hash;
    uint8_t hold_pct;
    char hold_label[24];
    uint8_t forced_theme_plus1;
    ui_custom_theme_t auto_theme;                          /* Auto: Settings > Theme's colours */
} adp UI_CUSTOM_OCRAM;

/* ---- Tiny freestanding string & math helpers --------------------------------------------------- */
UI_CUSTOM_FN static void a_put_n(char *dst, int cap, const char *src)
{
    int i = 0;
    for (; src && src[i] && src[i] != '\t' && i < cap - 1; i++) dst[i] = src[i];
    dst[i] = '\0';
}

UI_CUSTOM_FN static bool str_same(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

UI_CUSTOM_FN static int a_round(float f)
{
    return f >= 0.0f ? (int)(f + 0.5f) : -(int)(-f + 0.5f);
}

/* ---- Colours ------------------------------------------------------------------------------------ */
/* how bright, 0..1000 (the display's gamma taken as 2) */
UI_CUSTOM_FN static int lum(uint16_t c)
{
    int r = c >> 11, g = c >> 5 & 63, b = c & 31;
    return (r * r * 213 / 31 + b * b * 72 / 31) / 31 + g * g * 715 / 63 / 63;
}

/* Block b's colour and a tint of it to fill with. On light colours darker, so that it shows on them and white shows on it */
UI_CUSTOM_COLD uint16_t ui_custom_ink(const ui_custom_theme_t *t, uint16_t c)   /* a colour to be seen on these: dark on light ones */
{
    for (int k = 0; t->is_light && lum(c) > 130 && k < 24; k++) c = ui_mix(c, 0, 1);
    return c;
}
UI_CUSTOM_COLD uint16_t ui_custom_block_color(const ui_custom_theme_t *t, int b, uint16_t *bg)
{
    uint16_t c = t->is_mono ? t->text : ui_custom_ink(t, ui_c_color(b));
    if (bg) *bg = t->is_mono ? t->surface2 : ui_mix(t->surface, c, 3);
    return c;
}

/* Auto: the theme's own colours, and what it doesn't have */
UI_CUSTOM_COLD void ui_custom_auto_theme(const struct ui_theme *t)
{
    const bool light = lum(t->bg) > 400;
    int r = t->accent >> 11, g = t->accent >> 5 & 63, b = t->accent & 31;
    const bool amber = r > 24 && g > 34 && b < 16;         /* (the accent is amber: the warning colour orange) */
    adp.auto_theme = (ui_custom_theme_t){
        t->name, light, false, t->bg, t->panel, t->sel, ui_mix(t->sel, t->off, 6),
        t->accent, light ? UI_WARN_LIGHT : amber ? UI_WARN_ORANGE : UI_WARN, light ? UI_WARN_LIGHT_BG : UI_WARN_BG,
        t->text, t->dim, t->off,
        light ? UI_RGB565(0x14, 0x69, 0x3A) : UI_RGB565(0x50, 0xC8, 0x78),
        light ? UI_RGB565(0xB8, 0x12, 0x3F) : UI_RGB565(0xFF, 0x5A, 0x50)
    };
}

UI_CUSTOM_COLD uint8_t ui_custom_theme_idx(void)
{
    return adp.forced_theme_plus1 ? (uint8_t)(adp.forced_theme_plus1 - 1u) : (uint8_t)UI_CTHEME_AUTO;
}

UI_CUSTOM_COLD bool ui_custom_fill_theme(struct ui_theme *o)
{
    if (!adp.forced_theme_plus1) return false;
    const ui_custom_theme_t *t = ui_custom_get_theme(ui_custom_theme_idx());
    o->bg = t->bg; o->panel = t->surface; o->sel = t->surface2; o->accent = t->accent;
    o->text = t->text; o->dim = t->muted; o->off = t->dim;
    o->track = t->is_light ? t->border : ui_mix(t->bg, t->surface, 8);
    for (int i = 0; i < 8; i++) o->block[i] = 0;           /* (the blocks' own) */
    return true;
}

UI_CUSTOM_COLD const ui_custom_theme_t *ui_custom_auto(void) { return &adp.auto_theme; }

/* Determine block category (0..9) from struct ui_block */
UI_CUSTOM_FN static int block_cat_of(const ui_fw_view_t *fw, int b)
{
    const struct ui_block *blk = &fw->blocks[b];
    if (blk->icon == UI_IC_WAH) return 8;
    if (blk->icon == UI_IC_SPLIT || (fw->chain && fw->chain->free && fw->chain->split == b)) return 9;
    int kind = blk->kind ? (int)blk->kind - 1 : b;
    if (kind >= 0 && kind < 8) return kind;
    return 1;
}

UI_CUSTOM_FN static bool fw_block_on(const ui_fw_view_t *fw, int b)
{
    if (b < 0 || b >= fw->ni) return false;
    return !fw->blocks[b].on || *fw->blocks[b].on > 0.5f;
}

UI_CUSTOM_FN static bool fw_in_chain(const ui_fw_view_t *fw, int b)
{
    return b >= 0 && b < fw->ni && (!fw->pos || fw->pos[b] >= -0.5f);
}

UI_CUSTOM_FN static float fw_pos_val(const ui_fw_view_t *fw, int b)
{
    return fw->pos ? fw->pos[b] : (float)b;
}

UI_CUSTOM_FN static void populate_block(const ui_fw_view_t *fw, int b, uint8_t lane, bool is_post,
                           ui_custom_block_t *dst)
{
    const ui_custom_theme_t *th = ui_custom_get_theme(ui_custom_theme_idx());
    char v[36], w[36];
    dst->icon = (uint8_t)block_cat_of(fw, b);
    dst->num  = (uint8_t)ui_c_copy(b);
    char *o = ui_put(dst->id, block_id[dst->icon]);
    if (dst->num) { if (o - dst->id < 4) *o++ = ' '; o[0] = (char)('0' + dst->num); o[1] = '\0'; }
    a_put_n(dst->name, (int)sizeof(dst->name), fw->blocks[b].name);
    dst->color   = ui_custom_block_color(th, b, &dst->bg);
    dst->lane    = lane;
    dst->active  = fw_block_on(fw, b);
    dst->is_post = is_post;
    dst->empty   = ui_c_model(b, v) != 0;                  /* (switched on, it still does nothing) */
    if (dst->empty) dst->active = false;
    ui_c_tile(b, w, 400);
    bool same = str_same(v, w);              /* (the tile says the same: short too) */
    const char *m = v;                                     /* "10 SVT-VR Normal": without the slot's number */
    while (*m >= '0' && *m <= '9') m++;
    m = m > v && *m == ' ' ? m + 1 : v;
    a_put_n(dst->model, (int)sizeof(dst->model), m);
    a_put_n(dst->info, (int)sizeof(dst->info), same ? m : w);
    ui_c_meter(UI_MTR_B(b), &dst->in);
    ui_c_meter(UI_MTR_B(b) + 1, &dst->out);
}

UI_CUSTOM_FN static void build_footswitch_card(const ui_fw_view_t *fw, int side, const ui_custom_theme_t *t,
                                  ui_custom_fs_card_t *out)
{
    const struct ui_prefs *pf = fw->prefs;
    const int cap = (int)sizeof(out->label);
    /* the light's own colour when lights.h gives it (fs_tag_bg) */
    out->led_color = pf->fs_tag_bg ? pf->fs_tag_bg : t->accent;

    if (pf->fs_txt[side]) {                                /* (Per Preset: the control, its value) */
        a_put_n(out->label, cap, pf->fs_txt[side]);
        a_put_n(out->st, (int)sizeof(out->st), pf->fs_st[side]);
        return;
    }
    int a = pf->fs[side], nb = fw->nb > 0 ? fw->nb : 8;
    int b = pf->fs_blk[side] && pf->fs_blk[side] <= fw->ni ? (int)pf->fs_blk[side] - 1 : a >= 2 && a - 2 < nb ? a - 2 : -1;
    if (b >= 0) {
        bool on = fw_block_on(fw, b);
        a_put_n(out->label, cap, fw->blocks[b].name);
        ui_put(out->st, on ? "On" : "Off");
        out->led_color = !on ? t->dim : pf->fs_tag_bg ? pf->fs_tag_bg : ui_custom_block_color(t, b, 0);
        return;
    }
    if (a == UI_FS_TAP(nb)) {
        ui_put_u(ui_put(out->label, "Tap "), pf->bpm ? pf->bpm : 120u);
        return;
    }
    if (a == UI_FS_LOOP_A(nb) || a == UI_FS_LOOP_B(nb)) {
        ui_put(out->label, ui_c_loop(a == UI_FS_LOOP_B(nb)));
        return;
    }
    if (a >= UI_FS_SCENE_PREV(nb) && a < UI_FS_SCENE_1(nb) + UI_SCENES) {
        int cur = pf->scene ? (int)pf->scene - 1 : 0;
        int to = (a == UI_FS_SCENE_PREV(nb)) ? (cur + 3) % 4
               : (a == UI_FS_SCENE_NEXT(nb)) ? (cur + 1) % 4
               : (a - UI_FS_SCENE_1(nb));
        const char *nm = pf->scene_name ? pf->scene_name(to & 3) : 0;
        char *o = ui_put_u(ui_put(out->label, nm ? "" : "Scene "), (uint32_t)(to & 3) + 1u);
        if (nm) { *o++ = ' '; a_put_n(o, cap - 2, nm); }
        return;
    }
    int target = ui_c_step(a ? 1 : -1);
    if (target < 0) {
        ui_put(out->label, "-");
        out->led_color = t->dim;
        return;
    }
    char *o = c_put_pad2(out->label, (uint32_t)target + 1u);
    *o++ = ' ';
    a_put_n(o, cap - (int)(o - out->label), fw->presets->name(target));
}

/* ---- Overlay triggers & edge detection --------------------------------------------------------- */
UI_CUSTOM_COLD void ui_custom_set_hold_overlay(uint8_t pct, const char *label)
{
    adp.hold_pct = pct > 100u ? 100u : pct;
    if (label && label[0])
        a_put_n(adp.hold_label, (int)sizeof(adp.hold_label), label);
    else if (pct == 0u)
        adp.hold_label[0] = '\0';
}

UI_CUSTOM_COLD uint8_t ui_custom_hold_pct(void) { return adp.hold_pct; }
UI_CUSTOM_COLD const char *ui_custom_hold_label(void) { return adp.hold_label; }

UI_CUSTOM_COLD bool ui_custom_handles_view(int page, int mode, int ppage)
{
    if (page >= 0) return false;
    if (mode == 0 || mode == MODE_MOVE_ID) return true;
    if (mode == MODE_SETTINGS_ID && ppage == 2) return true; /* Tiny/Dual Quick Menu modal */
    return false;
}

UI_CUSTOM_COLD void ui_custom_adapter_build(const ui_fw_view_t *fw, ui_custom_home_state_t *out)
{
    for (unsigned i = 0; i < sizeof(*out); i++)
        ((uint8_t *)out)[i] = 0;

    out->theme_idx = ui_custom_theme_idx();
    const ui_custom_theme_t *th = ui_custom_get_theme(out->theme_idx);

    bool is_perf_home = fw->prefs && fw->prefs->perf && !fw->cv && !fw->sv &&
                        fw->page < 0 && fw->mode != MODE_MOVE_ID;
    out->chain_view    = !is_perf_home;
    out->is_perf_mode  = (fw->prefs && fw->prefs->perf != 0);

    int cur = (fw->ph_pend >= 0) ? fw->ph_pend : (fw->presets ? fw->presets->current() : -1);
    const struct ui_prefs *pf = fw->prefs;
    out->preset_num     = (cur >= 0 && cur < 250) ? (uint8_t)(cur + 1) : 0u;
    out->preset_edited  = (fw->ph_pend < 0 && cur >= 0 && fw->presets && fw->presets->edited &&
                           fw->presets->edited() != 0);
    out->preset_pending = (fw->ph_pend >= 0);
    a_put_n(out->name, (int)sizeof(out->name), cur >= 0 && fw->presets ? fw->presets->name(cur) : 0);
    if (!out->name[0]) ui_put(out->name, "No Preset");
    out->name_size = pf->name_size;
    if (out->preset_edited) out->edited_txt = pf->compare ? "Saved" : pf->edited_word ? "Edited" : "*";
    if (!out->preset_pending) ui_c_vol(out->vol);
    out->live = pf->live != 0;
    for (int i = 0; i < 4; i++) {
        const char *nm = pf->scene_name ? pf->scene_name(i) : 0;
        a_put_n(out->scene_name[i], (int)sizeof(out->scene_name[i]), nm ? nm : "Scene 1");
        if (!nm) out->scene_name[i][6] = (char)('1' + i);
    }
    out->show_bar = pf->show_bar != 0;
    out->show_dsp = pf->show_dsp != 0 && fw->dsp_pct >= 0;
    out->names    = pf->names != 0;
    out->tiles    = pf->tiles;
    out->meters   = ui_c_meter(UI_MTR_OUT, &out->mtr_out);

    out->bpm = pf->bpm ? pf->bpm : fw->drums->bpm ? fw->drums->bpm : 120u;
    out->drums_run  = fw->drums->run != 0;
    out->loop_state = fw->looper->state != 4u ? fw->looper->state : 0u;
    out->dsp_load = (fw->dsp_pct < 0) ? 0u : (fw->dsp_pct > 100 ? 100u : (uint8_t)fw->dsp_pct);
    ui_c_stat(&out->stat);

    out->is_tiny_stomp   = (pf->knob_only & UI_KO_ON) != 0;
    out->has_menu_icon   = (pf->knob_only & UI_KO_ICON) != 0;
    out->has_preset_page = (fw->has_preset_page != 0);
    out->show_scenes     = pf->scene != 0;

    out->active_scene  = pf->scene >= 1u && pf->scene <= 4u ? (uint8_t)(pf->scene - 1u) : 0u;
    out->perf_focus    = (!out->chain_view && fw->on_preset >= 0) ? (uint8_t)fw->on_preset : 0u;
    out->moving_block  = (fw->mode == MODE_MOVE_ID);

    /* the chain in its order (fixed, or free: up to 12 blocks and a Split's two rows) */
    bool free_ch = (fw->chain && fw->chain->free != 0);
    int split_b  = (free_ch && fw->chain && fw->chain->row &&
                    fw->chain->split >= 0 && fw->chain->split < fw->ni &&
                    fw_in_chain(fw, fw->chain->split))
                 ? (int)fw->chain->split : -1;

    out->free_chain   = free_ch;
    out->has_split    = (split_b >= 0);
    out->split_active = (split_b >= 0) ? fw_block_on(fw, split_b) : false;

    int order[UI_MAXB];
    int n_ord = 0;
    int n_all = (split_b >= 0) ? 1 : 0;
    for (int b = 0; b < fw->ni && n_ord < UI_MAXB; b++) {
        if (!fw_in_chain(fw, b)) continue;
        if (b == split_b) continue;
        order[n_ord++] = b;
        n_all++;
    }
    /* Insertion sort by firmware chain position POS[b] */
    for (int i = 1; i < n_ord; i++) {
        int key = order[i];
        float kp = fw_pos_val(fw, key);
        int j = i - 1;
        while (j >= 0 && (fw_pos_val(fw, order[j]) > kp ||
               (fw_pos_val(fw, order[j]) == kp && order[j] > key))) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }

    float split_pos = (split_b >= 0) ? fw_pos_val(fw, split_b) : 1e9f;
    int sel_mapped = -1;
    int cnt = 0;
    int n_main = (split_b >= 0) ? 1 : 0;
    int n_row_a = 0, n_row_b = 0;
    for (int i = 0; i < n_ord && cnt < UI_CUSTOM_MAX_BLOCKS; i++) {
        int b = order[i];
        uint8_t lane = 0;
        if (split_b >= 0 && fw->chain && fw->chain->row) {
            int r = a_round(fw->chain->row[b]);
            if (r == 1 || r == 2) lane = (uint8_t)r;
        }
        if (lane == 0u) n_main++;
        else if (lane == 1u) n_row_a++;
        else if (lane == 2u) n_row_b++;

        bool is_post = (split_b >= 0 && lane == 0u && fw_pos_val(fw, b) > split_pos);
        populate_block(fw, b, lane, is_post, &out->blocks[cnt]);
        if (!fw->on_preset && fw->sel == b) sel_mapped = cnt;
        cnt++;
    }
    if (split_b >= 0)
    {
        populate_block(fw, split_b, 0, false, &out->split_block);
        if (out->split_active && out->tiles != 2u) {       /* (what is in its rows, short) */
            char *o = ui_put_u(out->split_block.info, (uint32_t)n_row_a);
            ui_put_u(ui_put(o, " / "), (uint32_t)n_row_b);
        }
    }

    bool can_add = (free_ch && fw->chain && fw->chain->add && n_all < (int)fw->chain->max);
    out->has_add     = can_add;
    out->has_add0    = can_add && (n_main > 0);
    out->split_add_a = can_add && split_b >= 0 && (n_row_a < 4);
    out->split_add_b = can_add && split_b >= 0 && (n_row_b < 4);

    /* Explicit focus target mapping for Chain View / Split View */
    enum {
        FW_SEL_ADD  = UI_MAXB,
        FW_SEL_ADD0 = UI_MAXB + 1,
        FW_SEL_ADDA = UI_MAXB + 2,
        FW_SEL_ADDB = UI_MAXB + 3
    };
    if (out->chain_view) {
        if (fw->on_preset == 1)       out->chain_focus = UI_CF_PRESET;
        else if (fw->on_preset == 2)  out->chain_focus = UI_CF_SCENE;
        else if (fw->on_preset == 3)  out->chain_focus = UI_CF_SCENE_PICK;
        else if (fw->on_preset == 4)  out->chain_focus = UI_CF_GEAR;
        else if (fw->on_preset == 5)  out->chain_focus = UI_CF_MENU;
        else if (fw->on_preset == 9)  out->chain_focus = UI_CF_BACK;
        else if (fw->sel == FW_SEL_ADD0) out->chain_focus = UI_CF_ADD0;
        else if (fw->sel == FW_SEL_ADD)  out->chain_focus = UI_CF_ADD;
        else if (fw->sel == FW_SEL_ADDA) out->chain_focus = UI_CF_ADDA;
        else if (fw->sel == FW_SEL_ADDB) out->chain_focus = UI_CF_ADDB;
        else if (split_b >= 0 && fw->sel == split_b) out->chain_focus = UI_CF_SPLIT;
        else out->chain_focus = UI_CF_BLOCK;
    }

    if (out->moving_block && sel_mapped >= 0) {
        uint8_t lane = out->blocks[sel_mapped].lane;
        int pos = 0, tot = 0;
        if (lane > 0u) {
            for (int i = 0; i < cnt; i++) {
                if (out->blocks[i].lane == lane) {
                    tot++;
                    if (i <= sel_mapped) pos++;
                }
            }
        } else {
            float sel_pos_v = fw_pos_val(fw, order[sel_mapped]);
            for (int i = 0; i < cnt; i++) {
                if (out->blocks[i].lane == 0u) {
                    tot++;
                    if (i <= sel_mapped) pos++;
                }
            }
            if (split_b >= 0) {
                tot++;
                if (split_pos < sel_pos_v) pos++;
            }
        }
        out->move_pos   = (uint8_t)pos;
        out->move_total = (uint8_t)tot;
    }

    out->block_count    = (uint8_t)cnt;
    out->selected_block = (int8_t)sel_mapped;

    build_footswitch_card(fw, 0, th, &out->fs[0]);
    build_footswitch_card(fw, 1, th, &out->fs[1]);
    static const char *const UI_CUSTOM_RO mode_names[5] = {"Stomp", "Presets", "Scenes", "Stomp", "Looper"};
    const uint8_t fm = pf->fs_mode % 5u, ls = fw->looper->state;
    ui_put(out->fs_mode[0], fm == 4u ? ui_c_loop_st() : mode_names[fm]);
    if (fm != 4u) ui_put(out->fs_mode[1], mode_names[fm]);
    else if (ls >= 1u && ls <= 4u) ui_put(ui_put_u(out->fs_mode[1], fw->looper->secs), " s");
    for (int i = 0; i < 2 && (ls == 2u || ls == 3u); i++)
        if (pf->fs[i] == UI_FS_LOOP_A(fw->nb) || pf->fs[i] == UI_FS_LOOP_B(fw->nb)) out->fs_pos = (uint8_t)(1u + fw->looper->pos / 4u);

    out->menu_open = fw->mode == MODE_SETTINGS_ID && fw->ppage == 2;
    out->menu_idx = fw->ssel < 0 ? 0u : fw->ssel >= UI_CUSTOM_MENU_ITEMS ? UI_CUSTOM_MENU_ITEMS - 1u : (uint8_t)fw->ssel;
    if (out->menu_open) {                                  /* (only what is true and changes; no made-up values) */
        if (ls) a_put_n(out->menu_pills[2], (int)sizeof(out->menu_pills[2]), ui_c_loop_st());
        if (fw->drums->run) ui_put(ui_put_u(out->menu_pills[3], fw->drums->bpm), " BPM");
        if (pf->compare) ui_put(out->menu_pills[4], "Saved");
        else if (out->preset_edited) ui_put(out->menu_pills[4], "Edited");
        if (out->preset_num) c_put_pad2(ui_put(out->menu_pills[5], "P"), out->preset_num);
        else ui_put(out->menu_pills[5], "--");
        ui_put(out->menu_pills[6], out->free_chain ? "Free Chain" : "Fixed Chain");
        ui_put(out->menu_pills[7], out->live ? "Live" : out->is_perf_mode ? "Performance" : "Chain");
    }

    if (fw->msg_ticks > 0 && fw->msg && fw->msg[0]) {
        a_put_n(out->popup_text, (int)sizeof(out->popup_text), fw->msg);
        out->popup_level = ui_c_level(fw->msg);
    } else if (fw->hint) {
        ui_put(out->popup_text, fw->hint == 1 ? "Turn: Preset   Press: Select   Hold: Menu" : "Turn: Select   Press: Open   Hold: Menu");
        out->popup_level = UI_CTOAST_MUTED;
    }

    /* a hold's progress */
    out->hold_pct = adp.hold_pct;
    ui_put(out->hold_label, adp.hold_label);
}

UI_CUSTOM_FN static uint32_t hash_state(const ui_custom_home_state_t *st)
{
    const uint8_t *p = (const uint8_t *)st;
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof(*st); i++)
        h = (h ^ p[i]) * 16777619u;
    return h ? h : 1u;
}

UI_CUSTOM_COLD void ui_custom_adapter_render(const ui_fw_view_t *fw, bool force_full)
{
    static ui_custom_home_state_t st UI_CUSTOM_OCRAM;
    ui_custom_adapter_build(fw, &st);
    uint32_t h = hash_state(&st);
    if (!force_full && h == adp.last_frame_hash)
        return;
    adp.last_frame_hash = h;
    ui_custom_present(&st, force_full);
}

UI_CUSTOM_COLD void ui_custom_force_theme(int idx)
{
    adp.forced_theme_plus1 = (idx >= 0 && idx < UI_CTHEME_COUNT) ? (uint8_t)(idx + 1) : 0u;
    adp.last_frame_hash = 0u;
}

UI_CUSTOM_COLD void ui_custom_force_style(int idx)
{
    ui_custom_set_style((idx >= 0 && idx < UI_CSTYLE_COUNT && idx != 2) ? (uint8_t)idx : UI_CSTYLE_AEON);
    adp.last_frame_hash = 0u;
}
