/* Anti-aliased text on the LCD primitives (lcd_window / lcd_put), shared with the desktop preview. */
#include "lcd.h"
#ifdef __arm__
#define FONT_S2(n) ".res.font." #n                          /* (a section each: the linker drops a font nothing uses) */
#define FONT_S1(n) FONT_S2(n)
#define FONT_PX __attribute__((section(FONT_S1(__LINE__))))   /* v48: in flash, not ITCM (app.ld) */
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
/* The fonts, unpacked before the first text (~30 ms). */
uint8_t font_ready;
#ifdef FONT_LZ
#include "unlz.h"
void font_load(void)
{
    if (!res_ok() || unlz(font_z, sizeof font_z, font_ram, FONT_RAM) != FONT_RAM)
        for (int i = 0; i < FONT_RAM; i++) font_ram[i] = 0;   /* (the resource area is another build's: main says so) */
    font_ready = 1;
}
#else
void font_load(void) { font_ready = 1; }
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
