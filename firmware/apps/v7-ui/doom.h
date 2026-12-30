/* Doom, from Open Stomp Manager (firmware/doom): the firmware's side. The Manager sends the game's image and its data into the
 * looper's memory over USB, and "doom <bytes of data>" starts it. Nothing is written to flash: the pedal restarts when the game
 * ends, and is as it was. Included by main.c.
 *   doom load        empties the looper; loopwrite then takes the whole of its memory. Answers where it starts (base=)
 *   doom <bytes>     starts the game; "doom stop" then restarts the pedal, and nothing else is answered
 * The game runs in the sandbox a shell runs in (modfx_guest): it reaches its own memory only, and one that hangs or crashes is
 * ended. The sound goes on as it was, with the game's over it. (In ITCM with its texts: the resource area is full.) */
#include "shell.h"
#include "../../doom/doom_abi.h"
#define DOOM_LIMIT 7200u                                   /* ticks: 1.2 s in one go (it gives the pedal back at every picture) */
#define DOOM_REG_RAM  13                                   /* the MPU regions a shell has; no shell runs again before a restart */
#define DOOM_REG_CODE 14
static uint32_t doom_go;                                   /* the main loop starts it: the bytes of data */

static int doom_ok(uint32_t wad)
{
    const struct doom_header *h = (const struct doom_header *)DOOM_CODE;
    return h->magic == DOOM_MAGIC && h->abi == DOOM_ABI && h->size <= DOOM_RAM - DOOM_CODE && (h->entry & 1u) &&
           h->entry - DOOM_CODE < h->size && wad >= 12u && wad <= DOOM_WAD_MAX;
}
__attribute__((noinline)) static char *doom_usb(char *o, const char *a)
{
    static const char ITCM_RO load[] = "load", ITCM_RO ok[] = "ok doom", ITCM_RO base[] = "ok doom base=",
        ITCM_RO err[] = "err doom load | <bytes> (over USB, after loopwrite)";
    if (out_ble || fx_sandbox) return put(o, err);
    if (word(a, load)) {
        while (looper_poll(&LP, 0)) { }
        uint32_t pm = irq_save();
        looper_empty(&LP);
        irq_restore(pm);
        loop_load_len = LP.total;
        *(volatile uint32_t *)DOOM_CODE = 0;               /* (an older image isn't one) */
        return fmt_u(put(o, base), (uint32_t)LP.mem);
    }
    uint32_t n = 0;
    parse_u(a, &n);
    if (LP.state != LOOP_EMPTY || !loop_load_len || !doom_ok(n)) return put(o, err);
    doom_go = n;
    return put(o, ok);
}

/* the audio interrupt: the pedal's sound as ever, and the game's over it, at the volume knob's level */
static void doom_sound(const float *in, float *l, float *r, int n)
{
    struct doom_call *c = (struct doom_call *)DOOM_RAM;
    proc(in, l, r, n);
    uint32_t at = c->snd_rd, g = c->snd_wr - at;
    float k = level * (1.0f / 32768.0f);
    for (int i = 0; i < n && g - 1u < DOOM_SND; i++, at++, g--) {
        l[i] += (float)c->snd[at % DOOM_SND][0] * k;
        r[i] += (float)c->snd[at % DOOM_SND][1] * k;
    }
    c->snd_rd = at;
}

__attribute__((noreturn)) static void doom_restart(void)
{
    __asm volatile("cpsid i\n dsb");
    REG32(0xE000ED0Cu) = 0x05FA0004u;                      /* SYSRESETREQ */
    __asm volatile("dsb");
    for (;;) { }
}

static uint32_t doom_pics;
/* `doom` while it runs: how it goes */
static void doom_status(uint32_t ms, int over, int why, const struct modfx_end *end)
{
    static const char ITCM_RO a[] = "ok doom ms=", ITCM_RO b[] = " pictures=", ITCM_RO c[] = " stopped=", ITCM_RO d[] = " lost=",
        ITCM_RO e[] = " semc=", ITCM_RO f[] = " at=";
    char s[160], *o = put(s, a);
    o = fmt_u(o, ms);
    o = put(o, b); o = fmt_u(o, doom_pics);
    o = put(o, c); o = fmt_u(o, (uint32_t)(over != 0));
    if (why) { *o++ = ':'; o = fmt_hex(o, end->pc); *o++ = ':'; o = fmt_hex(o, end->cfsr); *o++ = ':'; o = fmt_hex(o, end->addr); }
    o = put(o, d); o = fmt_u(o, modfx_lost.n);
    o = put(o, e); o = fmt_u(o, modfx_lost.semc);
    o = put(o, f);
    for (int i = 0; i < 4; i++) { if (i) *o++ = ','; o = fmt_hex(o, modfx_lost.pc[i]); }
    *o++ = '\r'; *o++ = '\n'; *o = 0;
    out_write(s);
}

__attribute__((noinline, noreturn)) static void doom_run(void)
{
    static const char ITCM_RO stop[] = "doom stop", ITCM_RO name[] = "doom", ITCM_RO busy[] = "err doom is running\r\n", ITCM_RO died[] = "Doom stopped",
        ITCM_RO press[] = "Press the knob";
    struct doom_call *c = (struct doom_call *)DOOM_RAM;
    if (set_pending) settings_all_save();
    for (uint32_t *p = (uint32_t *)DOOM_RAM; p < (uint32_t *)DOOM_FB; p++) *p = 0;
    c->wad_size = doom_go;
    c->model = (uint32_t)hw_model;
    uint32_t pm = irq_save();
    dcache_clean_inval_all();
    __asm volatile("dsb\n isb");
    /* 0x80800000 to the end, by eighths of 32 MB: the game's while it runs; its code: read and run only (the higher region wins) */
    shell_region(DOOM_REG_RAM, 0x80000000u, 25, 0x03u, 1u, 1u, 0x0Bu);
    shell_region(DOOM_REG_CODE, DOOM_CODE, 20, 0u, 2u, 0u, 0x0Bu);
    __asm volatile("dsb\n isb");
    irq_restore(pm);
    icache_inval();
    audio_set_processor2(doom_sound);
    struct modfx_end end = {0};
    int why = 0;
    modfx_lost = (struct modfx_lost){.most = 10000u};
    REG32(0x402F003Cu) = 0xFu;                             /* (SEMC INTR: written ones clear) */
    doom_pics = 0;
    uint32_t entry = ((const struct doom_header *)DOOM_CODE)->entry, ms = 0, rest = 0, last = DWT_CYCCNT, last_in = 0;
    int over = 0;
    for (;;) {
        main_beat++;
        usb_task();
        char cmd[96];
        if (usb_read_line(cmd, sizeof cmd)) {
            if (word(cmd, stop)) doom_restart();
            if (word(cmd, name)) doom_status(ms, over, why, &end);
            else out_write(busy);
        }
        uint32_t t = DWT_CYCCNT, d = (t - last + rest) / CYCLES_PER_MS;
        rest = t - last + rest - d * CYCLES_PER_MS; last = t; ms += d;
        main_ms += d;
        if (ms - last_in >= 10u) {
            last_in = ms;
            int k = adc_read(vol_ch) >> 4, set = (k + 1) * 100 / 255;
            if (k >= 0) level = volume_curve[set > 100 ? 100 : set];
            power_update(main_ms, usb_host_present(), set_charge_usb > 0.5f);
        }
        uint32_t b = (bt_down & 15u) | (bt_down >> BT_MOD0 & 127u) << 4;   /* (doom_abi.h: the same order) */
        lcd_flush();
        if (over) {                                        /* it failed: why, until the knob is pressed */
            if (b & DOOM_B_KNOB) { if (over > 1) doom_restart(); } else over = 2;
            continue;
        }
        irq_off();
        int turn = enc_steps; enc_steps = 0;
        irq_on();
        c->ms = ms;
        c->buttons = b;
        c->turn += s_knob_rev > 0.5f ? -turn : turn;
        why = modfx_guest(entry, c, DOOM_STACK, DOOM_REG_RAM, DOOM_LIMIT, &end);
        if (!ms) ms = 1;                                   /* (0: its first call) */
        uint32_t st = why ? DOOM_ERROR : c->state;
        if (st == DOOM_FRAME) {
            while (!lcd_idle()) { lcd_flush(); usb_task(); main_beat++; }   /* (the last picture is on its way) */
            lcd_blit(0, LCD_H, (const uint16_t *)DOOM_FB);
            doom_pics++;
        } else if (st == DOOM_QUIT) doom_restart();
        else if (st != DOOM_WAIT) {
            char m[48], *o = m;
            if (why) { o = fmt_hex(o, end.pc); *o++ = ' '; o = fmt_hex(o, end.cfsr); *o++ = ' '; fmt_hex(o, end.addr); }
            else { for (int i = 0; i < 39 && c->msg[i]; i++) *o++ = c->msg[i]; *o = 0; }
            lcd_fill(0, 0, LCD_W, LCD_H, 0);
            lcd_text(4, 60, died, 0xFFFF, 0, 2);
            lcd_text(4, 110, m, 0xFFFF, 0, 1);
            lcd_text(4, 150, press, 0xFFFF, 0, 1);
            over = 1;
        }
    }
}
