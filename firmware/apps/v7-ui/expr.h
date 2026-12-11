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
 * moving the pedal (a quarter of its travel) while MIDI learn is on, or set over USB ("cc set g 128 <target>"). */

#define EXP_DEAD 0.03f
static struct {
    int seeded, raw;
    float sm, pos, sent;                                   /* smoothed reading, position 0..1, last sent to a map */
    int btn, btn_cnt;                                      /* the button (debounced), its count of differing reads */
    int cal;                                               /* Calibrate: 0, 1 waiting for the heel, 2 for the toe */
    uint32_t cal_ms, pre_ms;
    float cal_lo, learn_ref;
    int learn_was;
} ex;

__attribute__((noipa)) static void model_read(void)   /* (noipa: tests) */
{
    const volatile char *p = (const volatile char *)0x60010000u;   /* (flash, read in place) */
    static const char k[] = "BOOT JME=";
    hw_model = 0;
    for (int i = 0; i < 9; i++) if (p[i] != k[i]) return;
    char c = p[9];
    hw_model = c >= '0' && c <= '9' ? c - '0' : 0;
}
__attribute__((noipa)) static int exp_here(void)
{
    int e = sidx(&s_exp_en);
    return !tiny && (e == 2 || (e == 0 && hw_model == 1));   /* (v61: the Tiny's IN3 is its left footswitch) */
}
static int exp_slot(void) { return sidx(&s_exp_slot) & 1; }
static const char *lab_exp_slot(int i)
{
    if (i & 1) return cc_mapped(EXP_CC + 1) ? "B (mapped)" : "B (Wah)";
    return cc_mapped(EXP_CC) ? "A (mapped)" : "A (Volume)";
}

static void exp_button(void)
{
    static const int8_t act[10] = {-1, BA_TUNER, BA_TAP, BA_PPREV, BA_PNEXT, BA_SPREV, BA_SNEXT, BA_FSMODE, BA_LOOPER, -2};
    int b = sidx(&s_exp_btn);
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

__attribute__((noipa)) static void exp_poll(uint32_t ms)  /* main loop, 100 Hz (noipa: tests) */
{
    if (!exp_here()) {
        exp_vol = 1.0f;
        ex.seeded = 0; ex.cal = 0;
        return;
    }
    int r = adc_read(3);
    if (r < 0) return;
    if (!ex.seeded) {
        REG32(0x401F80F8u) = 5u;                           /* SW_MUX_CTL_PAD_GPIO_AD_B0_15: ALT5, GPIO1_15 (as stock) */
        ex.seeded = 1; ex.sm = (float)r; ex.btn = 1; ex.btn_cnt = 0;   /* ("held" at start: a press needs a release) */
        ex.sent = -1.0f; ex.pos = -1.0f; ex.pre_ms = preset_ms;
    }
    ex.raw = r;
    ex.sm += ((float)r - ex.sm) * 0.3f;

    int dn = !(GPIO_DR(GPIO1_BASE) >> 15 & 1u);            /* the button: 3 equal reads (30 ms) */
    if (dn == ex.btn) ex.btn_cnt = 0;
    else if (++ex.btn_cnt >= 3) { ex.btn_cnt = 0; ex.btn = dn; if (dn) exp_button(); }

    float lo = s_exp_lo, hi = s_exp_hi, t = hi != lo ? (ex.sm - lo) / (hi - lo) : 0.0f;
    t = (t - EXP_DEAD) * (1.0f / (1.0f - 2.0f * EXP_DEAD));
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    float d = t - ex.pos;
    if (d > 0.004f || d < -0.004f || ((t == 0.0f || t == 1.0f) && t != ex.pos)) ex.pos = t;   /* (no jitter) */

    int wah = inst_in(WAH_I);
    if (wah && s_exp_slot != (x_on[DSP_WAH] > 0.5f ? 1.0f : 0.0f))   /* v60e: the Wah's state is the slot (a preset, */
        s_exp_slot = x_on[DSP_WAH] > 0.5f ? 1.0f : 0.0f;  /* a scene, MIDI may switch it) */
    int slot = exp_slot();
    if (cc_learn_on) {                                     /* MIDI learn: a quarter of the travel learns this slot */
        if (!ex.learn_was) { ex.learn_was = 1; ex.learn_ref = ex.pos; }
        float m = ex.pos - ex.learn_ref;
        if (m > 0.25f || m < -0.25f) { ex.learn_ref = ex.pos; cc_learn(EXP_CC + slot); ex.sent = -1.0f; }
    } else ex.learn_was = 0;

    if (ex.pre_ms != preset_ms) { ex.pre_ms = preset_ms; ex.sent = -1.0f; }   /* (a preset loaded: apply the pedal) */
    if (cc_mapped(EXP_CC + slot)) {
        exp_vol = 1.0f;
        if (ex.pos != ex.sent && !preset_settle) { ex.sent = ex.pos; cc_applyf(EXP_CC + slot, ex.pos); }
    } else if (slot == 0) {
        int pc = (int)(ex.pos * 100.0f + 0.5f);
        exp_vol = volume_curve[pc < 0 ? 0 : pc > 100 ? 100 : pc];
        ex.sent = -1.0f;
    } else {                                               /* B: the Wah block's position (no Wah: nothing) */
        exp_vol = 1.0f;
        if (wah && ex.pos != ex.sent && !preset_settle) { ex.sent = ex.pos; xk[DSP_WAH][0] = ex.pos; }
    }
    (void)ms;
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
    if (d < 400.0f && d > -400.0f) return "Too little travel: not changed";
    s_exp_lo = (float)(int)(ex.cal_lo + 0.5f);
    s_exp_hi = (float)(int)(ex.sm + 0.5f);
    return "Expression pedal calibrated";
}
static const char *act_exp_calreset(int run)
{
    if (!run) return "";
    s_exp_lo = 960; s_exp_hi = 3376;
    ex.cal = 0;
    return "Calibration: as it came";
}

static char *exp_status(char *o)                           /* USB status: model=<n> exp=<on>,<raw>,<pos %>,<slot>,<button> */
{
    o = put(o, " model="); o = fmt_u(o, (uint32_t)hw_model);
    o = put(o, " exp="); o = fmt_u(o, (uint32_t)exp_here()); *o++ = ',';
    o = fmt_u(o, (uint32_t)(ex.seeded ? ex.raw : 0)); *o++ = ',';
    o = fmt_u(o, (uint32_t)(ex.seeded && ex.pos >= 0.0f ? ex.pos * 100.0f + 0.5f : 0.0f)); *o++ = ',';
    *o++ = (char)('A' + exp_slot()); *o++ = ',';
    return fmt_u(o, (uint32_t)(ex.seeded && ex.btn));
}
