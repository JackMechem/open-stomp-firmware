/* ADC1, software-triggered, 12-bit with 32x hardware averaging. The three knobs are on ADC1
 * inputs 1..3 (stock reads them through ADC_ETC; analysis/audio.md). */
#pragma once
#include <stdint.h>

int adc_init(int set_pins);          /* pins as stock (set_pins: the Dual Stomp / Lite's IN1..IN3), then calibrate: 0 on
                                        success */
int adc_read(unsigned ch);           /* 0..4095, or -1 on timeout */
