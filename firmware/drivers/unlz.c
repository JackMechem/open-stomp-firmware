/* A raw LZMA stream with lc 0, lp 1, pb 1 (tools/fxmods.py lz(), tools/fontpack.py), unpacked: the built-in effects
 * and the fonts, once at start-up. Every read, copy and write is bounded; the callers check what came out. */
#include "unlz.h"
#if defined(__arm__) && !defined(FXMODS_NO_COLD)   /* (harness/qemu_fxdsp has no such section) */
#define LZ_COLD __attribute__((section(".res.code"), noinline))
#define LZ_RAM __attribute__((section(".sdram"), aligned(8)))
#else
#define LZ_COLD
#define LZ_RAM
#endif
struct lz_len { uint16_t choice, choice2, low[2][8], mid[2][8], high[256]; };
struct lz_p {                                              /* the probabilities (all uint16_t) */
    uint16_t match[12][2], rep[12], rep0[12], rep1[12], rep2[12], rep0l[12][2], slot[4][64], dist[115], align[16];
    struct lz_len len, replen;
    uint16_t lit[2][0x300];
};
static LZ_RAM struct lz_p lzp;
struct lz_rc { const uint8_t *s, *e; uint32_t range, code; };

LZ_COLD static uint32_t lz_bit(struct lz_rc *r, uint16_t *p)
{
    if (r->range < 1u << 24) { r->range <<= 8; r->code = r->code << 8 | (r->s < r->e ? *r->s++ : 0u); }
    uint32_t b = (r->range >> 11) * *p;
    if (r->code < b) { r->range = b; *p = (uint16_t)(*p + ((2048u - *p) >> 5)); return 0; }
    r->range -= b; r->code -= b; *p = (uint16_t)(*p - (*p >> 5));
    return 1;
}
LZ_COLD static uint32_t lz_tree(struct lz_rc *r, uint16_t *p, int bits)     /* highest bit first */
{
    uint32_t m = 1;
    for (int i = 0; i < bits; i++) m = m << 1 | lz_bit(r, p + m);
    return m - (1u << bits);
}
LZ_COLD static uint32_t lz_rtree(struct lz_rc *r, uint16_t *p, int bits)    /* lowest bit first */
{
    uint32_t m = 1, v = 0;
    for (int i = 0; i < bits; i++) { uint32_t b = lz_bit(r, p + m); m = m << 1 | b; v |= b << i; }
    return v;
}
LZ_COLD static uint32_t lz_length(struct lz_rc *r, struct lz_len *l, uint32_t ps)
{
    if (!lz_bit(r, &l->choice)) return 2u + lz_tree(r, l->low[ps], 3);
    if (!lz_bit(r, &l->choice2)) return 10u + lz_tree(r, l->mid[ps], 3);
    return 18u + lz_tree(r, l->high, 8);
}
LZ_COLD uint32_t unlz(const uint8_t *s, uint32_t zn, uint8_t *d, uint32_t n)
{
    struct lz_rc r = {s + 5, s + zn, 0xFFFFFFFFu, 0};
    if (zn < 5) return 0;
    for (int i = 1; i < 5; i++) r.code = r.code << 8 | s[i];
    for (uint32_t i = 0; i < sizeof lzp / 2; i++) ((uint16_t *)&lzp)[i] = 1024;
    uint32_t o = 0, st = 0, rep[4] = {0, 0, 0, 0};         /* rep: the last distances - 1 */
    while (o < n) {
        uint32_t ps = o & 1u, len;
        if (!lz_bit(&r, &lzp.match[st][ps])) {             /* a byte */
            uint16_t *p = lzp.lit[ps];
            uint32_t m = 1;
            if (st >= 7) {
                if (rep[0] >= o) return 0;
                uint32_t mb = d[o - rep[0] - 1];
                do {
                    uint32_t b = mb >> 7 & 1u, x = lz_bit(&r, p + ((1u + b) << 8) + m);
                    mb <<= 1; m = m << 1 | x;
                    if (x != b) break;
                } while (m < 0x100);
            }
            while (m < 0x100) m = m << 1 | lz_bit(&r, p + m);
            d[o++] = (uint8_t)m;
            st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6;
            continue;
        }
        if (!lz_bit(&r, &lzp.rep[st])) {                   /* a new distance */
            rep[3] = rep[2]; rep[2] = rep[1]; rep[1] = rep[0];
            len = lz_length(&r, &lzp.len, ps);
            uint32_t q = lz_tree(&r, lzp.slot[len < 6 ? len - 2 : 3], 6);
            if (q >= 4) {
                uint32_t k = (q >> 1) - 1u;
                uint32_t v = (2u | (q & 1u)) << k;
                if (q < 14) v += lz_rtree(&r, lzp.dist + v - q, (int)k);
                else {
                    uint32_t x = 0;
                    for (k -= 4; k; k--) {
                        if (r.range < 1u << 24) { r.range <<= 8; r.code = r.code << 8 | (r.s < r.e ? *r.s++ : 0u); }
                        r.range >>= 1; x <<= 1;
                        if (r.code >= r.range) { r.code -= r.range; x |= 1u; }
                    }
                    v += (x << 4) + lz_rtree(&r, lzp.align, 4);
                }
                q = v;
            }
            rep[0] = q;
            st = st < 7 ? 7 : 10;
        } else {
            if (!lz_bit(&r, &lzp.rep0[st])) {
                if (!lz_bit(&r, &lzp.rep0l[st][ps])) {     /* one byte from the last distance */
                    if (rep[0] >= o) return 0;
                    d[o] = d[o - rep[0] - 1]; o++;
                    st = st < 7 ? 9 : 11;
                    continue;
                }
            } else {
                uint32_t v;
                if (!lz_bit(&r, &lzp.rep1[st])) v = rep[1];
                else {
                    if (!lz_bit(&r, &lzp.rep2[st])) v = rep[2];
                    else { v = rep[3]; rep[3] = rep[2]; }
                    rep[2] = rep[1];
                }
                rep[1] = rep[0]; rep[0] = v;
            }
            len = lz_length(&r, &lzp.replen, ps);
            st = st < 7 ? 8 : 11;
        }
        if (rep[0] >= o || len > n - o) return 0;          /* (also the end mark: too early) */
        for (; len; len--, o++) d[o] = d[o - rep[0] - 1];
    }
    return n;
}
