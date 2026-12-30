/* The shell chosen, and every shell's settings' values, in the store's place 0 (shellstore.h): 32 sectors of 4 KB, each
 * save a whole copy in the next one, so power lost at any moment leaves the last copy or the new one. Behind a copy, pairs of
 * bytes are cleared as a shell starts (the first) and once it has drawn (the second): a pedal that finds only the first
 * restarted in between. One byte before them is cleared once the settings image has the same choice. Everything here is the main loop's. */
#pragma once
#include <stdint.h>

#define SHV_MAX  288                                       /* (10 installed, 12 settings and a state each, and the factory one: 134) */
#define SHV_STATE 0xFFFFFFFFu                              /* key: not a setting: how often it was ended since it was chosen,
                                                              + 256: stay off until it is chosen again */
#define SHV_LIVE  1u                                       /* key of num 0: Home was Live when the original was chosen */
#define SHV_GONE  2u                                       /* key of num 0: the factory shell was removed (shdel; shrestore) */
#define SHV_KEPT 16                                        /* places only the keys above get: a full table must not lose them */
struct shv { uint32_t num, key; int32_t v; };              /* num: osfx_number(id) */
struct shv_copy {
    uint32_t magic, seq, size, crc;                        /* crc: CRC-32 of its `size` bytes, this field as zero */
    uint32_t chosen;                                       /* a shell's num; 0: the original interface */
    float old[4], before[4];                               /* "new_ui", "ui_style", "scheme", "ui_font" as they go with it, and as the
                                                              settings image had them when it was written (shells.h) */
    struct shv v[SHV_MAX];
};
extern struct shv_copy shv;
extern int shv_n;

int shv_load(void);                                        /* 1: found; 2: found, and the pedal restarted while a shell started */
int shv_save(void);                                        /* 0 done */
void shv_followed(void);                                   /* the settings image has `old` now */
int shv_was_followed(void);
void shv_started(int drawn);                               /* 0: a shell starts; 1: it has drawn */
int32_t shv_get(uint32_t num, uint32_t key, int32_t none);
int shv_set(uint32_t num, uint32_t key, int32_t v);        /* 0; -1: no room */
void shv_drop(uint32_t num);                               /* all of its */
