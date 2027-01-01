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

/* The stretches an item can be in. Build 200 added four, in SORAN's old data and after the presets; they are stretches of their own although three
 * touch older ones, so that no item crosses into what builds 194 to 199 know (sectors; between them: the presets, the pedal's settings, SORAN's old data, the effects' hidden list at
 * 0x700, the shells' settings at 0x900: shellval.h) */
static const struct { uint16_t a, b; } P[] = {{0x200, 0x3E0}, {0x430, 0x688}, {0x701, 0x900}, {0x920, 0xA80}, {0xEE0, 0xF58},
                                                 {0x190, 0x200}, {0x688, 0x700}, {0xA80, 0xE40}, {0xF74, 0x1000}};
#define PARTS (int)(sizeof P / sizeof P[0])
#define KNOWN 5                                            /* builds 194 to 199 have the first five */
_Static_assert(POOL_ITEMS == 0x3E0 - 0x200 + 0x688 - 0x430 + 0x900 - 0x701 + 0xA80 - 0x920 + 0xF58 - 0xEE0 + 0x200 - 0x190 + 0x700 - 0x688 + 0xE40 - 0xA80 + 0x1000 - 0xF74, "pool.h: an item for every sector");
/* Older firmware's places: from, to, how large each is, what is in them; slot: the first one's number */
static const struct old { uint16_t a, b; uint8_t box, own, slot; } O[] = {
    {0x200, 0x2A0, 4, POOL_NAM, 10}, {0x2A0, 0x3E0, 8, POOL_IR, 10}, {0x430, 0x4F8, 4, POOL_NAM, 50}, {0x4F8, 0x688, 8, POOL_IR, 50},
    {0x700, 0x900, 8, POOL_FX, 0}, {0x900, 0xA80, 32, POOL_SHELL, 0}, {0xEE0, 0xF08, 4, POOL_NAM, 0}, {0xF08, 0xF58, 8, POOL_IR, 0}};

struct rec {                                               /* an item's first 64 bytes: effects and shells as before build 194 */
    uint32_t magic, size, crc, num;
    char id[24];
    uint32_t seq, whole, reserved[3];                      /* whole: the CRC-32 of all of the file (build 196; 0: not known) */
    uint32_t check;                                        /* CRC-32 of everything before it (effects: from build 195) */
};
_Static_assert(sizeof(struct rec) == 64, "pool: record");

#ifdef __arm__
#define BIG __attribute__((section(".tuner.pool"), aligned(8)))   /* (the tuner's megabyte: cached) */
#else
#define BIG __attribute__((aligned(8)))
#endif
static BIG struct pool_item it[POOL_ITEMS + 1];
static BIG uint8_t map[POOL_HI - POOL_LO], plan_[POOL_HI - POOL_LO];
static BIG uint8_t copy[4096];
static BIG uint16_t who[POOL_HI - POOL_LO];                /* the item in each sector + 1 */
static int n_it, scanned, room_ = -1, gap_ = -1;           /* the largest run of sectors that can be had, the largest gap (33: that or more);
                                                              -1: not worked out since the last scan */
static uint32_t seq;                                       /* the highest seen */
#define BAR 0x80u                                          /* in a plan: this box is being emptied */

static int own_magic(int kind) { return kind == POOL_FX ? (int)M_FX : kind == POOL_SHELL ? (int)M_SHELL : (int)M_SLOT; }
static uint32_t sectors(uint32_t bytes) { return (bytes + 4095u) >> 12; }
/* a slot's number in a record: its low 8 bits, the kind, the rest (build 199; 194 to 198 have 8 bits, and don't see a higher one) */
static uint32_t slot_rec(int kind, uint32_t num) { return (num & 255u) | (uint32_t)kind << 8 | num >> 8 << 16; }
static int slot_kind(int k) { return k == POOL_NAM || k == POOL_IR || k == POOL_LIGHT; }

/* ---- what is there --------------------------------------------------------------------------------------------- */
__attribute__((noinline)) static uint32_t more(uint32_t c, const uint8_t *p, uint32_t n)       /* a CRC-32, going on */
{
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u)); }
    return c;
}
COLD static uint32_t file_crc(uint32_t a, uint32_t n)      /* of n bytes of the flash */
{
    uint32_t c = ~0u;
    for (uint32_t k; n; a += k, n -= k) { k = n < sizeof copy ? n : (uint32_t)sizeof copy; if (flash_read(a, copy, k)) return 0; c = more(c, copy, k); }
    return ~c;
}
/* Older firmware has been here since: it wrote into the middle of this item, whose record it didn't see. It writes from the start of its
 * places (or a filter into a NAM place's last sector), and erases that when it deletes: only what is there is looked at, and only if that
 * isn't what a file would have there, the whole item is read. all: builds 194 to 198 don't see this one (slot_rec): any sector */
COLD static int spoilt(uint32_t s, uint32_t n, uint32_t size, uint32_t whole, int all)
{
    if (!whole) return 0;                                  /* (stored before build 196: never across a place's edge) */
    for (uint32_t k = 0; k < sizeof O / sizeof O[0]; k++)
        for (uint32_t t = s + 1u; t < s + n; t++) {
            uint32_t w[4];
            if (!all && (t < O[k].a || t >= O[k].b)) continue;
            const uint32_t in = all ? 0 : (t - O[k].a) % O[k].box;
            if ((in && !(O[k].own == POOL_NAM && in == 3u)) || flash_read(t << 12, w, sizeof w)) continue;
            if (w[0] != M_SLOT && w[0] != M_FX && w[0] != M_SHELL && w[0] != M_IMAGE && w[0] != M_LIGHT && (w[0] & w[1] & w[2] & w[3]) != ~0u) continue;
            if (file_crc((s << 12) + 64u, size) != whole) return 1;
            return 0;
        }
    return 0;
}
__attribute__((noinline)) static int look(uint32_t s, uint32_t end, struct pool_item *o)   /* the item that starts at s: 0 none */
{
    uint32_t w[20];
    if (flash_read(s << 12, w, 4u) || (w[0] != M_FX && w[0] != M_SHELL && w[0] != M_SLOT && w[0] != M_IMAGE && w[0] != M_LIGHT) ||
        flash_read(s << 12, w, sizeof w)) return 0;        /* (most sectors: only their first word) */
    *o = (struct pool_item){.s = (uint16_t)s};
    if (w[0] == M_IMAGE || w[0] == M_LIGHT) {              /* older firmware's slot, by its place */
        const struct old *p = O;
        while (p < O + sizeof O / sizeof O[0] && (s < p->a || s >= p->b)) p++;
        if (p == O + sizeof O / sizeof O[0]) return 0;
        const uint32_t in = (s - p->a) % p->box;
        if (w[0] == M_IMAGE ? in || w[1] != 1u || !w[3] || w[2] != (p->own == POOL_NAM ? SLOT_KIND_NAM : p->own == POOL_IR ? SLOT_KIND_IR : 0u)
                            : p->own != POOL_NAM || in != 3u || w[2] < 16u || w[2] > 4096u) return 0;
        o->kind = w[0] == M_IMAGE ? p->own : POOL_LIGHT;
        o->size = w[0] == M_IMAGE ? w[3] + SLOT_HDR_SIZE : w[2];
        o->num = p->slot + (s - p->a) / p->box;
        o->bare = 1;
        if (o->size > p->box * 4096u) return 0;
        o->n = (uint8_t)sectors(o->size);
        return 1;
    }
    o->size = w[1]; o->num = w[3]; o->seq = w[10];
    if (!(w[0] == M_FX && !w[15]) && crc32_image((const uint8_t *)w, 60, CRC_NO_SKIP) != w[15]) return 0;   /* (cut off while it was
                                                              written. An effect's had no checksum before build 195: 0) */
    if (w[0] == M_FX && w[16] == OSFX_MAGIC && w[1] == w[18] && w[2] == w[19]) o->kind = POOL_FX;
    else if (w[0] == M_SHELL && w[16] == OSS_MAGIC && w[1] == w[18] && w[2] == w[19]) o->kind = POOL_SHELL;
    else if (w[0] == M_SLOT && slot_kind((int)(w[3] >> 8 & 255u))) { o->kind = (uint8_t)(w[3] >> 8); o->num = (w[3] & 255u) | w[3] >> 16 << 8; }
    else return 0;
    if (o->size > SHELL_FILE_MAX) return 0;
    o->n = (uint8_t)sectors(o->size + 64u);
    return s + o->n <= end && !spoilt(s, o->n, o->size, w[11], slot_kind(o->kind) && o->num > 255u);
}

static int kept(uint32_t s) { return s == 0x700u || (s >= 0x900u && s < 0x920u); }

COLD void pool_scan(void)
{
    for (uint32_t s = 0; s < sizeof map; s++) { map[s] = kept(s + POOL_LO) ? POOL_KEPT : POOL_NOT; who[s] = 0; }
    n_it = 0; seq = 0; scanned = 1; room_ = gap_ = -1;
    for (int k = 0; k < PARTS; k++)
        for (uint32_t s = P[k].a; s < P[k].b;) {
            struct pool_item *o = &it[n_it];
            uint32_t n = 1, what = POOL_FREE;
            if (look(s, P[k].b, o)) {
                n = o->n; what = o->kind;
                if (o->seq > seq) seq = o->seq;
                n_it++;
            }
            while (n--) { who[s - POOL_LO] = what ? (uint16_t)n_it : 0; map[s++ - POOL_LO] = (uint8_t)what; }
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
/* n sectors by the map m, in the smallest gap that holds them (so that large ones stay), where older firmware looks too while there is
 * one: the first one, 0: no gap does */
COLD static uint32_t find(const uint8_t *m, uint32_t n)
{
    uint32_t at = 0, best = ~0u;
    for (int k = 0; k < PARTS && !(k == KNOWN && at); k++)
        for (uint32_t s = P[k].a, run = 0; s < P[k].b; s++) {
            run = m[s - POOL_LO] ? 0 : run + 1u;
            if (s + 1u < P[k].b && !m[s + 1u - POOL_LO]) continue;             /* (the gap goes on) */
            if (run >= n && run < best) { best = run; at = s + 1u - run; }
            run = 0;
        }
    return at;
}
static uint32_t takes(int i) { return sectors(it[i].size + 64u); }   /* where it goes to (with a record) */

/* The same, and when no gap holds it: n sectors that can be cleared, the ones with the least in them first: which items go where (mv).
 * How many; -1: that doesn't help either */
static BIG struct { uint16_t i, to; } mv[32];
#define STAYS (1u << 19)
static BIG uint32_t pre[POOL_HI - POOL_LO + 1];            /* what the items that start before a sector come to, when they have to go elsewhere */
COLD static int plan(uint32_t n, uint32_t *at)
{
    *at = find(map, n);
    if (*at) return 0;
    if (pool_free() < 4096u * n) return -1;
    /* (build 200: as sums, not counted again for every window: on a pedal all but full, with only small gaps, `room` took more than 2 s, and the
     * hang watch fired) */
    if (gap_ < 0) for (gap_ = 33; gap_ && !find(map, (uint32_t)gap_); gap_--) { }
    for (uint32_t s = 0; s < sizeof map; s++) {
        uint32_t c = who[s] && (!s || who[s] != who[s - 1u]) ? takes(who[s] - 1) : 0u;
        if (c) c = c > (uint32_t)gap_ ? STAYS : c + 2u;    /* (no gap holds it: it can't make room) */
        pre[s + 1u] = pre[s] + c;
    }
    uint32_t tried[24];
    for (int t = 0; t < 24; t++) {
        uint32_t ws = 0, least = ~0u;
        for (int k = 0; k < PARTS; k++)
            for (uint32_t s = P[k].a; s + n <= P[k].b; s++) {
                const uint32_t w = who[s - POOL_LO];
                const uint32_t c = pre[s + n - POOL_LO] - pre[s - POOL_LO];
                int no = c >= least || c >= STAYS || (w && it[w - 1u].s != s);   /* (from an item's start, or a free one) */
                for (int j = 0; j < t; j++) no |= tried[j] == s;
                if (!no) { least = c; ws = s; }
            }
        if (!ws) return -1;
        tried[t] = ws;
        flash_beat++;                                      /* (long work, not a hang: crash.h) */
        for (uint32_t s = 0; s < sizeof map; s++) plan_[s] = map[s];
        int c = 0, ok = 1;
        for (uint32_t s = ws; s < ws + n; s++) {           /* what is in it: free after this, but not for what goes */
            const uint32_t w = who[s - POOL_LO];
            if (!w) { plan_[s - POOL_LO] = POOL_KEPT; continue; }
            if (c && mv[c - 1].i == w - 1u) continue;
            if (c == 32) { ok = 0; break; }
            mv[c++].i = (uint16_t)(w - 1u);
        }
        for (int j = 0; j < c && ok; j++) {                /* the largest first: the small ones fit in what is left */
            int b = j;
            for (int i = j + 1; i < c; i++) if (takes(mv[i].i) > takes(mv[b].i)) b = i;
            const uint16_t i = mv[b].i;
            mv[b].i = mv[j].i; mv[j].i = i;
            const uint32_t to = find(plan_, takes(i));
            if (!to) { ok = 0; break; }
            mv[j].to = (uint16_t)to;
            for (uint32_t s = to; s < to + takes(i); s++) plan_[s - POOL_LO] = POOL_KEPT;
        }
        if (ok) { *at = ws; return c; }
    }
    return -1;
}

/* (worked out once after a change: the Manager asks every few seconds) */
COLD uint32_t pool_room(int kind)
{
    const uint32_t most = kind == POOL_SHELL ? 32u : kind == POOL_FX ? 8u : 9u;
    uint32_t at;
    pool_at(0);
    if (room_ < 0) for (room_ = 32; room_ && plan((uint32_t)room_, &at) < 0; room_--) { }
    return room_ ? 4096u * ((uint32_t)room_ < most ? (uint32_t)room_ : most) - 64u : 0;
}

/* ---- changing it ------------------------------------------------------------------------------------------------- */
/* its record is spoilt first: an erase that is cut off can leave the record there and a part of the file gone */
COLD static int drop(const struct pool_item *p)
{
    const uint32_t no = 0, a = (uint32_t)p->s << 12;
    return flash_program(a, &no, 4u) || flash_erase_4k(a) ? POOL_FLASH : POOL_OK;
}
/* the file (file 0: what is at `from` in the flash), then the record */
COLD static int store(uint32_t s, struct rec *r, const uint8_t *file, uint32_t from)
{
    const uint32_t a = s << 12;
    for (uint32_t k = 0; k < sectors(r->size + 64u); k++) if (flash_erase_4k(a + 4096u * k)) return POOL_FLASH;
    uint32_t c = ~0u;
    for (uint32_t o = 0, k; o < r->size; o += k) {
        const uint8_t *p = file ? file + o : copy;
        k = r->size - o < sizeof copy ? r->size - o : (uint32_t)sizeof copy;
        if (!file && flash_read(from + o, copy, k)) return POOL_FLASH;
        if (flash_program(a + 64u + o, p, k) || !flash_same(a + 64u + o, p, k)) return POOL_FLASH;
        c = more(c, p, k);
    }
    r->whole = ~c ? ~c : 1u;                               /* (0 says: not known) */
    r->check = crc32_image((const uint8_t *)r, 60, CRC_NO_SKIP);
    return flash_program(a, r, sizeof *r) || !flash_same(a, r, sizeof *r) ? POOL_FLASH : POOL_OK;
}
COLD static void record(struct rec *r, int kind, uint32_t num, const char *id, uint32_t len, uint32_t crc, uint32_t q)
{
    *r = (struct rec){.magic = (uint32_t)own_magic(kind), .size = len, .crc = crc, .num = slot_kind(kind) ? slot_rec(kind, num) : num, .seq = q};
    for (int i = 0; id && i < 24 && id[i]; i++) r->id[i] = id[i];
}
COLD static int move(const struct pool_item *p, uint32_t to)
{
    struct rec r;
    if (p->bare) record(&r, p->kind, p->num, 0, p->size, 0, 0);
    else if (flash_read((uint32_t)p->s << 12, &r, sizeof r)) return POOL_FLASH;
    int e = store(to, &r, 0, pool_file(p));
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
    int m = plan(sectors(len + 64u), &at);
    if (m < 0) return POOL_FULL;
    int e = POOL_OK;
    for (int i = 0; i < m && !e; i++) e = move(&it[mv[i].i], mv[i].to);
    const uint32_t q = seq + 1u;
    if (m) pool_scan();
    record(&r, kind, num, id, len, crc, q);
    if (!e) e = store(at, &r, file, 0);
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
