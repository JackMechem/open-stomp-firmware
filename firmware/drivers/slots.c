#include "slots.h"
#include "flash.h"
#include "rt.h"

#include "pool.h"

#define NAM_SIZE 0x4000u
#define IR_SIZE  0x8000u
static int pk(int kind) { return kind == SLOT_KIND_IR ? POOL_IR : POOL_NAM; }
uint32_t slot_offset(int kind, int i)
{
    const struct pool_item *p = pool_get(pk(kind), (uint32_t)i);
    return p ? pool_file(p) : 0;
}

uint32_t slot_capacity(int kind) { return kind == SLOT_KIND_NAM ? NAM_SIZE : kind == SLOT_KIND_IR ? IR_SIZE : 0; }


static int parse_header(int kind, const uint8_t *h, struct slot_info *out)
{
    out->used = 0;
    if (h[0] != 'O' || h[1] != 'S' || h[2] != 'S' || h[3] != 'B' || rd32le(h + 4) != 1) return 0;
    if ((int)rd32le(h + 8) != kind) return 0;
    uint32_t plen = rd32le(h + 12);
    if (plen == 0 || plen > slot_capacity(kind) - SLOT_HDR_SIZE) return 0;
    out->payload_len = plen;
    out->payload_crc = rd32le(h + 16);
    uint32_t lb = rd32le(h + 20);
    __builtin_memcpy(&out->loudness, &lb, 4);
    for (int i = 0; i < 47; i++) out->name[i] = (char)h[24 + i];   /* name[32] + reserved[16] (v37) */
    out->name[47] = 0;
    out->used = 1;
    return 1;
}

int slot_info_of(const struct pool_item *p, struct slot_info *out)
{
    uint8_t h[SLOT_HDR_SIZE];
    out->used = 0;
    if (!p) return 0;
    int r = flash_read(pool_file(p), h, sizeof h);
    if (!r) parse_header(p->kind == POOL_IR ? SLOT_KIND_IR : SLOT_KIND_NAM, h, out);
    return r;
}
static int no_slot(int i) { return i < 0 || i >= SLOT_COUNT || i == SLOT_FIRST; }
int slot_info(int kind, int i, struct slot_info *out)
{
    out->used = 0;
    return no_slot(i) ? -1 : slot_info_of(pool_get(pk(kind), (uint32_t)i), out);
}

int slot_load(int kind, int i, void *buf, uint32_t cap)
{
    struct slot_info si;
    int r = slot_info(kind, i, &si);
    if (r) return r;
    if (!si.used) return -2;
    if (si.payload_len > cap) return -3;
    r = flash_read(slot_offset(kind, i) + SLOT_HDR_SIZE, buf, si.payload_len);
    if (r) return r;
    if (crc32_image((const uint8_t *)buf, si.payload_len, CRC_NO_SKIP) != si.payload_crc) return -4;
    return (int)si.payload_len;
}

int slot_save(int kind, int i, const uint8_t *image, uint32_t len)
{
    struct slot_info si, was;
    if (no_slot(i) || len < SLOT_HDR_SIZE || len > slot_capacity(kind)) return -1;
    if (!parse_header(kind, image, &si) || si.payload_len + SLOT_HDR_SIZE != len) return -2;
    if (crc32_image(image + SLOT_HDR_SIZE, si.payload_len, CRC_NO_SKIP) != si.payload_crc) return -3;
    const int same = !slot_info(kind, i, &was) && was.used && was.payload_crc == si.payload_crc;
    int e = pool_put(pk(kind), (uint32_t)i, 0, image, len, si.payload_crc);
    if (!e && kind == SLOT_KIND_NAM && !same) e = pool_del(POOL_LIGHT, (uint32_t)i);   /* (the filter was made for the model before) */
    return e == POOL_FULL ? SLOT_FULL : e ? -30 : 0;
}

/* build 139: rename slot i: printable ASCII (others become '?'), up to 47 characters. Build 195: it is stored anew, so a power cut leaves
 * the old name or the new one (before: its first sector was rewritten in place) */
int slot_rename(int kind, int i, const char *name)
{
#ifdef __arm__
    __attribute__((section(".tuner.pool"), aligned(8)))
#endif
    static uint8_t b[IR_SIZE];
    const struct pool_item *p = pool_get(pk(kind), (uint32_t)i);
    struct slot_info si;
    if (!p) return -2;
    const uint32_t len = p->size;
    int r = len > sizeof b ? -2 : flash_read(pool_file(p), b, len);
    if (r) return r;
    if (!parse_header(kind, b, &si)) return -2;
    int n = 0;
    for (; n < 47 && name[n]; n++) b[24 + n] = name[n] >= 32 && name[n] < 127 ? (uint8_t)name[n] : '?';
    if (!n) return -5;
    for (int k = n; k < 48; k++) b[24 + k] = 0;
    return slot_save(kind, i, b, len);
}

int slot_delete(int kind, int i)
{
    int e = pool_del(pk(kind), (uint32_t)i);
    if (!e && kind == SLOT_KIND_NAM) e = pool_del(POOL_LIGHT, (uint32_t)i);
    return e ? -30 : 0;
}
