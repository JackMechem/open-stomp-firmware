/* EQ checks (dsp/eq_design.h, osfx::Eq in dsp/os_fx.h), desktop:
 *   1. the curve the UI draws (eqd_response) = a double-precision libm reference of the same RBJ designs
 *   2. the audio (osfx::Eq, settled) = that curve, measured with sines (whole cycles in 1 s)
 *   3. the v28 EQ (100 Hz shelf, peak Q 0.9, 3 kHz shelf) = Parametric with the same values
 *   4. type changes and on / off on a steady sine: no step larger than the steady signal's own
 *   5. off, and on but flat: the input passes bit-exact; wild knob values (NaN, huge) stay finite
 * Usage: build/eq_check   (exit status 1 on any failure) */
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "os_fx.h"

static const float FS = 48000.0f;
static int fails = 0;
static void check(bool ok, const char *what, double v)
{
    printf("%s %-62s %.4g\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) fails++;
}

/* reference: the same bands, double precision, libm */
static double ref_db(int t, const float *k, double f)
{
    eq_band b[EQ_SECT];
    float lvl;
    int m = eqd_layout(t, k, b, &lvl);
    double g = lvl;
    for (int i = 0; i < m; i++) {
        int cut = b[i].kind == EQB_LCUT || b[i].kind == EQB_HCUT;
        if (b[i].off || (!cut && b[i].db == 0.0f)) continue;
        double fc = std::fmin(std::fmax((double)b[i].hz, 10.0), 0.45 * FS), w0 = 2 * M_PI * fc / FS;
        double A = std::pow(10.0, b[i].db / 40.0), cw = std::cos(w0), sw = std::sin(w0), B0, B1, B2, A0, A1, A2;
        if (b[i].kind == EQB_PEAK) {
            double al = sw / (2 * b[i].q);
            B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A;
        } else if (!cut) {
            double s = 2 * std::sqrt(A) * sw / std::sqrt(2.0);
            if (b[i].kind == EQB_LSHELF) {
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s;
            } else {
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s;
            }
        } else {
            double al = sw / std::sqrt(2.0), h = b[i].kind == EQB_LCUT ? (1 + cw) / 2 : (1 - cw) / 2;
            B0 = h; B1 = b[i].kind == EQB_LCUT ? -2 * h : 2 * h; B2 = h; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al;
        }
        double w = 2 * M_PI * f / FS;
        std::complex<double> z = std::exp(std::complex<double>(0, -w)), z2 = z * z;
        g += 20 * std::log10(std::abs((B0 + B1 * z + B2 * z2) / (A0 + A1 * z + A2 * z2)));
    }
    return g;
}

static osfx::Eq eq;
/* gain in dB of the settled EQ at f (1 s of sine after 0.5 s of settling) */
static double measure(int t, const float *k, double f)
{
    eq.init(FS);
    std::vector<float> x(48000);
    for (int b = 0; b < 750; b++) { float z[32] = {}; eq.process(z, 32, true, t, k, 32.0f / (32.0f + 480.0f)); }
    double si = 0, co = 0;
    for (int rep = 0; rep < 2; rep++) {
        for (int i = 0; i < 48000; i++) x[i] = (float)std::sin(2 * M_PI * f * (rep * 48000 + i) / FS);
        for (int i = 0; i < 48000; i += 32) eq.process(&x[i], 32, true, t, k, 32.0f / (32.0f + 480.0f));
        if (rep == 1)
            for (int i = 0; i < 48000; i++) {
                double ph = 2 * M_PI * f * (48000 + i) / FS;
                si += x[i] * std::sin(ph); co += x[i] * std::cos(ph);
            }
    }
    return 20 * std::log10(2 * std::sqrt(si * si + co * co) / 48000);
}

static float rnd(float lo, float hi) { return lo + (hi - lo) * (float)std::rand() / (float)RAND_MAX; }
static void random_knobs(int t, float *k)
{
    if (t == EQT_PARAM) {
        float v[16] = {rnd(0, 1) < 0.4f ? 20.0f : rnd(25, 400), rnd(-15, 15), rnd(40, 500), rnd(-15, 15), rnd(50, 1000),
                       rnd(0.3f, 6), rnd(-15, 15), rnd(150, 5000), rnd(0.3f, 6), rnd(-15, 15), rnd(800, 12000), rnd(0.3f, 6),
                       rnd(-15, 15), rnd(1000, 10000), rnd(0, 1) < 0.4f ? 20000.0f : rnd(2000, 19000), rnd(-12, 12)};
        for (int i = 0; i < 16; i++) k[i] = v[i];
    } else {
        int m = t == EQT_G6 ? 6 : 10;
        for (int i = 0; i < m; i++) k[i] = std::round(rnd(-12, 12));
        k[m] = rnd(-12, 12);
        for (int i = m + 1; i < 16; i++) k[i] = 0;
    }
}

int main()
{
    static const double F[] = {30, 40, 50, 60, 75, 80, 100, 120, 150, 200, 240, 300, 400, 500, 600, 750, 800, 1000, 1200,
                               1500, 2000, 2400, 3000, 4000, 5000, 6000, 8000, 10000, 12000, 16000};
    const int NF = sizeof F / sizeof F[0];
    std::srand(7);

    /* 1 + 2: curve vs reference vs audio */
    double worst_curve = 0, worst_audio = 0;
    for (int t = 0; t < EQ_TYPES; t++)
        for (int s = 0; s < 6; s++) {
            float k[16];
            random_knobs(t, k);
            float hz[NF], db[NF];
            for (int i = 0; i < NF; i++) hz[i] = (float)F[i];
            eqd_response(t, k, FS, hz, NF, db);
            for (int i = 0; i < NF; i++) {
                double r = ref_db(t, k, F[i]);
                if (r < -60) continue;                     /* deep in a cut: not drawn (the curve shows +-18 dB) */
                worst_curve = std::fmax(worst_curve, std::fabs(db[i] - r));
                if (s < 2 && i % 3 == 0) worst_audio = std::fmax(worst_audio, std::fabs(measure(t, k, F[i]) - r));
            }
        }
    check(worst_curve < 0.02, "curve (eqd_response) vs double reference, worst dB", worst_curve);
    check(worst_audio < 0.05, "audio (osfx::Eq, settled) vs reference, worst dB", worst_audio);

    /* 3: the v28 EQ */
    {
        float k[16] = {20, 5, 100, 0, 250, 1, -3, 800, 0.9f, 0, 2500, 1, 4, 3000, 20000, 0};
        double worst = 0;
        for (int i = 0; i < NF; i++) {
            double f = F[i], w = 2 * M_PI * f / FS, g = 0;
            struct { int kind; double f0, db, q; } old[3] = {{1, 100, 5, 0}, {0, 800, -3, 0.9}, {2, 3000, 4, 0}};
            for (auto &o : old) {
                double A = std::pow(10.0, o.db / 40), w0 = 2 * M_PI * o.f0 / FS, cw = std::cos(w0), sw = std::sin(w0), B0, B1, B2, A0, A1, A2;
                if (o.kind == 0) { double al = sw / (2 * o.q); B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A; }
                else {
                    double s = 2 * std::sqrt(A) * sw * 0.70710678;
                    if (o.kind == 1) { B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                                       A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; }
                    else { B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                           A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; }
                }
                std::complex<double> z = std::exp(std::complex<double>(0, -w)), z2 = z * z;
                g += 20 * std::log10(std::abs((B0 + B1 * z + B2 * z2) / (A0 + A1 * z + A2 * z2)));
            }
            worst = std::fmax(worst, std::fabs(ref_db(EQT_PARAM, k, f) - g));
        }
        check(worst < 1e-6, "Parametric = the v28 EQ (bass/mid/treble), worst dB", worst);
    }

    /* 4: switching on a steady 220 Hz sine at -12 dBFS. A click is energy far above 220 Hz: the second difference
     * (|x[n] - 2 x[n-1] + x[n-2]| of the output through [1 2 1] / 4, about A (2 pi 220 / fs)^2 for a clean sine of
     * amplitude A). Its largest value while
     * switching, against the settled states', allowing for the level itself changing on the way (a glide may pass
     * through more gain). */
    {
        double worst = -200;
        for (int trial = 0; trial < 60; trial++) {
            int t1 = trial % 3, t2 = (trial / 3) % 3;
            float k1[16], k2[16];
            random_knobs(t1, k1); random_knobs(t2, k2);
            bool on1 = trial % 5 != 0, on2 = trial % 7 != 0;
            eq.init(FS);
            float h1 = 0, h2 = 0, p1 = 0, p2 = 0, d2_st = 0, d2_sw = 0, a_st = 0, a_sw = 0;
            int at = -1;
            for (int b = 0; b < 3000; b++) {
                float x[32];
                for (int i = 0; i < 32; i++) x[i] = 0.25f * (float)std::sin(2 * M_PI * 220.0 * (b * 32 + i) / FS);
                bool second = b >= 1500;
                eq.process(x, 32, second ? on2 : on1, second ? t2 : t1, second ? k2 : k1, 32.0f / (32.0f + 480.0f));
                for (int i = 0; i < 32; i++) {
                    float lp = 0.25f * (x[i] + 2 * h1 + h2);   /* [1 2 1] / 4: nothing near fs/2 (inaudible, and the DAC's) */
                    h2 = h1; h1 = x[i];
                    float d2 = std::fabs(lp - 2 * p1 + p2), a = std::fabs(lp);
                    p2 = p1; p1 = lp;
                    if (b > 100 && (b < 1500 || b > 2900)) { d2_st = std::fmax(d2_st, d2); a_st = std::fmax(a_st, a); }
                    if (b >= 1500 && b <= 2900) { if (d2 > d2_sw) at = b; d2_sw = std::fmax(d2_sw, d2); a_sw = std::fmax(a_sw, a); }
                }
            }
            /* the switch's largest discontinuity beyond a clean sine's own second difference, against the level */
            double sc = 20 * std::log10(std::fmax(1e-9, (d2_sw - d2_st * std::fmax(1.0f, a_sw / std::fmax(a_st, 1e-9f))) / a_sw));
            if (std::getenv("EQ_DEBUG") && sc > -40)
                printf("  trial %d: type %d -> %d, on %d -> %d: %.1f dB (d2 %.2e vs %.2e, peak %.3f vs %.3f) at block %d\n",
                       trial, t1, t2, on1, on2, sc, d2_sw, d2_st, a_sw, a_st, at);
            worst = std::fmax(worst, sc);
        }
        check(worst < -40, "type / setting / on-off changes: worst discontinuity, dB re level", worst);
    }

    /* 5: bit-exact bypass, and garbage in the knobs */
    {
        float k[16] = {20, 0, 100, 0, 250, 1, 0, 800, 0.9f, 0, 2500, 1, 0, 3000, 20000, 0}, kb[16];
        random_knobs(EQT_PARAM, kb);
        bool exact = true;
        for (int pass = 0; pass < 2; pass++) {
            eq.init(FS);
            for (int b = 0; b < 2000; b++) {
                float x[32], y[32];
                for (int i = 0; i < 32; i++) x[i] = y[i] = rnd(-1, 1);
                bool late = b > 1000;
                if (pass == 0) eq.process(y, 32, !late, EQT_PARAM, kb, 32.0f / (32.0f + 480.0f));   /* on, then off */
                else eq.process(y, 32, true, late ? EQT_PARAM : EQT_G10, late ? k : kb, 32.0f / (32.0f + 480.0f));   /* flat */
                if (b > 1500) for (int i = 0; i < 32; i++) exact = exact && x[i] == y[i];
            }
        }
        check(exact, "off, and on but flat: input passes bit-exact", 0);
        float bad[16];
        for (int i = 0; i < 16; i++) bad[i] = i % 3 == 0 ? NAN : i % 3 == 1 ? 1e30f : -1e30f;
        bool fin = true;
        for (int t = 0; t < EQ_TYPES; t++) {
            eq.init(FS);
            for (int b = 0; b < 500; b++) {
                float x[32];
                for (int i = 0; i < 32; i++) x[i] = rnd(-1, 1);
                eq.process(x, 32, true, t, bad, 32.0f / (32.0f + 480.0f));
                for (int i = 0; i < 32; i++) fin = fin && std::isfinite(x[i]);
            }
            float hz[4] = {20, 1000, 20000, 30000}, db[4];
            eqd_response(t, bad, FS, hz, 4, db);
            for (float d : db) fin = fin && std::isfinite(d);
        }
        check(fin, "NaN / huge knob values: output and curve finite", 0);
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
