/* Shells in the sandbox (drivers/shell.c), for tests/shell_check.py: included by main.c with QEMU_SHELLS. The pack holds
 * the effects first (chorus, poke), then the shells (tiny, tiny built in place, crimes). */
#include "../../drivers/shell.h"
#include "font8x16.h"
enum { S_CHORUS, S_POKE, S_TINY, S_TINY_PIE, S_CRIMES, S_NEW_ABI };

static struct shell sh;
static struct oss_glyph gl[95];
static uint8_t gpx[95 * 64];
static struct oss_font fonts[OSS_FONTS];

static uint32_t fb_hash(void)
{
    uint32_t h = 2166136261u;
    const uint32_t *p = (const uint32_t *)(const void *)sh.fb;
    for (int i = 0; i < OSS_W * OSS_H / 2; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static void str(char *d, const char *s) { while ((*d++ = *s++)) { } }
/* a Home to draw */
static void describe(void)
{
    static const char *const ids[8] = {"Gate", "OD", "Amp", "Cab", "EQ", "Mod", "Dly", "Rvb"};
    struct oss_desc *d = sh.desc;
    for (uint32_t i = 0; i < OSS_DESC_ROOM; i++) ((uint8_t *)d)[i] = 0;
    d->h.size = sizeof d->h + sizeof d->u.home; d->h.kind = OSS_HOME; d->h.model = OSS_DUAL_STOMP_LITE;
    d->h.flags = OSS_F_SHOW_DSP; d->h.dsp_load = 78; d->h.bpm = 120;
    struct oss_home *h = &d->u.home;
    h->flags = OSS_H_SCENES | OSS_H_BAR; h->preset = 12; h->nblocks = 8; h->block = -1; h->stop = OSS_NO_STOP;
    str(h->name, "Clean Chorus");
    for (int i = 0; i < 4; i++) { str(h->scenes[i], "Scene 1"); h->scenes[i][6] = (char)('1' + i); }
    for (int i = 0; i < 8; i++) {
        str(h->blocks[i].id, ids[i]); h->blocks[i].flags = i & 1 ? OSS_B_ON : 0;
        h->blocks[i].color = 0xFD80; h->blocks[i].bg = 0x3182;
    }
    str(h->fs[0].label, "11 Lead"); str(h->fs[1].label, "13 Ambient"); h->fs[0].led = 0xF800; h->fs[1].led = 0x07E0;
    sh.call->theme = (struct oss_theme){0x0862, 0x18E4, 0x3187, 0xFD86, 0xEF7D, 0x94B4, 0x528B, 0x10A3, 0, 0, 0, 0};
}
static int start(int fi, uint32_t code)
{
    uint32_t n;
    const uint8_t *f = file(fi, &n);
    int r = shell_load(&sh, f, n, code, fonts);
    if (!r) r = shell_start(&sh, OSS_DUAL_STOMP_LITE, 1);
    return r;
}
static void quiet(void) { pace = 0; uint32_t t = ticks; while (ticks - t < 8) { } chain[0] = chain[1] = 0; }
static uint32_t cycles(void) { return ticks * 4167u + (4166u - REG32(0xE000E018u)); }    /* 25 MHz; 40 instructions each */

static void shells(void)
{
    uint32_t n, t;
    for (int i = 0; i < 95; i++) {                         /* the 8 x 16 font, as the shells get theirs */
        gl[i] = (struct oss_glyph){(uint16_t)(i * 64), 8, 16, 0, 0, 8, 0};
        for (int x = 0; x < 8; x++)
            for (int y = 0; y < 16; y++)
                if (font8x16[i][y] >> (7 - x) & 1) gpx[i * 64 + (x * 16 + y) / 2] |= (uint8_t)(15u << (y & 1) * 4);
    }
    for (int i = 0; i < 4; i++) fonts[i] = (struct oss_font){gl, gpx, 16, 12, {0, 0}};

    check(shell_init() == 0, "shell_init", 0);
    shell_limit_start = 300; shell_limit_draw = 600;       /* 0.1 s */
    check(load(&A, S_CHORUS, CODE_A, RAM_A, knobs[0]) == 0 && modfx_start(&A, 48000.0f) == 0, "chorus: started", 0);
    hash_at = 64;
    dsp_reset(); chain[0] = &A; run_blocks(64); quiet();
    uint32_t alone = hash_then;
    out_s("hash chorus alone "); out_x(alone); out_s("\n");

    /* 1. it draws; the same picture from each place its code can be */
    check(start(S_TINY, 0) == 0 && sh.state == SHELL_READY, "tiny: loaded and started", (uint32_t)sh.state);
    describe();
    t = cycles();
    uint32_t bands = shell_draw(&sh, 1, 0);
    t = cycles() - t;
    uint32_t pic = fb_hash();
    out_s("     drawing Home: thousand instructions, about "); out_u(t * 40u / 1000u); out_s("\n");
    check(bands == OSS_ALL_BANDS && sh.fb[0] == 0x0862 && pic != 0, "tiny: drew Home", bands);
    struct oss_layout lay;
    check(shell_layout(&sh, &lay) == 1 && lay.nstops == 3 && lay.stop[0].turn == OSS_A_PRESET, "tiny: its knob stops", lay.nstops);
    sh.desc->h.kind = OSS_TUNER;
    int no = 0;
    check(shell_draw(&sh, 1, &no) == 0 && no == 1 && sh.state == SHELL_READY, "tiny: a screen it doesn't draw", (uint32_t)no);
    const uint8_t *f = file(S_TINY_PIE, &n), *code = shell_code(f, n);
    shell_window((uint32_t)code, 16, 0x03u);            /* (in place, as from flash; write-back without write allocate) */
    check(((uint32_t)code & 0xFFFFu) + 4096u < 0x10000u, "(the window holds it)", 0);
    int r = start(S_TINY_PIE, (uint32_t)code);
    describe();
    check(r == 0 && shell_draw(&sh, 1, 0) == OSS_ALL_BANDS && fb_hash() == pic, "in place: the same picture", (uint32_t)r);
    f = file(S_TINY, &n);
    if (shell_code(f, n) && ((const struct oss_header *)f)->nreloc)
        check(shell_load(&sh, f, n, (uint32_t)shell_code(f, n), fonts) == MODFX_E_LAYOUT, "in place with addresses: refused", 0);
    SHELL_WINDOW();

    /* 2. interrupted by effects: 1500 blocks a second, on average more than one in every draw */
    check(start(S_TINY, 0) == 0, "tiny: again", 0);
    describe();
    dsp_reset(); hash_then = 0; chain[0] = &A;
    load(&A, S_CHORUS, CODE_A, RAM_A, knobs[0]); modfx_start(&A, 48000.0f);
    pace = 1;
    uint32_t same = 0, least = ~0u;
    for (int i = 0; i < 60; i++) {
        for (uint32_t k = 0; k < OSS_W * OSS_H; k++) sh.fb[k] = 0;
        uint32_t b = blocks;
        same += shell_draw(&sh, 1, 0) == OSS_ALL_BANDS && fb_hash() == pic;
        if (blocks - b < least) least = blocks - b;
    }
    quiet();
    check(same == 60, "interrupted: 60 pictures all the same", same);
    check(least > 0, "interrupted: effect blocks in every draw, at least", least);
    check(hash_then == alone && A.state == MODFX_READY, "interrupted: chorus plays what it plays alone", blocks);

    /* 2b. build 187: the DSP's time doesn't count: at ~80 % a picture takes several times as long, and isn't ended for it */
    check(start(S_TINY, 0) == 0, "tiny: with a busy DSP", 0);
    describe();
    shell_draw(&sh, 1, 0);
    uint32_t own = sh.end.ticks, keep = shell_limit_draw, keep_all = modfx_limit_all;
    shell_limit_draw = own + 2u;
    chain[0] = 0; heavy = 3; pace = 4;
    bands = shell_draw(&sh, 1, 0);
    uint32_t all = sh.end.all, lim = shell_limit_draw;
    quiet(); heavy = 0;
    out_s("     busy DSP: ticks alone "); out_u(own); out_s(", limit "); out_u(lim); out_s(", then all "); out_u(all); out_s("\n");
    check(bands == OSS_ALL_BANDS && sh.state == SHELL_READY && all > lim, "busy DSP: past the limit in all, not its own: it drew", all);
    start(S_CRIMES, 0); describe(); sh.call->set[0] = 2;
    shell_limit_draw = ~0u; modfx_limit_all = 800;
    heavy = 3; pace = 4;
    shell_draw(&sh, 1, 0);
    quiet(); heavy = 0;
    check(sh.state == SHELL_OFF && sh.why == MODFX_TIME && sh.end.all <= 820u, "busy DSP: one that never returns ends at the other limit", sh.end.all);
    shell_limit_draw = keep; modfx_limit_all = keep_all;
    check(start(S_TINY, 0) == 0, "tiny: once more", 0);
    describe();

    /* 3. what an effect can do to a shell it interrupted: nothing. poke writes to the shell's pixels (its knob: 0 reads) */
    for (int c = 0; c < 2; c++) {
        load(&B, S_POKE, CODE_B, RAM_B, knobs[0]); modfx_start(&B, 48000.0f);
        knobs[0][0] = (float)c;
        chain[0] = &B; pace = 1;
        for (int i = 0; i < 10 && B.state == MODFX_READY; i++) bands = shell_draw(&sh, 1, 0);
        quiet();
        check(B.state == MODFX_OFF && B.why == MODFX_FAULT && B.addr == (uint32_t)SHELL_RAM + 0x10000u, c ? "an effect writing "
              "the shell's memory: the effect is off" : "an effect reading the shell's memory: the effect is off", (uint32_t)B.why);
        check(sh.state == SHELL_READY && bands == OSS_ALL_BANDS && fb_hash() == pic, "and the shell drew on, unspoilt", 0);
    }

    /* 3b. build 193: a late error is let pass only when it came on the peripheral bus alone (QEMU makes none) */
    check(modfx_late(0x400u, 4u) && !modfx_late(0x400u, 8u) && !modfx_late(0x400u, 0x20Cu) && !modfx_late(0x400u, 0u) && !modfx_late(0x8200u, 4u)
          && !modfx_late(0x82u, 4u), "late errors: only the peripheral bus's pass", 0);

    /* 4. what a shell can do wrong: it is ended, nothing else changes, the sound goes on */
    static const struct { const char *name; int want; } crime[] = {
        {"none", MODFX_OK}, {"writes the firmware's memory", MODFX_FAULT}, {"never returns", MODFX_TIME},
        {"jumps into nowhere", MODFX_FAULT}, {"writes an effect's memory", MODFX_FAULT}, {"reads an effect's memory", MODFX_FAULT},
        {"runs out of stack", MODFX_FAULT}, {"stack pointer at the edge, with floats", MODFX_FAULT},
        {"writes its own code", MODFX_FAULT}, {"runs its data", MODFX_FAULT}, {"undefined instruction", MODFX_FAULT},
        {"reads a peripheral", MODFX_FAULT}, {"svc early", MODFX_OK}, {"writes past its memory", MODFX_FAULT},
        {"masks interrupts and loops", MODFX_TIME}, {"spoils its own call", MODFX_OK}, {"a breakpoint", MODFX_FAULT},
        {"stack pointer nowhere", MODFX_FAULT}, {"loops with floats", MODFX_TIME},
        {"writes before its memory", MODFX_FAULT}, {"writes a peripheral", MODFX_FAULT},
    };
    for (unsigned c = 0; c < sizeof crime / sizeof crime[0]; c++) {
        load(&A, S_CHORUS, CODE_A, RAM_A, knobs[0]); defaults(&A, knobs[0], file(S_CHORUS, &n)); modfx_start(&A, 48000.0f);
        r = start(S_CRIMES, 0);
        describe();
        sh.call->set[0] = (int32_t)c;
        dsp_reset(); hash_then = 0; chain[0] = &A; pace = 1;
        shell_draw(&sh, 1, 0);
        uint32_t b = blocks;
        while (blocks < 64 || blocks == b) { }             /* (the sound goes on after it) */
        quiet();
        int got = sh.state == SHELL_OFF ? sh.why : MODFX_OK;
        out_s("     shell: "); out_s(crime[c].name); out_s(": why "); out_u((uint32_t)got); out_s(", pc "); out_x(sh.end.pc);
        out_s(", cfsr "); out_x(sh.end.cfsr); out_s(", address "); out_x(sh.end.addr); out_s(", ticks "); out_u(sh.end.ticks); out_s("\n");
        check(r == 0 && got == crime[c].want && sentinel_ok() && A.state == MODFX_READY && hash_then == alone, crime[c].name, (uint32_t)got);
        if (c == 20) check(!modfx_late(sh.end.cfsr, 4u), "and that isn't taken for a late error of someone else's", sh.end.cfsr);
        if (c == 15) {
            sh.call->set[0] = 0;
            check(shell_draw(&sh, 1, 0) == OSS_ALL_BANDS && sh.call->fb == sh.fb, "and the next call is set right again", 0);
        }
    }
    check(start(S_TINY, 0) == 0, "after all that a good one starts", 0);
    describe();
    check(shell_draw(&sh, 1, 0) == OSS_ALL_BANDS && fb_hash() == pic, "and draws the same picture", 0);

    /* 5. damaged files */
    f = file(S_TINY, &n);
    static uint8_t cp[8192] __attribute__((aligned(32)));
    check(n < sizeof cp, "the file fits the test's buffer", n);
    for (uint32_t i = 0; i < n; i++) cp[i] = f[i];
    cp[n / 2] ^= 1u;
    check(shell_load(&sh, cp, n, 0, fonts) == MODFX_E_CRC && sh.state == SHELL_EMPTY, "damaged: CRC", 0);
    cp[n / 2] ^= 1u;
    struct oss_header *h = (struct oss_header *)(void *)cp;
#define TRY(field, v, want, what) do { __typeof__(h->field) k_ = h->field; h->field = v; h->crc = 0; h->crc = crc32_image(cp, n, 12); \
        int e_ = shell_load(&sh, cp, n, 0, fonts); check(e_ == want && shell_start(&sh, 2, 1) != 0, what, (uint32_t)-e_); \
        h->field = k_; h->crc = 0; h->crc = crc32_image(cp, n, 12); } while (0)
    TRY(abi, 99, MODFX_E_FORMAT, "another ABI: refused");
    TRY(arena, 0x90000u, MODFX_E_ROOM, "more memory than there is: refused");
    TRY(stack, 0xFFFFFFF8u, MODFX_E_LAYOUT, "an absurd stack: refused");
    TRY(code_size, h->code_size + 8u, MODFX_E_LAYOUT, "sizes that don't add up: refused");
    TRY(entry, 0x10001u, MODFX_E_LAYOUT, "an entry outside: refused");
    check(shell_load(&sh, cp, n - 4, 0, fonts) == MODFX_E_FORMAT, "cut short: refused", 0);
    check(shell_load(&sh, cp, n, 0, fonts) == 0, "the same file, repaired, loads", 0);
    check(sentinel_ok(), "the firmware's memory untouched throughout", 0);
}
