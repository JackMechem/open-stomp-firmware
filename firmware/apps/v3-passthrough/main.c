/* v3: passthrough. SAI1 L (the instrument input) is sent to all four outputs at unity gain.
 *   left footswitch:  mute / unmute the output (left light on = muted)
 *   right footswitch: toggle GPIO2_5/6 (right light on = high, the stock app's normal state)
 * Meters, a cycle-counter-based sample-rate measurement and error counters are shown. */
#include "rt.h"
#include "lcd.h"
#include "audio.h"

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
    lcd_text(4, 4, "v3 passthrough", C_WHITE, C_BLACK, 2);
    if (audio_init()) { lcd_text(4, 60, "audio PLL did not lock", C_RED, C_BLACK, 2); for (;;) { } }
    audio_start();
    __asm volatile("cpsie i");
    delay_ms(50);                                   /* let the codecs settle on silence */
    GPIO_DR_SET(RELAY_PORT) = RELAY_BITS;            /* stock's normal-play state */
    int relays = 1, muted = 0;
    audio_monitor(0);                                /* SAI1 L -> all outputs */

    static const char *names[AUDIO_CH] = {"SAI1 L", "SAI1 R", "SAI3 L", "SAI3 R"};
    uint32_t hz = core_hz();
    struct audio_stats s, prev = {0};
    uint32_t t_prev = DWT_CYCCNT, tick = 0;
    int last_l = 0, last_r = 0;
    for (;;) {
        int l = pin_low(FS_LEFT_PORT, FS_LEFT_BIT), r = pin_low(FS_RIGHT_PORT, FS_RIGHT_BIT);
        if (l && !last_l) { muted = !muted; audio_monitor(muted ? -1 : 0); }
        if (r && !last_r) {
            relays = !relays;
            if (relays) GPIO_DR_SET(RELAY_PORT) = RELAY_BITS; else GPIO_DR_CLEAR(RELAY_PORT) = RELAY_BITS;
        }
        last_l = l; last_r = r;
        led(LED_LEFT_PORT, LED_LEFT_BIT, muted);
        led(LED_RIGHT_PORT, LED_RIGHT_BIT, relays);
        delay_ms(50);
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
            o = put(o, relays ? "GPIO2_5/6 high " : "GPIO2_5/6 low  ");
            lcd_text(4, 188, buf, muted ? C_YELLOW : C_WHITE, C_BLACK, 1);
            o = put(buf, "core "); o = fmt_u(o, hz / 1000000); put(o, " MHz  L=mute R=gpio2_5/6");
            lcd_text(4, 208, buf, C_GREY, C_BLACK, 1);
            prev = s; t_prev = now;
        }
    }
}
