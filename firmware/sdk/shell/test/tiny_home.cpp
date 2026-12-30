/* The smallest shell that is one: Home from its description (stage 0 of analysis/ui-shells.md): the preset, the scenes, the
 * chain as tiles, the footswitches. For the sandbox's test (tests/shell_check.py) and for timing on a pedal (USB
 * "shelltest"); not an example of how to write one: the SDK brings the drawing. No statics: its code runs from anywhere. */
#include "../osshell_abi.h"

typedef uint32_t __attribute__((may_alias)) px2;

struct Pen {
    uint16_t *fb;
    const oss_font *font;

    void rect(int x, int y, int w, int h, uint16_t c) const
    {
        if (x < 0) { w += x; x = 0; }
        if (y < 0) { h += y; y = 0; }
        if (x + w > OSS_W) w = OSS_W - x;
        if (y + h > OSS_H) h = OSS_H - y;
        if (w <= 0) return;
        const uint32_t cc = c | (uint32_t)c << 16;
        for (; h > 0; h--, y++) {
            uint16_t *p = fb + y * OSS_W + x;
            int n = w;
            if ((uintptr_t)p & 2u) { *p++ = c; n--; }
            px2 *q = (px2 *)p;
            for (; n >= 8; n -= 8, q += 4) q[0] = q[1] = q[2] = q[3] = cc;
            for (; n >= 2; n -= 2) *q++ = cc;
            if (n) *(uint16_t *)q = c;
        }
    }
    static uint16_t mix(uint16_t d, uint16_t s, int a)      /* a: 0 .. 15 */
    {
        uint32_t m = 0x07E0F81Fu, x = (d | (uint32_t)d << 16) & m, y = (s | (uint32_t)s << 16) & m;
        x = (x * (32u - 2u * (uint32_t)a - (a > 7)) + y * (2u * (uint32_t)a + (a > 7))) >> 5 & m;
        return (uint16_t)(x | x >> 16);
    }
    /* a filled box with round corners, their edges smooth (4 x 4 points a pixel) */
    void box(int x, int y, int w, int h, int r, uint16_t c) const
    {
        rect(x, y + r, w, h - 2 * r, c);
        for (int i = 0; i < r; i++) {
            int k = 0;
            for (; k < r; k++) {
                int in = 0;
                for (int s = 0; s < 16; s++) {
                    int dx = 8 * (r - k) - 2 * (s & 3) - 1, dy = 8 * (r - i) - 2 * (s >> 2) - 1;
                    in += dx * dx + dy * dy <= 64 * r * r;
                }
                if (in == 16) break;
                if (!in) continue;
                for (int m = 0; m < 4; m++) {
                    uint16_t *p = fb + (m & 1 ? y + h - 1 - i : y + i) * OSS_W + (m & 2 ? x + w - 1 - k : x + k);
                    *p = mix(*p, c, in - 1);
                }
            }
            rect(x + k, y + i, w - 2 * k, 1, c);
            rect(x + k, y + h - 1 - i, w - 2 * k, 1, c);
        }
    }
    const oss_glyph &glyph(const oss_font &f, char c) const { return f.g[(c < 0x20 || c > 0x7E ? '?' : c) - 0x20]; }
    int width(int f, const char *s) const
    {
        int w = 0;
        if (font[f].px) for (; *s; s++) w += glyph(font[f], *s).adv;
        return w;
    }
    /* text in the middle of x .. x + w, cut there; y: its line's top */
    void text(int f, int x, int y, int w, const char *s, uint16_t c) const
    {
        const oss_font &F = font[f];
        if (!F.px) return;
        int tw = width(f, s), end = x + w;
        if (tw < w) x += (w - tw) / 2;
        for (; *s; s++) {
            const oss_glyph &g = glyph(F, *s);
            if (x + g.adv > end) break;
            const uint8_t *q = F.px + g.off;
            for (int gx = 0, k = 0; gx < g.w; gx++) {
                int px = x + g.x0 + gx, py = y + g.y0;
                if (px < 0 || px >= OSS_W || py < 0 || py + g.h > OSS_H) { k += g.h; continue; }
                uint16_t *p = fb + py * OSS_W + px;
                for (int n = g.h; n; n--, k++, p += OSS_W) {
                    int a = q[k >> 1] >> ((k & 1) * 4) & 15;
                    if (a) *p = a == 15 ? c : mix(*p, c, a);
                }
            }
            x += g.adv;
        }
    }
};

static char *num(char *o, unsigned v) { if (v >= 10) o = num(o, v / 10); *o++ = (char)('0' + v % 10); *o = 0; return o; }

static void home(const oss_call &c)
{
    const oss_head &d = c.desc->h;
    const oss_home &h = c.desc->u.home;
    const oss_theme &t = c.theme;
    const Pen p{c.fb, c.font};
    char b[16];
    p.rect(0, 0, OSS_W, OSS_H, t.bg);
    /* the top line: tempo, load */
    num(b, d.bpm); p.text(OSS_FONT_SMALL, 6, 3, 40, b, t.dim);
    if (d.flags & OSS_F_SHOW_DSP) { char *e = num(b, d.dsp_load); e[0] = '%'; e[1] = 0; p.text(OSS_FONT_SMALL, 270, 3, 44, b, t.dim); }
    /* the preset */
    if (h.preset) { num(b, h.preset); p.text(OSS_FONT_TITLE, 0, 22, OSS_W, b, h.flags & OSS_H_EDITED ? t.accent : t.dim); }
    int f = p.width(OSS_FONT_BIG, h.name) <= 308 ? OSS_FONT_BIG : OSS_FONT_TITLE;
    p.text(f, 6, 48, 308, h.name, t.text);
    /* the scenes */
    if (h.flags & OSS_H_SCENES)
        for (int i = 0; i < 4; i++) {
            p.box(8 + i * 77, 98, 73, 22, 6, i == h.scene ? t.accent : t.panel);
            p.text(OSS_FONT_SMALL, 10 + i * 77, 101, 69, h.scenes[i], i == h.scene ? t.bg : t.text);
        }
    /* the chain */
    int n = h.nblocks < OSS_MAX_BLOCKS ? h.nblocks : OSS_MAX_BLOCKS, w = n ? 304 / n : 0;
    for (int i = 0; i < n; i++) {
        const oss_block &k = h.blocks[i];
        bool on = k.flags & OSS_B_ON;
        p.box(8 + i * w, 130, w - 4, 40, 6, on ? k.bg : t.panel);
        p.rect(14 + i * w, 164, w - 16, 3, on ? k.color : t.off);
        p.text(OSS_FONT_SMALL, 9 + i * w, 140, w - 6, k.id, on ? t.text : t.off);
    }
    /* the footswitches */
    if (h.flags & OSS_H_BAR)
        for (int i = 0; i < 2; i++) {
            p.box(8 + i * 154, 182, 150, 50, 8, t.panel);
            p.box(16 + i * 154, 190, 6, 34, 3, h.fs[i].led);
            p.text(OSS_FONT_BODY, 26 + i * 154, 187, 128, h.fs[i].label, t.text);
            p.text(OSS_FONT_SMALL, 26 + i * 154, 209, 128, h.fs[i].state, t.dim);
        }
}

extern "C" __attribute__((section(".text.oss_entry"), used)) void oss_entry(oss_call *c)
{
    c->result = 0;
    if (c->op == OSS_OP_START) c->result = 1;
    else if (c->op == OSS_OP_DRAW && c->set[0]) {          /* USB "shelltest crash" */
        if (c->set[0] == 1) *(volatile uint32_t *)0x2023FFFCu = 1;   /* the firmware's memory (a word nothing uses) */
        else if (c->set[0] == 2) for (;;) __asm volatile("");
        else ((void (*)(void))0x30000001u)();
    } else if (c->op == OSS_OP_LAYOUT) {
        c->layout.nstops = 3;
        c->layout.stop[0] = {OSS_A_PRESET, OSS_A_CHAIN};
        c->layout.stop[1] = {OSS_A_SCENE, OSS_A_SCENE_NEXT};
        c->layout.stop[2] = {OSS_A_NEXT_STOP, OSS_A_MENU};
        c->result = 1;
    } else if (c->op == OSS_OP_DRAW && c->desc->h.kind == OSS_HOME) {
        home(*c);
        c->bands = OSS_ALL_BANDS;
        c->result = 1;
    }
}
