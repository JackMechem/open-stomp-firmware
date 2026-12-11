/* v39 DSP checks (os_dsp.cpp), no model / IR loaded (amp and cab pass through):
 *   - the cab's low / high cut: off (0, or at their Off ends) is bit-identical to the cab without them; on, a tone
 *     below a low cut / above a high cut drops as a 12 dB/oct Butterworth should, the pass band stays at 0 dB
 *   - dsp_reset: with delay + reverb ringing, a reset leaves silence (no tails), keeps the chain order, and the
 *     sound comes back afterwards */
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "os_dsp.h"

static int fails = 0;
static void check(bool ok, const char *what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

static dsp_params cab_only(float lc, float hc)
{
    dsp_params p = {};
    p.cab_on = 1; p.level = 1; p.cab_lcut = lc; p.cab_hcut = hc;
    return p;
}
static std::vector<float> run(const std::vector<float> &in, const dsp_params &p)
{
    dsp_init(48000.0f);
    std::vector<float> out(in.size());
    for (size_t i = 0; i + 32 <= in.size(); i += 32) dsp_process(&in[i], &out[i], 32, &p);
    return out;
}
static std::vector<float> sine(double hz, double secs, double amp = 0.25)
{
    std::vector<float> x((size_t)(secs * 48000));
    for (size_t i = 0; i < x.size(); i++) x[i] = (float)(amp * std::sin(2 * M_PI * hz * i / 48000.0));
    return x;
}
static double rms_db(const std::vector<float> &x, size_t from)
{
    double s = 0;
    for (size_t i = from; i < x.size(); i++) s += (double)x[i] * x[i];
    return 10 * std::log10(s / (double)(x.size() - from) + 1e-30);
}

int main()
{
    char b[200];
    /* off = as before */
    std::vector<float> mix(48000);
    for (size_t i = 0; i < mix.size(); i++) mix[i] = (float)(0.2 * std::sin(i * 0.013) + 0.1 * std::sin(i * 0.9) + 0.05 * std::sin(i * 2.1));
    auto a = run(mix, cab_only(0, 0)), c = run(mix, cab_only(20, 20000));
    check(memcmp(a.data(), c.data(), a.size() * 4) == 0, "cab cuts off (0 / 0 and 20 Hz / 20 kHz): bit-identical");
    /* low cut 200 Hz */
    struct { double hz; float lc, hc; double lo, hi; const char *what; } t[] = {
        {50, 200, 0, -27, -21, "low cut 200 Hz: 50 Hz down ~24 dB"}, {1000, 200, 0, -0.5, 0.5, "low cut 200 Hz: 1 kHz at 0 dB"},
        {8000, 20, 2000, -27, -21, "high cut 2 kHz: 8 kHz down ~24 dB"}, {200, 20, 2000, -0.5, 0.5, "high cut 2 kHz: 200 Hz at 0 dB"},
        {30, 40, 0, -8, -3, "low cut 40 Hz: 30 Hz down a few dB (bass rumble trim)"}};
    for (auto &q : t) {
        auto x = sine(q.hz, 1.0);
        double ref = rms_db(x, 24000), got = rms_db(run(x, cab_only(q.lc, q.hc)), 24000) - ref;
        snprintf(b, sizeof b, "%s (%.2f dB)", q.what, got);
        check(got > q.lo && got < q.hi, b);
    }

    /* dsp_reset */
    dsp_params p = {};
    p.level = 1; p.delay_on = 1; p.delay_ms = 300; p.delay_k[0] = 0.7f; p.delay_k[1] = 0.6f;
    p.rev_on = 1; p.rev_k[0] = 0.9f; p.rev_k[1] = 0.6f; p.rev_k[2] = 0.5f;
    const int8_t ord[DSP_BLOCKS] = {7, 6, 5, 4, 3, 2, 1, 0};
    memcpy(p.order, ord, sizeof ord);
    dsp_init(48000.0f);
    auto x = sine(220, 1.0);
    std::vector<float> y(x.size()), z(48000);
    for (size_t i = 0; i + 32 <= x.size(); i += 32) dsp_process(&x[i], &y[i], 32, &p);
    std::vector<float> zero(48000, 0.0f);
    std::vector<float> tail(48000);
    for (size_t i = 0; i + 32 <= zero.size(); i += 32) dsp_process(&zero[i], &tail[i], 32, &p);   /* no reset: tails */
    dsp_init(48000.0f);
    for (size_t i = 0; i + 32 <= x.size(); i += 32) dsp_process(&x[i], &y[i], 32, &p);
    dsp_reset();
    for (size_t i = 0; i + 32 <= zero.size(); i += 32) dsp_process(&zero[i], &z[i], 32, &p);
    double t_db = rms_db(tail, 0), z_db = rms_db(z, 0);
    snprintf(b, sizeof b, "dsp_reset: the delay / reverb tail (%.1f dB without) is gone (%.1f dB)", t_db, z_db);
    check(t_db > -40 && z_db < -200, b);
    /* the order is kept: the duck never engages, so a tone comes straight back in (within the 10 ms level glide) */
    std::vector<float> w(x.size());
    for (size_t i = 0; i + 32 <= x.size(); i += 32) dsp_process(&x[i], &w[i], 32, &p);
    double early = rms_db(std::vector<float>(w.begin() + 960, w.begin() + 1920), 0);
    snprintf(b, sizeof b, "dsp_reset: sound back at once (20..40 ms after: %.1f dB, a duck would be silent)", early);
    check(early > -20, b);
    printf(fails ? "\n%d FAILED\n" : "\nall pass\n", fails);
    return fails ? 1 : 0;
}
