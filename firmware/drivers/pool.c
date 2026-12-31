/* The installed effects' and shells' storage (pool.h) */
#include "pool.h"
#include "fxstore.h"
#include "shellstore.h"
#include "flash.h"
#include "rt.h"

#ifdef FXMODS_NO_COLD
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))   /* the main loop's: in flash (shellstore.c) */
#endif

_Static_assert(POOL_BASE == FXSTORE_BASE && POOL_BASE == FLASH_WRITABLE3_LO && FLASH_WRITABLE3_HI == FLASH_WRITABLE4_LO &&
               POOL_BASE + 4096u * POOL_SHELLS == SHELLSTORE_BASE && POOL_BASE + 4096u * POOL_N == FLASH_WRITABLE4_HI, "pool: its range");

static __attribute__((section(".sdram"))) uint8_t map[POOL_N];

static uint32_t block(int kind) { return kind == POOL_FX ? 8u : 32u; }   /* what an item stays inside */

COLD int pool_next(uint32_t *s, uint32_t *n)
{
    for (; *s < POOL_N; ++*s) {
        uint32_t w[20];                                    /* the record: magic, size, crc ..; the file: magic, format, size, crc */
        if (!*s || (*s >= POOL_SHELLS && *s < POOL_SHELLS + 32u) || flash_read(pool_off(*s), w, sizeof w)) continue;
        int kind = w[0] == 0x54535846u && w[16] == OSFX_MAGIC ? POOL_FX : w[0] == 0x54534853u && w[16] == OSS_MAGIC ? POOL_SHELL : 0;
        if (!kind || w[1] != w[18] || w[2] != w[19] || w[1] > SHELL_FILE_MAX) continue;
        if (kind == POOL_SHELL && crc32_image((const uint8_t *)w, 60, CRC_NO_SKIP) != w[15]) continue;   /* (cut off while it was written) */
        uint32_t b = block(kind);
        *n = pool_sectors(w[1]);
        if (*s % b + *n <= b) return kind;
    }
    return POOL_FREE;
}

COLD const uint8_t *pool_map(void)
{
    uint32_t s, n;
    int k;
    for (s = 0; s < POOL_N; s++) map[s] = !s || (s >= POOL_SHELLS && s < POOL_SHELLS + 32u) ? POOL_KEPT : POOL_FREE;
    for (s = 0; (k = pool_next(&s, &n)) != 0;) while (n--) map[s++] = (uint8_t)k;
    return map;
}

/* the smallest gap that holds it, so that large ones stay (effects: in their own part first, then from the end of the shells') */
COLD uint32_t pool_find(int kind, uint32_t n)
{
    const uint32_t b = block(kind);
    uint32_t at = 0, best = ~0u;
    for (uint32_t s = kind == POOL_FX ? 0u : POOL_SHELLS, run = 0; s < POOL_N; s++) {
        run = map[s] ? 0 : run + 1u;
        if ((s + 1u) % b && !map[s + 1u]) continue;        /* (the gap goes on) */
        const int far = kind == POOL_FX && s >= POOL_SHELLS;
        if (far && at && at < POOL_SHELLS) break;
        if (run >= n && (run < best || (far && run == best))) { best = run; at = s + 1u - run; }
        run = 0;
    }
    return at;
}

/* its record is spoilt first: an erase that is cut off can leave the record there and a part of the file gone */
COLD int pool_drop(uint32_t s)
{
    const uint32_t no = 0;
    return s && (flash_program(pool_off(s), &no, 4u) || flash_erase_4k(pool_off(s)));
}

COLD uint32_t pool_room(int kind, uint32_t *all)
{
    uint32_t n = block(kind);
    *all = 0;
    for (uint32_t s = kind == POOL_FX ? 0u : POOL_SHELLS; s < POOL_N; s++) if (!map[s]) *all += 4096u;
    while (n && !pool_find(kind, n)) n--;
    return n ? 4096u * n - 64u : 0;
}
