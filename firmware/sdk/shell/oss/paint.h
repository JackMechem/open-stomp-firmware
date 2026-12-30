/* Open Stomp shell SDK: boxes, colours and the canvas (shapes). Included by oss/shell.h.
 *
 * Only what changed is painted, without the shell doing anything for it. The screen is a grid of cells (32 x 8 pixels). A
 * draw runs the shell's function twice: first nothing is painted, every drawing call only adds itself (what, where, its
 * colours, its text) to the sums of the cells it covers; then it runs again for the areas whose sums aren't the last
 * draw's, painting inside them only. So a picture must depend on the description and the settings alone, and every
 * drawing call goes through the canvas. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../osshell_abi.h"

namespace oss {

/* ---- boxes ------------------------------------------------------------------------------------------------------- */
struct Box {
    int x, y, w, h;
    constexpr int right() const { return x + w; }
    constexpr int bottom() const { return y + h; }
    constexpr float cx() const { return (float)x + (float)w * 0.5f; }
    constexpr float cy() const { return (float)y + (float)h * 0.5f; }
    constexpr Box inset(int d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    constexpr Box inset(int dx, int dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    constexpr Box moved(int dx, int dy) const { return {x + dx, y + dy, w, h}; }
    /* take a strip off one side (and `gap` pixels more): the strip; this box is what is left */
    Box cut_top(int n, int gap = 0) { Box b{x, y, w, n}; y += n + gap; h -= n + gap; return b; }
    Box cut_bottom(int n, int gap = 0) { Box b{x, y + h - n, w, n}; h -= n + gap; return b; }
    Box cut_left(int n, int gap = 0) { Box b{x, y, n, h}; x += n + gap; w -= n + gap; return b; }
    Box cut_right(int n, int gap = 0) { Box b{x + w - n, y, n, h}; w -= n + gap; return b; }
    /* the i-th of n equal columns / rows, or of cols x rows cells, `gap` pixels apart (they fill the box exactly) */
    constexpr Box col(int i, int n, int gap = 0) const
    {
        int a = (w + gap) * i / n, b = (w + gap) * (i + 1) / n - gap;
        return {x + a, y, b - a, h};
    }
    constexpr Box row(int i, int n, int gap = 0) const
    {
        int a = (h + gap) * i / n, b = (h + gap) * (i + 1) / n - gap;
        return {x, y + a, w, b - a};
    }
    constexpr Box cell(int i, int cols, int rows, int gap = 0) const { return row(i / cols, rows, gap).col(i % cols, cols, gap); }
    constexpr Box middle(int bw, int bh) const { return {x + (w - bw) / 2, y + (h - bh) / 2, bw, bh}; }
};
constexpr Box SCREEN{0, 0, OSS_W, OSS_H};

/* ---- colours ------------------------------------------------------------------------------------------------------ */
using Color = uint16_t;
constexpr Color rgb(uint32_t v) { return (Color)((v >> 8 & 0xF800u) | (v >> 5 & 0x07E0u) | (v >> 3 & 0x1Fu)); }   /* 0xRRGGBB */
/* a with t / 256 of b in it */
inline Color mix(Color a, Color b, int t)
{
    const uint32_t m = 0x07E0F81Fu, x = (a | (uint32_t)a << 16) & m, y = (b | (uint32_t)b << 16) & m;
    const uint32_t k = ((uint32_t)(t < 0 ? 0 : t > 256 ? 256 : t) + 4u) >> 3, r = (x * (32u - k) + y * k) >> 5 & m;
    return (Color)(r | r >> 16);
}
inline float brightness(Color c)                           /* 0 black .. 1 white, as the eye sees it */
{
    float r = (float)(c >> 11) / 31.0f, g = (float)(c >> 5 & 63) / 63.0f, b = (float)(c & 31) / 31.0f;
    return 0.21f * r * r + 0.72f * g * g + 0.07f * b * b;
}
inline float contrast(Color a, Color b)                    /* 1 the same .. 21 black on white; text wants 4.5 */
{
    float x = brightness(a) + 0.05f, y = brightness(b) + 0.05f;
    return x > y ? x / y : y / x;
}
inline bool vivid(Color c)                                 /* a colour, not a grey: a footswitch's light that is on */
{
    const int r = c >> 11, g = c >> 6 & 31, b = c & 31, hi = r > g ? r > b ? r : b : g > b ? g : b, lo = r < g ? r < b ? r : b : g < b ? g : b;
    return hi - lo > 8;
}
inline Color ink_on(Color bg) { return brightness(bg) > 0.3f ? rgb(0x101010) : rgb(0xFFFFFF); }   /* black or white text */
/* c, made lighter or darker until it can be read on bg */
inline Color readable(Color c, Color bg, float want = 4.5f)
{
    const Color to = brightness(bg) > 0.3f ? 0 : 0xFFFF;
    Color o = c;
    for (int i = 1; i <= 8 && contrast(o, bg) < want; i++) o = mix(c, to, 32 * i);
    return o;
}

/* The colours in use: the pedal's own (Settings > Theme), or what the shell's theme() makes of them */
struct Theme : oss_theme {
    bool light() const { return flags & 1u; }
};
/* bg the ground, panel a card, sel a selected card, accent, text, dim (less important text), off (what is switched off),
 * track (the empty part of a bar), good, warn, bad: all 0xRRGGBB */
constexpr Theme make_theme(bool light, uint32_t bg, uint32_t panel, uint32_t sel, uint32_t accent, uint32_t text, uint32_t dim,
                           uint32_t off, uint32_t track, uint32_t good = 0x22C55E, uint32_t warn = 0xF59E0B, uint32_t bad = 0xF85A5A)
{
    return Theme{{rgb(bg), rgb(panel), rgb(sel), rgb(accent), rgb(text), rgb(dim), rgb(off), rgb(track), (uint16_t)(light ? 1 : 0),
                  rgb(good), rgb(warn), rgb(bad)}};
}

/* ---- small maths -------------------------------------------------------------------------------------------------- */
inline float root(float v) { return v > 0.0f ? __builtin_sqrtf(v) : 0.0f; }     /* (one instruction on the pedal) */
inline int lowest(float v) { int i = (int)v; return (float)i > v ? i - 1 : i; }
/* where an angle points: degrees, 0 up, clockwise */
inline void direction(float deg, float &x, float &y)
{
    while (deg >= 180.0f) deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    float a = deg > 90.0f ? 180.0f - deg : deg < -90.0f ? -180.0f - deg : deg, r = a * 0.0174532925f, q = r * r;
    x = r * (1.0f + q * (-0.16666667f + q * (0.00833333f + q * (-0.000198413f + q * 0.0000027557f))));
    y = -(1.0f + q * (-0.5f + q * (0.04166667f + q * (-0.00138889f + q * 0.0000248016f))));
    if (a != deg) y = -y;
}

namespace detail {
typedef uint32_t __attribute__((may_alias)) px2;
constexpr int COLS = 10, CELL_W = OSS_W / COLS;
struct Sums { uint32_t c[OSS_NBANDS][COLS]; };
inline uint32_t add(uint32_t h, uint32_t v) { h = (h ^ v) * 0x9E3779B1u; return h ^ h >> 15; }
inline uint32_t sum() { return 0x811C9DC5u; }
template <class... T> uint32_t sum(uint32_t v, T... more) { return add(sum((uint32_t)more...), v); }
inline uint32_t bits(float f) { union { float f; uint32_t u; } v = {f}; return v.u; }
}  // namespace detail

#ifdef OSS_LINT                                            /* (tools/osshell.py preview: what it reports) */
void lint_text(int x, int y, int w, int h, const char *s, bool cut);
void lint_cover(int x, int y, int w, int h);
#endif

enum Font { Small = OSS_FONT_SMALL, Body, Title, Big, Huge, Note };
enum Align { Left = 0, Middle = 1, Right = 2 };

/* ---- the canvas ----------------------------------------------------------------------------------------------------- */
class Canvas {
public:
    Theme t{};                                             /* the colours in use */
    const oss_head &head;                                  /* what every screen shows: battery, tempo, message ... */

    /* a block's colour (oss_block.color, oss_page.color) as it can be read on a card, and a card tinted with it: right with
     * any theme (the blocks' own .bg is made for the pedal's) */
    Color on_card(Color c) const { return readable(c, t.panel, 3.0f); }
    Color tint(Color c) const { return mix(t.panel, c, 48); }

    /* shapes; r: how round the corners are (0: square) */
    void fill(Box b, Color c) { if (gate(b, detail::sum(1, c))) covered(b), r_fill(b.x, b.y, b.w, b.h, c); }
    void round(Box b, int r, Color c) { if (gate(b, detail::sum(2, (uint32_t)r, c, place(b)))) covered(b), r_round(b, r, c); }
    /* a frame `thick` pixels wide, inside b; `inner` is what it holds (so its inside is painted too) */
    void frame(Box b, int r, int thick, Color c, Color inner)
    {
        if (!gate(b, detail::sum(3, (uint32_t)r, (uint32_t)thick, c, inner, place(b)))) return;
        covered(b);
        r_round(b, r, c);
        r_round(b.inset(thick), r > thick ? r - thick : 0, inner);
    }
    void fade(Box b, Color top, Color bottom)              /* from top to bottom */
    {
        if (!gate(b, detail::sum(4, top, bottom, place(b)))) return;
        covered(b);
        for (int i = 0; i < b.h; i++) r_fill(b.x, b.y + i, b.w, 1, mix(top, bottom, i * 256 / (b.h > 1 ? b.h - 1 : 1)));
    }
    void shade(Box b, Color c, int t256)                   /* what is there, with t256 / 256 of c in it */
    {
        if (!gate(b, detail::sum(5, c, (uint32_t)t256))) return;
        int x0 = b.x > cx0 ? b.x : cx0, x1 = b.right() < cx1 ? b.right() : cx1;
        for (int y = b.y > cy0 ? b.y : cy0; y < b.bottom() && y < cy1; y++) {
            uint16_t *p = fb + y * OSS_W + x0;
            for (int x = x0; x < x1; x++, p++) *p = mix(*p, c, t256);
        }
    }
    /* round shapes: the centre and radius in pixels, halves allowed (Box::cx, cy) */
    void disc(float x, float y, float r, Color c)
    {
        if (gate(around(x, y, r), detail::sum(6, detail::bits(x), detail::bits(y), detail::bits(r), c))) r_disc(x, y, r, c);
    }
    /* a ring `thick` wide inside radius r; from .. to: degrees, 0 up, clockwise (from < to) */
    void ring(float x, float y, float r, float thick, Color c, float from = 0.0f, float to = 360.0f)
    {
        if (gate(around(x, y, r), detail::sum(7, detail::bits(x), detail::bits(y), detail::bits(r), detail::bits(thick),
                                              detail::bits(from), detail::bits(to), c))) r_ring(x, y, r, thick, c, from, to);
    }
    void line(float x0, float y0, float x1, float y1, float thick, Color c)    /* with round ends */
    {
        const float r = thick * 0.5f, l = x0 < x1 ? x0 : x1, u = y0 < y1 ? y0 : y1;
        Box b{lowest(l - r) - 1, lowest(u - r) - 1, 0, 0};
        b.w = lowest((x0 < x1 ? x1 : x0) + r) + 2 - b.x; b.h = lowest((y0 < y1 ? y1 : y0) + r) + 2 - b.y;
        if (gate(b, detail::sum(8, detail::bits(x0), detail::bits(y0), detail::bits(x1), detail::bits(y1), detail::bits(thick), c)))
            r_line(x0, y0, x1, y1, thick, c);
    }
    void triangle(Box b, Color c, bool left = false)       /* pointing right (or left), filling b */
    {
        if (gate(b, detail::sum(9, c, left, place(b)))) r_tri(b, c, left);
    }
    /* a curve through n heights (screen lines), `step` pixels apart from x on; under: also filled down to line `floor` */
    void curve(int x, const int16_t *y, int n, int step, float thick, Color c, Box in, bool under = false, int floor = 0, Color uc = 0);
    /* w x h pixels, row by row (RGB565); changed in place: another `version` */
    void image(int x, int y, int w, int h, const uint16_t *px, uint32_t version = 0)
    {
        if (!gate({x, y, w, h}, detail::sum(11, (uint32_t)(uintptr_t)px, version, (uint32_t)x, (uint32_t)y))) return;
        covered({x, y, w, h});
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) if (inside(x + i, y + j)) fb[(y + j) * OSS_W + x + i] = px[j * w + i];
    }

    /* ---- text (oss/text.h) */
    int width(const char *s, Font f) const { return width_n(s, len(s), f); }
    int height(Font f) const { return pick(f).height; }
    /* one line in b: at its left, middle or right, its capitals in the middle of its height; too long: cut with "..." */
    void text(Box b, const char *s, Font f, Color c, Align a = Left);
    /* the largest font from `most` down to `least` that fits b, over at most `lines` lines; cut if none does */
    void fit(Box b, const char *s, Font most, Color c, Align a = Left, int lines = 1, Font least = Small);
    /* as many lines of f as fit b, from its top, broken at spaces */
    void para(Box b, const char *s, Font f, Color c, Align a = Left);
    Font fitting(int w, int h, const char *s, Font most, int lines = 1, Font least = Small) const;   /* what fit would use */

    /* ---- controls (oss/widgets.h) */
    void dial(Box b, int pct, int pct0, Color c);          /* 270 degrees; lit from pct0 to pct, as an oss_param's */
    void bar(Box b, int pct, int pct0, Color c);
    void meter(Box b, oss_meter m);                        /* a level: along b's longer side */
    void scrollbar(Box b, int first, int shown, int total);
    void icon(Box b, int kind, Color c);                   /* enum oss_icon, square */
    void battery(Box b, Color c);                          /* the head's: about 24 x 12 */
    void menu_button(Box b);                               /* the Tiny Stomp's menu (OSS_F_MENU_ICON; lit when the knob is on it) */
    void back_button(Box b);
    void nav(Box &b, int w = 24, int gap = 5, bool back = true);   /* every screen but Home: the menu and Back buttons this
                                                              pedal has, cut from b's left; each lit while the knob is on it */
    int status(Box b, Color c);                            /* right to left in b: battery, USB, Bluetooth, pedal, load: how wide it is */
    /* a block's share of the DSP (oss_block.dsp, oss_page.dsp: tenths of a %) as text: "12%", "2.4%"; "" for 0. o: 8 or more */
    void percent(char *o, int tenths) const
    {
        *o = 0;
        if (tenths <= 0) return;
        number(o, tenths < 100 ? tenths / 10 : (tenths + 5) / 10);
        while (*o) o++;
        if (tenths < 100) { *o++ = '.'; *o++ = (char)('0' + tenths % 10); }
        *o++ = '%'; *o = 0;
    }
    void number(char *o, int v, int digits = 1) const      /* v in at least so many digits */
    {
        char d[12];
        int n = 0;
        uint32_t u = (uint32_t)(v < 0 ? -v : v);
        do { d[n++] = (char)('0' + u % 10); u /= 10; } while (u || n < digits);
        if (v < 0) *o++ = '-';
        while (n) *o++ = d[--n];
        *o = 0;
    }

    Canvas(uint16_t *fb_, const oss_font *fonts, const oss_head &h) : head(h), fb(fb_), font(fonts) {}

    /* ---- the runner's (oss/shell.h) */
    void darken()                                          /* everything so far at half its brightness */
    {
        if (!gate(SCREEN, detail::sum(20))) return;
        covered(SCREEN);
        for (int y = cy0; y < cy1; y++) {                  /* (the areas painted start and end at whole cells) */
            detail::px2 *p = (detail::px2 *)(void *)(fb + y * OSS_W + cx0);
            for (int n = (cx1 - cx0) / 2; n; n--, p++) *p = *p >> 1 & 0x7BEF7BEFu;
        }
    }
    void pass(detail::Sums *s, bool paint, Box clip)       /* s: add up the calls; paint: inside clip */
    {
        sums = s; painting = paint;
        cx0 = clip.x; cy0 = clip.y; cx1 = clip.right(); cy1 = clip.bottom();
    }

private:
    uint16_t *fb;
    const oss_font *font;
    detail::Sums *sums = nullptr;
    bool painting = false;
    int cx0 = 0, cy0 = 0, cx1 = OSS_W, cy1 = OSS_H;        /* the area being painted */

    static Box around(float x, float y, float r)
    {
        int l = lowest(x - r) - 1, u = lowest(y - r) - 1;
        return {l, u, lowest(x + r) + 2 - l, lowest(y + r) + 2 - u};
    }
    static uint32_t place(Box b) { return detail::sum((uint32_t)b.x, (uint32_t)b.y, (uint32_t)b.w, (uint32_t)b.h); }
    static void covered(Box b)
    {
#ifdef OSS_LINT
        lint_cover(b.x, b.y, b.w, b.h);
#endif
        (void)b;
    }
    /* a call that covers b, summed up as k: whether to paint it now */
    bool gate(Box b, uint32_t k)
    {
        int x0 = b.x < 0 ? 0 : b.x, y0 = b.y < 0 ? 0 : b.y, x1 = b.right() > OSS_W ? OSS_W : b.right(),
            y1 = b.bottom() > OSS_H ? OSS_H : b.bottom();
        if (x0 >= x1 || y0 >= y1) return false;
        if (sums) {
            k = detail::add(detail::add(k, (uint32_t)(x0 << 16 | x1)), (uint32_t)(y0 << 16 | y1));
            for (int r = y0 / OSS_BAND; r <= (y1 - 1) / OSS_BAND; r++)
                for (int c = x0 / detail::CELL_W; c <= (x1 - 1) / detail::CELL_W; c++) sums->c[r][c] = detail::add(sums->c[r][c], k);
        }
        return painting && x0 < cx1 && x1 > cx0 && y0 < cy1 && y1 > cy0;
    }

    /* ---- the pixels: all inside cx0 .. cx1, cy0 .. cy1 */
    bool inside(int x, int y) const { return x >= cx0 && x < cx1 && y >= cy0 && y < cy1; }
    void blend(int x, int y, Color c, float a)             /* a: how much of the pixel it covers */
    {
        if (a <= 0.0f || !inside(x, y)) return;
        uint16_t *p = fb + y * OSS_W + x;
        *p = a >= 1.0f ? c : mix(*p, c, (int)(a * 256.0f));
    }
    void r_fill(int x, int y, int w, int h, Color c)
    {
        int x1 = x + w, y1 = y + h;
        if (x < cx0) x = cx0;
        if (y < cy0) y = cy0;
        if (x1 > cx1) x1 = cx1;
        if (y1 > cy1) y1 = cy1;
        if (x >= x1) return;
        const uint32_t cc = c | (uint32_t)c << 16;
        for (; y < y1; y++) {
            uint16_t *p = fb + y * OSS_W + x;
            int n = x1 - x;
            if ((uintptr_t)p & 2u) { *p++ = c; n--; }
            detail::px2 *q = (detail::px2 *)(void *)p;
            for (; n >= 8; n -= 8, q += 4) q[0] = q[1] = q[2] = q[3] = cc;
            for (; n >= 2; n -= 2) *q++ = cc;
            if (n) *(uint16_t *)(void *)q = c;
        }
    }
    void r_round(Box b, int r, Color c)
    {
        if (b.w <= 0 || b.h <= 0) return;
        const int m = (b.w < b.h ? b.w : b.h) / 2;
        if (r > m) r = m;
        r_fill(b.x, b.y + r, b.w, b.h - 2 * r, c);
        for (int i = 0; i < r; i++) {
            const int u = b.y + i, d = b.bottom() - 1 - i;
            const bool up = u >= cy0 && u < cy1, down = d >= cy0 && d < cy1;
            if (!up && !down) continue;
            const float dy = (float)(r - i) - 0.5f;
            int k = 0;
            for (; k < r; k++) {
                const float dx = (float)(r - k) - 0.5f, a = (float)r + 0.5f - root(dx * dx + dy * dy);
                if (a >= 1.0f) break;
                if (a <= 0.0f) continue;
                if (up) { blend(b.x + k, u, c, a); blend(b.right() - 1 - k, u, c, a); }
                if (down) { blend(b.x + k, d, c, a); blend(b.right() - 1 - k, d, c, a); }
            }
            r_fill(b.x + k, u, b.w - 2 * k, 1, c);
            if (d != u) r_fill(b.x + k, d, b.w - 2 * k, 1, c);
        }
    }
    void r_disc(float x, float y, float r, Color c)
    {
        const float o = r + 0.5f, in = r - 0.5f;
        for (int j = lowest(y - o); (float)j < y + o; j++) {
            if (j < cy0 || j >= cy1) continue;
            const float dy = (float)j + 0.5f - y, s = o * o - dy * dy;
            if (s <= 0.0f) continue;
            const float xo = root(s), full = in > 0.0f ? root(in * in - dy * dy) : 0.0f;   /* (the part wholly inside) */
            const int a = lowest(x - xo), e = lowest(x + xo) + 1;
            int l = full > 0.0f ? lowest(x - full + 0.5f) : e, m = full > 0.0f ? lowest(x + full + 0.5f) : e;
            if (m <= l) l = m = e;
            for (int i = a; i < e; i++) {
                if (i == l) { r_fill(l, j, m - l, 1, c); i = m; if (i >= e) break; }
                const float dx = (float)i + 0.5f - x;
                blend(i, j, c, o - root(dx * dx + dy * dy));
            }
        }
    }
    void r_ring(float x, float y, float r, float thick, Color c, float from, float to)
    {
        const float o = r + 0.5f, in = r - thick - 0.5f, sweep = to - from;
        float ax = 0, ay = 0, bx = 0, by = 0;
        if (sweep <= 0.0f) return;
        if (sweep < 360.0f) { direction(from, ax, ay); direction(to, bx, by); }
        for (int j = lowest(y - o); (float)j < y + o; j++) {
            if (j < cy0 || j >= cy1) continue;
            const float dy = (float)j + 0.5f - y, s = o * o - dy * dy;
            if (s <= 0.0f) continue;
            const float xo = root(s), xi = in > 0.0f ? root(in * in - dy * dy) : 0.0f;
            const int e = lowest(x + xo) + 1, hole = xi > 1.0f ? lowest(x - xi) + 1 : e, after = xi > 1.0f ? lowest(x + xi) : e;
            for (int i = lowest(x - xo); i < e; i++) {
                if (i == hole && after > hole) i = after;
                const float dx = (float)i + 0.5f - x, d = root(dx * dx + dy * dy);
                float a = o - d;
                if (d - in < a) a = d - in;
                if (a <= 0.0f) continue;
                if (sweep < 360.0f) {                      /* (how far past the first edge, how far before the second) */
                    const float p = ax * dy - ay * dx + 0.5f, q = dx * by - dy * bx + 0.5f;
                    const float k = sweep <= 180.0f ? (p < q ? p : q) : (p > q ? p : q);
                    if (k < a) a = k;
                }
                blend(i, j, c, a);
            }
        }
    }
    void r_line(float x0, float y0, float x1, float y1, float thick, Color c)
    {
        if (y1 < y0) { float s = y0; y0 = y1; y1 = s; s = x0; x0 = x1; x1 = s; }
        const float h = thick * 0.5f + 0.5f, dx = x1 - x0, dy = y1 - y0, n = dx * dx + dy * dy, l = root(n);
        const float lo = (x0 < x1 ? x0 : x1) - h, hi = (x0 < x1 ? x1 : x0) + h, one = n > 0.0f ? 1.0f / n : 0.0f;
        for (int j = lowest(y0 - h); (float)j < y1 + h; j++) {
            if (j < cy0 || j >= cy1) continue;
            const float v = (float)j + 0.5f - y0;
            float a = lo, b = hi;
            if (dy > 0.5f) {                               /* (only near where it crosses this line of pixels) */
                const float m = x0 + v * dx / dy, w = (h + 1.0f) * l / dy;
                if (m - w > a) a = m - w;
                if (m + w < b) b = m + w;
            }
            for (int i = lowest(a); (float)i < b; i++) {
                const float u = (float)i + 0.5f - x0;
                float k = (u * dx + v * dy) * one;
                k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
                const float ex = u - k * dx, ey = v - k * dy;
                blend(i, j, c, h - root(ex * ex + ey * ey));
            }
        }
    }
    void r_tri(Box b, Color c, bool left)
    {
        const float hh = (float)b.h * 0.5f, sl = root((float)(b.w * b.w) + hh * hh), nx = hh / sl, ny = (float)b.w / sl;
        for (int j = 0; j < b.h; j++) {
            const float v = (float)j + 0.5f - hh, av = v < 0.0f ? -v : v;
            for (int i = 0; i < b.w; i++) {
                const float a = ((float)b.w - (float)i - 0.5f) * nx - av * ny + 0.5f;   /* (from the slanted side) */
                blend(left ? b.right() - 1 - i : b.x + i, b.y + j, c, a);
            }
        }
    }

    /* ---- text */
    const oss_font &pick(Font f) const                     /* f, or the next smaller one this pedal has */
    {
        int i = (int)f;
        while (i > 0 && !font[i].px) i--;
        return font[i];
    }
    static const oss_glyph &glyph(const oss_font &f, char c) { return f.g[(c < 0x20 || c > 0x7E ? '?' : c) - 0x20]; }
    static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }
    int width_n(const char *s, int n, Font f) const
    {
        const oss_font &F = pick(f);
        int w = 0;
        if (F.px) for (int i = 0; i < n; i++) w += glyph(F, s[i]).adv;
        return w;
    }
    static const oss_glyph &cap(const oss_font &F) { const oss_glyph &h = F.g['H' - 0x20]; return h.h ? h : F.g['A' - 0x20]; }   /* (Note has no H) */
    static int cap_top(const oss_font &F) { return cap(F).y0; }
    static int cap_height(const oss_font &F) { return cap(F).h; }
    int breaks(const char *s, Font f, int w, int max, int *at, int *n) const;   /* its lines: how many (max + 1: more) */
    void line_at(Box b, int top, const char *s, int n, Font f, Color c, Align a, bool dots);
    int r_text(const oss_font &F, int x, int top, const char *s, int n, Color c);
    void r_icon(float x, float y, float s, int kind, Color c);
};

inline void Canvas::curve(int x, const int16_t *y, int n, int step, float thick, Color c, Box in, bool under, int floor, Color uc)
{
    uint32_t k = detail::sum(10, (uint32_t)x, (uint32_t)n, (uint32_t)step, detail::bits(thick), c, under, (uint32_t)floor, uc);
    for (int i = 0; i < n; i++) k = detail::add(k, (uint32_t)(uint16_t)y[i]);
    if (n < 2 || !gate(in, k)) return;
    for (int i = 0; i < (n - 1) * step; i++) {
        const int px = x + i, s = i / step;
        if (px < cx0 || px >= cx1 || px < in.x || px >= in.right()) continue;
        const float d = (float)(y[s + 1] - y[s]) / (float)step, m = (float)y[s] + d * ((float)(i - s * step) + 0.5f) + 0.5f;
        const float h = thick * 0.5f * root(1.0f + d * d);
        const int a = lowest(m - h);
        if (under) {
            int u = lowest(m), v = floor < in.bottom() ? floor : in.bottom();
            if (u < in.y) u = in.y;
            r_fill(px, u, 1, v - u, uc);
        }
        for (int j = a < in.y ? in.y : a; (float)j < m + h && j < in.bottom(); j++) {
            float p = (float)j + 1.0f - (m - h), q = m + h - (float)j;
            blend(px, j, c, p < q ? p : q);
        }
    }
}

}  // namespace oss
