#include "nam_a2.h"

namespace {

constexpr int MAX_LAYERS = 32;
constexpr int MAX_C = 8;
constexpr int MAX_WEIGHTS = 4096;      /* A2-Lite (C=3): 1,870 */
constexpr int RING_POOL = 24576;       /* floats: A2-Lite (C=3) with 32-frame blocks needs 21,282 */
/* v73: one arena for the weights, then the history, then (nam_spare) what the model leaves: the Light amp's state
 * (nam_light.cpp). Before v73 the weights and the history were two arrays of the same total size. */
constexpr int ARENA = MAX_WEIGHTS + RING_POOL;
constexpr int ARENA0 = ARENA - 1024;   /* 27,648 floats: A2-Lite (23,152) + Light (4,449) = 27,601; frees 4 KB DTCM */
constexpr int DTCM_W1 = 1904;          /* Engine 1 fast DTCM weight pool (A2-Lite uses 1,870 floats) */
constexpr int MAX_HEAD_K = 32;

struct Layer {
    int k;
    uint32_t d_c;                      /* d * C (in floats) */
    float slope;
    const float *conv_w, *conv_b, *mix_w, *l1_w, *l1_b;
    float *ring;                       /* size_c floats (frames x C): look-back + one block */
    uint32_t size_c;
    uint32_t wp_c;                     /* float index (frame * C) where the next sample is written */
};
#if defined(__arm__) && defined(__GNUC__)
static_assert(__builtin_offsetof(Layer, k) == 0 &&
              __builtin_offsetof(Layer, d_c) == 4 &&
              __builtin_offsetof(Layer, conv_w) == 12 &&
              __builtin_offsetof(Layer, conv_b) == 16 &&
              __builtin_offsetof(Layer, mix_w) == 20 &&
              __builtin_offsetof(Layer, ring) == 32 &&
              __builtin_offsetof(Layer, size_c) == 36);
#endif

struct Model {
    int C = 0, L = 0, head_k = 0;
    float head_scale = 0, sample_rate = 0;
    char name[32] = {};
    const float *rech_w = nullptr, *head_w = nullptr;
    float head_b = 0;
    Layer layers[MAX_LAYERS];
    uint32_t t = 0;                    /* sample counter (ring write position) */
    float hring[MAX_HEAD_K * MAX_C];   /* head input history, head_k frames (power of two, or linear window for C=3) */
    uint32_t hmask = 0;
    uint32_t ring_used = 0;
    int loaded = 0;
};

/* build 139: an engine per Amp (NAM_ENGINES): both Eng structs + A2-Lite weights in DTCM, engine 1 rings in OCRAM */
constexpr int MAXB = 32;               /* frames per internal block (ring headroom) */
struct Eng {
    Model M;
    float *arena;                      /* arena_cap floats: weights (unless in weights1_dtcm), history, then nam_spare */
    float *ring_pool;                  /* moved to just after the model's arena weights by nam_load_at */
    uint32_t n_weights;
    uint32_t arena_cap;
    alignas(8) float A_[MAXB * MAX_C], Z_[MAXB * MAX_C], HS_[MAXB * MAX_C];   /* each its own: a main-loop prewarm of
                                                                    one engine may be interrupted by audio on another */
};
alignas(8) float arena0[ARENA0];
alignas(8) float weights1_dtcm[DTCM_W1];
__attribute__((section(".ocram.nam1"), aligned(8))) float arena1[ARENA];
Eng eng0;                              /* (zero-initialized, so not in .data: E() points them at their arenas) */
Eng eng1;                              /* in DTCM so A_, Z_, HS_, hring, and Layer descriptors run zero-wait-state */
Eng &E(int e)
{
    Eng &g = e == 1 ? eng1 : eng0;
    if (!g.arena) {
        g.arena = e == 1 ? arena1 : arena0;
        g.arena_cap = e == 1 ? (uint32_t)ARENA : (uint32_t)ARENA0;
        g.ring_pool = g.arena + MAX_WEIGHTS;
    }
    return g;
}

uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
float rdf(const uint8_t *p) { uint32_t u = rd32(p); float f; __builtin_memcpy(&f, &u, 4); return f; }
uint32_t pow2_at_least(uint32_t n) { uint32_t p = 1; while (p < n) p <<= 1; return p; }

/* Block version, layer by layer. Same arithmetic per output as the per-sample form (bias + mixin,
 * then taps in order, inputs in order), so results are bit-identical; but within a layer four
 * samples share each tap's weights (kept in registers) and read consecutive history frames. */

inline uint32_t wrapped_c(const Layer &ly, uint32_t pos_c, uint32_t back_c)
{
    /* pos_c < size_c, back_c <= size_c: (pos_c - back_c) mod size_c */
    return pos_c >= back_c ? pos_c - back_c : pos_c + ly.size_c - back_c;
}

inline void taps8_c3(const Layer &ly, uint32_t i0_c,
                     const float * __restrict__ in8, float * __restrict__ z,
                     float * __restrict__ wrap_buf)
{
#if defined(__arm__) && defined(__GNUC__)
    const void *w_ptr = &ly;
    const float *sz_ptr = in8;
    float *wb_ptr = wrap_buf;
    const float *ring_ptr, *b_ptr;
    uint32_t dc_val, k_val, tmp_val;
    __asm__ volatile(
        /* Stage 1: initialize 24 accumulators s0..s23 = cb[o] + mw[o] * in8[u] */
        "ldr       %[b], [%[w], #16]\n\t"
        "ldr       %[tmp], [%[w], #20]\n\t"
        "vldmia.32 %[b], {s0-s2}\n\t"
        "vldmia.32 %[tmp], {s24-s26}\n\t"
        "vldmia.32 %[sz]!, {s27-s31}\n\t"
        "vmov.f32  s3, s0\n\t"
        "vmov.f32  s4, s1\n\t"
        "vmov.f32  s5, s2\n\t"
        "vmov.f32  s6, s0\n\t"
        "vmov.f32  s7, s1\n\t"
        "vmov.f32  s8, s2\n\t"
        "vmov.f32  s9, s0\n\t"
        "vmov.f32  s10, s1\n\t"
        "vmov.f32  s11, s2\n\t"
        "vmov.f32  s12, s0\n\t"
        "vmov.f32  s13, s1\n\t"
        "vmov.f32  s14, s2\n\t"
        "vmov.f32  s15, s0\n\t"
        "vmov.f32  s16, s1\n\t"
        "vmov.f32  s17, s2\n\t"
        "vmov.f32  s18, s0\n\t"
        "vmov.f32  s19, s1\n\t"
        "vmov.f32  s20, s2\n\t"
        "vmov.f32  s21, s0\n\t"
        "vmov.f32  s22, s1\n\t"
        "vmov.f32  s23, s2\n\t"
        "vfma.f32  s0,  s24, s27\n\t"
        "vfma.f32  s1,  s25, s27\n\t"
        "vfma.f32  s2,  s26, s27\n\t"
        "vfma.f32  s3,  s24, s28\n\t"
        "vfma.f32  s4,  s25, s28\n\t"
        "vfma.f32  s5,  s26, s28\n\t"
        "vfma.f32  s6,  s24, s29\n\t"
        "vfma.f32  s7,  s25, s29\n\t"
        "vfma.f32  s8,  s26, s29\n\t"
        "vldmia.32 %[sz], {s27-s29}\n\t"
        "vfma.f32  s9,  s24, s30\n\t"
        "vfma.f32  s10, s25, s30\n\t"
        "vfma.f32  s11, s26, s30\n\t"
        "vfma.f32  s12, s24, s31\n\t"
        "vfma.f32  s13, s25, s31\n\t"
        "vfma.f32  s14, s26, s31\n\t"
        "ldr       %[k], [%[w], #0]\n\t"
        "vfma.f32  s15, s24, s27\n\t"
        "ldr       %[dc], [%[w], #4]\n\t"
        "vfma.f32  s16, s25, s27\n\t"
        "ldr       %[ring], [%[w], #32]\n\t"
        "vfma.f32  s17, s26, s27\n\t"
        "ldr       %[sz], [%[w], #36]\n\t"
        "vfma.f32  s18, s24, s28\n\t"
        "ldr       %[w], [%[w], #12]\n\t"
        "vfma.f32  s19, s25, s28\n\t"
        "vfma.f32  s20, s26, s28\n\t"
        "vfma.f32  s21, s24, s29\n\t"
        "vfma.f32  s22, s25, s29\n\t"
        "vfma.f32  s23, s26, s29\n\t"

        /* Stage 2: tap loop j = 0..k-1 (72 dual-issued FMAs per tap, zero spills) */
        "1:\n\t"
        "add       %[b], %[ring], %[i0], lsl #2\n\t"
        "add       %[tmp], %[i0], #21\n\t"
        "cmp       %[tmp], %[sz]\n\t"
        "bhs       3f\n\t"
        "2:\n\t"
        /* Phase i = 0 */
        "vldr.32   s24, [%[w], #0]\n\t"
        "vldr.32   s25, [%[w], #12]\n\t"
        "vldr.32   s26, [%[w], #24]\n\t"
        "vldr.32   s27, [%[b], #0]\n\t"
        "vldr.32   s28, [%[b], #12]\n\t"

        "vfma.f32  s0,  s24, s27\n\t"
        "vldr.32   s29, [%[b], #24]\n\t"
        "vfma.f32  s1,  s25, s27\n\t"
        "vldr.32   s30, [%[b], #36]\n\t"
        "vfma.f32  s2,  s26, s27\n\t"

        "vfma.f32  s3,  s24, s28\n\t"
        "vldr.32   s31, [%[b], #48]\n\t"
        "vfma.f32  s4,  s25, s28\n\t"
        "vfma.f32  s5,  s26, s28\n\t"

        "vfma.f32  s6,  s24, s29\n\t"
        "vldr.32   s27, [%[b], #60]\n\t"
        "vfma.f32  s7,  s25, s29\n\t"
        "vfma.f32  s8,  s26, s29\n\t"

        "vfma.f32  s9,  s24, s30\n\t"
        "vldr.32   s28, [%[b], #72]\n\t"
        "vfma.f32  s10, s25, s30\n\t"
        "vfma.f32  s11, s26, s30\n\t"

        "vfma.f32  s12, s24, s31\n\t"
        "vldr.32   s29, [%[b], #84]\n\t"
        "vfma.f32  s13, s25, s31\n\t"
        "vfma.f32  s14, s26, s31\n\t"

        "vfma.f32  s15, s24, s27\n\t"
        "vldr.32   s30, [%[b], #4]\n\t"
        "vfma.f32  s16, s25, s27\n\t"
        "vldr.32   s31, [%[b], #16]\n\t"
        "vfma.f32  s17, s26, s27\n\t"

        "vfma.f32  s18, s24, s28\n\t"
        "vldr.32   s27, [%[b], #28]\n\t"
        "vfma.f32  s19, s25, s28\n\t"
        "vfma.f32  s20, s26, s28\n\t"

        "vfma.f32  s21, s24, s29\n\t"
        "vldr.32   s24, [%[w], #4]\n\t"
        "vfma.f32  s22, s25, s29\n\t"
        "vldr.32   s25, [%[w], #16]\n\t"
        "vfma.f32  s23, s26, s29\n\t"
        "vldr.32   s26, [%[w], #28]\n\t"

        /* Phase i = 1 */
        "vfma.f32  s0,  s24, s30\n\t"
        "vldr.32   s28, [%[b], #40]\n\t"
        "vfma.f32  s1,  s25, s30\n\t"
        "vldr.32   s29, [%[b], #52]\n\t"
        "vfma.f32  s2,  s26, s30\n\t"

        "vfma.f32  s3,  s24, s31\n\t"
        "vldr.32   s30, [%[b], #64]\n\t"
        "vfma.f32  s4,  s25, s31\n\t"
        "vfma.f32  s5,  s26, s31\n\t"

        "vfma.f32  s6,  s24, s27\n\t"
        "vldr.32   s31, [%[b], #76]\n\t"
        "vfma.f32  s7,  s25, s27\n\t"
        "vfma.f32  s8,  s26, s27\n\t"

        "vfma.f32  s9,  s24, s28\n\t"
        "vldr.32   s27, [%[b], #88]\n\t"
        "vfma.f32  s10, s25, s28\n\t"
        "vfma.f32  s11, s26, s28\n\t"

        "vfma.f32  s12, s24, s29\n\t"
        "vldr.32   s28, [%[b], #8]\n\t"
        "vfma.f32  s13, s25, s29\n\t"
        "vfma.f32  s14, s26, s29\n\t"

        "vfma.f32  s15, s24, s30\n\t"
        "vldr.32   s29, [%[b], #20]\n\t"
        "vfma.f32  s16, s25, s30\n\t"
        "vfma.f32  s17, s26, s30\n\t"

        "vfma.f32  s18, s24, s31\n\t"
        "vldr.32   s30, [%[b], #32]\n\t"
        "vfma.f32  s19, s25, s31\n\t"
        "vfma.f32  s20, s26, s31\n\t"

        "vfma.f32  s21, s24, s27\n\t"
        "vldr.32   s24, [%[w], #8]\n\t"
        "vfma.f32  s22, s25, s27\n\t"
        "vldr.32   s25, [%[w], #20]\n\t"
        "vfma.f32  s23, s26, s27\n\t"
        "vldr.32   s26, [%[w], #32]\n\t"

        /* Phase i = 2 */
        "vfma.f32  s0,  s24, s28\n\t"
        "vldr.32   s31, [%[b], #44]\n\t"
        "vfma.f32  s1,  s25, s28\n\t"
        "vldr.32   s27, [%[b], #56]\n\t"
        "vfma.f32  s2,  s26, s28\n\t"

        "vfma.f32  s3,  s24, s29\n\t"
        "vldr.32   s28, [%[b], #68]\n\t"
        "vfma.f32  s4,  s25, s29\n\t"
        "vfma.f32  s5,  s26, s29\n\t"

        "vfma.f32  s6,  s24, s30\n\t"
        "vldr.32   s29, [%[b], #80]\n\t"
        "vfma.f32  s7,  s25, s30\n\t"
        "vfma.f32  s8,  s26, s30\n\t"

        "vfma.f32  s9,  s24, s31\n\t"
        "vldr.32   s30, [%[b], #92]\n\t"
        "vfma.f32  s10, s25, s31\n\t"
        "vfma.f32  s11, s26, s31\n\t"

        "vfma.f32  s12, s24, s27\n\t"
        "add       %[i0], %[i0], %[dc]\n\t"
        "vfma.f32  s13, s25, s27\n\t"
        "vfma.f32  s14, s26, s27\n\t"
        "cmp       %[i0], %[sz]\n\t"
        "it        hs\n\t"
        "subhs     %[i0], %[i0], %[sz]\n\t"

        "vfma.f32  s15, s24, s28\n\t"
        "add       %[w], %[w], #36\n\t"
        "vfma.f32  s16, s25, s28\n\t"
        "vfma.f32  s17, s26, s28\n\t"

        "vfma.f32  s18, s24, s29\n\t"
        "vfma.f32  s19, s25, s29\n\t"
        "vfma.f32  s20, s26, s29\n\t"

        "vfma.f32  s21, s24, s30\n\t"
        "vfma.f32  s22, s25, s30\n\t"
        "vfma.f32  s23, s26, s30\n\t"
        "subs      %[k], %[k], #1\n\t"
        "bne       1b\n\t"
        "b         6f\n\t"

        /* Out-of-line wrap linearizer (< 4% of taps): burst-copies 24 wrapped floats into wrap_buf */
        "3:\n\t"
        "sub       %[tmp], %[sz], %[i0]\n\t"
        "4:\n\t"
        "vldmia.32 %[b]!, {s24-s26}\n\t"
        "vstmia.32 %[wb]!, {s24-s26}\n\t"
        "subs      %[tmp], %[tmp], #3\n\t"
        "bne       4b\n\t"
        "sub       %[tmp], %[sz], %[i0]\n\t"
        "rsb       %[tmp], %[tmp], #24\n\t"
        "mov       %[b], %[ring]\n\t"
        "5:\n\t"
        "vldmia.32 %[b]!, {s24-s26}\n\t"
        "vstmia.32 %[wb]!, {s24-s26}\n\t"
        "subs      %[tmp], %[tmp], #3\n\t"
        "bne       5b\n\t"
        "sub       %[wb], %[wb], #96\n\t"
        "mov       %[b], %[wb]\n\t"
        "b         2b\n\t"

        /* Stage 3: burst-store all 24 outputs to Z */
        "6:\n\t"
        "vstmia.32 %[z], {s0-s23}\n\t"
        : [w] "+r"(w_ptr), [sz] "+r"(sz_ptr), [i0] "+r"(i0_c), [wb] "+r"(wb_ptr),
          [ring] "=&r"(ring_ptr), [dc] "=&r"(dc_val), [k] "=&r"(k_val),
          [b] "=&r"(b_ptr), [tmp] "=&r"(tmp_val)
        : [z] "r"(z)
        : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7",
          "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15",
          "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23",
          "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31",
          "cc", "memory");
#else
    (void)wrap_buf;
    const float * __restrict__ cb = ly.conv_b;
    const float * __restrict__ mw = ly.mix_w;
    float acc[8][3];
    for (int u = 0; u < 8; u++) {
        const float x = in8[u];
        for (int o = 0; o < 3; o++) acc[u][o] = cb[o] + mw[o] * x;
    }
    const float * __restrict__ w = ly.conv_w;
    const float * __restrict__ ring = ly.ring;
    const uint32_t size_c = ly.size_c;
    const uint32_t d_c = ly.d_c;
    const int k = ly.k;
    for (int j = 0; j < k; j++, w += 9) {
        float wl[9];
        for (int q = 0; q < 9; q++) wl[q] = w[q];
        if (__builtin_expect(i0_c + 21u < size_c, 1)) {
            const float * __restrict__ b = ring + i0_c;
            for (int u = 0; u < 8; u++)
                for (int o = 0; o < 3; o++) {
                    float a = acc[u][o];
                    for (int i = 0; i < 3; i++) a += wl[o * 3 + i] * b[u * 3 + i];
                    acc[u][o] = a;
                }
        } else {
            uint32_t p = i0_c;
            for (int u = 0; u < 8; u++) {
                const float * __restrict__ hu = ring + p;
                for (int o = 0; o < 3; o++) {
                    float a = acc[u][o];
                    for (int i = 0; i < 3; i++) a += wl[o * 3 + i] * hu[i];
                    acc[u][o] = a;
                }
                p += 3u;
                if (p >= size_c) p -= size_c;
            }
        }
        i0_c += d_c;
        if (i0_c >= size_c) i0_c -= size_c;
    }
    for (int u = 0; u < 8; u++)
        for (int o = 0; o < 3; o++) z[u * 3 + o] = acc[u][o];
#endif
}

#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noipa]]
#endif
void taps1(const Layer &ly, int C, uint32_t p_c, float x, float * __restrict__ z)
{
    const float * __restrict__ cb = ly.conv_b;
    const float * __restrict__ mw = ly.mix_w;
    for (int o = 0; o < C; o++) z[o] = cb[o] + mw[o] * x;
    const float * __restrict__ w = ly.conv_w;
    const float * __restrict__ ring = ly.ring;
    const uint32_t size_c = ly.size_c;
    const uint32_t d_c = ly.d_c;
    const int k = ly.k;
    const int cc = C * C;
    uint32_t i_c = wrapped_c(ly, p_c, (uint32_t)(k - 1) * d_c);
    for (int j = 0; j < k; j++, w += cc) {
        const float * __restrict__ h = ring + i_c;
        for (int o = 0; o < C; o++) {
            float a = z[o];
            const float * __restrict__ wo = w + o * C;
            for (int i = 0; i < C; i++) a += wo[i] * h[i];
            z[o] = a;
        }
        i_c += d_c;
        if (i_c >= size_c) i_c -= size_c;
    }
}

template <int C>
void run_block(Eng &e, const float *in, float *out, int n)
{
    Model &m = e.M;
    const uint32_t t = m.t;
    float * __restrict__ A = e.A_;
    float * __restrict__ Z = e.Z_;
    float * __restrict__ HS = e.HS_;
    float rw[C];
    for (int c = 0; c < C; c++) rw[c] = m.rech_w[c];
    for (int s = 0; s < n; s++) {
        const float x = in[s];
        for (int c = 0; c < C; c++) { A[s * C + c] = rw[c] * x; HS[s * C + c] = 0.0f; }
    }
    const uint32_t nc = (uint32_t)(n * C);
    for (int l = 0; l < m.L; l++) {
        Layer &ly = m.layers[l];
        const uint32_t size_c = ly.size_c;
        const uint32_t wp_c = ly.wp_c;
        {
            uint32_t left = nc;
            const uint32_t tail = size_c - wp_c;
            uint32_t chunk = left < tail ? left : tail;
            const float * __restrict__ src = A;
            float * __restrict__ dst = ly.ring + wp_c;
            while (left > 0) {
                for (uint32_t i = 0; i < chunk; i += (uint32_t)C)
                    for (int c = 0; c < C; c++) dst[i + c] = src[i + c];
                left -= chunk;
                src += chunk;
                dst = ly.ring;
                chunk = left;
            }
        }
        uint32_t p_c = wp_c;
        int s = 0;
        if constexpr (C == 3) {
            alignas(8) float wrap_buf[24];
            const uint32_t back_c = (uint32_t)(ly.k - 1) * ly.d_c;
            for (; s + 8 <= n; s += 8) {
                taps8_c3(ly, wrapped_c(ly, p_c, back_c), in + s, Z + s * 3, wrap_buf);
                p_c += 24u;
                if (p_c >= size_c) p_c -= size_c;
            }
        }
        for (; s < n; s++) {
            taps1(ly, C, p_c, in[s], Z + s * C);
            p_c += (uint32_t)C;
            if (p_c >= size_c) p_c -= size_c;
        }
        ly.wp_c = p_c;
        const float slope = ly.slope;
        if constexpr (C == 3) {
            struct Tail3 {
                __attribute__((noinline, cold))
                static void run(int s2, int n, float slope,
                                const float * __restrict__ w, const float * __restrict__ b,
                                const float * __restrict__ z, float * __restrict__ hs, float * __restrict__ a)
                {
                    for (; s2 < n; s2++) {
                        float act[3];
                        for (int c = 0; c < 3; c++) {
                            float v = z[s2 * 3 + c];
                            v = v > 0.0f ? v : slope * v;
                            act[c] = v;
                            hs[s2 * 3 + c] += v;
                        }
                        for (int o = 0; o < 3; o++) {
                            float acc = a[s2 * 3 + o] + b[o];
                            for (int i = 0; i < 3; i++) acc += w[o * 3 + i] * act[i];
                            a[s2 * 3 + o] = acc;
                        }
                    }
                }
            };
            uint32_t slope_bits;
            __builtin_memcpy(&slope_bits, &slope, 4);
            int s2 = 0;
            int pairs = n >> 1;
            if (__builtin_expect(slope_bits <= 0x3f800000u && pairs > 0, 1)) {
                s2 = pairs << 1;
#if defined(__arm__) && defined(__GNUC__)
                const float *zp = Z;
                float *hsp = HS;
                float *ap = A;
                const float *lw = ly.l1_w;
                const float *lb = ly.l1_b;
                int cnt = pairs;
                __asm__ volatile(
                    "vmov      s0, %[sb]\n\t"
                    "vldmia.32 %[lw], {s1-s9}\n\t"
                    "vldmia.32 %[lb], {s10-s12}\n\t"
                    "1:\n\t"
                    "vldmia.32 %[zp]!, {s13-s18}\n\t"
                    "vmul.f32  s19, s13, s0\n\t"
                    "vmul.f32  s20, s14, s0\n\t"
                    "vmul.f32  s21, s15, s0\n\t"
                    "vmul.f32  s22, s16, s0\n\t"
                    "vmul.f32  s23, s17, s0\n\t"
                    "vmul.f32  s24, s18, s0\n\t"
                    "vldmia.32 %[hsp], {s25-s30}\n\t"
                    "vmaxnm.f32 s13, s13, s19\n\t"
                    "vmaxnm.f32 s14, s14, s20\n\t"
                    "vmaxnm.f32 s15, s15, s21\n\t"
                    "vmaxnm.f32 s16, s16, s22\n\t"
                    "vmaxnm.f32 s17, s17, s23\n\t"
                    "vmaxnm.f32 s18, s18, s24\n\t"
                    "vadd.f32  s25, s25, s13\n\t"
                    "vadd.f32  s26, s26, s14\n\t"
                    "vadd.f32  s27, s27, s15\n\t"
                    "vadd.f32  s28, s28, s16\n\t"
                    "vadd.f32  s29, s29, s17\n\t"
                    "vadd.f32  s30, s30, s18\n\t"
                    "vstmia.32 %[hsp]!, {s25-s30}\n\t"
                    "vldmia.32 %[ap], {s19-s24}\n\t"
                    "vadd.f32  s19, s10, s19\n\t"
                    "vadd.f32  s20, s11, s20\n\t"
                    "vadd.f32  s21, s12, s21\n\t"
                    "vadd.f32  s22, s10, s22\n\t"
                    "vadd.f32  s23, s11, s23\n\t"
                    "vadd.f32  s24, s12, s24\n\t"
                    "vfma.f32  s19, s1, s13\n\t"
                    "vfma.f32  s22, s1, s16\n\t"
                    "vfma.f32  s20, s4, s13\n\t"
                    "vfma.f32  s23, s4, s16\n\t"
                    "vfma.f32  s21, s7, s13\n\t"
                    "vfma.f32  s24, s7, s16\n\t"
                    "vfma.f32  s19, s2, s14\n\t"
                    "vfma.f32  s22, s2, s17\n\t"
                    "vfma.f32  s20, s5, s14\n\t"
                    "vfma.f32  s23, s5, s17\n\t"
                    "vfma.f32  s21, s8, s14\n\t"
                    "vfma.f32  s24, s8, s17\n\t"
                    "vfma.f32  s19, s3, s15\n\t"
                    "vfma.f32  s22, s3, s18\n\t"
                    "vfma.f32  s20, s6, s15\n\t"
                    "vfma.f32  s23, s6, s18\n\t"
                    "vfma.f32  s21, s9, s15\n\t"
                    "vfma.f32  s24, s9, s18\n\t"
                    "vstmia.32 %[ap]!, {s19-s24}\n\t"
                    "subs      %[cnt], %[cnt], #1\n\t"
                    "bne       1b\n\t"
                    : [zp] "+r"(zp), [hsp] "+r"(hsp), [ap] "+r"(ap), [cnt] "+r"(cnt)
                    : [lw] "r"(lw), [lb] "r"(lb), [sb] "r"(slope_bits)
                    : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7",
                      "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15",
                      "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23",
                      "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31",
                      "cc", "memory");
#else
                const float w00 = ly.l1_w[0], w01 = ly.l1_w[1], w02 = ly.l1_w[2];
                const float w10 = ly.l1_w[3], w11 = ly.l1_w[4], w12 = ly.l1_w[5];
                const float w20 = ly.l1_w[6], w21 = ly.l1_w[7], w22 = ly.l1_w[8];
                const float b0 = ly.l1_b[0], b1 = ly.l1_b[1], b2 = ly.l1_b[2];
                const float * __restrict__ zp = Z;
                float * __restrict__ hsp = HS;
                float * __restrict__ ap = A;
                for (; pairs > 0; pairs--, zp += 6, hsp += 6, ap += 6) {
                    const float z00 = zp[0], z01 = zp[1], z02 = zp[2];
                    const float z10 = zp[3], z11 = zp[4], z12 = zp[5];
                    const float a00 = __builtin_fmaxf(z00, slope * z00);
                    const float a01 = __builtin_fmaxf(z01, slope * z01);
                    const float a02 = __builtin_fmaxf(z02, slope * z02);
                    const float a10 = __builtin_fmaxf(z10, slope * z10);
                    const float a11 = __builtin_fmaxf(z11, slope * z11);
                    const float a12 = __builtin_fmaxf(z12, slope * z12);

                    hsp[0] += a00; hsp[1] += a01; hsp[2] += a02;
                    hsp[3] += a10; hsp[4] += a11; hsp[5] += a12;

                    float y00 = ap[0] + b0, y10 = ap[3] + b0;
                    float y01 = ap[1] + b1, y11 = ap[4] + b1;
                    float y02 = ap[2] + b2, y12 = ap[5] + b2;
                    y00 += w00 * a00; y10 += w00 * a10;
                    y01 += w10 * a00; y11 += w10 * a10;
                    y02 += w20 * a00; y12 += w20 * a10;
                    y00 += w01 * a01; y10 += w01 * a11;
                    y01 += w11 * a01; y11 += w11 * a11;
                    y02 += w21 * a01; y12 += w21 * a11;
                    y00 += w02 * a02; y10 += w02 * a12;
                    y01 += w12 * a02; y11 += w12 * a12;
                    y02 += w22 * a02; y12 += w22 * a12;
                    ap[0] = y00; ap[1] = y01; ap[2] = y02;
                    ap[3] = y10; ap[4] = y11; ap[5] = y12;
                }
#endif
            }
            if (__builtin_expect(s2 < n, 0))
                Tail3::run(s2, n, slope, ly.l1_w, ly.l1_b, Z, HS, A);
        } else {
            float l1w[C * C], l1b[C];
            for (int q = 0; q < C * C; q++) l1w[q] = ly.l1_w[q];
            for (int c = 0; c < C; c++) l1b[c] = ly.l1_b[c];
            for (int s2 = 0; s2 < n; s2++) {
                float act[C];
                for (int c = 0; c < C; c++) {
                    float v = Z[s2 * C + c];
                    v = v > 0.0f ? v : slope * v;
                    act[c] = v;
                    HS[s2 * C + c] += v;
                }
                for (int o = 0; o < C; o++) {
                    float acc = A[s2 * C + o] + l1b[o];
                    for (int i = 0; i < C; i++) acc += l1w[o * C + i] * act[i];
                    A[s2 * C + o] = acc;
                }
            }
        }
    }
    if constexpr (C == 3) {
        static_assert((MAX_HEAD_K - 1 + MAXB) * 3 <= MAX_HEAD_K * MAX_C);
        const int hk = m.head_k;
        const int hist = hk - 1;
        const float hb = m.head_b;
        const float hscale = m.head_scale;
        const float * const hw_base = m.head_w;
        float * const hbuf = m.hring;
        {
            float *dst = hbuf + hist * 3;
            const float *src = HS;
            int cnt = n * 3;
            do { *dst++ = *src++; } while (--cnt);
        }
        int s = 0;
        for (; s + 4 <= n; s += 4) {
            float y0 = hb, y1 = hb, y2 = hb, y3 = hb;
            const float *hw = hw_base;
            const float *h = hbuf + s * 3;
            int j = hk;
            do {
#if defined(__arm__) && defined(__GNUC__)
                __asm__("" : "+r"(h));
#endif
                const float w0 = hw[0], w1 = hw[1], w2 = hw[2];
                y0 += w0 * h[0];
                y1 += w0 * h[3];
                y2 += w0 * h[6];
                y3 += w0 * h[9];
                y0 += w1 * h[1];
                y1 += w1 * h[4];
                y2 += w1 * h[7];
                y3 += w1 * h[10];
                y0 += w2 * h[2];
                y1 += w2 * h[5];
                y2 += w2 * h[8];
                y3 += w2 * h[11];
                hw += 3;
                h += 3;
            } while (--j);
            out[s]     = hscale * y0;
            out[s + 1] = hscale * y1;
            out[s + 2] = hscale * y2;
            out[s + 3] = hscale * y3;
        }
        for (; s < n; s++) {
            float y = hb;
            const float *hw = hw_base;
            const float *h = hbuf + s * 3;
            int j = hk;
            do {
                y += hw[0] * h[0];
                y += hw[1] * h[1];
                y += hw[2] * h[2];
                hw += 3;
                h += 3;
            } while (--j);
            out[s] = hscale * y;
        }
        if (hist > 0) {
            float *dst = hbuf;
            const float *src = hbuf + n * 3;
            int cnt = hist * 3;
            do { *dst++ = *src++; } while (--cnt);
        }
    } else {
        for (int s = 0; s < n; s++) {
            const uint32_t ts = t + (uint32_t)s;
            float *hcur = m.hring + (ts & m.hmask) * C;
            for (int c = 0; c < C; c++) hcur[c] = HS[s * C + c];
            float y = m.head_b;
            const float *hw = m.head_w;
            for (int j = 0; j < m.head_k; j++, hw += C) {
                const float *h = m.hring + ((ts - (uint32_t)(m.head_k - 1 - j)) & m.hmask) * C;
                for (int i = 0; i < C; i++) y += hw[i] * h[i];
            }
            out[s] = m.head_scale * y;
        }
    }
    m.t = t + (uint32_t)n;
}

#if defined(__GNUC__) && !defined(__clang__)
[[gnu::noinline, gnu::optimize("Os")]]
#endif
void run_cold(Eng &e, int C, const float *in, float *out, int n)
{
    Model &m = e.M;
    while (n > 0) {
        const int b = n > MAXB ? MAXB : n;
        const uint32_t t = m.t;
        float * __restrict__ A = e.A_;
        float * __restrict__ Z = e.Z_;
        float * __restrict__ HS = e.HS_;
        for (int s = 0; s < b; s++) {
            const float x = in[s];
            for (int c = 0; c < C; c++) { A[s * C + c] = m.rech_w[c] * x; HS[s * C + c] = 0.0f; }
        }
        const uint32_t nc = (uint32_t)(b * C);
        for (int l = 0; l < m.L; l++) {
            Layer &ly = m.layers[l];
            const uint32_t size_c = ly.size_c;
            uint32_t wp_c = ly.wp_c;
            uint32_t left = nc, tail = size_c - wp_c, chunk = left < tail ? left : tail;
            const float *src = A;
            float *dst = ly.ring + wp_c;
            while (left > 0) {
                for (uint32_t i = 0; i < chunk; i++) dst[i] = src[i];
                left -= chunk; src += chunk; dst = ly.ring; chunk = left;
            }
            uint32_t p_c = wp_c;
            for (int s = 0; s < b; s++) {
                taps1(ly, C, p_c, in[s], Z + s * C);
                p_c += (uint32_t)C;
                if (p_c >= size_c) p_c -= size_c;
            }
            ly.wp_c = p_c;
            const float slope = ly.slope;
            for (int s2 = 0; s2 < b; s2++) {
                float act[MAX_C];
                for (int c = 0; c < C; c++) {
                    float v = Z[s2 * C + c];
                    v = v > 0.0f ? v : slope * v;
                    act[c] = v;
                    HS[s2 * C + c] += v;
                }
                for (int o = 0; o < C; o++) {
                    float acc = A[s2 * C + o] + ly.l1_b[o];
                    for (int i = 0; i < C; i++) acc += ly.l1_w[o * C + i] * act[i];
                    A[s2 * C + o] = acc;
                }
            }
        }
        for (int s = 0; s < b; s++) {
            const uint32_t ts = t + (uint32_t)s;
            float *hcur = m.hring + (ts & m.hmask) * C;
            for (int c = 0; c < C; c++) hcur[c] = HS[s * C + c];
            float y = m.head_b;
            const float *hw = m.head_w;
            for (int j = 0; j < m.head_k; j++, hw += C) {
                const float *h = m.hring + ((ts - (uint32_t)(m.head_k - 1 - j)) & m.hmask) * C;
                for (int i = 0; i < C; i++) y += hw[i] * h[i];
            }
            out[s] = m.head_scale * y;
        }
        m.t = t + (uint32_t)b;
        in += b; out += b; n -= b;
    }
}

void run_c3(Eng &e, const float *in, float *out, int n)
{
    while (n > 0) {
        int b = n > MAXB ? MAXB : n;
        run_block<3>(e, in, out, b);
        in += b; out += b; n -= b;
    }
}

} // namespace

extern "C" int nam_validate(const void *blob, size_t len)
{
    const uint8_t *p = (const uint8_t *)blob;
    if (len < 60 || p[0] != 'O' || p[1] != 'S' || p[2] != 'N' || p[3] != 'M' || rd32(p + 4) != 1) return -1;
    uint32_t C = rd32(p + 8), L = rd32(p + 12), hk = rd32(p + 16);
    if (C < 1 || C > MAX_C || L < 1 || L > MAX_LAYERS || hk < 1 || hk > MAX_HEAD_K) return -2;
    if (len < 60 + (size_t)L * 12) return -4;
    uint32_t nw = C, pool = 0;
    for (uint32_t l = 0; l < L; l++) {
        uint32_t k = rd32(p + 60 + l * 12), d = rd32(p + 64 + l * 12);
        if (k < 1 || k > 64 || d < 1 || d > 4096) return -3;
        nw += k * C * C + C + C + C * C + C;
        pool += ((k - 1) * d + MAXB) * C;
    }
    nw += hk * C + 1;
    if (nw > (uint32_t)MAX_WEIGHTS || 60 + (size_t)L * 12 + nw * 4 != len) return -4;
    if (((nw + 1u) & ~1u) + pool > (uint32_t)ARENA) return -5;
    return 0;
}

extern "C" int nam_load_at(int en, const void *blob, size_t len)
{
    int e = nam_validate(blob, len);                             /* (everything below may rely on its checks) */
    if (e) return e;
    Eng &g = E(en);
    Model &M = g.M;
    const uint8_t *p = (const uint8_t *)blob;
    int C = (int)rd32(p + 8), L = (int)rd32(p + 12), hk = (int)rd32(p + 16);
    size_t off = 60 + (size_t)L * 12;
    uint32_t nw = (uint32_t)(len - off) / 4;                     /* (the rest is exactly the weights) */
    const bool use_dtcm_w1 = (en == 1 && nw <= (uint32_t)DTCM_W1);
    const uint32_t arena_nw = use_dtcm_w1 ? 0u : ((nw + 1u) & ~1u);
    uint32_t need_pool = 0;
    for (int l = 0; l < L; l++)
        need_pool += ((rd32(p + 60 + (size_t)l * 12) - 1u) * rd32(p + 64 + (size_t)l * 12) + (uint32_t)MAXB) * (uint32_t)C;
    if (arena_nw + need_pool > g.arena_cap) return -5;
    M.loaded = 0;
    M.C = C; M.L = L; M.head_k = hk;
    M.head_scale = rdf(p + 20); M.sample_rate = rdf(p + 24);
    for (int i = 0; i < 31; i++) M.name[i] = (char)p[28 + i];
    M.name[31] = 0;
    float *const weights = use_dtcm_w1 ? weights1_dtcm : g.arena;
    for (uint32_t i = 0; i < nw; i++) weights[i] = rdf(p + off + 4 * i);
    g.n_weights = arena_nw;                                      /* (8-byte aligned history) */
    g.ring_pool = g.arena + g.n_weights;
    const float *w = weights;
    M.rech_w = w; w += C;
    uint32_t pool = 0;
    for (int l = 0; l < L; l++) {
        Layer &ly = M.layers[l];
        ly.k = (int)rd32(p + 60 + l * 12);
        uint32_t d = rd32(p + 64 + l * 12);
        ly.d_c = d * (uint32_t)C;
        ly.slope = rdf(p + 68 + l * 12);
        ly.conv_w = w; w += ly.k * C * C;
        ly.conv_b = w; w += C;
        ly.mix_w = w; w += C;
        ly.l1_w = w; w += C * C;
        ly.l1_b = w; w += C;
        uint32_t frames = (uint32_t)(ly.k - 1) * d + MAXB;
        ly.ring = g.ring_pool + pool;
        ly.size_c = frames * (uint32_t)C;
        ly.wp_c = 0;
        pool += ly.size_c;
    }
    M.head_w = w; w += hk * C;
    M.head_b = *w;
    M.hmask = pow2_at_least((uint32_t)hk) - 1;
    M.ring_used = pool;
    M.loaded = 1;
    nam_reset_at(en);
    return 0;
}

extern "C" void nam_clear_at(int en)
{
    Eng &g = E(en);
    Model &M = g.M;
    if (!M.loaded) return;
    for (uint32_t i = 0; i < M.ring_used; i++) g.ring_pool[i] = 0.0f;
    for (int i = 0; i < MAX_HEAD_K * MAX_C; i++) M.hring[i] = 0.0f;
    for (int l = 0; l < M.L; l++) M.layers[l].wp_c = 0;
    M.t = 0;
}

extern "C" uint32_t nam_rf_at(int en)
{
    const Model &M = E(en).M;
    if (!M.loaded) return 0;
    uint32_t n = 1;
    for (int l = 0; l < M.L; l++) n += (uint32_t)(M.layers[l].k - 1) * (M.layers[l].d_c / (uint32_t)M.C);
    return n + (uint32_t)(M.head_k - 1);
}

extern "C" float *nam_spare_at(int en, uint32_t *n)
{
    Eng &g = E(en);
    uint32_t used = g.M.loaded ? ((g.n_weights + g.M.ring_used + 1u) & ~1u) : 0;
    *n = used <= g.arena_cap ? g.arena_cap - used : 0;
    return g.arena + used;
}

extern "C" void nam_reset_at(int en)
{
    if (!E(en).M.loaded) return;
    nam_clear_at(en);
    /* prewarm: 1 + receptive field samples of silence, as NeuralAmpModelerCore does */
    uint32_t left = nam_rf_at(en);
    float zeros[64] = {}, sink[64];                              /* (build 139: on the stack: two engines) */
    while (left) {
        int n = left > 64 ? 64 : (int)left;
        nam_process_at(en, zeros, sink, n);
        left -= (uint32_t)n;
    }
}

extern "C" void nam_process_at(int en, const float *in, float *out, int n)
{
    Eng &g = E(en);
    if (!g.M.loaded) { for (int i = 0; i < n; i++) out[i] = in[i]; return; }
    switch (g.M.C) {
    case 3: run_c3(g, in, out, n); break;
    case 2: case 4: case 8: run_cold(g, g.M.C, in, out, n); break;
    default: for (int i = 0; i < n; i++) out[i] = 0.0f; break;
    }
}

extern "C" int nam_loaded_at(int en) { return E(en).M.loaded; }
extern "C" void nam_unload_at(int en) { E(en).M.loaded = 0; }

/* engine 0: the first Amp (the API before build 139) */
extern "C" int nam_load(const void *blob, size_t len) { return nam_load_at(0, blob, len); }
extern "C" void nam_clear(void) { nam_clear_at(0); }
extern "C" uint32_t nam_rf(void) { return nam_rf_at(0); }
extern "C" float *nam_spare(uint32_t *n) { return nam_spare_at(0, n); }
extern "C" void nam_reset(void) { nam_reset_at(0); }
extern "C" void nam_process(const float *in, float *out, int n) { nam_process_at(0, in, out, n); }
extern "C" const char *nam_name(void) { return eng0.M.name; }
extern "C" int nam_loaded(void) { return eng0.M.loaded; }
extern "C" void nam_unload(void) { eng0.M.loaded = 0; }
extern "C" int nam_channels(void) { return eng0.M.C; }
extern "C" int nam_layers(void) { return eng0.M.L; }
extern "C" uint32_t nam_ring_floats(void) { return eng0.M.ring_used; }
