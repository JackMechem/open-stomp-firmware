/* Between the firmware's UI (ui.c, tuner_ui.c, main.c) and the shell that draws its screens from a description
 * (sdk/shell/osshell_abi.h): one loaded from its file, the New Interface's included (drivers/shell.h). It keeps the settings,
 * the description and the fonts' table, asks for a picture only when the description is another one, and sends what changed.
 * What a shell doesn't draw (ui_shell_screens) the firmware draws itself, as the original interface.
 * UI_SHELL_DIRECT: the New Interface is built in and called as a function, no other shell runs (the browser's and the
 * desktop's builds; the pedal's with NEWUI_BUILTIN=1, to compare its speed). */
#pragma once
#include "ui.h"
#include "ui_new_set.h"
#include "../sdk/shell/osshell_abi.h"
#if !defined(__arm__) || defined(OS_SIM) || defined(NEWUI_BUILTIN)
#define UI_SHELL_DIRECT
#endif

/* Load a shell's file and start it (0; else MODFX_* or MODFX_E_*: nothing is loaded): its settings are given before (ui_shell_set).
 * What it draws: 1 << enum oss_kind; 0 when it has ended (it failed: ui_shell_why, a MODFX_*) */
int ui_shell_use(const uint8_t *file, uint32_t size);
void ui_shell_end(void);
extern uint32_t ui_shell_screens;
int ui_shell_why(void);
const struct modfx_end *ui_shell_how(void);                /* ... and how */
void ui_shell_again(void);                                 /* a new picture: ask it again for the screens it declined */
void ui_shell_set(int k, int v);                           /* its k-th setting; then ui_set_theme */

extern struct oss_desc ui_desc;                            /* what the screen shows: filled, then ui_shell_draw */
extern uint8_t ui_shell_model;                             /* enum oss_model: main.c */
struct oss_desc *ui_shell_desc(int kind);                  /* it, empty */
struct oss_desc *ui_desc_begin(int kind);                  /* with what is connected and the battery (ui_desc.inc) */
int ui_shell_draw(int full);                               /* full: all of it, even when nothing changed; 0: it doesn't draw
                                                              this one (or it failed) */

const struct oss_layout *ui_shell_layout(void);            /* the knob's stops on Home, for ui_desc (Home) */
int ui_shell_fit(int cards);                               /* how many rows, or controls, one of its screens has */
int ui_shell_look(const struct ui_theme *t, struct oss_theme *o);   /* t: Settings > Theme's; o: the colours it draws in */
#ifdef SHELL_TEST
struct shell *ui_shell_test(void);                         /* the shell that draws now (0: the original), for shelltest.h */
#endif
int ui_lum(uint16_t c);                                    /* how bright, 0..1000 (the display's gamma taken as 2) */

void ui_custom_check_failed(int x, int y);                 /* (UI_CUSTOM_CHECK: the preview's) */
