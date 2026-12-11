/* v4: passthrough with knobs. As v3, plus the three knobs (ADC1 IN1..3) are shown and knob 1
 * (stock: master volume) sets the output level on a (x/100)^1.7 curve.
 * v3 notes: SAI1 L (the instrument input) is sent to all four outputs at unity gain.
 *   left footswitch:  mute / unmute the output (left light on = muted)
 *   right footswitch: toggle GPIO2_5/6 (right light on = high, the stock app's normal state)
 * Meters, a cycle-counter-based sample-rate measurement and error counters are shown. */
#include "rt.h"
#include "lcd.h"
#include "audio.h"
#include "adc.h"
#include "volume_curve.h"

#define RELAY_PORT GPIO2_BASE
#define RELAY_BITS ((1u << 5) | (1u << 6))

static char *put(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *fmt_u(char *o, uint32_t v)
{
    char t[11]; int n = 0;
    do { t[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) *o++ = t[--n];
    *o = 0;
    return o;
}
static int db10(uint32_t p)
{
    static const uint8_t frac[8] = {0, 10, 19, 28, 35, 42, 49, 55};
    if (!p) return -999;
    int bits = 31 - __builtin_clz(p);
    int k = bits >= 3 ? (p >> (bits - 3)) & 7 : 0;
    return (bits - 31) * 602 / 10 + frac[k];
}
static void meter(int row, const char *name, uint32_t peak)
{
    int y = 30 + row * 30, d = db10(peak);
    char buf[16], *o = buf;
    lcd_text(4, y, name, C_GREY, C_BLACK, 1);
    if (d <= -999) put(buf, "  -inf ");
    else { int a = d < 0 ? -d : d; *o++ = d < 0 ? '-' : ' '; o = fmt_u(o, a / 10); *o++ = '.'; o = fmt_u(o, a % 10); put(o, " "); }
    lcd_text(4, y + 14, buf, C_WHITE, C_BLACK, 1);
    int len = d <= -600 ? 0 : (d + 600) * 240 / 600;
    uint16_t c = d > -30 ? C_RED : d > -120 ? C_YELLOW : C_GREEN;
    lcd_fill(72, y + 4, len, 22, c);
    lcd_fill(72 + len, y + 4, 240 - len, 22, RGB565(30, 30, 30));
}

int main(void)
{
    lcd_init();
    lcd_text(4, 4, "v4d", C_WHITE, C_BLACK, 2);
    int adc_ok = adc_init(1);
    /* v4d start order: outputs on while the codecs are still unclocked, then start the codecs. */
    GPIO_DR_SET(RELAY_PORT) = RELAY_BITS;
    lcd_text(100, 12, "p0: outputs on, idle", C_YELLOW, C_BLACK, 1);
    delay_ms(1500);
    if (audio_init()) { lcd_text(4, 60, "audio PLL did not lock", C_RED, C_BLACK, 2); for (;;) { } }
    audio_start();
    __asm volatile("cpsie i");
    /* Start-up in visible phases (to locate the pop): 1 = codecs on, outputs off;
     * 2 = outputs on, silent; 3 = signal fades in. Meters run from the start. */
    audio_monitor(-1);
    int relays = 3, muted = 0, phase = 1;   /* relays: bit0 = GPIO2_5, bit1 = GPIO2_6 */
    uint32_t t_ms = 0;

    static const char *names[AUDIO_CH] = {"SAI1 L", "SAI1 R", "SAI3 L", "SAI3 R"};
    uint32_t hz = core_hz();
    struct audio_stats s, prev = {0};
    uint32_t t_prev = DWT_CYCCNT, tick = 0;
    int last_l = 0, last_r = 0;
    for (;;) {
        if (phase == 1 && t_ms >= 1500) phase = 2;
        if (phase == 2 && t_ms >= 2500) { audio_monitor(0); phase = 3; }
        {
            static int shown = 0;
            if (phase != shown) {
                static const char *ph[4] = {"", "p1: codecs started  ", "p2: waiting         ",
                                            "p3: signal on       "};
                lcd_text(100, 12, ph[phase], phase == 3 ? C_GREEN : C_YELLOW, C_BLACK, 1);
                shown = phase;
            }
        }
        int l = pin_low(FS_LEFT_PORT, FS_LEFT_BIT), r = pin_low(FS_RIGHT_PORT, FS_RIGHT_BIT);
        if (l && !last_l && phase == 3) { muted = !muted; audio_monitor(muted ? -1 : 0); }
        if (r && !last_r && phase == 3) {        /* cycle: both -> 5 only -> 6 only -> none */
            static const int next[4] = {0, 2, 0, 1};   /* 3 -> 1 -> 2 -> 0 -> 3 */
            relays = relays == 0 ? 3 : next[relays];
            uint32_t on = ((relays & 1) ? (1u << 5) : 0) | ((relays & 2) ? (1u << 6) : 0);
            GPIO_DR_SET(RELAY_PORT) = on;
            GPIO_DR_CLEAR(RELAY_PORT) = RELAY_BITS & ~on;
        }
        last_l = l; last_r = r;
        led(LED_LEFT_PORT, LED_LEFT_BIT, muted);
        led(LED_RIGHT_PORT, LED_RIGHT_BIT, relays);
        int k[3];
        static int kvol = -100;
        for (int i = 0; i < 3; i++) k[i] = adc_read(1 + i) >> 4;      /* 0..255 like stock */
        /* hysteresis like stock: ignore 1-2 count jitter, but always reach the ends */
        if (k[0] >= 0 && (k[0] - kvol > 2 || kvol - k[0] > 2 || k[0] == 0 || k[0] == 255)) kvol = k[0];
        int setting = kvol < 0 ? 0 : (kvol + 1) * 100 / 255;
        audio_set_gain(volume_curve[setting > 100 ? 100 : setting]);
        delay_ms(50);
        t_ms += 50;
        audio_take(&s);
        for (int i = 0; i < AUDIO_CH; i++) meter(i, names[i], s.peak[i]);
        if (++tick % 10 == 0) {
            uint32_t now = DWT_CYCCNT, cyc = now - t_prev;
            char buf[64], *o;
            for (int k = 0; k < 2; k++) {
                uint32_t fr = s.frames[k] - prev.frames[k];
                uint32_t rate = (uint32_t)((uint64_t)fr * hz / cyc);
                o = put(buf, k ? "SAI3 " : "SAI1 ");
                o = fmt_u(o, rate); o = put(o, " Hz err "); o = fmt_u(o, s.errors[k]);
                o = put(o, " starve "); o = fmt_u(o, s.starved[k] - prev.starved[k]); put(o, "    ");
                lcd_text(4, 152 + k * 16, buf, C_GREY, C_BLACK, 1);
            }
            o = put(buf, muted ? "output MUTED   " : "output SAI1 L  ");
            o = put(o, relays == 3 ? "GPIO2_5+6 high " : relays == 1 ? "GPIO2_5 only   " :
                       relays == 2 ? "GPIO2_6 only   " : "GPIO2_5/6 low  ");
            lcd_text(4, 188, buf, muted ? C_YELLOW : C_WHITE, C_BLACK, 1);
            o = put(buf, "knobs "); 
            for (int i = 0; i < 3; i++) { o = fmt_u(o, k[i] < 0 ? 0 : (uint32_t)k[i]); o = put(o, i < 2 ? " / " : ""); }
            o = put(o, "  vol "); o = fmt_u(o, (uint32_t)setting); o = put(o, "%");
            o = put(o, adc_ok ? " ADC CAL FAIL" : ""); put(o, "        ");
            lcd_text(4, 208, buf, adc_ok ? C_RED : C_GREY, C_BLACK, 1);
            o = put(buf, "core "); o = fmt_u(o, hz / 1000000); put(o, " MHz");
            lcd_text(4, 224, buf, C_GREY, C_BLACK, 1);
            prev = s; t_prev = now;
        }
    }
}
