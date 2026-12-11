/* Boot selector stub (v3) for the SORAN Dual Stomp family (i.MX RT1040).
 *
 * The stock app stays exactly where SORAN put it (flash 0x60040000). Only its reset vector is
 * redirected here: this stub lives in the zero padding at ITCM 0x3E000 inside the 0x3F000-byte
 * window the boot program copies, so it arrives in ITCM together with the stock app.
 *
 *   SYS held at power-on -> custom firmware (header-checked) from cfg.custom_addr (jme3 code slot)
 *   otherwise            -> the stock app, already in ITCM: tramp_stock() re-zeroes this stub's
 *                           padding, restores the original reset vector and enters it, so the
 *                           stock app sees exactly what a normal boot gives it.
 *
 * Before booting stock it checks the staged update loader equals the installed one (otherwise
 * stock would overwrite the loader; see docs/PROJECT.md brick traps).
 *
 * Only the first 4 MB of flash is readable here (the FCFB declares 4 MB); every read stays below
 * 0x60400000. The stub reads GPIO and flash, drives only the two footswitch lights on error, and
 * never writes flash.
 */
#include <stdint.h>
#include "rt.h"

#define STAGED     0x60180000u
#define LOADER     0x60020000u
#define LOADER_LEN 0xFB58u
#define DTCM_LO    0x20000000u
#define DTCM_HI    0x20040000u

struct sel_config {
    uint32_t magic;        /* "OSSL" */
    uint32_t version;
    uint32_t stock_entry;  /* stock reset vector (original word at ITCM 4), patched by mkupdate */
    uint32_t pad_start;    /* ITCM range that is zero in stock and holds this stub */
    uint32_t pad_end;
    uint32_t custom_addr;
    uint32_t custom_max;
};

__attribute__((section(".config"), used))
const volatile struct sel_config cfg = {
    0x4C53534Fu, 3, 0, 0x3E000u, 0x3F000u, 0x60080000u, 0x2F000u,
};

extern void tramp_copy(uint32_t src, uint32_t len);                       /* tramp.S */
extern void tramp_stock(uint32_t pad_start, uint32_t pad_end, uint32_t entry);
extern uint32_t __tramp_load, __tramp_start, __tramp_end;

enum { ERR_CUSTOM = 2, ERR_STOCK = 3, ERR_STAGING = 4 };

static void __attribute__((noreturn)) fail(int code)
{
    for (;;) {
        for (int i = 0; i < code; i++) {
            led(LED_LEFT_PORT, LED_LEFT_BIT, 1);
            led(LED_RIGHT_PORT, LED_RIGHT_BIT, 1);
            delay_ms(150);
            led(LED_LEFT_PORT, LED_LEFT_BIT, 0);
            led(LED_RIGHT_PORT, LED_RIGHT_BIT, 0);
            delay_ms(250);
        }
        delay_ms(1200);
    }
}

static int sys_held(void)
{
    for (int i = 0; i < 10; i++) {
        if (!pin_low(KEY_SYS_PORT, KEY_SYS_BIT)) return 0;
        delay_ms(5);
    }
    return 1;
}

static int vectors_ok(uint32_t addr, uint32_t len)
{
    const volatile uint32_t *v = (const volatile uint32_t *)addr;
    uint32_t sp = v[0], rst = v[1];
    return sp > DTCM_LO && sp <= DTCM_HI && (sp & 7u) == 0 &&
           (rst & 1u) && (rst & ~1u) >= 0x40u && (rst & ~1u) < len;
}

static int staging_ok(void)
{
    const volatile uint32_t *a = (const volatile uint32_t *)STAGED;
    const volatile uint32_t *b = (const volatile uint32_t *)LOADER;
    for (uint32_t i = 0; i < LOADER_LEN / 4; i++)
        if (a[i] != b[i]) return 0;
    return 1;
}

static void install_tramp(void)
{
    const uint32_t *src = &__tramp_load;
    for (uint32_t *dst = &__tramp_start; dst < &__tramp_end; ) *dst++ = *src++;
    __asm volatile("dsb\n isb" ::: "memory");
}

void __attribute__((noreturn)) selector_main(void)
{
    SCB_VTOR = 0x3E000u;                          /* our own small table, for fault reporting */

    if (sys_held()) {
        uint32_t a = cfg.custom_addr;
        const volatile uint32_t *v = (const volatile uint32_t *)a;
        uint32_t size = v[VEC_SIZE];
        if (v[VEC_MAGIC] != APP_MAGIC || size < 0x100u || size > cfg.custom_max ||
            !vectors_ok(a, size) ||
            crc32_image((const volatile uint8_t *)a, size, VEC_CRC * 4) != v[VEC_CRC])
            fail(ERR_CUSTOM);
        install_tramp();
        tramp_copy(a, (size + 3u) & ~3u);
        __builtin_unreachable();
    }

    if (!staging_ok())
        fail(ERR_STAGING);
    uint32_t entry = cfg.stock_entry;
    if (!(entry & 1u) || (entry & ~1u) >= cfg.pad_start)
        fail(ERR_STOCK);
    install_tramp();
    tramp_stock(cfg.pad_start, cfg.pad_end, entry);
    __builtin_unreachable();
}

extern uint32_t __stack_top;
__attribute__((naked, noreturn)) void reset_handler(void)
{
    __asm volatile(
        "cpsid i\n"
        "ldr r0, =__stack_top\n"
        "msr msp, r0\n"
        "b selector_main\n");
}
static void __attribute__((noreturn)) fault_handler(void) { fail(5); }

__attribute__((section(".vectors"), used))
const void *const vectors[16] = {
    &__stack_top, (void *)reset_handler, (void *)fault_handler, (void *)fault_handler,
    (void *)fault_handler, (void *)fault_handler, (void *)fault_handler,
};
