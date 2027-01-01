/* The storage that NAM models, IRs, fitted filters, installed effects and shells share (build 195; effects and shells from 194), in
 * sectors of 4 KB. analysis/storage-pool.md
 *
 * An item: a 64-byte record, then the file, from the start of a sector, as many sectors as it needs. There is no table: the records are
 * the table. An item is there once its record is written (last), and gone once that is spoilt. One is known by its kind and number:
 * a slot, or an effect's or a shell's own number (osfx_number).
 *
 * What older firmware stored is an item where it is: its effects and shells have the same record; its NAM and IR slots have none, but
 * a slot's place says its number (seq 0), and a fitted filter is in the last sector of a NAM slot's place.
 *
 * An item can start at any sector and end at any other (build 196; 195, never released, kept to older firmware's places). Each goes into the
 * smallest gap that holds it. When none does but there is room, what is in the way moves (each is copied, then dropped).
 *
 * Older firmware, put back on the pedal, doesn't see most of this and writes from the start of its places. Back here, an item it wrote
 * into is found out (`spoilt`: by the CRC of all of it) and isn't there any more: never half of one with a part of another in it.
 */
#pragma once
#include <stdint.h>

enum { POOL_FREE, POOL_FX, POOL_SHELL, POOL_NAM, POOL_IR, POOL_LIGHT, POOL_KEPT, POOL_NOT };   /* KEPT: lists, settings; NOT: not of the pool */
#define POOL_LO    0x190u                                  /* the sectors a map has: flash 0x00190000 .. 0x01000000 (before build 200:
                                                              0x00200000 .. 0x00F58000) */
#define POOL_HI    0x1000u
#define POOL_ITEMS 3395                                    /* as many as there are sectors: the space runs out first, always (pool.c) */

struct pool_item {
    uint32_t num, seq, size;                               /* size: the file's bytes. seq: counts what is stored; 0: older firmware's */
    uint16_t s;                                            /* its first sector (flash offset / 4096) */
    uint8_t n, kind;                                       /* how many sectors */
    uint8_t bare, stale;                                   /* without a record (older firmware's slot); an older version of another item */
};
enum { POOL_OK, POOL_FULL, POOL_FLASH };

void pool_scan(void);                                      /* read all of it afresh (after a change by itself) */
void pool_forget(void);                                    /* the flash was written behind its back: read again at the next use */
const struct pool_item *pool_at(int i);                    /* the i-th in the order of their places (stale ones left out by pool_get); 0: no more */
const struct pool_item *pool_get(int kind, uint32_t num);  /* 0: there is none */
uint32_t pool_file(const struct pool_item *p);             /* where its file is in the flash */
/* Store it (id: at most 24 characters, or 0): written whole, then the version before it goes. POOL_* */
int pool_put(int kind, uint32_t num, const char *id, const uint8_t *file, uint32_t len, uint32_t crc);
int pool_del(int kind, uint32_t num);                      /* POOL_OK also when it isn't there */
int pool_del_slots(void);                                  /* every NAM, IR and filter that isn't at older firmware's place */
const uint8_t *pool_map(void);                             /* POOL_* of sector POOL_LO + i */
uint32_t pool_room(int kind);                              /* the largest file that fits now (items moved, if that helps) */
uint32_t pool_free(void);                                  /* bytes */
int pool_has(uint32_t off, uint32_t len);                  /* 1: a part of that is the pool's */
