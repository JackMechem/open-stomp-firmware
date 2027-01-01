/* Included by ui.c (CUSTOM_HOME=1). What the screen shows, as a shell gets it (struct oss_desc, sdk/shell/osshell_abi.h):
 * the firmware's half of the New Interface, and of any other shell. It says nothing about how it is drawn. In .res.
 * ui_shell.c keeps the description (ui_desc) and calls what draws it. */

/* Copy s, up to a tab (what follows it is its help), into d, which is zero already */
UI_COLD static void ds_str(char *d, unsigned n, const char *s)
{
    for (unsigned i = 0; s && i + 1 < n && s[i] && s[i] != '\t'; i++) d[i] = s[i];
}
#define DS(d, s) ds_str(d, sizeof(d), s)
UI_COLD static int ds_same(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

/* ---- every screen: the head ---------------------------------------------------------------------- */
static struct { char label[24]; uint8_t pct; } ds_hold UI_OCRAM;   /* a hold's wait (ui_hold_progress) */
UI_COLD static void ds_hold_set(int pct, const char *label)
{
    ds_hold.pct = pct > 100 ? 100 : (uint8_t)pct;
    if (pct && !(label && label[0])) return;
    for (unsigned i = 0; i < sizeof ds_hold.label; i++) ds_hold.label[i] = 0;
    DS(ds_hold.label, label);
}
/* a message that something went wrong, or is about to: red */
UI_COLD uint8_t ui_c_level(const char *t)
{
    static const char *const UI_RES_RO bad[] = {"ould not ", "ouldn't ", "Not saved", "verload", "attery low", "near its limit", "not available", "no output"};
    for (; *t; t++)
        for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            int k = 0;
            while (bad[i][k] && bad[i][k] == t[k]) k++;
            if (!bad[i][k]) return OSS_MSG_RED;
        }
    return OSS_MSG_ACCENT;
}
UI_COLD struct oss_desc *ui_desc_begin(int kind)           /* an empty one: what is connected, the battery */
{
    static const char *const UI_RES_RO en[8] = {0, "Vol", "Wah", "Exp", "Exp 1", "Exp 2", "Exp 3", "Exp 4"};
    struct oss_desc *d = ui_shell_desc(kind);
    struct oss_head *h = &d->h;
    h->bat_pct = (int8_t)pw.pct;
    h->bat_show = PF.battery;
    h->flags = (pw.charging ? OSS_F_CHARGING : 0) | (pw.bt ? OSS_F_BT : 0) | (pw.host ? OSS_F_USB : 0) | (KO(UI_KO_ON) ? OSS_F_KNOB_ONLY : 0);
    DS(h->exp, en[pw.exp & 7]);
    return d;
}
UI_COLD static struct oss_desc *ds_begin(int kind)         /* and what the tuner doesn't show: the DSP load, a message, a hold */
{
    struct oss_desc *d = ui_desc_begin(kind);
    struct oss_head *h = &d->h;
    if (PF.show_dsp && dsp_pct >= 0) h->flags |= OSS_F_SHOW_DSP;
    h->dsp_load = dsp_pct < 0 ? 0 : dsp_pct <= 100 ? (uint8_t)dsp_pct : kind <= OSS_CHAIN ? 100 : 0;
    h->bpm = PF.bpm ? PF.bpm : DRU.bpm ? DRU.bpm : 120u;
    if (msg_ticks && msg[0]) {
        DS(h->msg, msg);
        h->msg_level = ui_c_level(msg);
    }
    h->hold_pct = ds_hold.pct;
    DS(h->hold, ds_hold.label);
    return d;
}
UI_COLD static int ds_meter(int m, struct oss_meter *o)    /* meter m; 0: Level Meters is off */
{
    if (!M) return 0;
    o->lit = (uint8_t)mtr_px(M->lv[m], 120);
    o->peak = (uint8_t)mtr_px(M->hold[m], 120);
    return 1;
}

/* ---- the colours of what is told: final ones, for the colours the shell draws in (its LOOK: theme_look) ---- */
UI_COLD static uint16_t ds_ink(uint16_t c)                 /* c, to be seen on them: dark on light ones */
{
    for (int k = 0; (look_flags & OSS_T_LIGHT) && ui_lum(c) > 130 && k < 24; k++) c = mix(c, 0, 1);
    return c;
}
UI_COLD static uint16_t ds_color(int b, uint16_t *bg)      /* block b's, and a tint of it to fill with */
{
    const int mono = look_flags & OSS_T_MONO;
    uint16_t c = mono ? TEXT : ds_ink(bcol(b));
    if (bg) *bg = mono ? SEL : mix(PANEL, c, 3);
    return c;
}

/* ---- Home and the chain ---------------------------------------------------------------------------- */
UI_COLD static int ds_none(int b, const char *v)           /* "None" as an Amp's model or a Cab's IR */
{
    int k = kindof(b);
    return (k == 2 || k == 3) && ds_same(v, "None");
}
UI_COLD static int ds_model(int b, char *o)                /* its type, model or IR (o: 36); 1: an Amp or a Cab with none */
{
    *o = 0;
    if (!NP(b)) return 0;
    const struct ui_param *p = PRM(b);
    if (p->fmt != UI_LIST) return 0;
    fmt_value(o, p, *p->v);
    if (ds_none(b, o)) { put(o, kindof(b) == 2 ? "No Model" : "No IR"); return 1; }
    if (NP(b) > 1 && p[1].fmt == UI_LIST && ds_same(p[1].name, "Variant")) {
        char v[36];
        int n = 0;
        fmt_value(v, &p[1], *p[1].v);
        while (o[n]) n++;
        if (n < 34) { o[n++] = ' '; o[n] = 0; for (int i = 0; v[i] && n < 35; i++) { o[n++] = v[i]; o[n] = 0; } }
    }
    return 0;
}
UI_COLD static uint16_t ds_dsp(int b) { char t[8]; return block_dsp(b, t, 0) ? BDSP[b] : 0; }   /* build 185 */
UI_COLD static void ds_block(int b, int l, int post, struct oss_block *o)
{
    static const char UI_RES_RO id[OSS_I_SPLIT + 1][6] = {"Gate", "OD", "Amp", "Cab", "EQ", "Mod", "Dly", "Rev", "Wah", "Split"};
    char v[36], w[36];
    int k = B[b].kind ? (int)B[b].kind - 1 : b;
    o->icon = (uint8_t)(B[b].icon == UI_IC_WAH ? OSS_I_WAH : B[b].icon == UI_IC_SPLIT || (CH.free && CH.split == b) ? OSS_I_SPLIT
                        : k >= 0 && k < 8 ? k : OSS_I_DRIVE);
    o->num = (uint8_t)copy_no(b);
    char *q = put(o->id, id[o->icon]);
    if (o->num) { if (q - o->id < 4) *q++ = ' '; q[0] = (char)('0' + o->num); q[1] = 0; }
    DS(o->name, B[b].name);
    o->color = ds_color(b, &o->bg);
    o->lane = (uint8_t)l;
    const int none = ds_model(b, v);                       /* (switched on, it still does nothing) */
    o->flags = (uint8_t)((none ? OSS_B_EMPTY : is_on(b) ? OSS_B_ON : 0) | (post ? OSS_B_POST : 0));
    tile_info(b, w, 400);
    const int same = ds_same(v, w);                        /* (the tile says the same: short too) */
    const char *m = v;                                     /* "10 SVT-VR Normal": without the slot's number */
    while (*m >= '0' && *m <= '9') m++;
    m = m > v && *m == ' ' ? m + 1 : v;
    DS(o->model, m);
    DS(o->info, same ? m : w);
    ds_meter(UI_MTR_B(b), &o->in);
    ds_meter(UI_MTR_B(b) + 1, &o->out);
    o->dsp = ds_dsp(b);
}
UI_COLD static void ds_foot(int side, struct oss_foot *f)  /* a footswitch: what a press does now */
{
    char *o = f->label;
    const int cap = (int)sizeof f->label;
    f->led = PF.fs_tag_bg ? PF.fs_tag_bg : ACCENT;         /* (the light's own colour when lights.h gives it) */
    if (PF.fs_txt[side]) {                                 /* (Per Preset: the control, its value) */
        DS(f->label, PF.fs_txt[side]);
        DS(f->state, PF.fs_st[side]);
        return;
    }
    int a = PF.fs[side], nb = NB > 0 ? NB : 8;
    int b = PF.fs_blk[side] && PF.fs_blk[side] <= NI ? (int)PF.fs_blk[side] - 1 : a >= 2 && a - 2 < nb ? a - 2 : -1;
    if (b >= 0) {
        int on = b < NI && is_on(b);
        DS(f->label, B[b].name);
        put(f->state, on ? "On" : "Off");
        f->led = !on ? OFF : PF.fs_tag_bg ? PF.fs_tag_bg : ds_color(b, 0);
    } else if (a == UI_FS_TAP(nb)) put_u(put(o, "Tap "), PF.bpm ? PF.bpm : 120u);
    else if (a == UI_FS_LOOP_A(nb) || a == UI_FS_LOOP_B(nb)) put(o, loop_label(a == UI_FS_LOOP_B(nb)));
    else if (a >= UI_FS_SCENE_PREV(nb) && a < UI_FS_SCENE_1(nb) + UI_SCENES) {
        int cur = PF.scene ? (int)PF.scene - 1 : 0;
        int to = (a == UI_FS_SCENE_PREV(nb) ? cur + 3 : a == UI_FS_SCENE_NEXT(nb) ? cur + 1 : a - UI_FS_SCENE_1(nb)) & 3;
        const char *nm = PF.scene_name ? PF.scene_name(to) : 0;
        o = put_u(put(o, nm ? "" : "Scene "), (uint32_t)to + 1u);
        if (nm) { *o++ = ' '; ds_str(o, (unsigned)cap - 2u, nm); }
    } else {
        int to = step_preset(a ? 1 : -1);
        if (to < 0) { put(o, "-"); f->led = OFF; return; }
        two(o, to + 1);
        while (*o) o++;
        *o++ = ' ';
        ds_str(o, (unsigned)(cap - (o - f->label)), P->name(to));
    }
}
/* The knob's stops on Performance Home are the shell's (its LAYOUT): the one with this action as ui.c's on_preset; 0: a stop
 * that isn't there now, or that ui.c can't run (osshell_abi.h says which) */
UI_COLD static int ds_stop(const struct oss_layout *l, int i)
{
    switch (l->stop[i].press) {
    case OSS_A_MENU:        return MICON() ? 5 : 0;
    case OSS_A_PRESETS:     return 1;
    case OSS_A_TURN:        return l->stop[i].turn == OSS_A_SCENE && PF.scene ? 2 : 0;
    case OSS_A_PRESET_PAGE: return PG ? 4 : 0;
    case OSS_A_CHAIN:       return 6;
    case OSS_A_SAVE:        return P ? 8 : 0;
    case OSS_A_SETTINGS:    return 7;
    }
    const int b = l->stop[i].press - OSS_A_BLOCK_1;
    return b >= 0 && b < ui_desc.u.home.nblocks ? PH_BLOCK + b : 0;
}
static int ds_seen UI_OCRAM;                               /* what decides the stops, as Home was described last */
UI_COLD static int ds_key(void)
{
    return (P ? P->current() & 1023 : 0) | (PF.scene != 0) << 10 | (PG != 0) << 11 | (PF.live != 0) << 12 | NB << 13 | PF.knob_only << 18;
}
UI_COLD static void ds_home(int menu)
{
    ds_seen = ds_key();
    const int perf = PF.perf && !cv && !sv && mode != MODE_MOVE;
    struct oss_desc *d = ds_begin(perf ? OSS_HOME : OSS_CHAIN);
    struct oss_head *h = &d->h;
    struct oss_home *o = &d->u.home;
    uint32_t f = 0;
#define DF(is, bit) do { if (is) f |= (bit); } while (0)
    const int cur = ph_pend >= 0 ? ph_pend : P ? P->current() : -1, ls = LPU.state;
    DF(PF.perf, OSS_H_PERF);
    DF(ph_pend >= 0, OSS_H_PENDING);
    DF(ph_pend < 0 && cur >= 0 && P->edited && P->edited(), OSS_H_EDITED);
    o->preset = cur >= 0 && cur < 250 ? (uint8_t)(cur + 1) : 0;
    DS(o->name, cur >= 0 && P ? P->name(cur) : 0);
    if (!o->name[0]) put(o->name, "No Preset");
    o->name_size = PF.name_size;
    if (f & OSS_H_EDITED) put(o->mark, PF.compare ? "Saved" : PF.edited_word ? "Edited" : "*");
    if (ph_pend < 0) pvol_label(o->vol);
    DF(PF.live, OSS_H_LIVE);
    for (int i = 0; i < 4; i++) {
        const char *nm = PF.scene_name ? PF.scene_name(i) : 0;
        if (nm) DS(o->scenes[i], nm); else put_u(put(o->scenes[i], "Scene "), (uint32_t)i + 1u);
    }
    DF(PF.show_bar, OSS_H_BAR);
    DF(PF.names, OSS_H_NAMES);
    DF(PF.scene, OSS_H_SCENES);
    DF(PG, OSS_H_PRESET_PAGE);
    DF(ds_meter(UI_MTR_OUT, &o->out), OSS_H_METERS);
    DF(DRU.run, OSS_H_DRUMS);
    DF(mode == MODE_MOVE, OSS_H_MOVING);
    o->tiles = PF.tiles;
    o->loop = ls != 4 ? (uint8_t)ls : 0;
    o->scene = PF.scene >= 1 && PF.scene <= 4 ? (uint8_t)(PF.scene - 1) : 0;
    if (KO(UI_KO_ICON)) h->flags |= OSS_F_MENU_ICON | (on_preset == 5 ? OSS_F_MENU_SEL : 0);
    if (on_preset == CV_BACK) h->flags |= OSS_F_BACK_SEL;

    /* the chain in its order (fixed, or free: up to 12 blocks and a Split's two rows) */
    const int sp = CH.free && CH.row && CH.split >= 0 && CH.split < NI && in_chain(CH.split) ? CH.split : -1;
    int8_t ord[UI_MAXB];
    int n = 0, sel_at = -1, cnt = 0, lanes[3] = {sp >= 0, 0, 0};
#define DPOS(b) (POS ? POS[b] : (float)(b))
    for (int b = 0; b < NI && n < UI_MAXB; b++) {
        if (!in_chain(b) || b == sp) continue;
        int j = n++;
        for (; j > 0 && DPOS(ord[j - 1]) > DPOS(b); j--) ord[j] = ord[j - 1];
        ord[j] = (int8_t)b;
    }
    DF(CH.free, OSS_H_FREE);
    for (; cnt < n && cnt < OSS_MAX_BLOCKS; cnt++) {
        int b = ord[cnt], l = sp >= 0 ? iround(CH.row[b]) : 0;
        if (l < 0 || l > 2) l = 0;
        lanes[l]++;
        ds_ord[cnt] = (int8_t)b;
        ds_block(b, l, sp >= 0 && !l && DPOS(b) > DPOS(sp), &o->blocks[cnt]);
        if (!on_preset && sel == b) sel_at = cnt;
    }
    if (sp >= 0) {
        DF(1, OSS_H_SPLIT);
        DF(is_on(sp), OSS_H_SPLIT_ON);
        ds_block(sp, 0, 0, &o->split);
        if (is_on(sp) && PF.tiles != 2)                    /* (what is in its rows, short) */
            put_u(put(put_u(o->split.info, (uint32_t)lanes[1]), " / "), (uint32_t)lanes[2]);
    }
    if (CH.free && CH.add && n + (sp >= 0) < CH.max) {
        DF(1, OSS_H_ADD_LAST);
        DF(lanes[0] > 0, OSS_H_ADD_FIRST);
        DF(sp >= 0 && lanes[1] < 4, OSS_H_ADD_A);
        DF(sp >= 0 && lanes[2] < 4, OSS_H_ADD_B);
    }
    o->nblocks = (uint8_t)cnt;
    o->block = (int8_t)sel_at;
    if (mode == MODE_MOVE && sel_at >= 0) {                /* its place in its lane (main: the Split is in it too) */
        const int l = o->blocks[sel_at].lane;
        for (int i = 0; i < cnt; i++)
            if (o->blocks[i].lane == l) { o->move_total++; o->move_pos += i <= sel_at; }
        if (!l && sp >= 0) { o->move_total++; o->move_pos += DPOS(sp) < DPOS(ord[sel_at]); }
    }
    o->flags = f;
    o->stop = OSS_NO_STOP;
    if (perf && on_preset) {
        const struct oss_layout *l = ui_shell_layout();
        int first = OSS_NO_STOP;
        for (int i = l->nstops - 1; i >= 0; i--) {
            const int s = ds_stop(l, i);
            if (s) first = i;
            if (s == (on_preset == 3 ? 2 : on_preset)) o->stop = (uint8_t)i;
        }
        if (o->stop == OSS_NO_STOP && first != OSS_NO_STOP) {   /* (on one this shell hasn't: never out of sight) */
            o->stop = (uint8_t)first;
            on_preset = ds_stop(l, first);
        }
        if (on_preset == 3) o->flags |= OSS_H_STOP_ON;
    }
    if (!perf) {
        static const uint8_t UI_RES_RO at[10] = {OSS_C_BLOCK, OSS_C_PRESET, OSS_C_SCENE, OSS_C_SCENE_PICK, OSS_C_PRESET_PAGE, OSS_C_MENU,
                                                 OSS_C_BLOCK, OSS_C_BLOCK, OSS_C_BLOCK, OSS_C_BACK};
        int c = on_preset > 0 && on_preset < 10 ? at[on_preset] : OSS_C_BLOCK;
        if (c == OSS_C_BLOCK) c = sel == SEL_ADD0 ? OSS_C_ADD_FIRST : sel == SEL_ADD ? OSS_C_ADD_LAST : sel == SEL_ADDA ? OSS_C_ADD_A
                                : sel == SEL_ADDB ? OSS_C_ADD_B : sp >= 0 && sel == sp ? OSS_C_SPLIT : OSS_C_BLOCK;
        o->chain_focus = (uint8_t)c;
    }

    /* the footswitches; over them the mode, in Looper mode the looper's state and its seconds */
    static const char *const UI_RES_RO fm[5] = {"Stomp", "Presets", "Scenes", "Stomp", "Looper"};
    const int m = PF.fs_mode % 5;
    for (int i = 0; i < 2; i++) {
        ds_foot(i, &o->fs[i]);
        if ((ls == 2 || ls == 3) && (PF.fs[i] == UI_FS_LOOP_A(NB) || PF.fs[i] == UI_FS_LOOP_B(NB))) o->loop_pos = (uint8_t)(1u + LPU.pos / 4u);
    }
    put(o->fs_mode[0], m == 4 ? loop_st[ls % 6] : fm[m]);
    if (m != 4) put(o->fs_mode[1], fm[m]);
    else if (ls >= 1 && ls <= 4) put(put_u(o->fs_mode[1], LPU.secs), " s");

    if (menu) {                                            /* (its values: only what is true and changes; main.c's g_menu_new) */
        h->flags |= OSS_F_MENU_OPEN;
        const int last = MG[0].n < OSS_MAX_MENU ? MG[0].n - 1 : OSS_MAX_MENU - 1;
        h->menu_idx = ssel < 0 ? 0 : ssel > last ? (uint8_t)last : (uint8_t)ssel;
        for (int i = 0; i <= last; i++) DS(h->menu[i].name, MG[0].p[i].name);
        if (last > 7) {
            if (ls) DS(h->menu[2].value, loop_st[ls % 6]);
            if (DRU.run) put(put_u(h->menu[3].value, DRU.bpm), " BPM");
            if (PF.compare) put(h->menu[4].value, "Saved");
            else if (f & OSS_H_EDITED) put(h->menu[4].value, "Edited");
            if (o->preset) two(put(h->menu[5].value, "P"), o->preset); else put(h->menu[5].value, "--");
            put(h->menu[6].value, CH.free ? "Free Chain" : "Fixed Chain");
            put(h->menu[7].value, PF.live ? "Live" : PF.perf ? "Performance" : "Chain");
        }
    }
    if (!h->msg[0] && NX.hint) {
        put(h->msg, on_preset ? "Turn: Select   Press: Open   Hold: Menu" : "Turn: Preset   Press: Select   Hold: Menu");
        h->msg_level = OSS_MSG_MUTED;
    }
#undef DF
}

/* ---- pages, EQs, rows, the name page ----------------------------------------------------------------- */
#define DG (&ui_desc.u.page)
UI_COLD static void ds_page(int kind, const char *title)
{
    struct oss_head *h = &ds_begin(kind)->h;
    struct oss_page *g = DG;
    if (back_on()) h->flags |= OSS_F_BACK_SEL;
    if (mbtn()) h->flags |= OSS_F_MENU_ICON;
    if (menu_on()) h->flags |= OSS_F_MENU_SEL;
    int cur = P ? P->current() : -1;
    if (cur >= 0) { two(g->preset, cur + 1); if (P->edited()) put(g->preset + (cur > 98 ? 3 : 2), "*"); }
    DS(g->title, title);
}
/* what the knob does here, for a line at the bottom: turning; pressing (press); going back. h: help in its place */
UI_COLD static void ds_hint(const char *press, int edit, const char *h)
{
    char *o = DG->hint;
    if (h) { *o = 0; while (o < DG->hint + sizeof DG->hint - 1 && *h) *o++ = *h++; *o = 0; return; }
    if (edit) { put(o, "Turn: Change    Press: Done"); return; }
    if (ui_desc.h.flags & (OSS_F_MENU_SEL | OSS_F_BACK_SEL)) press = ui_desc.h.flags & OSS_F_MENU_SEL ? "Menu" : "Back";
    put(put(put(put(o, "Turn: Select   Press: "), press), "   "), KO(UI_KO_ON) ? "Hold: Back" : "Home: Back");
}
/* what pressing an action does, from its name: "Clear the chain": Clear */
UI_COLD static const char *ds_act(const char *nm)
{
    static const char *const UI_RES_RO v[11] = {"Save", "Rename", "Compare", "Discard", "Clear", "Delete", "Reset", "Add", "Remove", "Cancel", "Start"};
    for (int i = 0; i < 11; i++) {
        int k = 0;
        while (v[i][k] && nm[k] == v[i][k]) k++;
        if (!v[i][k] && (!nm[k] || nm[k] == ' ')) return v[i];
    }
    return ds_same(nm, "Chain Type") ? "Switch" : "OK";
}
/* a button on a page (Learn Normalize) has a value: it is what the button is doing now, and a press stops it */
UI_COLD static const char *ds_run(const struct ui_param *p)
{
    const char *l = p->v ? rlab(p, 0) : 0;
    return l && l[0] ? l : 0;
}
UI_COLD static const char *ds_verb(const struct ui_param *p)
{
    return p->readonly & UI_RO ? "-" : p->fmt == UI_ONOFF ? "Switch" : p->fmt == UI_ACTION ? (!p->v ? ds_act(p->name) : ds_run(p) ? "Stop" : "Start")
         : p->fmt == UI_GO || (p->fmt == UI_LIST && !PF.list_hold && !LONG_LIST(p)) ? "Open" : "Edit";
}
UI_COLD static void ds_val(char *d, unsigned n, const struct ui_param *p, float v)
{
    char t[36];
    fmt_value(t, p, v);
    ds_str(d, n, t);
}
UI_COLD static uint8_t ds_pct(const struct ui_param *p, float v)
{
    int k = iround(frac(p, v) * 100.0f);
    return k < 0 ? 0 : k > 100 ? 100 : (uint8_t)k;
}
UI_COLD static void ds_card(struct oss_param *d, const struct ui_param *p, int selected)
{
    const int bar = is_dialf(p->fmt) || LONG_LIST(p);
    DS(d->label, p->name);
    d->flags = (uint16_t)(OSS_P_VALID | (selected ? OSS_P_SEL : 0));
    if (p->fmt == UI_ACTION) {                             /* (no value or range of its own) */
        const char *l = ds_run(p);
        while (l && *l && !(*l >= '0' && *l <= '9')) l++;   /* "Learning 45 %": 45 % and its bar */
        DS(d->value, l ? l : "Start");
        if (l) d->flags |= OSS_P_BAR;
        for (; l && *l >= '0' && *l <= '9'; l++) d->pct = (uint8_t)(d->pct * 10 + (*l - '0'));
        return;
    }
    ds_val(d->value, sizeof d->value, p, *p->v);
    d->pct = ds_pct(p, *p->v);
    if (p->min < 0 && p->max > 0 && bar && !is_log(p->fmt)) d->pct0 = ds_pct(p, 0);   /* (either side of 0) */
    d->flags |= (uint16_t)((bar ? OSS_P_BAR : 0) | (PF.dials && is_dialf(p->fmt) ? OSS_P_DIAL : 0) |
                           (selected && editing ? OSS_P_EDIT : 0) | (p->readonly & UI_RO ? OSS_P_READONLY : 0));
}
/* f (0..1) of a frequency axis, in OSS_FREQ; the neighbour when that is what px pixels need to round as f does */
UI_COLD static int16_t ds_freq(float hz, int px)
{
    float f = cv_x(hz) / (float)(CV_W - 1);
    int w = iround(f * (float)px), e = iround(f * (float)OSS_FREQ);
    while ((e * px + OSS_FREQ / 2) / OSS_FREQ < w) e++;
    while ((e * px + OSS_FREQ / 2) / OSS_FREQ > w) e--;
    return (int16_t)(e < 0 ? 0 : e > OSS_FREQ ? OSS_FREQ : e);
}
UI_COLD static void ds_eq(int b, const struct ui_param *prm, int np, int sp)
{
    static uint8_t last;                                   /* the band shown while the knob is on Type, Preset or Level */
    struct oss_page *g = DG;
    const struct ui_curve *c = B[b].curve;
    ui_desc.h.kind = OSS_EQ;
    cv_init();
    c->response(cv_hz, CV_W, cv_db);
    for (int i = 0; i < OSS_EQ_PTS; i++) {                 /* (tenths of a dB; as above: 1.8 pixels a dB round the same) */
        float db = cv_db[i * (CV_W - 1) / (OSS_EQ_PTS - 1)];
        if (db > 15.0f) db = 15.0f;
        if (db < -15.0f) db = -15.0f;
        int w = iround(db * 1.8f), e = iround(db * 10.0f);
#define EQ_PX(e) (((e) * 18 + ((e) < 0 ? -50 : 50)) / 100)
        while (EQ_PX(e) < w) e++;
        while (EQ_PX(e) > w) e--;
        g->eq_db[i] = (int16_t)e;
    }
    float hz = 0.0f;
    uint8_t p0 = 0, p1 = 0, f0 = 0, f1 = 0;
    int first = np, end = 0, n = 0, graphic = 1;
    for (; n < OSS_EQ_BANDS && c->band && c->band(n, &hz, &p0, &p1); n++) {
        if (n == 0) first = p0;
        end = p1 + 1;
        if (p1 != p0) graphic = 0;
        if (sp >= p0 && sp <= p1) { last = (uint8_t)n; g->flags |= OSS_G_EQ_IN; }
        g->eq_x[n] = ds_freq(hz, 290);
    }
    if (graphic) g->flags |= OSS_G_EQ_GRAPHIC;
    g->eq_n = (uint8_t)n;
    if (last >= n) last = 0;
    g->eq_band = last;
    static const char *const UI_RES_RO tag[7] = {"Lo Cut", "Bass", "Lo Mid", "Mid", "Hi Mid", "Treble", "Hi Cut"};
    for (int i = 0; i < n; i++) {
        c->band(i, &hz, &p0, &p1);
        if (i == last) { f0 = p0; f1 = p1; }
        if (!graphic) { put(g->eq_tag[i], i < 7 ? tag[i] : ""); continue; }
        const char *nm = prm[p0].name;                     /* "1.2 kHz": "1.2K" */
        int k = 0;
        for (; nm[k] && nm[k] != ' ' && k < 5; k++) g->eq_tag[i][k] = nm[k];
        if (nm[k] == ' ' && nm[k + 1] == 'k') g->eq_tag[i][k] = 'K';
        int v = iround(*prm[p0].v);
        char *o = g->eq_val[i];
        if (v) *o++ = v < 0 ? '-' : '+';
        put_u(o, (uint32_t)(v < 0 ? -v : v));
        g->eq_pct[i] = ds_pct(&prm[p0], *prm[p0].v);
    }
    for (int i = f0; n && i <= f1 && g->nparams < 3; i++) {
        struct oss_param *d = &g->params[g->nparams++];
        ds_card(d, &prm[i], sp == i);
        for (unsigned k = 0; k < sizeof d->label; k++) d->label[k] = 0;
        put(d->label, prm[i].fmt == UI_DB ? "Gain" : prm[i].fmt == UI_Q ? "Width (Q)" : "Frequency");
        d->flags &= (uint16_t)~OSS_P_DIAL;                 /* (an EQ page keeps its layout) */
    }
    for (int i = 0; i < np && g->nhdr < 3; i++)            /* what is in no band */
        if (i < first || i >= end) ds_card(&g->hdr[g->nhdr++], &prm[i], sp == i);
}
UI_COLD static void ds_controls(void)                      /* a block's page, the looper's, the drums', the mixer's */
{
    const int b = page, np = NP(b), sp = row_param(b, sel);
    const struct ui_param *prm = PRM(b);
    ds_page(OSS_PAGE, B[b].name);
    struct oss_page *g = DG;
    g->color = ds_color(b, &g->bg);
    g->dsp = ds_dsp(b);
    if (b < NI && in_chain(b) && ds_meter(UI_MTR_B(b), &g->in)) { g->flags |= OSS_G_METERS; ds_meter(UI_MTR_B(b) + 1, &g->out); }
    const int on = is_on(b), on_sel = has_on(b) && sel == 0, rm_sel = has_rm(b) && sp == np;
    g->flags |= (has_on(b) ? OSS_G_HAS_ON : 0) | (on ? OSS_G_ON : 0) | (on_sel ? OSS_G_ON_SEL : 0) | (rm_sel ? OSS_G_REMOVE_SEL : 0);
    const char *verb = on_sel ? "Switch" : rm_sel ? "Remove" : sp >= 0 && sp < np ? ds_verb(&prm[sp]) : "Edit";
    if (has_curve(b)) {
        ds_eq(b, prm, np, sp);
        ds_hint(verb, editing, 0);
        return;
    }

    int start = 0, none = 0;                               /* none: an Amp or a Cab with nothing loaded */
    if (B[b].panel == UI_PANEL_LOOPER) {
        g->panel = OSS_PANEL_LOOPER;
        g->lp_state = LPU.state;
        g->lp_pos = LPU.pos;
        g->lp_tenths = LPU.tenths;
        g->lp_max = LPU.max;
        put(g->text, loop_st[LPU.state % 6]);
        for (; LPU.peak && g->lp_peaks < LPU.npeak && g->lp_peaks < OSS_PEAKS; g->lp_peaks++) g->peaks[g->lp_peaks] = LPU.peak[g->lp_peaks];
    } else if (B[b].panel == UI_PANEL_DRUMS) {
        g->panel = OSS_PANEL_DRUMS;
        ui_desc.h.bpm = DRU.bpm;
        if (DRU.run) g->flags |= OSS_G_DRUMS;
        g->dr_beats = (uint8_t)(DRU.per_beat ? DRU.steps / DRU.per_beat : 4);
        g->dr_beat = (uint8_t)(DRU.per_beat ? DRU.now / DRU.per_beat : 0);
        ds_val(g->dr_name, sizeof g->dr_name, &prm[0], *prm[0].v);
    } else if (M && M->rows && PRM0(b) == M->rows) {
        static const uint8_t UI_RES_RO src[2] = {UI_MTR_OUT, UI_MTR_PLAY};
        g->panel = OSS_PANEL_MIXER;
        for (int i = 0; i < 2; i++) {
            ds_meter(src[i], &g->mix[i]);
            for (int k = 0; k < 2; k++) {                  /* (as above: 28 steps of it are the level's own) */
                uint8_t *m = k ? &g->mix[i].peak : &g->mix[i].lit;
                int s = mtr_px(k ? M->hold[src[i]] : M->lv[src[i]], 28);
                if (*m * 28 / 120 < s) *m = (uint8_t)((s * 120 + 27) / 28);
            }
        }
    } else {
        if (np > 0 && prm[0].fmt == UI_LIST) {             /* the type / model: a row of its own */
            g->flags |= OSS_G_MODEL | (sp == 0 ? OSS_G_MODEL_SEL : 0);
            DS(g->model_label, prm[0].name);
            ds_val(g->model, sizeof g->model, &prm[0], *prm[0].v);
            none = ds_none(b, g->model);
            if (none) put(g->model, kindof(b) == 2 ? "No Model Loaded" : "No IR Loaded");
            start = 1;
        }
        if (kindof(b) == 3) {
            for (int i = start; i < np; i++) {
                int k = prm[i].fmt == UI_LCUT ? 0 : prm[i].fmt == UI_HCUT ? 1 : -1;
                if (k < 0) continue;
                g->panel = OSS_PANEL_CAB;
                float v = *prm[i].v;
                g->cut_x[k] = (k ? v >= prm[i].max * 0.9999f : v <= prm[i].min * 1.0001f) ? -1 : ds_freq(v, 288);
                ds_val(g->cut[k], sizeof g->cut[k], &prm[i], v);
            }
        }
    }

    /* the cards: four to a page with a panel or when four are all (Remove then on a page of its own); else as many as fit */
    const int nc = np - start, rm = has_rm(b) != 0, wide = g->panel || nc <= 4, fit_n = ui_shell_fit(1);
    const int per = wide && fit_n > 4 ? 4 : fit_n, rel = sp - start;
    const int pg = rel > 0 ? rel / per : 0, pages = (nc + rm + per - 1) / per;
    if (wide) g->flags |= OSS_G_WIDE;
    for (int i = pg * per; i < (pg + 1) * per && i < nc + rm; i++) {
        struct oss_param *d = &g->params[g->nparams++];
        if (i < nc) {
            ds_card(d, &prm[start + i], rel == i && sp >= start);
            if (!wide && ds_same(d->label, "Learn Normalize")) { d->label[12] = d->label[13] = d->label[14] = 0; put(d->label, "Learn Level"); }   /* (it fits) */
            int m = row_mtr(start + i);
            if (m >= 0 && ds_meter(m, &d->meter)) d->flags |= OSS_P_METER;
            if (g->panel == OSS_PANEL_MIXER) d->flags &= (uint16_t)~OSS_P_DIAL;   /* (as the original: a meter under each) */
            continue;
        }
        put(d->label, "Chain");
        put(d->value, "Remove");
        d->flags = (uint16_t)(OSS_P_VALID | OSS_P_REMOVE | (rm_sel ? OSS_P_SEL : 0));
    }
    if (pages > 1) put_u(put(put_u(g->pages, (uint32_t)pg + 1u), "/"), (uint32_t)pages);   /* which of them */
    if (on_sel && g->panel == OSS_PANEL_LOOPER) verb = on ? "Turn Off" : "Turn On";
    if (on_sel && g->panel > OSS_PANEL_LOOPER) verb = on ? "Stop" : "Start";
    const char *help = 0;
    if (g->panel == OSS_PANEL_LOOPER && on) {              /* (Looper mode: the footswitches are its) */
        put(put(put(put(g->lp_fs, "Left: "), loop_label(0)), "    Right: "), loop_label(1));
        if (LPU.state && !editing) help = g->lp_fs;
    }
    if (!help && none && !editing && sp <= 0 && sel >= 0)
        help = g->nparams > 2 || g->panel ? "Press: choose one. Add more over USB."   /* (two lines would cover the cards) */
             : "Press: choose one. Add more from a computer with Open Stomp Manager (USB).";
    if (!help && sp >= 0 && sp < np && sel >= 0 && !editing) {
        if (prm[sp].readonly & UI_MODEL) help = "Saved to the model, for all presets.";
        else if (prm[sp].fmt == UI_ACTION) help = ds_run(&prm[sp]) ? "Keep playing. Press to stop." : "Press, then play for 8 seconds.";
    }
    ds_hint(verb, editing, help);
}
UI_COLD static struct oss_row *ds_row(int sel_now)
{
    struct oss_row *r = &DG->row[DG->nrows++];
    r->flags = sel_now ? OSS_R_SEL : 0;
    return r;
}
UI_COLD static void ds_settings(void)
{
    ds_page(OSS_SETTINGS, sgrp > 0 ? G[sgrp].name : ppage ? "Preset" : "Settings");
    struct oss_page *g = DG;
    /* (Settings is ui.c's; its first page is here only behind the save question) */
    const int cards = sgrp < 0 && ncards() > 0, total = sgrp >= 0 ? s_rows() : cards ? ncards() : NG, fit_n = ui_shell_fit(0);
    g->rows = (uint16_t)total;
    g->sel_row = (uint16_t)(ssel >= 0 ? ssel : 0);

    /* (its own scroll: every row is as high here); a heading stays with its first row */
    static int top;
    int lo = ssel > 0 && sgrp >= 0 && !is_info() && s_head(ssel - 1) ? ssel - 1 : ssel;
    if (is_info()) top = stop;
    else {
        if (lo < top) top = lo;
        if (ssel >= top + fit_n) top = ssel - fit_n + 1;
    }
    if (top > total - fit_n) top = total - fit_n;
    if (top < 0) top = 0;
    g->top_row = (uint16_t)top;

    for (int r = top; r < top + fit_n && r < total; r++) {
        struct oss_row *d = ds_row(ssel == r);
        if (ssel == r && sedit) d->flags |= OSS_R_EDIT;
        if (sgrp < 0) {
            DS(d->key, G[cards ? card_g(r) : r].name);
            put(d->value, ">");
        } else if (is_info()) {
            char l[48], v[48];
            if (s_line() && s_line()(r, l, v) != UI_INFO_END) { DS(d->key, l); DS(d->value, v); }
        } else {
            const struct ui_param *p = s_param(r);
            DS(d->key, p->name);
            if (s_head(r)) { d->flags |= OSS_R_HEAD; continue; }
            if (s_dim(r)) d->flags |= OSS_R_DIM;
            if (p->fmt == UI_ACTION || p->fmt == UI_GO) {
                const char *l = rlab(p, 0);
                if (p->readonly & UI_DANGER) d->flags |= OSS_R_DANGER;
                DS(d->value, l && l[0] ? l : p->fmt == UI_GO ? ">" : "");
            } else ds_val(d->value, sizeof d->value, p, *p->v);
        }
    }
    const char *h = sgrp >= 0 && G[sgrp].help && !sedit && (is_info() || ssel >= 0) ? G[sgrp].help[is_info() ? 0 : ssel] : 0;
    ds_hint(menu_on() || back_on() || is_info() ? "Back" : sgrp < 0 ? "Open" : ds_verb(s_param(ssel)), sedit, h);
}
UI_COLD static void ds_list(void)                          /* the presets (to load, to save to), a control's choices */
{
    const int pick = mode == MODE_PICK, n = pick ? pick_n() : P ? P->count : 0, fit_n = ui_shell_fit(0);
    const struct ui_param *p = pick ? pick_p() : 0;
    ds_page(pick ? OSS_PICK : OSS_PRESETS, pick ? p->name : mode == MODE_LOAD ? "Presets" : "Save To");
    struct oss_page *g = DG;
    g->rows = (uint16_t)n;
    g->sel_row = (uint16_t)(lsel >= 0 ? lsel : 0);
    int top = ltop;
    if (lsel >= top + fit_n) top = lsel - fit_n + 1;
    if (lsel >= 0 && lsel < top) top = lsel;
    if (top < 0) top = 0;
    g->top_row = (uint16_t)top;
    for (int i = top; i < top + fit_n && i < n; i++) {
        struct oss_row *d = ds_row(lsel == i);
        two(d->num, (i + 1) % 1000);                       /* (room for three digits) */
        if (pick) {
            ui_label_p = p;
            const char *l = p->label ? p->label(i + iround(p->min)) : "?";
            char clean[32];
            lab_cut(clean, l);
            DS(d->key, pick_empty(i) ? "Empty" : clean);
            if (iround(*p->v - p->min) == i) { d->flags |= OSS_R_CURRENT; put(d->value, "Active"); }
        } else {
            const char *nm = P->name(i);
            DS(d->key, nm ? nm : "Empty");
            if (!nm) d->flags |= OSS_R_DIM;
            if (P->current() != i) continue;
            const int e = P->edited && P->edited();
            d->flags |= OSS_R_CURRENT | (e ? OSS_R_WARN : 0);
            put(d->value, e ? "Edited" : "Loaded");
        }
    }
    const char *h = 0;
    if (pick && lsel >= 0) {
        ui_label_p = p;
        h = p->label ? lab_help(p->label(lsel + iround(p->min))) : 0;
        if (!h && n == 1 && pick_empty(0)) h = "Nothing here yet. Add models and IRs from a computer with Open Stomp Manager (USB).";
    }
    ds_hint(pick ? "Choose" : mode == MODE_SAVE ? "Name" : lsel >= 0 && P->name(lsel) ? "Load" : "New", 0, h);
}
UI_COLD static void ds_name(void)
{
    ds_page(OSS_NAME, "Name");
    struct oss_page *g = DG;
    for (unsigned i = 0; i < sizeof g->preset; i++) g->preset[i] = 0;
    two(g->preset, nslot + 1);
    g->len = (uint8_t)name_len();
    g->cursor = (uint8_t)ncur;
    for (int i = 0; i < NAME_LEN; i++) g->text[i] = nbuf[i];
}

/* the knob's stops on Performance Home, from the shell's layout: how many */
UI_COLD static int ph_stops(int *st)
{
    int n = 0;
    if (ui_desc.h.kind != OSS_HOME || ds_seen != ds_key()) ds_home(0);   /* (else Home as it was drawn will do) */
    const struct oss_layout *l = ui_shell_layout();
    for (int i = 0; i < l->nstops; i++) { int k = ds_stop(l, i); if (k) st[n++] = k; }
    return n;
}

/* a save question, over any screen (2 answers: the quick save, Save as) */
UI_COLD static void ds_ask(void)
{
    static const char *const UI_RES_RO an[7] = {"Save", "Save As...", "Discard Changes", "Cancel", "Yes", "No", "Press Again to Discard"};
    const int slot = qsave_open == 3 ? nslot : P ? P->current() : -1, n = NX.q_n;
    struct oss_ask *a = &ui_desc.q.ask;
    char *o = put(a->title, n == 2 ? "Overwrite P" : "Save Preset ");
    two(o, slot + 1);
    if (n == 2) { while (*o) o++; put(o, "?"); }
    DS(a->name, slot >= 0 ? P->name(slot) : 0);
    a->n = (uint8_t)n; a->sel = qsave_sel; a->armed = NX.q_arm != 0;
    for (int i = 0; i < n && i < 4; i++)
        put(a->answer[i], an[NX.q_arm && qsave_sel == i ? 6 : n == 2 ? 4 + i : i == 2 && n == 3 ? 3 : i]);
}

/* ---- the screen now, described and drawn ------------------------------------------------------------ */
UI_COLD static void custom_home_draw(int full)
{
    home_idle();
    if (qsave_open) {
        if (!full && qsave_drawn == qsave_sel) return;
        qsave_drawn = qsave_sel;
        full = 1;
    }
    const int menu = mode == MODE_SETTINGS && ppage == 2;
    if (page < 0 && (mode == 0 || mode == MODE_MOVE || menu)) {
        if (!menu) {
            ph_track();
            if (!ph()) fix_sel();
        }
        ds_home(menu);
    } else if (mode == MODE_NAME) ds_name();
    else if (mode == MODE_SETTINGS) ds_settings();
    else if (mode == MODE_PICK || mode == MODE_LOAD || mode == MODE_SAVE) ds_list();
    else { dl_update(); ds_controls(); }
    if (qsave_open) ds_ask();
    if (ui_shell_draw(full)) { if (CHAIN_NEW) sv = 0; }
    else need_full = 1;
}
