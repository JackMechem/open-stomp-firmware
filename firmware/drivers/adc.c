#include "adc.h"
#include "rt.h"

#define ADC1     0x400C4000u
#define ADC_HC0  REG32(ADC1 + 0x00)
#define ADC_HS   REG32(ADC1 + 0x20)
#define ADC_R0   REG32(ADC1 + 0x24)
#define ADC_CFG  REG32(ADC1 + 0x44)
#define ADC_GC   REG32(ADC1 + 0x48)
#define ADC_GS   REG32(ADC1 + 0x4C)

int adc_init(int set_pins)
{
    /* The ADC pins as stock sets them (master FUN_0000c996; the boot program leaves them at reset):
     * GPIO_AD_B0_12..14 (ADC1 IN1..IN3) muxed to GPIO, pad 0xB0 = keeper off. With the reset pad (0x10B0)
     * the keeper held the battery divider's high-impedance node: IN2 read a constant 238 (v19). */
    REG32(0x400FC078u) |= 0xCu;                 /* CCM_CCGR4 CG1, as stock */
    for (uint32_t i = 0; set_pins && i < 3; i++) {   /* (v61: not on the Tiny Stomp: AD_B0_14 is its left footswitch) */
        REG32(0x401F80ECu + 4u * i) = 5u;       /* SW_MUX_CTL_PAD_GPIO_AD_B0_12+i: ALT5 */
        REG32(0x401F82DCu + 4u * i) = 0xB0u;    /* SW_PAD_CTL_PAD_GPIO_AD_B0_12+i */
    }
    /* ADACK async clock, 12-bit, ADSTS 2, 32-sample hardware average, software trigger. */
    ADC_CFG = (3u << 0) | (2u << 2) | (2u << 8) | (3u << 14);
    ADC_GC = (1u << 0) | (1u << 5);            /* ADACKEN, AVGE */
    ADC_GC |= 1u << 7;                         /* CAL */
    for (uint32_t t = 0; ADC_GC & (1u << 7); t++)
        if (t > 10000000u) return 1;
    return (ADC_GS & (1u << 1)) ? 2 : 0;       /* CALF */
}

int adc_read(unsigned ch)
{
    ADC_HC0 = ch & 0x1Fu;                      /* starts a conversion */
    for (uint32_t t = 0; !(ADC_HS & 1u); t++)
        if (t > 1000000u) return -1;
    return (int)(ADC_R0 & 0xFFFu);
}
