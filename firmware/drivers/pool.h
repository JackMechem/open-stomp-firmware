/* The storage the installed effects (fxstore.h) and shells (shellstore.h) share, build 194: flash 0x00700000 .. 0x00A80000 in sectors
 * of 4 KB. (Before: 63 places of 32 KB for effects, 11 of 128 KB for shells, each with one item however small.)
 *
 * An item is what it was: a 64-byte record, then the file, from the start of a sector. It takes the sectors it needs. There is no
 * table: the records are the table, so an item is there once its record is written (last), and gone once that is erased; and
 * those installed by older firmware are items as they are, at the starts of the old places.
 *
 * An effect never crosses a multiple of 32 KB, a shell never one of 128 KB (both are at most that big): so an older firmware, which
 * writes from the start of an old place, erases the record of every item it writes over, and none is ever left with a part of
 * another in it. Shells stay in their old part; effects go there only when nothing else fits, from its end down.
 *
 * Reserved: sector 0 (the hidden list) and the shell part's first 128 KB (shellval.h). */
#pragma once
#include <stdint.h>

#define POOL_BASE   0x00700000u
#define POOL_N      896u                                   /* sectors */
#define POOL_SHELLS 512u                                   /* the shells' part, from this sector */
enum { POOL_FREE, POOL_FX, POOL_SHELL, POOL_KEPT };

static inline uint32_t pool_off(uint32_t s) { return POOL_BASE + 4096u * s; }
static inline uint32_t pool_sectors(uint32_t file) { return (file + 64u + 4095u) >> 12; }
int pool_next(uint32_t *s, uint32_t *n);                   /* the first item from sector *s on: *s its sector, *n how many it has; what
                                                              it is (POOL_FX, POOL_SHELL), POOL_FREE: no more. Go on from *s + *n */
const uint8_t *pool_map(void);                             /* POOL_N of POOL_*, read afresh */
uint32_t pool_find(int kind, uint32_t n);                  /* n sectors for an item, by the last pool_map: the first one, 0: no room */
int pool_drop(uint32_t s);                                  /* the item at sector s goes: 0 done (s 0: nothing to do) */
uint32_t pool_room(int kind, uint32_t *all);               /* the largest file that fits now (0: none), and the bytes free in all */
