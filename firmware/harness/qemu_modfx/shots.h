/* Whole shells in the sandbox (drivers/shell.c), for tests/shell_sdk_check.py: included by main.c with QEMU_SHOTS. The
 * pack holds the fonts (tools/osshell.py fonts_file), then for each shell its file and its shots: a description, the
 * theme, the settings, the model, and the CRC of the picture the computer drew from them. */
#include "../../drivers/shell.h"

struct shot { struct oss_desc d; struct oss_theme t; int32_t set[OSS_MAX_SET]; uint32_t model, crc; };
static struct shell sh;
static struct oss_font fonts[OSS_FONTS];

static uint32_t picture(void)                              /* (CRC-32 by words, as zlib's of the same bytes) */
{
    static uint32_t tab[256];
    if (!tab[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1u)); tab[i] = c; }
    const uint8_t *p = (const uint8_t *)sh.fb;
    uint32_t c = ~0u;
    for (uint32_t i = 0; i < OSS_W * OSS_H * 2u; i++) c = tab[(c ^ p[i]) & 255u] ^ c >> 8;
    return ~c;
}
static void give(const struct shot *s)
{
    *sh.desc = s->d;
    sh.call->theme = s->t;
    for (int i = 0; i < OSS_MAX_SET; i++) sh.call->set[i] = s->set[i];
    sh.call->model = s->model;
}
static void shots(void)
{
    uint32_t n;
    const uint8_t *f = file(0, &n);
    for (int i = 0; i < OSS_FONTS; i++) {
        const uint32_t *w = (const uint32_t *)(const void *)f + 4 * i;
        if (w[2]) fonts[i] = (struct oss_font){(const struct oss_glyph *)(const void *)(f + w[0]), f + w[1], (uint8_t)w[3], (uint8_t)(w[3] >> 8), {0, 0}};
    }
    check(shell_init() == 0, "shell_init", 0);
    shell_limit_start = 300; shell_limit_draw = 600;       /* 0.1 s */
    for (uint32_t k = 1; k + 1 < PACK[0]; k += 2) {
        uint32_t size;
        f = file((int)k, &size);
        const struct shot *s = (const struct shot *)(const void *)file((int)k + 1, &n);
        n /= sizeof *s;
        int r = shell_load(&sh, f, size, 0, fonts);
        if (!r) r = shell_start(&sh, s[0].model, 1);
        out_s("     "); out_s(sh.h.name); out_s("\n");
        check(r == 0, "loaded and started", (uint32_t)-r);
        uint32_t whole = 0, part = 0, lay = 0, few = 0, none = 0, most = 0;
        for (uint32_t i = 0; i < n && sh.state == SHELL_READY; i++) {
            struct oss_layout l;
            give(&s[i]);
            lay += shell_layout(&sh, &l);                  /* (first, as on the pedal: a shell may keep its stops' numbers) */
            give(&s[i]);
            uint32_t b = shell_draw(&sh, i == 0, 0);       /* what changed since the last one ... */
            part += picture() == s[i].crc;
            few += b != OSS_ALL_BANDS;
            for (uint32_t j = 0; j < OSS_W * OSS_H; j++) sh.fb[j] = 0;
            shell_draw(&sh, 1, 0);                         /* ... and all of it */
            whole += picture() == s[i].crc;
            if (sh.end.ticks > most) most = sh.end.ticks;
            give(&s[i]);
            none += shell_draw(&sh, 0, 0) == 0;            /* (nothing changed: nothing to send) */
        }
        if (sh.state != SHELL_READY) { out_s("     ended: why "); out_u((uint32_t)sh.why); out_s(", address "); out_x(sh.end.addr); out_s("\n"); }
        check(whole == n && n, "every picture the same as on the computer", whole);
        check(part == n, "and when only what changed is painted", part);
        check(lay == n, "its layout is accepted", lay);
        check(none == n, "a draw without a change sends nothing", none);
        check(few > n / 3, "changes that send only a part of the screen", few);
        check(sentinel_ok(), "the firmware's memory untouched", 0);
    }
}
