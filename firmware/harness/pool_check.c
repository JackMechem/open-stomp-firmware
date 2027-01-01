/* The shared storage of NAM models, IRs, fitted filters, effects and shells (drivers/pool.c, slots.c, fxstore.c, shellstore.c), as it
 * is in the firmware, on a flash made of memory: thousands of installs, saves and deletes, power lost in their flash operations,
 * and a pedal that had older firmware before, or gets it again (its own way to store is here: old_*).
 *
 *     build/pool_check [seed]                              (another order of everything) */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "../drivers/flash.h"
#include "../drivers/modfx.h"
#include "../drivers/pool.h"
#include "../drivers/fxstore.h"
#include "../drivers/shellstore.h"
#include "../drivers/slots.h"

const uint8_t fxpack_z[4]; uint8_t fxpack_ram[4];
uint32_t unlz(const uint8_t *s, uint32_t zn, uint8_t *d, uint32_t n) { (void)s; (void)zn; (void)d; (void)n; return 0; }
uint32_t fxmods_ram_room(int k) { (void)k; return ~0u; }
uint32_t fxmods_code_size(void) { return 1u << 20; }
uint32_t modfx_ram_need(const struct osfx_header *h) { (void)h; return 0; }
volatile uint32_t *sim_reg(uint32_t a) { (void)a; static uint32_t r; return &r; }

/* ---- the flash ---- */
static uint8_t fl[FLASH_SIZE], keep[FLASH_SIZE];
volatile uint32_t flash_beat;
static int ops, cut_at = -1, cut_how;                      /* power goes in operation cut_at */
static jmp_buf off_;
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 12) { printf("FAIL  "); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static uint32_t rs = 1;
static uint32_t rnd(uint32_t n) { rs = rs * 1664525u + 1013904223u; return (uint32_t)((uint64_t)(rs >> 4) * n >> 28); }

/* keep: a copy of the flash; dirty: the sectors that may differ from it */
static uint8_t dirty[FLASH_SIZE >> 12];
static void copy_dirty(int back)
{
    for (uint32_t s = 0; s < sizeof dirty; s++) if (dirty[s]) { memcpy(back ? fl + (s << 12) : keep + (s << 12), back ? keep + (s << 12) : fl + (s << 12), 4096); dirty[s] = 0; }
}
static void snapshot(void) { copy_dirty(0); }
static void restore(void) { copy_dirty(1); }
int flash_read(uint32_t o, void *b, uint32_t n) { memcpy(b, fl + o, n); return 0; }
static void allowed(uint32_t o, uint32_t n)
{
    static const uint32_t r[5][2] = {{0x190000, 0x3E0000}, {0x430000, 0x700000}, {0x701000, 0xE40000}, {0xEE0000, 0xF58000}, {0xF74000, 0x1000000}};
    int in = 0;
    for (int k = 0; k < 5; k++) in |= o >= r[k][0] && o + n <= r[k][1];
    CHECK(in && !(o + n > 0x900000 && o < 0x920000), "a write outside the pool: %x", o);
}
int flash_erase_4k(uint32_t o)
{
    allowed(o, 4096);
    dirty[o >> 12] = 1;
    if (ops++ == cut_at) {
        for (uint32_t i = 0; i < 4096; i++) if (cut_how == 0 ? i < 2048 : cut_how == 1 ? i >= 2048 : rnd(2)) fl[o + i] = cut_how == 2 ? fl[o + i] | (uint8_t)rnd(256) : 0xFF;
        longjmp(off_, 1);
    }
    memset(fl + o, 0xFF, 4096);
    return 0;
}
int flash_program(uint32_t o, const void *d, uint32_t n)
{
    allowed(o, n);
    for (uint32_t s = o >> 12; s <= (o + n - 1) >> 12; s++) dirty[s] = 1;
    const uint8_t *p = d;
    for (uint32_t at = 0; at < n;) {                       /* (a page at a time, as the chip) */
        uint32_t k = 256u - ((o + at) & 255u);
        if (k > n - at) k = n - at;
        int last = ops++ == cut_at;
        for (uint32_t i = 0; i < k; i++) {
            if (last && (cut_how == 0 ? i >= k / 2 : cut_how == 1 ? i >= 12 : rnd(2))) continue;
            CHECK(fl[o + at + i] == 0xFF || !p[at + i], "programmed twice: %x", o + at + i);
            fl[o + at + i] &= p[at + i];
        }
        if (last) longjmp(off_, 1);
        at += k;
    }
    return 0;
}
int flash_same(uint32_t o, const void *d, uint32_t n) { return !memcmp(fl + o, d, n); }

/* ---- files ---- */
enum { FX, SH, NAM, IR, LT, KINDS };                       /* LT: a NAM slot's fitted filter */
static const char *const KN[KINDS] = {"effect", "shell", "NAM", "IR", "filter"};
static const int pool_kind[KINDS] = {POOL_FX, POOL_SHELL, POOL_NAM, POOL_IR, POOL_LIGHT};
static uint8_t file[0x20000], tmp[0x20000];
static uint32_t crc_of(uint8_t *f, uint32_t n) { return crc32_image(f, n, 12); }
static void name(char *d, int k, int i) { sprintf(d, "t.%s%d", k == SH ? "s" : "f", i); }
static uint32_t make(int k, int i, uint32_t n)             /* a file of about n bytes into `file`; its size */
{
    static uint32_t ver;
    char id[25];
    name(id, k, i);
    ver++;
    n &= ~31u;
    for (uint32_t j = 0; j < n; j++) file[j] = (uint8_t)rnd(256);
    if (k == FX) {
        struct osfx_header h;
        memset(&h, 0, sizeof h);
        h.magic = OSFX_MAGIC; h.format = OSFX_FORMAT; h.abi = OSFX_ABI; h.file_size = n; h.code_size = n - sizeof h;
        h.entry = 1; h.stack = 256; h.kind = 1; h.version = (uint16_t)ver;
        strcpy(h.name, "Fx"); memcpy(h.id, id, strlen(id));
        memcpy(file, &h, sizeof h);
        h.crc = crc_of(file, n);
        memcpy(file, &h, sizeof h);
    } else if (k == SH) {
        struct oss_header h;
        memset(&h, 0, sizeof h);
        h.magic = OSS_MAGIC; h.format = OSS_FORMAT; h.abi = OSS_ABI; h.file_size = n; h.code_size = n - sizeof h;
        h.entry = 1; h.stack = 1024; h.models = 14; h.screens = 2; h.version = (uint16_t)ver; h.desc_size = 4096;
        strcpy(h.name, "Sh"); memcpy(h.id, id, strlen(id));
        memcpy(file, &h, sizeof h);
        h.crc = crc_of(file, n);
        memcpy(file, &h, sizeof h);
    } else if (k == LT) {
        uint32_t w[4] = {0x544C534Fu, 1, n, crc32_image(file + 16, n - 16, CRC_NO_SKIP)};
        memcpy(file, w, sizeof w);
    } else {
        uint32_t w[18] = {0x4253534Fu, 1, k == NAM ? 1 : 2, n - 72, crc32_image(file + 72, n - 72, CRC_NO_SKIP), 0};
        sprintf((char *)&w[6], "%s %d v%u", KN[k], i, ver);
        memcpy(file, w, sizeof w);
    }
    return n;
}
static uint32_t a_size(int k)
{
    const uint32_t r = rnd(20);
    switch (k) {
    case FX: return r == 0 ? FXSTORE_FILE_MAX : r < 3 ? 14000 + rnd(18000) : 3000 + rnd(12000);
    case SH: return r < 3 ? SHELL_FILE_MAX : r < 8 ? 60000 + rnd(70000) : 20000 + rnd(40000);
    case NAM: return r < 15 ? 7888 : r == 15 ? 16384 : 2000 + rnd(14000);
    case IR: return r < 12 ? 16472 : r == 12 ? 32000 : 1000 + rnd(15000);
    default: return r < 3 ? 4096 : 300 + rnd(1500);
    }
}

/* ---- what should be there ---- */
#define MOST 3500                                          /* more than there are sectors */
static const int IDS[KINDS] = {MOST, MOST, MOST, MOST, MOST}, USED[KINDS] = {500, 12, 100, 100, 100};   /* USED: in months of use */
struct want { uint8_t *f; uint32_t n; };
static struct want W[KINDS][MOST];
static void set(int k, int i, const uint8_t *f, uint32_t n)
{
    struct want *w = &W[k][i];
    uint8_t *q = n ? malloc(n) : 0;
    if (n) memcpy(q, f, n);
    free(w->f);
    w->f = q; w->n = n;
}
static void boot(void) { pool_forget(); fxreg_build(); shellstore_build(2); }
static uint32_t num_of(int k, int i) { char id[25]; name(id, k, i); return k <= SH ? osfx_number(id) : (uint32_t)i; }
static const struct pool_item *item(int k, int i) { return pool_get(pool_kind[k], num_of(k, i)); }
static int same_at(const struct pool_item *p, const uint8_t *f, uint32_t n) { return !p || !n ? !p && !n : p->size == n && !memcmp(fl + pool_file(p), f, n); }
static int is(int k, int i, const uint8_t *f, uint32_t n)  /* that file is there (n 0: none is), by the pool and by who uses it */
{
    const struct pool_item *p = item(k, i);
    if (!p || !n || !same_at(p, f, n)) return !p && !n;
    const uint32_t o = pool_file(p);
    if (k == FX) {
        const uint8_t *x; uint32_t at;
        const struct fxreg *g = fxreg_play(5, (int32_t)num_of(k, i), &x, &at);
        return g && at == o && g->size == n;
    }
    if (k == SH) { const struct shellinfo *s = shellstore_find(num_of(k, i)); return s && shellstore_file(s) == o && s->size == n; }
    if (k == NAM || k == IR) return slot_load(k == NAM ? 1 : 2, i, tmp, sizeof tmp) == (int)n - 72 && !memcmp(tmp, f + 72, n - 72);
    return 1;
}
static uint32_t nums[2][MOST];                             /* (their numbers, worked out once) */
static void all_there(const char *when, int but)           /* everything as wanted and nothing else (but: a slot whose filter may be there) */
{
    uint32_t sec = 0, got = 0, stale = 0;
    static const struct pool_item *at[KINDS][MOST];
    const struct pool_item *p;
    memset(at, 0, sizeof at);
    if (!nums[0][0]) for (int k = 0; k < 2; k++) for (int i = 0; i < IDS[k]; i++) nums[k][i] = num_of(k, i);
    for (int j = 0; (p = pool_at(j)) != 0; j++) {
        int k = 0, i = 0;
        while (pool_kind[k] != p->kind) k++;
        if (k >= NAM) i = (int)p->num; else while (i < IDS[k] && nums[k][i] != p->num) i++;
        sec += p->n;
        for (uint32_t s = p->s; s < (uint32_t)p->s + p->n; s++) if (pool_map()[s - POOL_LO] != p->kind) CHECK(0, "%s: the map at %x", when, s);
        if (p->stale) { stale++; continue; }
        CHECK(i < IDS[k] && !at[k][i], "%s: %s number %u: not one of ours, or twice", when, KN[k], p->num);
        if (i < IDS[k]) at[k][i] = p;
    }
    for (int k = 0; k < KINDS; k++)
        for (int i = 0; i < IDS[k]; i++)
            if (!(k == LT && i == but)) CHECK(when[1] == '*' ? is(k, i, W[k][i].f, W[k][i].n) : same_at(at[k][i], W[k][i].f, W[k][i].n), "%s: %s %d", when, KN[k], i);
    for (uint32_t s = 0; s < POOL_HI - POOL_LO; s++) got += pool_map()[s] >= POOL_FX && pool_map()[s] <= POOL_LIGHT;
    CHECK(got == sec, "%s: %u sectors taken, not %u", when, got, sec);
    CHECK(when[0] != '*' || !stale, "%s: %u older versions left", when, stale);
}

/* ---- one operation of the player's ---- */
struct op { int k, i; uint32_t n; };                       /* n 0: delete; else `file` */
static int filling;                                        /* few deletes */
static struct op any(int slots)                            /* slots: how many of each kind of slot are used */
{
    static const uint8_t mix[16] = {FX, FX, FX, FX, FX, FX, SH, NAM, NAM, NAM, NAM, IR, IR, IR, LT, LT};
    struct op o = {mix[rnd(16)], 0, 0};
    o.i = (int)rnd(o.k >= NAM ? (uint32_t)slots : (uint32_t)USED[o.k]);
    if (o.k == LT && !W[NAM][o.i].n) o.k = NAM;
    if ((filling ? !rnd(12) : rnd(5) < 2) && W[o.k][o.i].n && o.k != LT) return o;
    o.n = make(o.k, o.i, a_size(o.k));
    return o;
}
static int run(const struct op *o)                         /* 0 done, 1 full, else an error */
{
    char id[25];
    name(id, o->k, o->i);
    const uint32_t num = num_of(o->k, o->i);
    int e;
    if (o->k == FX) {
        const struct fxreg *g;
        const char *t = o->n ? fxstore_put(file, o->n, &g) : fxstore_del(num);
        if (!t && o->n) CHECK(g && !strcmp(g->id, id), "effect: which one");
        return !t ? 0 : !strcmp(t, "full") ? 1 : 2;
    }
    if (o->k == SH) { const struct shellinfo *g; e = o->n ? shellstore_put(file, o->n, &g) : shellstore_del(num); return !e ? 0 : e == SHSE_FULL ? 1 : 2; }
    if (o->k == LT) { e = o->n ? pool_put(POOL_LIGHT, num, 0, file, o->n, 0) : pool_del(POOL_LIGHT, num); return !e ? 0 : e == POOL_FULL ? 1 : 2; }
    e = o->n ? slot_save(o->k == NAM ? 1 : 2, o->i, file, o->n) : slot_delete(o->k == NAM ? 1 : 2, o->i);
    fxreg_build(); shellstore_build(2);                    /* (nothing they hold depends on where things are; the check asks them) */
    return !e ? 0 : e == SLOT_FULL ? 1 : 2;
}
static int off_room, moves, fulls;
static uint64_t full_free;
static int doit(const struct op *o)
{
    if (!o->n && !W[o->k][o->i].n) return 0;
    const uint32_t room = pool_room(pool_kind[o->k]);
    static struct pool_item was[POOL_ITEMS];
    int nw = 0;
    const struct pool_item *p;
    for (; (p = pool_at(nw)) != 0; nw++) was[nw] = *p;
    const int e = run(o);
    CHECK(e < 2, "%s %d: an error", KN[o->k], o->i);
    if (e) { CHECK(o->n, "a delete found it full"); off_room += o->n <= room; if (pool_free() >= o->n + 64) { fulls++; full_free += pool_free(); } return 1; }
    off_room += o->n > room;
    int went = 0;                                          /* another item is somewhere else now */
    for (int i = 0; i < nw; i++) if (!was[i].stale && !(was[i].kind == pool_kind[o->k] && was[i].num == num_of(o->k, o->i))) { p = pool_get(was[i].kind, was[i].num); went |= p && p->s != was[i].s; }
    moves += went;
    set(o->k, o->i, file, o->n);
    if (o->k == NAM) set(LT, o->i, 0, 0);                  /* (made for the model before; none is saved twice here) */
    return 0;
}
static void clear(int junk)                                /* an empty store (junk: with the official file's old data in it) */
{
    for (int k = 0; k < KINDS; k++) for (int i = 0; i < IDS[k]; i++) set(k, i, 0, 0);
    for (uint32_t i = 0x190000; i < FLASH_SIZE; i++) fl[i] = junk ? (uint8_t)rnd(256) : 0xFF;
    boot();
}

/* as much as build 200 added (1,332 sectors), in IRs of the largest size that nothing here changes: what follows fills the rest, as before */
static void fill_up(void)
{
    for (int i = 1000; i < 1148; i++) { struct op o = {IR, i, make(IR, i, 32768)}; CHECK(!doit(&o), "filling up: IR %d", i); }
}

/* ---- firmware before build 194 ---- */
static uint32_t old_slot(int k, int i)
{
    const uint32_t u = (uint32_t)i;
    return k == NAM ? (i >= 50 ? 0x430000 + (u - 50) * 0x4000 : i >= 10 ? 0x200000 + (u - 10) * 0x4000 : 0xEE0000 + u * 0x4000)
                    : (i >= 50 ? 0x4F8000 + (u - 50) * 0x8000 : i >= 10 ? 0x2A0000 + (u - 10) * 0x8000 : 0xF08000 + u * 0x8000);
}
static uint32_t old_place(int sh, int i) { return sh ? 0x900000u + (uint32_t)i * 0x20000u : 0x700000u + (uint32_t)i * 0x8000u; }
static int old_there(int sh, int p, const char *id)
{
    uint32_t a = old_place(sh, p);
    return rd32le(fl + a) == (sh ? 0x54534853u : 0x54535846u) && (!id || !strncmp((char *)fl + a + 16, id, 24));
}
static int old_op(const struct op *o)                      /* 1: it did something */
{
    char id[25];
    name(id, o->k, o->i);
    if (o->k >= NAM) {
        const uint32_t a = old_slot(o->k == IR ? IR : NAM, o->i);
        const int has = rd32le(fl + a) == 0x4253534Fu;
        if (o->k == LT) { if (!has || !o->n || rd32le(fl + a + 12) + 72 > 0x3000) return 0; memset(fl + a + 0x3000, 0xFF, 4096); memcpy(fl + a + 0x3000, file, o->n); return 2; }
        if (!o->n) { memset(fl + a, 0xFF, 4096); return 1; }
        for (uint32_t s = 0; s < o->n; s += 4096) memset(fl + a + s, 0xFF, 4096);
        memcpy(fl + a, file, o->n);
        return 1;
    }
    int most = o->k ? 11 : 63, at = 0, old = 0;
    for (int p = most; p; p--) { if (old_there(o->k, p, id)) old = p; if (!old_there(o->k, p, 0)) at = p; }
    if (o->n && at) {
        uint32_t a = old_place(o->k, at);
        for (uint32_t s = 0; s < 64 + o->n; s += 4096) memset(fl + a + s, 0xFF, 4096);
        memcpy(fl + a + 64, file, o->n);
        uint32_t w[16] = {o->k ? 0x54534853u : 0x54535846u, o->n, rd32le(file + 12), osfx_number(id)};
        memcpy(&w[4], id, strlen(id));
        if (o->k) { w[10] = 1; w[15] = crc32_image((uint8_t *)w, 60, CRC_NO_SKIP); }
        memcpy(fl + a, w, 64);
    } else if (o->n) return 0;
    if (old) memset(fl + old_place(o->k, old), 0xFF, 4096);
    return 1;
}
static void with_a_cut(const struct op *o)                 /* it, until the power goes */
{
    if (setjmp(off_)) return;
    run(o);
    CHECK(0, "the power didn't go");
}

int main(int ac, char **av)
{
    if (ac > 1) rs = (uint32_t)atoi(av[1]);
    setvbuf(stdout, 0, _IOLBF, 0);
    printf("(seed %u)\n", rs);
    /* 1. a pedal full of older firmware's: all there after the update, untouched */
    clear(1);
    for (int k = 0; k < KINDS; k++)
        for (int i = 0; i < (k == FX ? 63 : k == SH ? 10 : 100); i++) {
            if (k == LT && i % 3) continue;
            struct op o = {k, i, make(k, i, k == NAM ? (i % 3 ? a_size(k) : 7888) : a_size(k))};
            old_op(&o);
            set(k, i, file, o.n);
        }
    memcpy(keep, fl, sizeof fl);
    ops = 0;
    boot();
    all_there("**older firmware's store", -1);
    CHECK(ops == 0 && !memcmp(keep, fl, sizeof fl), "reading it wrote something");
    int more = 0;
    for (int i = 100; i < USED[FX]; i++) { struct op o = {FX, i, make(FX, i, 5000 + rnd(8000))}; if (doit(&o)) break; more++; }
    all_there("**... and filled up", -1);
    printf("ok    older firmware's 63 effects, 10 shells, 100 NAMs, 100 IRs, 34 filters: all there untouched, and %d more effects fit\n", more);
    CHECK(more > 100, "only %d more fit", more);

    /* 2. 20 NAMs and 20 IRs, the rest effects (a real pedal's: 8.8 KB on average) */
    clear(0);
    for (int k = NAM; k <= IR; k++) for (int i = 0; i < 20; i++) { struct op o = {k, i, make(k, i, k == NAM ? 7888 : 16472)}; doit(&o); }
    int fit = 0;
    for (int i = 0; i < IDS[FX]; i++) { struct op o = {FX, i, make(FX, i, 5000 + rnd(7650))}; if (doit(&o)) break; fit++; }
    all_there("**20 and 20", -1);
    printf("ok    20 NAMs, 20 IRs and %d effects, %u KB still free\n", fit, pool_free() / 1024);

    /* 2b. no limit but the space (build 199): filled with the smallest files of each kind, then of all kinds, to the last sector */
    for (int t = 0; t < 5; t++) {
        clear(t & 1);
        int n = 0, no = 0, used = 0;
        const uint32_t sec = pool_free() / 4096u;
        for (int i = 0; i < MOST && !no; i++)
            for (int k = t < 4 ? t : 0; k <= (t < 4 ? t : IR) && !no; k++) {
                if (k >= NAM && i == SLOT_FIRST) {         /* (no slot: what a preset calls the USB upload) */
                    CHECK(slot_save(k == NAM ? 1 : 2, i, file, make(k, i, 1000)) == -1, "slot 101 took a file");
                    continue;
                }
                struct op o = {k, i, make(k, i, k == SH ? 4200 + rnd(3000) : 600 + rnd(3000))};   /* (a shell: two sectors, shellstore.h) */
                const int e = run(&o);
                CHECK(e == 0 || (e == 1 && pool_free() < (k == SH ? 8192u : 4096u)), "%s %d: %d with %u free", KN[k], i, e, pool_free());
                if (e) no = 1; else { set(k, i, file, o.n); n++; used += k == SH ? 2 : 1; }
            }
        CHECK(no && used + (int)(pool_free() / 4096u) == (int)sec && pool_free() < 8192u, "%d small ones in %u sectors", n, sec);
        boot();
        all_there("**filled to the last sector", -1);
        if (t != FX && t != SH) continue;
        int c = t == FX ? fxreg_count() : shellstore_count();
        CHECK(c == n, "%d of %d listed", c, n);
        for (int i = 0; i < n; i += 97) {                  /* each is found, also after many others were (the cache) */
            const uint8_t *x; uint32_t at; char id[25];
            name(id, t, i);
            const struct fxreg *g = t == FX ? fxreg_play(5, (int32_t)num_of(t, i), &x, &at) : 0;
            CHECK(t == SH ? shellstore_find(num_of(t, i)) != 0 : g && !strcmp(g->id, id), "%s %d isn't found", KN[t], i);
        }
    }
    printf("ok    the smallest files of each kind, and of all: %d of them, one for every sector\n", POOL_ITEMS);

    /* 2c. builds 194 to 198 don't see a slot above 256: what they wrote into one is there, and it isn't; the rest is */
    clear(0);
    for (int i = 250; i < 330; i++) { struct op o = {IR, i, make(IR, i, 16472)}; CHECK(!doit(&o), "IR %d", i); }
    for (int i = 260; i < 330; i += 10) {
        const struct pool_item *v = item(IR, i);
        const uint32_t a = ((uint32_t)v->s + 1u + (uint32_t)(i / 10) % 4u) << 12;   /* (into its middle) */
        const int j = i / 10;
        const uint32_t n = make(NAM, j, 3000);
        uint32_t w[16] = {0x54534C53u, n, 0, (uint32_t)POOL_NAM << 8 | (uint32_t)j};
        w[10] = 1000u + (uint32_t)i; w[11] = crc32_image(file, n, CRC_NO_SKIP); w[15] = crc32_image((uint8_t *)w, 60, CRC_NO_SKIP);
        memset(fl + a, 0xFF, 4096); memcpy(fl + a, w, 64); memcpy(fl + a + 64, file, n);
        set(IR, i, 0, 0); set(NAM, j, file, n);
    }
    boot();
    all_there("**after a build 197 that wrote", -1);
    printf("ok    a slot above 256 that builds 194 to 198 wrote into is gone, and what they wrote is there\n");

    /* 3. months of use */
    int full = 0, done = 0;
    for (int round = 0; round < 5; round++) {
        clear(round & 1);
        fill_up();
        for (int k = 0; k < 2600; k++) {
            filling = k % 1300 > 500;                      /* (full now and then) */
            struct op o = any(round < 3 ? 100 : 25);
            const int e = doit(&o);
            full += e; done += !e;
            if (k % 40 == 0) { boot(); all_there(k % 400 ? "*use" : "**use", -1); }
        }
    }
    printf("ok    %d installs, saves and deletes; %d times it was full; %d times things were moved to make room; %d times pool_room said otherwise;\n      %d times it was full although as much was free, %u KB on average\n", done, full, moves, off_room, fulls, fulls ? (uint32_t)(full_free / (uint32_t)fulls / 1024) : 0u);
    CHECK(full > 50 && moves > 20 && off_room * 50 < done, "full %d, moved %d, pool_room wrong %d", full, moves, off_room);

    /* 4. power lost in the middle: in every operation of the short ones, a sample of the long ones', three ways each */
    int cuts = 0, moved = 0;
    clear(1);
    fill_up();
    filling = 1;
    for (int k = 0; k < 2600; k++) { struct op o = any(100); doit(&o); }
    memset(dirty, 1, sizeof dirty);
    static uint8_t mine[sizeof file], prev[sizeof file];
    for (int t = 0; t < 52; t++) {
        struct op o;
        if (t == 40) {                                     /* full of small ones, then every fourth of them gone: room, but in crumbs */
            clear(0);
            fill_up();
            for (int i = 0; i < 9; i++) { o = (struct op){SH, i, make(SH, i, 70000)}; doit(&o); }
            for (int i = 0; i < 440; i++) { o = (struct op){FX, i, make(FX, i, 9000 + rnd(3000))}; if (doit(&o)) break; }
            for (int k = NAM; k <= IR; k++) for (int i = 0; i < 100; i++) { o = (struct op){k, i, make(k, i, k == IR ? 16000 : 7888)}; doit(&o); }
            for (int i = 0; i < 440; i += 4) { o = (struct op){FX, i, 0}; doit(&o); }
            memset(dirty, 1, sizeof dirty);
            snapshot();
        }
        for (int q = 0; q < 300; q++) {                    /* (a third of them updates) */
            o = any(100);
            if (t >= 40) { o = (struct op){t & 1 ? SH : FX, t & 1 ? t % 9 : 440 + t % 40, 0}; o.n = make(o.k, o.i, t & 1 ? 60000 + rnd(70000) : 26000 + rnd(6000)); }   /* (no gap is that large) */
            if (t % 3 || t >= 40 || (o.n && W[o.k][o.i].n)) break;
        }
        if (!o.n && !W[o.k][o.i].n) continue;
        memcpy(mine, file, sizeof file);
        const uint32_t pn = W[o.k][o.i].n;
        if (pn) memcpy(prev, W[o.k][o.i].f, pn);
        struct want lt = {0, 0};
        if (o.k == NAM && W[LT][o.i].n) { lt.n = W[LT][o.i].n; lt.f = malloc(lt.n); memcpy(lt.f, W[LT][o.i].f, lt.n); }
        snapshot();
        ops = 0; cut_at = -1;
        const int m0 = moves, e = doit(&o), total = ops, step = total > 30 ? total / 14 : 1;
        moved += moves > m0;
        if (!e)
            for (int c = 0; c < total; c += c + step < total - 6 ? step : 1)
                for (cut_how = 0; cut_how < 3; cut_how++) {
                    restore(); memcpy(file, mine, sizeof file);
                    boot();
                    ops = 0; cut_at = c;
                    with_a_cut(&o);
                    cut_at = -1; cuts++;
                    boot();                                /* (power is back) */
                    const int isold = is(o.k, o.i, prev, pn), isnew = is(o.k, o.i, mine, o.n);
                    CHECK(isold || isnew, "cut %d of %d (%d), %s: neither the old one nor the new one", c, total, cut_how, KN[o.k]);
                    set(o.k, o.i, isnew ? mine : prev, isnew ? o.n : pn);
                    if (o.k == NAM) set(LT, o.i, isnew ? 0 : lt.f, isnew ? 0 : lt.n);
                    all_there("after a power cut", isnew && o.k == NAM ? o.i : -1);
                    struct op a = {o.k, o.i, o.n};         /* again: done, and no older version is left */
                    memcpy(file, mine, sizeof file);
                    if (!run(&a)) { set(o.k, o.i, mine, o.n); if (o.k == NAM && !isnew) set(LT, o.i, 0, 0); boot(); all_there(o.n ? "*again after a power cut" : "again after a power cut", o.k == NAM ? o.i : -1); }
                }
        restore();
        boot();
        set(o.k, o.i, prev, pn);
        if (o.k == NAM) set(LT, o.i, lt.f, lt.n);
        free(lt.f);
    }
    printf("ok    %d power cuts, some in %d operations that moved things: the old one or the new one, everything else there, no room lost\n", cuts, moved);
    CHECK(moved > 0, "no operation that moved things was cut");

    /* 5. back to older firmware and forth: what it wrote over is gone, never half there */
    filling = 0;
    int lost = 0, items = 0, back = 0, cross = 0, lights = 0;
    for (int t = 0; t < 30; t++) {
        clear(t & 1);
        if (t % 3) fill_up();
        for (int k = 0; k < 900; k++) { struct op o = any(t % 2 ? 100 : 30); doit(&o); }
        static uint8_t touched[KINDS][MOST];
        memset(touched, 0, sizeof touched);
        for (int k = 0; k < 70; k++) {
            struct op o = any(100);
            const int d = old_op(&o);
            if (d) touched[o.k][o.i] = 1;
            if (d && o.k == NAM) touched[LT][o.i] = 1;
            lights += d == 2;
        }
        boot();
        const struct pool_item *p;
        for (int j = 0; (p = pool_at(j)) != 0; j++) {
            cross += !p->bare && p->s < 0x900 && (p->s >> 3) != ((uint32_t)p->s + p->n - 1) >> 3;
            memcpy(file, fl + pool_file(p), p->size);
            const int ok = p->kind == POOL_FX || p->kind == POOL_SHELL ? crc_of(file, p->size) == rd32le(file + 12)
                         : p->kind == POOL_LIGHT ? crc32_image(file + 16, rd32le(file + 8) - 16, CRC_NO_SKIP) == rd32le(file + 12)
                         : crc32_image(file + 72, p->size - 72, CRC_NO_SKIP) == rd32le(file + 16);
            CHECK(ok, "after older firmware: a %d at %x isn't whole", p->kind, p->s);
            back++;
        }
        for (int k = 0; k < KINDS; k++)
            for (int i = 0; i < IDS[k]; i++)
                if (W[k][i].n && !touched[k][i]) { items++; lost += !item(k, i); }
        /* and the new firmware goes on from there */
        for (int k = 0; k < KINDS; k++)
            for (int i = 0; i < IDS[k]; i++) {
                p = item(k, i);
                set(k, i, p ? fl + pool_file(p) : 0, p ? p->size : 0);
            }
        for (int k = 0; k < 30; k++) { struct op o = any(100); doit(&o); if (k % 10 == 9) { boot(); all_there("after older firmware", -1); } }
    }
    printf("ok    older firmware used 30 times in between (%d filters written): all %d items there after it are whole, %d of them across its places' edges (%d of %d it couldn't see were written over)\n",
           lights, back, cross, lost, items);
    CHECK(cross > 300, "few items across the edges");
    printf("%s  pool_check: %d checks, %d failed\n", fails ? "FAIL" : "ok  ", checks, fails);
    return fails != 0;
}
