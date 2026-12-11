/* v0: prove custom code runs. Touches only the two footswitch lights.
 *   idle: the two lights alternate twice a second
 *   footswitch held: its light stays on, the other off
 * Power-cycle without SYS to get back to stock. */
#include "rt.h"

int main(void)
{
    uint32_t t = 0;
    for (;;) {
        int l = pin_low(FS_LEFT_PORT, FS_LEFT_BIT);
        int r = pin_low(FS_RIGHT_PORT, FS_RIGHT_BIT);
        if (l || r) {
            led(LED_LEFT_PORT, LED_LEFT_BIT, l);
            led(LED_RIGHT_PORT, LED_RIGHT_BIT, r);
        } else {
            int phase = (t / 250) & 1;
            led(LED_LEFT_PORT, LED_LEFT_BIT, phase);
            led(LED_RIGHT_PORT, LED_RIGHT_BIT, !phase);
        }
        delay_ms(10);
        t += 10;
    }
}
