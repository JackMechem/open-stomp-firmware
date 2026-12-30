/* ST7789V 320x240 (landscape) on the SEMC 8080/DBI bus. See analysis/display.md. */
#pragma once
#include <stdint.h>

#define LCD_W 320
#define LCD_H 240

#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
#define C_BLACK  RGB565(0, 0, 0)
#define C_WHITE  RGB565(255, 255, 255)
#define C_RED    RGB565(255, 0, 0)
#define C_GREEN  RGB565(0, 255, 0)
#define C_BLUE   RGB565(0, 0, 255)
#define C_YELLOW RGB565(255, 220, 0)
#define C_GREY   RGB565(110, 110, 110)

void lcd_init(void);
void lcd_fill(int x, int y, int w, int h, uint16_t color);
void lcd_char(int x, int y, char c, uint16_t fg, uint16_t bg, int scale);
void lcd_text(int x, int y, const char *s, uint16_t fg, uint16_t bg, int scale);

/* Anti-aliased text (fonts from tools/mkfont.py, drivers/font_data.h): 4-bit coverage blended between
 * fg and bg. y is the top of the line; the line is font->height pixels tall and fully painted. */
struct lcd_glyph { uint16_t off; uint8_t w, h; int8_t x0, y0; uint8_t adv; };
struct lcd_font { const struct lcd_glyph *g; const uint8_t *px; uint8_t height, base, rle; };   /* rle: tools/mkfont.py */
#ifdef OPENSTOMP_CUSTOM_HOME
/* The fonts in use: the smooth ones, or the same sizes in pixel letters (font_use; the New Interface's Font). */
enum font_id { FONT_NOTE, FONT_HUGE, FONT_BIG, FONT_TITLE, FONT_BODY, FONT_SMALL, FONT_TINY, FONTS };
extern struct lcd_font lcd_fonts[FONTS];
#define font_note  (lcd_fonts[FONT_NOTE])
#define font_huge  (lcd_fonts[FONT_HUGE])
#define font_big   (lcd_fonts[FONT_BIG])
#define font_title (lcd_fonts[FONT_TITLE])
#define font_body  (lcd_fonts[FONT_BODY])
#define font_small (lcd_fonts[FONT_SMALL])
#define font_tiny  (lcd_fonts[FONT_TINY])                  /* the New Interface's scales and marks */
extern const uint8_t font5x7[95][5];                       /* the pixel letters: columns, bit 0 the top, bit 7 below the line */
extern uint8_t font_pixel;                                 /* the pixel letters are in use */
void font_use(int pixel);                                  /* -1: at the start (the smooth ones, nothing unpacked) */
#else
extern const struct lcd_font font_note, font_huge, font_big, font_title, font_body, font_small;   /* font_note: A-G and "-" only (the tuner) */
#endif
int lcd_text_width(const char *s, const struct lcd_font *f);
int res_ok(void);              /* v48: the fonts' flash area is the one this app was built with (lcd_text.c) */
/* Returns the x after the text. */
int lcd_text_aa(int x, int y, const char *s, uint16_t fg, uint16_t bg, const struct lcd_font *f);
#ifdef OPENSTOMP_CUSTOM_HOME
extern uint8_t font_ready;                                 /* the fonts are unpacked (tools/fontpack.py) */
void font_load(void);
/* a glyph's coverages, column by column, two a byte (the first in the low half) */
static inline const uint8_t *font_glyph(const struct lcd_font *f, const struct lcd_glyph *g)
{
    if (!font_ready) font_load();
    return f->px + g->off;
}
#endif
/* the primitives under it: set the write window, then push its pixels row by row */
void lcd_window(int x, int y, int w, int h);
void lcd_put(uint16_t c);
void lcd_blit(int y, int h, const uint16_t *src);          /* h whole lines at once (src 4-byte aligned) */
/* Framebuffer mode: draw into a screen copy in SDRAM, then lcd_flush() sends only what changed (no visible
 * clearing). lcd_framebuffer_on returns 0 (and stays direct) if the SDRAM doesn't hold a test pattern. */
int lcd_framebuffer_on(void);
/* Sends what changed. With DMA (v35): starts the next run of changed bands if the last transfer is over and returns
 * at once; call it every main-loop pass. lcd_flush_sync sends everything before returning (CPU). */
void lcd_flush(void);
void lcd_flush_sync(void);
int lcd_idle(void);                 /* nothing left to send, no transfer going */
/* v64: screen mirroring (main.c 'fbsum' / 'fb', tools/osscreen.py), read-only. The framebuffer (0 in direct mode),
 * RGB565, LCD_W x LCD_H, rows top to bottom; and a checksum of one LCD_BAND-line band (0 if none). */
#define LCD_BAND 8
const volatile uint16_t *lcd_fb(void);
uint32_t lcd_band_sum(int band);
void lcd_set_whole(int on);         /* v44: drawing waits for a DMA send to end: whole frames (default on) */
void lcd_set_bright(int pct);       /* #104: 10..100 (default): the picture sent darker (framebuffer mode; not lcd_flush_sync) */
void lcd_set_dma(int on);           /* DMA used when it passed its start-up check (default on) */
void lcd_set_diff(int on);          /* write and send only pixels that change (default on) */
struct lcd_stats {
    int dma;                        /* 1: the DMA works, 0: not found (the CPU sends), -1: it failed and was dropped */
    uint32_t dma_fails, dma_px, cpu_px;      /* pixels sent, by DMA and by the CPU */
    uint32_t dma_cyc_max, cpu_cyc_max;       /* longest transfer (start to done) / CPU flush, in CPU cycles */
    uint32_t draw_waits, draw_wait_cyc_max;  /* v44: drawing waited for a transfer to end (it reads the framebuffer) */
};
extern struct lcd_stats lcd_st;
