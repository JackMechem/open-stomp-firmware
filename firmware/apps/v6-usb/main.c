/* v6: v5 + a USB serial port (CDC-ACM, 1209:0001) for status and commands.
 *   Status line every 200 ms while the port is open:
 *     t=<s> dsp=<%> max=<%> late= starve= err= rate=<Hz> knob=<0..255> level= drive= tone= mix=
 *     bypass= fsl= fsr= in=<dBFS> out=<dBFS>
 *   Commands (one per line): drive <0..1>, tone <0..1>, mix <0..1>, level <0..1>, bypass <0|1>, help
 * Panel: knob 1 = master level (wins again as soon as it moves), left footswitch = effect on/off,
 * right footswitch = blend 50/100 %. */
#include "rt.h"
#include "lcd.h"
#include "audio.h"
#include "adc.h"
#include "volume_curve.h"
#include "os_dsp.h"
#include "usb_board.h"

#define OUT_EN_PORT GPIO2_BASE
#define OUT_EN_BITS ((1u << 5) | (1u << 6))
#define BLOCK 32

static volatile float p_drive = 0.3f, p_tone = 0.7f, p_level = 0.0f, p_mix = 1.0f;
static volatile int32_t p_bypass = 0;

static void proc(const float *in, float *out, int n)
{
    struct dsp_params p = {.gate_on = 0, .gate_thresh_db = -60, .drive_on = p_bypass ? 0.0f : 1.0f, .drive = p_drive,
                         .tone = p_tone, .mix = p_mix, .delay_on = 0, .delay_ms = 350, .delay_fb = 0, .delay_mix = 0, .level = p_level};
    dsp_process(in, out, n, &p);
}

/* ---- small formatting / parsing helpers (no libc) --------------------------------------- */
static char *put(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *fmt_u(char *o, uint32_t v)
{
    char t[11]; int n = 0;
    do { t[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) *o++ = t[--n];
    *o = 0;
    return o;
}
static char *fmt_fix(char *o, int32_t v, int dec)          /* v is value x 10^dec */
{
    if (v < 0) { *o++ = '-'; v = -v; }
    int32_t p = 1; for (int i = 0; i < dec; i++) p *= 10;
    o = fmt_u(o, (uint32_t)(v / p));
    if (dec) { *o++ = '.'; int32_t f = v % p; for (int i = dec - 1; i >= 0; i--) { int32_t q = 1; for (int k = 0; k < i; k++) q *= 10; *o++ = '0' + (char)(f / q % 10); } }
    *o = 0;
    return o;
}
static char *fmt_hex(char *o, uint32_t v)
{
    for (int i = 7; i >= 0; i--) { uint32_t n = (v >> (4 * i)) & 0xF; *o++ = (char)(n < 10 ? '0' + n : 'a' + n - 10); }
    *o = 0;
    return o;
}
static int parse_float(const char *s, float *out)
{
    float v = 0, frac = 0.1f; int neg = 0, any = 0, dot = 0;
    while (*s == ' ') s++;
    if (*s == '-') { neg = 1; s++; }
    for (; *s; s++) {
        if (*s >= '0' && *s <= '9') { any = 1; if (dot) { v += (float)(*s - '0') * frac; frac *= 0.1f; } else v = v * 10 + (float)(*s - '0'); }
        else if (*s == '.' && !dot) dot = 1;
        else break;
    }
    *out = neg ? -v : v;
    return any;
}
static int starts(const char *s, const char *w)
{
    while (*w) if (*s++ != *w++) return 0;
    return *s == ' ' || *s == 0;
}
static int db10(uint32_t p)
{
    static const uint8_t frac[8] = {0, 10, 19, 28, 35, 42, 49, 55};
    if (!p) return -999;
    int bits = 31 - __builtin_clz(p);
    int k = bits >= 3 ? (p >> (bits - 3)) & 7 : 0;
    return (bits - 31) * 602 / 10 + frac[k];
}
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void command(const char *c)
{
    float v;
    char buf[96], *o = buf;
    if (starts(c, "drive") && parse_float(c + 5, &v)) { p_drive = clamp01(v); o = put(o, "ok drive"); }
    else if (starts(c, "tone") && parse_float(c + 4, &v)) { p_tone = clamp01(v); o = put(o, "ok tone"); }
    else if (starts(c, "mix") && parse_float(c + 3, &v)) { p_mix = clamp01(v); o = put(o, "ok mix"); }
    else if (starts(c, "level") && parse_float(c + 5, &v)) { p_level = clamp01(v); o = put(o, "ok level"); }
    else if (starts(c, "bypass") && parse_float(c + 6, &v)) { p_bypass = v != 0; o = put(o, "ok bypass"); }
    else if (starts(c, "help")) o = put(o, "commands: drive|tone|mix|level <0..1>, bypass <0|1>, help");
    else { o = put(o, "? "); o = put(o, c); }
    put(o, "\r\n");
    usb_write(buf);
}

/* ---- screen ----------------------------------------------------------------------------- */
static void bar(int y, const char *name, uint32_t peak)
{
    int d = db10(peak), len = d <= -600 ? 0 : (d + 600) * 220 / 600;
    uint16_t c = d > -30 ? C_RED : d > -120 ? C_YELLOW : C_GREEN;
    lcd_text(4, y, name, C_GREY, C_BLACK, 1);
    lcd_fill(56, y + 2, len, 12, c);
    lcd_fill(56 + len, y + 2, 220 - len, 12, RGB565(30, 30, 30));
}
static void line(int y, const char *s, uint16_t c) { lcd_text(4, y, s, c, C_BLACK, 1); }

int main(void)
{
    lcd_init();
    lcd_text(4, 4, "v6g usb", C_WHITE, C_BLACK, 2);
    int adc_err = adc_init(1);
    dsp_init(48000.0f);
    if (audio_init()) { lcd_text(4, 60, "audio PLL did not lock", C_RED, C_BLACK, 2); for (;;) { } }
    audio_set_processor(proc);
    audio_start_block(BLOCK);
    usb_init();
    __asm volatile("cpsie i");
    uint32_t t_start = DWT_CYCCNT;
    while ((uint32_t)(DWT_CYCCNT - t_start) < 1000u * CYCLES_PER_MS) usb_task();   /* settle, outputs off */
    GPIO_DR_SET(OUT_EN_PORT) = OUT_EN_BITS;

    uint32_t hz = core_hz();
    uint32_t period = (uint32_t)((uint64_t)BLOCK * hz / 48000u);
    struct audio_stats s = {0}, prev_rate = {0};
    int kv = -100, last_l = 0, last_r = 0, blend = 0;
    uint32_t ms = 0, last_ui = 0, last_status = 0, last_rate_ms = 0, rate = 0, t_prev = DWT_CYCCNT, t_rate = DWT_CYCCNT;
    uint32_t pk_in = 0, pk_out = 0, dmax = 0;
    for (;;) {
        usb_task();
        char cmd[96];
        if (usb_read_line(cmd, sizeof cmd)) command(cmd);
        uint32_t now = DWT_CYCCNT;
        ms += (now - t_prev) / CYCLES_PER_MS; t_prev += ((now - t_prev) / CYCLES_PER_MS) * CYCLES_PER_MS;

        if (ms - last_ui >= 40) {
            last_ui = ms;
            int k = adc_read(1) >> 4;
            if (k >= 0 && (k - kv > 2 || kv - k > 2 || k == 0 || k == 255)) {
                kv = k;
                int setting = (kv + 1) * 100 / 255;
                p_level = volume_curve[setting > 100 ? 100 : setting];
            }
            int l = pin_low(FS_LEFT_PORT, FS_LEFT_BIT), r = pin_low(FS_RIGHT_PORT, FS_RIGHT_BIT);
            if (l && !last_l) p_bypass = !p_bypass;
            if (r && !last_r) { blend = !blend; p_mix = blend ? 0.5f : 1.0f; }
            last_l = l; last_r = r;
            led(LED_LEFT_PORT, LED_LEFT_BIT, !p_bypass);
            led(LED_RIGHT_PORT, LED_RIGHT_BIT, blend);
            audio_take(&s);
            if (s.peak[0] > pk_in) pk_in = s.peak[0];
            if (s.out_peak > pk_out) pk_out = s.out_peak;
            if (s.dsp_cycles_max > dmax) dmax = s.dsp_cycles_max;
            bar(40, "in", s.peak[0]);
            bar(58, "out", s.out_peak);
            char buf[64], *o;
            o = put(buf, p_bypass ? "EFFECT OFF  " : "effect on   ");
            o = put(o, usb_connected() ? "usb: open    " : "usb: closed  "); put(o, "  ");
            line(82, buf, p_bypass ? C_YELLOW : C_GREEN);
            o = put(buf, "level "); o = fmt_fix(o, (int32_t)(p_level * 100.0f), 2);
            o = put(o, " drive "); o = fmt_fix(o, (int32_t)(p_drive * 100.0f), 2);
            o = put(o, " tone "); o = fmt_fix(o, (int32_t)(p_tone * 100.0f), 2); put(o, "   ");
            line(100, buf, C_WHITE);
            o = put(buf, "DSP "); o = fmt_fix(o, (int32_t)((uint64_t)s.dsp_cycles * 1000u / period), 1);
            o = put(o, "%  rate "); o = fmt_u(o, rate); put(o, " Hz     ");
            line(124, buf, C_GREY);
            struct usb_diag u;
            usb_get_diag(&u);
            o = put(buf, "irq112 "); o = fmt_u(o, u.irq112); o = put(o, " irq113 "); o = fmt_u(o, u.irq113);
            o = put(o, u.mounted ? "  MOUNTED" : "  not mounted"); put(o, "   ");
            line(140, buf, u.mounted ? C_GREEN : C_YELLOW);
            o = put(buf, "ev rs "); o = fmt_u(o, u.ev_rst_start); o = put(o, "/"); o = fmt_u(o, u.ev_rst_end);
            o = put(o, " su "); o = fmt_u(o, u.ev_setup); o = put(o, " oth "); o = fmt_u(o, u.ev_other);
            o = put(o, " rdy "); o = fmt_u(o, u.task_ready); put(o, "    ");
            line(156, buf, C_WHITE);
            o = put(buf, "setup ");
            for (int i = 0; i < 8; i++) { uint32_t b = u.setup[i]; *o++ = "0123456789abcdef"[b >> 4]; *o++ = "0123456789abcdef"[b & 15]; *o++ = ' '; }
            o = put(o, "t "); o = fmt_u(o, u.task_calls % 100000u); put(o, " ");
            line(172, buf, C_WHITE);
            o = put(buf, "rst "); o = fmt_u(o, u.n_reset); o = put(o, " setup "); o = fmt_u(o, u.n_setup);
            o = put(o, " portchg "); o = fmt_u(o, u.n_portchg); o = put(o, " SEI "); o = fmt_u(o, u.n_sei);
            o = put(o, " bus "); o = fmt_u(o, u.sbuscfg); put(o, "   ");
            line(188, buf, u.n_sei ? C_RED : C_GREY);
            o = put(buf, "desc "); o = fmt_u(o, u.n_devdesc); o = put(o, "/"); o = fmt_u(o, u.n_cfgdesc);
            o = put(o, " pr "); o = fmt_hex(o, u.prime); o = put(o, " st "); o = fmt_hex(o, u.stat); put(o, " ");
            line(204, buf, C_WHITE);
            o = put(buf, "in "); o = fmt_hex(o, u.qh1_next); o = put(o, " "); o = fmt_hex(o, u.qh1_token);
            o = put(o, " "); o = fmt_hex(o, u.qtd_token); put(o, " ");
            line(220, buf, C_WHITE);
        }
        if (ms - last_rate_ms >= 1000) {
            uint32_t c = DWT_CYCCNT - t_rate;
            rate = (uint32_t)((uint64_t)(s.frames[0] - prev_rate.frames[0]) * hz / (c ? c : 1));
            prev_rate = s; t_rate += c; last_rate_ms = ms;
        }
        if (ms - last_status >= 200 && usb_connected()) {
            last_status = ms;
            char b[220], *o = b;
            o = put(o, "t="); o = fmt_fix(o, (int32_t)(ms / 100), 1);
            o = put(o, " dsp="); o = fmt_fix(o, (int32_t)((uint64_t)s.dsp_cycles * 1000u / period), 1);
            o = put(o, " max="); o = fmt_fix(o, (int32_t)((uint64_t)dmax * 1000u / period), 1);
            o = put(o, " late="); o = fmt_u(o, s.late);
            o = put(o, " starve="); o = fmt_u(o, s.starved[0] + s.starved[1]);
            o = put(o, " err="); o = fmt_u(o, s.errors[0] + s.errors[1]);
            o = put(o, " rate="); o = fmt_u(o, rate);
            o = put(o, " knob="); o = fmt_u(o, kv < 0 ? 0 : (uint32_t)kv);
            o = put(o, " level="); o = fmt_fix(o, (int32_t)(p_level * 1000.0f), 3);
            o = put(o, " drive="); o = fmt_fix(o, (int32_t)(p_drive * 1000.0f), 3);
            o = put(o, " tone="); o = fmt_fix(o, (int32_t)(p_tone * 1000.0f), 3);
            o = put(o, " mix="); o = fmt_fix(o, (int32_t)(p_mix * 1000.0f), 3);
            o = put(o, " bypass="); o = fmt_u(o, (uint32_t)p_bypass);
            o = put(o, " fsl="); o = fmt_u(o, (uint32_t)last_l);
            o = put(o, " fsr="); o = fmt_u(o, (uint32_t)last_r);
            o = put(o, " in="); { int d = db10(pk_in); o = d <= -999 ? put(o, "-inf") : fmt_fix(o, d, 1); }
            o = put(o, " out="); { int d = db10(pk_out); o = d <= -999 ? put(o, "-inf") : fmt_fix(o, d, 1); }
            o = put(o, adc_err ? " adc=CALFAIL" : "");
            put(o, "\r\n");
            usb_write(b);
            pk_in = pk_out = dmax = 0;
        }
    }
}
