/* An effect that reads (knob 0) or writes (1) the memory of the shell it interrupted (tests/shell_check.py) */
#pragma once
#include "os/osfx.h"

static const char *const POKE[] = {"Read", "Write"};

struct Poke : os::Effect<Poke> {
    static constexpr os::Info info = os::Info{"Poke", os::Kind::Other}.id("test.poke").author("Tests");
    os::Knob how{"How", POKE, 2, 0};
    __attribute__((noinline)) void block()
    {
#ifdef __arm__
        volatile uint32_t *p = (volatile uint32_t *)0x602B0000u;
        if (how.index()) *p = 0xBADBADu; else (void)*p;
#endif
    }
    float sample(float x) { return x; }
};
OS_EFFECT(Poke)
