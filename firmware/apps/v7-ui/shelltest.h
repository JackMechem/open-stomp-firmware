/* USB "shelltest" (a build with make SHELL_TEST=1 only): is a shell fast enough on this pedal, and does the sandbox hold?
 * (analysis/ui-shells.md, stage 0). In the ITCM, not UI_COLD: the resource area has no room for it. Nothing of it runs,
 * and the MPU isn't touched, until the command comes.
 *   shelltest [n]     draw the same made-up Home n times (default 20) with the shell in use ("shell": the New Interface, if it
 *                     is on; with NEWUI_BUILTIN=1 its built-in code) and with the test shell (sdk/shell/test/tiny_home.cpp),
 *                     its code run from each memory it could be in; and send nothing to the display. Times are wall clock, in microseconds, with the sound running as it is.
 *   shelltest show    the test shell's picture on the display for 3 s
 *   shelltest crash   the test shell misbehaves in three ways: each time only it is ended (no crash screen, no dropout)
 * The shell in use is started again after each. */
#include "shell.h"
#include "ui_shell.h"

extern const uint8_t shell_test[], shell_test_end[];       /* the test shell's file (tools/osshell_pack.py --asm) */
extern uint8_t __ocram_end[];
static __attribute__((section(".sdram"), aligned(8))) struct shell st_sh;
static __attribute__((section(".sdram"), aligned(8))) struct oss_desc st_home;
static int st_ready;

static void st_describe(void)
{
    static const char *const id[8] = {"Gate", "OD", "Amp", "Cab", "EQ", "Mod", "Dly", "Rvb"};
    struct oss_home *o = &st_home.u.home;
    for (unsigned i = 0; i < sizeof st_home / 4u; i++) ((uint32_t *)(void *)&st_home)[i] = 0;
    st_home.h.size = sizeof st_home.h + sizeof *o; st_home.h.kind = OSS_HOME; st_home.h.model = (uint8_t)hw_model;
    st_home.h.flags = OSS_F_SHOW_DSP; st_home.h.bpm = 120; st_home.h.dsp_load = 78; st_home.h.bat_pct = 80;
    o->flags = OSS_H_PERF | OSS_H_BAR | OSS_H_NAMES | OSS_H_SCENES;
    o->preset = 12; o->nblocks = 8; o->block = -1; o->stop = OSS_NO_STOP;
    ui_put(o->name, "Clean Chorus");
    for (int i = 0; i < 4; i++) ui_put_u(ui_put(o->scenes[i], "Scene "), (uint32_t)i + 1);
    for (int i = 0; i < 8; i++) {
        struct oss_block *b = &o->blocks[i];
        ui_put(b->id, id[i]); ui_put(b->name, id[i]); b->icon = (uint8_t)i; b->flags = i & 1; b->color = 0xFD80; b->bg = 0x3182;
    }
    ui_put(o->fs[0].label, "11 Lead"); ui_put(o->fs[1].label, "13 Ambient");
    o->fs[0].led = 0xF800; o->fs[1].led = 0x07E0;
}
/* load the test shell with its code at `code` (0: copied to its place in SDRAM) and start it */
static int st_load(uint32_t code)
{
    struct oss_font f[OSS_FONTS];
    const struct lcd_font *const l[4] = {&font_small, &font_body, &font_title, &font_big};
    for (unsigned i = 0; i < sizeof f; i++) ((uint8_t *)f)[i] = 0;
    if (!font_ready) font_load();
    for (int i = 0; i < 4; i++) f[i] = (struct oss_font){(const struct oss_glyph *)(const void *)l[i]->g, l[i]->px, l[i]->height, l[i]->base, {0, 0}};
    int r = shell_load(&st_sh, shell_test, (uint32_t)(shell_test_end - shell_test), code, f);
    if (!r) r = shell_start(&st_sh, (uint32_t)hw_model, FW_BUILD);
    if (r) return r;
    *st_sh.desc = st_home;
    ui_shell_look(&theme_now, &st_sh.call->theme);
    return 0;
}
/* n words into the ITCM or OCRAM (the ITCM's code region, 7, is read-only: off meanwhile, as modfx_load does) */
static void st_copy(uint32_t *d, const uint32_t *s, uint32_t n)
{
    uint32_t pm = irq_save();
    REG32(0xE000ED98u) = 7u;
    uint32_t rasr = REG32(0xE000EDA0u);
    REG32(0xE000EDA0u) = rasr & ~1u;
    __asm volatile("dsb\n isb");
    while (n--) *d++ = *s++;
    REG32(0xE000ED98u) = 7u;
    REG32(0xE000EDA0u) = rasr;
    __asm volatile("dsb\n isb");
    irq_restore(pm);
}
static uint32_t st_us(uint32_t cyc) { return cyc / (CYCLES_PER_MS / 1000u); }

static char *shelltest_run(char *o, const char *a)
{
    const uint8_t *code = shell_code(shell_test, (uint32_t)(shell_test_end - shell_test));
    const uint32_t size = ((const struct oss_header *)(const void *)shell_test)->code_size;
    float f = 20;
    while (*a == ' ') a++;
    if (!code || !fb_ok || fx_sandbox) return put(o, "err shelltest: no shell, framebuffer or sandbox");
    if (!st_ready) { if (shell_init()) return put(o, "err shelltest: no MPU regions"); st_ready = 1; }
    st_describe();
    if (word(a, "show")) {                                 /* the screen is kept at the end of the shell's memory */
        uint16_t *keep = (uint16_t *)(SHELL_RAM + SHELL_RAM_MAX - LCD_W * LCD_H * 2u);
        if (st_load(0) || (uint32_t)st_sh.arena > (uint32_t)keep || !shell_draw(&st_sh, 1, 0)) return put(o, "err shelltest: it failed");
        const volatile uint16_t *fb = lcd_fb();
        lcd_blit(0, 0, keep);                              /* (nothing to send: waits for a send under way) */
        for (int i = 0; i < LCD_W * LCD_H; i++) keep[i] = fb[i];
        lcd_blit(0, LCD_H, st_sh.fb);
        uint32_t t0 = DWT_CYCCNT;
        while (DWT_CYCCNT - t0 < 3000u * CYCLES_PER_MS) { lcd_flush(); usb_task(); main_beat++; }
        lcd_blit(0, LCD_H, keep);
        return put(o, "ok shelltest show");
    }
    if (word(a, "crash")) {
        static const char *const what[3] = {"write=", " hang=", " jump="};
        struct audio_stats s;
        audio_take(&s);
        o = put(o, "ok shelltest crash ");
        for (int i = 0; i < 3; i++) {
            if (st_load(0)) return put(o, "err: it failed to start");
            st_sh.call->set[0] = i + 1;
            main_beat++;
            uint32_t t0 = DWT_CYCCNT;
            shell_draw(&st_sh, 1, 0);
            t0 = DWT_CYCCNT - t0;
            o = put(o, what[i]); o = put(o, st_sh.state != SHELL_OFF ? "NOT_ENDED" : st_sh.why == MODFX_FAULT ? "fault" : "time");
            *o++ = ','; o = fmt_u(o, st_us(t0)); o = put(o, "us,cfsr="); o = fmt_hex(o, st_sh.end.cfsr);
            main_beat++; usb_task();
        }
        audio_take(&s);
        o = put(o, " expect=fault,time,fault ovl="); return fmt_u(o, s.overloads);
    }
    parse_float(a, &f);
    int n = f < 1 ? 1 : f > 200 ? 200 : (int)f;
    uint8_t *itcm = fxmods_code_spare(size);
    struct audio_stats s;
    audio_take(&s);
    uint32_t ovl = s.overloads, busy = audio_busy_cycles(), at = DWT_CYCCNT;
    /* avg / min / max of n draws; then one with both caches emptied before it */
    static const char *const name[] = {"shell", "itcm", "sdram", "ocram", "flash"};
    o = put(o, "ok shelltest n="); o = fmt_u(o, (uint32_t)n); o = put(o, " us avg/min/max/cold:");
    for (int k = 0; k < 5; k++) {
        const uint32_t oc = 0x20238000u;                   /* the last 32 KB of the OCRAM, unused (checked) */
        uint32_t sum = 0, lo = ~0u, hi = 0, cold = 0;
        int e = 0;
        if (k == 1) { if (!itcm) continue; st_copy((uint32_t *)(void *)itcm, (const uint32_t *)(const void *)code, size / 4u); e = st_load((uint32_t)itcm); }
        struct shell *own = k ? 0 : ui_shell_test();
        if (k == 0 && !own) continue;
        if (own) { *own->desc = st_home; ui_shell_look(&theme_now, &own->call->theme); }
        if (k == 2) e = st_load(0);
        if (k == 3) {
            if ((uint32_t)__ocram_end > oc || size > 0x8000u) continue;
            st_copy((uint32_t *)oc, (const uint32_t *)(const void *)code, size / 4u);
            shell_window(oc, 15, 0x0Bu);
            e = st_load(oc);
        }
        if (k == 4) { shell_window(RES_XIP, 18, 0x03u); e = st_load((uint32_t)code); }   /* (the flash's type stays) */
        for (int i = 0; i <= n && !e; i++) {
            if (i == n) { dcache_clean_inval_all(); icache_inval(); }
            uint32_t t0 = DWT_CYCCNT;
            e = !shell_draw(own ? own : &st_sh, 1, 0);
            t0 = st_us(DWT_CYCCNT - t0);
            if (i == n) cold = t0; else { sum += t0; if (t0 < lo) lo = t0; if (t0 > hi) hi = t0; }
            main_beat++;
            usb_task();
        }
        if (k >= 3) SHELL_WINDOW();
        *o++ = ' '; o = put(o, name[k]); *o++ = '=';
        if (e) { o = put(o, "ERR"); continue; }
        o = fmt_u(o, sum / (uint32_t)n); *o++ = '/'; o = fmt_u(o, lo); *o++ = '/'; o = fmt_u(o, hi); *o++ = '/'; o = fmt_u(o, cold);
    }
    /* what a call costs by itself, and making the description */
    if (!st_load(0)) {
        struct oss_layout lay;
        uint32_t t0 = DWT_CYCCNT;
        for (int i = 0; i < 16; i++) shell_layout(&st_sh, &lay);
        uint32_t t1 = DWT_CYCCNT;
        for (int i = 0; i < 16; i++) st_describe();
        o = put(o, " call="); o = fmt_u(o, st_us((t1 - t0) / 16u)); o = put(o, " describe="); o = fmt_u(o, st_us((DWT_CYCCNT - t1) / 16u));
    }
    audio_take(&s);
    o = put(o, " style="); o = fmt_u(o, (uint32_t)s_ui_style);
    o = put(o, " dsp="); o = fmt_u(o, (audio_busy_cycles() - busy) / ((DWT_CYCCNT - at) / 100u | 1u));
    o = put(o, "% ovl="); return fmt_u(o, s.overloads - ovl);
}
static char *shelltest_usb(char *o, const char *a)
{
    o = shelltest_run(o, a);
    if (sh_run) sh_start(sh_run);                          /* (its memory was the test shell's) */
    return o;
}
