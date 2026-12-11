/* The effect SDK (firmware/sdk), desktop. Exit status 1 on any failure.
 *   - the three effects rewritten on the SDK sound like the firmware's own: Chorus vs fxt::Mod type 0, Analog Delay
 *     vs fxt::Delay type 1, Red Drive vs odfx::OdFx type 6, on plucks and noise with the knobs moved at random
 *   - os::Slot (the host's side) runs them as the firmware runs its own: Chorus and Analog Delay switched on and off
 *     against fxt::Mod / fxt::Delay's whole process (fades, the chorus's restart and warm-up, the delay ringing out)
 *   - the core: knobs listed in order with their ranges, clamped, gliding (or not), knobs_changed only when one
 *     moves; too many knobs or too little memory refuse the effect
 *   - the building blocks: filter responses at known points, LFO shapes in range, delay-line reads */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "fx_types.h"
#include "od_fx.h"
#include "os4_fir.h"
#include "../sdk/effects/chorus.h"
#include "../sdk/effects/analog_delay.h"
#include "../sdk/effects/red_drive.h"
#include "../sdk/os/slot.h"

static const float FS = 48000.0f;
static const int N = 32, SECONDS = 12;
static const float KC = 32.0f / (32.0f + 480.0f);                 /* the pedal's control glide per block */
static int fails = 0;
static void check(bool ok, const char *what, double v)
{
    printf("%s %-72s %.4g\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) fails++;
}

/* plucks (41..330 Hz with harmonics, some loud enough to clip a drive) with a little noise, then silence */
static float sig(int i)
{
    int note = i / 18000, t = i % 18000;
    if (i >= (SECONDS - 2) * 48000) return 0.0f;
    float f = 41.2f * std::pow(2.0f, (float)(note * 7 % 36) / 12.0f), e = std::exp(-(float)t / 7000.0f);
    float ph = 2.0f * (float)M_PI * f * (float)t / FS;
    static uint32_t s = 1;
    s = s * 1664525u + 1013904223u;
    float nz = (float)(int32_t)s * (1.0f / 2147483648.0f);
    return (0.3f + 0.5f * (float)(note % 3)) * e * (std::sin(ph) + 0.4f * std::sin(2 * ph) + 0.2f * std::sin(3 * ph)) + 0.01f * nz;
}

static uint32_t rs = 7;
static float rnd() { rs = rs * 1664525u + 1013904223u; return (float)(rs >> 8) / 16777216.0f; }

/* the knobs: every ~0.4 s (random) each jumps somewhere in its range */
struct Moves {
    int nk;
    const float *lo, *hi;
    float k[8];
    void step(int b) { if (b == 0 || rnd() < 0.08f) for (int i = 0; i < nk; i++) k[i] = lo[i] + (hi[i] - lo[i]) * rnd(); }
};

static void null_report(const char *name, const std::vector<float> &a, const std::vector<float> &b, double limit_db)
{
    double md = 0, e = 0;
    for (size_t i = 0; i < a.size(); i++) { md = std::fmax(md, std::fabs((double)a[i] - b[i])); e += (double)b[i] * b[i]; }
    double rms = std::sqrt(e / (double)a.size()), db = md > 0 ? 20 * std::log10(md / rms) : -INFINITY;
    char what[128];
    snprintf(what, sizeof what, "%s: SDK vs firmware, worst difference re RMS (dB, limit %.0f)", name, limit_db);
    check(db <= limit_db, what, db);
}

static std::vector<float> arena(1u << 20);                         /* the effects' SDRAM: 4 MB */
static os::Host host()
{
    os::Host h;
    h.fs = FS; h.max_block = N; h.mem = arena.data(); h.size = (uint32_t)arena.size();
    return h;
}
alignas(16) static unsigned char slot[64 * 1024];

static void chorus_null()
{
    static const float lo[3] = {0.1f, 0, 0}, hi[3] = {5, 1, 1};
    Moves mv{3, lo, hi, {}};
    std::vector<float> mem(fxt::Mod::LEN);
    static fxt::Mod m;
    m.init(mem.data(), FS);
    os::Host h = host();
    os::Instance *e = Chorus::make(slot, h);
    std::vector<float> a, b;
    for (int blk = 0; blk < SECONDS * 48000 / N; blk++) {
        mv.step(blk);
        float x[N], y[N], kn[5] = {mv.k[0], mv.k[1], mv.k[2], 0, 0};
        for (int i = 0; i < N; i++) x[i] = sig(blk * N + i);
        if (blk == 0) m.reset(fxt::MOD_CHORUS, kn);
        for (int i = 0; i < fxt::MOD_K; i++) m.kk[i] += (kn[i] - m.kk[i]) * KC;
        m.run(x, N);
        e->render(x, y, N, mv.k, KC);
        a.insert(a.end(), y, y + N);
        b.insert(b.end(), m.y, m.y + N);
    }
    null_report("Chorus", a, b, -120);
}

static void delay_null()
{
    static const float lo[4] = {20, 0, 0, 0}, hi[4] = {1500, 1.05f, 1, 1};
    Moves mv{4, lo, hi, {}};
    static fxt::Delay dl;
    std::vector<float> mem(fxt::Delay::LEN);
    dl.init(mem.data(), FS);
    dl.amt = 1.0f; dl.send = 1.0f;
    os::Host h = host();
    os::Instance *e = AnalogDelay::make(slot, h);
    std::vector<float> a, b;
    for (int blk = 0; blk < SECONDS * 48000 / N; blk++) {
        mv.step(blk);
        float x[N], y[N], z[N], kn[4] = {mv.k[1], mv.k[2], mv.k[3], 0};
        if (blk == 0) { dl.fb = mv.k[1]; dl.mix = mv.k[2]; }
        for (int i = 0; i < N; i++) z[i] = x[i] = sig(blk * N + i);
        dl.process(z, N, true, fxt::DLY_ANALOG, mv.k[0], kn, KC);
        e->render(x, y, N, mv.k, KC);                              /* (Tail::RingOut: dry + wet) */
        a.insert(a.end(), y, y + N);
        b.insert(b.end(), z, z + N);
    }
    null_report("Analog Delay", a, b, -120);
}

static void drive_null()
{
    static const float lo[3] = {0, 0, 0}, hi[3] = {1, 1, 1};
    Moves mv{3, lo, hi, {}};
    static odfx::OdFx od;
    static float up_coef[160], up_state[160 / 4 + 64 - 1], down_state[160 + 4 * 64 - 1], ubuf[4 * 64];
    static arm_fir_interpolate_instance_f32 up;
    static arm_fir_decimate_instance_f32 down;
    for (int i = 0; i < 160; i++) up_coef[i] = os4_fir[i] * 4;
    arm_fir_interpolate_init_f32(&up, 4, 160, up_coef, up_state, N);
    arm_fir_decimate_init_f32(&down, 160, 4, os4_fir, down_state, 4 * N);
    od.init(FS);
    os::Host h = host();
    os::Instance *e = RedDrive::make(slot, h);
    std::vector<float> a, b;
    for (int blk = 0; blk < SECONDS * 48000 / N; blk++) {
        mv.step(blk);
        float x[N], y[N], z[N], kn[4] = {mv.k[0], mv.k[1], mv.k[2], 0};
        for (int i = 0; i < N; i++) x[i] = sig(blk * N + i);
        od.process(odfx::T_RED_DRIVE, kn, x, z, N, KC, &up, &down, ubuf);
        e->render(x, y, N, mv.k, KC);
        a.insert(a.end(), y, y + N);
        b.insert(b.end(), z, z + N);
    }
    null_report("Red Drive", a, b, -130);         /* (bit-exact but for the order of a few roundings) */
}

/* ---- os::Slot: on / off as the firmware's own blocks ---- */
static void slot_null()
{
    std::vector<float> slot_mem(1u << 19);
    alignas(16) static unsigned char obj[sizeof(AnalogDelay) > sizeof(Chorus) ? sizeof(AnalogDelay) : sizeof(Chorus)];
    {
        static const float lo[3] = {0.1f, 0, 0}, hi[3] = {5, 1, 1};
        Moves mv{3, lo, hi, {}};
        std::vector<float> mem(fxt::Mod::LEN);
        static fxt::Mod m;
        m.init(mem.data(), FS);
        os::Slot sl;
        bool ok = sl.start(os_effect_Chorus, obj, slot_mem.data(), (uint32_t)slot_mem.size(), FS, N);
        std::vector<float> a, b;
        bool on = true;
        for (int blk = 0; blk < SECONDS * 48000 / N; blk++) {
            mv.step(blk);
            if (blk % 700 == 350) on = !on;                          /* off and on again every ~0.5 s */
            float x[N], z[N], kn[5] = {mv.k[0], mv.k[1], mv.k[2], 0, 0};
            for (int i = 0; i < N; i++) z[i] = x[i] = sig(blk * N + i);
            m.process(z, N, on, fxt::MOD_CHORUS, kn, KC);
            sl.process(x, N, on, mv.k, KC);
            a.insert(a.end(), x, x + N);
            b.insert(b.end(), z, z + N);
        }
        check(ok, "Slot: Chorus started", 0);
        null_report("Slot: Chorus on / off", a, b, -130);
    }
    {
        static const float lo[4] = {20, 0, 0, 0}, hi[4] = {800, 0.9f, 1, 1};
        Moves mv{4, lo, hi, {}};
        static fxt::Delay dl;
        std::vector<float> mem(fxt::Delay::LEN);
        dl.init(mem.data(), FS);
        os::Slot sl;
        bool ok = sl.start(os_effect_AnalogDelay, obj, slot_mem.data(), (uint32_t)slot_mem.size(), FS, N);
        std::vector<float> a, b;
        bool on = true;
        for (int blk = 0; blk < SECONDS * 48000 / N; blk++) {
            mv.step(blk);
            if (blk % 900 == 450) on = !on;
            float x[N], z[N], kn[4] = {mv.k[1], mv.k[2], mv.k[3], 0};
            if (blk == 0) { dl.fb = mv.k[1]; dl.mix = mv.k[2]; dl.amt = 1.0f; }
            for (int i = 0; i < N; i++) z[i] = x[i] = sig(blk * N + i);
            dl.process(z, N, on, fxt::DLY_ANALOG, mv.k[0], kn, KC);
            sl.process(x, N, on, mv.k, KC);
            a.insert(a.end(), x, x + N);
            b.insert(b.end(), z, z + N);
        }
        check(ok, "Slot: Analog Delay started", 0);
        null_report("Slot: Analog Delay on / off (rings out)", a, b, -130);
    }
    {   /* off long enough: rung out, it stops running; the output is then exactly the input */
        os::Slot sl;
        sl.start(os_effect_AnalogDelay, obj, slot_mem.data(), (uint32_t)slot_mem.size(), FS, N);
        float kn[4] = {300, 0.5f, 0.5f, 0.5f};
        int same = 0;
        for (int blk = 0; blk < 12 * 48000 / N; blk++) {
            float x[N], y[N];
            for (int i = 0; i < N; i++) y[i] = x[i] = blk < 1500 ? sig(i + blk * N) : 0.001f;
            sl.process(y, N, blk < 1000, kn, KC);
            if (blk > 11 * 48000 / N) same += !memcmp(x, y, sizeof x);
        }
        check(same == 48000 / N - 1, "Slot: a delay switched off rings out, then stops running", same);
    }
}

/* the example in sdk/README.md, as written there */
struct Tremolo : os::Effect<Tremolo> {
    static constexpr os::Info info{"Tremolo", os::Kind::Mod};
    os::Knob rate{"Rate", 0.5f, 15, 5, os::Unit::Hz, os::Taper::Log};
    os::Knob depth{"Depth", 0, 1, 0.6f, os::Unit::Percent};
    os::Lfo lfo;

    void block() { lfo.block(rate, n(), fs()); }
    float sample(float x) { return x * (1 - depth * (0.5f + 0.5f * lfo.next())); }
};
OS_EFFECT(Tremolo)
static void readme_check()
{
    os::Host h = host();
    os::Instance *e = Tremolo::make(slot, h);
    float kn[2] = {5, 1}, x[N], y[N], mn = 9, mx = -9;
    for (float &v : x) v = 1.0f;
    for (int b = 0; b < 1500; b++) { e->render(x, y, N, kn, KC); for (float v : y) { mn = std::fmin(mn, v); mx = std::fmax(mx, v); } }
    check(e && mn < 0.01f && mx > 0.99f, "the README's Tremolo: full depth swings 0..1", mn);
}

/* ---- the core ---- */
static int changed_calls = 0;
struct Probe : os::Effect<Probe> {
    static constexpr os::Info info{"Probe", os::Kind::Other};
    os::Knob a{"A", 0.0f, 10.0f, 5.0f};
    os::Knob b{"B", 20.0f, 2000.0f, 400.0f, os::Unit::ms, os::Taper::Log, os::Glide::None};
    static constexpr const char *L[3] = {"One", "Two", "Three"};
    os::Knob c{"C", L, 3, 1};
    void knobs_changed() { changed_calls++; }
    float sample(float x) { return x * ramp(a); }
};
struct Nine : os::Effect<Nine> {
    static constexpr os::Info info{"Nine", os::Kind::Other};
    os::Knob k[9] = {{"1", 0, 1, 0}, {"2", 0, 1, 0}, {"3", 0, 1, 0}, {"4", 0, 1, 0}, {"5", 0, 1, 0},
                     {"6", 0, 1, 0}, {"7", 0, 1, 0}, {"8", 0, 1, 0}, {"9", 0, 1, 0}};
    float sample(float x) { return x; }
};
struct Hungry : os::Effect<Hungry> {
    static constexpr os::Info info{"Hungry", os::Kind::Delay};
    os::Ring r;
    void init(os::Host &h) { r.init(h, 1u << 22); }
    float sample(float x) { return x; }
};

static void core_checks()
{
    os::Host h = host();
    os::Instance *e = Probe::make(slot, h);
    check(e && e->knob_count() == 3, "knobs: three, listed", e ? e->knob_count() : -1);
    check(e && !strcmp(e->knob(0)->name(), "A") && !strcmp(e->knob(1)->name(), "B") && !strcmp(e->knob(2)->name(), "C")
              && e->knob(3) == nullptr, "knobs: in the order declared", 0);
    check(e && e->knob(2)->unit() == os::Unit::List && !strcmp(e->knob(2)->label(2), "Three") && e->knob(2)->hi() == 2,
          "knobs: a list knob's labels and range", 0);
    check(!strcmp(e->info().name, "Probe") && os_effect_Chorus.size == sizeof(Chorus) && os_effect_Chorus.info == &Chorus::info,
          "OS_EFFECT: name, size", (double)os_effect_Chorus.size);
    Probe &p = *static_cast<Probe *>(e);
    float x[N], y[N];
    for (float &v : x) v = 1.0f;
    float kn[3] = {20.0f, 5000.0f, 2.0f};                       /* out of range: clamped */
    e->render(x, y, N, kn, KC);
    check(p.a.value() == 10.0f && p.b.value() == 2000.0f && p.c.index() == 2, "knobs: clamped; the first block starts there", p.a.value());
    check(y[0] == 10.0f && y[N - 1] == 10.0f && changed_calls == 1, "knobs: no ramp in the first block; knobs_changed once", changed_calls);
    kn[0] = 0.0f; kn[1] = 100.0f;
    e->render(x, y, N, kn, KC);
    float want = 10.0f + (0.0f - 10.0f) * KC;
    check(std::fabs(p.a.value() - want) < 1e-5f && p.b.value() == 100.0f, "knobs: glide by k_ctl; Glide::None jumps", p.a.value());
    check(std::fabs(y[0] - (10.0f + (want - 10.0f) / N)) < 1e-5f && std::fabs(y[N - 1] - want) < 1e-5f, "ramp(): last block's value to this one's", y[N - 1]);
    for (int i = 0; i < 400; i++) e->render(x, y, N, kn, KC);
    int c0 = changed_calls;
    for (int i = 0; i < 50; i++) e->render(x, y, N, kn, KC);
    check(c0 > 2 && changed_calls == c0, "knobs_changed: while gliding, not once settled", changed_calls);
    os::Host h2 = host();
    check(Nine::make(slot, h2) == nullptr, "more than 8 knobs: refused", 0);
    os::Host h3 = host();
    check(Hungry::make(slot, h3) == nullptr && h3.failed(), "memory beyond the arena: refused", 0);
    os::Host h4 = host();
    float *m = h4.alloc(3);
    check(m && h4.used_floats() == 8 && ((uintptr_t)(m + 8) & 31) == ((uintptr_t)m & 31), "alloc: 32-byte steps", h4.used_floats());
}

/* ---- the building blocks ---- */
static double gain_at(os::Biquad bq, float f)                    /* a steady tone's gain, by running it */
{
    double e_in = 0, e_out = 0;
    for (int i = 0; i < 48000; i++) {
        float x = (float)std::sin(2 * M_PI * f * i / FS), y = bq.tick(x);
        if (i >= 24000) { e_in += x * x; e_out += y * y; }
    }
    return 10 * std::log10(e_out / e_in);
}
static void block_checks()
{
    os::Biquad b;
    b.lowpass(1000, 0.70710678f, FS);
    check(std::fabs(gain_at(b, 50)) < 0.05 && std::fabs(gain_at(b, 1000) + 3.01) < 0.1 && gain_at(b, 8000) < -35,
          "Biquad low-pass 1 kHz: 0 dB at 50 Hz, -3 dB at 1 kHz, < -35 dB at 8 kHz", gain_at(b, 1000));
    b.reset(); b.highpass(1000, 0.70710678f, FS);
    check(std::fabs(gain_at(b, 10000)) < 0.1 && gain_at(b, 100) < -38, "Biquad high-pass 1 kHz", gain_at(b, 100));
    b.reset(); b.peak(1000, 1.0f, 6.0f, FS);
    check(std::fabs(gain_at(b, 1000) - 6.0) < 0.1 && std::fabs(gain_at(b, 50)) < 0.1, "Biquad peak +6 dB at 1 kHz", gain_at(b, 1000));
    b.reset(); b.low_shelf(200, -6.0f, FS);
    check(std::fabs(gain_at(b, 30) + 6.0) < 0.2 && std::fabs(gain_at(b, 5000)) < 0.1, "Biquad low shelf -6 dB", gain_at(b, 30));
    b.reset(); b.notch(1000, 2.0f, FS);
    check(gain_at(b, 1000) < -30, "Biquad notch", gain_at(b, 1000));

    os::LowPass1 lp;
    lp.set(1000, FS);
    double e_in = 0, e_out = 0;
    for (int i = 0; i < 48000; i++) {
        float x = (float)std::sin(2 * M_PI * 1000 * i / FS), y = lp.tick(x);
        if (i > 24000) { e_in += x * x; e_out += y * y; }
    }
    check(std::fabs(10 * std::log10(e_out / e_in) + 3.0) < 0.3, "LowPass1 1 kHz: -3 dB at 1 kHz", 10 * std::log10(e_out / e_in));

    os::Svf s;
    s.set(1000, 0.0f, FS);
    double el = 0, eh = 0;
    for (int i = 0; i < 48000; i++) {
        float x = (float)std::sin(2 * M_PI * 100 * i / FS);
        s.tick(x);
        if (i > 24000) { el += s.low * s.low; eh += s.high * s.high; }
    }
    check(el > 1000 * eh, "Svf: a 100 Hz tone through the low output, not the high", 10 * std::log10(el / (eh + 1e-30)));

    bool ok = true;
    for (os::Wave w : {os::Wave::Sine, os::Wave::Triangle, os::Wave::Square, os::Wave::Saw}) {
        os::Lfo l;
        l.wave = w;
        float mn = 9, mx = -9;
        for (int b2 = 0; b2 < 3000; b2++) { l.block(3.0f, N, FS); for (int i = 0; i < N; i++) { float v = l.next(); mn = std::fmin(mn, v); mx = std::fmax(mx, v); } }
        ok = ok && mn >= -1.0001f && mx <= 1.0001f && mn < -0.9f && mx > 0.9f;
    }
    check(ok, "Lfo: every wave spans -1..1", 0);

    os::Host h = host();
    os::Ring r;
    r.init(h, 100);
    for (int i = 0; i < 128; i++) r.push((float)i);                /* a ramp: every read is exact */
    check(r.mask == 127 && r.read(10.25f) == 117.75f && std::fabs(r.cubic(10.25f) - 117.75f) < 1e-4f && r.at(1) == 127.0f,
          "Ring: power of two, linear and cubic reads", r.cubic(10.25f));
}

int main()
{
    core_checks();
    block_checks();
    chorus_null();
    delay_null();
    drive_null();
    slot_null();
    readme_check();
    printf("%s\n", fails ? "FAILED" : "all ok");
    return fails ? 1 : 0;
}
