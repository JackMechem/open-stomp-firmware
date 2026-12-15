/* ---- build 123 (#66): several expression pedals at once, MIDI buttons, Add Control by pressing the control ----------
 * Pedals ("sources"): 0 / 1 the slots A / B (the full Dual Stomp's own pedal, the Tiny Stomp's jack: A only), 2 + i
 * MIDI pedal i (Bluetooth, USB: any pedal that sends a CC; s_xp: its CC and channel). A MIDI pedal's controls are the
 * CC maps' entries for its CC (on its channel, or any), so every pedal plays at once, each with its own controls.
 * MIDI buttons (s_xb: a CC that jumps between 0 and 127, a note, a program change) run a job (s_xbj): a footswitch job,
 * the tuner, the footswitch mode. Add MIDI Pedal or Button listens to everything that comes in: a CC moving through
 * values is a pedal, a CC at 0 / 127 only (half a second), a note or a program change a button.
 * Add Control (a pedal's, in Settings > Expression Pedal or on the Preset page): select a control anywhere (a block's
 * row or its On / Off, a Settings row) and press it: mapped, heel 0 % toe 100 %; back on the pedal's page, on its row.
 * Included by main.c after settings.h; xp_midi from midi_in, xp_poll from the main loop. */

#define XBJ_TUNER  (FS_PP)
#define XBJ_FSMODE (FS_PP + 1)
UI_COLD static const char *lab_xbj(int i)
{
    return i < FS_PP ? lab_fs(i) : i == XBJ_TUNER ? "Tuner" : i == XBJ_FSMODE ? "Footswitch mode" : "Nothing";
}
static int xp_cc(int i) { int v = (int)s_xp[i] - 1; return v < 0 ? -1 : v & 127; }
static int xp_ch(int i) { int v = (int)s_xp[i] - 1; return v < 0 ? 0 : v >> 7; }
static int xs_cc(int src) { return src < 2 ? EXP_CC + src : xp_cc(src - 2); }
static int xs_ch(int src) { return src < 2 ? 0 : xp_ch(src - 2); }
static int xs_has(const struct ccent *e, int src)          /* entry e is one of pedal src's */
{
    int cc = xs_cc(src);
    return cc >= 0 && e->cc == cc && (src < 2 || !e->ch || e->ch == xs_ch(src));
}
static int xs_of(const struct ccent *e)
{
    for (int src = 0; src < 2 + XP_N; src++) if (xs_has(e, src)) return src;
    return -1;
}
static const char *const xs_pre[2 + XP_N] = {"A: ", "B: ", "MIDI 1: ", "MIDI 2: ", "MIDI 3: ", "MIDI 4: "};
static const char *const xs_add[2 + XP_N] = {"A: Add Control", "B: Add Control", "MIDI 1: Add Control",
                                             "MIDI 2: Add Control", "MIDI 3: Add Control", "MIDI 4: Add Control"};

/* ---- the rows: pools of names, one for Settings (0), one for the Preset page (1) ---- */
#define XR_MAX 48
static char xr_names[2][XR_MAX][24] SDRAM_CC;
static volatile float xr_scope[2][XR_MAX] SDRAM_CC;       /* (a control row's v: which entry its press opens) */
static uint8_t xr_idx[2][XR_MAX] SDRAM_CC;
static int xr_n[2];
static volatile float xr_add[2][2 + XP_N] SDRAM_CC;       /* (an Add Control row's v: which pedal) */
static void xr_reset(int pre) { xr_n[pre] = 0; }
static int xr_pre(volatile float *v, volatile float *base, int n)   /* 1: v is in pool 1's array, else 0 */
{
    return v >= base && v < base + n;
}
UI_COLD static const char *act_xr_ctl(int run)             /* a pedal's control: "A: Delay Mix", "0-100 %"; a press: edit */
{
    static char t[16];
    int pre = xr_pre(ui_label_p->v, xr_scope[1], XR_MAX), r = (int)(ui_label_p->v - xr_scope[pre]);
    if (r < 0 || r >= xr_n[pre] || xr_idx[pre][r] >= (pre ? nccp : nccg)) return "";
    if (run) { cced_open(pre, xr_idx[pre][r]); ui_settings_go_rows(g_cced); return 0; }
    const struct ccent *e = cc_entry(pre, xr_idx[pre][r]);
    char *o = fmt_u(t, e->lo);
    if (e->lo != e->hi) o = fmt_u(put(o, "-"), e->hi);
    put(o, " %");
    return t;
}
static int xk_src = -1, xk_pre;                            /* Add Control waiting for a control: whose, which map */
static uint32_t xk_ms;
UI_COLD static const char *act_xr_add(int run)
{
    int pre = xr_pre(ui_label_p->v, xr_add[1], 2 + XP_N), src = (int)(ui_label_p->v - xr_add[pre]);
    if (src < 0 || src >= 2 + XP_N) return "";
    int armed = xk_src == src && xk_pre == pre;
    if (!run) return armed ? "Select, press" : "";
    if (armed) { xk_src = -1; return "Add Control: off"; }
    if (pre && preset_cur < 0) return "No preset loaded";
    if (xs_cc(src) < 0) return "";
    xk_src = src; xk_pre = pre; xk_ms = main_ms;
    return "Select a control, then press it";
}
/* pedal src's controls in map pre (at most EXP_CTL), then its Add Control row; the new row count */
UI_COLD static int xp_src_rows(struct ui_param *rows, int n, int pre, int src)
{
    for (int i = 0, c = 0, m = pre ? nccp : nccg; i < m && c < EXP_CTL && xr_n[pre] < XR_MAX; i++) {
        const struct ccent *e = cc_entry(pre, i);
        if (!xs_has(e, src)) continue;
        int k = xr_n[pre]++;
        char *o = put(xr_names[pre][k], xs_pre[src]);
        cc_pretty(o, e->t, 23 - (int)(o - xr_names[pre][k]));
        xr_idx[pre][k] = (uint8_t)i;
        rows[n++] = (struct ui_param){xr_names[pre][k], &xr_scope[pre][k], 0, 0, 0, UI_ACTION, 0, act_xr_ctl};
        c++;
    }
    rows[n++] = (struct ui_param){xs_add[src], &xr_add[pre][src], 0, 0, 0, UI_ACTION, 0, act_xr_add};
    return n;
}

/* ---- MIDI pedals and buttons: Settings' rows ---- */
static volatile float xp_scope[XP_N] SDRAM_CC, xb_scope[XB_N] SDRAM_CC;
static char xb_names[XB_N][24] SDRAM_CC;
UI_COLD static char *xb_text(char *o, int code)            /* "CC 80", "Note 60", "PC 3" (and ", Ch 2") */
{
    int c = code - 1, kind = c >> 12, num = c & 127;
    o = fmt_u(put(o, kind == 1 ? "Note " : kind == 2 ? "PC " : "CC "), (uint32_t)num);
    return o;
}
UI_COLD static const char *act_xp_name(int run)            /* "MIDI Pedal 1", "CC 11, Ch 1" */
{
    static char t[20];
    int i = (int)(ui_label_p->v - xp_scope);
    if (run || i < 0 || i >= XP_N || xp_cc(i) < 0) return "";
    fmt_u(put(fmt_u(put(t, "CC "), (uint32_t)xp_cc(i)), ", Ch "), (uint32_t)xp_ch(i));
    return t;
}
static void xp_rebuild(void);
UI_COLD static const char *act_xp_rm(int run)              /* Remove MIDI Pedal i: it and its global controls */
{
    int i = (int)(ui_label_p->v - xp_scope);
    if (!run || i < 0 || i >= XP_N || xp_cc(i) < 0) return "";
    int cc = xp_cc(i), ch = xp_ch(i), k = 0;
    for (int j = 0; j < nccg; j++) if (!(ccg[j].cc == cc && (!ccg[j].ch || ccg[j].ch == ch))) ccg[k++] = ccg[j];
    if (k != nccg) { nccg = k; cc_changed(0); }
    s_xp[i] = 0;
    xp_rebuild();
    return "MIDI pedal removed";
}
UI_COLD static const char *act_xb_rm(int run)
{
    int i = (int)(ui_label_p->v - xb_scope);
    if (!run || i < 0 || i >= XB_N) return "";
    s_xb[i] = 0; s_xbj[i] = XBJ_NONE;
    xp_rebuild();
    return "MIDI button removed";
}
static int xl_on;                                          /* Add MIDI Pedal or Button: listening */
static uint32_t xl_ms;
static int xl_cc = -1, xl_ch, xl_mid;
static uint32_t xl_last;
static void xl_arm(int on) { xl_on = on; xl_ms = main_ms; xl_cc = -1; }   /* (also USB: cc learn pedal|pedal_off) */
static int xl_learning(void) { return xl_on; }
UI_COLD static const char *act_xl(int run)
{
    if (!run) return xl_on ? "Move or press it" : "";
    xl_on = !xl_on; xl_ms = main_ms; xl_cc = -1;
    return xl_on ? "Move the pedal or press its button" : "Learning off";
}
UI_COLD static int xp_midi_rows(struct ui_param *rows, int n)
{
    static const char *const pn[XP_N] = {"MIDI Pedal 1", "MIDI Pedal 2", "MIDI Pedal 3", "MIDI Pedal 4"};
    static const char *const pr[XP_N] = {"Remove MIDI Pedal 1", "Remove MIDI Pedal 2", "Remove MIDI Pedal 3",
                                         "Remove MIDI Pedal 4"};
    static const char *const br[XB_N] = {"Remove Button 1", "Remove Button 2", "Remove Button 3", "Remove Button 4"};
    rows[n++] = (struct ui_param)HEAD("MIDI Pedals and Buttons");
    for (int i = 0; i < XP_N; i++) {
        if (xp_cc(i) < 0) continue;
        rows[n++] = (struct ui_param){pn[i], &xp_scope[i], 0, 0, 0, UI_ACTION, 0, act_xp_name};
        n = xp_src_rows(rows, n, 0, 2 + i);
        rows[n++] = (struct ui_param){pr[i], &xp_scope[i], 0, 0, 0, UI_ACTION, 0, act_xp_rm};
    }
    for (int i = 0; i < XB_N; i++) {
        if (s_xb[i] < 0.5f) continue;
        char *o = fmt_u(put(xb_names[i], "Button "), (uint32_t)(i + 1));
        *xb_text(put(o, ": "), (int)s_xb[i]) = 0;
        rows[n++] = (struct ui_param){xb_names[i], &s_xbj[i], 0, XBJ_NONE, 1, UI_LIST, 0, lab_xbj};
        rows[n++] = (struct ui_param){br[i], &xb_scope[i], 0, 0, 0, UI_ACTION, 0, act_xb_rm};
    }
    rows[n++] = (struct ui_param)ACT("Add MIDI Pedal or Button", act_xl);
    return n;
}
static int xp_sig_was = -1;
static int xp_sig(void)                                    /* (the pedals and buttons there are) */
{
    int h = 0;
    for (int i = 0; i < XP_N; i++) h = h * 31 + (int)s_xp[i];
    for (int i = 0; i < XB_N; i++) h = h * 31 + (int)s_xb[i];
    return h;
}
static void xp_seen(void) { xp_sig_was = xp_sig(); }   /* (exp_rows_build: the rows show these) */
static void xp_rebuild(void)
{
    exp_rows_build();
    pp_rows_build();
}
static int xs_row(const struct ui_param *rows, int n, volatile float *v)   /* the row with value v, -1 none */
{
    for (int r = 0; r < n; r++) if (rows[r].v == v) return r;
    return -1;
}

/* ---- learning: what came in ---- */
UI_COLD static void xl_done(int button, int kind, int ch, int num)
{
    char m[32], *o;
    xl_on = 0; xl_cc = -1;
    if (button) {
        int code = kind * 4096 + ch * 128 + num + 1, i = 0;
        for (int j = 0; j < XB_N; j++) if ((int)s_xb[j] == code) { ui_message("That button is learnt already", ""); return; }
        while (i < XB_N && s_xb[i] > 0.5f) i++;
        if (i == XB_N) { ui_message("4 MIDI buttons already: remove one", ""); return; }
        s_xb[i] = (float)code; s_xbj[i] = XBJ_NONE;
        xp_rebuild();
        ui_settings_at(exp_rows, 0, xs_row(exp_rows, groups[GR_EXP].n, &s_xbj[i]));
        o = fmt_u(put(m, "Button "), (uint32_t)(i + 1));
        *xb_text(put(o, ": "), code) = 0;
        ui_message(m, ", pick its job");
        return;
    }
    for (int j = 0; j < XP_N; j++) if (xp_cc(j) == num && xp_ch(j) == ch) { ui_message("That pedal is learnt already", ""); return; }
    int i = 0;
    while (i < XP_N && s_xp[i] > 0.5f) i++;
    if (i == XP_N) { ui_message("4 MIDI pedals already: remove one", ""); return; }
    s_xp[i] = (float)(ch * 128 + num + 1);
    xp_rebuild();
    ui_settings_at(exp_rows, 0, xs_row(exp_rows, groups[GR_EXP].n, &xr_add[0][2 + i]));
    o = fmt_u(put(m, "MIDI Pedal "), (uint32_t)(i + 1));
    fmt_u(put(o, ": CC "), (uint32_t)num);
    ui_message(m, "");
}
static uint8_t xb_down[XB_N];
static void xb_run(int i)
{
    int a = sidx(&s_xbj[i]);
    if (a == XBJ_TUNER) tuner_set(!tun_on);
    else if (a == XBJ_FSMODE) fs_mode_next();
    else if (a < FS_PP) fs_do(a, -1);
}
/* midi_in: 1 if the message was a MIDI button's, or learning took it */
static int xp_midi(uint8_t st, uint8_t d1, uint8_t d2)
{
    int k = st & 0xF0, ch = (st & 15) + 1;
    if (xl_on) {
        if (k == 0x90 && d2) { xl_done(1, 1, ch, d1); return 1; }
        if (k == 0xC0) { xl_done(1, 2, ch, d1); return 1; }
        if (k == 0xB0) {
            if (d1 != xl_cc || ch != xl_ch) { xl_cc = d1; xl_ch = ch; xl_mid = 0; }
            xl_last = main_ms;
            if (d2 > 4 && d2 < 123 && ++xl_mid >= 3) xl_done(0, 0, ch, d1);   /* (moving through values: a pedal) */
            return 1;
        }
        return k == 0x80 || k == 0x90;
    }
    for (int i = 0; i < XB_N; i++) {
        int c = (int)s_xb[i] - 1;
        if (c < 0 || (c >> 7 & 31) != ch || (c & 127) != d1) continue;
        int kind = c >> 12;
        if (kind == 0 && k == 0xB0) {
            int on = d2 >= 64;
            if (on && !xb_down[i]) xb_run(i);
            xb_down[i] = (uint8_t)on;
            return 1;
        }
        if (kind == 1 && (k == 0x90 || k == 0x80)) { if (k == 0x90 && d2) xb_run(i); return 1; }
        if (kind == 2 && k == 0xC0) { xb_run(i); return 1; }
    }
    return 0;
}

/* ---- Add Control: the press (ui.c's press hook) ---- */
__attribute__((noipa)) static int xk_press(void)           /* (noipa: tests call it) */
{
    if (xk_src < 0) return 0;
    volatile float *v;
    char lab[48];
    if (!ui_selected(&v, lab)) return 0;                   /* (not a control: Home, a card, an action: as usual) */
    int t = cc_target_of(v);
    if (t < 0 || !cc_tok(t)) { xk_src = -1; ui_message(lab, ": not for a pedal"); return 1; }   /* (Add Control off) */
    int src = xk_src, pre = xk_pre, cc = xs_cc(src);
    xk_src = -1;
    if (cc < 0) return 1;
    if (pre && preset_cur < 0) { ui_message("No preset loaded", ""); return 1; }
    if (cc_put(pre, cc, t, 0, 100)) { ui_message(pre ? "The preset's CC map is full" : "The CC map is full", ""); return 1; }
    int e = -1;
    for (int i = 0, m = pre ? nccp : nccg; i < m; i++) if (cc_entry(pre, i)->cc == cc && cc_entry(pre, i)->t == t) e = i;
    if (e >= 0 && src >= 2) cc_entry(pre, e)->ch = (uint8_t)xs_ch(src);
    if (!pre) ccg_dirty = 1;
    ex.sent = -1.0f;                                       /* (the new control follows the pedal at once) */
    xp_rebuild();
    const struct ui_param *rows = pre ? pp_rows : exp_rows;
    int n = pre ? preset_page[0].n : groups[GR_EXP].n, row = -1;
    for (int k = 0; k < xr_n[pre] && row < 0; k++) if (xr_idx[pre][k] == e) row = xs_row(rows, n, &xr_scope[pre][k]);
    ui_settings_at(rows, pre, row);
    ui_message(xs_pre[src], lab);
    return 1;
}

/* main loop: learning a CC that stopped (a button: 0 / 127 only; a slow pedal), timing out; the rows follow */
UI_COLD __attribute__((noipa)) static void xp_poll(void)   /* (tests call it) */
{
    if (xl_on && xl_cc >= 0 && main_ms - xl_last > 500u) xl_done(xl_mid == 0, 0, xl_ch, xl_cc);
    if (xl_on && main_ms - xl_ms > 60000u) { xl_on = 0; ui_message("Nothing came: learning off", ""); }
    if (xk_src >= 0 && main_ms - xk_ms > 60000u) { xk_src = -1; ui_message("Add Control: no control pressed", ""); }
    if (xp_sig() != xp_sig_was) xp_rebuild();
}
