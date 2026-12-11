/* v1: first pixels. Title, three colour bars (to check RGB565 byte order), live footswitch and
 * SYS state, an uptime counter. Each footswitch light is on only while that switch is held. */
#include "rt.h"
#include "lcd.h"

static void fmt_u32(char *out, uint32_t v)
{
    char tmp[11]; int n = 0;
    do { tmp[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) *out++ = tmp[--n];
    *out = 0;
}

int main(void)
{
    lcd_init();
    lcd_text(8, 8, "Open Stomp", C_WHITE, C_BLACK, 2);
    lcd_text(8, 44, "custom firmware v1 - display", C_GREY, C_BLACK, 1);
    lcd_fill(8, 72, 96, 40, C_RED);
    lcd_fill(112, 72, 96, 40, C_GREEN);
    lcd_fill(216, 72, 96, 40, C_BLUE);
    lcd_text(36, 84, "RED", C_WHITE, C_RED, 1);
    lcd_text(136, 84, "GREEN", C_BLACK, C_GREEN, 1);
    lcd_text(244, 84, "BLUE", C_WHITE, C_BLUE, 1);

    uint32_t ms = 0, shown = 0xFFFFFFFFu;
    int last_l = -1, last_r = -1;
    for (;;) {
        int l = pin_low(FS_LEFT_PORT, FS_LEFT_BIT);
        int r = pin_low(FS_RIGHT_PORT, FS_RIGHT_BIT);
        if (l != last_l || r != last_r) {
            lcd_text(8, 128, l ? "LEFT  down" : "LEFT  up  ", l ? C_YELLOW : C_GREY, C_BLACK, 2);
            lcd_text(8, 164, r ? "RIGHT down" : "RIGHT up  ", r ? C_YELLOW : C_GREY, C_BLACK, 2);
            last_l = l; last_r = r;
        }
        if (ms / 1000 != shown) {
            char buf[16];
            shown = ms / 1000;
            fmt_u32(buf, shown);
            lcd_text(8, 208, "uptime s: ", C_GREY, C_BLACK, 1);
            lcd_text(88, 208, buf, C_WHITE, C_BLACK, 1);
        }
        led(LED_LEFT_PORT, LED_LEFT_BIT, l);      /* light only while its footswitch is held */
        led(LED_RIGHT_PORT, LED_RIGHT_BIT, r);
        delay_ms(10);
        ms += 10;
    }
}
