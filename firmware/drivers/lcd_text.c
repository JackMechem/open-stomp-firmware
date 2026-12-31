/* Anti-aliased text on the LCD primitives (lcd_window / lcd_put), shared with the desktop preview. */
#include "lcd.h"
#ifdef __arm__
#define FONT_S2(n) ".res.font." #n                          /* (a section each: the linker drops a font nothing uses) */
#define FONT_S1(n) FONT_S2(n)
#define FONT_PX __attribute__((section(FONT_S1(__LINE__))))   /* v48: in flash, not ITCM (app.ld) */
#define FONT_RO    __attribute__((section(".res.rodata")))
#define FONT_COLD  __attribute__((section(".res.code"), noinline))
#define FONT_OCRAM __attribute__((section(".ocram"), aligned(4)))
#define FONT_SDRAM __attribute__((section(".sdram"), aligned(8)))
#else
#define FONT_RO
#define FONT_COLD
#define FONT_OCRAM
#define FONT_SDRAM
#endif
#ifdef OPENSTOMP_CUSTOM_HOME
#include "font_packed.h"                                    /* the same fonts, smaller (tools/fontpack.py, made by make) */
#else
#include "font_data.h"
#endif

/* v68: the fonts are always where they were linked (0x600C0000, after both app slots), on every model */
#define PX(f) ((const uint8_t *)(f)->px)

#ifdef __arm__
#include "rt.h"
/* v48: the resource area (flash 0x600C0000 since v68, app.ld .res): this header first, then the fonts' pixels. tools/mkupdate.py
 * fills in its size, its CRC (this field hashed as zero) and the app's own CRC (vector word 9), so an update that
 * stopped half-way, or an app with another one's fonts, is noticed. All three zero: an image not made by mkupdate
 * (the emulator tests load the ELF), trusted. */
__attribute__((section(".res.hdr"), used)) const uint32_t res_hdr[4] = {0x5352534Fu /* "OSRS" */, 0, 0, 0};
static int res_valid(const volatile uint32_t *h)
{
    if (h[0] != 0x5352534Fu) return 0;
    if (!h[1] && !h[2] && !h[3]) return 1;
    extern const void *const vectors[];                /* (apps/common/startup.c: word 9, the app's CRC) */
    return h[1] >= 16u && h[1] <= 0x40000u && h[3] == (uint32_t)vectors[9]
        && crc32_image((const volatile uint8_t *)h, h[1], 8u) == h[2];
}
/* Whether the fonts are there and made for this app (v68: one place on every model; before, the Tiny Stomp's file
 * put them one slot lower). */
int res_ok(void)
{
    return res_valid(res_hdr);
}
#endif

static const struct lcd_glyph *glyph(const struct lcd_font *f, char c)
{
#ifdef OPENSTOMP_CUSTOM_HOME
    if (!font_ready) font_load();                          /* (the glyphs are packed with their pixels) */
#endif
    if (c < 0x20 || c > 0x7E) c = '?';
    return &f->g[c - 0x20];
}

int lcd_text_width(const char *s, const struct lcd_font *f)
{
    int w = 0;
    for (; *s; s++) w += glyph(f, *s)->adv;
    return w;
}

/* the 16 colours of text, by coverage */
static void text_pal(uint16_t *pal, uint16_t fg, uint16_t bg)
{
    int fr = fg >> 11, fgc = (fg >> 5) & 63, fb = fg & 31, br = bg >> 11, bgc = (bg >> 5) & 63, bb = bg & 31;
    for (int a = 0; a < 16; a++)
        pal[a] = (uint16_t)(((br + (fr - br) * a / 15) << 11) | ((bgc + (fgc - bgc) * a / 15) << 5) | (bb + (fb - bb) * a / 15));
}
#ifdef OPENSTOMP_CUSTOM_HOME
/* The pixel letters (ASCII 0x20..0x7E): 5 columns, bit 0 the top row, bit 6 on the line, bit 7 below it. */
static const uint8_t font5x7[95][5] FONT_RO = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
    {0x00, 0x00, 0x5F, 0x00, 0x00}, /* '!' */
    {0x00, 0x07, 0x00, 0x07, 0x00}, /* '"' */
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, /* '#' */
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, /* '$' */
    {0x23, 0x13, 0x08, 0x64, 0x62}, /* '%' */
    {0x36, 0x49, 0x55, 0x22, 0x50}, /* '&' */
    {0x00, 0x05, 0x03, 0x00, 0x00}, /* '\'' */
    {0x00, 0x1C, 0x22, 0x41, 0x00}, /* '(' */
    {0x00, 0x41, 0x22, 0x1C, 0x00}, /* ')' */
    {0x14, 0x08, 0x3E, 0x08, 0x14}, /* '*' */
    {0x08, 0x08, 0x3E, 0x08, 0x08}, /* '+' */
    {0x00, 0x50, 0x30, 0x00, 0x00}, /* ',' */
    {0x08, 0x08, 0x08, 0x08, 0x08}, /* '-' */
    {0x00, 0x60, 0x60, 0x00, 0x00}, /* '.' */
    {0x20, 0x10, 0x08, 0x04, 0x02}, /* '/' */
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, /* '0' */
    {0x00, 0x42, 0x7F, 0x40, 0x00}, /* '1' */
    {0x42, 0x61, 0x51, 0x49, 0x46}, /* '2' */
    {0x21, 0x41, 0x45, 0x4B, 0x31}, /* '3' */
    {0x18, 0x14, 0x12, 0x7F, 0x10}, /* '4' */
    {0x27, 0x45, 0x45, 0x45, 0x39}, /* '5' */
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* '6' */
    {0x01, 0x71, 0x09, 0x05, 0x03}, /* '7' */
    {0x36, 0x49, 0x49, 0x49, 0x36}, /* '8' */
    {0x06, 0x49, 0x49, 0x29, 0x1E}, /* '9' */
    {0x00, 0x00, 0x22, 0x00, 0x00}, /* ':' */
    {0x00, 0x56, 0x36, 0x00, 0x00}, /* ';' */
    {0x08, 0x14, 0x22, 0x41, 0x00}, /* '<' */
    {0x14, 0x14, 0x14, 0x14, 0x14}, /* '=' */
    {0x00, 0x41, 0x22, 0x14, 0x08}, /* '>' */
    {0x02, 0x01, 0x51, 0x09, 0x06}, /* '?' */
    {0x32, 0x49, 0x79, 0x41, 0x3E}, /* '@' */
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* 'A' */
    {0x7F, 0x49, 0x49, 0x49, 0x36}, /* 'B' */
    {0x3E, 0x41, 0x41, 0x41, 0x22}, /* 'C' */
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* 'D' */
    {0x7F, 0x49, 0x49, 0x49, 0x41}, /* 'E' */
    {0x7F, 0x09, 0x09, 0x09, 0x01}, /* 'F' */
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, /* 'G' */
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* 'H' */
    {0x00, 0x41, 0x7F, 0x41, 0x00}, /* 'I' */
    {0x20, 0x40, 0x41, 0x3F, 0x01}, /* 'J' */
    {0x7F, 0x08, 0x14, 0x22, 0x41}, /* 'K' */
    {0x7F, 0x40, 0x40, 0x40, 0x40}, /* 'L' */
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, /* 'M' */
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* 'N' */
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* 'O' */
    {0x7F, 0x09, 0x09, 0x09, 0x06}, /* 'P' */
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* 'Q' */
    {0x7F, 0x09, 0x19, 0x29, 0x46}, /* 'R' */
    {0x46, 0x49, 0x49, 0x49, 0x31}, /* 'S' */
    {0x01, 0x01, 0x7F, 0x01, 0x01}, /* 'T' */
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* 'U' */
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* 'V' */
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, /* 'W' */
    {0x63, 0x14, 0x08, 0x14, 0x63}, /* 'X' */
    {0x07, 0x08, 0x70, 0x08, 0x07}, /* 'Y' */
    {0x61, 0x51, 0x49, 0x45, 0x43}, /* 'Z' */
    {0x00, 0x7F, 0x41, 0x41, 0x00}, /* '[' */
    {0x02, 0x04, 0x08, 0x10, 0x20}, /* '\\' */
    {0x00, 0x41, 0x41, 0x7F, 0x00}, /* ']' */
    {0x04, 0x02, 0x01, 0x02, 0x04}, /* '^' */
    {0x40, 0x40, 0x40, 0x40, 0x40}, /* '_' */
    {0x00, 0x01, 0x02, 0x04, 0x00}, /* '`' */
    {0x20, 0x54, 0x54, 0x54, 0x78}, /* 'a' */
    {0x7F, 0x48, 0x44, 0x44, 0x38}, /* 'b' */
    {0x38, 0x44, 0x44, 0x44, 0x28}, /* 'c' */
    {0x38, 0x44, 0x44, 0x48, 0x7F}, /* 'd' */
    {0x38, 0x54, 0x54, 0x54, 0x18}, /* 'e' */
    {0x00, 0x08, 0x7E, 0x09, 0x02}, /* 'f' */
    {0x18, 0xA4, 0xA4, 0xA4, 0x7C}, /* 'g' */
    {0x7F, 0x08, 0x04, 0x04, 0x78}, /* 'h' */
    {0x00, 0x44, 0x7D, 0x40, 0x00}, /* 'i' */
    {0x40, 0x80, 0x84, 0x7D, 0x00}, /* 'j' */
    {0x7F, 0x10, 0x28, 0x44, 0x00}, /* 'k' */
    {0x00, 0x41, 0x7F, 0x40, 0x00}, /* 'l' */
    {0x7C, 0x04, 0x78, 0x04, 0x78}, /* 'm' */
    {0x7C, 0x08, 0x04, 0x04, 0x78}, /* 'n' */
    {0x38, 0x44, 0x44, 0x44, 0x38}, /* 'o' */
    {0xFC, 0x24, 0x24, 0x24, 0x18}, /* 'p' */
    {0x18, 0x24, 0x24, 0x24, 0xFC}, /* 'q' */
    {0x7C, 0x08, 0x04, 0x04, 0x08}, /* 'r' */
    {0x48, 0x54, 0x54, 0x54, 0x24}, /* 's' */
    {0x04, 0x3F, 0x44, 0x40, 0x20}, /* 't' */
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, /* 'u' */
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, /* 'v' */
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, /* 'w' */
    {0x44, 0x28, 0x10, 0x28, 0x44}, /* 'x' */
    {0x1C, 0xA0, 0xA0, 0xA0, 0x7C}, /* 'y' */
    {0x44, 0x64, 0x54, 0x4C, 0x44}, /* 'z' */
    {0x00, 0x08, 0x36, 0x41, 0x00}, /* '{' */
    {0x00, 0x00, 0x7F, 0x00, 0x00}, /* '|' */
    {0x00, 0x41, 0x36, 0x08, 0x00}, /* '}' */
    {0x08, 0x04, 0x08, 0x10, 0x08}, /* '~' */
};
/* Every size of them comes from that one table: how many pixels each column and row gets, the gap after a letter, the
 * space. As high as the smooth size it stands in for, or a little less, and no wider than it can help. */
static const struct px_size { uint8_t c[5], r[8], gap, space; } px_size[FONTS] FONT_RO = {
    [FONT_HUGE]  = {{5, 5, 5, 5, 5}, {5, 5, 5, 5, 5, 5, 5, 5}, 5, 15},
    [FONT_BIG]   = {{3, 3, 3, 3, 3}, {3, 3, 3, 3, 3, 3, 3, 3}, 3, 9},
    [FONT_TITLE] = {{2, 2, 2, 2, 2}, {2, 2, 2, 2, 2, 2, 2, 2}, 2, 6},
    [FONT_BODY]  = {{2, 1, 2, 1, 2}, {2, 1, 2, 2, 2, 1, 2, 2}, 1, 4},
    [FONT_SMALL] = {{1, 1, 1, 1, 1}, {1, 2, 1, 1, 1, 2, 1, 1}, 1, 4},
    [FONT_TINY]  = {{1, 1, 1, 1, 1}, {1, 1, 1, 1, 1, 1, 1, 1}, 1, 3},
};
struct lcd_font lcd_fonts[FONTS] FONT_OCRAM;
uint8_t font_pixel FONT_OCRAM;
struct lcd_font font_sets[2][FONTS] FONT_OCRAM;         /* the smooth ones, the pixel ones */
static struct lcd_glyph made_g[FONTS][95] FONT_SDRAM;      /* [FONT_NOTE]: the smooth font_tiny's */
static uint8_t made_px[92 * 1024] FONT_SDRAM;
static uint8_t *made_at FONT_OCRAM;

/* the next pixel of a glyph being made, column by column */
static inline void put_cov(uint8_t *p, int *k, int a)
{
    if (*k & 1) p[*k >> 1] |= (uint8_t)(a << 4); else p[*k >> 1] = (uint8_t)a;
    ++*k;
}
/* the pixel letters in size f, their capitals where the smooth font's are (its line, so every place fits them) */
FONT_COLD static void make_pixel(int f)
{
    const struct lcd_font *s = &font_sets[0][f];
    const uint8_t *cw = px_size[f].c, *rh = px_size[f].r, *px = made_at;
    int cap = 0, k = 0;
    for (int r = 0; r < 7; r++) cap += rh[r];
    const int top = s->g['H' - 0x20].y0 + (s->g['H' - 0x20].h - cap) / 2;
    for (int i = 0; i < 95; i++) {
        const uint8_t *b = font5x7[i];
        struct lcd_glyph *g = &made_g[f][i];
        const int digit = i >= '0' - 0x20 && i <= '9' - 0x20;   /* (all as wide: a value doesn't move) */
        int c0 = 0, c1 = 4, r0 = 0, r1 = 7, all = b[0] | b[1] | b[2] | b[3] | b[4], w = 0, h = 0, y0 = top;
        if (!all) { *g = (struct lcd_glyph){0, 0, 0, 0, 0, px_size[f].space}; continue; }
        while (!digit && !b[c0]) c0++;
        while (!digit && !b[c1]) c1--;
        for (; !(all >> r0 & 1); r0++) y0 += rh[r0];
        while (!(all >> r1 & 1)) r1--;
        for (int c = c0; c <= c1; c++) w += cw[c];
        for (int r = r0; r <= r1; r++) h += rh[r];
        k = (k + 1) & ~1;
        *g = (struct lcd_glyph){(uint16_t)(k >> 1), (uint8_t)w, (uint8_t)h, 0, (int8_t)y0, (uint8_t)(w + px_size[f].gap)};
        for (int c = c0; c <= c1; c++)
            for (int x = 0; x < cw[c]; x++)
                for (int r = r0; r <= r1; r++)
                    for (int y = 0; y < rh[r]; y++) put_cov(made_at, &k, b[c] >> r & 1 ? 15 : 0);
    }
    made_at += (k + 1) >> 1;
    font_sets[1][f] = (struct lcd_font){made_g[f], px, s->height, (uint8_t)(top + cap), 1};
}
/* the smooth font_tiny: font_title at half its size */
FONT_COLD static void make_tiny(void)
{
    const struct lcd_font *s = &font_smooth[FONT_TITLE];
    struct lcd_glyph *t = made_g[FONT_NOTE];
    int k = 0;
    for (int i = 0; i < 95; i++) {
        const struct lcd_glyph *g = &s->g[i];
        const uint8_t *q = s->px + g->off;
        const int x0 = g->x0 >> 1, y0 = g->y0 >> 1, w = (g->x0 + g->w + 1) / 2 - x0, h = (g->y0 + g->h + 1) / 2 - y0;
        k = (k + 1) & ~1;
        t[i] = (struct lcd_glyph){(uint16_t)(k >> 1), (uint8_t)w, (uint8_t)h, (int8_t)x0, (int8_t)y0, (uint8_t)((g->adv + 1) / 2)};
        for (int x = 0; x < w; x++)
            for (int y = 0; y < h; y++) {
                int a = 0;
                for (int n = 0; n < 4; n++) {
                    int gx = 2 * (x0 + x) + (n & 1) - g->x0, gy = 2 * (y0 + y) + (n >> 1) - g->y0, m = gx * g->h + gy;
                    if (gx >= 0 && gx < g->w && gy >= 0 && gy < g->h) a += q[m >> 1] >> ((m & 1) * 4) & 15;
                }
                a = a * 5 / 16;                            /* (a little stronger: it is thin) */
                put_cov(made_px, &k, a > 15 ? 15 : a);
            }
    }
    made_at = made_px + ((k + 1) >> 1);
    font_sets[0][FONT_TINY] = (struct lcd_font){t, made_px, s->height / 2, s->base / 2, 1};
}
/* where each glyph's pixels start, two a byte: after those before it (tools/fontpack.py) */
static void font_offs(void)
{
    struct lcd_glyph *g = (struct lcd_glyph *)(void *)font_ram;
    for (int f = 0; f < FONT_TINY; f++)
        for (uint32_t i = 0, at = 0; i < 95u; i++, g++) { g->off = (uint16_t)at; at += ((uint32_t)g->w * g->h + 1u) / 2u; }
}
static void font_make(void)
{
    font_offs();
    for (int f = 0; f < FONT_TINY; f++) font_sets[0][f] = font_sets[1][f] = font_smooth[f];   /* (font_note: only smooth) */
    make_tiny();
    for (int f = FONT_HUGE; f < FONTS; f++) make_pixel(f);
}
void font_use(int pixel)
{
    if (pixel >= 0 && !font_ready) font_load();
    font_pixel = pixel > 0;
    for (int f = 0; f < FONTS; f++) if (pixel >= 0 || f < FONT_TINY) lcd_fonts[f] = pixel < 0 ? font_smooth[f] : font_sets[pixel > 0][f];
}
#ifndef __arm__
__attribute__((constructor)) static void font_start(void) { font_use(-1); }   /* (the pedal: main) */
#endif
/* The fonts, unpacked before the first text (~30 ms). */
uint8_t font_ready;
#ifdef FONT_LZ
#include "unlz.h"
void font_load(void)
{
    if (!res_ok() || unlz(font_z, sizeof font_z, font_ram, FONT_RAM) != FONT_RAM)
        for (int i = 0; i < FONT_RAM; i++) font_ram[i] = 0;   /* (the resource area is another build's: main says so) */
    else font_make();
    font_ready = 1;
}
#else
void font_load(void) { font_make(); font_ready = 1; }
#endif
/* They are stored column by column: the text's coverage first, then its pixels row by row. */
#define TEXT_H 128                             /* (the highest font: font_note, 121) */
#ifdef __arm__
__attribute__((section(".sdram"), aligned(8)))
#endif
static uint8_t text_cov[LCD_W * TEXT_H];
int lcd_text_aa(int x, int y, const char *s, uint16_t fg, uint16_t bg, const struct lcd_font *f)
{
    int w = lcd_text_width(s, f), h = f->height;
    int end = x + w, pen = x < 0 ? x : 0;      /* pen: the text's start relative to the clipped window */
    if (x < 0) { w += x; x = 0; }              /* (text starting off-screen is clipped, not shifted) */
    if (x + w > LCD_W) w = LCD_W - x;
    if (y < 0 || y + h > LCD_H || w <= 0 || h > TEXT_H) return end;
    uint16_t pal[16];
    text_pal(pal, fg, bg);
    for (int i = 0; i < w * h; i++) text_cov[i] = 0;
    for (; *s && pen < w; s++) {
        const struct lcd_glyph *g = glyph(f, *s);
        const uint8_t *q = font_glyph(f, g);
        for (int gx = 0, k = 0; gx < g->w; gx++) {
            int px = pen + g->x0 + gx;
            for (int gy = 0; gy < g->h; gy++, k++) {
                int a = q[k >> 1] >> ((k & 1) * 4) & 15, row = gy + g->y0;
                if (!a || px < 0 || px >= w || row < 0 || row >= h) continue;
                uint8_t *c = &text_cov[row * w + px];
                int t = *c + a;
                *c = (uint8_t)(t > 15 ? 15 : t);
            }
        }
        pen += g->adv;
    }
    lcd_window(x, y, w, h);
    for (int i = 0; i < w * h; i++) lcd_put(pal[text_cov[i]]);
    return end;
}
#else
/* a run-length coded glyph (tools/mkfont.py), read pixel by pixel in row order */
struct rl { const uint8_t *p; uint16_t done; uint8_t n, v; };
static inline int rl_get(struct rl *r)
{
    if (!r->n) {
        uint8_t b = *r->p++;
        if (b < 0x80) { r->v = b & 0x40 ? 15 : 0; r->n = (uint8_t)((b & 63) + 1); }
        else { r->v = b & 15; r->n = 1; }
    }
    r->n--;
    r->done++;
    return r->v;
}
#define RL_MAX 40                              /* characters drawn in an rle font (more are dropped) */

int lcd_text_aa(int x, int y, const char *s, uint16_t fg, uint16_t bg, const struct lcd_font *f)
{
    int w = lcd_text_width(s, f), h = f->height;
    int end = x + w, pen0 = x < 0 ? x : 0;     /* pen0: the text's start relative to the clipped window */
    if (x < 0) { w += x; x = 0; }              /* (text starting off-screen is clipped, not shifted) */
    if (x + w > LCD_W) w = LCD_W - x;
    if (y < 0 || y + h > LCD_H || w <= 0) return end;
    uint16_t pal[16];                          /* coverage 0..15 -> colour */
    text_pal(pal, fg, bg);
    lcd_window(x, y, w, h);
    uint8_t cov[LCD_W];
    struct rl rs[RL_MAX];
    if (f->rle)
        for (int k = 0; k < RL_MAX && s[k]; k++) { rs[k].p = PX(f) + glyph(f, s[k])->off; rs[k].n = 0; rs[k].done = 0; }
    for (int row = 0; row < h; row++) {
        for (int i = 0; i < w; i++) cov[i] = 0;
        int pen = pen0;
        for (const char *c = s; *c; c++) {
            const struct lcd_glyph *g = glyph(f, *c);
            int gy = row - g->y0;
            if (f->rle) {
                int k = (int)(c - s);
                if (k >= RL_MAX) break;
                if (gy >= 0 && gy < g->h) {
                    struct rl *r = &rs[k];
                    int target = gy * g->w;
                    while (r->done < target) rl_get(r);   /* (rows above the line: none in these fonts) */
                    for (int gx = 0; gx < g->w; gx++) {
                        int a = rl_get(r), px = pen + g->x0 + gx;
                        if (px < 0 || px >= w) continue;
                        int t = cov[px] + a;
                        cov[px] = (uint8_t)(t > 15 ? 15 : t);
                    }
                }
                pen += g->adv;
                continue;
            }
            if (gy >= 0 && gy < g->h) {
                const uint8_t *src = PX(f) + g->off + gy * ((g->w + 1) / 2);
                for (int gx = 0; gx < g->w; gx++) {
                    int px = pen + g->x0 + gx;
                    if (px < 0 || px >= w) continue;
                    int a = (src[gx >> 1] >> ((gx & 1) * 4)) & 15, t = cov[px] + a;
                    cov[px] = (uint8_t)(t > 15 ? 15 : t);
                }
            }
            pen += g->adv;
        }
        for (int i = 0; i < w; i++) lcd_put(pal[cov[i]]);
    }
    return end;
}
#endif
