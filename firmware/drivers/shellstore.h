/* Installed shells (.osshell, sdk/shell/osshell_abi.h): the store in flash and the list of what is in it. Like the effect
 * modules' (fxstore.h); nothing here runs one (shell.h does).
 *
 * In flash: the shared storage (pool.h), in its part from SHELLSTORE_BASE. The first 128 KB there are the one chosen and their
 * settings' values (shellval.h).
 *
 * Everything here is the main loop's. */
#pragma once
#include <stdint.h>
#include "../sdk/shell/osshell_abi.h"
#include "pool.h"

#define SHELLSTORE_BASE   0x00900000u
#define SHELLSTORE_PLACE  0x20000u
#define SHELLSTORE_MAX    1800                             /* shells listed: more than there is room for (the smallest that draws anything
                                                              takes two sectors) */
#define SHELL_FILE_MAX    (SHELLSTORE_PLACE - 64u)
/* What a shell's own memory (stack, data, bss, arena) may come to: SHELL_RAM_MAX (shell.h) without the description, the
 * pixels and 128 KB for the fonts, which a later firmware may draw larger. tools/osshell.py has the same number */
#define SHELL_OWN_MAX     0x18000u                         /* 96 KB */

enum { SHS_OK, SHS_OLDER, SHS_NEWER, SHS_MODEL };          /* can it run here: made for older / newer firmware, another model */

struct shellinfo {                                         /* an installed shell */
    uint32_t num, size, crc;                               /* num: osfx_number(id) */
    uint32_t screens, models;                              /* the header's */
    uint16_t version, abi;
    uint8_t state, nsettings, nlabels;                     /* state: SHS_* */
    char id[25], name[25], author[17];
};

/* what an install or a delete says (0: done) */
enum { SHSE_OK, SHSE_NOT, SHSE_OLDER, SHSE_NEWER, SHSE_LENGTH, SHSE_DAMAGED, SHSE_BIG, SHSE_ID, SHSE_CODE, SHSE_MEMORY, SHSE_MODEL,
       SHSE_CLASH, SHSE_FULL, SHSE_FLASH, SHSE_NONE };

int shellstore_build(int model);                           /* read the store (at the first use; after a change by itself): how many */
int shellstore_count(void);
const struct shellinfo *shellstore_at(int i);              /* the i-th, by place; 0 */
const struct shellinfo *shellstore_find(uint32_t num);
uint32_t shellstore_file(const struct shellinfo *s);       /* where its file is in flash (SHELL_FILE_MAX is the most it has) */
/* its k-th setting, and the j-th choice of that (a list's): read from the file; 0 done */
int shellstore_setting(const struct shellinfo *s, int k, struct oss_setting *out);
int shellstore_label(const struct shellinfo *s, int k, int j, char out[17]);
int shellstore_put(const uint8_t *f, uint32_t len, const struct shellinfo **got);   /* SHSE_* */
int shellstore_del(uint32_t num);
