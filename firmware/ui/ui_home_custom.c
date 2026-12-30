/* Pixel-crisp RGB565 software renderer for Performance Home, Chain View and modal overlays.
 * Uses pure integer arithmetic, no heap allocation and no libc calls so it compiles identically
 * under freestanding ARM GCC (-ffreestanding -nostdlib -Werror) and desktop ui_preview. */
#include "ui_home_custom.h"
#include "ui_custom_screens.h"

/* ---- 20 RGB565 palettes (10 dark, 10 light) ----------------------------------------------------- */
static const ui_custom_theme_t UI_CUSTOM_RO custom_themes[UI_CTHEME_COUNT] = {
    /* On bg and both surfaces: text 7:1 or more, muted and every state colour 4.5:1, dim (off) 3:1. The accent, the
     * warning colour (UI_WARN), green and red tell apart; cards show against bg without a heavy border. Ten dark, then ten light. Saved by index ("scheme"). */
    {
        false, false,
        UI_RGB565(0x0A, 0x0C, 0x10), UI_RGB565(0x15, 0x19, 0x22),
        UI_RGB565(0x1E, 0x24, 0x33), UI_RGB565(0x2F, 0x38, 0x4C),
        UI_RGB565(0x22, 0xD3, 0xEE), UI_WARN, UI_WARN_BG,
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x82, 0x8C, 0xA1), UI_RGB565(0x69, 0x70, 0x7D),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xFB, 0x5F, 0x79)
    },
    {
        false, false,
        UI_RGB565(0x0C, 0x0A, 0x09), UI_RGB565(0x1A, 0x16, 0x14),
        UI_RGB565(0x26, 0x20, 0x1C), UI_RGB565(0x3B, 0x31, 0x2B),
        UI_RGB565(0xF5, 0x9E, 0x0B), UI_WARN_ORANGE, UI_WARN_BG,
        UI_RGB565(0xFA, 0xF8, 0xF5), UI_RGB565(0x9A, 0x8F, 0x86), UI_RGB565(0x74, 0x6C, 0x67),
        UI_RGB565(0x22, 0xC5, 0x5E), UI_RGB565(0xF8, 0x60, 0x60)
    },
    {
        false, true,
        UI_RGB565(0x00, 0x00, 0x00), UI_RGB565(0x11, 0x11, 0x11),
        UI_RGB565(0x1D, 0x1D, 0x1D), UI_RGB565(0x3A, 0x3A, 0x3A),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0x27, 0x27, 0x2A),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0x88, 0x88, 0x88), UI_RGB565(0x68, 0x68, 0x68),
        UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0xFB, 0x5F, 0x79)
    },
    {
        false, false,
        UI_RGB565(0x07, 0x0D, 0x0B), UI_RGB565(0x11, 0x1E, 0x19),
        UI_RGB565(0x19, 0x2B, 0x24), UI_RGB565(0x26, 0x42, 0x37),
        UI_RGB565(0x10, 0xB9, 0x81), UI_WARN, UI_WARN_BG,
        UI_RGB565(0xEC, 0xFD, 0xF5), UI_RGB565(0x71, 0x95, 0x87), UI_RGB565(0x60, 0x77, 0x6E),
        UI_RGB565(0xB4, 0xE0, 0x45), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        false, false,
        UI_RGB565(0x0B, 0x09, 0x14), UI_RGB565(0x16, 0x12, 0x28),
        UI_RGB565(0x22, 0x1B, 0x3D), UI_RGB565(0x3A, 0x2F, 0x63),
        UI_RGB565(0xC0, 0x84, 0xFC), UI_WARN, UI_WARN_BG,
        UI_RGB565(0xF5, 0xF3, 0xFF), UI_RGB565(0x9C, 0x92, 0xBD), UI_RGB565(0x6F, 0x68, 0x8B),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        false, false,
        UI_RGB565(0x19, 0x17, 0x24), UI_RGB565(0x26, 0x23, 0x3A),
        UI_RGB565(0x31, 0x2E, 0x47), UI_RGB565(0x57, 0x52, 0x6F),
        UI_RGB565(0x9C, 0xCF, 0xD8), UI_WARN, UI_WARN_BG,
        UI_RGB565(0xFA, 0xF4, 0xED), UI_RGB565(0xB4, 0xB0, 0xCA), UI_RGB565(0x7C, 0x78, 0x90),
        UI_RGB565(0x8B, 0xE9, 0xB5), UI_RGB565(0xF2, 0x7C, 0x9C)
    },
    {
        false, false,
        UI_RGB565(0x07, 0x0D, 0x17), UI_RGB565(0x0F, 0x1A, 0x2C),
        UI_RGB565(0x17, 0x27, 0x42), UI_RGB565(0x2C, 0x45, 0x70),
        UI_RGB565(0xFA, 0xCC, 0x15), UI_WARN_ORANGE, UI_WARN_BG,
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x84, 0x9B, 0xBF), UI_RGB565(0x66, 0x78, 0x9A),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        false, false,
        UI_RGB565(0x09, 0x0B, 0x12), UI_RGB565(0x13, 0x18, 0x26),
        UI_RGB565(0x1D, 0x25, 0x3A), UI_RGB565(0x34, 0x42, 0x64),
        UI_RGB565(0xFF, 0x3D, 0x8B), UI_WARN, UI_WARN_BG,
        UI_RGB565(0xF8, 0xFA, 0xFC), UI_RGB565(0x8D, 0x9B, 0xB5), UI_RGB565(0x66, 0x72, 0x8C),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xFF, 0x74, 0x52)
    },
    {
        false, false,
        UI_RGB565(0x16, 0x16, 0x1E), UI_RGB565(0x1F, 0x23, 0x35),
        UI_RGB565(0x29, 0x2E, 0x42), UI_RGB565(0x41, 0x48, 0x68),
        UI_RGB565(0x7A, 0xA2, 0xF7), UI_WARN, UI_WARN_BG,
        UI_RGB565(0xC8, 0xD3, 0xF5), UI_RGB565(0x8E, 0x98, 0xC4), UI_RGB565(0x6E, 0x78, 0x9E),
        UI_RGB565(0x9E, 0xCE, 0x6A), UI_RGB565(0xF7, 0x76, 0x8E)
    },
    {
        false, false,
        UI_RGB565(0x0A, 0x0B, 0x08), UI_RGB565(0x16, 0x18, 0x12),
        UI_RGB565(0x22, 0x25, 0x1B), UI_RGB565(0x3A, 0x3F, 0x2D),
        UI_RGB565(0xB8, 0xF2, 0x3A), UI_WARN, UI_WARN_BG,
        UI_RGB565(0xF4, 0xF7, 0xEA), UI_RGB565(0x98, 0xA0, 0x88), UI_RGB565(0x6F, 0x76, 0x5F),
        UI_RGB565(0x2D, 0xD4, 0xBF), UI_RGB565(0xFF, 0x6B, 0x7D)
    },
    {
        true, false,
        UI_RGB565(0xE8, 0xED, 0xF4), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDC, 0xE4, 0xEE), UI_RGB565(0xA9, 0xB6, 0xC8),
        UI_RGB565(0x03, 0x69, 0xA1), UI_WARN_LIGHT, UI_WARN_LIGHT_BG,
        UI_RGB565(0x0F, 0x17, 0x2A), UI_RGB565(0x47, 0x55, 0x69), UI_RGB565(0x6D, 0x7A, 0x8F),
        UI_RGB565(0x14, 0x69, 0x3A), UI_RGB565(0xB8, 0x12, 0x3F)
    },
    {
        true, false,
        UI_RGB565(0xEF, 0xE6, 0xD6), UI_RGB565(0xFC, 0xF9, 0xF2),
        UI_RGB565(0xEA, 0xDF, 0xCB), UI_RGB565(0xC2, 0xB2, 0x98),
        UI_RGB565(0xA0, 0x46, 0x07), UI_RGB565(0x6B, 0x52, 0x00), UI_WARN_LIGHT_BG,
        UI_RGB565(0x29, 0x1F, 0x16), UI_RGB565(0x68, 0x58, 0x48), UI_RGB565(0x85, 0x75, 0x5F),
        UI_RGB565(0x14, 0x69, 0x2F), UI_RGB565(0xA8, 0x10, 0x3C)
    },
    {
        true, true,
        UI_RGB565(0xE9, 0xE9, 0xEB), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDE, 0xDE, 0xE2), UI_RGB565(0xA6, 0xA6, 0xAE),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x27, 0x27, 0x2A), UI_RGB565(0xE4, 0xE4, 0xE7),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x52, 0x52, 0x5B), UI_RGB565(0x74, 0x74, 0x7E),
        UI_RGB565(0x18, 0x18, 0x1B), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        true, false,
        UI_RGB565(0xDD, 0xF0, 0xE8), UI_RGB565(0xF7, 0xFD, 0xFA),
        UI_RGB565(0xCF, 0xE6, 0xDC), UI_RGB565(0x94, 0xBD, 0xAC),
        UI_RGB565(0x0B, 0x6B, 0x57), UI_WARN_LIGHT, UI_WARN_LIGHT_BG,
        UI_RGB565(0x0C, 0x24, 0x1D), UI_RGB565(0x3F, 0x5F, 0x54), UI_RGB565(0x62, 0x87, 0x7A),
        UI_RGB565(0x3F, 0x62, 0x12), UI_RGB565(0xB0, 0x10, 0x41)
    },
    {
        true, false,
        UI_RGB565(0xE9, 0xE5, 0xF5), UI_RGB565(0xFB, 0xFA, 0xFF),
        UI_RGB565(0xDC, 0xD5, 0xEE), UI_RGB565(0xB1, 0xA5, 0xD0),
        UI_RGB565(0x6A, 0x35, 0xC9), UI_WARN_LIGHT, UI_WARN_LIGHT_BG,
        UI_RGB565(0x1E, 0x16, 0x33), UI_RGB565(0x54, 0x4A, 0x6E), UI_RGB565(0x7D, 0x72, 0x98),
        UI_RGB565(0x17, 0x66, 0x3A), UI_RGB565(0xB5, 0x12, 0x3F)
    },
    {
        true, false,
        UI_RGB565(0xF6, 0xE4, 0xE6), UI_RGB565(0xFF, 0xF8, 0xF8),
        UI_RGB565(0xF0, 0xD6, 0xDA), UI_RGB565(0xCF, 0xA6, 0xAE),
        UI_RGB565(0xB0, 0x1B, 0x5C), UI_WARN_LIGHT, UI_WARN_LIGHT_BG,
        UI_RGB565(0x2E, 0x12, 0x19), UI_RGB565(0x6B, 0x46, 0x50), UI_RGB565(0x95, 0x70, 0x7A),
        UI_RGB565(0x1B, 0x66, 0x3A), UI_RGB565(0xB3, 0x26, 0x0B)
    },
    {
        true, false,
        UI_RGB565(0xEC, 0xEB, 0xE6), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDE, 0xE3, 0xEE), UI_RGB565(0xA9, 0xB4, 0xCC),
        UI_RGB565(0x1D, 0x46, 0xC2), UI_WARN_LIGHT, UI_WARN_LIGHT_BG,
        UI_RGB565(0x10, 0x19, 0x35), UI_RGB565(0x46, 0x50, 0x70), UI_RGB565(0x6F, 0x7A, 0x98),
        UI_RGB565(0x14, 0x69, 0x3A), UI_RGB565(0xB8, 0x12, 0x3F)
    },
    {
        true, false,
        UI_RGB565(0xF1, 0xEA, 0xD6), UI_RGB565(0xFD, 0xF6, 0xE3),
        UI_RGB565(0xE6, 0xDF, 0xC8), UI_RGB565(0xBD, 0xB6, 0x9C),
        UI_RGB565(0x0C, 0x6A, 0x73), UI_WARN_LIGHT, UI_WARN_LIGHT_BG,
        UI_RGB565(0x07, 0x36, 0x42), UI_RGB565(0x4A, 0x61, 0x6A), UI_RGB565(0x72, 0x7D, 0x82),
        UI_RGB565(0x56, 0x66, 0x00), UI_RGB565(0xA8, 0x18, 0x4E)
    },
    {
        true, false,
        UI_RGB565(0xDE, 0xDE, 0xDA), UI_RGB565(0xF6, 0xF6, 0xF3),
        UI_RGB565(0xD0, 0xD0, 0xCB), UI_RGB565(0xA3, 0xA3, 0x9D),
        UI_RGB565(0xA3, 0x33, 0x05), UI_WARN_LIGHT, UI_WARN_LIGHT_BG,
        UI_RGB565(0x1A, 0x1A, 0x18), UI_RGB565(0x4C, 0x4C, 0x48), UI_RGB565(0x71, 0x71, 0x6C),
        UI_RGB565(0x1F, 0x63, 0x36), UI_RGB565(0xA6, 0x0F, 0x45)
    },
    {
        true, true,
        UI_RGB565(0xB9, 0xC5, 0x96), UI_RGB565(0xCC, 0xD7, 0xA9),
        UI_RGB565(0xA9, 0xB6, 0x83), UI_RGB565(0x7F, 0x8C, 0x5E),
        UI_RGB565(0x1D, 0x2B, 0x12), UI_RGB565(0x2F, 0x3F, 0x1E), UI_RGB565(0xC2, 0xCD, 0x9E),
        UI_RGB565(0x12, 0x1C, 0x0A), UI_RGB565(0x36, 0x44, 0x2A), UI_RGB565(0x55, 0x62, 0x3D),
        UI_RGB565(0x24, 0x40, 0x1A), UI_RGB565(0x7A, 0x15, 0x12)
    }
};

/* what this call draws with: oss_call.set and its fonts (ui_new_shell) */
static uint8_t cur_style UI_CUSTOM_OCRAM, font_pixel UI_CUSTOM_OCRAM;
const struct oss_font *ui_fonts UI_CUSTOM_OCRAM;
UI_CUSTOM_COLD uint8_t ui_custom_get_style(void) { return cur_style; }

/* ---- 14x14 1-bit block icons (MSB bit 13 = column 0, bit 0 = column 13) ----------------------- */
static const uint16_t UI_CUSTOM_RO icons14[OSS_I_SPLIT + 1][14] = {
    /* GAT */
    {0x0000, 0x00C0, 0x00C0, 0x03F0, 0x04C8, 0x08C4, 0x1F3E, 0x08C4, 0x04C8, 0x03F0, 0x00C0, 0x00C0, 0x0000, 0x0000},
    /* OD */
    {0x0000, 0x07F8, 0x0804, 0x0B34, 0x0804, 0x0FFC, 0x0804, 0x09E4, 0x09E4, 0x0804, 0x07F8, 0x0000, 0x0000, 0x0000},
    /* NAM */
    {0x0000, 0x1FFE, 0x1002, 0x173A, 0x152A, 0x173A, 0x1002, 0x1FFE, 0x16DA, 0x1002, 0x1FFE, 0x0C0C, 0x0000, 0x0000},
    /* CAB */
    {0x0000, 0x0FFC, 0x0804, 0x0BF4, 0x0A14, 0x0AD4, 0x0AD4, 0x0A14, 0x0BF4, 0x0804, 0x0FFC, 0x0618, 0x0000, 0x0000},
    /* EQ */
    {0x0000, 0x0888, 0x0888, 0x1C88, 0x089C, 0x0888, 0x09C8, 0x0888, 0x0888, 0x0888, 0x0000, 0x0000, 0x0000, 0x0000},
    /* MOD */
    {0x0000, 0x0000, 0x0700, 0x0880, 0x1040, 0x2022, 0x0014, 0x000C, 0x0000, 0x0700, 0x0880, 0x1042, 0x003C, 0x0000},
    /* DLY */
    {0x0000, 0x0300, 0x0480, 0x0848, 0x0844, 0x0852, 0x0852, 0x0844, 0x0848, 0x0480, 0x0300, 0x0000, 0x0000, 0x0000},
    /* RVB */
    {0x0000, 0x01E0, 0x0618, 0x09E4, 0x1212, 0x14C9, 0x1529, 0x14C9, 0x1212, 0x09E4, 0x0618, 0x01E0, 0x0000, 0x0000},
    /* WAH */
    {0x0000, 0x0000, 0x001C, 0x0074, 0x01C8, 0x0710, 0x1C20, 0x1040, 0x1FFE, 0x0804, 0x0FFC, 0x0000, 0x0000, 0x0000},
    /* SPL */
    {0x0000, 0x0000, 0x007E, 0x00C0, 0x0180, 0x0300, 0x1E00, 0x1E00, 0x0300, 0x0180, 0x00C0, 0x007E, 0x0000, 0x0000}
};

/* ---- status icons ------------------------------------------------------------------------------ */
static const uint16_t UI_CUSTOM_RO ic12_usb[12] = {
    0x020, 0x070, 0x020, 0x124, 0x124, 0x0A8, 0x070, 0x020, 0x070, 0x070, 0x020, 0x000
};
static const uint16_t UI_CUSTOM_RO ic12_bt[12] = {
    0x020, 0x030, 0x028, 0x124, 0x0A8, 0x070, 0x0A8, 0x124, 0x028, 0x030, 0x020, 0x000
};

static const uint16_t UI_CUSTOM_RO ic12_play[2][12] = {    /* the drums, the looper */
    {0x801, 0x402, 0x204, 0x1F8, 0x606, 0x801, 0xE07, 0x9F9, 0x801, 0x801, 0x606, 0x1F8},
    {0x020, 0x030, 0x3F8, 0x430, 0x822, 0x801, 0x801, 0x441, 0x0C2, 0x1FC, 0x0C0, 0x040}
};

typedef uint32_t __attribute__((may_alias)) px2_t;          /* two pixels at once */

/* ---- Only what changed is drawn ----------------------------------------------------------------------------------
 * The main loop gets what the audio leaves (about 20 % of the CPU with a heavy preset), so a whole screen for every
 * change is slow. Every frame is rendered twice (ui_custom_pass): the first time dry, where everything that writes
 * pixels only notes what it would do in the 8-line bands it touches (band_now); then for real, but only in the bands
 * whose notes differ from what they show (draw_mask). So whatever writes into the framebuffer must start with FB_GATE
 * and skip the lines that are not ROW_ON, and a render function must do the same when it is called twice.
 * With UI_CUSTOM_CHECK (the desktop preview) every frame is compared with one drawn in full (ui_shell.c). */
#define NBANDS    OSS_NBANDS
#define ALL_BANDS OSS_ALL_BANDS
static uint32_t band_now[NBANDS] UI_CUSTOM_OCRAM, band_drawn[NBANDS] UI_CUSTOM_OCRAM;
static uint32_t draw_mask = ALL_BANDS;
static bool dry;

static inline uint32_t mix(uint32_t h, uint32_t v) { h = (h ^ v) * 0x9E3779B1u; return h ^ (h >> 15); }
static inline uint32_t mix_xy(uint32_t h, int a, int b) { return mix(h, (uint32_t)a ^ (uint32_t)b << 16); }
UI_CUSTOM_FAST static uint32_t mix_box(uint32_t kind, int x, int y, int w, int h, uint32_t c)
{
    return mix(mix_xy(mix_xy(kind, x, y), w, h), c);
}
UI_CUSTOM_FN static uint32_t mix_str(uint32_t h, const char *s)
{
    while (*s) h = mix(h, (uint8_t)*s++);
    return h;
}
/* lines y .. y + h - 1: the bands they are in */
UI_CUSTOM_FAST static uint32_t bands_of(int y, int h)
{
    int e = y + h - 1;
    if (y < 0) y = 0;
    if (e > UI_CUSTOM_H - 1) e = UI_CUSTOM_H - 1;
    if (y > e) return 0;
    return ((2u << (e / OSS_BAND)) - 1u) & ~((1u << (y / OSS_BAND)) - 1u);
}
UI_CUSTOM_FAST static void fb_note(uint32_t bands, uint32_t key)
{
    for (int b = 0; bands; b++, bands >>= 1)
        if (bands & 1u) band_now[b] = mix(band_now[b], key);
}
#define FB_GATE(y, h, key) do { uint32_t bands_ = bands_of(y, h); \
                                if (dry) { fb_note(bands_, key); return; } \
                                if (!(bands_ & draw_mask)) return; } while (0)
#define ROW_ON(y) ((draw_mask >> ((unsigned)(y) / OSS_BAND)) & 1u)

static inline __attribute__((always_inline)) uint16_t mix565(uint16_t dst, uint16_t src, int alpha256)
{
    int dr = (dst >> 11) & 31, dg = (dst >> 5) & 63, db = dst & 31;
    int sr = (src >> 11) & 31, sg = (src >> 5) & 63, sb = src & 31;
    int r = dr + (((sr - dr) * alpha256) >> 8);
    int g = dg + (((sg - dg) * alpha256) >> 8);
    int b = db + (((sb - db) * alpha256) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* ---- Tiny freestanding string & number helpers ------------------------------------------------- */
UI_CUSTOM_FN int c_strlen(const char *s)
{
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

UI_CUSTOM_FN char *c_put(char *o, const char *s)
{
    if (s) {
        while (*s) *o++ = *s++;
    }
    *o = '\0';
    return o;
}

UI_CUSTOM_FN char *c_put_u(char *o, uint32_t v)
{
    char tmp[11];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v);
    while (n) *o++ = tmp[--n];
    *o = '\0';
    return o;
}

UI_CUSTOM_FN char *c_put_pad2(char *o, uint32_t v)
{
    if (v >= 100u) *o++ = (char)('0' + ((v / 100u) % 10u));
    *o++ = (char)('0' + ((v / 10u) % 10u));
    *o++ = (char)('0' + (v % 10u));
    *o = '\0';
    return o;
}

/* ---- Crisp RGB565 framebuffer primitives ------------------------------------------------------- */
UI_CUSTOM_FN void fb_px(uint16_t *fb, int x, int y, uint16_t c)
{
    if ((unsigned)x >= UI_CUSTOM_W || (unsigned)y >= UI_CUSTOM_H) return;
    FB_GATE(y, 1, mix(mix_xy(1u, x, y), c));
    fb[y * UI_CUSTOM_W + x] = c;
}

UI_CUSTOM_FAST void fb_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    int x1 = x < 0 ? 0 : x;
    int y1 = y < 0 ? 0 : y;
    int x2 = x + w > UI_CUSTOM_W ? UI_CUSTOM_W : x + w;
    int y2 = y + h > UI_CUSTOM_H ? UI_CUSTOM_H : y + h;
    if (x1 >= x2 || y1 >= y2) return;
    FB_GATE(y1, y2 - y1, mix_box(2u, x1, y1, x2, y2, c));
    const uint32_t cc = c | (uint32_t)c << 16;
    for (int py = y1; py < y2; py++) {
        if (!ROW_ON(py)) continue;
        uint16_t *p = fb + py * UI_CUSTOM_W + x1;
        int n = x2 - x1;
        if ((uintptr_t)p & 2u) { *p++ = c; n--; }
        px2_t *q = (px2_t *)(void *)p;
        for (; n >= 8; n -= 8, q += 4) { q[0] = cc; q[1] = cc; q[2] = cc; q[3] = cc; }
        for (; n >= 2; n -= 2) *q++ = cc;
        if (n) *(uint16_t *)(void *)q = c;
    }
}

UI_CUSTOM_FN void fb_hline(uint16_t *fb, int x, int y, int w, uint16_t c)
{
    fb_fill_rect(fb, x, y, w, 1, c);
}

UI_CUSTOM_FN void fb_vline(uint16_t *fb, int x, int y, int h, uint16_t c)
{
    fb_fill_rect(fb, x, y, 1, h, c);
}

/* Exact pixel-for-pixel mirror of fillRoundRect / drawRoundRect from the user's HTML simulator */
UI_CUSTOM_FAST void fb_fill_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    FB_GATE(y, h, mix(mix_box(3u, x, y, w, h, c), (uint32_t)r));
    if (cur_style == UI_CSTYLE_BRUTAL) r = 0;
    else if (cur_style == UI_CSTYLE_GHIBLI && r > 0 && r < 4 && w >= 12 && h >= 12) r = 4;
    else if (cur_style == UI_CSTYLE_SOFT && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    else if (cur_style == UI_CSTYLE_GLASS && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    int m = (w < h ? w : h) / 2;
    if (r > m) r = m;
    if (r <= 0) {
        fb_fill_rect(fb, x, y, w, h, c);
        return;
    }
    fb_fill_rect(fb, x + r, y, w - 2 * r, h, c);
    fb_fill_rect(fb, x, y + r, r, h - 2 * r, c);
    fb_fill_rect(fb, x + w - r, y + r, r, h - 2 * r, c);
    for (int dy = 0; dy < r; dy++) {
        for (int dx = 0; dx < r; dx++) {
            if ((r - 1 - dx) * (r - 1 - dx) + (r - 1 - dy) * (r - 1 - dy) <= r * r - r) {
                fb_px(fb, x + dx, y + dy, c);
                fb_px(fb, x + w - 1 - dx, y + dy, c);
                fb_px(fb, x + dx, y + h - 1 - dy, c);
                fb_px(fb, x + w - 1 - dx, y + h - 1 - dy, c);
            }
        }
    }
}

UI_CUSTOM_COLD void fb_draw_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c, int thick)
{
    if (w <= 0 || h <= 0 || thick <= 0) return;
    FB_GATE(y, h, mix_xy(mix_box(4u, x, y, w, h, c), r, thick));
    if (cur_style == UI_CSTYLE_BRUTAL) r = 0;
    else if (cur_style == UI_CSTYLE_GHIBLI && r > 0 && r < 4 && w >= 12 && h >= 12) r = 4;
    else if (cur_style == UI_CSTYLE_SOFT && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    else if (cur_style == UI_CSTYLE_GLASS && r > 0 && r < 8 && w >= 20 && h >= 18) r = 8;
    for (int t = 0; t < thick; t++) {
        int tx = x + t, ty = y + t, tw = w - 2 * t, th = h - 2 * t;
        int tr = r - t;
        if (tr < 0) tr = 0;
        if (tw <= 0 || th <= 0) break;
        int m = (tw < th ? tw : th) / 2;
        if (tr > m) tr = m;
        fb_hline(fb, tx + tr, ty, tw - 2 * tr, c);
        fb_hline(fb, tx + tr, ty + th - 1, tw - 2 * tr, c);
        fb_vline(fb, tx, ty + tr, th - 2 * tr, c);
        fb_vline(fb, tx + tw - 1, ty + tr, th - 2 * tr, c);
        if (tr > 0) {
            if (cur_style == UI_CSTYLE_AEON) {
                /* AEON signature: crisp 1px beveled/cut retro-futuristic corner (52b94ef) */
                fb_px(fb, tx + 1, ty + 1, c);
                fb_px(fb, tx + tw - 2, ty + 1, c);
                fb_px(fb, tx + 1, ty + th - 2, c);
                fb_px(fb, tx + tw - 2, ty + th - 2, c);
            } else {
                int lim = tr * tr - tr;
                for (int dy = 0; dy < tr; dy++) {
                    int oy = tr - 1 - dy;
                    for (int dx = 0; dx < tr; dx++) {
                        int ox = tr - 1 - dx;
                        if (ox * ox + oy * oy <= lim) {
                            bool out_l = (dx == 0) || ((ox + 1) * (ox + 1) + oy * oy > lim);
                            bool out_u = (dy == 0) || (ox * ox + (oy + 1) * (oy + 1) > lim);
                            if (out_l || out_u) {
                                fb_px(fb, tx + dx, ty + dy, c);
                                fb_px(fb, tx + tw - 1 - dx, ty + dy, c);
                                fb_px(fb, tx + dx, ty + th - 1 - dy, c);
                                fb_px(fb, tx + tw - 1 - dx, ty + th - 1 - dy, c);
                            }
                        }
                    }
                }
            }
        }
    }
}

UI_CUSTOM_COLD void fb_card_box(uint16_t *fb, int x, int y, int w, int h, int r,
                                uint16_t fill, uint16_t edge, int thick)
{
    uint8_t st = cur_style;
    if (st == UI_CSTYLE_GLASS) {
        int gr = (r > 0 && r < 8 && w >= 22 && h >= 18) ? 8 : r;
        fb_glass_panel(fb, x, y, w, h, gr, fill, thick >= 2 ? 190 : fill == edge ? 240 : 168, true, thick >= 2, edge);
        return;
    }
    if (st == UI_CSTYLE_BRUTAL) {
        fb_fill_rect(fb, x, y, w, h, fill);
        fb_draw_rrect(fb, x, y, w, h, 0, edge, thick);
        return;
    }
    if (st == UI_CSTYLE_SOFT) {
        int sr = (r > 0 && r < 8 && w >= 22 && h >= 18) ? 8 : r;
        fb_rbox_aa(fb, x, y, w, h, sr, fill);
        if (thick >= 2) fb_draw_rrect(fb, x, y, w, h, sr, edge, thick);
        return;
    }
    if (st == UI_CSTYLE_GHIBLI && w >= 8 && h >= 8) {
        uint16_t sh = UI_RGB565(0x0D, 0x0C, 0x14);
        int sr = (r > 0 && r < 4 && w >= 12 && h >= 12) ? 4 : r;
        fb_fill_rrect(fb, x + 2, y + 2, w, h, sr, sh);
    }
    fb_fill_rrect(fb, x, y, w, h, r, fill);
    fb_draw_rrect(fb, x, y, w, h, r, edge, thick);
}

UI_CUSTOM_FAST int fb_measure_aa(const char *s, const struct oss_font *f)
{
    int w = 0;
    for (; *s; s++) w += f->g[(*s < 0x20 || *s > 0x7E ? '?' : *s) - 0x20].adv;
    return w;
}
/* a letter in 5 x 7 (five columns, bit 0 the top), out of the pixel letters' smallest size, whose pixels are one large; that
 * keeps only the columns and rows a letter has: they go in the middle, ">" one to the right */
UI_CUSTOM_FAST static void px5x7(char c, uint8_t col[5])
{
    const struct oss_font *f = &font_marks;
    for (int i = 0; i < 5; i++) col[i] = 0;
    if (c <= ' ' || c > '~' || !f->px) return;
    const struct oss_glyph *g = &f->g[c - 0x20];
    const uint8_t *q = f->px + g->off;
    col += (5 - g->w) / 2 + (c == '>');
    for (int i = 0, x = 0; x < g->w; x++)
        for (int y = g->y0 - f->g['H' - 0x20].y0, e = y + g->h; y < e; y++, i++)
            if (q[i >> 1] >> ((i & 1) * 4) & 15) col[x] |= (uint8_t)(1u << y);
}

/* Large signs in pixels of scale x scale (the preset's number, the tuner's note), as wide as 6 * scale each; with the
 * smooth font its size nearest to that, in the middle of the same place. scale 1: font_tiny, in both. */
UI_CUSTOM_COLD int fb_measure_text(const char *s, int scale)
{
    int n = c_strlen(s);
    if (scale == 1) return fb_measure_aa(s, &font_tiny);
    return n > 0 ? (n * 6 * scale - scale) : 0;
}

UI_CUSTOM_COLD void fb_draw_text(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale)
{
    if (scale == 1 || !font_pixel) {
        const struct oss_font *f = scale == 1 ? &font_tiny : scale == 2 ? &font_title : scale == 3 ? &font_big : &font_huge;
        int w = fb_measure_aa(s, f);
        fb_draw_aa(fb, x + (fb_measure_text(s, scale) - w) / 2, fb_aa_vcenter_y(y, 7 * scale, f), s, c, f);
        return;
    }
    FB_GATE(y, 7 * scale, mix_str(mix_box(5u, x, y, scale, 0, c), s));
    uint8_t col[5];
    for (; *s; s++, x += 6 * scale) {
        px5x7(*s, col);
        for (int k = 0; k < 35; k++)
            if (col[k / 7] >> (k % 7) & 1)
                fb_fill_rect(fb, x + k / 7 * scale, y + k % 7 * scale, scale, scale, c);
    }
}

UI_CUSTOM_COLD void fb_draw_text_centered(uint16_t *fb, int cx, int y, const char *s, uint16_t c, int scale)
{
    fb_draw_text(fb, cx - fb_measure_text(s, scale) / 2, y, s, c, scale);
}

UI_CUSTOM_FAST void fb_draw_aa_max(uint16_t *fb, int x, int y, const char *s,
                                   uint16_t fg, const struct oss_font *f, int max_px)
{
    if (!s) return;
    FB_GATE(y, f->height, mix_str(mix_box(6u, x, y, f->height, max_px, fg), s));   /* (no two fonts are as high) */
    int lim = max_px, dots = 0;                            /* too long: cut, with "..." in its room */
    if (max_px > 0 && fb_measure_aa(s, f) > max_px) { dots = 3 * (int)f->g['.' - 0x20].adv; lim -= dots; }
    int pen = x;
    int fr = (fg >> 11) & 31, fgc = (fg >> 5) & 63, fb_c = fg & 31;
    for (; *s; s++) {
        char ch = *s;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const struct oss_glyph *g = &f->g[ch - 0x20];
        if (dots) {
            int need = (int)g->adv;                        /* (no "Ampeg ...": a space only with what follows it) */
            if (ch == ' ' && s[1] >= 0x20 && s[1] <= 0x7E) need += (int)f->g[s[1] - 0x20].adv;
            if (pen - x + need > lim) {
                dots = 0;
                s = "...";
                g = &f->g['.' - 0x20];
            }
        }
        const uint8_t *q = f->px + g->off;
        for (int gx = 0, k = 0; gx < (int)g->w; gx++) {      /* (column by column) */
            int px = pen + (int)g->x0 + gx;
            for (int gy = 0; gy < (int)g->h; gy++, k++) {
                int a = q[k >> 1] >> ((k & 1) * 4) & 15;
                int py = y + (int)g->y0 + gy;
                if (!a || (unsigned)px >= (unsigned)UI_CUSTOM_W || (unsigned)py >= (unsigned)UI_CUSTOM_H || !ROW_ON(py)) continue;
                uint16_t *d = &fb[py * UI_CUSTOM_W + px], bg = *d;
                if (a == 15) { *d = fg; continue; }
                int br = (bg >> 11) & 31, bgc = (bg >> 5) & 63, bb = bg & 31;
                *d = (uint16_t)(((br + (fr - br) * a / 15) << 11) | ((bgc + (fgc - bgc) * a / 15) << 5) | (bb + (fb_c - bb) * a / 15));
            }
        }
        pen += (int)g->adv;
    }
}

UI_CUSTOM_COLD void fb_draw_aa(uint16_t *fb, int x, int y, const char *s,
                               uint16_t fg, const struct oss_font *f)
{
    fb_draw_aa_max(fb, x, y, s, fg, f, 0);
}

UI_CUSTOM_COLD void fb_draw_aa_centered(uint16_t *fb, int cx, int y, const char *s,
                                        uint16_t fg, const struct oss_font *f)
{
    int tw = fb_measure_aa(s, f);
    fb_draw_aa_max(fb, cx - tw / 2, y, s, fg, f, 0);
}

UI_CUSTOM_COLD int fb_aa_vcenter_y(int by, int bh, const struct oss_font *f)
{
    const struct oss_glyph *cap = &f->g['H' - 0x20];
    return by + (bh - (int)cap->h) / 2 - (int)cap->y0;
}

/* s in the middle of a box, cut to its width */
UI_CUSTOM_COLD void fb_box_text(uint16_t *fb, int x, int y, int w, int h, const char *s, uint16_t fg, const struct oss_font *f)
{
    int tw = fb_measure_aa(s, f);
    if (tw > w) tw = w;
    fb_draw_aa_max(fb, x + (w - tw) / 2, fb_aa_vcenter_y(y, h, f), s, fg, f, w);
}

/* A level meter len long, th across, from x to the right (vert: from its bottom y up): yellow from -12 dB, red from -3 */
UI_CUSTOM_COLD void fb_meter(uint16_t *fb, int x, int y, int len, int th, bool vert, const struct oss_meter *m, const ui_custom_theme_t *t)
{
    const int lit = m->lit * len / OSS_METER, pk = m->peak * len / OSS_METER, z[4] = {0, len * 3 / 4, len * 15 / 16, len};
    for (int k = 0; k < 3; k++) {
        uint16_t c = k == 0 ? t->green : k == 1 ? t->warn : t->red;
        for (int part = 0; part < 3; part++) {             /* the rest, the lit part, the peak */
            int a = part == 2 ? pk - 1 : z[k], b = part == 2 ? pk : part && lit < z[k + 1] ? lit : z[k + 1];
            if (b <= a || a < z[k] || a >= z[k + 1]) continue;
            uint16_t col = part ? c : t->border;
            if (vert) fb_fill_rect(fb, x, y - b, th, b - a, col); else fb_fill_rect(fb, x + a, y, b - a, th, col);
        }
    }
}

/* A dial's pixels, 2 R + 3 a line: the angle, 0..250 of the ring's 270 degrees (255: the gap); how much of the pixel is
 * the face (low half, 0..15) and the ring (high half) */
UI_CUSTOM_COLD static void dial_tab(int R, uint8_t *ang, uint8_t *cov)
{
    float th = R >= 10 ? 3.0f : 2.0f, ri = (float)R - th, rb = ri - (R >= 10 ? 2.5f : 1.5f);
    for (int y = -R - 1; y <= R + 1; y++)
        for (int x = -R - 1; x <= R + 1; x++) {
            float fx = (float)x, fy = (float)y, r = um_sqrt(fx * fx + fy * fy), d = r - ri < (float)R - r ? r - ri : (float)R - r;
            int f = um_cov16(rb + 0.5f - r), g = um_cov16(d + 0.5f);
            float u = um_atan2(fy, fx) - 2.35619449f;
            if (u < 0) u += 6.28318548f;
            u *= 53.0516477f;                              /* (250 / 270 degrees) */
            *ang++ = u > 250.5f ? 255 : (uint8_t)um_round(u);
            *cov++ = (uint8_t)((f > 15 ? 15 : f) | (g > 15 ? 15 : g) << 4);
        }
}
UI_CUSTOM_COLD static void dial_dir(int pct, int *x, int *y)   /* where it points at pct, 256 long */
{
    float a = 2.35619449f + (float)pct * 0.0471238898f;
    *x = um_round(um_sin(a + 1.57079637f) * 256.0f);
    *y = um_round(um_sin(a) * 256.0f);
}
/* A dial, as the original's: a ring (270 degrees) lit from p0 to pct, a face, a pointer. Each pixel's angle and its
 * parts are worked out once for a size and kept (all of a page's are as large). */
#define DIAL_RMAX 22
UI_CUSTOM_FAST void fb_dial(uint16_t *fb, int cx, int cy, int R, int pct, int p0, uint16_t arc, const ui_custom_theme_t *t)
{
    static uint8_t ang[(2 * DIAL_RMAX + 3) * (2 * DIAL_RMAX + 3)] UI_CUSTOM_OCRAM, cov[sizeof ang] UI_CUSTOM_OCRAM;
    static int made UI_CUSTOM_OCRAM;
    if (R > DIAL_RMAX) R = DIAL_RMAX;
    FB_GATE(cy - R - 1, 2 * R + 3, mix_xy(mix_box(17u, cx, cy, R, pct << 8 | p0, arc), t->border, t->text));
    if (made != R) { made = R; dial_tab(R, ang, cov); }
    int lo = (p0 < pct ? p0 : pct) * 5 / 2, hi = (p0 < pct ? pct : p0) * 5 / 2, px, py;
    dial_dir(pct, &px, &py);                          /* (where it points, 256 long) */
    const int rb = 256 * R - (R >= 10 ? 1408 : 896), hw = R >= 10 ? 358 : 282;
    const uint16_t track = blend565(t->border, t->muted, 64);
    int was = -1;                                          /* (most of the face is one colour: worked out once) */
    uint16_t fc = 0;
    const uint8_t *a = ang, *v = cov;
    for (int y = -R - 1; y <= R + 1; y++, a += 2 * R + 3, v += 2 * R + 3) {
        if ((unsigned)(cy + y) >= UI_CUSTOM_H || !ROW_ON(cy + y)) continue;
        for (int x = -R - 1; x <= R + 1; x++) {
            int k = x + R + 1, face = v[k] & 15, ring = v[k] >> 4;
            if (!v[k] || (unsigned)(cx + x) >= UI_CUSTOM_W) continue;
            uint16_t *d = &fb[(cy + y) * UI_CUSTOM_W + cx + x], c = *d;
            if (face) {
                int pr = x * px + y * py, pp = x * py - y * px;
                if (was != (c << 4 | face)) { was = c << 4 | face; fc = blend565(c, t->muted, face * 3); }
                c = fc;
                if (pp < 0) pp = -pp;
                if (pr > rb / 7 && pr < rb - 77 && pp < hw) c = blend565(c, t->text, hw - pp > 256 ? 256 : hw - pp);
            }
            if (ring && a[k] <= 250) {
                const uint16_t rc = lo < hi && a[k] >= lo && a[k] <= hi ? arc : track;
                c = ring == 15 ? rc : blend565(c, rc, ring * 17);
            }
            *d = c;
        }
    }
}

UI_CUSTOM_COLD void fb_draw_icon14(uint16_t *fb, int x, int y, uint8_t icon_id, uint16_t c)
{
    if (icon_id > OSS_I_SPLIT) icon_id = OSS_I_DRIVE;
    FB_GATE(y, 14, mix_box(8u, x, y, icon_id, 0, c));
    const uint16_t *rows = icons14[icon_id];
    for (int r = 0; r < 14; r++) {
        uint16_t bits = rows[r];
        for (int col = 0; col < 14; col++) {
            if (bits & (0x2000u >> col))
                fb_px(fb, x + col, y + r, c);
        }
    }
}

UI_CUSTOM_LOOP UI_CUSTOM_FN void fb_scanlines(uint16_t *fb)
{
    FB_GATE(0, UI_CUSTOM_H, 9u);
    for (int y = 1; y < UI_CUSTOM_H; y += 2) {
        if (!ROW_ON(y)) continue;
        uint16_t *row = fb + y * UI_CUSTOM_W;
        for (int x = 0; x < UI_CUSTOM_W; x++) {
            uint16_t c = row[x];
            row[x] = (uint16_t)(c - ((c >> 3) & 0x18E3u));
        }
    }
}

/* Pure integer RGB565 dimming adapted for both Dark and Light themes */
UI_CUSTOM_FN void fb_dim_screen(uint16_t *fb, bool is_light)
{
    FB_GATE(0, UI_CUSTOM_H, 10u + is_light);
    const uint16_t slate = UI_RGB565(0x1E, 0x29, 0x3B);
    if (cur_style == UI_CSTYLE_GHIBLI) {
        for (int y = 0; y < UI_CUSTOM_H; y++) {
            if (!ROW_ON(y)) continue;
            uint16_t *row = fb + y * UI_CUSTOM_W;
            for (int x = 0; x < UI_CUSTOM_W; x++) {
                if (((x + y) & 1) == 0) row[x] = is_light ? slate : 0u;
            }
        }
        return;
    }
    const uint32_t s = ((uint32_t)slate | ((uint32_t)slate << 16)) & 0x07E0F81Fu;
    for (int i = 0; i < UI_CUSTOM_W * UI_CUSTOM_H; i++) {
        if (!(i % UI_CUSTOM_W) && !ROW_ON(i / UI_CUSTOM_W)) { i += UI_CUSTOM_W - 1; continue; }
        uint16_t c = fb[i];
        if (is_light) {
            uint32_t d = ((uint32_t)c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
            uint32_t r = ((d * 17u + s * 15u) >> 5) & 0x07E0F81Fu;
            fb[i] = (uint16_t)(r | (r >> 16));
        } else {
            fb[i] = (uint16_t)(((c >> 2) & 0x39E7u) + ((c >> 3) & 0x18E3u));
        }
    }
}

UI_CUSTOM_FN uint16_t dsp_load_color(uint8_t load, const ui_custom_theme_t *t)
{
    if (load >= 90u) return t->red;
    if (load >= 75u) return t->warn;
    return t->green;
}

static void fb_glass_backdrop(uint16_t *fb, const ui_custom_theme_t *t);
static void draw_overlays(uint16_t *fb, const struct oss_desc *st, const ui_custom_theme_t *t, int y);

UI_CUSTOM_COLD void ui_style_backdrop(uint16_t *fb, const ui_custom_theme_t *t)
{
    if (cur_style == UI_CSTYLE_GLASS)
        fb_glass_backdrop(fb, t);
    else
        fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);
}

UI_CUSTOM_FN void draw_top_bar_frame(uint16_t *fb, const ui_custom_theme_t *t)
{
    if (cur_style == UI_CSTYLE_SOFT) {
        fb_rbox_aa(fb, 6, 4, UI_CUSTOM_W - 12, 23, 10, t->surface);
        return;
    }
    if (cur_style == UI_CSTYLE_GLASS) {
        fb_glass_panel(fb, 6, 4, UI_CUSTOM_W - 12, 23, 11,
                       blend565(t->surface, t->text, 18), 140, true, false, t->accent);
        return;
    }
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 30, t->surface);
    fb_hline(fb, 0, 29, UI_CUSTOM_W, t->border);
    if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light)
        fb_hline(fb, 0, 30, UI_CUSTOM_W, UI_RGB565(0x0D, 0x0C, 0x14));
}

UI_CUSTOM_COLD void draw_bottom_hint(uint16_t *fb, const ui_custom_theme_t *t, const char *txt)
{
    const bool round = cur_style >= UI_CSTYLE_SOFT;
    const int x = round ? 6 : 0, w = UI_CUSTOM_W - 2 * x, by = 217, bh = round ? 19 : 23;
    if (fb_measure_aa(txt, &font_small) > UI_CUSTOM_W - 16) {   /* (a long help: two lines) */
        char l[72];
        int n = 0, cut = 0;
        for (; txt[n] && n < (int)sizeof(l) - 1; n++) {
            l[n] = txt[n]; l[n + 1] = '\0';
            if (fb_measure_aa(l, &font_small) > UI_CUSTOM_W - 20) break;
            if (txt[n] == ' ') cut = n;
        }
        l[cut] = '\0';
        fb_card_box(fb, x, 211, w, 29, round ? 9 : 0, t->surface, t->border, 1);
        fb_box_text(fb, 10, 212, UI_CUSTOM_W - 20, 14, l, t->muted, &font_small);
        fb_box_text(fb, 10, 225, UI_CUSTOM_W - 20, 14, txt + cut + 1, t->muted, &font_small);
        return;
    }
    if (cur_style == UI_CSTYLE_SOFT)
        fb_rbox_aa(fb, x, by, w, bh, 9, t->surface);
    else if (cur_style == UI_CSTYLE_GLASS)
        fb_glass_panel(fb, x, by, w, bh, 9, blend565(t->surface, t->text, 18), 130, true, false, t->accent);
    else {
        fb_fill_rect(fb, 0, by, UI_CUSTOM_W, bh, t->surface);
        fb_hline(fb, 0, by, UI_CUSTOM_W, t->border);
    }
    fb_box_text(fb, 8, by, UI_CUSTOM_W - 16, bh, txt, t->muted, &font_small);
}

/* "DSP 45%" in the middle of the top bar (x < 0), or up to xr when it fits right of x: returns its edge on that side */
UI_CUSTOM_FN int draw_dsp_text(uint16_t *fb, int x, int xr, uint8_t load, const ui_custom_theme_t *t)
{
    char buf[8];
    c_put(c_put_u(buf, load), "%");
    int dw = fb_measure_aa("DSP ", &font_small);
    int w = dw + fb_measure_aa(buf, &font_small);
    int dx = x < 0 ? (UI_CUSTOM_W - w) / 2 : xr - w;
    int dy = fb_aa_vcenter_y(0, 29, &font_small);
    if (dx < x) return xr;
    fb_draw_aa(fb, dx, dy, "DSP ", t->muted, &font_small);
    fb_draw_aa(fb, dx + dw, dy, buf, dsp_load_color(load, t), &font_small);
    return x < 0 ? dx + w : dx - 8;
}

/* ---- Screen 1: Performance Home (320x240) ------------------------------------------------------ */
/* The footswitches: which one and the mode (in Looper mode: the looper's state and its seconds), below what a press does
 * and its state; both in one size. While a loop plays, a line along their bottom shows where it is. */
static int card_r(void) { return cur_style == UI_CSTYLE_BRUTAL ? 0 : cur_style >= UI_CSTYLE_SOFT ? 12 : cur_style == UI_CSTYLE_GHIBLI ? 2 : 5; }
UI_CUSTOM_COLD static void draw_fs_cards(uint16_t *fb, const struct oss_desc *st, const ui_custom_theme_t *t,
                                         int x, int y, int W, int g, int h, bool big)
{
    const struct oss_font *const fonts[3] = {&font_title, &font_body, &font_small};
    static const char *const UI_CUSTOM_RO side[2] = {"Left", "Right"};
    const int w = (W - g) / 2;
    int f = big ? 0 : 1, sw[2];
    for (int i = 0; i < 2; i++) {
        const struct oss_foot *fs = &st->u.home.fs[i];
        sw[i] = fs->state[0] ? fb_measure_aa(fs->state, &font_small) + 7 : 0;
        while (f < 2 && fb_measure_aa(fs->label, fonts[f]) + sw[i] > w - 18) f++;
    }
    for (int i = 0; i < 2; i++, x += w + g) {
        const struct oss_foot *fs = &st->u.home.fs[i];
        const bool rec = st->u.home.fs_mode[i][0] == 'R';
        fb_card_box(fb, x, y, w, h, card_r(), t->surface, t->border, 1);
        const int dr = cur_style == UI_CSTYLE_BRUTAL ? 0 : 4;
        fb_rbox_aa(fb, x + 10, y + 7, 9, 9, dr, fs->led ? fs->led : t->dim);
        if (t->is_light) fb_draw_rrect(fb, x + 10, y + 7, 9, 9, dr, t->muted, 1);   /* (a white light, on white) */
        int ty = fb_aa_vcenter_y(y + 3, 17, &font_small), lw = fb_measure_aa(fs->label, fonts[f]);
        fb_draw_aa(fb, x + 25, ty, side[i], t->muted, &font_small);
        fb_draw_aa(fb, x + w - 9 - fb_measure_aa(st->u.home.fs_mode[i], &font_small), ty, st->u.home.fs_mode[i], rec ? t->red : t->muted, &font_small);
        ty = fb_aa_vcenter_y(y + 20, h - (big ? 23 : 24), fonts[f]);
        if (lw > w - 18 - sw[i]) lw = w - 18 - sw[i];
        fb_draw_aa_max(fb, x + 10, ty, fs->label, t->text, fonts[f], lw);
        if (sw[i]) fb_draw_aa(fb, x + 10 + lw + 7, ty + fonts[f]->base - font_small.base, fs->state, t->muted, &font_small);
        if (st->u.home.loop_pos) {
            int n = (int)st->u.home.loop_pos - i * 32, bw = w - 20;
            fb_fill_rect(fb, x + 10, y + h - 4, bw, 2, t->border);
            if (n > 0) fb_fill_rect(fb, x + 10, y + h - 4, bw * (n > 32 ? 32 : n) / 32, 2, t->accent);
        }
    }
}

UI_CUSTOM_COLD static void draw_dashed_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    for (int dx = 0; dx < w; dx += 4) {
        fb_fill_rect(fb, x + dx, y, 2, 1, c);
        fb_fill_rect(fb, x + dx, y + h - 1, 2, 1, c);
    }
    for (int dy = 0; dy < h; dy += 4) {
        fb_fill_rect(fb, x, y + dy, 1, 2, c);
        fb_fill_rect(fb, x + w - 1, y + dy, 1, 2, c);
    }
}

/* Home's strip: every block by its name, or, as soon as one of them doesn't fit, by its icon */
static bool strip_icons;
UI_CUSTOM_COLD static void strip_fit(const struct oss_desc *st, int w)
{
    strip_icons = false;
    for (int i = 0; i < st->u.home.nblocks; i++) strip_icons |= fb_measure_aa(st->u.home.blocks[i].id, &font_small) > w - 2;
}
/* a block's icon in the middle of x .. x + w, a copy's number after it */
UI_CUSTOM_COLD static void draw_block_icon(uint16_t *fb, int x, int y, int w, const struct oss_block *b, uint16_t c)
{
    char n[2] = {(char)('0' + b->num), '\0'};
    bool num = b->num && w >= 20;
    x += (w - (num ? 20 : 14)) / 2;
    fb_draw_icon14(fb, x, y, b->icon, c);
    if (num) fb_draw_text(fb, x + 15, y + 1, n, c, 1);
}

UI_CUSTOM_COLD static void draw_perf_chain_block(uint16_t *fb, int x, int y, int w, int h,
                                                  const struct oss_block *b, bool act,
                                                  const ui_custom_theme_t *t, uint16_t ink_on_acc,
                                                  uint16_t glass_tint, bool is_split)
{
    uint8_t st = cur_style;
    uint16_t lc = act ? t->text : st >= UI_CSTYLE_BRUTAL ? t->muted : t->dim;
    int ty = y, th = h;
    if (st == UI_CSTYLE_BRUTAL) {
        if (act) {
            fb_fill_rect(fb, x, y, w, h, b->color);
            lc = ink_on_acc;
        } else {
            fb_fill_rect(fb, x, y, w, h, t->bg);
            draw_dashed_rect(fb, x, y, w, h, t->dim);
        }
    } else if (st == UI_CSTYLE_SOFT) {
        int r = is_split ? (h >= 18 ? 7 : 5) : 10;
        if (act) fb_rbox_aa(fb, x, y, w, h, r, b->bg);
        else fb_rframe_aa(fb, x, y, w, h, r, 1, t->dim, t->surface);   /* (off: an outline, not nothing) */
        int led_y = is_split ? 2 : 4;
        if (act) {
            fb_rbox_aa(fb, x + w / 2 - 5, y + led_y, 10, 3, 1, b->color);
            ty = y + led_y + 3; th = h - (led_y + 3);
        }
    } else if (st == UI_CSTYLE_GLASS) {
        int r = is_split ? (h >= 18 ? 7 : 5) : 10;
        fb_glass_panel(fb, x, y, w, h, r, act ? b->color : glass_tint, act ? 200 : 60, true, false, t->dim);
        lc = act ? ink_on_acc : t->muted;
    } else if (st == UI_CSTYLE_GHIBLI) {
        if (act) {
            fb_card_box(fb, x, y, w, h, 2, b->color, t->bg, 1);
            fb_fill_rect(fb, x + w / 2 - 2, y + 2, 4, 2, t->text);
            lc = ink_on_acc; ty = y + 2; th = h - 2;
        } else {
            fb_card_box(fb, x, y, w, h, 2, t->surface, t->dim, 1);
            for (int dy = 2; dy < h - 2; dy++)
                for (int dx = 2; dx < w - 2; dx++)
                    if (((dx >> 1) + (dy >> 1)) & 1) fb_px(fb, x + dx, y + dy, t->surface2);
        }
    } else {
        /* AEON */
        fb_card_box(fb, x, y, w, h, 3, act ? b->bg : t->surface, act ? b->color : t->dim, 1);
    }
    if (strip_icons) draw_block_icon(fb, x, ty + (th - 14) / 2, w, b, lc);
    else fb_box_text(fb, x, ty, w, th, b->id, lc, &font_small);
}

static void draw_chain_wire_h(uint16_t *fb, int x, int y, int w, uint16_t c)
{
    if (w <= 0) return;
    uint8_t st = cur_style;
    if (st == UI_CSTYLE_GLASS) {
        FB_GATE(y, 1, mix_box(12u, x, y, w, 0, c));
        uint16_t *row = fb + y * UI_CUSTOM_W;
        for (int i = 0; i < w; i++)
            if (x + i >= 0 && x + i < UI_CUSTOM_W) row[x + i] = blend565(row[x + i], c, 176);
    } else if (st == UI_CSTYLE_SOFT) {
        fb_fill_rect(fb, x, y - 1, w, 3, c);
    } else {
        fb_hline(fb, x, y, w, c);
    }
}

static void draw_chain_wire_v(uint16_t *fb, int x, int y, int h, uint16_t c)
{
    if (h <= 0) return;
    uint8_t st = cur_style;
    if (st == UI_CSTYLE_GLASS) {
        FB_GATE(y, h, mix_box(13u, x, y, 0, h, c));
        for (int i = 0; i < h; i++)
            if (y + i >= 0 && y + i < UI_CUSTOM_H && ROW_ON(y + i)) {
                uint16_t *p = &fb[(y + i) * UI_CUSTOM_W + x];
                *p = blend565(*p, c, 176);
            }
    } else if (st == UI_CSTYLE_SOFT) {
        fb_fill_rect(fb, x - 1, y, 3, h, c);
    } else {
        fb_vline(fb, x, y, h, c);
    }
}

static void draw_split_row(uint16_t *fb, const struct oss_desc *st, const int *idxs, int cnt,
                           int x, int y_mid, int pw, int ph, int pg, uint16_t wc,
                           bool gate_split, const ui_custom_theme_t *t, uint16_t ink_on_acc, uint16_t glass_tint)
{
    for (int i = 0; i < cnt; i++) {
        const struct oss_block *b = &st->u.home.blocks[idxs[i]];
        bool act = gate_split ? ((b->flags & OSS_B_ON) && HAS(SPLIT_ON)) : (b->flags & OSS_B_ON);
        draw_perf_chain_block(fb, x, y_mid - ph / 2, pw, ph, b, act, t, ink_on_acc, glass_tint, true);
        if (i + 1 < cnt) draw_chain_wire_h(fb, x + pw, y_mid, pg, wc);
        x += pw + pg;
    }
}

UI_CUSTOM_COLD static void draw_perf_split_strip(uint16_t *fb, const struct oss_desc *st,
                                                            const ui_custom_theme_t *t, uint16_t ink_on_acc, int ym)
{
    int pre[OSS_MAX_BLOCKS], ra[OSS_MAX_BLOCKS], rb[OSS_MAX_BLOCKS], post[OSS_MAX_BLOCKS];
    int npre = 0, na = 0, nb = 0, npost = 0;
    for (int i = 0; i < st->u.home.nblocks && i < OSS_MAX_BLOCKS; i++) {
        const struct oss_block *b = &st->u.home.blocks[i];
        if (b->lane == 1u) ra[na++] = i;
        else if (b->lane == 2u) rb[nb++] = i;
        else if ((b->flags & OSS_B_POST)) post[npost++] = i;
        else pre[npre++] = i;
    }
    uint8_t sty = cur_style;
    uint16_t glass_tint = blend565(t->surface, t->text, 18);
    int npar = na > nb ? na : (nb > 0 ? nb : 1);
    int units = npre + npar + npost;
    int gaps = (npre > 1 ? npre - 1 : 0) + (npar > 1 ? npar - 1 : 0) + (npost > 1 ? npost - 1 : 0);
    int fork = 18 + (npre > 0 ? 4 : 0) + (npost > 0 ? 4 : 0);
    int max_w = sty >= UI_CSTYLE_BRUTAL ? 288 : 296;
    int pw = sty == UI_CSTYLE_SOFT || sty == UI_CSTYLE_GLASS ? 34 : 32;
    int ph = sty == UI_CSTYLE_GLASS ? 18 : 20;
    int pg = 5;
    int min_pw = 18;
    while (units * pw + gaps * pg + fork > max_w && pg > 2) pg--;
    while (units * pw + gaps * pg + fork > max_w && pw > min_pw) pw--;

    int total = units * pw + gaps * pg + fork;
    int x = 160 - total / 2;
    int dy = sty == UI_CSTYLE_GLASS ? 11 : 12;
    const uint16_t lc = t->muted, rc = HAS(SPLIT_ON) ? t->muted : t->dim;
    strip_fit(st, pw);

    if (npre > 0) {
        draw_split_row(fb, st, pre, npre, x, ym, pw, ph, pg, lc, false, t, ink_on_acc, glass_tint);
        x += npre * pw + (npre - 1) * pg;
        draw_chain_wire_h(fb, x, ym, 4, lc);
        x += 4;
    }

    int xs = x, xr = xs + 9, xe = xr + npar * pw + (npar - 1) * pg, xm = xe + 9;
    draw_chain_wire_v(fb, xs, ym - dy, dy * 2 + 1, rc);
    draw_chain_wire_h(fb, xs, ym - dy, xr - xs, rc);
    draw_chain_wire_h(fb, xs, ym + dy, xr - xs, rc);
    draw_chain_wire_v(fb, xm, ym - dy, dy * 2 + 1, rc);

    int *lanes[2] = {ra, rb};
    int lcnt[2] = {na, nb};
    int ly[2] = {ym - dy, ym + dy};
    for (int l = 0; l < 2; l++) {
        if (lcnt[l] == 0) draw_chain_wire_h(fb, xr, ly[l], xe - xr, rc);
        else {
            draw_split_row(fb, st, lanes[l], lcnt[l], xr, ly[l], pw, ph, pg, rc, true, t, ink_on_acc, glass_tint);
            int end_x = xr + lcnt[l] * pw + (lcnt[l] - 1) * pg;
            if (end_x < xe) draw_chain_wire_h(fb, end_x, ly[l], xe - end_x, rc);
        }
        draw_chain_wire_h(fb, xe, ly[l], xm - xe, rc);
    }

    if (npost > 0) {
        draw_chain_wire_h(fb, xm, ym, 4, lc);
        draw_split_row(fb, st, post, npost, xm + 4, ym, pw, ph, pg, lc, false, t, ink_on_acc, glass_tint);
    }
}

__attribute__((noinline)) void fb_rbox_aa(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    FB_GATE(y, h, mix(mix_box(14u, x, y, w, h, c), (uint32_t)r));
    int fr = (c >> 11) & 31, fgc = (c >> 5) & 63, fb_c = c & 31;
    int R = 8 * r, R2 = R * R;
    for (int i = 0; i < h; i++) {
        int Y = y + i;
        if (Y < 0 || Y >= UI_CUSTOM_H || !ROW_ON(Y)) continue;
        int cy = (i < r) ? i : (i >= h - r ? h - 1 - i : -1);
        int k = 0;
        if (cy >= 0) {
            for (; k < r; k++) {
                int cv = 0;
                for (int sy = 0; sy < 4; sy++) {
                    int dy = R - (8 * cy + 2 * sy + 1);
                    int dy2 = dy * dy;
                    for (int sx = 0; sx < 4; sx++) {
                        int dx = R - (8 * k + 2 * sx + 1);
                        cv += (dx * dx + dy2 <= R2);
                    }
                }
                if (cv == 16) break;
                if (cv > 0) {
                    int lx = x + k, rx = x + w - 1 - k;
                    if (lx >= 0 && lx < UI_CUSTOM_W) {
                        uint16_t *p = &fb[Y * UI_CUSTOM_W + lx];
                        int br = (*p >> 11) & 31, bg = (*p >> 5) & 63, bb = *p & 31;
                        *p = (uint16_t)(((br + (fr - br) * cv / 16) << 11) |
                                        ((bg + (fgc - bg) * cv / 16) << 5) |
                                        (bb + (fb_c - bb) * cv / 16));
                    }
                    if (rx != lx && rx >= 0 && rx < UI_CUSTOM_W) {
                        uint16_t *p = &fb[Y * UI_CUSTOM_W + rx];
                        int br = (*p >> 11) & 31, bg = (*p >> 5) & 63, bb = *p & 31;
                        *p = (uint16_t)(((br + (fr - br) * cv / 16) << 11) |
                                        ((bg + (fgc - bg) * cv / 16) << 5) |
                                        (bb + (fb_c - bb) * cv / 16));
                    }
                }
            }
        }
        fb_hline(fb, x + k, Y, w - 2 * k, c);
    }
}

__attribute__((noinline)) void fb_rframe_aa(uint16_t *fb, int x, int y, int w, int h, int r, int t, uint16_t edge, uint16_t fill)
{
    fb_rbox_aa(fb, x, y, w, h, r, edge);
    fb_rbox_aa(fb, x + t, y + t, w - 2 * t, h - 2 * t, (r > t ? r - t : 0), fill);
}

UI_CUSTOM_COLD static void draw_perf_gear_btn(uint16_t *fb, int gx, int gy, bool gfoc, const ui_custom_theme_t *t)
{
    static const uint16_t ic14_g[14] = {
        0x0180, 0x0180, 0x13C8, 0x1FF8, 0x0E70, 0x0C30, 0x381C,
        0x381C, 0x0C30, 0x0E70, 0x1FF8, 0x13C8, 0x0180, 0x0180
    };
    int r = (cur_style == UI_CSTYLE_BRUTAL) ? 0
          : (cur_style == UI_CSTYLE_GHIBLI) ? 2
          : (cur_style == UI_CSTYLE_SOFT || cur_style == UI_CSTYLE_GLASS) ? 6 : 4;
    uint16_t gc = gfoc ? t->accent : t->muted;
    fb_card_box(fb, gx, gy, 20, 20, r, t->surface, gfoc ? t->accent : t->border, 1);
    for (int row = 0; row < 14; row++)
        for (int col = 0; col < 14; col++)
            if (ic14_g[row] & (1u << (13 - col))) fb_px(fb, gx + 3 + col, gy + 3 + row, gc);
    if (gfoc)
        fb_draw_rrect(fb, gx - 2, gy - 2, 24, 24, r ? r + 1 : 0, t->accent, 2);
}

static void draw_bat_bolt(uint16_t *fb, int cx, int cy, bool filled, const ui_custom_theme_t *t)
{
    uint16_t c = filled ? (t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg) : t->warn;
    fb_fill_rect(fb, cx, cy - 3, 2, 1, c);
    fb_fill_rect(fb, cx - 1, cy - 2, 2, 2, c);
    fb_fill_rect(fb, cx - 2, cy, 5, 1, c);
    fb_fill_rect(fb, cx, cy + 1, 2, 2, c);
    fb_fill_rect(fb, cx - 1, cy + 3, 2, 1, c);
}

/* What sounds without the guitar: the drums, the loop (red: recording, second colour: armed or overdubbing). From x to
 * the right, as far as x1. */
UI_CUSTOM_COLD static void draw_playing(uint16_t *fb, int x, int y, int x1, const struct oss_desc *st,
                                        const ui_custom_theme_t *t)
{
    uint8_t ls = st->u.home.loop;
    for (int k = 0; k < 2; k++) {
        if (!(k ? ls != 0u : HAS(DRUMS)) || x + 12 > x1) continue;
        uint16_t c = !k ? t->accent : ls == 1u ? t->red : ls == 2u ? t->green : t->warn;
        for (int r = 0; r < 12; r++)
            for (int i = 0; i < 12; i++)
                if (ic12_play[k][r] & (0x800u >> i)) fb_px(fb, x + i, y + r, c);
        x += 16;
    }
}

/* The top bar's right end: the battery, then (when they fit right of xl) what is connected and the expression pedal.
 * Each returns where the room left of it ends. */
UI_CUSTOM_COLD int draw_battery(uint16_t *fb, const struct oss_head *s, const ui_custom_theme_t *t)
{
    char buf[16];
    int xr = cur_style >= UI_CSTYLE_SOFT ? 304 : 314, ty = fb_aa_vcenter_y(0, 29, &font_small);
    int8_t pct = s->bat_pct;
    uint16_t bc = (s->flags & OSS_F_CHARGING) ? t->warn
                : (pct >= 0 && pct <= 15) ? t->red
                : pct < 0 ? t->muted : t->green;
    if (s->bat_show >= 2u && pct >= 0) {
        c_put(c_put_u(buf, (uint32_t)pct), "%");
        int tw = fb_measure_aa(buf, &font_small);
        xr -= tw;
        fb_draw_aa(fb, xr, ty, buf, bc, &font_small);
        xr -= 5;
    }
    if (s->bat_show != 2u || pct < 0) {
        bool in = s->bat_show == 0 && pct >= 0;            /* (the % in the icon) */
        int bw = in ? 27 : 22, bx = xr - bw - 2, by = 8, fw = 0;
        if (cur_style >= UI_CSTYLE_SOFT) fb_rframe_aa(fb, bx, by, bw, 13, 2, 1, bc, t->surface);
        else fb_draw_rrect(fb, bx, by, bw, 13, cur_style == UI_CSTYLE_BRUTAL ? 0 : 2, bc, 1);
        fb_fill_rect(fb, bx + bw, by + 4, 2, 5, bc);
        if (pct >= 0) {
            fw = ((bw - 4) * (pct > 100 ? 100 : pct) + 50) / 100;
            if (pct > 0 && fw < 2) fw = 2;
            if (fw > 0) fb_fill_rect(fb, bx + 2, by + 2, fw, 9, bc);
        }
        if (in) {
            c_put_u(buf, (uint32_t)pct);
            int x = bx + bw / 2 - (c_strlen(buf) * 6 - 1) / 2;
            for (const char *p = buf; *p; p++, x += 6) {   /* (part of the icon: pixel digits in both fonts) */
                uint8_t col[5];
                px5x7(*p, col);
                for (int k = 0; k < 35; k++)
                    if (col[k / 7] >> (k % 7) & 1)
                        fb_px(fb, x + k / 7, by + 3 + k % 7, x + k / 7 < bx + 2 + fw ? t->bg : t->text);
            }
            if ((s->flags & OSS_F_CHARGING)) { draw_bat_bolt(fb, bx - 5, by + 6, false, t); bx -= 5; }
        } else if ((s->flags & OSS_F_CHARGING)) draw_bat_bolt(fb, bx + 11, by + 6, fw >= 9, t);
        xr = bx;
    }
    return xr - 8;
}
UI_CUSTOM_COLD int draw_connected(uint16_t *fb, const struct oss_head *s, const ui_custom_theme_t *t, int xl, int xr)
{
    for (int k = 0; k < 2; k++) {
        if (!(s->flags & (k ? OSS_F_BT : OSS_F_USB)) || xr - 10 < xl) continue;
        const uint16_t *ic = k ? ic12_bt : ic12_usb;
        xr -= 10;
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 10; c++)
                if (ic[r] & (1u << (9 - c))) fb_px(fb, xr + c, 8 + k + r, t->accent);
        xr -= 5;
    }
    if (s->exp[0]) {
        int w = fb_measure_aa(s->exp, &font_small);
        if (xr - w >= xl) {
            fb_draw_aa(fb, xr - w, fb_aa_vcenter_y(0, 29, &font_small), s->exp, t->accent, &font_small);
            xr -= w + 8;
        }
    }
    return xr;
}

uint16_t blend565(uint16_t dst, uint16_t src, int alpha256) { return mix565(dst, src, alpha256); }

/* Smooth dithered ambient luminous backdrop so frosted glass has depth with zero RGB565 banding */
UI_CUSTOM_COLD static void glass_backdrop_make(uint16_t *fb, const ui_custom_theme_t *t)
{
    uint16_t orb1 = t->accent;
    uint16_t orb2 = t->is_mono ? t->surface2
                  : mix565(t->accent, UI_RGB565(0x5E, 0x5C, 0xE6), 176); /* Apple indigo */
    uint16_t orb3 = t->is_mono ? t->muted
                  : mix565(t->accent, t->is_light ? UI_RGB565(0xE0, 0xE7, 0xFF) : UI_RGB565(0x9E, 0x7A, 0xFF), 130);
    static const int8_t bayer[4] = {-3, 3, 1, -1};
    int k1 = t->is_light ? 44 : 46;
    int k2 = t->is_light ? 40 : 44;
    int k3 = t->is_light ? 18 : 16;
    for (int y = 0; y < UI_CUSTOM_H; y++) {
        int dy1 = y - 42, dy2 = y - 186, dy3 = y - 110;
        int y1 = dy1 * dy1, y2 = dy2 * dy2, y3 = dy3 * dy3;
        uint16_t *row = fb + y * UI_CUSTOM_W;
        for (int x = 0; x < UI_CUSTOM_W; x++) {
            int dth = bayer[((y & 1) << 1) | (x & 1)];
            uint16_t c = t->bg;
            int dx1 = x - 58, d1 = dx1 * dx1 + y1;
            if (d1 < 28000) {
                int a = ((28000 - d1) * k1) / 28000 + dth;
                if (a > 0) c = mix565(c, orb1, a > 255 ? 255 : a);
            }
            int dx2 = x - 266, d2 = dx2 * dx2 + y2;
            if (d2 < 30000) {
                int a = ((30000 - d2) * k2) / 30000 + dth;
                if (a > 0) c = mix565(c, orb2, a > 255 ? 255 : a);
            }
            int dx3 = x - 168, d3 = dx3 * dx3 + y3;
            if (d3 < 18000) {
                int a = ((18000 - d3) * k3) / 18000 + dth;
                if (a > 0) c = mix565(c, orb3, a > 255 ? 255 : a);
            }
            row[x] = c;
        }
    }
}

/* It depends on the colours only and takes long to compute: kept, and copied from then on */
static uint16_t glass_bg[UI_CUSTOM_W * UI_CUSTOM_H] UI_CUSTOM_SDRAM;
UI_CUSTOM_FAST static void fb_glass_backdrop(uint16_t *fb, const ui_custom_theme_t *t)
{
    static uint32_t made;
    uint32_t key = mix_xy(mix_box(15u, t->bg, t->accent, t->surface2, t->muted, t->is_mono), t->is_light, 0) | 1u;
    FB_GATE(0, UI_CUSTOM_H, key);
    if (made != key) { made = key; glass_backdrop_make(glass_bg, t); }
    for (int y = 0; y < UI_CUSTOM_H; y++) {
        if (!ROW_ON(y)) continue;
        px2_t *d = (px2_t *)(void *)(fb + y * UI_CUSTOM_W);
        const px2_t *q = (const px2_t *)(const void *)(glass_bg + y * UI_CUSTOM_W);
        for (int n = UI_CUSTOM_W / 8; n; n--, d += 4, q += 4) { d[0] = q[0]; d[1] = q[1]; d[2] = q[2]; d[3] = q[3]; }
    }
}

/* one pixel of a panel: the tint, then the reflections of its row */
__attribute__((noinline)) static uint16_t glass_px(uint16_t c, uint16_t tint, int alpha, int sheen, int bounce, int rim)
{
    const uint16_t white = UI_RGB565(0xFF, 0xFF, 0xFF);
    c = mix565(c, tint, alpha);
    if (sheen) c = mix565(c, white, sheen);
    if (bounce) c = mix565(c, white, bounce);
    return rim ? mix565(c, white, rim) : c;
}

/* Frosted translucent Liquid Glass capsule: 4x4 AA corners, floating drop shadow, specular sheen & optical rim */
UI_CUSTOM_LOOP
__attribute__((noinline)) void fb_glass_panel(uint16_t *fb, int x, int y, int w, int h, int r,
                                                   uint16_t tint, int alpha, bool bright_rim, bool focus_ring, uint16_t acc)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    uint16_t white = UI_RGB565(0xFF, 0xFF, 0xFF);
    uint16_t black = UI_RGB565(0x00, 0x00, 0x00);
    FB_GATE(y, h + 1, mix(mix_xy(mix(mix_box(16u, x, y, w, h, tint), (uint32_t)r), alpha, bright_rim | focus_ring << 1), acc));
    int R = 8 * r, R2 = R * R;
    bool lens = focus_ring || alpha >= 190;                /* reflections only on what is selected or active */
    uint16_t lr[32], lb[32], lg[64];                       /* glass_px over every value of a channel, for a whole row */
    const uint16_t *LR = lr, *LG = lg, *LB = lb;
    __asm volatile("" : "+r"(LR), "+r"(LG), "+r"(LB));     /* (three pointers kept, not worked out for every pixel) */
    int made = -1;

    /* Subtle floating contact shadow below capsule */
    if (h >= 20 && y + h < UI_CUSTOM_H && ROW_ON(y + h)) {
        int sy = y + h;
        int sx0 = x + r, sx1 = x + w - r;
        if (sx0 < 0) sx0 = 0;
        if (sx1 > UI_CUSTOM_W) sx1 = UI_CUSTOM_W;
        for (int px = sx0; px < sx1; px++)
            fb[sy * UI_CUSTOM_W + px] = mix565(fb[sy * UI_CUSTOM_W + px], black, 64);
    }

    for (int i = 0; i < h; i++) {
        int Y = y + i;
        if (Y < 0 || Y >= UI_CUSTOM_H || !ROW_ON(Y)) continue;
        int cy = (i < r) ? i : (i >= h - r ? h - 1 - i : -1);
        int edge_k = 0;
        if (cy >= 0) {
            for (int k = 0; k < r; k++) {
                int cv = 0;
                for (int sy = 0; sy < 4; sy++) {
                    int dy = R - (8 * cy + 2 * sy + 1);
                    int dy2 = dy * dy;
                    for (int sx = 0; sx < 4; sx++) {
                        int dx = R - (8 * k + 2 * sx + 1);
                        cv += (dx * dx + dy2 <= R2);
                    }
                }
                if (cv == 16) { edge_k = k; break; }
                edge_k = k + 1;
                if (cv > 0) {
                    int la = (alpha * cv) / 16;
                    int lx = x + k, rx = x + w - 1 - k;
                    if (lx >= 0 && lx < UI_CUSTOM_W) {
                        uint16_t p = mix565(fb[Y * UI_CUSTOM_W + lx], tint, la);
                        if (focus_ring) p = mix565(fb[Y * UI_CUSTOM_W + lx], acc, 255 * cv / 16);
                        else if (bright_rim) p = mix565(p, white, (i < h / 2 ? 72 : 26) * cv / 16);
                        fb[Y * UI_CUSTOM_W + lx] = p;
                    }
                    if (rx != lx && rx >= 0 && rx < UI_CUSTOM_W) {
                        uint16_t p = mix565(fb[Y * UI_CUSTOM_W + rx], tint, la);
                        if (focus_ring) p = mix565(fb[Y * UI_CUSTOM_W + rx], acc, 255 * cv / 16);
                        else if (bright_rim) p = mix565(p, white, (i < h / 2 ? 72 : 26) * cv / 16);
                        fb[Y * UI_CUSTOM_W + rx] = p;
                    }
                }
            }
        }
        /* Layered vertical optical sheen (crisp specular band near top, subtle bounce near bottom) */
        int sheen = !lens ? 0 : (i == 1) ? 58 : (i == 2 ? 34 : (i < h / 3 ? 18 : 0));
        int bot_bounce = lens && (i == h - 2) ? 26 : 0;
        int x0 = x + edge_k, x1 = x + w - edge_k;
        if (x0 < 0) x0 = 0;
        if (x1 > UI_CUSTOM_W) x1 = UI_CUSTOM_W;
        uint16_t *row = fb + Y * UI_CUSTOM_W;
        /* m0..m1: between the rims and corners every pixel of a row is made the same way */
        int side = cy >= 0 ? r : 0, m0 = x + side > x0 + 1 ? x + side : x0 + 1, m1 = x + w - side < x1 - 1 ? x + w - side : x1 - 1;
        bool ring = focus_ring && (i <= 1 || i >= h - 2);
        int rim = !bright_rim ? 0 : i == 0 ? (lens ? 140 : 72) : i == h - 1 ? 26 : 0;
        int look = sheen | bot_bounce << 8 | rim << 16;
        for (int px = x0; px < x1; px++) {
            bool mid = px >= m0 && px < m1;
            if (mid && ring) { for (; px < m1; px++) row[px] = acc; px--; continue; }
            if (mid && (!look || m1 - px >= 64)) {         /* (a short row: not worth the tables) */
                if (made != look) {
                    made = look;
                    for (int k = 0; k < 64; k++) {
                        uint16_t v = glass_px((uint16_t)(k << 11 | k << 5 | (k & 31)), tint, alpha, sheen, bot_bounce, rim);
                        lr[k & 31] = v & 0xF800u; lg[k] = v & 0x07E0u; lb[k & 31] = v & 31u;
                    }
                    __asm volatile("" ::: "memory");
                }
                for (uint16_t *q = row + px, *e = row + m1; q < e; q++) {
                    uint32_t c = *q;
                    *q = (uint16_t)(LR[c >> 11] | LG[(c >> 5) & 63] | LB[c & 31]);
                }
                px = m1 - 1;
                continue;
            }
            int k = px - x < x + w - 1 - px ? px - x : x + w - 1 - px, light = rim;
            bool on_side = !mid && (px == x0 || px == x1 - 1) && cy < 0;
            if (!mid && cy >= 0 && i > 0 && i < h - 1) {   /* (the rim goes round the corner) */
                int dx = R - 8 * k - 4, dy = R - 8 * cy - 4, in = R - (focus_ring ? 14 : 8);
                on_side = k < r && in > 0 && dx * dx + dy * dy >= in * in;
            }
            if (!rim && on_side && bright_rim) light = 40;
            row[px] = ring || (focus_ring && on_side) ? acc : glass_px(row[px], tint, alpha, sheen, bot_bounce, light);
        }
    }
}

/* ---- BRUTAL, SOFT and GLASS: one Performance Home, three skins (fb_card_box, draw_perf_chain_block) ---- */
uint16_t ink_on(const ui_custom_theme_t *t)         /* text on the accent */
{
    return (t->is_light && t->is_mono) ? t->surface : t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
}

/* What follows a name: the edited mark ("*", or a word), the preset's volume. Its width (fb: drawn, from x on the
 * baseline of the name's font f at y). less: 1 without the volume, 2 also "*" for "Edited" (no room). */
UI_CUSTOM_COLD static int name_tail(uint16_t *fb, int x, int y, const struct oss_desc *st, const struct oss_font *f,
                                    int less, const ui_custom_theme_t *t)
{
    const int x0 = x, sy = y + f->base - font_small.base;
    for (int k = 0; k < (less ? 1 : 2); k++) {
        const char *s = k ? st->u.home.vol : st->u.home.mark;
        if (!s || !*s) continue;
        if (less > 1 && *s == 'E') s = "*";
        const bool star = *s == '*';
        const struct oss_font *sf = star ? f : &font_small;
        x += star ? 3 : 8;
        if (fb) fb_draw_aa(fb, x, star ? y : sy, s, k ? t->muted : t->accent, sf);
        x += fb_measure_aa(s, sf);
    }
    return x - x0;
}

/* The preset's name as large as it fits (from size: 0 huge, 1 big, 2 title, 3 body), on one line or, with room, on two,
 * with what follows it; cut short in the body font when nothing fits. */
UI_CUSTOM_COLD static void draw_name_fit(uint16_t *fb, int x, int y, int w, int h, const struct oss_desc *st,
                                         int size, const ui_custom_theme_t *t)
{
    const struct oss_font *const fonts[4] = {&font_huge, &font_big, &font_title, &font_body};
    const char *s = st->u.home.name;
    char head[24];
    int cut = 0, tail = 0, less = 0;
    const struct oss_font *f = 0;
    for (int i = size; i < 4 && !cut; i++) {
        f = fonts[i];
        tail = name_tail(0, 0, 0, st, f, 0, t);
        if (fb_measure_aa(s, f) + tail <= w) break;
        if (f->height * 8 / 5 > h) continue;
        int best = w + 1;
        for (int k = 0; s[k] && k < (int)sizeof(head) - 1; k++) {
            if (s[k] == ' ' && k) {
                head[k] = '\0';
                int a = fb_measure_aa(head, f), b = fb_measure_aa(s + k + 1, f) + tail;
                if (b > a) a = b;
                if (a < best) { best = a; cut = k; }
            }
            head[k] = s[k];
        }
    }
    while (!cut && less < 2 && fb_measure_aa(s, f) + tail > w) tail = name_tail(0, 0, 0, st, f, ++less, t);
    int pitch = f->height * 27 / 32, ty = fb_aa_vcenter_y(y, cut ? h - pitch : h, f);
    if (cut) {
        c_put(head, s);
        head[cut] = '\0';
        fb_draw_aa(fb, x, ty, head, t->text, f);
        ty += pitch;
        s += cut + 1;
    }
    int lw = fb_measure_aa(s, f);
    if (lw > w - tail) lw = w - tail;
    fb_draw_aa_max(fb, x, ty, s, t->text, f, w - tail);
    name_tail(fb, x + lw, ty, st, f, less, t);
}

/* a scene with a name of its own ("Scene 2" is none) */
static bool scene_named(const char *s) { return s[0] != 'S' || s[1] != 'c' || s[5] != ' ' || s[7]; }

/* The menu button, the first thing top left on every screen; Back after it, where there is one */
UI_CUSTOM_COLD void ui_menu_btn(uint16_t *fb, int x, bool foc, const ui_custom_theme_t *t)
{
    int r = cur_style == UI_CSTYLE_BRUTAL ? 0 : cur_style == UI_CSTYLE_GHIBLI ? 2 : cur_style == UI_CSTYLE_AEON ? 3 : 6;
    fb_card_box(fb, x, 5, 24, 19, r, foc ? t->accent : t->surface2, foc ? t->accent : t->border, 1);
    for (int i = 0; i < 3; i++) fb_fill_rect(fb, x + 6, 9 + i * 4, 12, 2, foc ? ink_on(t) : t->text);
}
UI_CUSTOM_COLD void ui_back_btn(uint16_t *fb, int x, bool foc, const ui_custom_theme_t *t)
{
    fb_card_box(fb, x, 5, 26, 19, cur_style == UI_CSTYLE_GHIBLI ? 2 : 3, foc ? t->accent : t->surface2, foc ? t->accent : t->border, 1);
    fb_draw_aa_centered(fb, x + 13, fb_aa_vcenter_y(5, 19, &font_small), "<<", foc ? ink_on(t) : t->accent, &font_small);
}

/* The knob's stops on Performance Home, in order (LAYOUT). DRAW is told an index into them */
UI_CUSTOM_COLD static int home_stops(const struct oss_desc *st, struct oss_layout *l)
{
    int n = 0;
#define STOP(t, p) do { l->stop[n].turn = OSS_A_##t; l->stop[n].press = OSS_A_##p; n++; } while (0)
    if (IS(MENU_ICON)) STOP(NEXT_STOP, MENU);
    STOP(NEXT_STOP, PRESETS);
    if (HAS(SCENES)) STOP(SCENE, TURN);
    if (HAS(PRESET_PAGE) && !HAS(LIVE)) STOP(NEXT_STOP, PRESET_PAGE);
    STOP(NEXT_STOP, CHAIN);
#undef STOP
    return n;
}
/* what the knob is on: 0 nothing, 1 the preset, 2 the scenes (3 choosing one), 4 the gear, 5 the menu, 6 the chain */
UI_CUSTOM_COLD static int perf_focus(const struct oss_desc *st)
{
    struct oss_layout l;
    if (st->u.home.stop >= home_stops(st, &l)) return 0;
    switch (l.stop[st->u.home.stop].press) {
    case OSS_A_MENU:        return 5;
    case OSS_A_PRESETS:     return 1;
    case OSS_A_TURN:        return HAS(STOP_ON) ? 3 : 2;
    case OSS_A_PRESET_PAGE: return 4;
    default:                return 6;
    }
}

UI_CUSTOM_COLD static void render_polished_perf_home(uint16_t *fb, const struct oss_desc *st,
                                                     const ui_custom_theme_t *t)
{
    char buf[24];
    const bool brutal = cur_style == UI_CSTYLE_BRUTAL;
    const uint16_t ink = ink_on(t);
    /* the bands, from the bottom up: footswitches (unless off), chain, scenes; the preset takes the rest */
    const int m = brutal ? 0 : 8, W = UI_CUSTOM_W - 2 * m, R = brutal ? 0 : 12, g = brutal ? -1 : 6;
    const int fh = brutal ? 44 : 40, end = brutal ? UI_CUSTOM_H : 234, fy = end - fh;
    const int ch = HAS(SPLIT) ? 50 : 42, cy = (HAS(BAR) ? fy - g : end) - ch;
    const int sh = 28, sy = cy - g - sh;
    const int hy = brutal ? 29 : 33, hh = (HAS(SCENES) ? sy : cy) - g - hy;
    const int foc = perf_focus(st);
    const int gw = HAS(PRESET_PAGE) ? 32 : 0;           /* the gear: right of the scenes, else of the name */

    ui_style_backdrop(fb, t);
    draw_top_bar_frame(fb, t);
    int lx = m + 6;
    if (IS(MENU_ICON)) { ui_menu_btn(fb, lx - 2, foc == 5, t); lx += 28; }
    c_put(c_put_u(buf, st->h.bpm), " BPM");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 30, &font_small), buf, t->muted, &font_small);
    draw_playing(fb, lx + fb_measure_aa(buf, &font_small) + 7, 9, IS(SHOW_DSP) ? 132 : 200, st, t);
    int xl = IS(SHOW_DSP) ? draw_dsp_text(fb, -1, 0, st->h.dsp_load, t) + 8 : 130;
    draw_connected(fb, &st->h, t, xl, draw_battery(fb, &st->h, t));

    /* the preset: its number, its name as large as it fits, the edited mark, its volume */
    fb_card_box(fb, m, hy, W, hh, R, t->surface, foc == 1 ? t->accent : t->border, foc == 1 ? 2 : 1);
    {
        const bool wait = HAS(PENDING);
        const int bw = 58, bx = m + 9, nh = hh - 18 > 56 ? 56 : hh - 18, by = hy + (hh - nh) / 2;
        if (st->u.home.preset) c_put_pad2(buf, st->u.home.preset);
        else c_put(buf, "--");
        bool solid = wait || brutal;
        fb_card_box(fb, bx, by, bw, nh, brutal ? 0 : 10, wait ? t->warn : brutal ? t->accent : t->surface2,
                    wait ? t->warn : solid ? t->accent : t->border, 1);
        const struct oss_font *nf = nh >= 38 && fb_measure_aa(buf, &font_big) <= bw - 6 ? &font_big : &font_title;
        fb_draw_aa_max(fb, bx + (bw - fb_measure_aa(buf, nf)) / 2, fb_aa_vcenter_y(by, nh, nf), buf,
                       solid ? ink : t->accent, nf, 0);
        int nx = bx + bw + 11;
        draw_name_fit(fb, nx, hy + 3, m + W - 8 - nx - (HAS(SCENES) ? 0 : gw), hh - 6, st, st->u.home.name_size, t);
    }

    if (HAS(SCENES)) {
        const bool sfoc = foc == 2 || foc == 3;
        const int sw = W - gw, cw = (sw - (brutal ? 0 : 6)) / 4, in = brutal ? 0 : 3;
        fb_card_box(fb, m, sy, sw, sh, R, t->surface, sfoc ? t->accent : t->border, sfoc ? 2 : 1);
        for (int i = 0; i < 4; i++) {
            int x = m + in + i * cw;
            bool act = st->u.home.scene == i;
            if (act)
                fb_card_box(fb, x + 1, sy + 3, cw - 2, sh - 6, brutal ? 0 : 9, t->accent, foc == 3 ? t->text : t->accent, foc == 3 ? 2 : 1);
            fb_box_text(fb, x + 3, sy, cw - 6, sh, st->u.home.scenes[i], act ? ink : t->muted, &font_small);
        }
    }

    if (gw) draw_perf_gear_btn(fb, UI_CUSTOM_W - 28, HAS(SCENES) ? sy + 4 : hy + hh - 26, foc == 4, t);

    fb_card_box(fb, m, cy, W, ch, R, t->surface, foc == 6 ? t->accent : t->border, foc == 6 ? 2 : 1);
    if (!st->u.home.nblocks && !HAS(SPLIT))
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(cy, ch, &font_small), "Empty Chain", t->muted, &font_small);
    else if (HAS(SPLIT))
        draw_perf_split_strip(fb, st, t, ink, cy + ch / 2);
    else {
        int n = st->u.home.nblocks, pw = 42, pg = 6, ph = 28;
        while (n * pw + (n - 1) * pg > W - 8 && pg > 2) pg--;
        while (n * pw + (n - 1) * pg > W - 8 && pw > 20) pw--;
        strip_fit(st, pw);
        int x = (UI_CUSTOM_W - (n * pw + (n - 1) * pg)) / 2, py = cy + (ch - ph) / 2;
        for (int i = 0; i < n; i++, x += pw + pg) {
            draw_perf_chain_block(fb, x, py, pw, ph, &st->u.home.blocks[i], (st->u.home.blocks[i].flags & OSS_B_ON), t, ink, t->surface2, false);
            if (i + 1 < n) draw_chain_wire_h(fb, x + pw, cy + ch / 2, pg, t->muted);
        }
    }

    if (HAS(BAR)) draw_fs_cards(fb, st, t, m, fy, W, g, fh, false);
    draw_overlays(fb, st, t, 199);
}

/* The Live view: what a stage needs, read from standing up: the preset's name, the scene, the footswitches' jobs */
static void render_live_view(uint16_t *fb, const struct oss_desc *st, const ui_custom_theme_t *t)
{
    char buf[24];
    const bool brutal = cur_style == UI_CSTYLE_BRUTAL;
    const int R = card_r(), fy = 184, fh = 50, sy = 128, sh = 50;
    const int foc = perf_focus(st);
    ui_style_backdrop(fb, t);
    draw_top_bar_frame(fb, t);
    if (IS(MENU_ICON)) ui_menu_btn(fb, 12, foc == 5, t);
    if (st->u.home.preset) c_put_pad2(buf, st->u.home.preset);
    else c_put(buf, "--");
    int lx = 44, ty = fb_aa_vcenter_y(0, 30, &font_body);
    fb_draw_aa(fb, lx, ty, buf, HAS(PENDING) ? t->warn : t->accent, &font_body);
    lx += fb_measure_aa(buf, &font_body) + 10;
    c_put(c_put_u(buf, st->h.bpm), " BPM");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 30, &font_small), buf, t->muted, &font_small);
    lx += fb_measure_aa(buf, &font_small) + 8;
    draw_playing(fb, lx, 9, 200, st, t);
    lx += (HAS(DRUMS) + (st->u.home.loop != 0u)) * 16;
    int xr = draw_battery(fb, &st->h, t);
    if (IS(SHOW_DSP)) xr = draw_dsp_text(fb, lx, xr, st->h.dsp_load, t);
    draw_connected(fb, &st->h, t, lx, xr);

    const int nh = (HAS(SCENES) ? sy : HAS(BAR) ? fy : 234) - 6 - 32;
    const int cw = 52, cx = UI_CUSTOM_W - 6 - cw, sw = cx - 12;   /* the chain's button: right of the scene, else of the name */
    const int nw0 = UI_CUSTOM_W - 12 - (HAS(SCENES) ? 0 : cw + 6), cy = HAS(SCENES) ? sy : 32 + nh - sh;
    if (foc == 1) fb_card_box(fb, 6, 32, nw0, nh, R, t->surface, t->accent, 2);
    draw_name_fit(fb, 14, 34, nw0 - 16, nh - 4, st, st->u.home.name_size, t);
    if (HAS(SCENES)) {
        const char *s = st->u.home.scenes[st->u.home.scene & 3u];
        const bool sfoc = foc == 2 || foc == 3;
        fb_card_box(fb, 6, sy, sw, sh, R, t->accent, sfoc ? t->text : t->accent, sfoc ? 3 : 1);
        int nw = 0;
        if (scene_named(s)) {                              /* (a name: its number before it) */
            c_put_u(buf, st->u.home.scene + 1u);
            nw = fb_measure_aa(buf, &font_title) + 12;
        }
        const struct oss_font *f = nw + fb_measure_aa(s, &font_big) <= sw - 12 ? &font_big : &font_title;
        int x = 6 + (sw - nw - fb_measure_aa(s, f)) / 2;
        if (nw) fb_draw_aa(fb, x, fb_aa_vcenter_y(sy, sh, &font_title), buf, ink_on(t), &font_title);
        fb_draw_aa_max(fb, x + nw, fb_aa_vcenter_y(sy, sh, f), s, ink_on(t), f, 0);
    }
    fb_card_box(fb, cx, cy, cw, sh, R, t->surface, foc == 6 ? t->accent : t->border, foc == 6 ? 2 : 1);
    fb_hline(fb, cx + 10, cy + 16, 32, t->muted);
    for (int i = 0; i < 3; i++) fb_card_box(fb, cx + 8 + i * 13, cy + 11, 10, 10, brutal ? 0 : 2, cur_style >= UI_CSTYLE_SOFT ? t->muted : t->surface2, foc == 6 ? t->accent : t->text, 1);
    fb_draw_aa_centered(fb, cx + cw / 2, cy + 27, "Chain", foc == 6 ? t->text : t->muted, &font_small);
    if (HAS(BAR)) draw_fs_cards(fb, st, t, 6, fy, UI_CUSTOM_W - 12, 6, fh, true);
    draw_overlays(fb, st, t, 199);
}

UI_CUSTOM_COLD void ui_render_performance_home(uint16_t *fb, const struct oss_desc *st,
                                               const ui_custom_theme_t *t)
{
    if (HAS(LIVE)) {
        render_live_view(fb, st, t);
        return;
    }
    if (cur_style >= UI_CSTYLE_BRUTAL) {
        render_polished_perf_home(fb, st, t);
        return;
    }
    char buf[24];
    const bool gh = cur_style == UI_CSTYLE_GHIBLI;
    const int foc = perf_focus(st);
    /* no footswitch bar: the rest moves down into its place */
    const int d1 = HAS(BAR) ? 0 : 8, d2 = HAS(BAR) ? 0 : 18, d3 = HAS(BAR) ? 0 : 28;
    const uint16_t ink = ink_on(t), sh_c = UI_RGB565(0x0D, 0x0C, 0x14);
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Top bar (y = 0..29): the menu, BPM, what plays, DSP, what is connected, the battery */
    draw_top_bar_frame(fb, t);
    int lx = 6;
    if (IS(MENU_ICON)) { ui_menu_btn(fb, lx, foc == 5, t); lx += 28; }
    c_put(c_put_u(buf, st->h.bpm), " BPM");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 29, &font_small), buf, t->muted, &font_small);
    draw_playing(fb, lx + fb_measure_aa(buf, &font_small) + 7, 9, IS(SHOW_DSP) ? 132 : 200, st, t);
    int xl = IS(SHOW_DSP) ? draw_dsp_text(fb, -1, 0, st->h.dsp_load, t) + 8 : 130;
    draw_connected(fb, &st->h, t, xl, draw_battery(fb, &st->h, t));

    /* 2. The preset (y = 28..99): its number in large pixels, its name */
    if (gh) {
        for (int gy = 36; gy < 96; gy += 16)
            for (int gx = 14; gx < 308; gx += 16)
                fb_px(fb, gx, gy, t->surface);
    }
    {
        const bool three = st->u.home.preset >= 100u;
        const int k = three ? 5 : 7, nx = three ? 6 : 9, ny = d1 + (three ? 44 : 39) - (HAS(PENDING) ? 7 : 0);
        if (st->u.home.preset) c_put_pad2(buf, st->u.home.preset);
        else c_put(buf, "--");
        if (gh && !t->is_light) fb_draw_text(fb, nx + 2, ny + 2, buf, sh_c, k);
        fb_draw_text(fb, nx, ny, buf, HAS(PENDING) ? t->warn : t->accent, k);
        if (HAS(PENDING)) {
            fb_card_box(fb, 8, 84 + d1, 74, 16, 3, t->warn_bg, t->warn, 1);
            fb_box_text(fb, 8, 84 + d1, 74, 16, "Wait...", t->warn, &font_small);
        }
        const int bx = three ? 98 : 94, bw = 314 - bx;
        if (foc == 1) fb_card_box(fb, bx, 31 + d1, bw, 69, 4, t->surface, t->accent, 2);
        draw_name_fit(fb, bx + 10, 33 + d1, bw - 18, 65, st, st->u.home.name_size, t);
    }

    /* 3. The scenes by name, the Preset page's gear */
    if (HAS(SCENES)) {
        const int y = 104 + d2, h = 26, g = 4, x0 = 8, w = (HAS(PRESET_PAGE) ? 272 : 304) / 4 - g + 1;
        const bool pick = foc == 3;
        for (int i = 0; i < 4; i++) {
            const int x = x0 + i * (w + g);
            const bool act = (int)st->u.home.scene == i;
            fb_card_box(fb, x, y, w, h, gh ? 2 : 4, act ? t->accent : t->surface, act ? pick ? t->text : t->accent : t->border, act && pick ? 2 : 1);
            fb_box_text(fb, x + 3, y, w - 6, h, st->u.home.scenes[i], act ? ink : t->muted, &font_small);
        }
        if (foc == 2) fb_draw_rrect(fb, x0 - 3, y - 3, 4 * (w + g) - g + 6, h + 6, 5, t->accent, 2);
    }
    if (HAS(PRESET_PAGE)) draw_perf_gear_btn(fb, 288, 107 + d2, foc == 4, t);

    /* 4. The chain (y = 138..190; a frame only when the knob is on it) */
    if (foc == 6) fb_card_box(fb, 6, 138 + d3, UI_CUSTOM_W - 12, 52, gh ? 2 : 6, t->surface, t->accent, 2);
    if (HAS(SPLIT)) draw_perf_split_strip(fb, st, t, ink, 164 + d3);
    else if (!st->u.home.nblocks) fb_box_text(fb, 102, 153 + d3, 116, 22, "Empty Chain", t->muted, &font_small);
    else {
        const int n = st->u.home.nblocks;
        int pw = 34, pg = 4, py = 153 + d3;
        if (n > 8) { pg = 2; pw = (300 - (n - 1) * pg) / n; }
        strip_fit(st, pw);
        int x = (UI_CUSTOM_W - (n * pw + (n - 1) * pg)) / 2;
        for (int i = 0; i < n; i++, x += pw + pg) {
            draw_perf_chain_block(fb, x, py, pw, 22, &st->u.home.blocks[i], (st->u.home.blocks[i].flags & OSS_B_ON), t, ink, t->surface2, false);
            if (i + 1 < n) draw_chain_wire_h(fb, x + pw, 164 + d3, pg, t->muted);
        }
    }

    /* 5. The footswitches */
    if (HAS(BAR)) draw_fs_cards(fb, st, t, 8, 194, UI_CUSTOM_W - 16, 8, 40, false);
    draw_overlays(fb, st, t, 199);
}

/* ---- Screen 2: Chain View (320x240) ------------------------------------------------------------ */
UI_CUSTOM_COLD static void draw_add_tile(uint16_t *fb, int x, int y, int w, int h, bool is_sel,
                                         const ui_custom_theme_t *t)
{
    fb_card_box(fb, x, y, w, h, 4, is_sel ? t->surface2 : t->surface, is_sel ? t->accent : t->border, 1);
    int cx = x + w / 2, cy = y + h / 2;
    uint16_t pc = is_sel ? t->accent : t->muted;
    fb_fill_rect(fb, cx - 4, cy - 1, 9, 2, pc);
    fb_fill_rect(fb, cx - 1, cy - 4, 2, 9, pc);
    if (is_sel)
        fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, 5, t->accent, 2);
}

/* a block's share of the DSP (tenths of a %): "12%", "2.4%"; returns o */
UI_CUSTOM_COLD char *c_dsp(char *o, uint16_t tenths, bool one)
{
    char *q = o;
    if (one && tenths < 100u) { q = c_put_u(q, tenths / 10u); *q++ = '.'; q = c_put_u(q, tenths % 10u); }
    else if (tenths < 5u) q = c_put(q, "<1");
    else q = c_put_u(q, (tenths + 5u) / 10u);
    c_put(q, "%");
    return o;
}
UI_CUSTOM_FN static void draw_tile(uint16_t *fb, int x, int y, int w, int h, const struct oss_block *b, bool is_sel,
                                   bool dim_row, const struct oss_desc *st, const ui_custom_theme_t *t)
{
    uint8_t sty = cur_style;
    bool gh = (sty == UI_CSTYLE_GHIBLI);
    bool act = (b->flags & OSS_B_ON) && !dim_row;
    bool solid = (gh || sty == UI_CSTYLE_BRUTAL || sty == UI_CSTYLE_GLASS) && act;
    int ring_r = 6;

    if (sty == UI_CSTYLE_GLASS) {
        uint16_t glass_tint = blend565(t->surface, t->text, 18);
        fb_glass_panel(fb, x, y, w, h, 10, act ? b->color : glass_tint,
                       act ? 200 : 70, true, false, t->accent);
        ring_r = 10;
    } else if (sty == UI_CSTYLE_BRUTAL) {
        if (act) {
            fb_fill_rect(fb, x, y, w, h, b->color);
        } else {
            fb_fill_rect(fb, x, y, w, h, t->bg);
            draw_dashed_rect(fb, x, y, w, h, t->dim);
        }
        ring_r = 0;
    } else if (sty == UI_CSTYLE_SOFT) {
        if (act) fb_rbox_aa(fb, x, y, w, h, 10, b->bg);
        else fb_rframe_aa(fb, x, y, w, h, 10, 1, t->dim, t->surface);
        if (act) fb_rbox_aa(fb, x + w / 2 - 6, y + 3, 12, 3, 1, b->color);
        ring_r = 10;
    } else if (gh) {
        fb_card_box(fb, x, y, w, h, 2, solid ? b->color : t->surface,
                    solid ? t->bg : ((b->flags & OSS_B_ON) ? t->border : t->dim), 1);
        if (solid)
            fb_fill_rect(fb, x + w / 2 - 2, y + 2, 4, 2, t->text);
        else if (!(b->flags & OSS_B_ON))
            for (int yy = y + 2; yy < y + h - 2; yy++)
                for (int xx = x + 2; xx < x + w - 2; xx++)
                    if (((xx >> 1) + (yy >> 1)) & 1)
                        fb_px(fb, xx, yy, t->surface2);
        ring_r = 2;
    } else {
        fb_card_box(fb, x, y, w, h, 5, act ? b->bg : t->surface,
                    (b->flags & OSS_B_ON) ? (dim_row ? t->border : b->color) : t->dim, 1);
    }

    uint16_t off_c = sty >= UI_CSTYLE_BRUTAL ? t->muted : t->dim;
    uint16_t ink2 = (t->is_light && t->is_mono) ? t->surface
                  : (t->is_light ? 0xFFFF : t->bg);
    uint16_t ic_col  = !(b->flags & OSS_B_ON) ? off_c : (dim_row ? t->muted : (solid ? ink2 : b->color));
    uint16_t lbl_col = !(b->flags & OSS_B_ON) ? t->muted : (dim_row ? t->muted : (solid ? ink2 : t->text));
    /* the icon or the name, the setting under it (Settings > Tile Labels, Chain Tiles Show), the meters */
    const int cw = HAS(METERS) ? w - 9 : w, top = !b->info[0] || st->u.home.tiles == 2u ? (h - 17) / 2 : sty == UI_CSTYLE_SOFT ? 7 : 5;
    char dp[8];
    const int dw = b->dsp ? 6 * c_strlen(c_dsp(dp, b->dsp, false)) + 2 : 0;   /* its share of the DSP: right of them, if it fits */
    const bool df = dw && (HAS(NAMES) ? fb_measure_aa(b->id, &font_small) : b->num ? 20 : 14) + dw <= cw - 4;
    const int iw = df ? cw - dw : cw;
    if (HAS(NAMES)) fb_box_text(fb, x + 2, y + top, iw - 4, 17, b->id, lbl_col, &font_small);
    else draw_block_icon(fb, x, y + top + 1, iw, b, ic_col);
    if (df) {
        const int nw = HAS(NAMES) ? fb_measure_aa(b->id, &font_small) : b->num ? 20 : 14;
        fb_draw_text(fb, x + (iw + nw) / 2 + 3, y + top + 5, dp, solid ? lbl_col : t->muted, 1);
    }
    if (st->u.home.tiles != 2u) {                                 /* (cut without "...": more of it shows in a tile) */
        char v[17];
        const char *inf = dw && !df ? dp : b->info;        /* (a narrow tile: the DSP; its type wouldn't be readable) */
        int n = c_strlen(inf);
        if (n > 16) n = 16;
        for (int i = 0; i < n; i++) v[i] = inf[i];
        do v[n] = 0; while (fb_measure_aa(v, &font_small) > cw - 5 && --n > 0);
        if (inf[n])                                    /* (a cut unit: not half of it, "-60 d") */
            for (int i = n - 1; i > 1 && i >= n - 2; i--) if (v[i] == ' ') v[i] = 0;
        fb_draw_aa_centered(fb, x + cw / 2, fb_aa_vcenter_y(y + h - 20, 17, &font_small), v, lbl_col, &font_small);
    }
    if (HAS(METERS)) {
        if (solid) fb_fill_rect(fb, x + w - 11, y + 5, 9, h - 10, t->bg);
        fb_meter(fb, x + w - 10, y + h - 6, h - 12, 3, true, &b->in, t);
        fb_meter(fb, x + w - 6, y + h - 6, h - 12, 3, true, &b->out, t);
    }

    if (is_sel) {
        if (sty >= UI_CSTYLE_BRUTAL) {                     /* (a gap: it shows on a block of its own colour too) */
            fb_draw_rrect(fb, x - 1, y - 1, w + 2, h + 2, ring_r, t->bg, 1);
            fb_draw_rrect(fb, x - 3, y - 3, w + 6, h + 6, ring_r ? ring_r + 2 : 0, t->accent, 2);
        } else
            fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, ring_r, t->accent, 2);
        if (HAS(MOVING)) {
            fb_draw_text(fb, x + 2, y - 10, "<", t->accent, 1);
            fb_draw_text(fb, x + w - 7, y - 10, ">", t->accent, 1);
        }
    }
}

static void draw_block_tile(uint16_t *fb, int x, int y, int w, int h, int idx, bool dim_row,
                            const struct oss_desc *st, const ui_custom_theme_t *t)
{
    draw_tile(fb, x, y, w, h, &st->u.home.blocks[idx], st->u.home.chain_focus == OSS_C_BLOCK && (int)st->u.home.block == idx,
              dim_row, st, t);
}

static int s_chain_scroll = 0;

static int chain_scroll_calc(int focus_l, int focus_r, int content_w, int view_w)
{
    int max_s = content_w - view_w;
    if (max_s <= 0) { s_chain_scroll = 0; return 0; }
    if (s_chain_scroll > max_s) s_chain_scroll = max_s;
    if (s_chain_scroll < 0) s_chain_scroll = 0;
    if (focus_l >= 0) {
        if (focus_r + 6 > s_chain_scroll + view_w) s_chain_scroll = focus_r + 6 - view_w;
        if (focus_l - 6 < s_chain_scroll) s_chain_scroll = focus_l - 6;
    }
    if (s_chain_scroll > max_s) s_chain_scroll = max_s;
    if (s_chain_scroll < 0) s_chain_scroll = 0;
    return s_chain_scroll;
}

static void draw_scroll_hints(uint16_t *fb, int scroll, int max_s, int y, const ui_custom_theme_t *t)
{
    if (scroll > 0) {
        fb_fill_rrect(fb, 2, y - 5, 9, 13, 2, t->surface2);
        fb_draw_text(fb, 4, y - 2, "<", t->accent, 1);
    }
    if (scroll < max_s) {
        fb_fill_rrect(fb, UI_CUSTOM_W - 11, y - 5, 9, 13, 2, t->surface2);
        fb_draw_text(fb, UI_CUSTOM_W - 9, y - 2, ">", t->accent, 1);
    }
}

UI_CUSTOM_COLD static void wire_end(uint16_t *fb, int x, int y, const char *s, const ui_custom_theme_t *t)   /* "In", "Out" */
{
    fb_draw_aa(fb, x, fb_aa_vcenter_y(y - 8, 17, &font_small), s, t->muted, &font_small);
}
UI_CUSTOM_FN static void render_fixed_or_linear_routing(uint16_t *fb, const struct oss_desc *st,
                                           const ui_custom_theme_t *t)
{
    int n = st->u.home.nblocks;
    uint16_t wire = t->muted;

    if (n == 0) {
        bool add_sel = (st->u.home.chain_focus == OSS_C_ADD_LAST || st->u.home.chain_focus == OSS_C_ADD_FIRST);
        fb_fill_rrect(fb, 48, 114, 224, 34, 5, add_sel ? t->surface2 : t->surface);
        fb_draw_rrect(fb, 48, 114, 224, 34, 5, add_sel ? t->accent : t->border, add_sel ? 2 : 1);
        fb_box_text(fb, 48, 114, 224, 34, "Empty Chain (+ to Add)", add_sel ? t->accent : t->muted, &font_small);
        return;
    }

    /* Single centered row for 1..4 blocks */
    if (n <= 4) {
        int tw = n < 4 ? 52 : 44, th = 46, gap = HAS(ADD_LAST) ? 8 : 18, add_w = 20, add_gap = 6;
        int span = n * tw + (n - 1) * gap
                 + (HAS(ADD_FIRST) ? (add_w + add_gap) : 0)
                 + (HAS(ADD_LAST)  ? (add_w + add_gap) : 0);
        int x0 = (UI_CUSTOM_W - span) / 2;
        if (x0 < 28) x0 = 28;
        wire_end(fb, x0 - 24, 130, "In", t);
        fb_hline(fb, x0 - 10, 130, 10, wire);
        int cur_x = x0;
        if (HAS(ADD_FIRST)) {
            draw_add_tile(fb, cur_x, 111, add_w, 38, st->u.home.chain_focus == OSS_C_ADD_FIRST, t);
            fb_hline(fb, cur_x + add_w, 130, add_gap, wire);
            cur_x += add_w + add_gap;
        }
        for (int i = 0; i < n; i++) {
            int bx = cur_x + i * (tw + gap);
            if (i + 1 < n) fb_hline(fb, bx + tw, 130, gap, wire);
            draw_block_tile(fb, bx, 107, tw, th, i, false, st, t);
        }
        cur_x += n * tw + (n - 1) * gap;
        if (HAS(ADD_LAST)) {
            fb_hline(fb, cur_x, 130, add_gap, wire);
            cur_x += add_gap;
            draw_add_tile(fb, cur_x, 111, add_w, 38, st->u.home.chain_focus == OSS_C_ADD_LAST, t);
            cur_x += add_w;
        }
        fb_hline(fb, cur_x, 130, 10, wire);
        wire_end(fb, cur_x + 12, 130, "Out", t);
        return;
    }

    /* Two-row adaptive snake layout for 5..12 blocks */
    int cols = (n + 1) / 2;
    if (cols < 4) cols = 4;
    int th = 44, add_w = 18;
    int x0 = HAS(ADD_FIRST) ? 50 : 32;
    int avail = HAS(ADD_FIRST) ? 216 : 248;                  /* (then the wire's turn, "+", "Out") */
    int gap = cols > 5 ? 5 : 7;
    int tw = (avail - (cols - 1) * gap) / cols;
    if (tw > 52) { tw = 52; gap = (avail - cols * tw) / (cols - 1); }
    int r1 = cols < n ? cols : n;
    int r2 = n - r1;

    wire_end(fb, 6, 95, "In", t);
    if (HAS(ADD_FIRST)) {
        fb_hline(fb, 20, 95, 6, wire);
        draw_add_tile(fb, 26, 77, add_w, 36, st->u.home.chain_focus == OSS_C_ADD_FIRST, t);
        fb_hline(fb, 26 + add_w, 95, x0 - (26 + add_w), wire);
    } else {
        fb_hline(fb, 20, 95, x0 - 20, wire);
    }
    for (int i = 0; i < r1; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r1) fb_hline(fb, bx + tw, 95, gap, wire);
        draw_block_tile(fb, bx, 73, tw, th, i, false, st, t);
    }
    int r1_end = x0 + (r1 - 1) * (tw + gap) + tw;
    int turn_x = r1_end + 12;
    if (turn_x > 308) turn_x = 308;
    int ret_x = HAS(ADD_FIRST) ? 18 : 24;
    fb_hline(fb, r1_end, 95, turn_x - r1_end, wire);
    fb_vline(fb, turn_x, 95, 32, wire);
    fb_hline(fb, ret_x, 127, turn_x - ret_x, wire);
    fb_vline(fb, ret_x, 127, 32, wire);
    fb_hline(fb, ret_x, 159, x0 - ret_x, wire);

    for (int i = 0; i < r2; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r2) fb_hline(fb, bx + tw, 159, gap, wire);
        draw_block_tile(fb, bx, 137, tw, th, r1 + i, false, st, t);
    }
    int r2_end = x0 + (r2 > 0 ? (r2 - 1) * (tw + gap) + tw : 0);
    if (HAS(ADD_LAST)) {
        fb_hline(fb, r2_end, 159, 6, wire);
        draw_add_tile(fb, r2_end + 6, 141, add_w, 36, st->u.home.chain_focus == OSS_C_ADD_LAST, t);
        r2_end += 6 + add_w;
    }
    fb_hline(fb, r2_end, 159, 6, wire);
    wire_end(fb, r2_end + 8, 159, "Out", t);
}

/* the Split in the chain view: its tile, then its rows A (above) and B (below) from the fork to the merge, each with
 * its own "+", all on the way of the knob. Laid out from x = 0 first; a chain wider than the canvas scrolls to the
 * knob's tile, and a tile that would be cut by the edge is left out (the arrows say there is more) */
enum { SPLIT_ITEMS = OSS_MAX_BLOCKS + 5, SI_SPLIT = -1, SI_ADD = -2 };
typedef struct { int16_t x, w; int8_t idx, lane; uint8_t focus; bool sel; } split_item_t;

UI_CUSTOM_FN static int split_item(split_item_t *it, int n, int x, int w, int idx, int lane, uint8_t focus,
                                   const struct oss_desc *st)
{
    if (n >= SPLIT_ITEMS) return n;
    it[n] = (split_item_t){(int16_t)x, (int16_t)w, (int8_t)idx, (int8_t)lane, focus,
                           st->u.home.chain_focus == focus && (focus != OSS_C_BLOCK || (int)st->u.home.block == idx)};
    return n + 1;
}

UI_CUSTOM_COLD static void render_free_split_routing(uint16_t *fb, const struct oss_desc *st,
                                                     const ui_custom_theme_t *t)
{
    static const int16_t UI_CUSTOM_RO ly[3] = {128, 96, 160};   /* the wire's y: main, A, B */
    split_item_t it[SPLIT_ITEMS];
    int n = 0, cnt[3] = {0, 0, 0}, end[3] = {0, 0, 0};
    for (int i = 0; i < st->u.home.nblocks; i++) cnt[st->u.home.blocks[i].lane <= 2u ? st->u.home.blocks[i].lane : 0]++;
    int widest = cnt[1] > cnt[2] ? cnt[1] : cnt[2];
    int cols = cnt[0] + 1 + (widest ? widest : 1);
    const int tw = cols > 5 ? 36 : 40, th = 42, gap = 6, add_w = 20, fork = 7;

    int x = 0;
    if (HAS(ADD_FIRST)) { n = split_item(it, n, x, add_w, SI_ADD, 0, OSS_C_ADD_FIRST, st); x += add_w + gap; }
    for (int i = 0; i < st->u.home.nblocks; i++)
        if (st->u.home.blocks[i].lane == 0u && !(st->u.home.blocks[i].flags & OSS_B_POST)) {
            n = split_item(it, n, x, tw, i, 0, OSS_C_BLOCK, st);
            x += tw + gap;
        }
    n = split_item(it, n, x, tw, SI_SPLIT, 0, OSS_C_SPLIT, st);
    int split_x = x + tw + fork, rows_x = split_x + fork, rows_w = tw;
    for (int l = 1; l <= 2; l++) {
        bool add = l == 1 ? HAS(ADD_A) : HAS(ADD_B);
        x = rows_x;
        for (int i = 0; i < st->u.home.nblocks; i++)
            if (st->u.home.blocks[i].lane == l) { n = split_item(it, n, x, tw, i, l, OSS_C_BLOCK, st); x += tw + gap; }
        if (add) {                                         /* (an empty row's "+" is as wide as a block) */
            int w = cnt[l] ? add_w : tw;
            n = split_item(it, n, x, w, SI_ADD, l, l == 1 ? OSS_C_ADD_A : OSS_C_ADD_B, st);
            x += w + gap;
        }
        end[l] = x > rows_x ? x - gap : rows_x;
        if (end[l] - rows_x > rows_w) rows_w = end[l] - rows_x;
    }
    int mix_x = rows_x + rows_w + fork;
    x = mix_x + fork;
    for (int i = 0; i < st->u.home.nblocks; i++)
        if (st->u.home.blocks[i].lane == 0u && (st->u.home.blocks[i].flags & OSS_B_POST)) {
            n = split_item(it, n, x, tw, i, 0, OSS_C_BLOCK, st);
            x += tw + gap;
        }
    if (HAS(ADD_LAST)) { n = split_item(it, n, x, add_w, SI_ADD, 0, OSS_C_ADD_LAST, st); x += add_w + gap; }
    int span = x - gap;

    const int vx0 = 20, vw = UI_CUSTOM_W - 44;
    int fl = -1, fr = -1;
    for (int i = 0; i < n; i++) if (it[i].sel) { fl = it[i].x; fr = fl + it[i].w; }
    int scroll = chain_scroll_calc(fl, fr, span, vw);
    bool wide = span > vw;
    int off = wide ? vx0 - scroll : (UI_CUSTOM_W - span) / 2;
    int lo = wide ? 14 : 0, hi = wide ? UI_CUSTOM_W - 14 : UI_CUSTOM_W;

    /* the wires, then the tiles over them */
    uint16_t wire = t->muted, wr = HAS(SPLIT_ON) ? t->muted : t->dim;
#define WIRE(xa, xb, y, c) do { int a_ = (xa), b_ = (xb); if (a_ < lo) a_ = lo; if (b_ > hi) b_ = hi; \
                                if (b_ > a_) draw_chain_wire_h(fb, a_, y, b_ - a_, c); } while (0)
    WIRE(off - (wide ? 8 : 10), off + split_x, ly[0], wire);
    WIRE(off + mix_x, off + span + (wide ? 8 : 10), ly[0], wire);
    for (int l = 1; l <= 2; l++) WIRE(off + split_x, off + mix_x, ly[l], wr);
#undef WIRE
    if (off + split_x >= lo && off + split_x < hi) draw_chain_wire_v(fb, off + split_x, ly[1], ly[2] - ly[1] + 1, wr);
    if (off + mix_x >= lo && off + mix_x < hi) draw_chain_wire_v(fb, off + mix_x, ly[1], ly[2] - ly[1] + 1, wr);
    if (!wide || !scroll) wire_end(fb, off - (wide ? 20 : 24), ly[0], "In", t);
    if (!wide) wire_end(fb, off + span + 12, ly[0], "Out", t);

    for (int i = 0; i < n; i++) {
        int bx = off + it[i].x, y = ly[it[i].lane];
        if (bx < lo - 1 || bx + it[i].w > hi + 1) continue;
        if (it[i].idx == SI_ADD) {
            fb_fill_rect(fb, bx, y - 18, it[i].w, 36, t->bg);
            draw_add_tile(fb, bx, y - 18, it[i].w, 36, it[i].sel, t);
        } else
            draw_tile(fb, bx, y - th / 2, tw, th, it[i].idx == SI_SPLIT ? &st->u.home.split : &st->u.home.blocks[it[i].idx],
                      it[i].sel, it[i].lane > 0 && !HAS(SPLIT_ON), st, t);
    }
    if (wide) draw_scroll_hints(fb, scroll, span - vw, ly[0], t);
}

/* the line below the chain: what the knob is on, a word at its right (what a press does; a block's state) */
UI_CUSTOM_FN static void draw_inspector_msg(uint16_t *fb, const ui_custom_theme_t *t, uint16_t stripe_col,
                                            const char *title, const char *badge)
{
    fb_fill_rect(fb, 7, 204, 3, 24, stripe_col);
    int st_w = fb_measure_aa(badge, &font_small) + 12;
    if (st_w < 32) st_w = 32;
    int st_x = UI_CUSTOM_W - 14 - st_w;
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(200, 32, &font_small), title, t->text, &font_small, st_x - 22);
    fb_fill_rrect(fb, st_x, 207, st_w, 18, 3, t->surface2);
    fb_draw_rrect(fb, st_x, 207, st_w, 18, 3, stripe_col, 1);
    fb_box_text(fb, st_x, 207, st_w, 18, badge, stripe_col, &font_small);
}

UI_CUSTOM_FN static void draw_inspector_block(uint16_t *fb, const struct oss_desc *st,
                                              const ui_custom_theme_t *t, const struct oss_block *sel)
{
    char buf[44], pos[12];
    if (!HAS(MOVING)) {
        char *o = c_put(buf, sel->name);
        if (sel->model[0]) c_put(c_put(o, "  "), sel->model);
        draw_inspector_msg(fb, t, (sel->flags & OSS_B_ON) ? sel->color : t->dim, buf, (sel->flags & OSS_B_EMPTY) ? "Empty" : (sel->flags & OSS_B_ON) ? "On" : "Off");
        if (sel->dsp) {                                    /* its share of the DSP: left of On, if there is room */
            c_dsp(c_put(pos, "DSP "), sel->dsp, true);
            const int x = 264 - fb_measure_aa(pos, &font_small);
            if (16 + fb_measure_aa(buf, &font_small) + 8 <= x) fb_draw_aa(fb, x, fb_aa_vcenter_y(201, 30, &font_small), pos, t->muted, &font_small);
        }
        return;
    }
    c_put(c_put(buf, "Moving "), sel->name);
    char *o = c_put(pos, sel->lane == 1u ? "A " : sel->lane == 2u ? "B " : "");
    c_put_u(c_put(c_put_u(o, st->u.home.move_pos), " / "), st->u.home.move_total);
    draw_inspector_msg(fb, t, t->accent, "", pos);
    fb_draw_aa(fb, 16, fb_aa_vcenter_y(201, 16, &font_small), buf, t->accent, &font_small);
    fb_draw_aa(fb, 16, fb_aa_vcenter_y(215, 16, &font_small),
               IS(KNOB_ONLY) ? "Press: Drop   Hold: Cancel" : "Press: Drop   Home: Cancel", t->text, &font_small);
}

UI_CUSTOM_COLD void ui_render_chain_view(uint16_t *fb, const struct oss_desc *st,
                                         const ui_custom_theme_t *t)
{
    char buf[40];
    const uint16_t ink_on_acc = ink_on(t);
    ui_style_backdrop(fb, t);

    /* 1. Top Bar (y = 0..29, h = 30): [<< / ≡] CHAIN   DSP XX%   BT USB BAT% */
    draw_top_bar_frame(fb, t);

    bool gh = (cur_style == UI_CSTYLE_GHIBLI);
    int lx = 8;
    if (IS(MENU_ICON)) {
        ui_menu_btn(fb, 6, st->u.home.chain_focus == OSS_C_MENU, t);
        lx = 34;
        if (HAS(PERF)) { ui_back_btn(fb, 32, st->u.home.chain_focus == OSS_C_BACK, t); lx = 63; }
    }

    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 29, &font_small), "Chain", t->accent, &font_small);
    lx += fb_measure_aa("Chain", &font_small) + 7;
    draw_playing(fb, lx, 9, IS(SHOW_DSP) ? 132 : 200, st, t);
    int xl = IS(SHOW_DSP) ? draw_dsp_text(fb, -1, 0, st->h.dsp_load, t) + 8 : 130;
    draw_connected(fb, &st->h, t, xl, draw_battery(fb, &st->h, t));

    /* 2. Preset Row (y = 34..62, h = 28): [NUM]  NAME*   [S1]  [GEAR] */
    {
        int rx = 8;
        int br = (cur_style == UI_CSTYLE_BRUTAL) ? 0
               : (gh ? 2 : (cur_style == UI_CSTYLE_SOFT || cur_style == UI_CSTYLE_GLASS ? 6 : 4));
        if (st->u.home.preset > 0) c_put_pad2(buf, st->u.home.preset);
        else c_put(buf, "--");
        int num_w = (st->u.home.preset >= 100u) ? 46 : 38;
        fb_card_box(fb, rx, 34, num_w, 26, br, HAS(PENDING) ? t->warn : t->surface,
                    st->u.home.chain_focus == OSS_C_PRESET ? t->accent : t->border, 1);
        fb_draw_aa_centered(fb, rx + num_w / 2, fb_aa_vcenter_y(34, 26, &font_title), buf,
                            HAS(PENDING) ? ink_on_acc : t->accent, &font_title);
        rx += num_w + 8;

        int right_x = UI_CUSTOM_W - 8;
        int gx = -1, sx = -1;
        if (HAS(PRESET_PAGE)) {
            right_x -= 20;
            gx = right_x;
            right_x -= 6;
        }
        const char *sn = st->u.home.scenes[st->u.home.scene & 3u];
        int aw = 19;                                       /* (the one in use: its name, when it has one) */
        if (scene_named(sn)) { aw = fb_measure_aa(sn, &font_small) + 10; if (aw > 74) aw = 74; }
        if (HAS(SCENES)) {
            right_x -= 66 + aw; /* 3 * 22 + the one in use */
            sx = right_x;
            right_x -= 6;
        }

        int nm_max = right_x - rx;
        if (nm_max > 24) {
            draw_name_fit(fb, rx + 4, 34, nm_max - 8, 26, st, st->u.home.name_size == 2u ? 3 : 2, t);
            if (st->u.home.chain_focus == OSS_C_PRESET)
                fb_draw_rrect(fb, 7, 33, rx + nm_max - 7, 28, br, t->accent, 2);
        }

        if (sx >= 0) {
            bool sfoc  = (st->u.home.chain_focus == OSS_C_SCENE);
            bool spick = (st->u.home.chain_focus == OSS_C_SCENE_PICK);
            for (int i = 0, bx = sx; i < 4; i++) {
                const bool act = ((int)st->u.home.scene == i);
                const int bw = act ? aw : 19;
                c_put_u(c_put(buf, "S"), (uint32_t)i + 1u);
                fb_card_box(fb, bx, 36, bw, 22, br, act ? t->accent : t->surface, act ? spick ? t->text : t->accent : t->border, 1);
                fb_box_text(fb, bx + 1, 36, bw - 2, 22, act && aw > 19 ? sn : buf, act ? ink_on_acc : t->muted, &font_small);
                bx += bw + 3;
            }
            if (sfoc || spick)
                fb_draw_rrect(fb, sx - 2, 34, 70 + aw, 26, br, t->accent, 2);
        }

        if (gx >= 0)
            draw_perf_gear_btn(fb, gx, 37, st->u.home.chain_focus == OSS_C_PRESET_PAGE, t);
    }

    if (HAS(METERS)) fb_meter(fb, 8, 64, UI_CUSTOM_W - 16, 2, false, &st->u.home.out, t);   /* (the preset's output) */

    /* 3. Routing Canvas */
    if (HAS(FREE) && HAS(SPLIT))
        render_free_split_routing(fb, st, t);
    else
        render_fixed_or_linear_routing(fb, st, t);

    /* 4. What the knob is on; while that is the menu, Back or the preset: the footswitches */
    const uint8_t cf = st->u.home.chain_focus;
    if (HAS(BAR) && !HAS(MOVING) && (cf == OSS_C_MENU || cf == OSS_C_BACK || cf == OSS_C_PRESET)) {
        draw_fs_cards(fb, st, t, 6, 194, UI_CUSTOM_W - 12, 6, 40, false);
        draw_overlays(fb, st, t, 199);
        return;
    }
    fb_card_box(fb, 6, 200, UI_CUSTOM_W - 12, 32, 5, t->surface,
                (cf != OSS_C_BLOCK || HAS(MOVING)) ? t->accent : t->border, 1);
    if (cf == OSS_C_PRESET) {
        c_put(c_put(buf, "Preset  "), st->u.home.name);
        draw_inspector_msg(fb, t, t->accent, buf, "Open");
    } else if (cf == OSS_C_PRESET_PAGE) {
        draw_inspector_msg(fb, t, t->accent, "Preset", "Open");
    } else if (cf == OSS_C_SCENE || cf == OSS_C_SCENE_PICK) {
        const char *nm = st->u.home.scenes[st->u.home.scene & 3u];
        char *o = c_put_u(c_put(buf, "Scene "), (st->u.home.scene & 3u) + 1u);
        if (scene_named(nm)) c_put(c_put(o, "  "), nm);
        draw_inspector_msg(fb, t, t->accent, buf, cf == OSS_C_SCENE_PICK ? "Turn" : "Pick");
    } else if (cf == OSS_C_MENU) {
        draw_inspector_msg(fb, t, t->accent, "Quick Menu", "Open");
    } else if (cf == OSS_C_BACK) {
        draw_inspector_msg(fb, t, t->accent, "Back", "Home");
    } else if (cf == OSS_C_ADD_FIRST || cf == OSS_C_ADD_LAST || cf == OSS_C_ADD_A || cf == OSS_C_ADD_B) {
        draw_inspector_msg(fb, t, t->accent, cf == OSS_C_ADD_A ? "Add a Block to Row A"
                           : cf == OSS_C_ADD_B ? "Add a Block to Row B" : "Add a Block", "Add");
    } else if (cf == OSS_C_SPLIT && HAS(SPLIT)) {
        draw_inspector_block(fb, st, t, &st->u.home.split);
    } else if (st->u.home.nblocks > 0) {
        draw_inspector_block(fb, st, t, &st->u.home.blocks[st->u.home.block >= 0 && st->u.home.block < st->u.home.nblocks ? st->u.home.block : 0]);
    } else {
        draw_inspector_msg(fb, t, t->dim, "Empty Chain", "--");
    }

    /* Modal & transient overlays */
    draw_overlays(fb, st, t, 199);
}

/* ---- RGB565 Modal & Transient Overlays (pure integer arithmetic, zero heap) -------------------- */
UI_CUSTOM_COLD static uint16_t strip_col(const ui_custom_theme_t *t, uint8_t level)   /* a message's colour */
{
    return level == OSS_MSG_RED ? t->red : level == OSS_MSG_MUTED ? t->muted : t->accent;
}
UI_CUSTOM_COLD void ui_draw_floating_menu(uint16_t *fb, const struct oss_desc *st,
                                          const ui_custom_theme_t *t)
{
    fb_dim_screen(fb, t->is_light);

    const int mx = 26, my = 4, mw = 268, mh = 232;
    fb_rbox_aa(fb, mx, my, mw, mh, 6, t->bg);              /* (nothing shows through) */
    fb_card_box(fb, mx, my, mw, mh, 6, t->surface, t->accent, 2);

    const bool msg = st->h.msg[0] != 0;               /* (a message: in the title's place) */
    fb_draw_aa_max(fb, mx + 10, fb_aa_vcenter_y(my + 2, 20, &font_small), msg ? st->h.msg : "Quick Menu",
                   msg ? strip_col(t, st->h.msg_level) : t->accent, &font_small, mw - 20);
    fb_hline(fb, mx + 6, my + 23, mw - 12, t->border);

    for (int i = 0; i < OSS_MAX_MENU && st->h.menu[i].name[0]; i++) {
        int rx = mx + 8;
        int ry = my + 25 + i * 16 + (i >= 5 ? 5 : 0) + (i >= 9 ? 5 : 0);
        int rw = mw - 16;
        int rh = 16;
        bool sel = ((int)st->h.menu_idx == i);

        if (i == 5 || i == 9) fb_hline(fb, mx + 12, ry - 3, mw - 24, t->border);

        if (sel) {
            fb_card_box(fb, rx, ry, rw, rh, 4, t->surface2, t->accent, 1);
            fb_fill_rect(fb, rx + 1, ry + 3, 2, rh - 6, t->accent);
        }
        fb_draw_aa(fb, rx + 8, fb_aa_vcenter_y(ry, rh, &font_small), st->h.menu[i].name,
                   sel ? t->text : t->muted, &font_small);

        const char *pill = st->h.menu[i].value;
        if (pill[0]) {
            int pw = fb_measure_aa(pill, &font_small);
            int px = rx + rw - pw - 8;
            fb_draw_aa(fb, px, fb_aa_vcenter_y(ry, rh, &font_small),
                       pill, sel ? t->accent : t->muted, &font_small);
        }
    }

    fb_hline(fb, mx + 6, my + mh - 19, mw - 12, t->border);
    fb_draw_aa_centered(fb, mx + mw / 2, fb_aa_vcenter_y(my + mh - 18, 17, &font_small),
                        IS(KNOB_ONLY) ? "Press: Open    Hold: Back" : "Press: Open    Home: Back",
                        t->muted, &font_small);
}

/* A message (pct < 0) or a hold's progress (0..100) on a strip at the bottom: what is above stays as it is */
UI_CUSTOM_COLD void ui_draw_strip(uint16_t *fb, const ui_custom_theme_t *t, int y, const char *txt, uint8_t level, int pct)
{
    const int x = 6, w = UI_CUSTOM_W - 12, h = 236 - y;
    uint16_t c = strip_col(t, level);
    int r = cur_style == UI_CSTYLE_BRUTAL ? 0 : cur_style >= UI_CSTYLE_SOFT ? 9 : 4;
    fb_rframe_aa(fb, x, y, w, h, r, 2, c, t->surface2);
    if (pct >= 0) {
        int bx = 20 + fb_measure_aa(txt, &font_small), bw = w - 10 - bx, fw = bw * (pct > 100 ? 100 : pct) / 100;
        fb_fill_rect(fb, x + bx, y + h / 2 - 4, bw, 8, t->bg);
        fb_fill_rect(fb, x + bx, y + h / 2 - 4, fw, 8, c);
        fb_draw_aa(fb, x + 10, fb_aa_vcenter_y(y, h, &font_small), txt, t->text, &font_small);
        return;
    }
    fb_box_text(fb, x + 8, y, w - 16, h, txt, t->text, &font_small);
}

/* (y: the strip's top, over the footswitches or the block's line) */
UI_CUSTOM_COLD static void draw_overlays(uint16_t *fb, const struct oss_desc *st, const ui_custom_theme_t *t, int y)
{
    if (IS(MENU_OPEN)) ui_draw_floating_menu(fb, st, t);
    if (st->h.hold_pct) ui_draw_strip(fb, t, y, st->h.hold, OSS_MSG_ACCENT, st->h.hold_pct);
    else if (st->h.msg[0] && !IS(MENU_OPEN)) ui_draw_strip(fb, t, y, st->h.msg, st->h.msg_level, -1);
    if (cur_style == UI_CSTYLE_GHIBLI && !t->is_light) fb_scanlines(fb);
}

/* A frame: for (int p = 0; ui_custom_pass(p, full); p++) render(); */
UI_CUSTOM_COLD static bool ui_custom_pass(int pass, bool full)
{
    if (pass == 0) {
        dry = true;
        for (int b = 0; b < NBANDS; b++) band_now[b] = 1u + cur_style + 16u * font_pixel;
        return true;
    }
    dry = false;
    if (pass > 1) return false;
    draw_mask = 0;
    for (int b = 0; b < NBANDS; b++) {
        if (full || band_now[b] != band_drawn[b]) draw_mask |= 1u << b;
        band_drawn[b] = band_now[b];
    }
    return draw_mask != 0;
}

/* a question over the screen */
UI_CUSTOM_COLD static void render_ask(uint16_t *fb, const struct oss_ask *a, const ui_custom_theme_t *t)
{
    const int n = a->n, r = cur_style == UI_CSTYLE_BRUTAL ? 0 : cur_style >= UI_CSTYLE_SOFT ? 12 : 6;
    const int mx = 40, mw = 240, mh = n == 2 ? 106 : 56 + 28 * n, my = (UI_CUSTOM_H - mh) / 2, nw = fb_measure_aa(a->name, &font_body);
    fb_dim_screen(fb, t->is_light);
    fb_rbox_aa(fb, mx, my, mw, mh, r, t->bg);
    fb_card_box(fb, mx, my, mw, mh, r, t->surface, t->accent, 2);
    fb_draw_aa_centered(fb, 160, my + 8, a->title, t->accent, &font_small);
    if (a->name[0]) fb_draw_aa_max(fb, mx + (nw < mw - 24 ? (mw - nw) / 2 : 12), my + 25, a->name, t->text, &font_body, mw - 24);
    for (int i = 0; i < n && i < 4; i++) {
        int by = my + (n == 2 ? 66 : 52 + i * 28), bw = n == 2 ? 98 : mw - 28, bx = mx + 14 + (n == 2 ? i * 114 : 0);
        bool act = a->sel == i;
        fb_card_box(fb, bx, by, bw, 24, r ? 5 : 0, act ? t->accent : t->surface2, act ? t->accent : t->border, 1);
        fb_box_text(fb, bx, by, bw, 24, a->answer[i], act ? ink_on(t) : t->text, &font_small);
    }
}

/* a between b (k = 0) and c (k = 16) */
UI_CUSTOM_COLD static uint16_t mix16(uint16_t b, uint16_t c, int k)
{
    int r = (b >> 11) + (((c >> 11) - (b >> 11)) * k >> 4);
    int g = ((b >> 5) & 63) + ((((c >> 5) & 63) - ((b >> 5) & 63)) * k >> 4);
    int l = (b & 31) + (((c & 31) - (b & 31)) * k >> 4);
    return (uint16_t)(r << 11 | g << 5 | l);
}
/* the colours: one of the twenty; Auto: Settings > Theme's, and what it doesn't have */
UI_CUSTOM_COLD static const ui_custom_theme_t *colours(const struct oss_call *c)
{
    static ui_custom_theme_t au UI_CUSTOM_OCRAM;
    if (c->set[UI_NSET_COLOURS] > 0 && c->set[UI_NSET_COLOURS] <= UI_CTHEME_COUNT) return &custom_themes[c->set[UI_NSET_COLOURS] - 1];
    const struct oss_theme *t = &c->theme;
    const bool light = t->flags & OSS_T_LIGHT;
    au = (ui_custom_theme_t){
        light, false, t->bg, t->panel, t->sel, mix16(t->sel, t->off, 6),
        t->accent, t->warn, light ? UI_WARN_LIGHT_BG : UI_WARN_BG,
        t->text, t->dim, t->off, t->good, t->bad
    };
    return &au;
}

UI_CUSTOM_COLD void ui_new_shell(struct oss_call *c)
{
    static const uint8_t UI_CUSTOM_RO styles[UI_CSTYLE_ROWS] = UI_CSTYLE_OF_ROW;
    const int row = c->set[UI_NSET_STYLE], f = c->set[UI_NSET_FONT];
    cur_style = styles[row >= 0 && row < UI_CSTYLE_ROWS ? row : 0];
    font_pixel = f == UI_NFONT_AUTO ? cur_style <= UI_CSTYLE_GHIBLI : f == UI_NFONT_PIXEL;
    ui_fonts = c->font;
    if (font_pixel) ui_fonts += OSS_FONT_PIXEL;
    const ui_custom_theme_t *t = colours(c);
    c->result = 1;
    if (c->op == OSS_OP_LAYOUT) {
        c->layout.rows = UI_SCR_MAX_ROWS;
        c->layout.params = UI_SCR_MAX_PARAMS;
        c->layout.nstops = (uint8_t)home_stops(c->desc, &c->layout);
    } else if (c->op == OSS_OP_LOOK) {
        uint32_t is = (t->is_light ? OSS_T_LIGHT : 0) | (t->is_mono ? OSS_T_MONO : 0) | (font_pixel ? OSS_T_PIXEL : 0);
        if (c->set[UI_NSET_COLOURS] > 0)                   /* (Auto: they are the theme's) */
            c->theme = (struct oss_theme){t->bg, t->surface, t->surface2, t->accent, t->text, t->muted, t->dim,
                                          t->is_light ? t->border : mix16(t->bg, t->surface, 8), 0, t->green, t->warn, t->red}, is |= OSS_T_OWN;
        c->theme.flags = (uint16_t)is;
    } else if (c->op == OSS_OP_DRAW) {
        const struct oss_desc *d = c->desc;
        for (int p = 0; ui_custom_pass(p, c->full); p++) {
            if (d->h.kind == OSS_HOME) ui_render_performance_home(c->fb, d, t);
            else if (d->h.kind == OSS_CHAIN) ui_render_chain_view(c->fb, d, t);
            else if (d->h.kind == OSS_TUNER) ui_render_tuner(c->fb, d, t);
            else ui_render_screen(c->fb, d, t);
            if (d->q.ask.n) render_ask(c->fb, &d->q.ask, t);
        }
        c->bands = draw_mask;
        draw_mask = ALL_BANDS;
    }
}
