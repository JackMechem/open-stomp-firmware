/* Open Stomp shell SDK: dials, bars, meters, icons and the status line. Included by oss/shell.h. */
#pragma once
#include "text.h"

namespace oss {

inline void Canvas::dial(Box b, int pct, int pct0, Color c)
{
    const float r = (float)(b.w < b.h ? b.w : b.h) * 0.5f - 0.5f, x = b.cx(), y = b.cy(), th = r < 12.0f ? 2.5f : r * 0.2f;
    const uint32_t k = detail::sum(30, (uint32_t)pct, (uint32_t)pct0, c, t.track, t.text, place(b));
    if (!gate(b, k)) return;
    const float at = -135.0f + 2.7f * (float)pct, from = -135.0f + 2.7f * (float)pct0;
    float dx, dy;
    r_ring(x, y, r, th, t.track, -135.0f, 135.0f);
    r_ring(x, y, r, th, c, at < from ? at : from, at < from ? from : at);
    direction(at, dx, dy);
    r_line(x + dx * r * 0.22f, y + dy * r * 0.22f, x + dx * (r - th - 1.5f), y + dy * (r - th - 1.5f), r < 12.0f ? 2.0f : r * 0.15f, t.text);
}

inline void Canvas::bar(Box b, int pct, int pct0, Color c)
{
    if (!gate(b, detail::sum(31, (uint32_t)pct, (uint32_t)pct0, c, t.track, place(b)))) return;
    covered(b);
    const int r = b.h / 2, x0 = b.w * (pct < pct0 ? pct : pct0) / 100, x1 = b.w * (pct < pct0 ? pct0 : pct) / 100;
    r_round(b, r, t.track);
    if (pct0) {                                            /* either side of 0: from there */
        r_fill(b.x + x0, b.y, x1 - x0, b.h, c);
        r_fill(b.x + b.w * pct0 / 100, b.y, 1, b.h, t.text);
    } else if (x1) r_round({b.x, b.y, x1 < b.h ? b.h : x1, b.h}, r, c);
}

inline void Canvas::meter(Box b, oss_meter m)
{
    if (!gate(b, detail::sum(32, m.lit, m.peak, t.good, t.warn, t.bad, t.track, place(b)))) return;
    covered(b);
    const bool up = b.h > b.w;
    const int n = up ? b.h : b.w, lit = n * m.lit / 120, warn = n * 90 / 120, bad = n * 112 / 120, pk = n * m.peak / 120;
    for (int i = 0; i < n; i += 4) {                       /* pieces of 3, 1 apart; the peak's lit on its own */
        const bool on = i < lit || (m.peak && i <= pk && pk < i + 4);
        const Color c = !on ? t.track : i >= bad ? t.bad : i >= warn ? t.warn : t.good;
        const int s = n - i < 3 ? n - i : 3;
        if (up) r_fill(b.x, b.bottom() - i - s, b.w, s, c); else r_fill(b.x + i, b.y, s, b.h, c);
    }
}

inline void Canvas::scrollbar(Box b, int first, int shown, int total)
{
    if (total <= shown || total < 1) return;
    int h = b.h * shown / total;
    if (h < 12) h = 12;
    round(b, b.w / 2, t.track);
    round({b.x, b.y + (b.h - h) * first / (total - shown), b.w, h}, b.w / 2, t.dim);
}

/* the blocks' icons, on a grid of 24 */
inline void Canvas::r_icon(float x, float y, float s, int kind, Color c)
{
    const float w = 2.0f * s;
    struct Pt { float x, y; };
    auto L = [&](float x0, float y0, float x1, float y1) { r_line(x + x0 * s, y + y0 * s, x + x1 * s, y + y1 * s, w, c); };
    auto path = [&](const Pt *p, int n) { for (int i = 0; i + 1 < n; i++) L(p[i].x, p[i].y, p[i + 1].x, p[i + 1].y); };
    switch (kind) {
    case OSS_I_GATE:                                       /* only what is loud enough gets through */
        L(3, 12, 5, 12); L(9, 5, 9, 19); L(14, 8, 14, 16); L(19, 12, 21, 12);
        break;
    case OSS_I_DRIVE: {                                    /* a wave, clipped */
        static constexpr Pt p[] = {{2, 12}, {5, 6}, {10, 6}, {14, 18}, {19, 18}, {22, 12}};
        path(p, 6);
        break;
    }
    case OSS_I_AMP: {                                      /* a head: its knobs, its grille */
        static constexpr Pt p[] = {{3, 6}, {21, 6}, {21, 19}, {3, 19}, {3, 6}};
        path(p, 5);
        L(3, 11, 21, 11); L(8, 15, 16, 15);
        break;
    }
    case OSS_I_CAB: {                                      /* a cabinet and its speaker */
        static constexpr Pt p[] = {{4, 3}, {20, 3}, {20, 21}, {4, 21}, {4, 3}};
        path(p, 5);
        r_ring(x + 12 * s, y + 12 * s, 5.5f * s, w, c, 0.0f, 360.0f);
        break;
    }
    case OSS_I_EQ:
        for (int i = 0; i < 3; i++) {
            const float cx = 5.0f + 7.0f * (float)i, cy = i == 0 ? 15.0f : i == 1 ? 7.0f : 12.0f;
            L(cx, 3, cx, 21);
            r_disc(x + cx * s, y + cy * s, 3.0f * s, c);
        }
        break;
    case OSS_I_MOD: {                                      /* a slow wave */
        static constexpr Pt p[] = {{2, 12}, {4, 7.5f}, {6.5f, 5.5f}, {9, 7.5f}, {12, 12}, {15, 16.5f}, {17.5f, 18.5f}, {20, 16.5f}, {22, 12}};
        path(p, 9);
        break;
    }
    case OSS_I_DELAY:                                      /* repeats, dying away */
        L(4, 4, 4, 20); L(10, 7, 10, 17); L(15.5f, 9.5f, 15.5f, 14.5f); L(20.5f, 11.5f, 20.5f, 12.5f);
        break;
    case OSS_I_REVERB:                                     /* a sound spreading */
        r_disc(x + 5 * s, y + 12 * s, 2.5f * s, c);
        r_ring(x + 5 * s, y + 12 * s, 9.0f * s, w, c, 45.0f, 135.0f);
        r_ring(x + 5 * s, y + 12 * s, 16.5f * s, w, c, 50.0f, 130.0f);
        break;
    case OSS_I_WAH:                                        /* a foot pedal, from the side */
        L(3, 20, 21, 20); L(4, 15, 20, 6); L(12, 11, 12, 20);
        break;
    default:                                               /* one way becomes two */
        L(2, 12, 8, 12); L(8, 12, 13, 6); L(8, 12, 13, 18); L(13, 6, 22, 6); L(13, 18, 22, 18);
        break;
    }
}
inline void Canvas::icon(Box b, int kind, Color c)
{
    if (!gate(b, detail::sum(33, (uint32_t)kind, c, place(b)))) return;
    const int s = b.w < b.h ? b.w : b.h;
    r_icon((float)b.x + (float)(b.w - s) * 0.5f, (float)b.y + (float)(b.h - s) * 0.5f, (float)s / 24.0f, kind, c);
}

inline void Canvas::battery(Box b, Color c)
{
    const int p = head.bat_pct;
    if (p < 0) return;
    const bool ch = head.flags & OSS_F_CHARGING;
    if (!gate(b, detail::sum(34, (uint32_t)p, c, ch, t.bad, t.good, t.bg, place(b)))) return;
    const Color f = ch ? t.good : p <= 15 ? t.bad : c;
    const Box o{b.x, b.y, b.w - 3, b.h}, i = o.inset(2);
    r_round(o, 3, f);
    r_round(o.inset(1), 2, t.bg);
    r_fill(b.right() - 2, b.y + b.h / 3, 2, b.h - 2 * (b.h / 3), f);
    r_fill(i.x, i.y, (i.w * p + 50) / 100, i.h, f);
}

inline void Canvas::menu_button(Box b)
{
    if (!(head.flags & OSS_F_MENU_ICON)) return;
    const bool on = head.flags & OSS_F_MENU_SEL;
    round(b, 5, on ? t.accent : t.panel);
    for (int i = -1; i <= 1; i++) fill({b.x + b.w / 2 - 6, b.y + b.h / 2 - 1 + 5 * i, 12, 2}, on ? ink_on(t.accent) : t.text);
}
inline void Canvas::back_button(Box b)
{
    const bool on = head.flags & OSS_F_BACK_SEL;
    const Color c = on ? ink_on(t.accent) : t.text;
    round(b, 5, on ? t.accent : t.panel);
    line(b.cx() + 2.5f, b.cy() - 5.0f, b.cx() - 2.5f, b.cy(), 2.0f, c);
    line(b.cx() - 2.5f, b.cy(), b.cx() + 2.5f, b.cy() + 5.0f, 2.0f, c);
}

inline void Canvas::nav(Box &b, int w, int gap, bool back)
{
    if (head.flags & OSS_F_MENU_ICON) menu_button(b.cut_left(w, gap));
    if (back && head.flags & (OSS_F_MENU_ICON | OSS_F_KNOB_ONLY | OSS_F_BACK_SEL)) back_button(b.cut_left(w, gap));
}

inline int Canvas::status(Box b, Color c)
{
    const Box all = b;
    char v[8];
    auto put = [&](const char *s, Color k) { text(b.cut_right(width(s, Small), 7), s, Small, k); };
    auto pct = [&](int n, Color k) {
        number(v, n);
        int i = 0;
        while (v[i]) i++;
        v[i] = '%'; v[i + 1] = 0;
        put(v, k);
    };
    if (head.bat_pct >= 0) {
        if (head.bat_show != 2) { battery(b.cut_right(24, 7).middle(24, 12), c); }
        if (head.bat_show >= 2) { if (head.bat_show == 3) { b.w += 3; } pct(head.bat_pct, head.bat_pct <= 15 && !(head.flags & OSS_F_CHARGING) ? t.bad : c); }
    }
    if (head.flags & OSS_F_USB) {                          /* a plug */
        const Box i = b.cut_right(9, 7).middle(9, 12);
        fill({i.x + 1, i.y, 2, 4}, c); fill({i.x + 6, i.y, 2, 4}, c);
        round({i.x, i.y + 3, 9, 6}, 2, c);
        fill({i.x + 4, i.y + 8, 1, 4}, c);
    }
    if (head.flags & OSS_F_BT) {
        const Box i = b.cut_right(9, 7).middle(9, 13);
        const float x = (float)i.x, y = (float)i.y;
        line(x + 4.5f, y + 1, x + 4.5f, y + 12, 1.4f, c);
        line(x + 4.5f, y + 1, x + 8, y + 4, 1.4f, c); line(x + 8, y + 4, x + 1, y + 9, 1.4f, c);
        line(x + 4.5f, y + 12, x + 8, y + 9, 1.4f, c); line(x + 8, y + 9, x + 1, y + 4, 1.4f, c);
    }
    if (head.exp[0]) put(head.exp, c);
    if (head.flags & OSS_F_SHOW_DSP) pct(head.dsp_load, head.dsp_load >= 95 ? t.bad : head.dsp_load >= 85 ? t.warn : c);
    return all.w - b.w;
}

}  // namespace oss
