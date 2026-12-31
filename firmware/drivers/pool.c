/* The shared storage (pool.h) */
#include "pool.h"
#include "fxstore.h"
#include "shellstore.h"
#include "slots.h"
#include "flash.h"
#include "rt.h"

#if defined(FXMODS_NO_COLD) || !defined(__arm__)
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))   /* the main loop's: in flash (shellstore.c) */
#endif
#define M_FX    0x54535846u                                /* "FXST" */
#define M_SHELL 0x54534853u                                /* "SHST" */
#define M_SLOT  0x54534C53u                                /* "SLST" */
#define M_IMAGE 0x4253534Fu                                /* "OSSB": a slot image (slots.h) */
#define M_LIGHT 0x544C534Fu                                /* "OSLT": a fitted filter (dsp/nam_light.h) */
#define SMALL   8u                                         /* sectors: the largest item that is moved */

/* The parts, by address: from, to (sectors), the box, whose own it is; slot: the first slot older firmware had there. (Between them: the
 * presets, the pedal's settings, SORAN's old data.) The first sector of the effects' part: their hidden list. The shells' first box: their
 * settings (shellval.h) */
static const struct part { uint16_t a, b; uint8_t box, own, slot; } P[] = {
    {0x200, 0x2A0, 4, POOL_NAM, 10}, {0x2A0, 0x3E0, 8, POOL_IR, 10}, {0x430, 0x4F8, 4, POOL_NAM, 50}, {0x4F8, 0x688, 8, POOL_IR, 50},
    {0x700, 0x900, 8, POOL_FX, 0}, {0x900, 0xA80, 32, POOL_SHELL, 0}, {0xEE0, 0xF08, 4, POOL_NAM, 0}, {0xF08, 0xF58, 8, POOL_IR, 0}};
#define PARTS (int)(sizeof P / sizeof P[0])

struct rec {                                               /* an item's first 64 bytes: effects and shells as before build 194 */
    uint32_t magic, size, crc, num;
    char id[24];
    uint32_t seq, reserved[4];
    uint32_t check;                                        /* CRC-32 of everything before it (effects: from build 195) */
};
_Static_assert(sizeof(struct rec) == 64, "pool: record");

#ifdef __arm__
#define BIG __attribute__((section(".tuner.pool"), aligned(8)))   /* (the tuner's megabyte: cached) */
#else
#define BIG __attribute__((aligned(8)))
#endif
static BIG struct pool_item it[POOL_ITEMS];
static BIG uint8_t map[POOL_HI - POOL_LO], plan_[POOL_HI - POOL_LO];
static BIG uint8_t copy[SMALL * 4096u];
static int n_it, scanned;
static uint32_t seq;                                       /* the highest seen */
#define BAR 0x80u                                          /* in a plan: this box is being emptied */

static int own_magic(int kind) { return kind == POOL_FX ? (int)M_FX : kind == POOL_SHELL ? (int)M_SHELL : (int)M_SLOT; }
static uint32_t sectors(uint32_t bytes) { return (bytes + 4095u) >> 12; }
static int slot_kind(int k) { return k == POOL_NAM || k == POOL_IR || k == POOL_LIGHT; }

/* ---- what is there --------------------------------------------------------------------------------------------- */
COLD static int look(const struct part *p, uint32_t s, struct pool_item *o)   /* the item that starts at s: 0 none */
{
    uint32_t w[20];
    const uint32_t in = (s - p->a) % p->box, place = (s - p->a) / p->box;
    if (flash_read(s << 12, w, sizeof w)) return 0;
    *o = (struct pool_item){.s = (uint16_t)s};
    if (w[0] == M_IMAGE || w[0] == M_LIGHT) {              /* older firmware's slot, by its place */
        if (w[0] == M_IMAGE ? in || w[1] != 1u || !w[3] || w[2] != (p->own == POOL_NAM ? SLOT_KIND_NAM : p->own == POOL_IR ? SLOT_KIND_IR : 0u)
                            : p->own != POOL_NAM || in != 3u || w[2] < 16u || w[2] > 4096u) return 0;
        o->kind = w[0] == M_IMAGE ? p->own : POOL_LIGHT;
        o->size = w[0] == M_IMAGE ? w[3] + SLOT_HDR_SIZE : w[2];
        o->num = p->slot + place;
        o->bare = 1;
        if (o->size > p->box * 4096u) return 0;
        o->n = (uint8_t)sectors(o->size);
        return 1;
    }
    o->size = w[1]; o->num = w[3]; o->seq = w[10];
    if (w[0] != M_FX && w[0] != M_SHELL && w[0] != M_SLOT) return 0;
    if (!(w[0] == M_FX && !w[15]) && crc32_image((const uint8_t *)w, 60, CRC_NO_SKIP) != w[15]) return 0;   /* (cut off while it was
                                                              written. An effect's had no checksum before build 195: 0) */
    if (w[0] == M_FX && w[16] == OSFX_MAGIC && w[1] == w[18] && w[2] == w[19]) o->kind = POOL_FX;
    else if (w[0] == M_SHELL && w[16] == OSS_MAGIC && w[1] == w[18] && w[2] == w[19]) o->kind = POOL_SHELL;
    else if (w[0] == M_SLOT && slot_kind((int)(w[3] >> 8))) { o->kind = (uint8_t)(w[3] >> 8); o->num = w[3] & 255u; }
    else return 0;
    if (o->size > SHELL_FILE_MAX) return 0;
    o->n = (uint8_t)sectors(o->size + 64u);
    return in + o->n <= p->box;
}

static int kept(uint32_t s) { return s == 0x700u || (s >= 0x900u && s < 0x920u); }

COLD void pool_scan(void)
{
    for (uint32_t s = 0; s < sizeof map; s++) map[s] = POOL_NOT;
    n_it = 0; seq = 0; scanned = 1;
    for (int k = 0; k < PARTS; k++)
        for (uint32_t s = P[k].a; s < P[k].b;) {
            struct pool_item *o = &it[n_it];
            uint32_t n = 1, what = POOL_FREE;
            if (kept(s)) what = POOL_KEPT;
            else if (n_it < POOL_ITEMS - 1 && look(&P[k], s, o)) {
                n = o->n; what = o->kind;
                if (o->seq > seq) seq = o->seq;
                n_it++;
            }
            while (n--) map[s++ - POOL_LO] = (uint8_t)what;
        }
    for (int i = 1; i < n_it; i++)                         /* two versions of one: the newer counts */
        for (int j = 0; j < i; j++)
            if (it[i].num == it[j].num && it[i].kind == it[j].kind && !it[j].stale) {
                if (it[i].seq > it[j].seq) it[j].stale = 1; else it[i].stale = 1;
                break;
            }
}
COLD void pool_forget(void) { scanned = 0; }
COLD const struct pool_item *pool_at(int i)
{
    if (!scanned) pool_scan();
    return i >= 0 && i < n_it ? &it[i] : 0;
}
COLD const struct pool_item *pool_get(int kind, uint32_t num)
{
    const struct pool_item *p;
    for (int i = 0; (p = pool_at(i)) != 0; i++) if (p->kind == kind && p->num == num && !p->stale) return p;
    return 0;
}
COLD uint32_t pool_file(const struct pool_item *p) { return ((uint32_t)p->s << 12) + (p->bare ? 0u : 64u); }
COLD const uint8_t *pool_map(void) { pool_at(0); return map; }
COLD uint32_t pool_free(void)
{
    uint32_t n = 0;
    pool_at(0);
    for (uint32_t s = 0; s < sizeof map; s++) if (!map[s]) n += 4096u;
    return n;
}
COLD int pool_has(uint32_t off, uint32_t len)
{
    for (int k = 0; k < PARTS; k++) if (off < (uint32_t)P[k].b << 12 && off + len > (uint32_t)P[k].a << 12) return 1;
    return 0;
}

/* ---- where a new one goes --------------------------------------------------------------------------------------- */
/* n sectors for one of this kind by the map m: its first sector, 0: no gap holds it */
COLD static uint32_t find(const uint8_t *m, int kind, uint32_t n)
{
    const int own = kind == POOL_LIGHT ? POOL_NAM : kind;
    uint32_t at = 0;
    for (int pass = 0; pass < 3 && !at; pass++) {          /* its own part, the others', the shells' */
        uint32_t best = ~0u;
        for (int k = 0; k < PARTS; k++) {
            if (P[k].own == own ? pass : kind == POOL_SHELL || pass != (P[k].own == POOL_SHELL ? 2 : 1)) continue;
            for (uint32_t s = P[k].a, run = 0; s < P[k].b; s++) {
                run = m[s - POOL_LO] ? 0 : run + 1u;
                if ((s + 1u - P[k].a) % P[k].box && !m[s + 1u - POOL_LO]) continue;    /* (the gap goes on) */
                if (run >= n && (run < best || (pass == 2 && run == best))) { best = run; at = s + 1u - run; }
                run = 0;
            }
        }
    }
    return at;
}

/* The same, and when no gap holds it: which items to move out of one box (mv: which, to). -1: that doesn't help either */
static BIG struct { uint16_t i, to; } mv[32];
COLD static int plan(int kind, uint32_t n, uint32_t *at)
{
    *at = find(map, kind, n);
    if (*at) return 0;
    if (pool_free() < 4096u * n) return -1;
    uint32_t tried[12];
    for (int t = 0; t < 12; t++) {                         /* the boxes with the most room first */
        uint32_t bs = 0, bn = 0, most = 0;
        for (int k = 0; k < PARTS; k++) {
            if (P[k].box < n || (kind == POOL_SHELL && P[k].own != POOL_SHELL)) continue;
            for (uint32_t b = P[k].a; b < P[k].b; b += P[k].box) {
                uint32_t f = 0;
                for (uint32_t s = b; s < b + P[k].box; s++) { const int x = map[s - POOL_LO]; f += !x; if (x == POOL_KEPT || (x == POOL_SHELL && kind != POOL_SHELL)) { f = 0; break; } }
                for (int j = 0; j < t; j++) if (tried[j] == b) f = 0;
                if (f > most) { most = f; bs = b; bn = P[k].box; }
            }
        }
        if (!bs) return -1;
        tried[t] = bs;
        for (uint32_t s = 0; s < sizeof map; s++) plan_[s] = map[s];
        for (uint32_t s = bs; s < bs + bn; s++) if (!plan_[s - POOL_LO]) plan_[s - POOL_LO] = BAR;
        for (int c = 0; c < 32; c++) {
            int w = -1;
            for (int i = 0; i < n_it; i++)                 /* the smallest one still in it */
                if (it[i].s >= bs && it[i].s < bs + bn && plan_[it[i].s - POOL_LO] != BAR && it[i].n <= SMALL && (w < 0 || it[i].n < it[w].n)) w = i;
            const uint32_t to = w < 0 ? 0 : find(plan_, it[w].kind, sectors(it[w].size + 64u));
            if (!to) break;
            for (uint32_t s = to; s < to + sectors(it[w].size + 64u); s++) plan_[s - POOL_LO] = POOL_KEPT;
            for (uint32_t s = it[w].s; s < (uint32_t)it[w].s + it[w].n; s++) plan_[s - POOL_LO] = BAR;
            mv[c].i = (uint16_t)w; mv[c].to = (uint16_t)to;
            for (uint32_t s = bs, run = 0; s < bs + bn; s++) {
                run = plan_[s - POOL_LO] == BAR ? run + 1u : 0;
                if (run == n) { *at = s + 1u - n; return c + 1; }
            }
        }
    }
    return -1;
}

COLD uint32_t pool_room(int kind)
{
    uint32_t n = kind == POOL_SHELL ? 32u : SMALL, at;
    pool_at(0);
    while (n && plan(kind, n, &at) < 0) n--;
    return n ? 4096u * n - 64u : 0;
}

/* ---- changing it ------------------------------------------------------------------------------------------------- */
/* its record is spoilt first: an erase that is cut off can leave the record there and a part of the file gone */
COLD static int drop(const struct pool_item *p)
{
    const uint32_t no = 0, a = (uint32_t)p->s << 12;
    return flash_program(a, &no, 4u) || flash_erase_4k(a) ? POOL_FLASH : POOL_OK;
}
/* the file, then the record */
COLD static int store(uint32_t s, const struct rec *r, const uint8_t *file)
{
    const uint32_t a = s << 12;
    for (uint32_t k = 0; k < sectors(r->size + 64u); k++) if (flash_erase_4k(a + 4096u * k)) return POOL_FLASH;
    return flash_program(a + 64u, file, r->size) || !flash_same(a + 64u, file, r->size) || flash_program(a, r, sizeof *r) ||
           !flash_same(a, r, sizeof *r) ? POOL_FLASH : POOL_OK;
}
COLD static void record(struct rec *r, int kind, uint32_t num, const char *id, uint32_t len, uint32_t crc, uint32_t q)
{
    *r = (struct rec){.magic = (uint32_t)own_magic(kind), .size = len, .crc = crc, .num = slot_kind(kind) ? (uint32_t)kind << 8 | num : num, .seq = q};
    for (int i = 0; id && i < 24 && id[i]; i++) r->id[i] = id[i];
    r->check = crc32_image((const uint8_t *)r, 60, CRC_NO_SKIP);
}
COLD static int move(const struct pool_item *p, uint32_t to)
{
    struct rec r;
    if (flash_read(pool_file(p), copy, p->size) || (!p->bare && flash_read((uint32_t)p->s << 12, &r, sizeof r))) return POOL_FLASH;
    if (p->bare) record(&r, p->kind, p->num, 0, p->size, 0, 0);
    int e = store(to, &r, copy);
    return e ? e : drop(p);
}
/* older versions that a power cut, or older firmware in between, left there: they go */
COLD static int tidy(void)
{
    int e = POOL_OK, any = 0;
    pool_at(0);
    for (int i = 0; i < n_it && !e; i++) if (it[i].stale) { e = drop(&it[i]); any = 1; }
    if (any) pool_scan();
    return e;
}
COLD int pool_put(int kind, uint32_t num, const char *id, const uint8_t *file, uint32_t len, uint32_t crc)
{
    struct rec r;
    uint32_t at;
    if (tidy()) return POOL_FLASH;
    int m = plan(kind, sectors(len + 64u), &at);
    if (m < 0) return POOL_FULL;
    int e = POOL_OK;
    for (int i = 0; i < m && !e; i++) e = move(&it[mv[i].i], mv[i].to);
    const uint32_t q = seq + 1u;
    if (m) pool_scan();
    record(&r, kind, num, id, len, crc, q);
    if (!e) e = store(at, &r, file);
    const struct pool_item *old = pool_get(kind, num);     /* (by the scan before: the one it replaces) */
    if (!e && old) e = drop(old);
    pool_scan();
    return e;
}
COLD int pool_del(int kind, uint32_t num)
{
    int e = tidy();
    const struct pool_item *p = pool_get(kind, num);
    if (!e && p) { e = drop(p); pool_scan(); }
    return e;
}
COLD int pool_del_slots(void)
{
    int e = tidy();
    for (int i = 0; i < n_it && !e; i++) if (slot_kind(it[i].kind) && !it[i].bare) e = drop(&it[i]);
    pool_scan();
    return e;
}
