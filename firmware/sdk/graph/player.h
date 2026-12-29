/* Effect Builder: plays a program (graph/program.h). An os::Instance like any SDK effect, so os::Slot gives it On / Off,
 * tails and restarts. Boxes run one after another, a block at a time. */
#pragma once
#include "program.h"
#include "../os/osfx.h"
#include "../os/oversample.h"

namespace graph {
using namespace os;

/* ---- each box's state (all zero: silence) ------------------------------------------------------------------- */
struct Line {                                                      /* a delay line that is emptied without clearing */
    float *b; int len, w, filled;
    void push(float x) { b[w] = x; if (++w >= len) w = 0; if (filled < len) filled++; }
    float at(int d) const { if (d > filled) return 0.0f; int i = w - d; if (i < 0) i += len; return b[i]; }
    float read(float d) const { int i = (int)d; float a = at(i); return a + (at(i + 1) - a) * (d - (float)i); }
};
struct DelayS { Line line; float d; LowPass1 tone; float fb; };
struct PhaserS { float z[8], last, a, fb; };
struct PitchS { Ring line; Shifter s; };
struct FilterS { float ic1, ic2, a1, a2, a3, k; };
struct DriveS { Oversample4 os; DcBlock dc; float g, level; };
struct CrushS { float held, count; };
struct ReverbS { DelayLine pre, diff[4]; Fdn<8, 0b00100001> fdn; Lfo w1, w2; };
struct ValueS { float v; };                                        /* the last block's value, to slide from */

class Player final : public Instance {
public:
    static const Program *prog;
    static Info info_;

    static Instance *make(void *mem, Host &h)
    {
        Player *p = new (mem) Player();
        return p->start(h) ? p : nullptr;
    }
    const Info &info() const override { return info_; }
    int knob_count() const override { return P.nknobs; }
    const Knob *knob(int) const override { return nullptr; }

    bool start(Host &h)
    {
        fs_ = h.fs;
        if (P.magic != MAGIC || P.version != VERSION || P.nops > MAX_OPS || P.nbufs < 3 || P.nbufs > MAX_BUFS ||
            P.ncells > MAX_CELLS || P.nknobs > MAX_KNOBS || P.nknobs > P.ncells || P.out_l >= P.nbufs || P.out_r >= P.nbufs)
            return false;
        bufs_ = h.alloc((uint32_t)P.nbufs * BUF);
        for (int i = 0; i < P.nops; i++) {
            const Op &o = P.op[i];
            if (o.type >= (uint8_t)Type::Count || o.in[0] >= P.nbufs || o.in[1] >= P.nbufs || o.in[2] >= P.nbufs || o.in[3] >= P.nbufs)
                return false;
            const bool control = o.type >= (uint8_t)Type::Lfo && o.type <= (uint8_t)Type::Math;
            if (control ? o.out[0] < P.nknobs || o.out[0] >= P.ncells : (o.type != (uint8_t)Type::DelayWrite && o.out[0] < 3) ||
                                                                        o.out[0] >= P.nbufs || o.out[1] >= P.nbufs)
                return false;
            for (const Param &q : o.p) if (q.cell != CONST && q.cell >= P.ncells) return false;
            if (o.type == (uint8_t)Type::DelayWrite && (o.ref >= i || P.op[o.ref].type != (uint8_t)Type::DelayRead)) return false;
            bytes_[i] = state_size((Type)o.type);
            st_[i] = bytes_[i] ? h.alloc((bytes_[i] + 3) / 4) : nullptr;
            mem_[i] = is_delay(o) ? h.alloc(o.mem + 4) : nullptr;
            if ((Type)o.type == Type::Reverb && st_[i]) {
                ReverbS &s = state<ReverbS>(i);
                s.pre.init(h, 2400);
                for (int j = 0; j < 4; j++) s.diff[j].init(h, DIFF[j]);
                s.fdn.init(h, LINES, 24);
            }
            if ((Type)o.type == Type::Pitch && st_[i]) state<PitchS>(i).line.init(h, 2048);
        }
        if (h.failed()) return false;
        restart();
        return true;
    }
    bool restart() override                                        /* back to silence, without clearing long lines */
    {
        first_ = true;
        for (uint32_t i = 0; i < (uint32_t)P.nbufs * BUF; i++) bufs_[i] = 0.0f;
        for (int i = 0; i < P.nops; i++) {
            const Op &o = P.op[i];
            const Type t = (Type)o.type;
            if (t == Type::Reverb) {
                ReverbS &s = state<ReverbS>(i);
                s.pre.clear();
                for (DelayLine &d : s.diff) d.clear();
                for (int j = 0; j < 8; j++) { s.fdn.line[j].clear(); s.fdn.z[j] = 0.0f; }
                s.w1.ph = 0.0f; s.w2.ph = 0.37f;
                s.fdn.damp = 1.0f;
            } else if (t == Type::Pitch) {
                PitchS &s = state<PitchS>(i);
                s.line.clear(); s.line.w = 0;
                s.s = Shifter();
            } else if (st_[i]) {
                __builtin_memset(st_[i], 0, bytes_[i]);
                if (is_delay(o)) { DelayS &s = state<DelayS>(i); s.line.b = mem_[i]; s.line.len = (int)o.mem + 4; }
                if (t == Type::Drive) { DriveS &s = state<DriveS>(i); s.os.init(); s.dc = DcBlock(); }
                if (t == Type::Envelope || t == Type::Compressor) state<os::Envelope>(i) = os::Envelope();
                if (t == Type::Gate) state<os::Gate>(i) = os::Gate();
            }
        }
        return true;
    }

    void render(const float *x, float *y, int n, const float *kn, float k, Frame &m) override { go(x, nullptr, y, nullptr, n, kn, k, m); }
    void render2(const float *xl, const float *xr, float *yl, float *yr, int n, const float *kn, float k, Frame &m) override
    {
        go(xl, xr, yl, yr, n, kn, k, m);
    }

private:
    static constexpr int BUF = 64;
    static constexpr int LINES[8] = {1601, 1867, 2053, 2251, 2399, 2617, 2789, 3011}, DIFF[4] = {229, 173, 613, 449};
    const Program &P = *prog;
    float *bufs_ = nullptr, *st_[MAX_OPS] = {}, *mem_[MAX_OPS] = {};
    uint32_t bytes_[MAX_OPS] = {};
    float cell_[MAX_CELLS] = {}, fs_ = 48000.0f, inv_ = 1.0f / 32.0f, bpm_ = 120.0f;
    int n_ = 32;
    bool first_ = true;

    template <class T> T &state(int i) { return *reinterpret_cast<T *>(st_[i]); }
    float *buf(int i) { return bufs_ + i * BUF; }
    static bool is_delay(const Op &o) { return o.type == (uint8_t)Type::Delay || o.type == (uint8_t)Type::DelayRead; }

    static uint32_t state_size(Type t)
    {
        switch (t) {
        case Type::Lfo: case Type::Oscillator: case Type::Gain: case Type::Level: case Type::Mix: return sizeof(ValueS);
        case Type::Pan: return 2 * sizeof(ValueS);
        case Type::Envelope: case Type::Compressor: return sizeof(os::Envelope);
        case Type::Gate: return sizeof(os::Gate);
        case Type::Drive: return sizeof(DriveS);
        case Type::Crush: return sizeof(CrushS);
        case Type::Filter: return sizeof(FilterS);
        case Type::Eq: return sizeof(Biquad);
        case Type::Phaser: return sizeof(PhaserS);
        case Type::Pitch: return sizeof(PitchS);
        case Type::Reverb: return sizeof(ReverbS);
        case Type::Delay: case Type::DelayRead: return sizeof(DelayS);
        default: return 0;
        }
    }
    float val(const Param &q) const
    {
        if (q.cell == CONST) return q.lo;
        float c = cell_[q.cell];
        return q.log ? exp_map(c, q.lo, q.hi) : lin(c, q.lo, q.hi);
    }
    /* from the last block's value to v, over the block (the first block: at v already) */
    struct Slide { float a, d; float next() { return a += d; } };
    Slide slide(float &last, float v) const
    {
        float from = first_ ? v : last;
        last = v;
        return {from, (v - from) * inv_};
    }
    float hz(const Op &o) const { return o.sync ? 1000.0f / note_ms(bpm_, (Note)(o.sync - 1)) : val(o.p[0]); }

    void go(const float *xl, const float *xr, float *yl, float *yr, int n, const float *kn, float k, Frame &m)
    {
        if (n < 1) return;
        if (n > MAX_BLOCK) n = MAX_BLOCK;
        n_ = n; inv_ = 1.0f / (float)n; bpm_ = m.bpm;
        for (int i = 0; i < P.nknobs; i++) {
            const KnobRange &r = P.knob[i];
            float v = clamp(kn[i], r.lo, r.hi), t = r.log ? os::log2(v / r.lo) / os::log2(r.hi / r.lo) : (v - r.lo) / (r.hi - r.lo);
            cell_[i] = first_ ? t : cell_[i] + (t - cell_[i]) * k;
        }
        /* what goes in: a delay or reverb is fed less and less when it is switched off (os::Slot) */
        float *l = buf(1), *r = buf(2);
        const float a0 = m.a0, da = (m.a1 - m.a0) * inv_;
        for (int i = 0; i < n; i++) {
            float g = P.ring_out ? a0 + da * (float)(i + 1) : 1.0f, a = xl[i], b = xr ? xr[i] : a;
            l[i] = (P.mix_in ? 0.5f * (a + b) : a) * g;
            r[i] = b * g;
        }
        for (int i = 0; i < P.nops; i++) run(i, P.op[i]);
        first_ = false;
        const float *wl = buf(P.out_l), *wr = buf(P.out_r);
        float pk = 0.0f;
        for (int i = 0; i < n; i++) {
            float dl = xl[i], dr = xr ? xr[i] : 0.0f, a = a0 + da * (float)(i + 1);
            pk = __builtin_fmaxf(pk, __builtin_fmaxf(os::abs(wl[i]), os::abs(wr[i])));
            yl[i] = P.ring_out ? dl + wl[i] : dl + (wl[i] - dl) * a;
            if (yr) yr[i] = P.ring_out ? dr + wr[i] : dr + (wr[i] - dr) * a;
        }
        m.peak_out = pk;
    }

    void run(int i, const Op &o)
    {
        const int n = n_;
        const float *x = buf(o.in[0]), *x2 = buf(o.in[1]);
        float *y = buf(o.out[0]), *y2 = buf(o.out[1]);
        switch ((Type)o.type) {
        case Type::Lfo: {
            float &ph = state<ValueS>(i).v;
            ph += hz(o) * (float)n / fs_;
            ph -= (float)(int)ph;
            cell_[o.out[0]] = 0.5f + 0.5f * os::Lfo::shape((Wave)o.mode, ph);
            break;
        }
        case Type::Envelope: {
            os::Envelope &e = state<os::Envelope>(i);
            e.set(val(o.p[1]), val(o.p[2]), fs_);
            for (int j = 0; j < n; j++) e.tick(x[j]);
            cell_[o.out[0]] = clamp(e.env * db_to_gain(val(o.p[0])), 0.0f, 1.0f);
            break;
        }
        case Type::Math: {
            float a = val(o.p[0]), b = val(o.p[1]), v = o.mode == 0 ? a * b : o.mode == 1 ? a + b : a + (b - a) * val(o.p[2]);
            cell_[o.out[0]] = clamp(v, 0.0f, 1.0f);
            break;
        }
        case Type::Gain: {
            float db = val(o.p[0]);
            Slide g = slide(state<ValueS>(i).v, db <= -60.0f ? 0.0f : db_to_gain(db));
            for (int j = 0; j < n; j++) y[j] = x[j] * g.next();
            break;
        }
        case Type::Level: {
            Slide g = slide(state<ValueS>(i).v, val(o.p[0]));
            for (int j = 0; j < n; j++) y[j] = x[j] * g.next();
            break;
        }
        case Type::Mix: {
            Slide g = slide(state<ValueS>(i).v, val(o.p[0]));
            for (int j = 0; j < n; j++) y[j] = x[j] + (x2[j] - x[j]) * g.next();
            break;
        }
        case Type::Add: {
            const float *x3 = buf(o.in[2]), *x4 = buf(o.in[3]);
            for (int j = 0; j < n; j++) y[j] = x[j] + x2[j] + x3[j] + x4[j];
            break;
        }
        case Type::Multiply:
            for (int j = 0; j < n; j++) y[j] = x[j] * x2[j];
            break;
        case Type::Pan: {                                          /* equal power, 0 dB in the middle */
            float p = val(o.p[0]);
            ValueS *s = &state<ValueS>(i);
            Slide l = slide(s[0].v, 1.41421356f * os::cos(0.5f * pi * p)), r = slide(s[1].v, 1.41421356f * os::sin(0.5f * pi * p));
            for (int j = 0; j < n; j++) { float v = x[j]; y[j] = v * l.next(); y2[j] = v * r.next(); }
            break;
        }
        case Type::Oscillator: {
            float &ph = state<ValueS>(i).v, inc = val(o.p[0]) / fs_;
            for (int j = 0; j < n; j++) {
                ph += inc;
                if (ph >= 1.0f) ph -= 1.0f;
                y[j] = os::Lfo::shape((Wave)o.mode, ph);
            }
            break;
        }
        case Type::Drive: drive(state<DriveS>(i), o, x, y); break;
        case Type::Crush: {
            CrushS &s = state<CrushS>(i);
            float q = os::exp2(val(o.p[0]) - 1.0f), step = val(o.p[1]) / fs_, iq = 1.0f / q;
            for (int j = 0; j < n; j++) {
                s.count += step;
                if (s.count >= 1.0f) { s.count -= 1.0f; if (s.count > 1.0f) s.count = 0.0f; s.held = __builtin_floorf(x[j] * q + 0.5f) * iq; }
                y[j] = s.held;
            }
            break;
        }
        case Type::Filter: filter(state<FilterS>(i), o, x, y); break;
        case Type::Eq: {
            Biquad &b = state<Biquad>(i);
            float f = val(o.p[0]), g = val(o.p[1]);
            if (o.mode == 0) b.peak(f, val(o.p[2]), g, fs_);
            else if (o.mode == 1) b.low_shelf(f, g, fs_);
            else b.high_shelf(f, g, fs_);
            for (int j = 0; j < n; j++) y[j] = b.tick(x[j]);
            break;
        }
        case Type::Phaser: {
            PhaserS &s = state<PhaserS>(i);
            Slide a = slide(s.a, Allpass1::coef(val(o.p[0]), fs_)), fb = slide(s.fb, val(o.p[1]));
            const int stages = 2 + 2 * (o.mode & 3);
            for (int j = 0; j < n; j++) {
                float c = a.next(), v = x[j] + sat(s.last * fb.next());
                for (int q = 0; q < stages; q++) { float w = c * v + s.z[q]; s.z[q] = v - c * w; v = w; }
                s.last = v;
                y[j] = v;
            }
            break;
        }
        case Type::Pitch: {
            PitchS &s = state<PitchS>(i);
            s.s.set(os::exp2(val(o.p[0]) * (1.0f / 12.0f)));
            for (int j = 0; j < n; j++) { s.line.push(x[j]); y[j] = s.s.tick(s.line); }
            break;
        }
        case Type::Compressor: {
            os::Compressor c;
            c.set(val(o.p[0]), val(o.p[1]), 6.0f, val(o.p[2]), val(o.p[3]), 0.0f, fs_);
            os::Envelope &e = state<os::Envelope>(i);
            c.env.env = e.env;
            for (int j = 0; j < n; j++) y[j] = x[j] * c.gain(x2[j]);
            e = c.env;
            break;
        }
        case Type::Gate: {
            os::Gate &g = state<os::Gate>(i);
            g.set(val(o.p[0]), val(o.p[1]), fs_);
            for (int j = 0; j < n; j++) y[j] = x[j] * g.gain(x2[j]);
            break;
        }
        case Type::Reverb: reverb(state<ReverbS>(i), o, x, y, y2); break;
        case Type::Delay: case Type::DelayRead: delay(state<DelayS>(i), o, x, y, (Type)o.type == Type::DelayRead); break;
        case Type::DelayWrite: {                                   /* (out[0]: what the Read gave) */
            DelayS &s = state<DelayS>(o.ref);
            const float *w = buf(P.op[o.ref].out[0]);
            for (int j = 0; j < n; j++) s.line.push(sat4(x[j] + s.fb * w[j]));
            break;
        }
        default: break;
        }
    }

    static float sat4(float v) { return 4.0f * sat(0.25f * v); }   /* (loops stay finite, however they are wired) */

    __attribute__((noinline)) void delay(DelayS &s, const Op &o, const float *x, float *y, bool split)
    {
        const int n = n_;
        float want = (o.sync ? note_ms(bpm_, (Note)(o.sync - 1)) : val(o.p[0])) * 0.001f * fs_, most = (float)o.mem;
        want = clamp(want, split ? (float)MAX_BLOCK * 0.5f : 1.0f, most);
        float gap = want - s.d, lim = __builtin_fmaxf(0.5f * (float)n, 0.02f * os::abs(gap));
        /* (a jump in time bends the pitch, like tape, and doesn't click) */
        Slide d = slide(s.d, first_ ? want : s.d + clamp(gap, -lim, lim));
        s.fb = val(o.p[1]);
        s.tone.set_fast(val(o.p[2]), fs_);
        if (split) {
            for (int j = 0; j < n; j++) y[j] = s.tone.tick(s.line.read(__builtin_fmaxf(d.next() - (float)j, 1.0f)));
        } else {
            for (int j = 0; j < n; j++) {
                float dd = d.next(), v = x[j], w = s.tone.tick(s.line.read(__builtin_fmaxf(dd, 1.0f)));
                s.line.push(sat4(v + s.fb * w));
                y[j] = w;
            }
        }
    }
    __attribute__((noinline)) void filter(FilterS &s, const Op &o, const float *x, float *y)
    {
        Svf f;
        f.set(val(o.p[0]), val(o.p[1]), fs_);
        Slide a1 = slide(s.a1, f.a1), a2 = slide(s.a2, f.a2), a3 = slide(s.a3, f.a3), k = slide(s.k, f.k);
        float ic1 = s.ic1, ic2 = s.ic2;
        for (int j = 0; j < n_; j++) {
            float c1 = a1.next(), c2 = a2.next(), c3 = a3.next(), q = k.next(), in = x[j];
            float v3 = in - ic2, v1 = c1 * ic1 + c2 * v3, v2 = ic2 + c2 * ic1 + c3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            y[j] = o.mode == 0 ? v2 : o.mode == 1 ? in - q * v1 - v2 : o.mode == 2 ? q * v1 : in - q * v1;
        }
        s.ic1 = ic1; s.ic2 = ic2;
    }
    __attribute__((noinline)) void drive(DriveS &s, const Op &o, const float *x, float *y)
    {
        Slide g = slide(s.g, db_to_gain(val(o.p[0]))), lv = slide(s.level, db_to_gain(val(o.p[1])));
        for (int j = 0; j < n_; j++) y[j] = x[j] * g.next();
        const int shape = o.mode & 3;
        auto f = [shape](float v) {
            switch (shape) {
            case 0: return sat(v);
            case 1: return knee_clip(v, 0.7f);
            case 2: return asym_clip(v + 0.2f, 0.1f, 0.3f, 0.7f);
            default: return knee_clip(v * 8.0f, 0.9f) * 0.8f;
            }
        };
        if (o.mode & 4) for (int j = 0; j < n_; j++) y[j] = f(y[j]);       /* 4: without oversampling (cheap, harsher) */
        else s.os.run(y, n_, f);
        for (int j = 0; j < n_; j++) y[j] = s.dc.tick(y[j]) * lv.next();
    }
    __attribute__((noinline)) void reverb(ReverbS &s, const Op &o, const float *x, float *l, float *r)
    {
        s.fdn.decay(val(o.p[0]), fs_);
        LowPass1 lp;
        lp.set_fast(val(o.p[1]), fs_);
        s.fdn.damp = lp.a;
        const int pd = (int)clamp(val(o.p[2]) * 0.001f * fs_, 1.0f, 2399.0f);
        s.w1.block(0.6f, n_, fs_);
        s.w2.block(0.83f, n_, fs_);
        float mod[8] = {};
        for (int j = 0; j < n_; j++) {
            s.pre.in(x[j]);
            float v = s.pre.tap(pd) * 0.35f;
            for (int q = 0; q < 4; q++) v = allpass(s.diff[q], v, q < 2 ? 0.7f : 0.6f);
            mod[0] = 8.0f + 8.0f * s.w1.next();
            mod[5] = 8.0f + 8.0f * s.w2.next();
            s.fdn.tick(v, mod);
            const float *z = s.fdn.z;
            l[j] = (z[0] - z[1] + z[2] - z[3] + z[4] - z[5] + z[6] - z[7]) * 0.45f;
            r[j] = (z[0] + z[1] - z[2] - z[3] + z[4] + z[5] - z[6] - z[7]) * 0.45f;
        }
    }
};

} // namespace graph
