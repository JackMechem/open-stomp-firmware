/* OD/FX type checks for os_dsp.cpp / od_fx.h (only the OD/FX block on; no model, no IR).
 *   - switching types mid-note never clicks: around each switch, no sample step is larger than the largest
 *     step of the steady sound on either side or of the clean signal (the switch glides through it); at full
 *     settings the master level is turned down so the safety limiter stays out of it
 *   - every type at every corner of its knobs (all 0 / 1 combinations), fed silence, a loud bass note, a
 *     full-scale 60 Hz square and impulses: output finite and below 0 dBFS; after the input stops, back to
 *     silence (< -90 dBFS) within 1 s (nothing rings, oscillates or leaves DC) */
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "os_dsp.h"
#include "../dsp/od_fx.h"

static dsp_params base()
{
    dsp_params p = {};
    p.drive_on = 1; p.drive = 0.5f; p.tone = 0.6f; p.mix = 1; p.level = 1;
    for (int k = 0; k < 8; k++) p.order[k] = (int8_t)k;
    for (int k = 0; k < 4; k++) p.od_k[k] = 0.5f;
    return p;
}

static double peak(const std::vector<float> &x, size_t a, size_t b)
{
    double m = 0;
    for (size_t i = a; i < b && i < x.size(); i++) m = std::fmax(m, std::fabs(x[i]));
    return m;
}
static double max_step(const std::vector<float> &x, size_t a, size_t b)
{
    double m = 0;
    for (size_t i = a + 1; i < b && i < x.size(); i++) m = std::fmax(m, std::fabs(x[i] - x[i - 1]));
    return m;
}

int main()
{
    int fails = 0;
    auto check = [&](const char *what, bool ok, const char *detail) { printf("%s  %s %s\n", ok ? "PASS" : "FAIL", what, detail); fails += !ok; };
    char d[256];

    /* 1. type switches every 0.3 s on a steady 110 Hz tone: 0 -> 1 -> ... -> 9 -> 0, knobs at noon, then at full gain */
    for (int full = 0; full < 2; full++) {
        const size_t SEG = 14400, N = SEG * 11;
        std::vector<float> in(N), out(N);
        for (size_t i = 0; i < N; i++) in[i] = 0.25f * (float)std::sin(2 * M_PI * 110 * i / 48000.0);
        dsp_init(48000.0f);
        dsp_params p = base();
        if (full) { for (int k = 0; k < 4; k++) p.od_k[k] = 1.0f; p.drive = 1; p.level = 0.2f; }
        for (size_t i = 0; i + 32 <= N; i += 32) {
            p.od_type = (float)((i / SEG) % 10);
            dsp_process(&in[i], &out[i], 32, &p);
        }
        double worst = 0; int worst_at = 0;
        bool finite = true;
        for (float v : out) finite &= std::isfinite(v);
        for (int s = 1; s < 11; s++) {
            size_t at = (size_t)s * SEG;
            double around = max_step(out, at - 64, at + 2400);                 /* the fade: 8 ms out, 8 ms in */
            double steady = std::fmax(max_step(out, at - SEG + 4800, at - 64), max_step(out, at + 2400, at + SEG - 64));
            steady = std::fmax(steady, max_step(in, at - 64, at + 2400) * p.level);   /* the clean signal */
            double r = around / (steady + 1e-9);
            if (r > worst) { worst = r; worst_at = s; }
        }
        snprintf(d, sizeof d, "(largest step around a switch / steady: %.2f, at switch %d)", worst, worst_at);
        check(full ? "type switches at full settings: no click" : "type switches at noon: no click", finite && worst < 1.05, d);
    }

    /* 2. every type, every knob corner, nasty inputs */
    std::vector<float> in(48000 * 2);
    for (size_t i = 0; i < in.size(); i++) {
        size_t seg = i / 12000;                           /* 0.25 s each: silence, bass, square, impulses */
        float v = 0;
        if (seg == 1) v = 0.99f * (float)std::sin(2 * M_PI * 41.2 * i / 48000.0) * (float)std::exp(-(double)(i - 12000) / 20000.0);
        if (seg == 2) v = ((i / 400) & 1) ? 0.99f : -0.99f;
        if (seg == 3) v = (i % 3000 == 0) ? 0.99f : 0.0f;
        if (seg >= 4) v = 0;
        in[i] = v;
    }
    int bad = 0;
    double worst_peak = 0, worst_tail = 0;
    for (int t = 1; t < odfx::T_COUNT; t++)
        for (int c = 0; c < 16; c++) {
            dsp_init(48000.0f);
            dsp_params p = base();
            p.od_type = (float)t;
            for (int k = 0; k < 4; k++) p.od_k[k] = (c >> k) & 1 ? 1.0f : 0.0f;
            std::vector<float> out(in.size());
            for (size_t i = 0; i + 32 <= in.size(); i += 32) dsp_process(&in[i], &out[i], 32, &p);
            bool finite = true;
            for (float v : out) finite &= std::isfinite(v);
            double pk = peak(out, 0, 48000), tail = peak(out, 48000 + 48000 - 4800, 96000);
            worst_peak = std::fmax(worst_peak, pk); worst_tail = std::fmax(worst_tail, tail);
            if (!finite || pk >= 1.0 || tail > 3.2e-5) {      /* -90 dBFS */
                if (bad++ < 5) printf("      type %d knobs %d%d%d%d: finite %d peak %.3f tail %.2e\n", t, c & 1, c >> 1 & 1, c >> 2 & 1, c >> 3 & 1, finite, pk, tail);
            }
        }
    snprintf(d, sizeof d, "(144 runs; worst peak %.3f, worst level 0.9 s after the input stops %.1f dBFS)", worst_peak, 20 * std::log10(worst_tail + 1e-12));
    check("every type and knob corner: finite, below 0 dBFS, silent after", bad == 0, d);
    return fails ? 1 : 0;
}
