/* ST7789V on SEMC DBI (8080, 8-bit). Register values mirror what SORAN's update loader and
 * stock app program through NXP's SEMC_ConfigureDBI (analysis/display.md):
 *   CSX0 pin = DBI chip select, BR7 = 0x9C000000 / 1 MB, 8-bit port, burst 6,
 *   timings 1/1/35/35/70/100/10 ns at the boot program's 158.4 MHz SEMC clock.
 * The boot DCD leaves NXP's template windows valid: BR4 = NOR at 0x90000000/256 MB, which COVERS
 * 0x9C000000, so DBI accesses would decode as NOR (seen on hardware 2026-12-06: blank screen).
 * SORAN's firmware avoids this by resetting SEMC. We instead invalidate BR1..BR6 and BR8, which
 * matches the stock app's live state, and keep BR0 (the boot program's SDRAM at 0x80000000). */
#include "lcd.h"
#include "rt.h"
#include "font8x16.h"
#include "mem.h"

#define SEMC_BASE   0x402F0000u
#define SEMC_IOCR   REG32(SEMC_BASE + 0x04)
#define SEMC_BR(n)  REG32(SEMC_BASE + 0x10 + 4 * (n))
#define SEMC_BR7    SEMC_BR(7)
#define SEMC_DBICR0 REG32(SEMC_BASE + 0x80)
#define SEMC_DBICR1 REG32(SEMC_BASE + 0x84)
#define SEMC_IPCR1  REG32(SEMC_BASE + 0x94)
#define SEMC_IPCR2  REG32(SEMC_BASE + 0x98)

#define LCD_DATA8  (*(volatile uint8_t *)0x9C000000u)
#define LCD_DATA16 (*(volatile uint16_t *)0x9C000000u)
#define LCD_CMD    (*(volatile uint8_t *)0x9C020000u)   /* address bit 17 drives D/C low */

#define LCD_RST_PORT GPIO2_BASE
#define LCD_RST_BIT  12u

/* Framebuffer mode (lcd_framebuffer_on): the primitives draw into a copy of the screen in SDRAM (0x80000000, set
 * up by the boot program's DCD), and lcd_flush() sends what changed to the panel. Every pixel then goes from its old
 * value straight to its new one: no visible clearing before a redraw. Changes are tracked per 8-line band as an x
 * range. v35 (analysis/ui-speed.md): a pixel that already has its colour is not written or marked (lcd_set_diff),
 * so a redraw of the same thing sends nothing; and the bands can go to the panel by DMA, so the CPU (which the audio
 * interrupt leaves ~15 % of) doesn't wait on the panel's bus (lcd_set_dma). FB is volatile 16-bit: the SDRAM may be
 * Device memory (mem.h), where only aligned accesses work. */
#define FB        ((volatile uint16_t *)0x80000000u)
#define DIM       ((volatile uint16_t *)0x80040000u)      /* #104: what is sent when dimmed (the same 1 MB, past FB) */
#define BAND      LCD_BAND
#define NBANDS    (LCD_H / BAND)
static int fbm;                                          /* framebuffer mode on */
static int diff = 1;                                     /* write / mark only pixels that change */
static int16_t dx0[NBANDS], dx1[NBANDS];                 /* changed x range per band (dx0 > dx1: clean) */
static int wx, wy, ww, wh, wcol, wrow;                   /* lcd_window / lcd_put cursor in the framebuffer */
struct lcd_stats lcd_st;

static void mark(int x, int y, int w, int h)
{
    for (int b = y / BAND; b <= (y + h - 1) / BAND && b < NBANDS; b++) {
        if (dx0[b] > x) dx0[b] = (int16_t)x;
        if (dx1[b] < x + w - 1) dx1[b] = (int16_t)(x + w - 1);
    }
}
static inline void mark_row(int x0, int x1, int y)       /* x0..x1 changed on line y */
{
    int b = y / BAND;
    if (dx0[b] > x0) dx0[b] = (int16_t)x0;
    if (dx1[b] < x1) dx1[b] = (int16_t)x1;
}
static inline void px(int x, int y, uint16_t c)
{
    volatile uint16_t *q = FB + y * LCD_W + x;
    if (!diff) { *q = c; return; }                       /* (the caller marks) */
    if (*q != c) { *q = c; mark_row(x, x, y); }
}

/* ---- DMA (eDMA channel 0, software started, the TCD of NXP's reference manual) ---- */
#define CCM_CCGR5  REG32(0x400FC07Cu)                    /* CG3 (bits 7:6): eDMA clock */
#define DMA_BASE   0x400E8000u
#define DMA_CR     REG32(DMA_BASE + 0x00)
#define DMA_ES     REG32(DMA_BASE + 0x04)
#define DMA_CDNE   (*(volatile uint8_t *)(DMA_BASE + 0x1C))
#define DMA_CERR   (*(volatile uint8_t *)(DMA_BASE + 0x1E))
#define DMA_CH     0u
#define TCD        (DMA_BASE + 0x1000u + 32u * DMA_CH)
#define T_SADDR    REG32(TCD + 0x00)
#define T_SOFF     (*(volatile int16_t *)(TCD + 0x04))
#define T_ATTR     (*(volatile uint16_t *)(TCD + 0x06))
#define T_NBYTES   REG32(TCD + 0x08)
#define T_SLAST    REG32(TCD + 0x0C)
#define T_DADDR    REG32(TCD + 0x10)
#define T_DOFF     (*(volatile int16_t *)(TCD + 0x14))
#define T_CITER    (*(volatile uint16_t *)(TCD + 0x16))
#define T_DLAST    REG32(TCD + 0x18)
#define T_CSR      (*(volatile uint16_t *)(TCD + 0x1C))
#define T_BITER    (*(volatile uint16_t *)(TCD + 0x1E))
#define CSR_START  0x0001u
#define CSR_DONE   0x0080u
#define DMA_TIMEOUT (200u * CYCLES_PER_MS)               /* a whole screen takes ~20 ms */
static int dma_ok, dma_on = 1, dma_run;
static uint32_t dma_t0;

static void dma_go(uint32_t src, uint32_t dst, int16_t doff, uint32_t bytes)   /* 16-bit reads and writes */
{
    DMA_CDNE = DMA_CH;
    T_SADDR = src; T_SOFF = 2; T_ATTR = (1u << 8) | 1u;  /* SSIZE = DSIZE = 16 bits, no modulo */
    T_NBYTES = bytes; T_SLAST = 0;                       /* one minor loop: the whole transfer */
    T_DADDR = dst; T_DOFF = doff; T_DLAST = 0;
    T_CITER = 1; T_BITER = 1;
    __asm volatile("dsb" ::: "memory");
    T_CSR = CSR_START;
}
/* Is the eDMA there and working? Copy 32 bytes within the SDRAM (still Device memory: no cache in the way) and
 * compare. Under emulators without a DMA model the copy never happens: then the CPU sends, as before v35. */
static void dma_init(void)
{
    if (((CCM_CCGR5 >> 6) & 3u) != 3u) CCM_CCGR5 |= 3u << 6;
    volatile uint16_t *a = FB + LCD_W * LCD_H + 64, *b = a + 64;     /* past the screen */
    for (int i = 0; i < 16; i++) { a[i] = (uint16_t)(0xA5C3u ^ (unsigned)i * 0x1111u); b[i] = 0; }
    dma_go((uint32_t)a, (uint32_t)b, 2, 32);
    for (int i = 0; i < 200000 && !(T_CSR & CSR_DONE); i++) { }
    int ok = (T_CSR & CSR_DONE) && !(DMA_ES & 0x80000000u);
    for (int i = 0; i < 16 && ok; i++) ok = b[i] == (uint16_t)(0xA5C3u ^ (unsigned)i * 0x1111u);
    DMA_CDNE = DMA_CH;
    dma_ok = ok;
    lcd_st.dma = ok;
}
static void dma_fail(void)                               /* a transfer went wrong: the CPU sends from now on */
{
    DMA_CR |= 1u << 17;                                  /* CX: cancel what is going */
    for (int i = 0; i < 100000 && (DMA_CR & (1u << 17)); i++) { }
    DMA_CERR = DMA_CH;
    DMA_CDNE = DMA_CH;
    dma_ok = dma_run = 0;
    lcd_st.dma = -1;
    lcd_st.dma_fails++;
    mark(0, 0, LCD_W, LCD_H);                            /* and everything again */
}
/* 1 while a transfer is going (and checks on it) */
static int dma_busy(void)
{
    if (!dma_run) return 0;
    uint32_t el = DWT_CYCCNT - dma_t0;
    if (T_CSR & CSR_DONE) {
        dma_run = 0;
        if (el > lcd_st.dma_cyc_max) lcd_st.dma_cyc_max = el;
        return 0;
    }
    if ((DMA_ES & 0x80000000u) || el > DMA_TIMEOUT) dma_fail();
    return dma_run;
}

/* v44: the DMA reads the framebuffer while it sends, so drawing into it then put half-drawn rows on the panel
 * (fast knob turns: dark lines across the screen, the next frame's background fills sent before its contents). Every
 * primitive that writes the framebuffer first waits for a transfer in flight to end (~15 ms at most: a whole screen).
 * The rest of a frame's bands are sent after it is drawn, so the panel only gets whole frames. */
static int whole = 1;                                    /* (lcd_set_whole: off = as before v44, faster, half-drawn rows) */
static void fb_wait(void)
{
    if (!whole || !dma_run) return;
    uint32_t t0 = DWT_CYCCNT;
    while (dma_busy()) { }
    uint32_t el = DWT_CYCCNT - t0;
    lcd_st.draw_waits++;
    if (el > lcd_st.draw_wait_cyc_max) lcd_st.draw_wait_cyc_max = el;
}

static void cmd(uint8_t c) { LCD_CMD = c; }
static void dat(uint8_t d) { LCD_DATA8 = d; }

static void semc_dbi_init(void)
{
    for (int n = 1; n <= 8; n++)                        /* drop the DCD template windows */
        if (n != 7) SEMC_BR(n) = 0;
    SEMC_IOCR = (SEMC_IOCR & ~(7u << 3)) | (7u << 3);   /* MUX_CSX0 = DBI CSX */
    SEMC_BR7 = 0x9C000000u | (8u << 1) | 1u;            /* 1 MB window, valid */
    SEMC_DBICR0 = 0x60u;                                /* 8-bit port, burst length 6, col 0 */
    /* cycles at 158.4 MHz (6.33 ns): CES 1, CEH 1, WEL 6, WEH 6, REL 12, REH 16, CEITV 2;
     * each field holds cycles-1 */
    SEMC_DBICR1 = (0u << 0) | (0u << 4) | (5u << 8) | (5u << 12) | (11u << 16) | (15u << 22) | (1u << 28);
    SEMC_IPCR1 = 1u;
    SEMC_IPCR2 = 0xEu;
}

/* ST7789V init, byte-for-byte what SORAN's firmware sends. */
static const uint8_t init_seq[] = {
    /* cmd, n, data... */
    0x36, 1, 0x60,                    /* MADCTL: landscape */
    0x3A, 1, 0x05,                    /* COLMOD: RGB565 */
    0x21, 0,                          /* INVON */
    0xB0, 2, 0x00, 0xF8,              /* RAMCTRL */
    0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33,
    0xB7, 1, 0x35,
    0xB8, 3, 0x2F, 0x2B, 0x2F,
    0xBB, 1, 0x1A,
    0xC0, 1, 0x2C,
    0xC2, 1, 0x01,
    0xC3, 1, 0x0B,
    0xC4, 1, 0x20,
    0xC6, 1, 0xEF,
    0xD0, 2, 0xA4, 0xA1,
    0xE8, 1, 0x03,
    0xE9, 3, 0x0D, 0x12, 0x00,
    0xE0, 14, 0x00, 0x03, 0x07, 0x08, 0x07, 0x15, 0x2A, 0x44, 0x42, 0x0A, 0x17, 0x18, 0x25, 0x27,
    0xE1, 14, 0x00, 0x03, 0x08, 0x07, 0x07, 0x23, 0x2A, 0x43, 0x42, 0x09, 0x18, 0x17, 0x25, 0x27,
};

static void window(int x, int y, int w, int h)
{
    int x1 = x + w - 1, y1 = y + h - 1;
    cmd(0x2A); dat(x >> 8); dat(x); dat(x1 >> 8); dat(x1);
    cmd(0x2B); dat(y >> 8); dat(y); dat(y1 >> 8); dat(y1);
    cmd(0x2C);
}

void lcd_init(void)
{
    semc_dbi_init();
    led(LCD_RST_PORT, LCD_RST_BIT, 0);   /* reset pulse, as the stock app does */
    delay_ms(1);
    led(LCD_RST_PORT, LCD_RST_BIT, 1);
    delay_ms(20);
    cmd(0x11);                           /* sleep out */
    delay_ms(120);
    for (unsigned i = 0; i < sizeof init_seq; ) {
        cmd(init_seq[i]);
        unsigned n = init_seq[i + 1];
        for (unsigned k = 0; k < n; k++) dat(init_seq[i + 2 + k]);
        i += 2 + n;
    }
    lcd_fill(0, 0, LCD_W, LCD_H, C_BLACK);
    delay_ms(10);
    cmd(0x29);                           /* display on */
    delay_ms(50);
}

void lcd_fill(int x, int y, int w, int h, uint16_t color)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_W) w = LCD_W - x;
    if (y + h > LCD_H) h = LCD_H - y;
    if (w <= 0 || h <= 0) return;
    if (fbm) {
        fb_wait();
        if (!diff) {
            for (int r = 0; r < h; r++) {
                volatile uint16_t *p = FB + (y + r) * LCD_W + x;
                for (int i = 0; i < w; i++) p[i] = color;
            }
            mark(x, y, w, h);
            return;
        }
        for (int r = 0; r < h; r++) {                    /* only what changes; marked per line */
            volatile uint16_t *p = FB + (y + r) * LCD_W + x;
            int lo = -1, hi = -1;
            for (int i = 0; i < w; i++)
                if (p[i] != color) { p[i] = color; if (lo < 0) lo = i; hi = i; }
            if (lo >= 0) mark_row(x + lo, x + hi, y + r);
        }
        return;
    }
    window(x, y, w, h);
    for (int i = 0; i < w * h; i++) LCD_DATA16 = color;
}

void lcd_char(int x, int y, char c, uint16_t fg, uint16_t bg, int scale)
{
    if (x < 0 || y < 0 || x + 8 * scale > LCD_W || y + 16 * scale > LCD_H) return;   /* clip */
    if (c < 0x20 || c > 0x7E) c = '?';
    const uint8_t *g = font8x16[c - 0x20];
    if (fbm) {
        fb_wait();
        for (int row = 0; row < 16 * scale; row++)
            for (int col = 0; col < 8 * scale; col++)
                px(x + col, y + row, (g[row / scale] >> (7 - col / scale)) & 1 ? fg : bg);
        if (!diff) mark(x, y, 8 * scale, 16 * scale);
        return;
    }
    window(x, y, 8 * scale, 16 * scale);
    for (int row = 0; row < 16; row++)
        for (int sy = 0; sy < scale; sy++)
            for (int col = 0; col < 8; col++) {
                uint16_t px = (g[row] >> (7 - col)) & 1 ? fg : bg;
                for (int sx = 0; sx < scale; sx++) LCD_DATA16 = px;
            }
}

void lcd_text(int x, int y, const char *s, uint16_t fg, uint16_t bg, int scale)
{
    for (; *s; s++, x += 8 * scale) lcd_char(x, y, *s, fg, bg, scale);
}

/* primitives for lcd_text.c */
void lcd_window(int x, int y, int w, int h)
{
    if (!fbm) { window(x, y, w, h); return; }
    fb_wait();                                           /* (lcd_put follows: no transfer starts in between) */
    wx = x; wy = y; ww = w; wh = h; wcol = wrow = 0;
    if (w > 0 && h > 0 && !diff) mark(x, y, w, h);
}
void lcd_put(uint16_t c)
{
    if (!fbm) { LCD_DATA16 = c; return; }
    if (wrow < wh) px(wx + wcol, wy + wrow, c);
    if (++wcol == ww) { wcol = 0; wrow++; }
}

#ifdef OPENSTOMP_CUSTOM_HOME
void lcd_blit(int y, int h, const uint16_t *src)
{
    typedef uint32_t __attribute__((may_alias)) w32;
    if (!fbm) {
        window(0, y, LCD_W, h);
        for (int i = 0; i < h * LCD_W; i++) LCD_DATA16 = src[i];
        return;
    }
    fb_wait();
    volatile w32 *d = (volatile w32 *)(FB + y * LCD_W);
    const w32 *s = (const w32 *)(const void *)src;
    for (int n = h * LCD_W / 8; n; n--, d += 4, s += 4) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; }
    mark(0, y, LCD_W, h);
}
#endif

int lcd_framebuffer_on(void)
{
    /* the SDRAM must hold what is written: a pattern over the whole buffer, read back */
    for (int i = 0; i < LCD_W * LCD_H; i += 97) FB[i] = (uint16_t)(i * 2654435761u >> 16);
    for (int i = 0; i < LCD_W * LCD_H; i += 97) if (FB[i] != (uint16_t)(i * 2654435761u >> 16)) return 0;
    for (int i = 0; i < LCD_W * LCD_H; i++) FB[i] = C_BLACK;          /* the panel is black after lcd_init */
    for (int b = 0; b < NBANDS; b++) { dx0[b] = LCD_W; dx1[b] = -1; }
    fbm = 1;
    dma_init();
    return 1;
}

const volatile uint16_t *lcd_fb(void) { return fbm ? FB : 0; }
uint32_t lcd_band_sum(int band)                          /* FNV-1a over the band's 32-bit words (aligned reads) */
{
    if (!fbm || band < 0 || band >= NBANDS) return 0;
    const volatile uint32_t *w = (const volatile uint32_t *)(FB + band * BAND * LCD_W);
    uint32_t h = 2166136261u;
    for (int i = 0; i < BAND * LCD_W / 2; i++) h = (h ^ w[i]) * 16777619u;
    return h;
}

/* #104: Screen Brightness. The backlight has no control the firmware knows of, so the picture itself is darkened: lcd_flush
 * sends the changed bands from a darker copy (DIM), so the DMA still does the sending. The crash screen isn't dimmed. */
static int bright = 32;                                  /* 32: as drawn */
void lcd_set_bright(int pct)
{
    int b = pct >= 100 ? 32 : ((pct < 10 ? 10 : pct) * 32 + 50) / 100;
    if (b == bright) return;
    bright = b;
    if (fbm) mark(0, 0, LCD_W, LCD_H);
}
/* rows y0 .. y0 + h - 1 as sent */
static const volatile uint16_t *dimmed(int y0, int h)
{
    int at = y0 * LCD_W;
    if (bright == 32) return FB + at;
    uint32_t k = (uint32_t)bright;
    for (int i = at; i < at + h * LCD_W; i++) {          /* (green moved up: the three in one product, rounded) */
        uint32_t c = FB[i];
        c = (((c | c << 16) & 0x07E0F81Fu) * k + 0x02008010u) >> 5 & 0x07E0F81Fu;
        DIM[i] = (uint16_t)(c | c >> 16);
    }
    return DIM + at;
}

void lcd_set_diff(int on) { diff = on != 0; }
void lcd_set_whole(int on) { whole = on != 0; }
void lcd_set_dma(int on)
{
    on = on != 0;
    if (on == dma_on) return;
    while (dma_busy()) { }                                /* (bounded: a stuck transfer times out) */
    dma_on = on;
}
int lcd_idle(void)
{
    if (!fbm) return 1;
    if (dma_busy()) return 0;
    for (int b = 0; b < NBANDS; b++) if (dx0[b] <= dx1[b]) return 0;
    return 1;
}

/* By DMA: the next run of changed bands, whole lines (one contiguous piece of the framebuffer), if the last
 * transfer is over; returns at once. Called every main-loop pass, it keeps the panel up to date. */
static void flush_dma(void)
{
    if (dma_busy()) return;
    int b = 0;
    while (b < NBANDS && dx0[b] > dx1[b]) b++;
    if (b == NBANDS) return;
    int e = b;
    while (e + 1 < NBANDS && dx0[e + 1] <= dx1[e + 1]) e++;
    for (int k = b; k <= e; k++) { dx0[k] = LCD_W; dx1[k] = -1; }
    int y0 = b * BAND, h = (e - b + 1) * BAND;
    const volatile uint16_t *src = dimmed(y0, h);
    dcache_clean(src, (uint32_t)(h * LCD_W * 2));      /* the DMA reads the SDRAM, not the cache */
    window(0, y0, LCD_W, h);
    dma_t0 = DWT_CYCCNT;
    dma_run = 1;
    dma_go((uint32_t)src, 0x9C000000u, 0, (uint32_t)(h * LCD_W * 2));
    lcd_st.dma_px += (uint32_t)(h * LCD_W);
}

static void flush_cpu(int dim)
{
    uint32_t t0 = DWT_CYCCNT;
    for (int b = 0; b < NBANDS; ) {
        if (dx0[b] > dx1[b]) { b++; continue; }
        int e = b, x0 = dx0[b], x1 = dx1[b];             /* neighbouring changed bands: one window */
        while (e + 1 < NBANDS && dx0[e + 1] <= dx1[e + 1]) {
            e++;
            if (dx0[e] < x0) x0 = dx0[e];
            if (dx1[e] > x1) x1 = dx1[e];
        }
        int y0 = b * BAND, h = (e - b + 1) * BAND, w = x1 - x0 + 1;
        window(x0, y0, w, h);
        const volatile uint16_t *src = dim ? dimmed(y0, h) : FB + y0 * LCD_W;
        for (int r = 0; r < h; r++) {
            const volatile uint16_t *p = src + r * LCD_W + x0;
            for (int i = 0; i < w; i++) LCD_DATA16 = p[i];
        }
        for (int k = b; k <= e; k++) { dx0[k] = LCD_W; dx1[k] = -1; }
        lcd_st.cpu_px += (uint32_t)(w * h);
        b = e + 1;
    }
    uint32_t el = DWT_CYCCNT - t0;
    if (el > lcd_st.cpu_cyc_max) lcd_st.cpu_cyc_max = el;
}

void lcd_flush(void)
{
    if (!fbm) return;
    if (dma_ok && dma_on) flush_dma();
    else flush_cpu(1);
}

/* everything, before returning (start-up, a crash screen; also from an interrupt): the CPU sends */
void lcd_flush_sync(void)
{
    if (!fbm) return;
    while (dma_busy()) { }
    flush_cpu(0);
}
