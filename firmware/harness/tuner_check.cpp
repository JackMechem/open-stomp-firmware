/* Tuner checks (dsp/tuner.cpp) on synthetic signals, fed and polled the way the firmware does (32-sample blocks,
 * polled after every block):
 *   1. sines over the whole range (B0 .. D#6, each detuned several ways): note and cents
 *   2. plucked stiff strings (1/k partials to 10 kHz, inharmonicity, faster-dying upper partials, a sharp attack):
 *      the fundamental's pitch within 0.5 cent once settled, never a wrong note, how fast the first good reading
 *   3. a weak fundamental (the 2nd harmonic 4x stronger): still the right note
 *   4. a note change (E1, then its 12th-fret harmonic E2; A2 then D3): how fast the new note shows
 *   5. silence and noise: nothing shown; a note that stops: held ~1.5 s, then cleared
 *   6. another reference (A4 = 432 Hz)
 * tuner_check [file.wav ...]: also prints the readings over real recordings (every 100 ms). */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include "tuner.h"

static const double FS = 48000.0;
static int fails = 0;
static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) fails++;
}

static double midi_hz(double m, double a4 = 440.0) { return a4 * std::pow(2.0, (m - 69.0) / 12.0); }

struct Rd { double t; tuner_reading r; };

/* feed x in 32-sample blocks, poll after each; returns every update with its time */
static std::vector<Rd> run(const std::vector<float> &x, float a4 = 440.0f, bool reset = true)
{
    if (reset) tuner_reset();
    std::vector<Rd> out;
    for (size_t i = 0; i + 32 <= x.size(); i += 32) {
        tuner_feed(&x[i], 32);
        tuner_reading r;
        if (tuner_poll(a4, &r)) out.push_back({(double)(i + 32) / FS, r});
    }
    return out;
}

static unsigned rng = 12345;
static double noise() { rng = rng * 1664525u + 1013904223u; return ((rng >> 8) / 16777216.0) * 2.0 - 1.0; }

static std::vector<float> sine(double hz, double secs, double amp = 0.1, double nz = 1e-4)
{
    std::vector<float> x((size_t)(secs * FS));
    for (size_t i = 0; i < x.size(); i++) x[i] = (float)(amp * std::sin(2 * M_PI * hz * i / FS) + nz * noise());
    return x;
}

/* a plucked stiff string: partial k at k f0 sqrt(1 + B k^2), amplitude a(k) / k, decaying faster the higher;
 * attack: the pitch starts `bend` cents sharp and settles in ~60 ms. Returns the fundamental's steady frequency. */
static double pluck(std::vector<float> &x, size_t at, double f0, double secs, double B, double amp,
                    double weak_fund = 1.0, double bend = 6.0, double tau1 = 2.5)
{
    size_t n = (size_t)(secs * FS);
    if (x.size() < at + n) x.resize(at + n, 0.0f);
    std::vector<double> ph(200, 0.0);
    for (size_t i = 0; i < n; i++) {
        double t = i / FS, s = 0, glide = std::pow(2.0, bend * std::exp(-t / 0.02) / 1200.0);
        for (int k = 1; k < 200; k++) {
            double fk = k * f0 * std::sqrt(1.0 + B * k * k) * glide;
            if (fk > 10000) break;
            double a = (k == 1 ? weak_fund : 1.0) / k * std::exp(-t / (tau1 / (1.0 + 0.35 * (k - 1))));
            ph[k] += 2 * M_PI * fk / FS;
            s += a * std::sin(ph[k]);
        }
        double env = t < 0.002 ? t / 0.002 : 1.0;
        x[at + i] += (float)(amp * env * s + 1e-4 * noise());
    }
    return f0 * std::sqrt(1.0 + B);
}

static double cents_of(const tuner_reading &r, double hz, double a4 = 440.0)
{
    double nn = 69.0 + 12.0 * std::log2(hz / a4);
    return (nn - r.note) * 100.0 - r.cents;               /* error: expected - shown (for the shown note) */
}

static void sines()
{
    double worst = 0;
    int wrong = 0, n = 0;
    for (int m = 23; m <= 87; m++)
        for (double det : {-37.0, -11.0, 0.0, 7.0, 42.0}) {
            double hz = midi_hz(m + det / 100.0);
            auto rd = run(sine(hz, 0.4));
            const tuner_reading &r = rd.back().r;
            n++;
            if (!r.valid || r.note != m) { wrong++; printf("  sine %.2f Hz: note %d valid %d (want %d)\n", hz, r.note, r.valid, m); continue; }
            double e = std::fabs(cents_of(r, hz));
            if (e > worst) worst = e;
        }
    char b[160];
    snprintf(b, sizeof b, "sines B0..D#6 (%d): right note every time (%d wrong), worst error %.3f cents (< 0.1)", n, wrong, worst);
    check(wrong == 0 && worst < 0.1, b);
}

struct PluckCase { const char *name; double midi, B, weak; };
static void plucks()
{
    const PluckCase cs[] = {
        {"bass low B (B0)", 23, 3e-4, 1}, {"bass E1", 28, 2e-4, 1}, {"bass A1", 33, 1.5e-4, 1}, {"bass D2", 38, 1e-4, 1},
        {"bass G2", 43, 8e-5, 1}, {"drop A (A0)", 21, 4e-4, 1}, {"guitar E2", 40, 1e-4, 1}, {"guitar A2", 45, 8e-5, 1},
        {"guitar D3", 50, 5e-5, 1}, {"guitar G3", 55, 4e-5, 1}, {"guitar B3", 59, 3e-5, 1}, {"guitar E4", 64, 2e-5, 1},
        {"12th-fret harmonic E5", 76, 1e-5, 1},
        {"bass low B, weak fundamental", 23, 3e-4, 0.25}, {"bass E1, weak fundamental", 28, 2e-4, 0.25},
    };
    for (const auto &c : cs) {
        std::vector<float> x;
        double want = pluck(x, 0, midi_hz(c.midi), 4.0, c.B, 0.08, c.weak);
        auto rd = run(x);
        double worst = 0, first = -1;
        int wrong = 0;
        for (const auto &q : rd) {
            if (!q.r.valid) continue;
            double e = std::fabs(cents_of(q.r, want));
            if (q.r.note != (int)c.midi) { if (q.t > 0.25) wrong++; continue; }
            if (first < 0 && e < 3.0) first = q.t;
            if (q.t >= 0.4 && q.r.live && e > worst) worst = e;
        }
        char b[200];
        snprintf(b, sizeof b, "pluck %-30s settled error %.3f cents (< 0.5), wrong notes after 250 ms: %d, first good reading %.0f ms",
                 c.name, worst, wrong, first * 1000.0);
        /* the first reading needs the window filled (128 ms after the reset) plus about a period or two */
        check(worst < 0.5 && wrong == 0 && first > 0 && first < (c.midi < 30 ? 0.25 : 0.2), b);
    }
}

/* the first note muted (10 ms), a gap, the second plucked; or (ring) the first left ringing 12 dB under the second */
static void changes()
{
    struct { const char *name; double m1, m2, gap; int ring; double limit; } cs[] = {
        {"E1 -> E2 (12th-fret harmonic)", 28, 40, 0.05, 0, 0.12}, {"E2 -> E1", 40, 28, 0.05, 0, 0.12},
        {"A2 -> D3", 45, 50, 0.05, 0, 0.12}, {"G2 -> F#2 (a semitone)", 43, 42, 0.05, 0, 0.12},
        {"E2 -> E1, muted, no gap", 40, 28, 0.0, 0, 0.25},
        {"A1 ringing, D2 plucked", 33, 38, 0.0, 1, 0.25}, {"E1 ringing, A1 plucked", 28, 33, 0.0, 1, 0.25},
        {"D3 ringing, G3 plucked", 50, 55, 0.0, 1, 0.15}};
    for (const auto &c : cs) {
        std::vector<float> x;
        pluck(x, 0, midi_hz(c.m1), 3.0, 1e-4, 0.08);
        size_t mute = (size_t)(1.0 * FS), at = mute + (size_t)(c.gap * FS);
        for (size_t i = mute; i < x.size(); i++)                  /* muted, or left ringing 12 dB down */
            x[i] *= c.ring ? 0.25f : (float)std::exp(-(double)(i - mute) / (0.01 * FS));
        double want = pluck(x, at, midi_hz(c.m2), 1.5, 1e-4, 0.08);
        auto rd = run(x);
        double got = -1, t0 = (double)at / FS;
        for (const auto &q : rd)
            if (q.t > t0 && q.r.valid && q.r.live && q.r.note == (int)c.m2 && std::fabs(cents_of(q.r, want)) < 3.0) { got = q.t - t0; break; }
        char b[160];
        snprintf(b, sizeof b, "change %-32s new note within 3 cents after %.0f ms (< %.0f)", c.name, got * 1000.0, c.limit * 1000.0);
        check(got > 0 && got < c.limit, b);
    }
}

static void quiet()
{
    std::vector<float> x(2 * 48000, 0.0f);
    auto rd = run(x);
    bool any = false;
    for (const auto &q : rd) any |= q.r.valid;
    check(!any, "silence: nothing shown");
    for (auto &s : x) s = (float)(0.01 * noise());               /* white noise, -40 dBFS RMS-ish */
    rd = run(x);
    int shown = 0;
    for (const auto &q : rd) shown += q.r.valid;
    char b[120];
    snprintf(b, sizeof b, "white noise -45 dBFS: a note shown in %d of %zu analyses (0)", shown, rd.size());
    check(shown == 0, b);
    /* hold */
    std::vector<float> y = sine(midi_hz(45), 1.0);
    y.resize(4 * 48000, 0.0f);
    rd = run(y);
    double live_off = -1, cleared = -1;
    for (const auto &q : rd) {
        if (q.t > 1.0 && live_off < 0 && !q.r.live) live_off = q.t - 1.0;
        if (q.t > 1.0 && cleared < 0 && !q.r.valid) cleared = q.t - 1.0;
    }
    snprintf(b, sizeof b, "a note that stops: shown as held after %.0f ms (< 130), cleared after %.2f s (1.4..1.8)",
             live_off * 1000.0, cleared);
    check(live_off > 0 && live_off < 0.13 && cleared > 1.4 && cleared < 1.8, b);
}

static void reference()
{
    auto rd = run(sine(432.0, 0.4), 432.0f);
    const tuner_reading &r = rd.back().r;
    char b[120];
    snprintf(b, sizeof b, "A4 = 432 Hz: a 432 Hz sine reads A4 %+.3f cents (note %d)", r.cents, r.note);
    check(r.valid && r.note == 69 && std::fabs(r.cents) < 0.05, b);
    rd = run(sine(440.0, 0.4), 432.0f);
    double want = 1200.0 * std::log2(440.0 / 432.0);
    snprintf(b, sizeof b, "A4 = 432 Hz: a 440 Hz sine reads A4 %+.2f cents (%+.2f)", rd.back().r.cents, want);
    check(std::fabs(rd.back().r.cents - want) < 0.05, b);
}

/* ---- real recordings ---- */
static bool read_wav(const char *path, std::vector<float> &out, int &rate)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> d;
    unsigned char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + n);
    fclose(f);
    if (d.size() < 44 || memcmp(&d[0], "RIFF", 4) || memcmp(&d[8], "WAVE", 4)) return false;
    size_t p = 12;
    int ch = 0, bits = 0, fmt = 0;
    while (p + 8 <= d.size()) {
        uint32_t len = d[p + 4] | d[p + 5] << 8 | d[p + 6] << 16 | (uint32_t)d[p + 7] << 24;
        if (!memcmp(&d[p], "fmt ", 4)) {
            fmt = d[p + 8] | d[p + 9] << 8; ch = d[p + 10]; rate = (int)(d[p + 12] | d[p + 13] << 8 | d[p + 14] << 16);
            bits = d[p + 22];
            if (fmt == 0xFFFE) fmt = d[p + 32] | d[p + 33] << 8;   /* extensible: the sub-format */
        } else if (!memcmp(&d[p], "data", 4)) {
            int bps = bits / 8;
            size_t frames = len / (size_t)(bps * ch);
            out.resize(frames);
            for (size_t i = 0; i < frames; i++) {
                const unsigned char *s = &d[p + 8 + i * (size_t)(bps * ch)];   /* the left channel */
                if (fmt == 3 && bits == 32) { float v; memcpy(&v, s, 4); out[i] = v; }
                else if (bits == 16) out[i] = (int16_t)(s[0] | s[1] << 8) / 32768.0f;
                else if (bits == 24) out[i] = (float)((int32_t)((uint32_t)s[0] << 8 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 24) / 2147483648.0);
                else if (bits == 32) out[i] = (float)((int32_t)((uint32_t)s[0] | (uint32_t)s[1] << 8 | (uint32_t)s[2] << 16 | (uint32_t)s[3] << 24) / 2147483648.0);
            }
            return true;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}

static void real(const char *path)
{
    std::vector<float> x;
    int rate = 0;
    if (!read_wav(path, x, rate)) { printf("%s: not a readable WAV\n", path); fails++; return; }
    printf("%s: %.1f s at %d Hz%s\n", path, x.size() / (double)rate, rate, rate != 48000 ? " (NOT 48 kHz: pitches off)" : "");
    auto rd = run(x);
    double next = 0;
    for (const auto &q : rd) {
        if (q.t < next) continue;
        next = q.t + 0.1;
        if (q.r.valid)
            printf("  %6.2f s  %-2s%d %+6.2f cents  %8.3f Hz  %s  %.0f dB\n", q.t, tuner_note_name(q.r.note),
                   tuner_note_octave(q.r.note), q.r.cents, q.r.hz, q.r.live ? "live" : "held", q.r.level_db);
        else printf("  %6.2f s  --  %.0f dB\n", q.t, q.r.level_db);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1) { for (int i = 1; i < argc; i++) real(argv[i]); return fails ? 1 : 0; }
    sines();
    plucks();
    changes();
    quiet();
    reference();
    printf(fails ? "\n%d FAILED\n" : "\nall pass\n", fails);
    return fails ? 1 : 0;
}
