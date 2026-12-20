/* Normalize (#98): each NAM model's level, set by hand or learned from your playing. Included by main.c (before
 * blocks.h).
 *
 * The Amp's level match is the file's (-18 dB - its metadata loudness, after the model) plus the model's Normalize
 * (dB, 0 unless set). The file's loudness is measured on NAM's test signal, and on bass playing it is 3-6 dB off for
 * many captures. Learn Normalize measures the model while you play (dsp_amp_learn: K-weighted energy into and out of
 * it, pauses left out) and sets Normalize so that the model's gain at your playing lands on LVL_TARGET_DB; turning the
 * Normalize control sets it by hand. It is kept per model (by its checksum: the slot header's payload CRC), so it
 * follows the model into both Amps and every preset, survives a rename and is dropped with the model. Not a preset key:
 * presets, scenes and CCs don't change it.
 *
 * Storage, one 4 KB sector of the flash tail (LVL_OFF, after settings 2; flash.h), little-endian:
 *   0  "OSLV"   magic
 *   4  u32 version = 2 (1, build 163's test builds: the whole level match; not read)
 *   8  u32 n         entries (<= LVL_MAX)
 *   12 u32 crc32     of the n entries' bytes
 *   16 n x {u32 model_crc, f32 normalize_db} (the oldest first; 0 dB: no entry) */

#define LVL_OFF        0x00F5C000u
#define LVL_HDR        16u
#define LVL_VERSION    2u
#define LVL_MAX        ((0x1000u - LVL_HDR) / 8u)
#define LVL_LEARN_S    8u                                  /* seconds of playing to measure */
#define LVL_TIMEOUT_MS 30000u                              /* nothing played for this long: stop */
#define LVL_SAVE_MS    1000u                               /* a turned Normalize is saved once it rests this long */
#define NZ_MAX         24.0f                               /* Normalize: -24 .. +24 dB */
/* The model's gain (K-weighted output - input, dB) Learn Normalize brings it to. Set so that a typical model plays at
 * the level the file's loudness gives it: over 95 bass models with a bass DI (-24 dBFS rms) the median of
 * (-18 - loudness) + gain was +3.8 dB. */
#define LVL_TARGET_DB  3.8f
_Static_assert(LVL_OFF >= 0x00F5C000u && LVL_OFF + 0x1000u <= 0x00F60000u, "the levels sector: between settings 2 and the presets");

static uint8_t lvl_img[0x1000] __attribute__((section(".tuner.io"), aligned(4)));   /* (as slotname's sector buffer) */
static uint32_t lvl_n;
static volatile float amp_nz[2];                           /* each Amp's Normalize row (dB): its model's */
static volatile float lv_scope[2];                         /* the Learn Normalize rows' values: which Amp (their v) */
static float amp_file_db[2];                               /* each Amp's model: the file's level match */
static uint32_t amp_crc[2];                                /* each Amp's model's checksum (0: none) */
static float nz_seen[2];                                   /* amp_nz as last applied (a change: turned, or USB) */
static uint32_t nz_crc[2], nz_t[2];                        /* a change not saved yet: its model (0: none), when */
static int8_t lv_eng = -1;                                 /* the Amp learning (-1: none) */
static uint32_t lv_crc, lv_t0, lv_last_n;

UI_COLD static uint32_t lvl_sum(void) { return crc32_image(lvl_img + LVL_HDR, lvl_n * 8u, CRC_NO_SKIP); }
UI_COLD static void lvl_init(void)                                 /* at start: the sector into RAM (damaged or blank: empty) */
{
    lvl_n = 0;
    if (!flash_ok || flash_read(LVL_OFF, lvl_img, sizeof lvl_img)) return;
    uint32_t n = rd32le(lvl_img + 8);
    if (lvl_img[0] != 'O' || lvl_img[1] != 'S' || lvl_img[2] != 'L' || lvl_img[3] != 'V' ||
        rd32le(lvl_img + 4) != LVL_VERSION || n > LVL_MAX)
        return;
    lvl_n = n;
    if (lvl_sum() != rd32le(lvl_img + 12)) lvl_n = 0;
}
UI_COLD static float lvl_find(uint32_t crc)                        /* the model's Normalize (0: none) */
{
    for (uint32_t i = 0; crc && i < lvl_n; i++)
        if (rd32le(lvl_img + LVL_HDR + 8u * i) == crc) {
            uint32_t b = rd32le(lvl_img + LVL_HDR + 8u * i + 4u);
            float db;
            __builtin_memcpy(&db, &b, 4);
            return db;
        }
    return 0.0f;
}
UI_COLD static int lvl_write(void)                                 /* the RAM copy to the sector; 0 = ok */
{
    if (!flash_ok) return -1;
    lvl_img[0] = 'O'; lvl_img[1] = 'S'; lvl_img[2] = 'L'; lvl_img[3] = 'V';
    wr32le(lvl_img + 4, LVL_VERSION); wr32le(lvl_img + 8, lvl_n); wr32le(lvl_img + 12, lvl_sum());
    for (uint32_t i = LVL_HDR + lvl_n * 8u; i < sizeof lvl_img; i++) lvl_img[i] = 0xFF;
    int r = flash_erase_4k(LVL_OFF);
    if (!r) r = flash_program(LVL_OFF, lvl_img, sizeof lvl_img);
    if (!r && !flash_same(LVL_OFF, lvl_img, sizeof lvl_img)) r = -30;
    return r;
}
/* The model's Normalize saved (0 dB: its entry dropped; when full, the oldest goes). Unchanged: nothing written. */
UI_COLD static int lvl_put(uint32_t crc, float db)
{
    if (!crc || lvl_find(crc) == db) return 0;
    for (uint32_t i = 0; i < lvl_n; i++)
        if (rd32le(lvl_img + LVL_HDR + 8u * i) == crc) {
            for (uint32_t k = LVL_HDR + 8u * i; k + 8u < LVL_HDR + 8u * lvl_n; k++) lvl_img[k] = lvl_img[k + 8u];
            lvl_n--;
            break;
        }
    if (db != 0.0f) {
        if (lvl_n >= LVL_MAX) {
            for (uint32_t k = LVL_HDR; k + 8u < LVL_HDR + 8u * lvl_n; k++) lvl_img[k] = lvl_img[k + 8u];
            lvl_n--;
        }
        uint32_t b;
        __builtin_memcpy(&b, &db, 4);
        wr32le(lvl_img + LVL_HDR + 8u * lvl_n, crc); wr32le(lvl_img + LVL_HDR + 8u * lvl_n + 4u, b);
        lvl_n++;
    }
    return lvl_write();
}

UI_COLD static float nz_clamp(float db) { return db < -NZ_MAX ? -NZ_MAX : db > NZ_MAX ? NZ_MAX : db; }
/* Amp e's level match: the file's + its Normalize */
UI_COLD static void amp_level_apply(int e)
{
    float nz = amp_crc[e] ? nz_clamp(amp_nz[e]) : 0.0f;
    amp_nz[e] = nz_seen[e] = nz;
    *(e ? &amp2_norm_db : &amp_norm_db) = amp_file_db[e] + nz;
}
UI_COLD static void nz_flush(int e)                                /* a pending change saved now */
{
    if (!nz_crc[e]) return;
    if (lvl_put(nz_crc[e], nz_seen[e])) ui_message("Normalize: couldn't save it", "");
    nz_crc[e] = 0;
}
/* pk_update: Amp e loaded a model (crc 0: none) whose file says loudness */
UI_COLD static void amp_level_loaded(int e, uint32_t crc, float loudness)
{
    nz_flush(e);                                           /* (the last model's change, before it goes) */
    amp_file_db[e] = NAM_TARGET_LOUDNESS - loudness;
    amp_crc[e] = crc;
    amp_nz[e] = lvl_find(crc);
    amp_level_apply(e);
}
/* Amp e's Normalize set to db (learned, USB): used at once, by both Amps if both play the model, and saved */
UI_COLD static int nz_set(int e, float db)
{
    uint32_t crc = amp_crc[e];
    if (!crc) return -1;
    db = nz_clamp(db);
    for (int k = 0; k < 2; k++)
        if (amp_crc[k] == crc) { amp_nz[k] = db; amp_level_apply(k); nz_crc[k] = 0; }
    return lvl_put(crc, db);
}
UI_COLD static void lv_stop(void) { if (lv_eng >= 0) dsp_amp_learn(lv_eng, 0); lv_eng = -1; }
UI_COLD static uint32_t lv_goal(void) { return LVL_LEARN_S * 48000u; }
UI_COLD static uint32_t lv_pct(void)
{
    float a, b;
    uint32_t n = lv_eng < 0 ? 0 : dsp_amp_learn_read(lv_eng, &a, &b);
    return n >= lv_goal() ? 100u : n / (lv_goal() / 100u);
}
/* Learn Normalize on Amp e: 0 started, else why not (a message) */
UI_COLD static const char *lv_start(int e)
{
    if (!amp_crc[e]) return "No model loaded";
    if ((e ? x_on[DSP_AMP2] : amp_on) < 0.5f) return "Turn the Amp on first";
    lv_stop();
    lv_eng = (int8_t)e; lv_crc = amp_crc[e]; lv_t0 = main_ms; lv_last_n = 0;
    dsp_amp_learn(e, 1);
    return 0;
}
UI_COLD static char *lv_fmt_db(char *o, float db)                  /* "+2.5 dB", "-1 dB", "0 dB" (to the half) */
{
    int t = (int)(db * 2.0f + (db < 0 ? -0.5f : 0.5f)), a = t < 0 ? -t : t;
    if (t) *o++ = t < 0 ? '-' : '+';
    o = fmt_u(o, (uint32_t)(a / 2));
    if (a & 1) o = put(o, ".5");
    return put(o, " dB");
}
/* Every main-loop pass: a turned Normalize (used at once, saved once it rests), and Learn Normalize's end (enough
 * playing: Normalize set from it; the model changed or nothing played: stopped) */
UI_COLD static void lv_poll(void)
{
    for (int e = 0; e < 2; e++) {
        if (amp_nz[e] != nz_seen[e]) {                     /* turned on the pedal */
            if (!amp_crc[e]) { amp_nz[e] = 0.0f; nz_seen[e] = 0.0f; continue; }
            amp_level_apply(e);
            for (int k = 0; k < 2; k++)                    /* (the other Amp, if it plays the same model) */
                if (k != e && amp_crc[k] == amp_crc[e]) { amp_nz[k] = amp_nz[e]; amp_level_apply(k); nz_crc[k] = 0; }
            nz_crc[e] = amp_crc[e]; nz_t[e] = main_ms;
        } else if (nz_crc[e] && main_ms - nz_t[e] >= LVL_SAVE_MS)
            nz_flush(e);
    }
    int e = lv_eng;
    if (e < 0) return;
    if (amp_crc[e] != lv_crc) { lv_stop(); ui_message("Learn Normalize stopped: the model changed", ""); return; }
    float ein, eout;
    uint32_t n = dsp_amp_learn_read(e, &ein, &eout);
    if (n != lv_last_n) { lv_last_n = n; lv_t0 = main_ms; }
    if (n < lv_goal()) {
        if (main_ms - lv_t0 > LVL_TIMEOUT_MS) { lv_stop(); ui_message("Learn Normalize stopped: nothing played", ""); }
        return;
    }
    lv_stop();
    if (!(ein > 0.0f) || !(eout > 0.0f)) { ui_message("Learn Normalize: no output from the model", ""); return; }
    float db = LVL_TARGET_DB - osm_log2(eout / ein) * 3.0103f - amp_file_db[e];
    int r = nz_set(e, db);
    if (r) { ui_message("Normalize: couldn't save it", ""); return; }
    char t[24];
    lv_fmt_db(t, amp_nz[e]);
    ui_message("Normalize learned: ", t);
}
UI_COLD static int lv_of(void) { return ui_label_p && ui_label_p->v == &lv_scope[1] ? 1 : 0; }
/* The Amp pages' Learn Normalize row: the progress while learning; a press starts or stops it */
UI_COLD static const char *act_learn(int run)
{
    int e = lv_of();
    if (!run) {
        static char t[24];
        if (lv_eng != e) return "";
        put(fmt_u(put(t, "Learning "), lv_pct()), " %");
        return t;
    }
    if (lv_eng == e) { lv_stop(); return "Learn Normalize stopped"; }
    const char *why = lv_start(e);
    return why ? why : "Play normally for 8 seconds";
}
