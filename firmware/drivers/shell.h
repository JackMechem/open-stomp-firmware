/* Loaded shells (.osshell, sdk/shell/osshell_abi.h): the loader and the calls (analysis/ui-shells.md).
 *
 * A shell lives in 768 KB of SDRAM from SHELL_BASE: what the display's 1 MB has free, and 256 KB of the next (app.ld's
 * .sdram starts after it). Two MPU regions:
 *   SHELL_RAM   its memory: unprivileged code gets at it only while a shell runs (modfx_guest), and never runs it;
 *   SHELL_CODE  its code: anyone reads and runs it, only the firmware writes. (Over the first 128 KB of the other: a region
 *               is a power of two, or eighths of one, so SHELL_RAM's is 2 MB with three eighths on, code included. The
 *               higher number wins.)
 * The regions' numbers are 13 and 14, which the looper's memory had: its three are one (shell_init), with the same memory
 * type at every address. Everything here is the main loop's; the sound interrupts it as it does all of the main loop.
 * Nothing calls shell_init unless a shell is wanted: until then the MPU is as it always was. */
#pragma once
#include <stdint.h>
#include "modfx.h"
#include "../sdk/shell/osshell_abi.h"

#ifndef SHELL_BASE                                         /* (harness/qemu_modfx: elsewhere) */
#define SHELL_BASE     0x80080000u                         /* after the framebuffer and its dimmed copy (lcd.c);
                                                              512 KB after a multiple of 2 MB */
#endif
#define SHELL_CODE     SHELL_BASE
#define SHELL_CODE_MAX 0x20000u                            /* 128 KB */
#define SHELL_RAM      (SHELL_BASE + SHELL_CODE_MAX)
#define SHELL_RAM_MAX  0xA0000u                            /* 640 KB, to SHELL_END */
#define SHELL_END      (SHELL_RAM + SHELL_RAM_MAX)
#define SHELL_REG_RAM  13
#define SHELL_REG_CODE 14

enum { SHELL_EMPTY, SHELL_LOADED, SHELL_READY, SHELL_OFF };

struct shell {
    struct oss_header h;
    struct oss_call *call;
    struct oss_desc *desc;
    uint16_t *fb;
    uint8_t *arena;
    const struct oss_font *font;
    uint32_t entry, stack_top;
    int state, why;                                        /* MODFX_FAULT, MODFX_TIME, MODFX_REFUSED: why it is off */
    struct modfx_end end;                                  /* how the last call ended */
};

/* limits, in ticks (6 a ms): START, DRAW and LAYOUT */
extern uint32_t shell_limit_start, shell_limit_draw;

/* MPU region r: 2^log2 bytes at base, without the eighths in srd; AP, XN and TEX S C B as RASR has them. Interrupts off. */
void shell_region(uint32_t r, uint32_t base, int log2, uint32_t srd, uint32_t ap, uint32_t xn, uint32_t texscb);
int shell_init(void);                                      /* the MPU regions, once: 0 or -1 */

/* Check the file and place it: its code at `code` (0: copied to SHELL_CODE; else it runs there, which must be where
 * shell_window looks: the file's own code, in place, or a copy the caller made; it may then hold no address to move), its
 * memory in SHELL_RAM. `fonts`: OSS_FONTS of them, copied beside it. 0 or MODFX_E_*. */
int shell_load(struct shell *s, const uint8_t *file, uint32_t size, uint32_t code, const struct oss_font *fonts);
const uint8_t *shell_code(const uint8_t *file, uint32_t size);   /* the code in a file (checked); 0: no shell */
/* the MPU region the code runs from: 2^log2 bytes at base; its type as RASR's TEX S C B bits */
void shell_window(uint32_t base, int log2, uint32_t texscb);
#define SHELL_WINDOW() shell_window(SHELL_CODE, 17, 0x0Bu) /* as shell_init leaves it */

extern volatile uint32_t shell_beat;       /* goes up after every call: each has its own time limit, and several in one pass of the
                                              main loop aren't a hang (crash.h hang_watch) */
int shell_start(struct shell *s, uint32_t model, uint32_t build);   /* 0, or why it is off */
/* Draw s->desc (filled by the caller) into s->fb: the bands that changed; 0 bands and s->state SHELL_OFF: it failed; 0 and
 * *declined: it doesn't draw this one */
uint32_t shell_draw(struct shell *s, int full, int *declined);
int shell_layout(struct shell *s, struct oss_layout *out);  /* 1: out is its answer, checked */
int shell_look(struct shell *s, struct oss_theme *t);       /* t: the pedal's; 1: its answer */
