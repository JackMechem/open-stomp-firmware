/* v2: input meters. Starts the audio clocks and both SAIs like the stock app, outputs digital
 * silence, and shows peak meters for the 4 input channels plus frame-rate and FIFO-error counters.
 * The bypass relays (GPIO2_5/6) are left as the boot program set them. */
#include "rt.h"
#include "lcd.h"
#include "audio.h"

static char *fmt_u(char *o, uint32_t v)
{
    char t[11]; int n = 0;
    do { t[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) *o++ = t[--n];
    *o = 0;
    return o;
}

/* dBFS in tenths from a Q31 magnitude; -999 for silence. */
static int db10(uint32_t p)
{
    static const uint8_t frac[8] = {0, 10, 19, 28, 35, 42, 49, 55};  /* 20log10(1+k/8) x10 */
    if (!p) return -999;
    int bits = 31 - __builtin_clz(p);
    int k = bits >= 3 ? (p >> (bits - 3)) & 7 : 0;
    return (bits - 31) * 602 / 10 + frac[k];
}

static void meter(int row, const char *name, uint32_t peak)
{
    int y = 40 + row * 34, d = db10(peak);
    char buf[16], *o = buf;
    lcd_text(4, y, name, C_GREY, C_BLACK, 1);
    if (d <= -999) { lcd_text(4, y + 16, "  -inf ", C_GREY, C_BLACK, 1); }
    else {
        int a = d < 0 ? -d : d;
        *o++ = d < 0 ? '-' : ' ';
        o = fmt_u(o, a / 10); *o++ = '.'; o = fmt_u(o, a % 10);
        *o++ = ' '; *o = 0;
        lcd_text(4, y + 16, buf, C_WHITE, C_BLACK, 1);
    }
    int len = d <= -600 ? 0 : (d + 600) * 240 / 600;              /* -60..0 dBFS -> 0..240 px */
    uint16_t c = d > -30 ? C_RED : d > -120 ? C_YELLOW : C_GREEN;
    lcd_fill(72, y + 4, len, 24, c);
    lcd_fill(72 + len, y + 4, 240 - len, 24, RGB565(30, 30, 30));
}

int main(void)
{
    lcd_init();
    lcd_text(4, 4, "v2 input meters", C_WHITE, C_BLACK, 2);
    if (audio_init()) {
        lcd_text(4, 60, "audio PLL did not lock", C_RED, C_BLACK, 2);
        for (;;) { }
    }
    audio_start();
    __asm volatile("cpsie i");

    static const char *names[AUDIO_CH] = {"SAI1 L", "SAI1 R", "SAI3 L", "SAI3 R"};
    struct audio_stats s, prev = {0};
    uint32_t ms = 0;
    for (;;) {
        led(LED_LEFT_PORT, LED_LEFT_BIT, pin_low(FS_LEFT_PORT, FS_LEFT_BIT));
        led(LED_RIGHT_PORT, LED_RIGHT_BIT, pin_low(FS_RIGHT_PORT, FS_RIGHT_BIT));
        delay_ms(100);
        ms += 100;
        audio_take(&s);
        for (int i = 0; i < AUDIO_CH; i++) meter(i, names[i], s.peak[i]);
        if (ms % 1000 == 0) {
            char buf[48], *o;
            for (int k = 0; k < 2; k++) {
                o = buf;
                *o++ = 'S'; *o++ = 'A'; *o++ = 'I'; *o++ = k ? '3' : '1'; *o++ = ' ';
                o = fmt_u(o, s.frames[k] - prev.frames[k]);
                const char *t = " fr/s  err "; while (*t) *o++ = *t++;
                o = fmt_u(o, s.errors[k]);
                *o++ = ' '; *o++ = ' '; *o = 0;
                lcd_text(4, 186 + k * 18, buf, C_GREY, C_BLACK, 1);
            }
            prev = s;
        }
    }
}
