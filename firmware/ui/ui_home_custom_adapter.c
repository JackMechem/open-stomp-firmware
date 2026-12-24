/* Translates Open Stomp's internal UI structures (ui_fw_view_t) into the decoupled
 * ui_custom_home_state_t used by ui_home_custom.c, and manages transient toast / hold / menu
 * overlay state without touching preset keys, settings keys or USB/MIDI protocol code. */
#include "ui_home_custom.h"

#define MODE_MOVE_ID     4
#define MODE_SETTINGS_ID 5

/* Category border/icon colour and dark tinted background for the 8 core block kinds + Wah + Split */
typedef struct {
    const char *tag;
    const char *title;
    uint16_t color;
    uint16_t bg;
    uint8_t icon;
} block_cat_t;

static const block_cat_t UI_CUSTOM_RO block_cats[10] = {
    {"GAT", "GATE",      UI_RGB565(0x4A, 0xDE, 0x80), UI_RGB565(0x11, 0x3A, 0x22), UI_CICON_GAT},
    {"OD",  "OVERDRIVE", UI_RGB565(0xFB, 0x92, 0x3C), UI_RGB565(0x46, 0x22, 0x0A), UI_CICON_OD},
    {"NAM", "NAM",       UI_RGB565(0x38, 0xE1, 0xF5), UI_RGB565(0x0D, 0x3B, 0x47), UI_CICON_NAM},
    {"CAB", "IR CAB",    UI_RGB565(0x2D, 0xD4, 0xBF), UI_RGB565(0x0D, 0x3A, 0x35), UI_CICON_CAB},
    {"EQ",  "PARAM EQ",  UI_RGB565(0x60, 0xA5, 0xFA), UI_RGB565(0x16, 0x2E, 0x57), UI_CICON_EQ},
    {"MOD", "MOD",       UI_RGB565(0xC0, 0x84, 0xFC), UI_RGB565(0x34, 0x1B, 0x52), UI_CICON_MOD},
    {"DLY", "DELAY",     UI_RGB565(0x56, 0xCC, 0xFA), UI_RGB565(0x12, 0x35, 0x4E), UI_CICON_DLY},
    {"RVB", "REVERB",    UI_RGB565(0xF4, 0x72, 0xB6), UI_RGB565(0x47, 0x16, 0x30), UI_CICON_RVB},
    {"WAH", "WAH",       UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x47, 0x32, 0x08), UI_CICON_WAH},
    {"SPL", "SPLIT",     UI_RGB565(0x38, 0xE1, 0xF5), UI_RGB565(0x0D, 0x3B, 0x47), UI_CICON_SPL}
};

static const block_cat_t UI_CUSTOM_RO block_cats_light[10] = {
    {"GAT", "GATE",      UI_RGB565(0x0F, 0x6B, 0x32), UI_RGB565(0xA7, 0xE8, 0xBE), UI_CICON_GAT},
    {"OD",  "OVERDRIVE", UI_RGB565(0x9A, 0x34, 0x08), UI_RGB565(0xFD, 0xC8, 0x99), UI_CICON_OD},
    {"NAM", "NAM",       UI_RGB565(0x0B, 0x5F, 0x78), UI_RGB565(0x99, 0xE3, 0xF2), UI_CICON_NAM},
    {"CAB", "IR CAB",    UI_RGB565(0x0C, 0x5E, 0x58), UI_RGB565(0x94, 0xE5, 0xDB), UI_CICON_CAB},
    {"EQ",  "PARAM EQ",  UI_RGB565(0x16, 0x3F, 0xB2), UI_RGB565(0xAE, 0xCE, 0xFC), UI_CICON_EQ},
    {"MOD", "MOD",       UI_RGB565(0x63, 0x1A, 0xA8), UI_RGB565(0xD4, 0xBA, 0xFA), UI_CICON_MOD},
    {"DLY", "DELAY",     UI_RGB565(0x05, 0x53, 0x82), UI_RGB565(0xA3, 0xDA, 0xFA), UI_CICON_DLY},
    {"RVB", "REVERB",    UI_RGB565(0x9D, 0x14, 0x4C), UI_RGB565(0xF7, 0xB8, 0xD6), UI_CICON_RVB},
    {"WAH", "WAH",       UI_RGB565(0x92, 0x4E, 0x04), UI_RGB565(0xF9, 0xDC, 0x82), UI_CICON_WAH},
    {"SPL", "SPLIT",     UI_RGB565(0x0B, 0x5F, 0x78), UI_RGB565(0x99, 0xE3, 0xF2), UI_CICON_SPL}
};

/* Persistent adapter state in OCRAM (zeroed at boot, zero DTCM cost) */
static struct {
    bool seeded;
    int last_preset;
    uint8_t last_scene;
    uint16_t last_bpm;
    uint32_t last_on_mask;
    unsigned last_pgen;
    bool last_overload;
    bool last_bt;
    uint32_t last_frame_hash;

    char toast_text[40];
    uint8_t toast_level;
    uint8_t toast_ticks;
    uint32_t last_ui_ticks;

    uint8_t hold_pct;
    char hold_label[20];

    bool manual_menu_open;
    uint8_t manual_menu_idx;
    uint8_t forced_theme_plus1;
    bool last_is_tiny;
    int8_t last_bat_pct;
} adp UI_CUSTOM_OCRAM;

/* ---- Tiny freestanding string & math helpers --------------------------------------------------- */
UI_CUSTOM_FN static char to_up(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

UI_CUSTOM_FN static char *a_put_up_n(char *dst, int cap, const char *src)
{
    int i = 0;
    if (cap <= 0) return dst;
    if (src) {
        bool upper = ui_custom_get_style() != UI_CSTYLE_STOCK;
        while (src[i] && src[i] != '\t' && i < cap - 1) {
            char c = src[i];
            /* Keep 'x' lowercase in speaker ratios such as 4x12 or 2x12 for legibility */
            if (c == 'x' && i > 0 && src[i - 1] >= '0' && src[i - 1] <= '9')
                dst[i] = 'x';
            else
                dst[i] = upper ? to_up(c) : c;
            i++;
        }
    }
    dst[i] = '\0';
    return dst + i;
}

UI_CUSTOM_FN static char *a_put(char *o, const char *s)
{
    if (s) {
        while (*s && *s != '\t') *o++ = to_up(*s++);
    }
    *o = '\0';
    return o;
}

UI_CUSTOM_FN static char *a_put_u(char *o, uint32_t v)
{
    char t[11];
    int n = 0;
    do {
        t[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v);
    while (n) *o++ = t[--n];
    *o = '\0';
    return o;
}

UI_CUSTOM_FN static char *a_put_i(char *o, int32_t v)
{
    if (v < 0) {
        *o++ = '-';
        v = -v;
    }
    return a_put_u(o, (uint32_t)v);
}

UI_CUSTOM_FN static char *a_put_pad2(char *o, int v)
{
    if (v < 0) v = 0;
    if (v >= 100) *o++ = (char)('0' + ((v / 100) % 10));
    *o++ = (char)('0' + ((v / 10) % 10));
    *o++ = (char)('0' + (v % 10));
    *o = '\0';
    return o;
}

UI_CUSTOM_FN static int a_round(float f)
{
    return f >= 0.0f ? (int)(f + 0.5f) : -(int)(-f + 0.5f);
}

UI_CUSTOM_FN static char *a_put_d1(char *o, int tenths)
{
    if (tenths < 0) {
        *o++ = '-';
        tenths = -tenths;
    }
    o = a_put_u(o, (uint32_t)(tenths / 10));
    *o++ = '.';
    return a_put_u(o, (uint32_t)(tenths % 10));
}

UI_CUSTOM_FN static bool a_starts(const char *s, const char *p)
{
    if (!s || !p) return false;
    while (*p) {
        if (to_up(*s++) != to_up(*p++)) return false;
    }
    return true;
}

UI_CUSTOM_FN static bool a_contains(const char *s, const char *needle)
{
    if (!s || !needle || !*needle) return false;
    for (int i = 0; s[i]; i++) {
        if (a_starts(s + i, needle)) return true;
    }
    return false;
}

/* Fast log2 approximation (~0.01 accuracy) for logarithmic Hz / Q / Cut parameter bar ratios */
UI_CUSTOM_FN static float a_log2(float x)
{
    if (x <= 1e-6f) x = 1e-6f;
    union { float f; uint32_t i; } u = {x};
    float e = (float)((int)((u.i >> 23) & 255u) - 127);
    u.i = (u.i & 0x7FFFFFu) | 0x3F800000u;
    return e + (-0.34484843f * u.f + 2.02466578f) * u.f - 0.67487759f;
}

UI_CUSTOM_FN static bool is_log_fmt(uint8_t fmt)
{
    return fmt == UI_HZ || fmt == UI_Q || fmt == UI_LCUT || fmt == UI_HCUT;
}

UI_CUSTOM_FN static uint8_t param_pct(const struct ui_param *p, float v)
{
    if (p->max <= p->min) return 0;
    float f;
    if (is_log_fmt(p->fmt) && p->min > 0.0f && v > 0.0f) {
        float denom = a_log2(p->max) - a_log2(p->min);
        f = denom > 1e-5f ? (a_log2(v) - a_log2(p->min)) / denom : 0.0f;
    } else {
        f = (v - p->min) / (p->max - p->min);
    }
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return (uint8_t)a_round(f * 100.0f);
}

/* Compact uppercase parameter value formatting tailored for 3-column inspector bars */
UI_CUSTOM_FN static void fmt_compact_value(char *out, int cap, const struct ui_param *p, float v)
{
    char buf[36];
    char *o = buf;
    switch (p->fmt) {
    case UI_TENTH:
        a_put_d1(o, a_round(v * 100.0f));
        break;
    case UI_PCT:
        o = a_put_u(o, (uint32_t)a_round(v * 100.0f));
        *o++ = '%';
        *o = '\0';
        break;
    case UI_DB:
    case UI_DBOFF:
        if (p->fmt == UI_DBOFF && v <= p->min + 0.5f) {
            a_put(o, "OFF");
        } else {
            int iv = a_round(v);
            if (iv > 0) *o++ = '+';
            a_put_i(o, iv);
        }
        break;
    case UI_DBH: {
        int t = a_round(v * 2.0f), a = t < 0 ? -t : t;
        if (t < 0) *o++ = '-';
        else if (t > 0) *o++ = '+';
        o = a_put_u(o, (uint32_t)(a / 2));
        if (a & 1) { *o++ = '.'; *o++ = '5'; }
        *o = '\0';
        break;
    }
    case UI_MS:
        o = a_put_u(o, (uint32_t)a_round(v < 0.0f ? 0.0f : v));
        a_put(o, "M");
        break;
    case UI_HZ:
    case UI_LCUT:
    case UI_HCUT:
        if ((p->fmt == UI_LCUT && v <= p->min * 1.0001f) ||
            (p->fmt == UI_HCUT && v >= p->max * 0.9999f)) {
            a_put(o, "OFF");
        } else if (v < 9.95f) {
            o = a_put_d1(o, a_round(v * 10.0f));
            a_put(o, "H");
        } else if (v < 999.5f) {
            o = a_put_u(o, (uint32_t)a_round(v));
            a_put(o, "H");
        } else {
            o = a_put_d1(o, a_round(v / 100.0f));
            a_put(o, "K");
        }
        break;
    case UI_ONOFF:
        if (p->label) {
            ui_label_p = p;
            a_put_up_n(o, (int)sizeof(buf), p->label(v > 0.5f));
        } else {
            a_put(o, v > 0.5f ? "ON" : "OFF");
        }
        break;
    case UI_CENT:
        o = a_put_u(o, (uint32_t)a_round(v < 0.0f ? 0.0f : v));
        a_put(o, "C");
        break;
    case UI_SEMI: {
        int iv = a_round(v);
        if (iv > 0) *o++ = '+';
        a_put_i(o, iv);
        break;
    }
    case UI_PAN: {
        int t = a_round(v * 100.0f);
        if (!t) {
            a_put(o, "C");
        } else {
            *o++ = t < 0 ? 'L' : 'R';
            a_put_u(o, (uint32_t)(t < 0 ? -t : t));
        }
        break;
    }
    case UI_Q:
    case UI_NUM:
        a_put_d1(o, a_round(v * 10.0f));
        break;
    case UI_LIST:
        ui_label_p = p;
        a_put_up_n(o, (int)sizeof(buf), p->label ? p->label(a_round(v)) : "?");
        break;
    default:
        a_put_d1(o, a_round(v * 10.0f));
        break;
    }
    a_put_up_n(out, cap, buf);
}

/* Abbreviate long parameter labels ("Threshold" -> "THR", "Feedback" -> "FDBK") to fit 3 columns */
UI_CUSTOM_FN static void short_param_label(char *out, const char *name)
{
    if (!name) { out[0] = '\0'; return; }
    if (a_starts(name, "Threshold")) { a_put(out, "THR");  return; }
    if (a_starts(name, "Feedback"))  { a_put(out, "FDBK"); return; }
    if (a_starts(name, "Low cut"))   { a_put(out, "LCUT"); return; }
    if (a_starts(name, "High cut"))  { a_put(out, "HCUT"); return; }
    if (a_starts(name, "Pre-delay")) { a_put(out, "PRE");  return; }
    if (a_starts(name, "Depth"))     { a_put(out, "DPTH"); return; }
    if (a_starts(name, "Level"))     { a_put(out, "LVL");  return; }
    if (a_starts(name, "Drive"))     { a_put(out, "DRV");  return; }
    if (a_starts(name, "Volume"))    { a_put(out, "VOL");  return; }
    if (a_starts(name, "Output"))    { a_put(out, "OUT");  return; }
    if (a_starts(name, "Input"))     { a_put(out, "IN");   return; }
    if (a_starts(name, "Sensitivity")) { a_put(out, "SENS"); return; }
    if (a_starts(name, "Resonance")) { a_put(out, "RES");  return; }
    if (a_starts(name, "Intensity")) { a_put(out, "INT");  return; }
    if (a_starts(name, "Distortion")){ a_put(out, "DIST"); return; }
    if (a_starts(name, "Sustain"))   { a_put(out, "SUST"); return; }
    if (a_starts(name, "Treble"))    { a_put(out, "TREB"); return; }
    if (a_starts(name, "Shimmer"))   { a_put(out, "SHIM"); return; }
    if (a_starts(name, "Position"))  { a_put(out, "POS");  return; }
    if (a_starts(name, "Low mid"))   { a_put(out, "LMID"); return; }
    if (a_starts(name, "High mid"))  { a_put(out, "HMID"); return; }
    a_put_up_n(out, 5, name);
}

/* Split a preset name into up to two uppercase lines for expanded Hero typography */
UI_CUSTOM_FN static void split_hero_name(const char *nm, char *l1, char *l2)
{
    l1[0] = l2[0] = '\0';
    if (!nm || !nm[0]) {
        a_put(l1, "NO PRESET");
        return;
    }
    while (*nm == ' ') nm++;
    int len = 0;
    while (nm[len]) len++;
    if (len <= 12) {
        int split_sp = -1;
        for (int i = 2; i < len - 2; i++) {
            if (nm[i] == ' ') { split_sp = i; break; }
        }
        if (split_sp > 0 && len >= 9) {
            a_put_up_n(l1, split_sp + 1, nm);
            const char *rest = nm + split_sp + 1;
            while (*rest == ' ') rest++;
            a_put_up_n(l2, 16, rest);
        } else {
            a_put_up_n(l1, 16, nm);
        }
        return;
    }
    int cut = -1;
    for (int i = 0; i <= 14 && nm[i]; i++) {
        if (nm[i] == ' ') cut = i;
    }
    if (cut > 0) {
        a_put_up_n(l1, cut + 1, nm);
        const char *rest = nm + cut + 1;
        while (*rest == ' ') rest++;
        a_put_up_n(l2, 16, rest);
    } else {
        a_put_up_n(l1, 13, nm);
        a_put_up_n(l2, 16, nm + 12);
    }
}

/* Compact <=10-char preset label for Chain View top bar ("P04 HEAVEN'S") without mid-word cut */
UI_CUSTOM_FN static void make_short_name(const char *nm, char *out, int cap)
{
    if (!nm || !nm[0]) {
        a_put_up_n(out, cap, "NO PRESET");
        return;
    }
    while (*nm == ' ') nm++;
    int len = 0;
    while (nm[len]) len++;
    int max_c = cap - 1 < 10 ? cap - 1 : 10;
    if (len <= max_c) {
        a_put_up_n(out, max_c + 1, nm);
        return;
    }
    int sp = -1;
    for (int i = 2; i <= max_c && nm[i]; i++) {
        if (nm[i] == ' ') sp = i;
    }
    int take = sp > 0 ? sp : max_c;
    a_put_up_n(out, take + 1, nm);
}
UI_CUSTOM_FN static uint8_t map_theme(const struct ui_theme *t)
{
    if (adp.forced_theme_plus1 > 0u)
        return (uint8_t)((adp.forced_theme_plus1 - 1u) % UI_CTHEME_COUNT);
    if (ui_custom_get_style() == UI_CSTYLE_STOCK) return UI_CTHEME_STOCK_AUTO;
    if (!t || !t->name) return UI_CTHEME_OBSIDIAN_CYAN;
    if (a_starts(t->name, "Daylight") || a_starts(t->name, "Light"))
        return UI_CTHEME_DAYLIGHT_PURE;
    if (a_starts(t->name, "Amber"))
        return UI_CTHEME_STUDIO_AMBER;
    if (a_starts(t->name, "Ember"))
        return UI_CTHEME_VINTAGE_TUBE;
    if (a_starts(t->name, "Graphite"))
        return UI_CTHEME_OLED_MONO;
    if (a_starts(t->name, "Forest"))
        return UI_CTHEME_EMERALD_STAGE;
    if (a_starts(t->name, "Violet"))
        return UI_CTHEME_MIDNIGHT_VIOLET;
    if (a_starts(t->name, "Slate") || a_starts(t->name, "Ocean"))
        return UI_CTHEME_NORDIC_SLATE;
    return UI_CTHEME_OBSIDIAN_CYAN;
}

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

UI_CUSTOM_FN static const struct ui_param *fw_params(const ui_fw_view_t *fw, int b, uint8_t *n_out)
{
    const struct ui_block *blk = &fw->blocks[b];
    if (blk->variant) return blk->variant(n_out);
    *n_out = blk->n;
    return blk->params;
}

static __attribute__((noinline)) uint16_t stock_block_color(const struct ui_block *block,
                                                           const struct ui_theme *theme, int cat)
{
    if (theme && cat < 8 && theme->block[cat]) return theme->block[cat];
    return block->color ? block->color : ui_theme_now()->accent;
}

/* Skip slot number prefix ("10 SVT-VR Normal" -> "SVT-VR NORMAL") when reading slot lists */
UI_CUSTOM_FN static const char *strip_slot_num(const char *s)
{
    if (!s) return "";
    int i = 0;
    while (s[i] >= '0' && s[i] <= '9') i++;
    if (i > 0 && s[i] == ' ') return s + i + 1;
    return s;
}

UI_CUSTOM_FN static void populate_block(const ui_fw_view_t *fw, int b, uint8_t lane, bool is_post,
                           ui_custom_block_t *dst)
{
    uint8_t theme = map_theme(fw->theme);
    const ui_custom_theme_t *th = ui_custom_get_theme(theme);
    int cat = block_cat_of(fw, b);
    const block_cat_t *bc = th->is_light ? &block_cats_light[cat] : &block_cats[cat];
    const struct ui_block *ub = &fw->blocks[b];

    /* Copy suffix ("Delay 2" -> "DL2", "OD/FX 2" -> "OD2") so copies stay distinct in 3 chars */
    int nlen = 0;
    while (ub->name && ub->name[nlen]) nlen++;
    char copy_ch = (nlen >= 2 && ub->name[nlen - 2] == ' ' &&
                    ub->name[nlen - 1] >= '2' && ub->name[nlen - 1] <= '9')
                 ? ub->name[nlen - 1] : '\0';

    if (copy_ch) {
        dst->id[0] = bc->tag[0];
        dst->id[1] = bc->tag[1] ? bc->tag[1] : copy_ch;
        dst->id[2] = bc->tag[1] ? copy_ch : '\0';
        dst->id[3] = '\0';
    } else {
        a_put_up_n(dst->id, (int)sizeof(dst->id), bc->tag);
    }

    a_put_up_n(dst->name, (int)sizeof(dst->name), ub->name ? ub->name : bc->title);
    dst->color   = theme == UI_CTHEME_STOCK_AUTO ? stock_block_color(ub, fw->theme, cat)
                 : th->is_mono ? th->text : bc->color;
    dst->bg      = th->is_mono ? th->surface2 : bc->bg;
    dst->icon    = bc->icon;
    dst->lane    = lane;
    dst->active  = fw_block_on(fw, b);
    dst->is_post = is_post;
    dst->model[0] = '\0';

    for (int k = 0; k < 3; k++) {
        dst->params[k].valid = false;
        dst->params[k].label[0] = '\0';
        dst->params[k].value[0] = '\0';
        dst->params[k].pct = 0;
    }

    uint8_t np = 0;
    const struct ui_param *prms = fw_params(fw, b, &np);
    if (!prms || np == 0) return;

    int start_p = 0;
    if (prms[0].fmt == UI_LIST && prms[0].label && prms[0].v) {
        ui_label_p = &prms[0];
        a_put_up_n(dst->model, (int)sizeof(dst->model),
                   strip_slot_num(prms[0].label(a_round(*prms[0].v))));
        start_p = 1;
        /* Skip Variant / Preset secondary list rows when picking the 3 bar gauges */
        if (np > 1 && prms[1].fmt == UI_LIST) {
            if (a_starts(prms[1].name, "Variant") && prms[1].label && prms[1].v) {
                int ml = 0;
                while (dst->model[ml]) ml++;
                if (ml + 2 < (int)sizeof(dst->model)) {
                    dst->model[ml] = ' ';
                    ui_label_p = &prms[1];
                    a_put_up_n(dst->model + ml + 1, (int)sizeof(dst->model) - ml - 1,
                               prms[1].label(a_round(*prms[1].v)));
                }
            }
            start_p = 2;
        }
    } else if (cat == 0) {
        a_put(dst->model, "NOISE GATE");
    }

    /* Pick up to 3 continuous bar parameters (for Parametric EQ, pick Bass / Mid / Treble gains) */
    int picked = 0;
    if (cat == 4 && np >= 15) {
        static const uint8_t UI_CUSTOM_RO eq_idx[3] = {3, 8, 14};
        for (int k = 0; k < 3; k++) {
            uint8_t pi = eq_idx[k];
            if (pi < np && prms[pi].v) {
                short_param_label(dst->params[picked].label, prms[pi].name);
                fmt_compact_value(dst->params[picked].value, (int)sizeof(dst->params[picked].value),
                                  &prms[pi], *prms[pi].v);
                dst->params[picked].pct = param_pct(&prms[pi], *prms[pi].v);
                dst->params[picked].valid = true;
                picked++;
            }
        }
        return;
    }

    for (int i = start_p; i < (int)np && picked < 3; i++) {
        const struct ui_param *p = &prms[i];
        if (!p->v || p->fmt == UI_LIST || p->fmt == UI_ONOFF ||
            p->fmt == UI_ACTION || p->fmt == UI_HEAD || p->fmt == UI_GO)
            continue;
        short_param_label(dst->params[picked].label, p->name);
        fmt_compact_value(dst->params[picked].value, (int)sizeof(dst->params[picked].value), p, *p->v);
        dst->params[picked].pct = param_pct(p, *p->v);
        dst->params[picked].valid = true;
        picked++;
    }
}

UI_CUSTOM_FN static int step_preset_from(const struct ui_presets *P, bool wrap, int dir)
{
    if (!P || P->count <= 0) return -1;
    int cur = P->current();
    int n = P->count;
    int i = cur < 0 ? (dir > 0 ? -1 : n) : cur;
    for (int k = 0; k < n; k++) {
        i += dir;
        if (i < 0 || i >= n) {
            if (!wrap && cur >= 0) return -1;
            i = (i + n) % n;
        }
        if (P->name(i)) return i;
    }
    return -1;
}

UI_CUSTOM_FN static void build_footswitch_card(const ui_fw_view_t *fw, int side, const ui_custom_theme_t *t,
                                  ui_custom_fs_card_t *out)
{
    static const char *const UI_CUSTOM_RO mode_names[5] = {
        "STOMP", "PRESETS", "SCENES", "STOMP", "LOOPER"
    };
    static const char *const UI_CUSTOM_RO sc_names[4] = {
        "CLEAN", "LEAD", "AMBIENT", "SOLO"
    };
    const struct ui_prefs *pf = fw->prefs;
    uint8_t fm = pf ? (pf->fs_mode % 5u) : 0u;
    a_put(out->mode, mode_names[fm]);

    /* Exact physical LED colour when provided by lights.h (fs_tag_bg), else semantic mode colour */
    uint16_t base_led = (pf && pf->fs_tag_bg) ? pf->fs_tag_bg
                      : (fm == 1u) ? t->accent
                      : (fm == 2u) ? t->amber
                      : t->accent;
    out->led_color = base_led;

    if (!pf) {
        a_put(out->label, side == 0 ? "PREV" : "NEXT");
        return;
    }

    if (pf->fs_txt[side]) {
        a_put_up_n(out->label, (int)sizeof(out->label), pf->fs_txt[side]);
        return;
    }

    if (pf->fs_blk[side] && pf->fs_blk[side] <= fw->ni) {
        int b = (int)pf->fs_blk[side] - 1;
        int cat = block_cat_of(fw, b);
        bool on = fw_block_on(fw, b);
        char *o = a_put(out->label, block_cats[cat].tag);
        o = a_put(o, ": ");
        a_put(o, on ? "ON" : "OFF");
        out->led_color = on ? (pf->fs_tag_bg ? pf->fs_tag_bg : block_cats[cat].color) : t->dim;
        return;
    }

    int a = pf->fs[side];
    int nb = fw->nb > 0 ? fw->nb : 8;
    if (a == UI_FS_TAP(nb)) {
        char *o = a_put(out->label, "TAP ");
        a_put_u(o, pf->bpm ? pf->bpm : 120u);
        return;
    }
    if (a == UI_FS_LOOP_A(nb) || a == UI_FS_LOOP_B(nb)) {
        uint8_t lst = fw->looper ? (fw->looper->state % 6u) : 0u;
        if (a == UI_FS_LOOP_A(nb))
            a_put(out->label, lst == 1u ? "PLAY" : lst == 2u ? "OVERDUB" : "RECORD");
        else
            a_put(out->label, lst == 4u ? "PLAY" : "STOP");
        return;
    }
    if (a >= UI_FS_SCENE_PREV(nb) && a < UI_FS_SCENE_1(nb) + UI_SCENES) {
        int cur = pf->scene ? (int)pf->scene - 1 : 0;
        int to = (a == UI_FS_SCENE_PREV(nb)) ? (cur + 3) % 4
               : (a == UI_FS_SCENE_NEXT(nb)) ? (cur + 1) % 4
               : (a - UI_FS_SCENE_1(nb));
        (void)sc_names;
        out->label[0] = 'S';
        out->label[1] = (char)('1' + (to & 3));
        out->label[2] = '\0';
        out->led_color = pf->fs_tag_bg ? pf->fs_tag_bg : t->amber;
        return;
    }
    if (a >= 2 && a - 2 < nb && a - 2 < fw->ni) {
        int b = a - 2;
        int cat = block_cat_of(fw, b);
        bool on = fw_block_on(fw, b);
        char *o = a_put(out->label, block_cats[cat].tag);
        o = a_put(o, ": ");
        a_put(o, on ? "ON" : "OFF");
        out->led_color = on ? (pf->fs_tag_bg ? pf->fs_tag_bg : block_cats[cat].color) : t->dim;
        return;
    }

    int target = step_preset_from(fw->presets, pf->wrap != 0, a ? 1 : -1);
    if (ui_custom_get_style() == UI_CSTYLE_STOCK) {
        if (target < 0) a_put(out->label, "-");
        else {
            char *o = a_put_pad2(out->label, target + 1);
            *o++ = ' ';
            a_put_up_n(o, (int)sizeof(out->label) - (int)(o - out->label), fw->presets->name(target));
        }
    } else if (target < 0) {
        a_put(out->label, "PRESET --");
        out->led_color = t->dim;
    } else {
        char *o = a_put(out->label, "PRESET ");
        a_put_pad2(o, target + 1);
    }
}

/* ---- Overlay triggers & edge detection --------------------------------------------------------- */
UI_CUSTOM_COLD void ui_custom_trigger_toast(const char *text, uint8_t level, uint8_t ticks)
{
    if (!text || !text[0]) {
        adp.toast_text[0] = '\0';
        adp.toast_ticks = 0;
        adp.toast_level = UI_CTOAST_NONE;
        return;
    }
    a_put_up_n(adp.toast_text, (int)sizeof(adp.toast_text), text);
    adp.toast_level = level;
    adp.toast_ticks = ticks ? ticks : 34u; /* 34 * 50 ms = 1.7 s */
}

UI_CUSTOM_COLD void ui_custom_adapter_notify_msg(const char *a, const char *b)
{
    char combined[48];
    int n = 0;
    if (a) {
        for (int i = 0; a[i] && n < (int)sizeof(combined) - 1; i++)
            combined[n++] = to_up(a[i]);
    }
    if (b) {
        for (int i = 0; b[i] && n < (int)sizeof(combined) - 1; i++)
            combined[n++] = to_up(b[i]);
    }
    combined[n] = '\0';
    if (!n) return;

    uint8_t lvl = UI_CTOAST_ACCENT;
    if (a_contains(combined, "OVERLOAD") || a_contains(combined, "COULD NOT") ||
        a_contains(combined, "BATTERY LOW") || a_contains(combined, "NOT SAVED"))
        lvl = UI_CTOAST_RED;
    else if (a_contains(combined, "SAVED") || a_contains(combined, "ADDED") ||
             a_contains(combined, " ON"))
        lvl = UI_CTOAST_GREEN;
    else if (a_contains(combined, "SCENE"))
        lvl = UI_CTOAST_AMBER;
    else if (a_contains(combined, " OFF") || a_contains(combined, "REMOVED"))
        lvl = UI_CTOAST_MUTED;

    ui_custom_trigger_toast(combined, lvl, 34u);
}

UI_CUSTOM_COLD void ui_custom_set_hold_overlay(uint8_t pct, const char *label)
{
    adp.hold_pct = pct > 100u ? 100u : pct;
    if (label && label[0])
        a_put_up_n(adp.hold_label, (int)sizeof(adp.hold_label), label);
    else if (pct == 0u)
        adp.hold_label[0] = '\0';
}

UI_CUSTOM_COLD void ui_custom_set_floating_menu(bool open, uint8_t idx)
{
    adp.manual_menu_open = open;
    adp.manual_menu_idx = (idx >= UI_CUSTOM_MENU_ITEMS) ? (UI_CUSTOM_MENU_ITEMS - 1u) : idx;
}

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

    out->theme_idx = map_theme(fw->theme);
    const ui_custom_theme_t *th = ui_custom_get_theme(out->theme_idx);

    bool is_perf_home = fw->prefs && fw->prefs->perf && !fw->cv && !fw->sv &&
                        fw->page < 0 && fw->mode != MODE_MOVE_ID;
    out->chain_view    = !is_perf_home;
    out->is_perf_mode  = (fw->prefs && fw->prefs->perf != 0);

    int cur = (fw->ph_pend >= 0) ? fw->ph_pend : (fw->presets ? fw->presets->current() : -1);
    const char *pnm = (cur >= 0 && fw->presets) ? fw->presets->name(cur) : 0;
    out->preset_num     = (cur >= 0 && cur < 250) ? (uint8_t)(cur + 1) : 0u;
    out->preset_total   = (fw->presets && fw->presets->count > 0) ? (uint8_t)fw->presets->count : 100u;
    out->preset_edited  = (fw->ph_pend < 0 && cur >= 0 && fw->presets && fw->presets->edited &&
                           fw->presets->edited() != 0);
    out->preset_pending = (fw->ph_pend >= 0);

    if (ui_custom_get_style() == UI_CSTYLE_STOCK) {
        a_put_up_n(out->stock_name, (int)sizeof(out->stock_name), pnm);
        if (fw->prefs) {
            out->stock_name_size = fw->prefs->name_size;
            out->stock_edited_word = fw->prefs->edited_word != 0;
            out->stock_show_bar = fw->prefs->show_bar != 0;
            out->stock_show_dsp = fw->prefs->show_dsp != 0 && fw->dsp_pct >= 0;
            out->stock_fs_tag_bg = fw->prefs->fs_tag_bg;
        }
    }

    split_hero_name(pnm, out->name_line1, out->name_line2);
    make_short_name(pnm, out->short_name, (int)sizeof(out->short_name));
    out->subtitle[0] = '\0';

    uint16_t bpm = (fw->prefs && fw->prefs->bpm) ? fw->prefs->bpm
                 : (fw->drums && fw->drums->bpm) ? fw->drums->bpm : 120u;
    out->bpm = bpm;
    out->dsp_load = (fw->dsp_pct < 0) ? 0u : (fw->dsp_pct > 100 ? 100u : (uint8_t)fw->dsp_pct);

    if (fw->power) {
        out->bt_connected     = fw->power->bt != 0;
        out->usb_connected    = fw->power->host != 0;
        out->battery_pct      = (int8_t)(fw->power->pct < -1 ? -1 : fw->power->pct > 100 ? 100 : fw->power->pct);
        out->battery_charging = fw->power->charging != 0;
    } else {
        out->battery_pct = -1;
    }

    uint8_t ko = fw->prefs ? fw->prefs->knob_only : 0u;
    out->battery_mode    = fw->prefs ? fw->prefs->battery : 0u;
    out->is_tiny_stomp   = (ko & UI_KO_ON) != 0;
    out->has_menu_icon   = (ko & UI_KO_ICON) != 0;
    out->has_tiny_btns   = (ko & UI_KO_BTNS) != 0;
    out->has_preset_page = (fw->has_preset_page != 0);
    out->show_scenes     = (fw->prefs && fw->prefs->scene != 0);
    adp.last_is_tiny     = out->is_tiny_stomp;
    adp.last_bat_pct     = out->battery_pct;

    out->active_scene  = (fw->prefs && fw->prefs->scene >= 1u && fw->prefs->scene <= 4u)
                       ? (uint8_t)(fw->prefs->scene - 1u) : 0u;
    out->perf_focus    = (!out->chain_view && fw->on_preset >= 0) ? (uint8_t)fw->on_preset : 0u;
    out->moving_block  = (fw->mode == MODE_MOVE_ID);

    /* Build ordered signal chain (FIXED 8-block or FREE up to 12 blocks + parallel Split) */
    bool free_ch = (fw->chain && fw->chain->free != 0);
    int split_b  = (free_ch && fw->chain && fw->chain->row &&
                    fw->chain->split >= 0 && fw->chain->split < fw->ni &&
                    fw_in_chain(fw, fw->chain->split))
                 ? (int)fw->chain->split : -1;

    out->free_chain   = free_ch;
    out->has_split    = (split_b >= 0);
    out->split_active = (split_b >= 0) ? fw_block_on(fw, split_b) : false;
    out->split_view   = (fw->sv != 0 && split_b >= 0);

    int order[UI_MAXB];
    int n_ord = 0;
    int n_all = (split_b >= 0) ? 1 : 0;
    for (int b = 0; b < fw->ni && n_ord < UI_MAXB; b++) {
        if (!fw_in_chain(fw, b)) continue;
        if (b == split_b) continue;
        /* In fixed mode without free_ch, limit to the 8 primary module blocks */
        if (!free_ch && b >= 8) continue;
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
    uint32_t on_mask = 0;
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
        if (out->blocks[cnt].active) on_mask |= (1u << cnt);
        if (!fw->on_preset && fw->sel == b) sel_mapped = cnt;
        cnt++;
    }
    if (split_b >= 0)
        populate_block(fw, split_b, 0, false, &out->split_block);

    bool can_add = (free_ch && fw->chain && fw->chain->add && n_all < (int)fw->chain->max);
    out->has_add     = can_add && !out->split_view;
    out->has_add0    = can_add && !out->split_view && (n_main > 0);
    out->split_add_a = can_add && out->split_view && (n_row_a < 4);
    out->split_add_b = can_add && out->split_view && (n_row_b < 4);

    /* Explicit focus target mapping for Chain View / Split View */
    enum {
        FW_SEL_ADD  = UI_MAXB,
        FW_SEL_ADD0 = UI_MAXB + 1,
        FW_SEL_ADDA = UI_MAXB + 2,
        FW_SEL_ADDB = UI_MAXB + 3,
        FW_SEL_BACK = UI_MAXB + 4
    };
    if (out->chain_view) {
        if (fw->on_preset == 1)       out->chain_focus = UI_CF_PRESET;
        else if (fw->on_preset == 10) out->chain_focus = UI_CF_PRESET_NAME;
        else if (fw->on_preset == 2)  out->chain_focus = UI_CF_SCENE;
        else if (fw->on_preset == 3)  out->chain_focus = UI_CF_SCENE_PICK;
        else if (fw->on_preset == 4)  out->chain_focus = UI_CF_GEAR;
        else if (fw->on_preset == 5)  out->chain_focus = UI_CF_MENU;
        else if (fw->sel == FW_SEL_ADD0) out->chain_focus = UI_CF_ADD0;
        else if (fw->sel == FW_SEL_ADD)  out->chain_focus = UI_CF_ADD;
        else if (fw->sel == FW_SEL_ADDA) out->chain_focus = UI_CF_ADDA;
        else if (fw->sel == FW_SEL_ADDB) out->chain_focus = UI_CF_ADDB;
        else if (fw->sel == FW_SEL_BACK) out->chain_focus = UI_CF_BACK;
        else if (split_b >= 0 && fw->sel == split_b) out->chain_focus = UI_CF_SPLIT;
        else out->chain_focus = UI_CF_BLOCK;
    }

    if (out->moving_block && sel_mapped >= 0) {
        uint8_t lane = out->blocks[sel_mapped].lane;
        int pos = 0, tot = 0;
        if (out->split_view && lane > 0u) {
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

    /* Edge detection for automatic popup toasts on live hardware events */
    unsigned pgen = (fw->presets && fw->presets->gen) ? fw->presets->gen() : 0u;
    bool ovl_now = (out->dsp_load >= 90u);
    if (!adp.seeded) {
        adp.seeded        = true;
        adp.last_preset   = cur;
        adp.last_scene    = out->active_scene;
        adp.last_bpm      = out->bpm;
        adp.last_on_mask  = on_mask;
        adp.last_pgen     = pgen;
        adp.last_overload = ovl_now;
        adp.last_bt       = out->bt_connected;
        adp.last_ui_ticks = fw->ui_ticks;
    } else {
        if (ovl_now && !adp.last_overload) {
            char tbuf[32], *o = a_put(tbuf, "! DSP OVERLOAD ");
            o = a_put_u(o, out->dsp_load);
            a_put(o, "%");
            ui_custom_trigger_toast(tbuf, UI_CTOAST_RED, 34u);
        } else if (out->bt_connected != adp.last_bt) {
            ui_custom_trigger_toast(out->bt_connected ? "BT CONNECTED" : "BT DISCONNECTED",
                                    out->bt_connected ? UI_CTOAST_ACCENT : UI_CTOAST_MUTED, 30u);
        }
        adp.last_preset   = cur;
        adp.last_scene    = out->active_scene;
        adp.last_bpm      = out->bpm;
        adp.last_on_mask  = on_mask;
        adp.last_pgen     = pgen;
        adp.last_overload = ovl_now;
        adp.last_bt       = out->bt_connected;
    }

    /* Advance toast timer on 50 ms ui_refresh ticks */
    if (fw->ui_ticks != adp.last_ui_ticks) {
        uint32_t dt = fw->ui_ticks - adp.last_ui_ticks;
        adp.last_ui_ticks = fw->ui_ticks;
        if (adp.toast_ticks > 0) {
            if (dt >= adp.toast_ticks) {
                adp.toast_ticks = 0;
                adp.toast_text[0] = '\0';
            } else {
                adp.toast_ticks = (uint8_t)(adp.toast_ticks - dt);
            }
        }
    }

    /* Floating Quick Menu state (active when firmware opens Quick Menu ppage==2 or manually opened) */
    bool fw_menu = (fw->mode == MODE_SETTINGS_ID && fw->ppage == 2);
    out->menu_open = fw_menu || adp.manual_menu_open;
    if (fw_menu)
        out->menu_idx = (fw->ssel < 0) ? 0u : (fw->ssel >= UI_CUSTOM_MENU_ITEMS ? (UI_CUSTOM_MENU_ITEMS - 1u) : (uint8_t)fw->ssel);
    else
        out->menu_idx = (adp.manual_menu_idx >= UI_CUSTOM_MENU_ITEMS) ? (UI_CUSTOM_MENU_ITEMS - 1u) : adp.manual_menu_idx;

    {
        a_put(out->menu_pills[0], "SYS");
        a_put(out->menu_pills[1], out->has_preset_page ? (out->free_chain ? "FREE" : "FIX") : "OPT");
        {
            char *o = out->menu_pills[2];
            *o++ = 'P';
            o = a_put_pad2(o, out->preset_num ? out->preset_num : 1);
            if (out->preset_edited) { *o++ = '*'; *o = '\0'; }
        }
        a_put(out->menu_pills[3], out->is_perf_mode ? "PERF" : "CHAIN");
        a_put(out->menu_pills[4], "A440");
        if (fw->looper && fw->looper->max > 0) {
            char *o = a_put_u(out->menu_pills[5], fw->looper->max);
            a_put(o, "S");
        } else {
            a_put(out->menu_pills[5], "135S");
        }
        if (fw->drums && fw->drums->run) {
            char *o = a_put_u(out->menu_pills[6], fw->drums->bpm);
            a_put(o, "BPM");
        } else {
            a_put(out->menu_pills[6], "15 PAT");
        }
        a_put(out->menu_pills[7], "STEREO");
        a_put(out->menu_pills[8], "EQ");
    }

    /* Popup Toast (explicit ui_message takes priority if active, else adapter toast) */
    if (adp.toast_ticks > 0 && adp.toast_text[0]) {
        a_put_up_n(out->popup_text, (int)sizeof(out->popup_text), adp.toast_text);
        out->popup_level = adp.toast_level;
    } else if (fw->msg_ticks > 0 && fw->msg && fw->msg[0]) {
        a_put_up_n(out->popup_text, (int)sizeof(out->popup_text), fw->msg);
        out->popup_level = a_contains(out->popup_text, "OVERLOAD") || a_contains(out->popup_text, "BATTERY LOW")
                         ? UI_CTOAST_RED : UI_CTOAST_ACCENT;
    }

    /* Hold Progress Overlay (400 ms) */
    out->hold_pct = adp.hold_pct;
    a_put_up_n(out->hold_label, (int)sizeof(out->hold_label), adp.hold_label);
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

UI_CUSTOM_COLD uint8_t ui_custom_theme_of(const struct ui_theme *t)
{
    return map_theme(t);
}

UI_CUSTOM_COLD void ui_custom_block_look(const ui_fw_view_t *fw, int b, uint16_t *color, uint16_t *bg, uint8_t *icon)
{
    uint8_t theme = map_theme(fw ? fw->theme : 0);
    const ui_custom_theme_t *th = ui_custom_get_theme(theme);
    int cat = 1;
    if (fw && fw->blocks && b >= 0 && b < fw->ni)
        cat = block_cat_of(fw, b);
    const block_cat_t *bc = th->is_light ? &block_cats_light[cat] : &block_cats[cat];
    if (color) {
        *color = th->is_mono ? th->text : bc->color;
        if (theme == UI_CTHEME_STOCK_AUTO && fw && fw->blocks && b >= 0 && b < fw->ni)
            *color = stock_block_color(&fw->blocks[b], fw->theme, cat);
    }
    if (bg)    *bg = th->is_mono ? th->surface2 : bc->bg;
    if (icon)  *icon = bc->icon;
}

UI_CUSTOM_COLD void ui_custom_force_theme(int idx)
{
    adp.forced_theme_plus1 = (idx >= 0 && idx < UI_CTHEME_COUNT) ? (uint8_t)(idx + 1) : 0u;
    adp.last_frame_hash = 0u;
}

UI_CUSTOM_COLD void ui_custom_force_style(int idx)
{
    ui_custom_set_style((idx >= 0 && idx < UI_CSTYLE_COUNT) ? (uint8_t)idx : UI_CSTYLE_AEON);
    adp.last_frame_hash = 0u;
}

UI_CUSTOM_COLD void ui_custom_get_chrome(bool *is_tiny, int8_t *bat_pct)
{
    if (is_tiny) *is_tiny = adp.last_is_tiny;
    if (bat_pct) *bat_pct = adp.seeded ? adp.last_bat_pct : -1;
}
