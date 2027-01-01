/* Installed shells (shellstore.h) */
#include "shellstore.h"
#include "shell_file.h"
#include "../sdk/os/osfx_abi.h"
#include "flash.h"
#include "pool.h"
#include "rt.h"

#ifdef FXMODS_NO_COLD
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))   /* the main loop's: in flash (no strings here: those of a
                                                                  driver would go to ITCM; the commands have them) */
#endif

static __attribute__((section(".sdram"), aligned(8))) struct shellinfo shs_list[SHELLSTORE_LIST];
static int n_s, model_s;

/* made for this pedal (0: a pedal that doesn't say what it is: any) */
static int for_this(uint32_t models) { return !model_s || (models >> (model_s & 31) & 1u); }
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

COLD int shellstore_build(int model)
{
    const struct pool_item *p;
    model_s = model;
    n_s = 0;
    for (int j = 0; (p = pool_at(j)) != 0 && n_s < SHELLSTORE_LIST; j++) {
        struct shellinfo *s = &shs_list[n_s];
        struct oss_header h;
        if (p->kind != POOL_SHELL || p->stale || flash_read(pool_file(p), &h, sizeof h)) continue;
        s->num = p->num; s->size = p->size; s->crc = h.crc;
        s->screens = h.screens; s->models = h.models; s->version = h.version; s->abi = h.abi;
        s->nsettings = h.nsettings > OSS_MAX_SET ? OSS_MAX_SET : h.nsettings;
        s->nlabels = h.nlabels > OSS_MAX_LABELS ? OSS_MAX_LABELS : h.nlabels;
        s->state = h.format > OSS_FORMAT || (h.format == OSS_FORMAT && h.abi > OSS_ABI) ? SHS_NEWER
                 : h.format != OSS_FORMAT || h.abi != OSS_ABI ? SHS_OLDER : !for_this(h.models) ? SHS_MODEL : SHS_OK;
        if (s->state == SHS_OLDER || s->state == SHS_NEWER) s->nsettings = s->nlabels = 0;   /* (they may look different there) */
        text(s->id, h.id, 24); text(s->name, h.name, 23); text(s->author, h.author, 16);
        n_s++;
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
COLD uint32_t shellstore_file(const struct shellinfo *s) 
{
    const struct pool_item *p = pool_get(POOL_SHELL, s->num);
    return p ? pool_file(p) : 0;
}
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
    char id[25];
    text(id, h.id, 24);
    const uint32_t num = osfx_number(id);
    const struct shellinfo *was = shellstore_find(num);
    for (int i = 0; was && i < 24; i++) if (was->id[i] != id[i]) return SHSE_CLASH; else if (!id[i]) break;   /* (two ids, one number) */
    if (!was && n_s >= SHELLSTORE_MAX) return SHSE_FULL;
    const int e = pool_put(POOL_SHELL, num, id, f, len, h.crc);
    shellstore_build(model_s);
    *got = shellstore_find(num);
    return e == POOL_FULL ? SHSE_FULL : e || !*got ? SHSE_FLASH : 0;
}

COLD int shellstore_del(uint32_t num)
{
    if (!shellstore_find(num)) return SHSE_NONE;
    const int e = pool_del(POOL_SHELL, num);
    shellstore_build(model_s);
    return e ? SHSE_FLASH : 0;
}
