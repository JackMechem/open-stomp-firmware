/* v77: installed effect modules, and the list of every module the pedal knows (analysis/modules-install.md).
 *
 * The store, in flash: the shared storage (pool.h). The hidden list (the ids of factory modules the owner deleted) is in the
 * sector at FXSTORE_BASE.
 *
 * The registry (fxreg_*): the factory modules (the firmware's pack, drivers/fxmods.c) and the installed ones, with
 * what a block's type value holds for each (val): a factory module its old index (0..9 OD/FX, ...), an installed one
 * its number (osfx_abi.h osfx_number), unless it has a factory module's id: then it replaces that one (the index).
 * Everything here runs in the main loop. */
#pragma once
#include <stdint.h>
#include "../sdk/os/osfx_abi.h"
#include "pool.h"

#define FXSTORE_BASE     0x00700000u
#define FXSTORE_FILE_MAX (0x8000u - 64u)
#define FXSTORE_MOST     POOL_ITEMS                        /* installed at once: as many as there is room for (build 199) */
#define FXREG_MAX        (64 + FXSTORE_MOST)
#define FXREG_LABELS     32                                /* list labels kept per module (the rest show "?") */

enum { FXR_FACTORY, FXR_INSTALLED, FXR_HIDDEN, FXR_REPLACED };   /* REPLACED: a factory one an installed one replaces */

/* A module in full. Build 199: the registry itself keeps 12 bytes of each; this is read from its file when asked for, into one of
 * FXREG_CACHE places (fxreg_find, fxreg_play: the one not asked for the longest goes, so the blocks' own, asked for in
 * every pass, stay) or one that the next fxreg_at uses again. */
#define FXREG_CACHE      64
struct fxreg {
    uint32_t num;                                          /* osfx_number(id) */
    int32_t val;                                           /* a block's type value for it */
    uint8_t kind;                                          /* the block kind: 1 OD/FX, 5 Mod, 6 Delay, 7 Reverb */
    uint8_t where;                                         /* FXR_* */
    uint8_t nknobs, nlabels;
    uint16_t at;                                           /* factory: its pack entry; installed: of its checksum (another file: another) */
    uint16_t version;
    uint32_t flags, size, cost;
    char id[OSFX_ID_LEN + 1], name[25], author[17];
    struct osfx_knob knob[OSFX_MAX_KNOBS];
    char label[FXREG_LABELS][12];
};

const char *fxpack_help(void);                             /* USB "help": apps/v7-ui/help.txt, in the factory modules' pack */
int fxreg_build(void);                                     /* (again) after a change; the count */
int fxreg_count(void);
const struct fxreg *fxreg_at(int i);
uint32_t fxreg_gen(void);                                  /* changes whenever the list does */
/* the module that plays kind's type value val: 0 if none (missing, hidden); a factory one in the pack (*file), an
 * installed one in flash (*flash_off) */
const struct fxreg *fxreg_play(int kind, int32_t val, const uint8_t **file, uint32_t *flash_off);
const struct fxreg *fxreg_find(int kind, int32_t val);   /* the same, also a hidden one (its name) */
const char *fxreg_knob_label(const struct fxreg *r, int knob, int i);   /* a list knob's entry i */

/* the store's side; each returns 0 or an error text (for "err fxput <it>") */
const char *fxstore_put(const uint8_t *f, uint32_t len, const struct fxreg **got);
const char *fxstore_del(uint32_t num);                     /* installed: erased; factory: hidden */
const char *fxstore_restore(uint32_t num);                 /* a hidden factory module shown again (0: every one) */
int fxstore_used(void);                                    /* modules installed */
/* the most RAM a module of this block kind can have (drivers/fxmods.c), and the code pool */
uint32_t fxmods_ram_room(int kind);
uint32_t fxmods_code_size(void);
