/* v5: first effect chain on the block engine.
 *   knob 1 = master level, knob 2 = drive, knob 3 = tone (which physical knob is which: see screen)
 *   left footswitch  = effect on/off (crossfaded; light on = effect on)
 *   right footswitch = blend: 100% drive / 50% dry+drive (light on = 50% blend)
 * Screen: parameters, DSP load (% of the block period, last and max), in/out meters, counters. */
#include "rt.h"
#include "lcd.h"
#include "audio.h"
#include "adc.h"
#include "volume_curve.h"
#include "os_dsp.h"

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

static char *put(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *fmt_u(char *o, uint32_t v)
{
    char t[11]; int n = 0;
    do { t[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) *o++ = t[--n];
    *o = 0;
    return o;
}
static char *fmt_pct10(char *o, uint32_t tenths) { o = fmt_u(o, tenths / 10); *o++ = '.'; o = fmt_u(o, tenths % 10); return put(o, "%"); }
static int db10(uint32_t p)
{
    static const uint8_t frac[8] = {0, 10, 19, 28, 35, 42, 49, 55};
    if (!p) return -999;
    int bits = 31 - __builtin_clz(p);
    int k = bits >= 3 ? (p >> (bits - 3)) & 7 : 0;
    return (bits - 31) * 602 / 10 + frac[k];
}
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
    lcd_text(4, 4, "v5 drive", C_WHITE, C_BLACK, 2);
    int adc_err = adc_init(1);
    dsp_init(48000.0f);
    if (audio_init()) { lcd_text(4, 60, "audio PLL did not lock", C_RED, C_BLACK, 2); for (;;) { } }
    audio_set_processor(proc);
    audio_start_block(BLOCK);
    __asm volatile("cpsie i");
    delay_ms(1000);                                   /* codecs settle on silence, outputs off */
    GPIO_DR_SET(OUT_EN_PORT) = OUT_EN_BITS;          /* outputs on; level fades in (DSP glide) */

    uint32_t hz = core_hz();
    uint32_t period = (uint32_t)((uint64_t)BLOCK * hz / 48000u);   /* cycles per block */
    struct audio_stats s, prev = {0};
    int kv[3] = {-100, -100, -100};
    int last_l = 0, last_r = 0, blend = 0;
    uint32_t tick = 0, t_prev = DWT_CYCCNT;
    for (;;) {
        /* knobs with stock-like hysteresis */
        for (int i = 0; i < 3; i++) {
            int k = adc_read(1 + i) >> 4;
            if (k >= 0 && (k - kv[i] > 2 || kv[i] - k > 2 || k == 0 || k == 255)) kv[i] = k;
        }
        int setting = kv[0] < 0 ? 0 : (kv[0] + 1) * 100 / 255;
        p_level = volume_curve[setting > 100 ? 100 : setting];
        p_drive = kv[1] < 0 ? 0.3f : (float)kv[1] / 255.0f;
        p_tone = kv[2] < 0 ? 0.7f : (float)kv[2] / 255.0f;
        int l = pin_low(FS_LEFT_PORT, FS_LEFT_BIT), r = pin_low(FS_RIGHT_PORT, FS_RIGHT_BIT);
        if (l && !last_l) p_bypass = !p_bypass;
        if (r && !last_r) { blend = !blend; p_mix = blend ? 0.5f : 1.0f; }
        last_l = l; last_r = r;
        led(LED_LEFT_PORT, LED_LEFT_BIT, !p_bypass);
        led(LED_RIGHT_PORT, LED_RIGHT_BIT, blend);

        delay_ms(40);
        audio_take(&s);
        bar(40, "in", s.peak[0]);
        bar(58, "out", s.out_peak);
        if (++tick % 4 == 0) {
            char buf[64], *o;
            o = put(buf, p_bypass ? "EFFECT OFF " : "effect on  ");
            o = put(o, blend ? "blend 50%  " : "blend 100% "); put(o, "     ");
            line(82, buf, p_bypass ? C_YELLOW : C_GREEN);
            o = put(buf, "level "); o = fmt_u(o, (uint32_t)setting); o = put(o, "  drive ");
            o = fmt_u(o, (uint32_t)(p_drive * 100.0f + 0.5f)); o = put(o, "  tone ");
            o = fmt_u(o, (uint32_t)(p_tone * 100.0f + 0.5f)); put(o, "     ");
            line(100, buf, C_WHITE);
            o = put(buf, "knobs "); for (int i = 0; i < 3; i++) { o = fmt_u(o, kv[i] < 0 ? 0 : (uint32_t)kv[i]); o = put(o, i < 2 ? "/" : ""); }
            put(o, adc_err ? "  ADC CAL FAIL" : "  (1=level 2=drive 3=tone)");
            line(118, buf, adc_err ? C_RED : C_GREY);
            o = put(buf, "DSP "); o = fmt_pct10(o, (uint32_t)((uint64_t)s.dsp_cycles * 1000u / period));
            o = put(o, "  max "); o = fmt_pct10(o, (uint32_t)((uint64_t)s.dsp_cycles_max * 1000u / period));
            o = put(o, "  block "); o = fmt_u(o, BLOCK); put(o, "      ");
            line(142, buf, C_WHITE);
        }
        if (tick % 25 == 0) {
            uint32_t now = DWT_CYCCNT, cyc = now - t_prev;
            char buf[64], *o;
            o = put(buf, "rate "); o = fmt_u(o, (uint32_t)((uint64_t)(s.frames[0] - prev.frames[0]) * hz / cyc));
            o = put(o, " Hz  blocks/s "); o = fmt_u(o, (uint32_t)((uint64_t)(s.blocks - prev.blocks) * hz / cyc)); put(o, "   ");
            line(166, buf, C_GREY);
            o = put(buf, "late "); o = fmt_u(o, s.late); o = put(o, "  starve "); o = fmt_u(o, s.starved[0] + s.starved[1]);
            o = put(o, "  err "); o = fmt_u(o, s.errors[0] + s.errors[1]); put(o, "    ");
            line(184, buf, C_GREY);
            o = put(buf, "core "); o = fmt_u(o, hz / 1000000); o = put(o, " MHz  budget "); o = fmt_u(o, period); put(o, " cyc/block");
            line(202, buf, C_GREY);
            prev = s; t_prev = now;
        }
    }
}
