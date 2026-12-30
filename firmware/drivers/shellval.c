/* The shell chosen and the shells' settings' values (shellval.h) */
#include "shellval.h"
#include "shellstore.h"
#include "flash.h"
#include "rt.h"

#ifdef FXMODS_NO_COLD
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))   /* (shellstore.c) */
#endif
#define MAGIC   0x4C564853u                                /* "SHVL" */
#define SECTORS (SHELLSTORE_PLACE / 4096u)
#define HEAD    ((uint32_t)__builtin_offsetof(struct shv_copy, v))
#define LOG     ((uint32_t)sizeof(struct shv_copy))        /* the pairs: from here to the sector's end */
#define PAIRS   ((4096u - LOG - 2u) / 2u)                  /* (after the byte of shv_followed, and one to spare) */
_Static_assert(PAIRS >= 280u, "shellval: few starts to a copy");

__attribute__((section(".sdram"), aligned(8))) struct shv_copy shv;
int shv_n;
static uint32_t at, pair;                                  /* the copy's sector + 1 (0: none), its next pair */
static int open;                                           /* a shell starts now */

static uint32_t off(uint32_t s) { return SHELLSTORE_BASE + 4096u * s; }
static uint32_t mark(int second) { return off(at - 1) + LOG + 2u + 2u * pair + (uint32_t)second; }
static const uint8_t zero;
COLD static int whole(uint32_t s)                          /* sector s's copy into shv */
{
    return !flash_read(off(s), &shv, HEAD) && shv.magic == MAGIC && shv.size >= HEAD && shv.size <= LOG &&
           !((shv.size - HEAD) % sizeof(struct shv)) && !flash_read(off(s) + HEAD, shv.v, shv.size - HEAD) &&
           crc32_image((const uint8_t *)&shv, shv.size, 12) == shv.crc;
}
COLD int shv_load(void)
{
    uint32_t seq[SECTORS], w[2];
    at = 0; shv_n = 0; open = 0;
    for (uint32_t s = 0; s < SECTORS; s++) seq[s] = !flash_read(off(s), w, sizeof w) && w[0] == MAGIC ? w[1] : 0;
    for (;;) {                                             /* the newest whole one */
        uint32_t b = 0;
        for (uint32_t s = 1; s < SECTORS; s++) if (seq[s] > seq[b]) b = s;
        if (!seq[b]) { __builtin_memset(&shv, 0, sizeof shv); return 0; }
        if (whole(b)) { at = b + 1; break; }
        seq[b] = 0;
    }
    shv_n = (int)((shv.size - HEAD) / sizeof(struct shv));
    uint8_t p[2], last = 0;                                /* (the last pair's second byte) */
    for (pair = 0; pair < PAIRS; pair++) {
        if (flash_read(mark(0), p, 2) || p[0] == 0xFF) break;
        last = p[1];
    }
    return last == 0xFF ? 2 : 1;
}
COLD int shv_save(void)
{
    uint32_t s = at % SECTORS;                             /* (at: one more than its number) */
    shv.magic = MAGIC;
    shv.seq++;
    shv.size = HEAD + (uint32_t)shv_n * sizeof(struct shv);
    shv.crc = crc32_image((const uint8_t *)&shv, shv.size, 12);
    for (int k = 0; flash_erase_4k(off(s)) || flash_program(off(s), &shv, shv.size) || !flash_same(off(s), &shv, shv.size); s = (s + 1u) % SECTORS)
        if (++k == 4) return -1;                           /* (a worn sector: the next one) */
    at = s + 1; pair = 0;
    if (open) { open = 0; shv_started(0); }
    return 0;
}
COLD void shv_started(int drawn)
{
    if (drawn ? !open : pair >= PAIRS || !at) {            /* (full, or nothing saved yet: a copy with new ones) */
        if (drawn || shv_save()) return;
    }
    if (!drawn) { flash_program(mark(0), &zero, 1); open = 1; return; }
    flash_program(mark(1), &zero, 1);
    open = 0; pair++;
}
COLD void shv_followed(void) { if (at && !shv_was_followed()) flash_program(off(at - 1) + LOG, &zero, 1); }
COLD int shv_was_followed(void)
{
    uint8_t b = 0;
    return !at || flash_read(off(at - 1) + LOG, &b, 1) || !b;
}
COLD int32_t shv_get(uint32_t num, uint32_t key, int32_t none)
{
    for (int i = 0; i < shv_n; i++) if (shv.v[i].num == num && shv.v[i].key == key) return shv.v[i].v;
    return none;
}
COLD int shv_set(uint32_t num, uint32_t key, int32_t v)
{
    int i = 0;
    while (i < shv_n && !(shv.v[i].num == num && shv.v[i].key == key)) i++;
    if (i == shv_n) {
        if (shv_n >= (num && key != SHV_STATE ? SHV_MAX - SHV_KEPT : SHV_MAX)) return -1;
        shv_n++;
    }
    shv.v[i] = (struct shv){num, key, v};
    return 0;
}
COLD void shv_drop(uint32_t num)
{
    int n = 0;
    for (int i = 0; i < shv_n; i++) if (shv.v[i].num != num) shv.v[n++] = shv.v[i];
    shv_n = n;
}
