/* v60: the full Dual Stomp's expression pedal (docs/OTHER-PEDALS.md). Included by main.c after buttons.h; its
 * settings (s_exp_*) and rows (g_expr) are declared there.
 *
 * Which pedal: the unit config at flash 0x60010000 starts "BOOT JME=n" (1 the full Dual Stomp, 2 the Lite; the stock
 * apps read the same digit). Settings > Expression pedal: Auto uses the pedal only on model 1.
 * The pedal: ADC1 IN3 (GPIO_AD_B0_14, 12-bit, read at 100 Hz, smoothed), from its heel end (s_exp_lo) to its toe end
 * (s_exp_hi), both set by Calibrate, with 3 % dead at each end. The button: GPIO1_15 (GPIO_AD_B0_15), low while
 * pressed; on the Lite the same pin reads low all the time, so it is only read with the pedal in use.
 * Two slots, A and B, the button switching them (Pedal button: Switch A / B, as stock's Volume / Wah). Unmapped, A is
 * a volume pedal (the master volume curve, x the master knob) and B the Wah block's Position (v60e: the button then
 * switches the Wah block on / off, and its state is the slot: B while it is on). Either
 * may drive any control instead, as a MIDI CC does: in the CC maps (ccmap.h) they are CCs EXP_CC + 0 / 1, learnt by
 * moving the pedal (a quarter of its travel) while MIDI learn is on, or set over USB ("cc set g 128 <target>").
 * Build 89 (#14): Settings > Expression pedal maps them too: Slot A / Slot B (what it drives; a press: learn into that
 * slot, whichever is in use: select a control, move the pedal), and for a mapped slot its range (at heel / at toe, in
 * percent of the control's range: every entry of the slot's map in use) and Clear (both maps: Volume / Wah again).
 * Build 122 (#64): under each slot, a row per control its global map drives (a press: the CC editor: slot, at heel /
 * at toe, map, remove) and Add Control; a preset's own: the Preset page (settings.h).
 * Build 122 (#63): the Tiny Stomp's Exp / Ctrl jack (jack_poll below): an expression pedal or a footswitch. */

#define EXP_DEAD 0.03f
static char *cc_pretty(char *o, int t, int max);         /* (settings.h) */
static void cced_open(int pre, int i);
static struct {
    int seeded, raw;
    float sm, pos, sent;                                   /* smoothed reading, position 0..1, last sent to a map */
    int btn, btn_cnt;                                      /* the button (debounced), its count of differing reads */
    int cal;                                               /* Calibrate: 0, 1 waiting for the heel, 2 for the toe */
    uint32_t cal_ms, pre_ms;
    float cal_lo, learn_ref;
    int learn_was;
    int learn_slot;                                        /* build 89: 0, or 1 + the slot armed from Settings */
    uint32_t learn_ms;
} ex;

__attribute__((noipa)) static void model_read(void)   /* (noipa: tests) */
{
    const volatile char *p = FLASH_XIP(0x60010000u);         /* (flash, read in place) */
    static const char k[] = "BOOT JME=";
    hw_model = 0;
    for (int i = 0; i < 9; i++) if (p[i] != k[i]) return;
    char c = p[9];
    hw_model = c >= '0' && c <= '9' ? c - '0' : 0;
}
/* ---- build 122 (#63): the Tiny Stomp's Exp / Ctrl jack (measured 2026-12-15, docs/OTHER-PEDALS.md) ------------------
 * Tip: AD_B0_13 (ADC1 IN2), a weak pull-up (about 100 k: 4079 with nothing on it). Ring: AD_B0_12 (IN1), a strong one
 * (about 1 k): the expression pedal's supply. Plug: AD_B0_09 (GPIO1_09), the jack's switch, high with a plug in.
 * What is plugged in (Jack: Auto): the readings, once they have pointed the same way for half a second (the approach
 * of torvalds/GuitarPedal's exp.h; our own code and thresholds):
 *   a TS footswitch: the ring at the sleeve (a TS plug), the tip at its pull-up (open);
 *   an expression pedal: the ring off the sleeve (a TRS pedal), or the tip between the rails (a reversed pedal at
 *     its heel, or a pot on a TS plug); both at a rail (a pressed switch, both pull-ups) says nothing new.
 * Wiring (Auto): the pin that reads lower is the wiper: the tip on Roland / Boss / M-Audio pedals (the ring is the
 * pot's top), the ring on Yamaha / Korg ones; the ring at the sleeve: the tip. The ring's reading, r = x Rp / (x Rp +
 * Rring), is curved: r / (4096 - r) is linear in the travel x again, so the ends are taken in that space.
 * Calibration learns itself: an end past the learnt ones, held three reads in a row, widens them (a glitch can't);
 * kept once they span JK_SPAN (exp_lo / exp_hi, exp_cal: which wiring they are for). Calibrate still sets them. */
#define JK_LOW 100                                         /* a pin at the sleeve (a TS plug's ring, a pressed switch) */
#define JK_HIGH 3900                                       /* a pin at its pull-up (nothing on it, an open switch) */
#define JK_SPAN 200                                        /* learnt ends this far apart are kept (a bass's volume
                                                              pot on a TS plug: about 360) */
enum { JK_NONE, JK_EXP, JK_FS };
static struct {
    int kind, cand, cand_n, eff;                           /* what is plugged in (JK_*); what the readings say, how long;
                                                              what the jack is used as (jk_kind, as last seen) */
    int wire, wcand, wcand_n;                              /* 1 tip, 2 ring: the wiper; its candidate */
    int tip, ring, plug;                                   /* the readings */
    int sw[2], sw_n[2], sw_arm[2];                         /* Footswitch: tip / ring pressed, debounce, released once */
    float lo, hi, ext[2];                                  /* the learnt ends; a candidate end (lo / hi) */
    int learnt, ext_n[2];
    float lo_was, hi_was, cal_was;                         /* (exp_lo / exp_hi / exp_cal changed elsewhere: Calibrate, USB) */
} jk;
static int jk_kind(void)                                   /* what the jack is used as (Jack: Auto, Off, Expression, Footswitch) */
{
    int e = sidx(&s_exp_en);
    return e == 1 ? JK_NONE : e == 2 ? JK_EXP : e == 3 ? JK_FS : jk.kind;
}
__attribute__((noipa)) static int exp_here(void)
{
    int e = sidx(&s_exp_en);
    if (tiny) return jk_kind() == JK_EXP;
    return e == 2 || (e == 0 && hw_model == 1);            /* (v61: the Tiny's IN3 is its left footswitch) */
}
static int exp_slot(void) { return sidx(&s_exp_slot) & 1; }
/* build 89: what slot s drives: "Volume" / "Wah", or its map's first control ("Delay mix", "Delay mix +1" with more;
 * "Nothing": a preset's entry silencing the global map's) */
static const char *exp_drives(int s)
{
    static char t[2][24];
    int cc = EXP_CC + s, pre = cc_in_preset(cc), n = pre ? ccp_n() : nccg, k = 0, first = -2;
    const struct ccent *m = pre ? ccp : ccg;
    for (int i = 0; i < n; i++) if (m[i].cc == cc) { if (first == -2 || first < 0) first = m[i].t; k++; }
    if (!k) return s ? "Wah" : "Volume";
    char *o = t[s];
    const char *nm = first < 0 ? "Nothing" : cc_tname(first);
    for (int i = 0; *nm && o < t[s] + 17; nm++, i++) *o++ = *nm == '_' ? ' ' : (i == 0 && *nm >= 'a' && *nm <= 'z') ? (char)(*nm - 32) : *nm;
    if (k > 1) { *o++ = ' '; *o++ = '+'; o = fmt_u(o, (uint32_t)(k - 1)); }
    *o = 0;
    return t[s];
}
static const char *lab_exp_slot(int i)
{
    static char t[2][28];
    char *o = t[i & 1];
    *o++ = (char)('A' + (i & 1)); *o++ = ':'; *o++ = ' ';
    put(o, exp_drives(i & 1));
    return t[i & 1];
}

static void exp_button(volatile float *job)                /* (build 122: the Tiny's footswitches: their own jobs) */
{
    static const int8_t act[10] = {-1, BA_TUNER, BA_TAP, BA_PPREV, BA_PNEXT, BA_SPREV, BA_SNEXT, BA_FSMODE, BA_LOOPER, -2};
    int b = sidx(job);
    if (b < 0 || b > 9) b = 0;
    if (act[b] == -2) return;
    if (act[b] >= 0) { bind_fire(act[b]); return; }
    ex.sent = -1.0f;                                       /* (a mapped slot: its targets jump to the pedal) */
    if (inst_in(WAH_I)) {                                  /* v60e: the chain has a Wah: on / off, and the slot with it */
        float v = x_on[DSP_WAH] > 0.5f ? 0.0f : 1.0f;
        int k = ctl_key_of(&x_on[DSP_WAH]);
        if (k >= 0) ctl_set(k, v, SRC_PEDAL); else x_on[DSP_WAH] = v;
        s_exp_slot = v;
        if (!cc_mapped(EXP_CC + exp_slot())) { ui_message(v > 0.5f ? "Wah on" : "Wah off", ""); return; }
    } else s_exp_slot = exp_slot() ? 0.0f : 1.0f;
    ui_message("Expression: ", lab_exp_slot(exp_slot()));
}

static float jk_lin(float r)                               /* a reading in the wiring's own space (the ring: straight) */
{
    if (jk.wire != 2) return r;
    if (r > 4080.0f) r = 4080.0f;
    return r / (4096.0f - r);
}
static void jk_learn_reset(void)                           /* the wiring changed, or Reset the Calibration */
{
    jk.learnt = 0; jk.lo = jk.hi = -1.0f; jk.ext_n[0] = jk.ext_n[1] = 0;
}
static void jk_sync(void)                                  /* the stored ends, if they are this wiring's */
{
    if (sidx(&s_exp_cal) == jk.wire && s_exp_hi - s_exp_lo >= (float)JK_SPAN * 0.5f) {
        jk.lo = s_exp_lo; jk.hi = s_exp_hi; jk.learnt = 1; jk.ext_n[0] = jk.ext_n[1] = 0;
    } else jk_learn_reset();
    jk.lo_was = s_exp_lo; jk.hi_was = s_exp_hi; jk.cal_was = s_exp_cal;
}
static void jk_learn(float v)                              /* 100 Hz, with the pedal in use: widen the ends */
{
    if (s_exp_lo != jk.lo_was || s_exp_hi != jk.hi_was || s_exp_cal != jk.cal_was) jk_sync();
    if (jk.lo < 0.0f) { jk.lo = jk.hi = v; return; }
    for (int k = 0; k < 2; k++) {
        int past = k ? v > jk.hi + 2.0f : v < jk.lo - 2.0f;   /* (the readings are smoothed; three in a row) */
        if (!past) { jk.ext_n[k] = 0; continue; }
        jk.ext[k] = jk.ext_n[k] == 0 ? v : k ? (v < jk.ext[k] ? v : jk.ext[k]) : (v > jk.ext[k] ? v : jk.ext[k]);
        if (++jk.ext_n[k] < 3) continue;                   /* (held three reads: the least of them) */
        jk.ext_n[k] = 0;
        if (k) jk.hi = jk.ext[k]; else jk.lo = jk.ext[k];
        if (jk.hi - jk.lo >= (float)JK_SPAN) {             /* kept (the settings are saved a second later) */
            jk.learnt = 1;
            s_exp_lo = (float)(int)(jk.lo + 0.5f); s_exp_hi = (float)(int)(jk.hi + 0.5f); s_exp_cal = (float)jk.wire;
            jk.lo_was = s_exp_lo; jk.hi_was = s_exp_hi; jk.cal_was = s_exp_cal;
        }
    }
}
static float jk_pos(float v)                               /* 0..1 before the dead ends */
{
    float lo = jk.learnt ? jk.lo : 20.0f, hi = jk.learnt ? jk.hi : jk.wire == 2 ? 3769.0f : 3700.0f;   /* (unlearnt: as measured) */
    float a = jk_lin(lo), b = jk_lin(hi);
    return b != a ? (jk_lin(v) - a) / (b - a) : 0.0f;
}
static void jk_switches(int ring_too)                      /* Footswitch: the tip's (and a TRS dual one's ring) */
{
    for (int k = 0; k < 2; k++) {
        int r = k ? jk.ring : jk.tip, dn = jk.sw[k] ? r < 2000 : r < 1000;   /* (hysteresis) */
        if (k && !ring_too) dn = 0;
        if (dn == jk.sw[k]) { jk.sw_n[k] = 0; continue; }
        if (++jk.sw_n[k] < 3) continue;                    /* (three equal reads: 30 ms) */
        jk.sw_n[k] = 0; jk.sw[k] = dn;
        if (!dn) jk.sw_arm[k] = 1;                         /* (held when plugged in: nothing until released) */
        else if (jk.sw_arm[k]) exp_button(k ? &s_exp_btn2 : &s_exp_btn);
    }
}
__attribute__((noipa)) static void jack_poll(void)         /* 100 Hz, the Tiny Stomp (noipa: tests) */
{
    int t = adc_read(2), r = adc_read(1);
    if (t < 0 || r < 0) return;
    jk.tip = t; jk.ring = r;
    jk.plug = (int)(REG32(GPIO1_BASE + 8u) >> 9 & 1u);   /* (PSR) */
    int k = JK_NONE;                                       /* what the readings say now */
    if (jk.plug || t < JK_HIGH || r < JK_HIGH) {
        k = jk.kind ? jk.kind : JK_NONE;                   /* (nothing new: as it was) */
        if (r < JK_LOW && t > JK_HIGH) k = JK_FS;
        else if (r >= JK_LOW && !(r > JK_HIGH && t > JK_HIGH)) k = JK_EXP;
        else if (r < JK_LOW && t >= JK_LOW && t <= JK_HIGH) k = JK_EXP;
    }
    if (k == JK_NONE || k == jk.kind) { jk.kind = k; jk.cand = k; jk.cand_n = 0; }   /* (unplugged: at once) */
    else {
        if (k != jk.cand) { jk.cand = k; jk.cand_n = 0; }
        if (++jk.cand_n >= 50) { jk.kind = k; jk.cand_n = 0; }   /* (half a second the same way) */
    }
    int kind = jk_kind();
    if (kind != jk.eff) {                                  /* (in use as something else: switches held till released) */
        jk.eff = kind;
        jk.sw[0] = jk.sw[1] = 1; jk.sw_arm[0] = jk.sw_arm[1] = 0; jk.sw_n[0] = jk.sw_n[1] = 0;
        if (kind != JK_EXP) jk.wire = 0;
    }
    if (kind == JK_FS) { jk_switches(sidx(&s_exp_en) == 3); return; }
    jk.sw[0] = jk.sw[1] = 1; jk.sw_arm[0] = jk.sw_arm[1] = 0;
    if (kind != JK_EXP) { jk.wire = 0; return; }
    int w = sidx(&s_exp_wire), wc = jk.wire ? jk.wire : 1;   /* the wiper: Tip, Ring, or Auto (below) */
    if (w == 0) {
        if (r >= JK_LOW && r >= t + 64) wc = 1;            /* the ring above the tip: it is the pot's top */
        else if (r >= JK_LOW && t >= r + 64) wc = 2;       /* the tip above: the ring is the wiper */
        else if (!jk.wire) wc = 1;                         /* (the ring at the sleeve: a TS plug, or a reversed pedal at
                                                              its heel: the tip until the ring moves) */
    } else wc = w;
    if (wc != jk.wcand) { jk.wcand = wc; jk.wcand_n = 0; }
    if (wc != jk.wire && (w || !jk.wire || ++jk.wcand_n >= 20)) {   /* (Auto: 200 ms the same way) */
        jk.wire = wc;
        ex.seeded = 0;                                     /* (the other pin: smoothing starts again) */
        jk_sync();
    }
}

__attribute__((noipa)) static void exp_poll(void)        /* main loop, 100 Hz (noipa: tests) */
{
    if (tiny) jack_poll();
    if (!exp_here()) {
        exp_vol = 1.0f;
        ex.seeded = 0; ex.cal = 0;
        return;
    }
    int r = tiny ? (jk.wire == 2 ? jk.ring : jk.tip) : adc_read(3);
    if (r < 0) return;
    if (!ex.seeded) {
        if (!tiny) REG32(0x401F80F8u) = 5u;               /* SW_MUX_CTL_PAD_GPIO_AD_B0_15: ALT5, GPIO1_15 (as stock) */
        ex.seeded = 1; ex.sm = (float)r; ex.btn = 1; ex.btn_cnt = 0;   /* ("held" at start: a press needs a release) */
        ex.sent = -1.0f; ex.pos = -1.0f; ex.pre_ms = preset_ms;
    }
    ex.raw = r;
    ex.sm += ((float)r - ex.sm) * 0.3f;

    int dn = tiny ? 0 : !(GPIO_DR(GPIO1_BASE) >> 15 & 1u);   /* the button: 3 equal reads (30 ms) (the Tiny: none) */
    if (dn == ex.btn) ex.btn_cnt = 0;
    else if (++ex.btn_cnt >= 3) { ex.btn_cnt = 0; ex.btn = dn; if (dn) exp_button(&s_exp_btn); }

    float lo = s_exp_lo, hi = s_exp_hi, t = hi != lo ? (ex.sm - lo) / (hi - lo) : 0.0f;
    if (tiny) { jk_learn(ex.sm); t = jk_pos(ex.sm); }      /* (build 122: learnt ends, the ring's curve straightened) */
    t = (t - EXP_DEAD) * (1.0f / (1.0f - 2.0f * EXP_DEAD));
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    float d = t - ex.pos;
    if (d > 0.004f || d < -0.004f || ((t == 0.0f || t == 1.0f) && t != ex.pos)) ex.pos = t;   /* (no jitter) */

    int wah = inst_in(WAH_I);
    if (wah && s_exp_slot != (x_on[DSP_WAH] > 0.5f ? 1.0f : 0.0f))   /* v60e: the Wah's state is the slot (a preset, */
        s_exp_slot = x_on[DSP_WAH] > 0.5f ? 1.0f : 0.0f;  /* a scene, MIDI may switch it) */
    int slot = exp_slot();
    if (ex.learn_slot && main_ms - ex.learn_ms > 60000u) { ex.learn_slot = 0; ui_message("Expression learn off", ""); }
    if (cc_learn_on || ex.learn_slot) {                    /* MIDI learn: a quarter of the travel learns this slot */
        if (!ex.learn_was) { ex.learn_was = 1; ex.learn_ref = ex.pos; }   /* (build 89: or the one armed) */
        float m = ex.pos - ex.learn_ref;
        if (m > 0.25f || m < -0.25f) {
            ex.learn_ref = ex.pos;
            if (cc_learn(EXP_CC + (ex.learn_slot ? ex.learn_slot - 1 : slot))) ex.learn_slot = 0;
            ex.sent = -1.0f;
        }
    } else ex.learn_was = 0;

    if (ex.pre_ms != preset_ms) { ex.pre_ms = preset_ms; ex.sent = -1.0f; }   /* (a preset loaded: apply the pedal) */
    if (cc_mapped(EXP_CC + slot)) {
        exp_vol = 1.0f;
        if (ex.pos != ex.sent && !preset_settle) { ex.sent = ex.pos; cc_applyf(EXP_CC + slot, ex.pos, 0); }
    } else if (slot == 0) {
        int pc = (int)(ex.pos * 100.0f + 0.5f);
        exp_vol = volume_curve[pc < 0 ? 0 : pc > 100 ? 100 : pc];
        ex.sent = -1.0f;
    } else {                                               /* B: the Wah block's position (no Wah: nothing) */
        exp_vol = 1.0f;
        if (wah && ex.pos != ex.sent && !preset_settle) { ex.sent = ex.pos; xk[DSP_WAH][0] = ex.pos; }
    }
}

static int exp_mode(void)                                  /* the status bar: 0 none, 1 Volume, 2 Wah, 3 / 4 A / B mapped */
{
    if (!exp_here()) return 0;
    int s = exp_slot();
    if (cc_mapped(EXP_CC + s)) return 3 + s;
    return s == 0 ? 1 : inst_in(WAH_I) ? 2 : 4;            /* (B with no Wah in the chain: "EXP B") */
}

/* ---- Settings > Expression pedal ---- */
static const char *act_exp_pos(int run)                    /* "57 %  (2301)": the position, the reading */
{
    static char t[24];
    if (run) return 0;
    if (!exp_here() || !ex.seeded) return "Not in use";
    char *o = fmt_u(t, (uint32_t)(ex.pos * 100.0f + 0.5f));
    o = put(o, " %  (");
    o = fmt_u(o, (uint32_t)(ex.sm + 0.5f));
    put(o, ")");
    return t;
}
__attribute__((noipa)) static const char *act_exp_cal(int run)   /* (noipa: tests) */
{
    if (ex.cal && main_ms - ex.cal_ms > 60000u) ex.cal = 0;
    if (!run) return ex.cal == 1 ? "Heel down, press" : ex.cal == 2 ? "Toe down, press" : "";
    if (!exp_here() || !ex.seeded) return "No expression pedal";
    if (ex.cal == 0) { ex.cal = 1; ex.cal_ms = main_ms; return "Pedal fully back (heel), then press"; }
    if (ex.cal == 1) { ex.cal_lo = ex.sm; ex.cal = 2; ex.cal_ms = main_ms; return "Now fully forward (toe), then press"; }
    ex.cal = 0;
    float d = ex.sm - ex.cal_lo;
    float min = tiny ? (float)JK_SPAN : 400.0f;            /* (build 122: the Tiny's jack: what auto-calibration keeps) */
    if (d < min && d > -min) return "Too little travel: not changed";
    s_exp_lo = (float)(int)(ex.cal_lo + 0.5f);
    s_exp_hi = (float)(int)(ex.sm + 0.5f);
    if (tiny) { if (s_exp_lo > s_exp_hi) { float x = s_exp_lo; s_exp_lo = s_exp_hi; s_exp_hi = x; } s_exp_cal = (float)jk.wire; }
    return "Expression pedal calibrated";
}
static const char *act_exp_calreset(int run)
{
    if (!run) return "";
    s_exp_lo = 960; s_exp_hi = 3376;
    s_exp_cal = 0;                                         /* (build 122: the Tiny learns its ends again) */
    ex.cal = 0;
    return "Calibration: as it came";
}

/* ---- build 89 (#14): mapping from Settings > Expression pedal ---- */
static volatile float exp_rng[2][2] SDRAM_CC;              /* a mapped slot's at heel / at toe (0..1: percent) */
static float exp_rng_was[2][2] SDRAM_CC;
__attribute__((noipa, used)) static int exp_learn_slot(void) { return ex.learn_slot; }   /* (tests) */
static void exp_learn_arm(int s)                           /* 1 A, 2 B, 0 off (also USB "cc learn a|b|exp_off") */
{
    ex.learn_slot = s; ex.learn_ms = main_ms; ex.learn_was = 0;
}
static const char *exp_map_act(int s, int run)
{
    if (!run) return ex.learn_slot == s + 1 ? "Select, move pedal" : exp_drives(s);
    if (!exp_here()) return "No expression pedal";
    if (ex.learn_slot == s + 1) { ex.learn_slot = 0; return "Expression learn off"; }
    exp_learn_arm(s + 1);
    return s ? "Slot B: select a control, then move the pedal" : "Slot A: select a control, then move the pedal";
}
static const char *act_exp_map_a(int run) { return exp_map_act(0, run); }
static const char *act_exp_map_b(int run) { return exp_map_act(1, run); }
static const char *exp_clear(int s, int run)
{
    if (!run) return "";
    int n = cc_del(1, EXP_CC + s, -2) + cc_del(0, EXP_CC + s, -2);
    ex.sent = -1.0f;
    if (!n) return s ? "Slot B is the Wah already" : "Slot A is the volume already";
    return s ? "Slot B: the Wah again" : "Slot A: volume again";
}
static const char *act_exp_clr_a(int run) { return exp_clear(0, run); }
static const char *act_exp_clr_b(int run) { return exp_clear(1, run); }
static int exp_rows_mapped = -1;                           /* (bit s: slot s mapped, as the rows are built) */
/* build 122 (#64): a row per control a slot's global map drives ("A: Delay Mix", its range; a press: the CC editor) */
#define EXP_CTL 8                                          /* (rows a slot lists at most) */
static char exp_names[2 * EXP_CTL][24] SDRAM_CC;
static volatile float exp_scope[2 * EXP_CTL] SDRAM_CC;
static uint8_t exp_row_i[2 * EXP_CTL] SDRAM_CC;           /* (each row's entry in the global map) */
static const char *act_exp_ctl(int run)
{
    static char t[16];
    int r = (int)(ui_label_p->v - exp_scope);
    if (r < 0 || r >= 2 * EXP_CTL || exp_row_i[r] >= nccg) return "";
    if (run) { cced_open(0, exp_row_i[r]); ui_settings_go_rows(g_cced); return 0; }
    const struct ccent *e = &ccg[exp_row_i[r]];
    char *o = fmt_u(t, e->lo);
    if (e->lo != e->hi) o = fmt_u(put(o, "-"), e->hi);
    put(o, " %");
    return t;
}
static const char *cc_add_exp(int pre, int s);
static const char *act_exp_add_a(int run) { return run ? cc_add_exp(0, 0) : ""; }
static const char *act_exp_add_b(int run) { return run ? cc_add_exp(0, 1) : ""; }
static uint32_t exp_rows_sig = 1;                          /* (the global map's pedal entries, as the rows were built) */
static uint32_t exp_sig(void)
{
    uint32_t h = 2166136261u ^ (uint32_t)tiny;
    for (int i = 0; i < nccg; i++) if (ccg[i].cc >= EXP_CC) h = (h ^ (uint32_t)(ccg[i].cc | ccg[i].t << 8 | ccg[i].lo << 24)) * 16777619u ^ ccg[i].hi;
    return h;
}
static void exp_rows_build(void)
{
    static const struct ui_param head[] = {
        {"Expression Pedal", &s_exp_en, 0, 2, 1, UI_LIST, 0, lab_exp_en},
        {"Now On", &s_exp_slot, 0, 1, 1, UI_LIST, 0, lab_exp_slot},
    }, head_tiny[] = {                                     /* (build 122: the Exp / Ctrl jack) */
        {"Exp / Ctrl Jack", &s_exp_en, 0, 3, 1, UI_LIST, 0, lab_exp_jack},
        {"Wiring", &s_exp_wire, 0, 2, 1, UI_LIST, 0, lab_exp_wire},
        {"Now On", &s_exp_slot, 0, 1, 1, UI_LIST, 0, lab_exp_slot},
    }, slot[2][4] = {
        {{"Slot A", 0, 0, 0, 0, UI_ACTION, 0, act_exp_map_a}, {"A at Heel", &exp_rng[0][0], 0, 1, 0.01f, UI_PCT, 0, 0},
         {"A at Toe", &exp_rng[0][1], 0, 1, 0.01f, UI_PCT, 0, 0}, {"Clear Slot A", 0, 0, 0, 0, UI_ACTION, 0, act_exp_clr_a}},
        {{"Slot B", 0, 0, 0, 0, UI_ACTION, 0, act_exp_map_b}, {"B at Heel", &exp_rng[1][0], 0, 1, 0.01f, UI_PCT, 0, 0},
         {"B at Toe", &exp_rng[1][1], 0, 1, 0.01f, UI_PCT, 0, 0}, {"Clear Slot B", 0, 0, 0, 0, UI_ACTION, 0, act_exp_clr_b}},
    }, add[2] = {ACT("A: Add Control", act_exp_add_a), ACT("B: Add Control", act_exp_add_b)}, tail[] = {
        {"Learn Into", &s_cc_into, 0, 1, 1, UI_LIST, 0, lab_cc_into},
        {"Position", 0, 0, 0, 0, UI_ACTION, 0, act_exp_pos},
        {"Calibrate", 0, 0, 0, 0, UI_ACTION, 0, act_exp_cal},
        {"Pedal Button", &s_exp_btn, 0, 9, 1, UI_LIST, 0, lab_exp_btn},
        {"Reset the Calibration", 0, 0, 0, 0, UI_ACTION, 0, act_exp_calreset},
    }, fs_tiny[] = {                                       /* (the Tiny: a footswitch on the jack instead of a button) */
        {"Footswitch", &s_exp_btn, 0, 9, 1, UI_LIST, 0, lab_exp_btn},
        {"Footswitch 2 (Ring)", &s_exp_btn2, 0, 9, 1, UI_LIST, 0, lab_exp_btn},
    };
    int n = 0, mapped = cc_mapped(EXP_CC) | cc_mapped(EXP_CC + 1) << 1, k = 0;
    if (tiny) for (unsigned i = 0; i < sizeof head_tiny / sizeof head_tiny[0]; i++) exp_rows[n++] = head_tiny[i];
    else for (unsigned i = 0; i < 2; i++) exp_rows[n++] = head[i];
    for (int s = 0; s < 2; s++) {
        exp_rows[n++] = slot[s][0];
        if (mapped >> s & 1) for (int i = 1; i < 4; i++) exp_rows[n++] = slot[s][i];
        for (int i = 0, c = 0; i < nccg && c < EXP_CTL; i++) {   /* build 122 (#64): its global map's controls */
            if (ccg[i].cc != EXP_CC + s) continue;
            char *o = exp_names[k];
            *o++ = (char)('A' + s); o = put(o, ": ");
            cc_pretty(o, ccg[i].t, 20);
            exp_row_i[k] = (uint8_t)i;
            exp_rows[n++] = (struct ui_param){exp_names[k], &exp_scope[k], 0, 0, 0, UI_ACTION, 0, act_exp_ctl};
            k++; c++;
        }
        exp_rows[n++] = add[s];
    }
    for (unsigned i = 0; i < sizeof tail / sizeof tail[0]; i++) {
        exp_rows[n++] = tail[i];
        if (tiny && tail[i].v == &s_exp_btn) { exp_rows[n - 1] = fs_tiny[0]; exp_rows[n++] = fs_tiny[1]; }
    }
    exp_rows_mapped = mapped;
    exp_rows_sig = exp_sig();
    for (int s = 0; s < 2; s++)                            /* (SDRAM: not zeroed; equal: exp_map_poll reads the maps) */
        for (int k = 0; k < 2; k++) exp_rng[s][k] = exp_rng_was[s][k] = -1.0f;
    for (unsigned g = 0; g < NGROUPS; g++) if (groups[g].p == exp_rows) groups[g].n = (uint8_t)n;
    ui_settings_changed();
}
/* main loop: the rows follow the maps (learnt, cleared, a preset loaded, USB); at heel / at toe follow the slot's map
 * in use (the preset's if it has the slot, else the global one), and an edit of them goes to every entry there */
__attribute__((noipa)) static void exp_map_poll(void)
{
    int mapped = cc_mapped(EXP_CC) | cc_mapped(EXP_CC + 1) << 1;
    if (mapped != exp_rows_mapped || exp_sig() != exp_rows_sig) exp_rows_build();   /* (build 122: or its controls) */
    for (int s = 0; s < 2; s++) {
        if (!(mapped >> s & 1)) continue;
        int cc = EXP_CC + s, pre = cc_in_preset(cc), n = pre ? ccp_n() : nccg, e = -1;
        struct ccent *m = pre ? ccp : ccg;
        for (int i = 0; i < n && e < 0; i++) if (m[i].cc == cc) e = i;
        if (e < 0) continue;
        for (int k = 0; k < 2; k++) {
            if (exp_rng[s][k] != exp_rng_was[s][k]) {      /* edited: every entry of the slot in that map */
                float x = exp_rng[s][k];
                uint8_t v = (uint8_t)(x < 0.0f ? 0 : x > 1.0f ? 100 : (int)(x * 100.0f + 0.5f));
                for (int i = 0; i < n; i++) if (m[i].cc == cc) { if (k) m[i].hi = v; else m[i].lo = v; }
                if (!pre) ccg_dirty = 1;
                ex.sent = -1.0f;                           /* (the targets follow the new range at once) */
            }
            exp_rng[s][k] = exp_rng_was[s][k] = (float)(k ? m[e].hi : m[e].lo) * 0.01f;
        }
    }
}

static char *exp_status(char *o)                           /* USB status: model=<n> exp=<on>,<raw>,<pos %>,<slot>,<button> */
{
    o = put(o, " model="); o = fmt_u(o, (uint32_t)hw_model);
    o = put(o, " exp="); o = fmt_u(o, (uint32_t)exp_here()); *o++ = ',';
    o = fmt_u(o, (uint32_t)(ex.seeded ? ex.raw : 0)); *o++ = ',';
    o = fmt_u(o, (uint32_t)(ex.seeded && ex.pos >= 0.0f ? ex.pos * 100.0f + 0.5f : 0.0f)); *o++ = ',';
    *o++ = (char)('A' + exp_slot()); *o++ = ',';
    o = fmt_u(o, (uint32_t)(ex.seeded && ex.btn));
    /* build 122: ,<tip>,<ring>,<jack: 0 none 1 expression 2 footswitch>,<wiring: 0 - 1 tip 2 ring>,<plug>,<footswitches> */
    *o++ = ','; o = fmt_u(o, (uint32_t)jk.tip); *o++ = ','; o = fmt_u(o, (uint32_t)jk.ring);
    *o++ = ','; o = fmt_u(o, (uint32_t)(tiny ? jk_kind() : 0)); *o++ = ','; o = fmt_u(o, (uint32_t)jk.wire);
    *o++ = ','; o = fmt_u(o, (uint32_t)jk.plug); *o++ = ',';
    return fmt_u(o, (uint32_t)(jk_kind() == JK_FS ? (jk.sw[0] | jk.sw[1] << 1) : 0));
}
