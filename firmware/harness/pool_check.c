/* The installed effects' and shells' storage (drivers/pool.c, fxstore.c, shellstore.c), as it is in the firmware, on a flash
 * made of memory: thousands of installs, updates and deletes, power lost in every one of their flash operations, and a
 * pedal that had older firmware before, or gets it again (its own way to store is here: old_*). */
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

const uint8_t fxpack_z[4]; uint8_t fxpack_ram[4];
uint32_t unlz(const uint8_t *s, uint32_t zn, uint8_t *d, uint32_t n) { (void)s; (void)zn; (void)d; (void)n; return 0; }
uint32_t fxmods_ram_room(int k) { (void)k; return ~0u; }
uint32_t fxmods_code_size(void) { return 1u << 20; }
uint32_t modfx_ram_need(const struct osfx_header *h) { (void)h; return 0; }
volatile uint32_t *sim_reg(uint32_t a) { (void)a; static uint32_t r; return &r; }

/* ---- the flash ---- */
#define POOL (4096u * POOL_N)
static uint8_t fl[FLASH_SIZE], keep[POOL];
static int ops, cut_at = -1, cut_how;                      /* power goes in operation cut_at */
static jmp_buf off_;
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 12) { printf("FAIL  "); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static uint32_t rs = 1;
static uint32_t rnd(uint32_t n) { rs = rs * 1664525u + 1013904223u; return (uint32_t)((uint64_t)(rs >> 4) * n >> 28); }

int flash_read(uint32_t o, void *b, uint32_t n) { memcpy(b, fl + o, n); return 0; }
static void allowed(uint32_t o, uint32_t n)
{
    CHECK(o >= POOL_BASE && o + n <= POOL_BASE + 4096u * POOL_N, "a write outside the pool: %x", o);
    CHECK(!(o >= SHELLSTORE_BASE && o < SHELLSTORE_BASE + 0x20000u), "a write into the shells' settings: %x", o);
}
int flash_erase_4k(uint32_t o)
{
    allowed(o, 4096);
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
static uint8_t file[0x20000];
static uint32_t crc_of(uint8_t *f, uint32_t n) { return crc32_image(f, n, 12); }
static uint32_t make_fx(const char *id, uint32_t n, uint32_t ver)
{
    struct osfx_header h;
    memset(&h, 0, sizeof h);
    n &= ~3u;
    h.magic = OSFX_MAGIC; h.format = OSFX_FORMAT; h.abi = OSFX_ABI; h.file_size = n; h.code_size = n - sizeof h;
    h.entry = 1; h.stack = 256; h.kind = 1; h.version = (uint16_t)ver;
    strcpy(h.name, "Fx"); memcpy(h.id, id, strlen(id));
    for (uint32_t i = 0; i < n; i++) file[i] = (uint8_t)rnd(256);
    memcpy(file, &h, sizeof h);
    h.crc = crc_of(file, n);
    memcpy(file, &h, sizeof h);
    return n;
}
static uint32_t make_sh(const char *id, uint32_t n, uint32_t ver)
{
    struct oss_header h;
    memset(&h, 0, sizeof h);
    n &= ~31u;
    h.magic = OSS_MAGIC; h.format = OSS_FORMAT; h.abi = OSS_ABI; h.file_size = n; h.code_size = n - sizeof h;
    h.entry = 1; h.stack = 1024; h.models = 14; h.screens = 2; h.version = (uint16_t)ver; h.desc_size = 4096;
    strcpy(h.name, "Sh"); memcpy(h.id, id, strlen(id));
    for (uint32_t i = 0; i < n; i++) file[i] = (uint8_t)rnd(256);
    memcpy(file, &h, sizeof h);
    h.crc = crc_of(file, n);
    memcpy(file, &h, sizeof h);
    return n;
}

/* ---- what should be there ---- */
#define IDS 420
struct want { uint8_t *f; uint32_t n; };
static struct want fxw[IDS], shw[16];
static void name(char *d, int sh, int i) { sprintf(d, "t.%s%d", sh ? "s" : "f", i); }
static void set(struct want *w, uint32_t n) { free(w->f); w->f = n ? malloc(n) : 0; w->n = n; if (n) memcpy(w->f, file, n); }
static void boot(void) { fxreg_build(); shellstore_build(2); }
static const struct fxreg *fx_at(int i) { char id[25]; name(id, 0, i); for (int k = 0; k < fxreg_count(); k++) if (!strcmp(fxreg_at(k)->id, id)) return fxreg_at(k); return 0; }
static const struct shellinfo *sh_at(int i) { char id[25]; name(id, 1, i); for (int k = 0; k < shellstore_count(); k++) if (!strcmp(shellstore_at(k)->id, id)) return shellstore_at(k); return 0; }
static int is(int sh, int i, const struct want *w)         /* the item is there as w says (n 0: it isn't) */
{
    uint32_t o, n;
    if (sh) { const struct shellinfo *s = sh_at(i); if (!s) return !w->n; o = shellstore_file(s); n = s->size; }
    else {
        const struct fxreg *g = fx_at(i);
        if (!g) return !w->n;
        const uint8_t *f; n = g->size;
        if (!fxreg_play(g->kind, g->val, &f, &o)) return 0;
    }
    return n == w->n && !memcmp(fl + o, w->f, n);
}
static void all_there(const char *when, int leak)          /* everything as wanted, nothing else, no sector lost (leak: some may be) */
{
    int nf = 0, ns = 0;
    uint32_t sec = 0;
    for (int i = 0; i < IDS; i++) { if (fxw[i].n) { nf++; sec += pool_sectors(fxw[i].n); } CHECK(is(0, i, &fxw[i]), "%s: effect %d", when, i); }
    for (int i = 0; i < 16; i++) { if (shw[i].n) { ns++; sec += pool_sectors(shw[i].n); } CHECK(is(1, i, &shw[i]), "%s: shell %d", when, i); }
    CHECK(fxreg_count() == nf && fxstore_used() == nf && shellstore_count() == ns, "%s: %d %d effects, %d shells listed, not %d, %d", when, fxreg_count(), fxstore_used(), shellstore_count(), nf, ns);
    const uint8_t *m = pool_map();
    uint32_t got = 0;
    for (uint32_t s = 0; s < POOL_N; s++) got += m[s] == POOL_FX || m[s] == POOL_SHELL;
    CHECK(leak ? got >= sec : got == sec, "%s: %u sectors taken, not %u", when, got, sec);
}

/* ---- one operation of the player's ---- */
struct op { int sh, i; uint32_t n; };                      /* n 0: delete; else `file` */
static uint32_t size_fx(void) { uint32_t r = rnd(20); return r == 0 ? FXSTORE_FILE_MAX : r < 4 ? 14000 + rnd(18000) : 3000 + rnd(12000); }
static uint32_t size_sh(void) { uint32_t r = rnd(6); return r == 0 ? SHELL_FILE_MAX & ~31u : r < 3 ? 60000 + rnd(70000) : 20000 + rnd(40000); }
static struct op any(void)
{
    static uint32_t ver;
    struct op o = {rnd(8) == 0, 0, 0};
    char id[25];
    o.i = (int)rnd(o.sh ? 12 : IDS);
    name(id, o.sh, o.i);
    if (rnd(5) < 2 && (o.sh ? shw : fxw)[o.i].n) return o;
    o.n = o.sh ? make_sh(id, size_sh(), ++ver) : make_fx(id, size_fx(), ++ver);
    return o;
}
static int loose;
static int doit(const struct op *o)                        /* 0 done, 1 full */
{
    struct want *w = o->sh ? &shw[o->i] : &fxw[o->i];
    char id[25];
    name(id, o->sh, o->i);
    if (!o->n) {
        CHECK(o->sh ? !shellstore_del(osfx_number(id)) == !!w->n : !fxstore_del(osfx_number(id)) == !!w->n, "delete %s", id);
        set(w, 0);
        return 0;
    }
    uint32_t all, room;
    pool_map();
    room = pool_room(o->sh ? POOL_SHELL : POOL_FX, &all);
    if (loose) room = ~0u;                                 /* (older versions left there may go first: more room than that) */
    if (o->sh) {
        const struct shellinfo *g;
        int lim = !w->n && shellstore_count() >= SHELLSTORE_MAX, e = shellstore_put(file, o->n, &g);
        CHECK(e == 0 || e == SHSE_FULL, "shell: error %d", e);
        CHECK(loose || (e == SHSE_FULL) == (lim || o->n > room), "shell of %u: %d with room for %u", o->n, e, room);
        if (e) return 1;
    } else {
        const struct fxreg *g;
        int lim = !w->n && fxstore_used() >= FXSTORE_MOST;
        const char *e = fxstore_put(file, o->n, &g);
        CHECK(!e || !strcmp(e, "full"), "effect: %s", e);
        CHECK(loose || !!e == (lim || o->n > room), "effect of %u: %s with room for %u", o->n, e ? e : "ok", room);
        if (e) return 1;
        CHECK(g && !strcmp(g->id, id), "effect: which one");
    }
    set(w, o->n);
    return 0;
}
static void clear(int junk)                                /* an empty store (junk: with the official file's old data in it) */
{
    for (int i = 0; i < IDS; i++) set(&fxw[i], 0);
    for (int i = 0; i < 16; i++) set(&shw[i], 0);
    for (uint32_t i = 0; i < 4096u * POOL_N; i++) fl[POOL_BASE + i] = junk ? (uint8_t)rnd(256) : 0xFF;
    boot();
}

/* ---- firmware before build 194: the first old place whose start has no record ---- */
static uint32_t old_place(int sh, int i) { return sh ? 0x900000u + (uint32_t)i * 0x20000u : 0x700000u + (uint32_t)i * 0x8000u; }
static int old_there(int sh, int p, const char *id)        /* 1: a record there; with id: that one's */
{
    uint32_t a = old_place(sh, p);
    return rd32le(fl + a) == (sh ? 0x54534853u : 0x54535846u) && (!id || !strncmp((char *)fl + a + 16, id, 24));
}
static void old_op(const struct op *o)
{
    int most = o->sh ? 11 : 63, at = 0, old = 0;
    char id[25];
    name(id, o->sh, o->i);
    for (int p = most; p; p--) { if (old_there(o->sh, p, id)) old = p; if (!old_there(o->sh, p, 0)) at = p; }
    if (o->n && at) {
        uint32_t a = old_place(o->sh, at);
        for (uint32_t s = 0; s < 64 + o->n; s += 4096) memset(fl + a + s, 0xFF, 4096);
        memcpy(fl + a + 64, file, o->n);
        uint32_t w[16] = {o->sh ? 0x54534853u : 0x54535846u, o->n, rd32le(file + 12), osfx_number(id)};
        memcpy(&w[4], id, strlen(id));
        if (o->sh) { w[10] = 1000; w[15] = crc32_image((uint8_t *)w, 60, CRC_NO_SKIP); }
        memcpy(fl + a, w, 64);
    } else if (o->n) return;
    if (old) memset(fl + old_place(o->sh, old), 0xFF, 4096);
}

static void with_a_cut(const struct op *o)                 /* it, until the power goes */
{
    const struct fxreg *g;
    const struct shellinfo *s;
    char id[25];
    name(id, o->sh, o->i);
    if (setjmp(off_)) return;
    if (o->sh) { if (o->n) shellstore_put(file, o->n, &s); else shellstore_del(osfx_number(id)); }
    else { if (o->n) fxstore_put(file, o->n, &g); else fxstore_del(osfx_number(id)); }
    CHECK(0, "the power didn't go");
}

int main(int ac, char **av)
{
    if (ac > 1) rs = (uint32_t)atoi(av[1]);                /* (another order of everything) */
    /* 1. a pedal with older firmware's effects and shells: all there after the update, untouched */
    clear(1);
    char id[25];
    for (int i = 0; i < 63; i++) { name(id, 0, i); struct op o = {0, i, make_fx(id, i % 9 ? 5000 + rnd(12000) : FXSTORE_FILE_MAX, 1)}; old_op(&o); set(&fxw[i], o.n); }
    for (int i = 0; i < 10; i++) { name(id, 1, i); struct op o = {1, i, make_sh(id, i ? 30000 + rnd(60000) : SHELL_FILE_MAX, 1)}; old_op(&o); set(&shw[i], o.n); }
    memcpy(keep, fl + POOL_BASE, POOL);
    ops = 0;
    boot();
    all_there("older firmware's store", 0);
    CHECK(ops == 0 && !memcmp(keep, fl + POOL_BASE, POOL), "reading it wrote something");
    int more = 0;
    for (int i = 100; i < IDS; i++) { name(id, 0, i); struct op o = {0, i, make_fx(id, 5000 + rnd(8000), 1)}; if (doit(&o)) break; more++; }
    all_there("... and filled up", 0);
    printf("ok    a full store of older firmware (63 effects, 10 shells): all there untouched, and %d more effects fit\n", more);
    CHECK(more > 60, "only %d more fit", more);

    /* 2. effects of the usual sizes (a real pedal's 62: 8.8 KB on average), from empty */
    clear(0);
    int fit = 0;
    for (int i = 0; i < IDS; i++) { name(id, 0, i); struct op o = {0, i, make_fx(id, 5000 + rnd(7650), 1)}; if (doit(&o)) break; fit++; }
    all_there("usual sizes", 0);
    printf("ok    effects of the usual sizes that fit: %d (63 before)\n", fit);
    CHECK(fit >= 200, "only %d", fit);

    /* 3. months of use */
    int full = 0, done = 0;
    for (int round = 0; round < 6; round++) {
        clear(round & 1);
        for (int k = 0; k < 2500; k++) {
            struct op o = any();
            int e = doit(&o);
            full += e; done += !e;
            if (k % 25 == 0) { boot(); all_there("use", 0); }
        }
    }
    printf("ok    %d installs, updates and deletes (%d more found it full)\n", done, full);
    CHECK(full > 100, "never full");

    /* 4. power lost in every flash operation of 60 of them, three ways each */
    int cuts = 0;
    clear(1);
    for (int k = 0; k < 700; k++) { struct op o = any(); doit(&o); }
    static uint8_t mine[sizeof file];
    for (int t = 0; t < 60; t++) {
        struct op o;
        do { o = any(); } while (t % 3 == 0 && (!o.n || !(o.sh ? shw : fxw)[o.i].n));   /* (a third of them updates) */
        memcpy(mine, file, sizeof file);
        struct want *w = o.sh ? &shw[o.i] : &fxw[o.i];
        memcpy(keep, fl + POOL_BASE, POOL);
        struct want was = {0, 0}, now = {mine, o.n};
        if (w->n) { was.n = w->n; was.f = malloc(w->n); memcpy(was.f, w->f, w->n); }
        ops = 0; cut_at = -1;
        int e = doit(&o), total = ops, step = total > 40 ? total / 20 : 1;
        if (e) { free(was.f); continue; }
        for (int c = 0; c < total; c += c + step < total - 12 ? step : 1)
            for (cut_how = 0; cut_how < 3; cut_how++) {
                memcpy(fl + POOL_BASE, keep, POOL); memcpy(file, mine, sizeof file);
                boot();
                ops = 0; cut_at = c;
                with_a_cut(&o);
                cut_at = -1; cuts++;
                boot();                                    /* (power is back) */
                int isold = is(o.sh, o.i, &was), isnew = is(o.sh, o.i, &now);
                CHECK(isold || isnew, "cut %d of %d (%d): neither the old one nor the new one", c, total, cut_how);
                set(w, 0);
                if (isnew ? now.n : was.n) { memcpy(file, isnew ? now.f : was.f, isnew ? now.n : was.n); set(w, isnew ? now.n : was.n); }
                all_there("after a power cut", 1);
                if (w->n) { struct op d = {o.sh, o.i, 0}; doit(&d); boot(); CHECK(is(o.sh, o.i, w), "deleted after a cut, and back"); }
                /* installed again: nothing is lost of the room */
                struct op a = {o.sh, o.i, o.n ? o.n : was.n};
                memcpy(file, o.n ? mine : was.f, a.n);
                if (!doit(&a)) { boot(); all_there("installed again after a power cut", 0); }
            }
        memcpy(fl + POOL_BASE, keep, POOL);
        boot();
        set(w, 0);
        if (was.n) { memcpy(file, was.f, was.n); set(w, was.n); }
        free(was.f);
    }
    printf("ok    %d power cuts: the old one or the new one each time, everything else there, no room lost\n", cuts);

    /* 5. back to older firmware and forth: what it wrote over is gone, never half there */
    int lost = 0, items = 0, back = 0;
    for (int t = 0; t < 40; t++) {
        clear(t & 1);
        for (int k = 0; k < 500; k++) { struct op o = any(); doit(&o); }
        int touched[2][IDS] = {{0}};
        for (int k = 0; k < 60; k++) {
            struct op o = any();
            old_op(&o);
            touched[o.sh][o.i] = 1;
        }
        boot();
        for (int k = 0; k < fxreg_count() + shellstore_count(); k++) {
            const int sh = k >= fxreg_count();
            uint32_t o, n;
            if (sh) { const struct shellinfo *s = shellstore_at(k - fxreg_count()); o = shellstore_file(s); n = s->size; }
            else { const struct fxreg *g = fxreg_at(k); const uint8_t *f; n = g->size; fxreg_play(g->kind, g->val, &f, &o); }
            memcpy(file, fl + o, n);
            CHECK(crc_of(file, n) == rd32le(file + 12), "after older firmware: item %d isn't whole", k);
            back++;
        }
        for (int i = 0; i < IDS; i++) if (fxw[i].n && !touched[0][i]) { items++; if (!fx_at(i)) lost++; else CHECK(is(0, i, &fxw[i]), "effect %d changed", i); }
        for (int i = 0; i < 12; i++) if (shw[i].n && !touched[1][i] && sh_at(i)) CHECK(is(1, i, &shw[i]), "shell %d changed", i);
        /* and the new firmware goes on from there */
        for (int i = 0; i < IDS; i++) set(&fxw[i], 0);
        for (int i = 0; i < 16; i++) set(&shw[i], 0);
        for (int i = 0; i < IDS; i++) { const struct fxreg *g = fx_at(i); if (g) { memcpy(file, fl + pool_off(g->at) + 64, g->size); set(&fxw[i], g->size); } }
        for (int i = 0; i < 16; i++) { const struct shellinfo *s = sh_at(i); if (s) { memcpy(file, fl + shellstore_file(s), s->size); set(&shw[i], s->size); } }
        loose = 1;
        for (int k = 0; k < 40; k++) { struct op o = any(); doit(&o); if (k % 4 == 0) all_there("after older firmware", 1); }
        loose = 0;
    }
    printf("ok    older firmware used 40 times in between: all %d items it left are whole (%d of %d effects it couldn't see were written over)\n", back, lost, items);
    printf("%s  pool_check: %d checks, %d failed\n", fails ? "FAIL" : "ok  ", checks, fails);
    return fails != 0;
}
