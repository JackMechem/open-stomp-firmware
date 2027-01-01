/* Update mode, mended (build 202). Update mode (SORAN's loader, "m_dfu") is at flash 0x20000, and a spare copy of it at 0x180000, where the
 * official file puts it. The boot program runs the first one with both footswitches held, without checking it. Nothing of ours writes to
 * either, so this is for a sector that went bad by itself, or another program's mistake. While this firmware runs, it can put the
 * spare in its place; without that, a broken loader and then a broken app would need the pedal opened. */
#pragma once
#include <stdint.h>

/* OTHER: the two differ and neither is the one we know; SPARE: the loader is the one we know, its spare isn't. Neither is touched */
enum { LOADER_OK, LOADER_DAMAGED, LOADER_SPARE, LOADER_OTHER };
#define LOADER_ROOM 0x10000u
int loader_state(uint8_t *buf);                            /* buf: LOADER_ROOM bytes, used */
int loader_repair(uint8_t *buf);                           /* only when DAMAGED: 0 done (checked); power lost in it: it can be done again */
