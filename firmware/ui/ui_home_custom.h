/* The New Interface: draws the pedal's 320 x 240 screens from a flat description (sdk/shell/osshell_abi.h) and its own
 * settings (ui_new_set.h), into the pixels it is given. ui_home_custom.c: Performance Home, the chain, what all screens
 * draw with, the entry; ui_custom_screens.c: the other screens. The two are compiled into the firmware but use nothing
 * of it: no other header, no function, no variable (make checks it: they link alone, newui.elf). */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui_new_set.h"
#include "ui_math.h"
#include "../sdk/shell/osshell_abi.h"

#define UI_CUSTOM_W OSS_W
#define UI_CUSTOM_H OSS_H

#define UI_RGB565(r, g, b) ((uint16_t)(((((uint16_t)(r)) & 0xF8u) << 8) | \
                                       ((((uint16_t)(g)) & 0xFCu) << 3) | \
                                       ((((uint16_t)(b)) & 0xF8u) >> 3)))

/* Where it goes in the firmware (a file of its own: OSS_SHELL): cold code and tables in the XIP resource area (.res at
 * 0x600C0000), which leaves the ITCM to the effect modules and the DTCM to the stack. Nothing here is ever called from an
 * audio or peripheral interrupt (checked by res_check.py). */
#if defined(__arm__) && !defined(OS_SIM) && !defined(OSS_SHELL)
#define UI_CUSTOM_COLD  __attribute__((section(".res.code"), noinline))
#define UI_CUSTOM_FN    __attribute__((section(".res.code")))
#define UI_CUSTOM_FAST  __attribute__((noinline))          /* in ITCM: the Homes and what every screen draws with (the
                                                              resource area is full; ITCM keeps its module reserve) */
#define UI_CUSTOM_RO    __attribute__((section(".res.rodata")))
#define UI_CUSTOM_OCRAM __attribute__((section(".ocram"), aligned(4)))
#define UI_CUSTOM_SDRAM __attribute__((section(".sdram"), aligned(8)))
#else
#define UI_CUSTOM_COLD
#define UI_CUSTOM_FN
#define UI_CUSTOM_FAST
#define UI_CUSTOM_RO
#define UI_CUSTOM_OCRAM
#define UI_CUSTOM_SDRAM
#endif

/* the dearest loops: not compiled for size as the rest (UI_SMALL in the Makefile) */
#ifdef __arm__
#define UI_CUSTOM_LOOP __attribute__((optimize("move-loop-invariants", "reorder-blocks")))
#else
#define UI_CUSTOM_LOOP
#endif

/* the warning colour (a high load, almost in tune, unsaved, waiting), apart from the theme's accent: amber; orange where the
 * accent is amber; darker on light colours */
#define UI_WARN          UI_RGB565(0xF5, 0x9E, 0x0B)
#define UI_WARN_ORANGE   UI_RGB565(0xFF, 0x7A, 0x2E)
#define UI_WARN_BG       UI_RGB565(0x3B, 0x27, 0x06)
#define UI_WARN_LIGHT    UI_RGB565(0x8A, 0x4B, 0x08)
#define UI_WARN_LIGHT_BG UI_RGB565(0xFB, 0xEB, 0xCB)

typedef struct {
    bool is_light;
    bool is_mono;
    uint16_t bg, surface, surface2, border;
    uint16_t accent, warn, warn_bg;
    uint16_t text, muted, dim;
    uint16_t green, red;
} ui_custom_theme_t;

/* Settings > Font: every text goes through these, the smooth letters or the same sizes in pixel letters */
extern const struct oss_font *ui_fonts;
#define font_small (ui_fonts[OSS_FONT_SMALL])
#define font_body  (ui_fonts[OSS_FONT_BODY])
#define font_title (ui_fonts[OSS_FONT_TITLE])
#define font_big   (ui_fonts[OSS_FONT_BIG])
#define font_huge  (ui_fonts[OSS_FONT_HUGE])
#define font_tiny  (ui_fonts[OSS_FONT_TINY])
#define font_marks (ui_fonts[(font_pixel ? 0 : OSS_FONT_PIXEL) + OSS_FONT_TINY])   /* pixel letters in both */

/* the description's flags, of a struct oss_desc *st */
#define HAS(f) ((st->u.home.flags & OSS_H_##f) != 0)
#define IS(f)  ((st->h.flags & OSS_F_##f) != 0)
#define OSS_METER 120                                      /* a struct oss_meter's end */

uint8_t ui_custom_get_style(void);
void ui_menu_btn(uint16_t *fb, int x, bool foc, const ui_custom_theme_t *t);   /* top left on every screen: 24 wide */
void ui_back_btn(uint16_t *fb, int x, bool foc, const ui_custom_theme_t *t);   /* "<<", after it: 26 wide */
void ui_draw_strip(uint16_t *fb, const ui_custom_theme_t *t, int y, const char *txt, uint8_t level, int pct);
