/* A shell that misbehaves on purpose, for tests/shell_check.py: its first setting picks how. The addresses are the QEMU
 * test's (firmware/harness/qemu_modfx): its firmware's memory at 0x20000100, the effects' 0x60100000, the shell's own
 * 0x60280000 (code), 0x602A0000 .. 0x60340000 (memory). */
#include "osshell_abi.h"

static const uint32_t own[4] = {1, 2, 3, 4};
static uint32_t counted = 5;                                /* (statics work: data and bss) */
static uint32_t zeroed[8];

static __attribute__((noinline)) int deep(volatile int *p, int n)
{
    volatile int a[32];
    a[n & 31] = *p;
    if (n < 0) return n;
    return deep(a, n + 1) + a[0];
}

extern "C" __attribute__((section(".text.oss_entry"), used)) void oss_entry(oss_call *c)
{
    c->result = 1;
    if (c->op == OSS_OP_START) {
        for (uint32_t v : zeroed) if (v) c->result = 0;
        if (counted != 5) c->result = 0;
        counted++;
        return;
    }
    if (c->op != OSS_OP_DRAW) return;
    c->bands = 0xFFFFFFFFu;                                /* (more than there are: the pedal keeps the 30) */
    switch (c->set[0]) {
    case 1: *(volatile uint32_t *)0x20000100u = 0xBADu; break;
    case 2: for (;;) __asm volatile(""); break;
    case 3: ((void (*)(void))0x30000001u)(); break;
    case 4: *(volatile uint32_t *)0x60100000u = 0xBADu; break;
    case 5: (void)*(volatile uint32_t *)0x60100000u; break;
    case 6: { volatile int z = 1; c->result = deep(&z, 0); break; }
    case 7:                                                 /* the floats' part of an exception frame is past its memory */
        __asm volatile("vmov.f32 s0, #1.0\n mov sp, %0\n 1: vadd.f32 s0, s0, s0\n b 1b" :: "r"(0x60340048u)); break;
    case 8: *(volatile uint32_t *)(uintptr_t)own = 0u; break;
    case 9: { uint32_t *code = (uint32_t *)c->fb; code[0] = 0x47704770u; ((void (*)(void))((uintptr_t)code | 1u))(); break; }
    case 10: __asm volatile("udf #0"); break;
    case 11: (void)*(volatile uint32_t *)0x40004004u; break;
    case 12: __asm volatile("svc #0"); break;
    case 13: *(volatile uint32_t *)0x60340010u = 1u; break;
    case 14: __asm volatile("cpsid i\n msr basepri, %0\n msr control, %0" :: "r"(0u)); for (;;) __asm volatile(""); break;
    case 15: c->fb = nullptr; c->desc = nullptr; c->size = 0; break;
    case 16: __asm volatile("bkpt #1"); break;
    case 17: __asm volatile("mov sp, %0\n 1: b 1b" :: "r"(0x30000000u)); break;
    case 18: __asm volatile("1: vadd.f32 s0, s0, s0\n b 1b"); break;
    case 19: *(volatile uint32_t *)0x6027FFF0u = 1u; break;    /* (the display's, before it) */
    case 20: *(volatile uint32_t *)0x40004004u = 1u; break;
    default: break;
    }
}
