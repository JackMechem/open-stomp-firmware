/* Update mode, mended (loader.h) */
#include "loader.h"
#include "flash.h"
#include "rt.h"

#define LEN   0xFB58u                                      /* its length, in every unit seen and in the official file */
#define KNOWN 0x652C006Fu                                  /* CRC-32 of it (version 20201210: the Lite's, Dual Stomp's and Tiny Stomp's dumps) */

static uint32_t sum(uint32_t off, uint8_t *buf)            /* 0: can't be read */
{
    return flash_read(off, buf, LOADER_ROOM) ? 0 : crc32_image(buf, LEN, CRC_NO_SKIP);
}
int loader_state(uint8_t *buf)                             /* (DAMAGED: buf then holds the spare) */
{
    int r = LOADER_OTHER;
    for (int i = 0; i < 3; i++) {                          /* (a bad read isn't a bad loader: three times the same) */
        const uint32_t a = sum(FLASH_LOADER, buf), b = sum(FLASH_SPARE, buf);
        if (a && a == b) return LOADER_OK;
        const int now = a == KNOWN ? LOADER_SPARE : a && b == KNOWN ? LOADER_DAMAGED : LOADER_OTHER;
        if (i && now != r) return LOADER_OTHER;
        r = now;
    }
    return r;
}
int loader_repair(uint8_t *buf)
{
    if (loader_state(buf) != LOADER_DAMAGED) return -1;
    flash_loader_open = 1;
    for (uint32_t s = 0; s < LOADER_ROOM; s += 4096u)
        for (int i = 0; i < 3 && !flash_same(FLASH_LOADER + s, buf + s, 4096u); i++)
            if (!flash_erase_4k(FLASH_LOADER + s)) flash_program(FLASH_LOADER + s, buf + s, 4096u);
    flash_loader_open = 0;
    return loader_state(buf) == LOADER_OK ? 0 : -2;
}
