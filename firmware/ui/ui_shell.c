/* ui_shell.h. The main loop's; in the ITCM (it runs for every picture). */
#include "ui_shell.h"
#include "lcd.h"
#ifndef UI_SHELL_DIRECT
#include "shell.h"
#endif
#include <stddef.h>

struct oss_desc ui_desc UI_OCRAM;
uint8_t ui_shell_model UI_OCRAM;
static struct oss_call call UI_OCRAM;                      /* (its settings and theme stay between the calls) */
static struct oss_font fonts[OSS_FONTS] UI_OCRAM;
static uint32_t shown UI_OCRAM, asked UI_OCRAM;            /* the description drawn, the one its layout was asked for */
static struct oss_theme given UI_OCRAM;                    /* the theme it gets: the pedal's */
static int run(uint32_t op);

typedef uint32_t __attribute__((may_alias)) word_t;

static uint32_t hash_words(uint32_t h, const void *p, unsigned bytes)
{
    const word_t *w = p;
    for (unsigned n = bytes / 4u; n; n--) { h = (h ^ *w++) * 0x9E3779B1u; h ^= h >> 15; }
    return h;
}
static void fonts_get(int all)                    /* in the ABI's order; all: TINY and the pixel letters too */
{
    static const uint8_t UI_RES_RO at[7] = {FONT_SMALL, FONT_BODY, FONT_TITLE, FONT_BIG, FONT_HUGE, FONT_NOTE, FONT_TINY};
    if (!font_ready) font_load();
    for (int i = 0; i < 14; i++) {
        const struct lcd_font *f = &font_sets[i / 7][at[i % 7]];
        struct oss_font *o = &fonts[i / 7 * OSS_FONT_PIXEL + i % 7];
        *o = (struct oss_font){0};
        if (i == 7 + OSS_FONT_NOTE || (i >= OSS_FONT_TINY && !all)) continue;   /* (no pixel letters that large) */
        *o = (struct oss_font){(const struct oss_glyph *)(const void *)f->g, f->px, f->height, f->base, {0, 0}};
    }
    _Static_assert(sizeof(struct oss_glyph) == 8 && sizeof(struct lcd_glyph) == 8, "the same glyphs");
}
static void first_layout(void)                     /* (nothing described yet: how much a screen of it shows) */
{
    if (ui_desc.h.kind != OSS_NONE) return;
    ui_desc.h.kind = OSS_HOME;
    run(OSS_OP_LAYOUT);
    ui_desc.h.kind = OSS_NONE;
}

#ifdef UI_SHELL_DIRECT
#define NEW_SCREENS ((2u << OSS_ASK) - 2u)
uint32_t ui_shell_screens = NEW_SCREENS;
#ifdef __arm__
static uint16_t shell_fb[LCD_W * LCD_H] __attribute__((section(".sdram"), aligned(8)));
#else
static uint16_t shell_fb[LCD_W * LCD_H];
#endif
#define PIXELS shell_fb
static int run(uint32_t op)
{
    if (!call.font) {                                      /* the first call: START */
        fonts_get(1);
        call.size = sizeof call;
        call.model = ui_shell_model;
        call.desc = &ui_desc;
        call.fb = shell_fb;
        call.font = fonts;
        run(OSS_OP_START);
        first_layout();
    }
    call.op = op;
    call.result = 0;
    ui_new_shell(&call);
    return call.result;
}
int ui_shell_use(const uint8_t *file, uint32_t size) { (void)file; (void)size; ui_shell_screens = NEW_SCREENS; shown = asked = 0; return 0; }
void ui_shell_end(void) { }
int ui_shell_why(void) { return 0; }
const struct modfx_end *ui_shell_how(void) { static const struct modfx_end e; return &e; }
#else
static struct shell sh UI_OCRAM;
uint32_t ui_shell_screens UI_OCRAM;
#define PIXELS sh.fb
/* everything the shell gets is put into its memory again: it can write all of that */
static void give(void)
{
    for (int i = 0; i < OSS_MAX_SET; i++) sh.call->set[i] = call.set[i];
    sh.call->theme = given;
    *sh.desc = ui_desc;
}
static int run(uint32_t op)                        /* as if it were called with `call` */
{
    if (sh.state != SHELL_READY) return 0;
    give();
    int r = 0, no;
    if (op == OSS_OP_DRAW) {
        call.bands = shell_draw(&sh, (int)call.full, &no);
        r = sh.state == SHELL_READY && !no;
    } else if (op == OSS_OP_LAYOUT) r = shell_layout(&sh, &call.layout);
    else if (op == OSS_OP_LOOK) r = shell_look(&sh, &call.theme);
    if (sh.state != SHELL_READY) ui_shell_screens = 0;     /* (it was ended: main.c sees it) */
    return r;
}
int ui_shell_use(const uint8_t *file, uint32_t size)
{
    static uint8_t regions UI_OCRAM;
    ui_shell_end();
    if (!regions && shell_init()) return MODFX_E_STATE;
    regions = 1;
    fonts_get((int)(((const struct oss_header *)(const void *)file)->flags & OSS_HF_ALL_FONTS));
    int e = shell_load(&sh, file, size, 0, fonts);
    if (e) return e;
    give();
    if (!e) e = shell_start(&sh, ui_shell_model, FW_BUILD);
    if (e) return e;
    ui_shell_screens = sh.h.screens;
    call.layout = (struct oss_layout){0};
    ui_desc.h.kind = OSS_NONE;                             /* (what the last one was asked about is nothing to this one) */
    first_layout();
    return ui_shell_screens ? 0 : sh.why ? sh.why : MODFX_REFUSED;
}
void ui_shell_end(void) { sh.state = SHELL_EMPTY; sh.why = 0; ui_shell_screens = 0; shown = asked = 0; }
int ui_shell_why(void) { return sh.why; }
const struct modfx_end *ui_shell_how(void) { return &sh.end; }
#endif
void ui_shell_again(void)
{
#ifdef UI_SHELL_DIRECT
    ui_shell_screens = NEW_SCREENS;
#else
    if (sh.state == SHELL_READY) ui_shell_screens = sh.h.screens;
#endif
}

struct oss_desc *ui_shell_desc(int kind)
{
    word_t *w = (word_t *)(void *)&ui_desc, *q = (word_t *)(void *)&ui_desc.q;
    unsigned n = ui_desc.h.size ? ui_desc.h.size : sizeof ui_desc;   /* (what the last one used) */
    for (unsigned i = 0; i < n / 4u; i++) w[i] = 0;
    for (unsigned i = 0; i < sizeof ui_desc.q.ask / 4u; i++) q[i] = 0;
    ui_desc.h.kind = (uint8_t)kind;
    ui_desc.h.model = ui_shell_model;
    return &ui_desc;
}
int ui_shell_draw(int full)
{
    struct oss_head *h = &ui_desc.h;
    h->size = (uint16_t)(sizeof *h + (h->kind <= OSS_CHAIN ? sizeof(struct oss_home) : h->kind == OSS_TUNER ? sizeof(struct oss_tuner) : sizeof(struct oss_page)));
    uint32_t v = hash_words(hash_words(hash_words(1u, call.set, sizeof call.set), &ui_desc, h->size), &ui_desc.q, sizeof ui_desc.q.ask);
    if (!full && v == shown) return 1;
    shown = v;
    call.full = full != 0;
    call.bands = 0;
    if (!run(OSS_OP_DRAW)) {
        ui_shell_screens &= ~(1u << h->kind | (ui_desc.q.ask.n ? 1u << OSS_ASK : 0u));
        shown = 0;
        return 0;
    }
#ifdef UI_CUSTOM_CHECK                                     /* the changed parts only: the same as all of it */
    static uint16_t part[LCD_W * LCD_H];
    const uint32_t b_ = call.bands;
    for (int i = 0; i < LCD_W * LCD_H; i++) part[i] = shell_fb[i];
    call.full = 1;
    run(OSS_OP_DRAW);
    call.bands = b_;
    for (int i = 0; i < LCD_W * LCD_H; i++)
        if (part[i] != shell_fb[i]) { ui_custom_check_failed(i % LCD_W, i / LCD_W); break; }
#endif
    for (int b = 0; b < OSS_NBANDS; b++) {                 /* neighbours together */
        int e = b;
        while (e < OSS_NBANDS && (call.bands >> e & 1u)) e++;
        if (e > b) lcd_blit(b * OSS_BAND, (e - b) * OSS_BAND, PIXELS + b * OSS_BAND * LCD_W);
        b = e;
    }
    return 1;
}
#ifdef SHELL_TEST
#ifdef UI_SHELL_DIRECT
struct shell *ui_shell_test(void) { return 0; }
#else
struct shell *ui_shell_test(void) { shown = 0; return sh.state == SHELL_READY ? &sh : 0; }
#endif
#endif
const struct oss_layout *ui_shell_layout(void)
{
    const struct oss_home *o = &ui_desc.u.home;
    uint32_t k[4] = {ui_desc.h.flags, o->flags & ~(OSS_H_STOP_ON | OSS_H_PENDING), o->preset | (uint32_t)o->nblocks << 8, 0};
    for (int i = 0; i < o->nblocks && i < OSS_MAX_BLOCKS; i++) k[3] = k[3] * 6u + o->blocks[i].lane * 2u + !!(o->blocks[i].flags & OSS_B_POST);
    uint32_t v = hash_words(hash_words(1u, call.set, sizeof call.set), k, sizeof k);
    if (v != asked) {
        asked = v;
        if (!run(OSS_OP_LAYOUT)) call.layout = (struct oss_layout){0};
        if (call.layout.nstops > OSS_MAX_STOPS) call.layout.nstops = OSS_MAX_STOPS;
    }
    return &call.layout;
}
int ui_shell_fit(int cards)
{
    int n = cards ? call.layout.params : call.layout.rows, max = cards ? OSS_MAX_PARAMS : OSS_MAX_ROWS;
    return !n ? 6 : n > max ? max : n;
}
int ui_lum(uint16_t c)
{
    int r = c >> 11, g = c >> 5 & 63, b = c & 31;
    return (r * r * 213 / 31 + b * b * 72 / 31) / 31 + g * g * 715 / 63 / 63;
}
int ui_shell_look(const struct ui_theme *t, struct oss_theme *o)
{
    struct oss_theme *s = &call.theme;
    const int light = ui_lum(t->bg) > 400, amber = t->accent >> 11 > 24 && (t->accent >> 5 & 63) > 34 && (t->accent & 31) < 16;
    for (int i = 0; i < 8; i++) (&s->bg)[i] = (&t->bg)[i]; /* (the same eight, in the same order) */
    s->flags = light ? OSS_T_LIGHT : 0;
    s->good = light ? 0x1347 : 0x564F;
    s->warn = light ? 0x8A41 : amber ? 0xFBC5 : 0xF4E1;    /* (orange where the accent is amber) */
    s->bad = light ? 0xB887 : 0xFACA;
    given = *s;
    int r = run(OSS_OP_LOOK);
    *o = r ? *s : given;
    *s = given;                                            /* (LOOK answered in its place) */
    return r;
}

void ui_shell_set(int k, int v) { if (k >= 0 && k < OSS_MAX_SET) call.set[k] = v; }
_Static_assert(offsetof(struct ui_theme, track) - offsetof(struct ui_theme, bg) == offsetof(struct oss_theme, track), "the same eight colours");
_Static_assert(!((sizeof(struct oss_head) | sizeof(struct oss_home) | sizeof(struct oss_page) | sizeof(struct oss_tuner) | sizeof(struct oss_ask)) & 3u), "whole words");
