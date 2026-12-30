/* Installed shells (shellstore.h) */
#include "shellstore.h"
#include "shell_file.h"
#include "../sdk/os/osfx_abi.h"
#include "flash.h"
#include "rt.h"

#ifdef FXMODS_NO_COLD
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))   /* the main loop's: in flash (no strings here: those of a
                                                                  driver would go to ITCM; the commands have them) */
#endif

#define REC_MAGIC 0x54534853u                              /* "SHST" */
struct rec {                                               /* a place's first 64 bytes */
    uint32_t magic, size, crc, num;                        /* crc: the file's own (its header's) */
    char id[24];
    uint32_t seq;                                          /* counts installs: of two with one id, the higher is the newer */
    uint32_t reserved[4];
    uint32_t check;                                        /* CRC-32 of everything before it */
};
_Static_assert(sizeof(struct rec) == 64, "shellstore: record");
_Static_assert(SHELLSTORE_BASE == FLASH_WRITABLE4_LO && SHELLSTORE_BASE + (SHELLSTORE_PLACES + 1) * SHELLSTORE_PLACE == FLASH_WRITABLE4_HI,
               "shellstore: past its range");

static __attribute__((section(".sdram"), aligned(8))) struct shellinfo shs_list[SHELLSTORE_PLACES];
static int n_s, model_s;
static uint32_t seq_s;                                     /* the highest seen */

/* made for this pedal (0: a pedal that doesn't say what it is: any) */
static int for_this(uint32_t models) { return !model_s || (models >> (model_s & 31) & 1u); }
static uint32_t place_off(uint32_t p) { return SHELLSTORE_BASE + p * SHELLSTORE_PLACE; }
COLD static int same(const char *a, const char *b)
{
    for (int i = 0; i < 24; i++) { if (a[i] != b[i]) return 0; if (!a[i]) break; }
    return 1;
}
/* a header's text: at most n characters, printable ones */
COLD static void text(char *d, const char *s, int n)
{
    int i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i] >= ' ' && s[i] <= '~' ? s[i] : '?';
    d[i] = 0;
}
COLD static int id_ok(const char *id)
{
    int i = 0;
    for (; i < 24 && id[i]; i++) {
        char c = id[i];
        int al = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!al && (i == 0 || (c != '.' && c != '_' && c != '-'))) return 0;
    }
    return i > 0;
}

/* place p's shell: 0 there is none */
COLD static int look(uint32_t p, struct shellinfo *s)
{
    struct rec r;
    struct oss_header h;
    uint32_t a = place_off(p);
    if (flash_read(a, &r, sizeof r) || r.magic != REC_MAGIC || crc32_image((const uint8_t *)&r, sizeof r - 4u, CRC_NO_SKIP) != r.check ||
        r.size < sizeof h || r.size > SHELL_FILE_MAX || flash_read(a + 64u, &h, sizeof h) || h.magic != OSS_MAGIC || h.crc != r.crc) return 0;
    s->num = r.num; s->size = r.size; s->crc = r.crc; s->seq = r.seq;
    s->screens = h.screens; s->models = h.models; s->version = h.version; s->abi = h.abi;
    s->place = (uint8_t)p;
    s->nsettings = h.nsettings > OSS_MAX_SET ? OSS_MAX_SET : h.nsettings;
    s->nlabels = h.nlabels > OSS_MAX_LABELS ? OSS_MAX_LABELS : h.nlabels;
    s->state = h.format > OSS_FORMAT || (h.format == OSS_FORMAT && h.abi > OSS_ABI) ? SHS_NEWER
             : h.format != OSS_FORMAT || h.abi != OSS_ABI ? SHS_OLDER : !for_this(h.models) ? SHS_MODEL : SHS_OK;
    if (s->state == SHS_OLDER || s->state == SHS_NEWER) s->nsettings = s->nlabels = 0;   /* (they may look different there) */
    text(s->id, r.id, 24); text(s->name, h.name, 23); text(s->author, h.author, 16);
    return 1;
}

COLD int shellstore_build(int model)
{
    model_s = model;
    n_s = 0; seq_s = 0;
    for (uint32_t p = 1; p <= SHELLSTORE_PLACES; p++) {
        struct shellinfo *s = &shs_list[n_s];
        if (!look(p, s)) continue;
        if (s->seq > seq_s) seq_s = s->seq;
        int k = 0;
        while (k < n_s && !same(shs_list[k].id, s->id)) k++;
        if (k == n_s) n_s++;
        else if (s->seq > shs_list[k].seq) shs_list[k] = *s;             /* (two versions: the newer; the other's place is free) */
    }
    return n_s;
}
COLD int shellstore_count(void) { return n_s; }
COLD const struct shellinfo *shellstore_at(int i) { return i >= 0 && i < n_s ? &shs_list[i] : 0; }
COLD const struct shellinfo *shellstore_find(uint32_t num)
{
    for (int i = 0; i < n_s; i++) if (shs_list[i].num == num) return &shs_list[i];
    return 0;
}
COLD uint32_t shellstore_file(const struct shellinfo *s) { return place_off(s->place) + 64u; }
COLD int shellstore_setting(const struct shellinfo *s, int k, struct oss_setting *out)
{
    if (k < 0 || k >= s->nsettings) return -1;
    if (flash_read(shellstore_file(s) + (uint32_t)(sizeof(struct oss_header) + sizeof *out * (uint32_t)k), out, sizeof *out)) return -1;
    out->name[sizeof out->name - 1] = 0; out->unit[sizeof out->unit - 1] = 0;
    return 0;
}
COLD int shellstore_label(const struct shellinfo *s, int k, int j, char out[17])
{
    struct oss_setting t;
    int first = 0;                                         /* (the lists' choices, in the settings' order) */
    out[0] = 0;
    for (int i = 0; i < k; i++) { if (shellstore_setting(s, i, &t)) return -1; first += t.nlabels; }
    if (shellstore_setting(s, k, &t) || j < 0 || j >= t.nlabels || first + j >= s->nlabels) return -1;
    out[16] = 0;
    return flash_read(shellstore_file(s) + (uint32_t)(sizeof(struct oss_header) + sizeof t * s->nsettings + 16u * (uint32_t)(first + j)), out, 16u);
}

COLD int shellstore_put(const uint8_t *f, uint32_t len, const struct shellinfo **got)
{
    struct oss_header h;
    struct rec r;
    *got = 0;
    switch (shell_file_check(f, len, &h)) {
    case SHELL_FILE_OK: break;
    case SHELL_FILE_NONE: return SHSE_NOT;
    case SHELL_FILE_OLDER: return SHSE_OLDER;
    case SHELL_FILE_NEWER: return SHSE_NEWER;
    case SHELL_FILE_LENGTH: return SHSE_LENGTH;
    default: return SHSE_DAMAGED;
    }
    if (len > SHELL_FILE_MAX) return SHSE_BIG;
    if (!id_ok(h.id) || !h.name[0]) return SHSE_ID;
    if (h.code_size > SHELLSTORE_PLACE) return SHSE_CODE;
    if (h.stack + h.data_size + h.bss_size + h.arena > SHELL_OWN_MAX) return SHSE_MEMORY;   /* (each under 16 MB: checked) */
    if (!for_this(h.models)) return SHSE_MODEL;
    __builtin_memset(&r, 0, sizeof r);
    text(r.id, h.id, 23);
    r.id[23] = h.id[23];
    char id[25];
    text(id, h.id, 24);
    r.magic = REC_MAGIC; r.size = len; r.crc = h.crc; r.num = osfx_number(id); r.seq = seq_s + 1u;
    r.check = crc32_image((const uint8_t *)&r, sizeof r - 4u, CRC_NO_SKIP);
    uint32_t old = 0, used = 0, p = 1;
    for (int i = 0; i < n_s; i++) {
        used |= 1u << shs_list[i].place;
        if (same(shs_list[i].id, r.id)) old = shs_list[i].place;
        else if (shs_list[i].num == r.num) return SHSE_CLASH;     /* (two ids, one number) */
    }
    while (p <= SHELLSTORE_PLACES && (used >> p & 1u)) p++;
    if (p > SHELLSTORE_PLACES || (!old && n_s >= SHELLSTORE_MAX)) return SHSE_FULL;
    const uint32_t a = place_off(p);
    for (uint32_t s = 0; s < 64u + len; s += 4096u) if (flash_erase_4k(a + s)) return SHSE_FLASH;
    if (flash_program(a + 64u, f, len) || !flash_same(a + 64u, f, len)) return SHSE_FLASH;
    if (flash_program(a, &r, sizeof r) || !flash_same(a, &r, sizeof r)) return SHSE_FLASH;
    int e = old && flash_erase_4k(place_off(old)) ? SHSE_FLASH : 0;   /* (the new one is in: the old goes) */
    shellstore_build(model_s);
    *got = shellstore_find(r.num);
    return e ? e : *got ? 0 : SHSE_FLASH;
}

COLD int shellstore_del(uint32_t num)
{
    const struct shellinfo *s = shellstore_find(num);
    if (!s) return SHSE_NONE;
    /* (an older version left behind by a power cut would come back: every record with this id goes, the newest last) */
    char id[25];
    uint32_t at = s->place;
    __builtin_memcpy(id, s->id, sizeof id);
    int e = 0;
    for (uint32_t p = 1; p <= SHELLSTORE_PLACES && !e; p++) {
        struct shellinfo t;
        if (p != at && look(p, &t) && same(t.id, id)) e = flash_erase_4k(place_off(p));
    }
    if (!e) e = flash_erase_4k(place_off(at));
    shellstore_build(model_s);
    return e ? SHSE_FLASH : 0;
}
