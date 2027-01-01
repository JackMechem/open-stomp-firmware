/* v77: installed effect modules and the registry (fxstore.h) */
#include "fxstore.h"
#include "unlz.h"
#include "flash.h"
#include "pool.h"
#include "modfx.h"
#include "rt.h"

#ifdef FXMODS_NO_COLD
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))   /* the main loop's: in flash (shellstore.c) */
#endif

extern const uint8_t fxpack_z[];       /* tools/fxmods.py: the pack, compressed ("FXPL"; or as it is: "FXPK") */
extern uint8_t fxpack_ram[];           /* (.sdram, the pack's size) where it is unpacked */
#define PACKZ_MAGIC 0x4C505846u        /* "FXPL" */
static const uint8_t *fxpack;          /* the pack, unpacked (0 until pack(): none if it doesn't unpack) */

#define PACK_MAGIC 0x4B505846u                             /* "FXPK" */
#define HID_MAGIC  0x44485846u                             /* "FXHD" */
#define HID_MAX    64
#define HELP_ROOM  2048u                                   /* the pack's end: the text, zeros after it (tools/fxmods.py) */

struct hidden {                                            /* the pool's first sector */
    uint32_t magic, n;
    char id[HID_MAX][OSFX_ID_LEN];
    uint32_t crc;                                          /* of everything before it */
};

#define TUNER __attribute__((section(".tuner.fxreg"), aligned(8)))   /* (the tuner's megabyte has room, cached) */
static TUNER struct fxi { uint32_t num; int32_t val; uint16_t at; uint8_t kind, where; } R[FXREG_MAX];   /* at: as fxreg's */
static TUNER struct { struct fxreg r; uint32_t used; int32_t val; uint8_t kind, hid, ok; } C[FXREG_CACHE];   /* what was asked for, and last when */
static TUNER struct fxreg one;
static __attribute__((section(".sdram"), aligned(8))) struct hidden H;
static int nreg, used;
static uint32_t gen = 1;


COLD static void pack(void)                 /* once (the first registry build, at start-up) */
{
    if (fxpack) return;
    if (rd32le(fxpack_z) == PACK_MAGIC) { fxpack = fxpack_z; return; }     /* (as it is: the QEMU DSP check) */
    if (rd32le(fxpack_z) != PACKZ_MAGIC) return;
    uint32_t n = rd32le(fxpack_z + 4), crc = rd32le(fxpack_z + 8), zn = rd32le(fxpack_z + 12);
    if (unlz(fxpack_z + 16, zn, fxpack_ram, n) == n && crc32_image(fxpack_ram, n, CRC_NO_SKIP) == crc &&
        rd32le(fxpack_ram) == PACK_MAGIC) fxpack = fxpack_ram;
}
COLD const char *fxpack_help(void) { return fxpack ? (const char *)fxpack + rd32le(fxpack_z + 4) - HELP_ROOM : ""; }
static int kind_of(uint8_t k) { static const uint8_t t[5] = {1, 5, 6, 7, 1}; return k < 5 ? t[k] : 0; }   /* osfx.py KINDS */
static void cpy(char *d, const char *s, int n) { int i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; d[i] = 0; }
static int same(const char *a, const char *b) { for (int i = 0; i < OSFX_ID_LEN; i++) { if (a[i] != b[i]) return 0; if (!a[i]) return 1; } return 1; }

int fxreg_count(void) { return nreg; }
static int whole(int i, struct fxreg *r);
const struct fxreg *fxreg_at(int i) { return i >= 0 && i < nreg && whole(i, &one) ? &one : 0; }
uint32_t fxreg_gen(void) { return gen; }
int fxstore_used(void) { return used; }

COLD static int id_ok(const char *id)
{
    int i = 0;
    for (; i < OSFX_ID_LEN && id[i]; i++) {
        char c = id[i];
        int al = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!al && (i == 0 || (c != '.' && c != '_' && c != '-'))) return 0;
    }
    return i > 0;
}

/* an entry from a file's header and knobs (f: the file's start, in RAM or the pack) */
COLD static void fill(struct fxreg *r, const uint8_t *f, uint32_t size)
{
    const struct osfx_header *h = (const struct osfx_header *)f;
    r->kind = (uint8_t)kind_of(h->kind);
    r->nknobs = h->nknobs > OSFX_MAX_KNOBS ? OSFX_MAX_KNOBS : h->nknobs;
    r->nlabels = h->nlabels > FXREG_LABELS ? FXREG_LABELS : h->nlabels;
    r->flags = h->flags; r->size = size; r->cost = h->cost;
    cpy(r->name, h->name, 24);
    if (h->format >= 2) { cpy(r->id, h->id, OSFX_ID_LEN); cpy(r->author, h->author, 16); r->version = h->version; }
    else { r->id[0] = r->author[0] = 0; r->version = 0; }
    r->num = r->id[0] ? osfx_number(r->id) : 0;
    r->at = (uint16_t)h->crc;
    const uint8_t *k = f + (h->format >= 2 ? sizeof(struct osfx_header) : 80u);   /* (format 1: an 80-byte header) */
    int left = h->nlabels;
    for (int i = 0; i < r->nknobs; i++) {
        __builtin_memcpy(&r->knob[i], k + 32u * (uint32_t)i, 32);
        r->knob[i].name[15] = 0;
        if (r->knob[i].nlabels > left) r->knob[i].nlabels = (uint8_t)left;   /* (labels it doesn't have: none) */
        left -= r->knob[i].nlabels;
    }
    const uint8_t *l = k + 32u * h->nknobs;
    for (int i = 0; i < r->nlabels; i++) { cpy(r->label[i], (const char *)l + 12 * i, 11); }
}

static int hidden(const char *id)
{
    for (uint32_t i = 0; i < H.n && i < HID_MAX; i++) if (same(H.id[i], id)) return 1;
    return 0;
}
COLD static void read_hidden(void)
{
    H.n = 0;
    if (flash_read(FXSTORE_BASE, &H, sizeof H) || H.magic != HID_MAGIC || H.n > HID_MAX ||
        crc32_image((const uint8_t *)&H, (uint32_t)((const uint8_t *)&H.crc - (const uint8_t *)&H), CRC_NO_SKIP) != H.crc)
        { H.magic = HID_MAGIC; H.n = 0; }
}
COLD static const char *write_hidden(void)
{
    H.magic = HID_MAGIC;
    H.crc = crc32_image((const uint8_t *)&H, (uint32_t)((const uint8_t *)&H.crc - (const uint8_t *)&H), CRC_NO_SKIP);
    if (flash_erase_4k(FXSTORE_BASE)) return "flash";
    if (H.n && flash_program(FXSTORE_BASE, &H, sizeof H)) return "flash";
    return 0;
}

static __attribute__((section(".ocram"), aligned(8))) uint8_t head[sizeof(struct osfx_header) + 32u * OSFX_MAX_KNOBS +
                                                                 12u * FXREG_LABELS];
static int from_flash(const struct pool_item *p, struct fxreg *r)
{
    uint32_t want = p->size < sizeof head ? p->size : (uint32_t)sizeof head;
    if (flash_read(pool_file(p), head, want)) return 0;
    fill(r, head, p->size);
    return 1;
}
static const uint8_t *in_pack(int at, uint32_t *size)
{
    const uint8_t *e = fxpack + 8 + 12u * (uint32_t)at;
    *size = rd32le(e + 8);
    return fxpack + rd32le(e + 4);
}
static int whole(int i, struct fxreg *r)              /* entry i in full; 0: it isn't there any more */
{
    const struct fxi *x = &R[i];
    if (x->where == FXR_INSTALLED) {
        const struct pool_item *p = pool_get(POOL_FX, x->num);
        if (!p || !from_flash(p, r)) return 0;
    } else {
        uint32_t n;
        const uint8_t *f = in_pack(x->at, &n);
        fill(r, f, n);
    }
    r->kind = x->kind; r->val = x->val; r->at = x->at; r->where = x->where;   /* (the pack's own: the engine's kind) */
    return 1;
}
static void add(const struct fxreg *r) { R[nreg++] = (struct fxi){r->num, r->val, r->at, r->kind, r->where}; }
int fxreg_build(void)
{
    nreg = 0; used = 0;
    for (int i = 0; i < FXREG_CACHE; i++) C[i].ok = 0;
    read_hidden();
    pack();
    if (fxpack && rd32le(fxpack) == PACK_MAGIC) {                      /* the factory modules, in the pack's order */
        uint32_t n = rd32le(fxpack + 4);
        for (uint32_t i = 0; i < n && i < 64u; i++) {
            uint32_t size;
            const uint8_t *e = fxpack + 8 + 12u * i, *f = in_pack((int)i, &size);
            fill(&one, f, size);
            one.kind = e[0]; one.val = e[1]; one.at = (uint16_t)i;
            one.where = one.id[0] && hidden(one.id) ? FXR_HIDDEN : FXR_FACTORY;
            add(&one);
        }
    }
    int nf = nreg;
    const struct pool_item *p;
    for (int j = 0; (p = pool_at(j)) != 0 && nreg < FXREG_MAX; j++) {
        if (p->kind != POOL_FX || p->stale || !from_flash(p, &one)) continue;
        used++;
        if (!one.kind || !one.id[0]) continue;
        one.where = FXR_INSTALLED;
        one.val = (int32_t)one.num;
        for (int i = 0; i < nf; i++)                       /* a factory module's id (two ids never have one number: fxstore_put): it replaces that one */
            if (R[i].num == one.num && R[i].kind == one.kind) { one.val = R[i].val; R[i].where = FXR_REPLACED; }
        add(&one);
    }
    gen++;
    return nreg;
}

static const struct fxreg *lookup(int kind, int32_t val, int also_hidden)
{
    static uint32_t now;
    int old = 0;
    for (int i = 0; i < FXREG_CACHE; i++) {
        if (C[i].ok && C[i].val == val && C[i].kind == kind && C[i].hid == also_hidden) { C[i].used = ++now; return &C[i].r; }
        if (now - C[i].used > now - C[old].used) old = i;
    }
    for (int pass = 0; pass < 2; pass++)                   /* (an installed one first: it may replace a factory one) */
        for (int i = 0; i < nreg; i++) {
            const struct fxi *r = &R[i];
            if (r->kind != kind || (pass == 0) != (r->where == FXR_INSTALLED)) continue;
            if (r->val != val && !(val >= (int32_t)OSFX_NUM_BASE && r->num == (uint32_t)val)) continue;
            if (r->where == FXR_REPLACED) continue;
            if (r->where == FXR_HIDDEN && !also_hidden) continue;
            C[old].ok = 0;
            if (!whole(i, &C[old].r)) return 0;
            C[old].val = val; C[old].kind = (uint8_t)kind; C[old].hid = (uint8_t)also_hidden; C[old].ok = 1; C[old].used = ++now;
            return &C[old].r;
        }
    return 0;
}
const struct fxreg *fxreg_find(int kind, int32_t val) { return lookup(kind, val, 1); }
const struct fxreg *fxreg_play(int kind, int32_t val, const uint8_t **file, uint32_t *flash_off)
{
    const struct fxreg *r = lookup(kind, val, 0);
    uint32_t n;
    *file = 0; *flash_off = 0;
    if (!r) return 0;
    if (r->where == FXR_INSTALLED) {
        const struct pool_item *p = pool_get(POOL_FX, r->num);
        if (!p) return 0;
        *flash_off = pool_file(p);
    }
    else *file = in_pack(r->at, &n);
    return r;
}
const char *fxreg_knob_label(const struct fxreg *r, int knob, int i)
{
    if (!r || knob < 0 || knob >= r->nknobs) return "?";
    int first = 0;                                         /* labels: the list knobs', in knob order */
    for (int k = 0; k < knob; k++) first += r->knob[k].nlabels;
    int j = first + i;
    return i >= 0 && i < r->knob[knob].nlabels && j < r->nlabels ? r->label[j] : "?";
}

/* ---- installing ------------------------------------------------------------------------------------------------ */
static const char *said(int e) { return e == POOL_FULL ? "full" : e ? "flash" : 0; }
const char *fxstore_put(const uint8_t *f, uint32_t len, const struct fxreg **got)
{
    const struct osfx_header *h = (const struct osfx_header *)f;
    *got = 0;
    if (len < sizeof *h || h->magic != OSFX_MAGIC) return "not a module";
    if (h->format != OSFX_FORMAT || h->abi != OSFX_ABI) return h->format > OSFX_FORMAT || h->abi > OSFX_ABI ?
        "made for newer firmware" : "made for older firmware";
    if (h->file_size != len) return "length";
    if (len > FXSTORE_FILE_MAX) return "too big";
    if (crc32_image(f, len, 12) != h->crc) return "damaged";
    uint32_t o = (uint32_t)sizeof *h + 32u * h->nknobs + 12u * h->nlabels;
    if (h->nknobs > OSFX_MAX_KNOBS || !kind_of(h->kind) || o + h->code_size + h->data_size + 4u * h->nreloc != len ||
        h->stack < 256u || !(h->entry & 1u) || h->entry >= h->code_size) return "damaged";
    uint32_t nl = 0;                                       /* (the list knobs' labels: as many as there are) */
    for (int i = 0; i < h->nknobs; i++) nl += f[sizeof *h + 32u * (uint32_t)i + 30];
    if (nl != h->nlabels) return "damaged";
    char id[OSFX_ID_LEN + 1];
    cpy(id, h->id, OSFX_ID_LEN);
    if (!id_ok(id)) return "bad id";
    int kind = kind_of(h->kind);
    if (h->code_size > fxmods_code_size()) return "code too big";
    if (modfx_ram_need(h) > fxmods_ram_room(kind)) return "needs too much memory";
    uint32_t num = osfx_number(id);
    for (int i = 0; i < nreg; i++) {
        if (R[i].num != num || !whole(i, &one)) continue;
        if (!same(one.id, id)) return "id clash";          /* (two ids, one number: refused) */
        if (one.kind != kind) return "id taken by another kind";
    }
    const char *e = said(pool_put(POOL_FX, num, id, f, len, h->crc));
    fxreg_build();
    for (int i = 0; !e && i < nreg; i++) if (R[i].where == FXR_INSTALLED && R[i].num == num) *got = fxreg_at(i);
    return e;
}

COLD const char *fxstore_del(uint32_t num)
{
    for (int i = 0; i < nreg; i++) {
        const struct fxi *r = &R[i];
        if (r->num != num) continue;
        if (r->where == FXR_INSTALLED) {
            const char *e = said(pool_del(POOL_FX, num));
            if (e) return e;
        } else if (r->where == FXR_FACTORY) {
            if (H.n >= HID_MAX) return "full";
            whole(i, &one);
            for (int j = 0; j < OSFX_ID_LEN; j++) H.id[H.n][j] = one.id[j];
            H.n++;
            const char *e = write_hidden();
            if (e) return e;
        } else continue;                                   /* (hidden or replaced already: the installed one) */
        fxreg_build();
        return 0;
    }
    return "no such module";
}

COLD const char *fxstore_restore(uint32_t num)
{
    if (num) {                                             /* one hidden factory module */
        const struct fxreg *r = 0;
        for (int i = 0; i < nreg && !r; i++) if (R[i].num == num && R[i].where == FXR_HIDDEN) r = fxreg_at(i);
        if (!r) return "no such module";
        uint32_t k = 0;
        for (uint32_t j = 0; j < H.n; j++)
            if (!same(H.id[j], r->id)) { if (k != j) __builtin_memcpy(H.id[k], H.id[j], OSFX_ID_LEN); k++; }
        H.n = k;
    } else {
        if (!H.n) return 0;
        H.n = 0;
    }
    const char *e = write_hidden();
    fxreg_build();
    return e;
}
