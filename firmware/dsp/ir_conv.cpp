/* Uniformly partitioned overlap-save convolution (see ir_conv.h).
 *
 * Every 32 samples: FFT the last 64 input samples (previous block + this block) into the frequency-domain
 * delay line X, accumulate Y = sum_k H_k * X_(now-k) over the P partitions of the IR, inverse FFT, and
 * output the last 32 samples. H_k is the FFT of IR samples [32k, 32k+32) padded with 32 zeros, scaled
 * by 1/64 so the inverse needs no scaling. Real signals: only bins 0..32 are kept. */
#include "ir_conv.h"

namespace {

constexpr int N = 2 * IR_BLOCK;          /* FFT size */
constexpr int BINS = N / 2 + 1;          /* 0..32 */
constexpr int PMAX = IR_MAX / IR_BLOCK;  /* 128 partitions; a power of two (ring index masking) */
static_assert((PMAX & (PMAX - 1)) == 0, "PMAX must be a power of two");

const float tw_re[32] = {1.0f, 0.995184727f, 0.98078528f, 0.956940336f, 0.923879533f, 0.881921264f,
    0.831469612f, 0.773010453f, 0.707106781f, 0.634393284f, 0.555570233f, 0.471396737f, 0.382683432f,
    0.290284677f, 0.195090322f, 0.0980171403f, 0.0f, -0.0980171403f, -0.195090322f, -0.290284677f,
    -0.382683432f, -0.471396737f, -0.555570233f, -0.634393284f, -0.707106781f, -0.773010453f,
    -0.831469612f, -0.881921264f, -0.923879533f, -0.956940336f, -0.98078528f, -0.995184727f};
const float tw_im[32] = {0.0f, -0.0980171403f, -0.195090322f, -0.290284677f, -0.382683432f, -0.471396737f,
    -0.555570233f, -0.634393284f, -0.707106781f, -0.773010453f, -0.831469612f, -0.881921264f,
    -0.923879533f, -0.956940336f, -0.98078528f, -0.995184727f, -1.0f, -0.995184727f, -0.98078528f,
    -0.956940336f, -0.923879533f, -0.881921264f, -0.831469612f, -0.773010453f, -0.707106781f,
    -0.634393284f, -0.555570233f, -0.471396737f, -0.382683432f, -0.290284677f, -0.195090322f,
    -0.0980171403f};

/* Bin-major ([bin][partition]) so the inner loop over partitions reads contiguous memory and keeps
 * its two sums in registers. */
float Hr[BINS][PMAX], Hi[BINS][PMAX];    /* IR partitions' spectra (x 1/64) */
float Xr[BINS][PMAX], Xi[BINS][PMAX];    /* input spectra, ring over the partition index */
float frame[N];                          /* previous block | current block */
int parts, head, fill, loaded;           /* fill: ring entries written since the last reset */
uint32_t length, skip;                   /* skip: leading silence dropped at load */

inline unsigned rev6(unsigned i)
{
    return ((i & 1) << 5) | ((i & 2) << 3) | ((i & 4) << 1) | ((i & 8) >> 1) | ((i & 16) >> 3) | ((i & 32) >> 5);
}

/* in-place radix-2 DIT FFT, 64 points */
void fft64(float *re, float *im)
{
    for (unsigned i = 0; i < (unsigned)N; i++) {
        unsigned j = rev6(i);
        if (j > i) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int size = 2; size <= N; size *= 2) {
        int half = size / 2, step = N / size;
        for (int start = 0; start < N; start += size)
            for (int k = 0; k < half; k++) {
                float wr = tw_re[k * step], wi = tw_im[k * step];
                int a = start + k, b = a + half;
                float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr; im[b] = im[a] - ti;
                re[a] += tr; im[a] += ti;
            }
    }
}

uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
float rdf(const uint8_t *p) { uint32_t v = rd32(p); float f; __builtin_memcpy(&f, &v, 4); return f; }

}  // namespace

extern "C" int ir_validate(const void *blob, size_t len)
{
    const uint8_t *p = (const uint8_t *)blob;
    if (!p || len < 20 || p[0] != 'O' || p[1] != 'S' || p[2] != 'I' || p[3] != 'R' || rd32(p + 4) != 1) return -1;
    uint32_t n = rd32(p + 8);
    if (n < 1 || n > IR_MAX || len != 16 + (size_t)n * 4) return -2;
    float sr = rdf(p + 12);
    if (!(sr > 47999.0f && sr < 48001.0f)) return -3;
    for (uint32_t i = 0; i < n; i++) {
        float v = rdf(p + 16 + 4 * i);
        if (!(v > -64.0f && v < 64.0f)) return -4;           /* NaN, inf or absurd */
    }
    return 0;
}

extern "C" int ir_load(const void *blob, size_t len)
{
    int e = ir_validate(blob, len);
    if (e) return e;
    const uint8_t *p = (const uint8_t *)blob;
    loaded = 0;
    length = rd32(p + 8);
    /* Silence before the impulse (mic distance left in, padding) only delays the sound: start 2 samples before the
     * first one within 40 dB of the peak (v38; tools/ir2os.py trims new files the same way) */
    float peak = 0.0f;
    for (uint32_t i = 0; i < length; i++) { float v = rdf(p + 16 + 4 * i); v = v < 0 ? -v : v; if (v > peak) peak = v; }
    uint32_t on = 0;
    while (on < length && (rdf(p + 16 + 4 * on) < 0 ? -rdf(p + 16 + 4 * on) : rdf(p + 16 + 4 * on)) < peak * 0.01f) on++;
    skip = on > 2 ? on - 2 : 0;
    length -= skip;
    p += 4 * skip;                                       /* (sample s is now at p + 16 + 4 s) */
    parts = (int)((length + IR_BLOCK - 1) / IR_BLOCK);
    float re[N], im[N];
    for (int k = 0; k < parts; k++) {
        for (int i = 0; i < N; i++) {
            uint32_t s = (uint32_t)(k * IR_BLOCK + i);
            re[i] = (i < IR_BLOCK && s < length) ? rdf(p + 16 + 4 * s) * (1.0f / N) : 0.0f;
            im[i] = 0.0f;
        }
        fft64(re, im);
        for (int j = 0; j < BINS; j++) { Hr[j][k] = re[j]; Hi[j][k] = im[j]; }
    }
    ir_reset();
    loaded = 1;
    return 0;
}

/* Cheap enough for the audio interrupt: the ring is not cleared, only entries written since are used. */
extern "C" void ir_reset(void)
{
    for (int i = 0; i < N; i++) frame[i] = 0.0f;
    head = 0;
    fill = 0;
}

extern "C" void ir_unload(void) { loaded = 0; }
extern "C" int ir_loaded(void) { return loaded; }
extern "C" uint32_t ir_length(void) { return loaded ? length : 0; }
extern "C" uint32_t ir_skipped(void) { return loaded ? skip : 0; }

extern "C" void ir_process(const float *in, float *out, int n)
{
    if (!loaded) {
        if (out != in) for (int i = 0; i < n; i++) out[i] = in[i];
        return;
    }
    for (int b = 0; b < n; b += IR_BLOCK) {
        float re[N], im[N];
        for (int i = 0; i < IR_BLOCK; i++) { frame[i] = frame[i + IR_BLOCK]; frame[i + IR_BLOCK] = in[b + i]; }
        for (int i = 0; i < N; i++) { re[i] = frame[i]; im[i] = 0.0f; }
        fft64(re, im);
        for (int j = 0; j < BINS; j++) { Xr[j][head] = re[j]; Xi[j][head] = im[j]; }
        if (fill < PMAX) fill++;

        /* Y_j = sum over k < used of H_j[k] * X_j[head - k]: X runs backwards from head, then wraps to the
         * end of the ring */
        const int used = parts < fill ? parts : fill;
        const int n1 = used < head + 1 ? used : head + 1, n2 = used - n1;
        float yr[BINS], yi[BINS];
        for (int j = 0; j < BINS; j++) {
            const float *hr = Hr[j], *hi = Hi[j];
            const float *xr = Xr[j] + head, *xi = Xi[j] + head;
            float ar = 0.0f, ai = 0.0f;
            for (int k = 0; k < n1; k++) {
                const float a = hr[k], bb = hi[k], c = xr[-k], d = xi[-k];
                ar += a * c - bb * d;
                ai += a * d + bb * c;
            }
            const float *hr2 = hr + n1, *hi2 = hi + n1;
            const float *xr2 = Xr[j] + PMAX - 1, *xi2 = Xi[j] + PMAX - 1;
            for (int k = 0; k < n2; k++) {
                const float a = hr2[k], bb = hi2[k], c = xr2[-k], d = xi2[-k];
                ar += a * c - bb * d;
                ai += a * d + bb * c;
            }
            yr[j] = ar; yi[j] = ai;
        }
        /* inverse: real(FFT(conj(Y))) of the Hermitian spectrum (1/64 is in H) */
        for (int j = 0; j < BINS; j++) { re[j] = yr[j]; im[j] = -yi[j]; }
        for (int j = 1; j < N / 2; j++) { re[N - j] = yr[j]; im[N - j] = yi[j]; }
        fft64(re, im);
        for (int i = 0; i < IR_BLOCK; i++) out[b + i] = re[IR_BLOCK + i];
        head = (head + 1) & (PMAX - 1);
    }
}
