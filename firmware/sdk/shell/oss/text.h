/* Open Stomp shell SDK: text. Included by oss/shell.h. The pedal's fonts have ASCII only: anything else shows as "?". */
#pragma once
#include "paint.h"

namespace oss {

inline int Canvas::r_text(const oss_font &F, int x, int top, const char *s, int n, Color c)
{
    for (; n > 0; n--, s++) {
        const oss_glyph &g = glyph(F, *s);
        const int gy = top + g.y0;
        int j0 = gy < cy0 ? cy0 - gy : 0, j1 = gy + g.h > cy1 ? cy1 - gy : g.h;
        const uint8_t *q = F.px + g.off;
        for (int i = 0; i < g.w && j0 < j1; i++) {
            const int px = x + g.x0 + i;
            if (px < cx0 || px >= cx1) continue;
            int k = i * g.h + j0;
            uint16_t *p = fb + (gy + j0) * OSS_W + px;
            for (int j = j0; j < j1; j++, k++, p += OSS_W) {
                const int a = q[k >> 1] >> ((k & 1) * 4) & 15;
                if (a) *p = a == 15 ? c : mix(*p, c, a * 17);
            }
        }
        x += g.adv;
    }
    return x;
}

/* n characters of s, their capitals from line `top` down; dots: "..." after them */
inline void Canvas::line_at(Box b, int top, const char *s, int n, Font f, Color c, Align a, bool dots)
{
    const oss_font &F = pick(f);
    if (!F.px || n <= 0) return;
    const int w = width_n(s, n, f) + (dots ? width_n("...", 3, f) : 0);
    const int x = b.x + (a == Left ? 0 : a == Right ? b.w - w : (b.w - w) / 2), y = top - cap_top(F);
    uint32_t k = detail::sum(12, (uint32_t)(int)f, c, dots, (uint32_t)x, (uint32_t)y);
    for (int i = 0; i < n; i++) k = detail::add(k, (uint8_t)s[i]);
    /* (one more pixel at each side: some letters lean out) */
    if (!gate({x - 1, y, w + 2, F.height}, k)) return;
#ifdef OSS_LINT
    char l[128];
    int i = 0;
    for (; i < n && i < 120; i++) l[i] = s[i];
    l[i] = 0;
    lint_text(x, y + cap_top(F), w, cap_height(F), l, dots);
#endif
    const int e = r_text(F, x, y, s, n, c);
    if (dots) r_text(F, e, y, "...", 3, c);
}

inline void Canvas::text(Box b, const char *s, Font f, Color c, Align a)
{
    const oss_font &F = pick(f);
    int n = len(s);
    const bool cut = F.px && width_n(s, n, f) > b.w;
    if (cut) {
        const int room = b.w - width_n("...", 3, f);
        while (n > 0 && width_n(s, n, f) > room) n--;
        while (n > 0 && s[n - 1] == ' ') n--;
    }
    if (F.px) line_at(b, b.y + (b.h - cap_height(F)) / 2, s, n, f, c, a, cut);
}

inline int Canvas::breaks(const char *s, Font f, int w, int max, int *at, int *n) const
{
    int k = 0, i = 0;
    while (s[i] == ' ') i++;
    while (s[i]) {
        if (k == max) return max + 1;
        int end = i, j = i;
        while (s[j]) {
            int e = j;
            while (s[e] && s[e] != ' ') e++;               /* (the end of the next word) */
            if (width_n(s + i, e - i, f) > w) break;
            end = j = e;
            while (s[j] == ' ') j++;
        }
        if (end == i) return max + 1;                      /* (one word is wider than the box) */
        at[k] = i; n[k++] = end - i;
        for (i = end; s[i] == ' ';) i++;
    }
    return k;
}

inline Font Canvas::fitting(int w, int h, const char *s, Font most, int lines, Font least) const
{
    int at[4], n[4];
    if (lines > 4) lines = 4;
    for (int f = most; f > least; f--) {
        const oss_font &F = font[f];
        if (!F.px) continue;
        const int k = lines > 1 ? breaks(s, (Font)f, w, lines, at, n) : width(s, (Font)f) <= w ? 1 : 2;
        if (k <= lines && cap_height(F) + (k - 1) * F.height * 7 / 8 <= h) return (Font)f;
    }
    return least;
}

inline void Canvas::fit(Box b, const char *s, Font most, Color c, Align a, int lines, Font least)
{
    const Font f = fitting(b.w, b.h, s, most, lines, least);
    int at[4], n[4], k = 1;
    const int room = (b.h - cap_height(pick(f))) / (pick(f).height * 7 / 8 ? pick(f).height * 7 / 8 : 1) + 1;
    if (lines > room) lines = room;                        /* (`least` may be too tall for all of them) */
    if (lines > 4) lines = 4;
    if (lines > 1 && width(s, f) > b.w && (k = breaks(s, f, b.w, lines, at, n)) > 1 && k <= lines) {
        int w = b.w;                                       /* the lines about as long as each other */
        while (w > 40 && breaks(s, f, w - 8, lines, at, n) == k) w -= 8;
        breaks(s, f, w, lines, at, n);
        const oss_font &F = pick(f);
        const int step = F.height * 7 / 8;
        int top = b.y + (b.h - cap_height(F) - (k - 1) * step) / 2;
        for (int i = 0; i < k; i++, top += step) line_at(b, top, s + at[i], n[i], f, c, a, false);
        return;
    }
    text(b, s, f, c, a);
}

inline void Canvas::para(Box b, const char *s, Font f, Color c, Align a)
{
    const oss_font &F = pick(f);
    if (!F.px) return;
    int at[8], n[8], step = F.height;
    while (*s && b.h >= cap_height(F)) {
        int k = breaks(s, f, b.w, 1, at, n);               /* the next line: its words */
        if (k <= 1) { text({b.x, b.y, b.w, cap_height(F)}, s, f, c, a); return; }
        int i = 0, e = 0;
        for (int j = 0; s[j]; j++) {
            if (s[j + 1] && s[j + 1] != ' ') continue;
            if (width_n(s, j + 1, f) > b.w) break;
            e = j + 1;
        }
        if (!e || b.h < step + cap_height(F)) { text({b.x, b.y, b.w, cap_height(F)}, s, f, c, a); return; }
        line_at(b, b.y, s, e, f, c, a, false);
        for (i = e; s[i] == ' ';) i++;
        s += i;
        b.y += step; b.h -= step;
    }
}

}  // namespace oss
