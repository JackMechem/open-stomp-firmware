/* Loaded shells: the loader and the calls (shell.h). The sandbox itself is modfx.c's (modfx_guest). */
#include "shell.h"
#include "shell_file.h"
#include "mem.h"
#include "rt.h"

#define MPU_TYPE   REG32(0xE000ED90u)
#define MPU_RNR    REG32(0xE000ED98u)
#define MPU_RBAR   REG32(0xE000ED9Cu)
#define MPU_RASR   REG32(0xE000EDA0u)

uint32_t shell_limit_start = 3000, shell_limit_draw = 1800;   /* 0.5 s, 0.3 s: below the hang watch's 2 s, above anything
                                                                  a screen takes at 80 % DSP */
#define TEXSCB_WB 0x0Bu                                    /* write-back, read and write allocate: mem.c's MEM_WB */

/* region r off, then as given (interrupts off) */
static void region(uint32_t r, uint32_t base, int log2, uint32_t srd, uint32_t ap, uint32_t xn, uint32_t texscb)
{
    MPU_RNR = r;
    MPU_RASR = 0;
    MPU_RBAR = base;
    MPU_RASR = xn << 28 | ap << 24 | texscb << 16 | srd << 8 | (uint32_t)(log2 - 1) << 1 | 1u;
}

void shell_window(uint32_t base, int log2, uint32_t texscb)
{
    uint32_t pm = irq_save();
    dcache_clean_inval_all();                              /* (nothing stays cached under another type) */
    __asm volatile("dsb\n isb");
    region(SHELL_REG_CODE, base & ~((1u << log2) - 1u), log2, 0u, 2u, 0u, texscb);   /* AP 010: the firmware writes, everyone reads */
    __asm volatile("dsb\n isb");
    irq_restore(pm);
    icache_inval();
}

int shell_init(void)
{
    _Static_assert((SHELL_BASE & 0x1FFFFFu) == 0x80000u && SHELL_CODE_MAX == 1u << 17 && SHELL_END - SHELL_BASE == 0xC0000u,
                   "shell: not the third to fifth eighth of 2 MB");
    if (((MPU_TYPE >> 8) & 0xFFu) <= SHELL_REG_CODE) return -1;
    uint32_t pm = irq_save();
    dcache_clean_inval_all();
    __asm volatile("dsb\n isb");
#ifndef SHELL_NO_LOOPER
    /* The looper's memory (.looper; main.c perf_apply) had regions 12, 13 and 14: 0x80400000 up to 0x82000000. One does the
     * same: 32 MB at 0x80000000 without its first eighth. (Until the next line the same addresses are uncached, and
     * nothing uses them: interrupts are off.) */
    region(12, 0x80000000u, 25, 0x01u, 1u, 1u, TEXSCB_WB);
#endif
    region(SHELL_REG_RAM, SHELL_BASE - 0x80000u, 21, 0xE3u, 1u, 1u, TEXSCB_WB);
    region(SHELL_REG_CODE, SHELL_CODE, 17, 0u, 2u, 0u, TEXSCB_WB);
    __asm volatile("dsb\n isb");
    irq_restore(pm);
    icache_inval();
    return 0;
}

/* ---- loading ------------------------------------------------------------------------------------------------- */
#define UP(v, a) (((v) + (a) - 1u) & ~((a) - 1u))
#define FB_BYTES ((uint32_t)OSS_W * OSS_H * 2u)

static int check(const uint8_t *f, uint32_t size, struct oss_header *h, uint32_t *code)
{
    int e = shell_file_check(f, size, h);
    *code = e ? 0 : SHELL_CODE_AT(h);
    return !e ? 0 : e == SHELL_FILE_DAMAGED ? MODFX_E_CRC : e == SHELL_FILE_WRONG ? MODFX_E_LAYOUT : MODFX_E_FORMAT;
}

const uint8_t *shell_code(const uint8_t *f, uint32_t size)
{
    struct oss_header h;
    uint32_t o;
    return check(f, size, &h, &o) ? 0 : f + o;
}

/* the bytes of a font's pixels: up to the end of the glyph that ends last */
static uint32_t font_bytes(const struct oss_font *f)
{
    uint32_t n = 0;
    for (int i = 0; i < 95; i++) {
        uint32_t e = f->g[i].off + ((uint32_t)f->g[i].w * f->g[i].h + 1u) / 2u;
        if (e > n) n = e;
    }
    return n;
}
static void copy(uint8_t *d, const uint8_t *s, uint32_t n) { while (n--) *d++ = *s++; }

int shell_load(struct shell *s, const uint8_t *f, uint32_t size, uint32_t code_at, const struct oss_font *fonts)
{
    struct oss_header h;
    uint32_t o;
    s->state = SHELL_EMPTY;
    s->why = MODFX_OK;
    s->end = (struct modfx_end){0, 0, 0, 0};
    int e = check(f, size, &h, &o);
    if (e) return e;
    const uint8_t *code = f + o, *data = code + h.code_size, *rel = data + h.data_size;
    if (!modfx_relocs_ok(code, h.code_size, data, h.data_size, h.bss_size, rel, h.nreloc)) return MODFX_E_LAYOUT;
    for (uint32_t i = 0; code_at && i < h.nreloc; i++)
        if (!(rd32le(rel + 4u * i) >> 31)) return MODFX_E_LAYOUT;   /* (code that is where it is can't be changed) */
    uint32_t at = SHELL_RAM + h.stack, end = SHELL_END;   /* (each part checked: no sum can wrap) */
    uint32_t call = at, desc = UP(call + (uint32_t)sizeof(struct oss_call), 32u), fb = desc + OSS_DESC_ROOM,
             data_at = fb + FB_BYTES, font = UP(data_at + h.data_size + h.bss_size, 32u),
             px = font + OSS_FONTS * (uint32_t)sizeof(struct oss_font);
    for (int i = 0; i < OSS_FONTS; i++)
        if (fonts && fonts[i].px) px += 95u * (uint32_t)sizeof(struct oss_glyph) + UP(font_bytes(&fonts[i]), 8u);
    uint32_t arena = UP(px, 32u);
    if (h.code_size > SHELL_CODE_MAX || arena > end || h.arena > end - arena) return MODFX_E_ROOM;
    if (!code_at) {
        code_at = SHELL_CODE;
        copy((uint8_t *)code_at, code, h.code_size);
        modfx_relocate((uint8_t *)code_at, 0, rel, h.nreloc, data_at, code_at);
        dcache_clean((const void *)code_at, h.code_size);
        icache_inval();
    }
    for (uint32_t *p = (uint32_t *)SHELL_RAM; p < (uint32_t *)end; p++) *p = 0;
    copy((uint8_t *)data_at, data, h.data_size);
    modfx_relocate((uint8_t *)data_at, 1, rel, h.nreloc, data_at, code_at);
    struct oss_font *ft = (struct oss_font *)font;
    uint8_t *p = (uint8_t *)(ft + OSS_FONTS);
    for (int i = 0; i < OSS_FONTS; i++) {
        if (!fonts || !fonts[i].px) continue;
        uint32_t n = font_bytes(&fonts[i]);
        ft[i] = fonts[i];
        ft[i].g = (const struct oss_glyph *)p; copy(p, (const uint8_t *)fonts[i].g, 95u * (uint32_t)sizeof(struct oss_glyph));
        p += 95u * sizeof(struct oss_glyph);
        ft[i].px = p; copy(p, fonts[i].px, n);
        p += UP(n, 8u);
    }
    s->h = h;
    s->call = (struct oss_call *)call;
    s->desc = (struct oss_desc *)desc;
    s->fb = (uint16_t *)fb;
    s->arena = (uint8_t *)arena;
    s->entry = code_at + h.entry;
    s->stack_top = call;
    s->font = ft;
    s->state = SHELL_LOADED;
    return 0;
}

/* ---- calls ---------------------------------------------------------------------------------------------------- */
/* what the pedal says in every call, afresh: the shell can write all of its memory, so nothing in it is relied on */
volatile uint32_t shell_beat;
static int run(struct shell *s, uint32_t op, uint32_t limit)
{
    struct oss_call *c = s->call;
    c->op = op;
    c->result = 0;
    c->size = sizeof *c;
    c->desc = s->desc;
    c->font = s->font;
    c->fb = s->fb;
    c->arena = s->arena;
    c->arena_size = s->h.arena;
    int why = modfx_guest(s->entry, c, s->stack_top, SHELL_REG_RAM, limit, &s->end);
    shell_beat++;
    if (why) { s->state = SHELL_OFF; s->why = why; }
    return why;
}

int shell_start(struct shell *s, uint32_t model, uint32_t build)
{
    if (s->state != SHELL_LOADED) return MODFX_E_STATE;
    s->call->model = model;
    s->call->fw_build = build;
    int why = run(s, OSS_OP_START, shell_limit_start);
    if (why) return why;
    if (s->call->result != 1) { s->state = SHELL_OFF; return s->why = MODFX_REFUSED; }
    s->state = SHELL_READY;
    return 0;
}

uint32_t shell_draw(struct shell *s, int full, int *declined)
{
    if (declined) *declined = 0;
    if (s->state != SHELL_READY) return 0;
    s->call->full = full != 0;
    s->call->bands = 0;
    if (run(s, OSS_OP_DRAW, shell_limit_draw)) return 0;
    if (s->call->result != 1) { if (declined) *declined = 1; return 0; }
    return s->call->bands & OSS_ALL_BANDS;
}

int shell_layout(struct shell *s, struct oss_layout *out)
{
    if (s->state != SHELL_READY) return 0;
    struct oss_layout *l = &s->call->layout;
    for (uint32_t i = 0; i < sizeof *l; i++) ((uint8_t *)l)[i] = 0;
    if (run(s, OSS_OP_LAYOUT, shell_limit_draw) || s->call->result != 1) return 0;
    *out = *l;                                             /* (the copy is what is checked and used) */
    if (out->nstops > OSS_MAX_STOPS || out->rows > OSS_MAX_ROWS || out->params > OSS_MAX_PARAMS) return 0;
    for (int i = 0; i < out->nstops; i++)
        if (out->stop[i].turn > OSS_A_VOLUME || out->stop[i].press > OSS_A_COMPARE) return 0;
    return 1;
}

int shell_look(struct shell *s, struct oss_theme *t)
{
    if (s->state != SHELL_READY) return 0;
    s->call->theme = *t;
    if (run(s, OSS_OP_LOOK, shell_limit_draw) || s->call->result != 1) return 0;
    *t = s->call->theme;
    return 1;
}
