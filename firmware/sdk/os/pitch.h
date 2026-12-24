/* Open Stomp effect SDK: two read heads crossfading through a delay line, half a turn apart, each faded in and out
 * by a triangle window so the jumps are never heard. The building block of pitch shifting (Shifter) and of reverse
 * delays (read the line backwards with Heads directly). Below them, PolyShift: a pitch shifter for whole chords and
 * any interval, for drop tuning, octaves, harmonies and whammy effects.
 *
 *   os::Shifter up;  up.set(os::exp2(1 / 12.0f));  ...  line.push(x); y = up.tick(line);   // a semitone up */
#pragma once
#include "delay.h"
#include "filters.h"

namespace os {

struct Heads {
    float p = 0.0f;                                                /* the first head's place in its turn, 0..1 */
    void advance(float inc) { p += inc; if (p >= 1.0f) p -= 1.0f; }
    float second() const { return p + 0.5f >= 1.0f ? p - 0.5f : p + 0.5f; }
    static float window(float q) { float t = 2.0f * q - 1.0f; return 1.0f - (t < 0.0f ? -t : t); }   /* 0 at the ends */
};

/* pitch by ratio over a window of w samples (1024: 21 ms; longer is steadier but smears attacks). The line must
 * hold w + 4 samples.
 * Good for detuning and small intervals. The pitch wavers by up to fs (ratio - 1) / w Hz, depending on the input:
 * while the heads crossfade their phases slide past each other. That is 0.3 Hz at Detune's 10 cents but 47 Hz at
 * an octave up, so an octave effect needs heads aligned at each splice: PolyShift. */
struct Shifter {
    Heads h;
    float w = 1024.0f, inc = 0.0f;
    bool up = true;
    void set(float ratio, float window = 1024.0f)
    {
        w = window;
        if (ratio != 1.0f) up = ratio > 1.0f;                     /* (at exactly 1 the heads stand still: keep the side) */
        inc = (up ? ratio - 1.0f : 1.0f - ratio) / w;
    }
    float tick(const Ring &r)
    {
        h.advance(inc);
        float p = h.p, q = h.second();
        float dp = up ? 2.0f + w * (1.0f - p) : 2.0f + w * p, dq = up ? 2.0f + w * (1.0f - q) : 2.0f + w * q;
        return r.read(dp) * Heads::window(p) + r.read(dq) * Heads::window(q);
    }
};

/* ---- PolyShift ----------------------------------------------------------------------------------------------
 * Chords and single notes moved by any ratio, two octaves either way, without the waver of Shifter:
 *
 *   os::PolyShift ps;
 *   init():  ps.init(h, fs());                       (5,120 floats)
 *   block(): ps.set(os::exp2(semitones / 12.0f));    run(): ps.run(x, y, n);    reset(): ps.reset();
 *
 * One read head moves through the last 85 ms at the ratio. Before it gets too near the newest sample (a shift up) or
 * too far behind it (down), it jumps, and:
 *   where to     every jump of 256 .. 1,696 samples is tried (longer ones for big shifts up): the last 21 ms before
 *                the head against the same stretch at each jump (normalised correlation), first in steps of 8 on a
 *                copy low-passed at 2 kHz, then sample by sample around the best. A long search finds a place where
 *                a whole chord lines up, not just one string. The work is spread over several blocks
 *   the fade     up to 20 ms, long enough to be a swell between two alike sounds, its level kept by how alike they are
 *   picks        shifting down, a new note makes the head jump to the newest sound at once (the pick hides it): a note
 *                comes out about 1 ms after it is played, not up to 35 ms, and nothing needs splicing for a while
 *                after it (0.3 s at a whole step down)
 * A shift up has no such way out: its head must start behind (it catches up), so it is 5 to 45 ms late, about 14
 * on average. Compared with an FFT (phase vocoder, 2048 points) on strings and chords of known pitch, it is as close
 * to the right sound at small shifts and closer on chords, without the FFT's 40 ms (tests/pitch_check.py). */
struct PolyShift {
    static constexpr uint32_t LEN = 4096;                          /* the line */
    static constexpr int DEC = 8, DLEN = LEN / DEC;                /* the search's copy: every 8th sample */
    static constexpr int PTS = 128;                                /* points compared: 1,024 samples */
    static constexpr int SPAN = 1440;                              /* the range of jumps tried */

    bool init(Host &h, float fs_)
    {
        fs = fs_;
        dec = h.alloc(2 * DLEN);
        lp.lowpass(2000.0f, 0.7071f, fs);
        return line.init(h, LEN) && dec;
    }
    void reset()
    {
        line.clear(); line.w = 0;
        for (int i = 0; i < 2 * DLEN; i++) dec[i] = 0.0f;
        lp.reset(); aa.reset(); aa2.reset();
        t = 0; g = 0.0f; state = IDLE; fast = slow = last = 0.0f; hold = since = 0; pick = false;
        d = r > 1.0f ? (float)(l_min + SPAN / 2) : D_NEW;
    }
    /* the ratio for the next run (0.25 .. 4): once a block; it may move */
    void set(float ratio)
    {
        r = ratio < 0.25f ? 0.25f : ratio > 4.0f ? 4.0f : ratio;
        float hz = r > 1.0f ? 18000.0f / r : 18000.0f;             /* what a shift up would fold down goes first */
        if (abs(hz - aa_hz) > 50.0f) { aa.lowpass(hz, 0.5412f, fs); aa2.lowpass(hz, 1.3066f, fs); aa_hz = hz; }
        float dr = abs(r - 1.0f);
        big = dr >= 0.5f;                                          /* (little time between jumps: a quicker search) */
        lead = big ? 224 : 512;
        fade_len = dr * 960.0f > 192.0f ? (int)(192.0f / dr) : 960;
        if (fade_len < 64) fade_len = 64;
        /* the shortest jump: two in a row must leave room for the fade and the next search */
        l_min = (int)(dr * (float)(lead + fade_len + 48)) + 64;
        if (l_min < 256) l_min = 256;
        d_splice = r >= 1.0f ? 8.0f + dr * (float)fade_len : (float)(l_min + SPAN + 16) + dr * (float)lead;
    }
    void run(const float *x, float *y, int n)
    {
        if (r != 1.0f) search();
        const float step = 1.0f - r;
        for (int i = 0; i < n; i++) {
            float v = aa2.tick(aa.tick(x[i]));
            line.push(v);
            float a = lp.tick(v);
            if ((t & 7u) == 0) { uint32_t k = (t >> 3) & (DLEN - 1); dec[k] = a; dec[k + DLEN] = a; }
            t++;
            d += step; d_old += step;
            onset(x[i]);
            if (r != 1.0f || pick) jump_if_due();
            d = clamp_d(d);
            float s = line.cubic(d);
            if (g > 0.0f) {                                        /* the old head's share, 1 -> 0 */
                float w = g * g * (3.0f - 2.0f * g), u = 1.0f - w;
                s = (s * u + line.cubic(clamp_d(d_old)) * w) / os::sqrt(u * u + w * w + 2.0f * u * w * alike);
                g -= g_step;
            }
            y[i] = s;
        }
    }
    float delay() const { return d; }                              /* how far behind it plays now (samples) */

private:
    static constexpr float D_NEW = 60.0f;                          /* where a pick sends the head */
    static float clamp_d(float v) { return v < 4.0f ? 4.0f : v > (float)(LEN - 8) ? (float)(LEN - 8) : v; }
    float at(uint32_t p) const { return line.b[p & line.mask]; }   /* the sample at p (in samples written: p < t) */
    const float *before(uint32_t p) const { return dec + (((p >> 3) - PTS) & (DLEN - 1)); }   /* PTS before p */
    uint32_t place(int l) const { return r > 1.0f ? p_ref - (uint32_t)l : p_ref + (uint32_t)l; }

    void splice(float jump, float rho, int len)
    {
        d_old = d; d += jump;
        g = 1.0f; g_step = 1.0f / (float)len; alike = rho;
        state = IDLE;
    }
    void jump_if_due()
    {
        if (pick && since >= 40) {                                 /* (the pick is in the line by now) */
            if (g > 0.0f) { if (g_step < 1.0f / 48.0f) g_step = 1.0f / 48.0f; return; }   /* a fade: ended first */
            pick = false;
            if (r <= 1.0f && d > 200.0f) { splice(D_NEW - d, 0.0f, soft ? 240 : 96); return; }
        }
        if (g > 0.0f || r == 1.0f) return;
        float l = (float)(state == IDLE ? l_min + SPAN / 2 : best), rho = state == IDLE || best_rho < 0.0f ? 0.0f : best_rho;
        if (r > 1.0f ? d <= d_splice : d >= d_splice) splice(r > 1.0f ? l : -l, rho, fade_len);
    }
    /* a pick: the power of the signal's slope over twice what it was, at most every 50 ms (tuned on recorded guitar and
     * bass: it catches nearly every separate note, about 70 % of fast legato ones). A soft one gets a longer fade: it
     * may not be a pick */
    void onset(float x)
    {
        float v = x - last;
        last = x;
        v *= v;
        float was = slow;
        fast += (v - fast) * (v > fast ? 0.05f : 0.001f);
        slow += (fast - slow) * (fast > slow ? 0.0006f : 0.002f);
        since++;
        if (hold > 0) hold--;
        else if (fast > 2.0f * was && fast > 1.0e-8f) { pick = true; soft = fast < 6.0f * was; since = 0; hold = 2400; }
    }
    /* the search for the next jump: some of it each block, from `lead` samples before it is due */
    void search()
    {
        bool up = r > 1.0f;
        if (state != IDLE && up != was_up) state = IDLE;
        if (state == IDLE) {
            if (g > 0.0f || pick || (up ? d - d_splice : d_splice - d) > abs(r - 1.0f) * (float)lead) return;
            p_ref = (t - (uint32_t)d) & ~7u;
            if (!up && t - p_ref < (uint32_t)(l_min + SPAN + DEC)) return;   /* (the ratio just moved) */
            was_up = up;
            best = (l_min + SPAN / 2) & ~7; best_sc = -9.0f; best_rho = 0.0f;
            const float *a = before(p_ref);
            e_ref = 1.0e-12f;
            for (int j = 0; j < PTS; j += big ? 2 : 1) e_ref += a[j] * a[j];
            cand = (l_min + 7) & ~7; cand_end = cand + SPAN - DEC;
            state = e_ref < 1.0e-7f ? READY : COARSE;              /* (silence: any jump will do) */
            return;
        }
        if (state == COARSE) {
            const float *a = before(p_ref);
            for (int k = 0; k < (big ? 45 : 15) && cand <= cand_end; k++, cand += DEC) {
                const float *c = before(place(cand));
                float x, e;
                if (big) dot<2>(a, c, x, e); else dot<1>(a, c, x, e);
                consider(x, e);
            }
            if (cand > cand_end) {
                state = FINE;
                cand = best - (DEC - 1); cand_end = best + (DEC - 1);
                if (cand < l_min) cand = l_min;
                best_sc = -9.0f;
                e_ref = 1.0e-12f;
                for (int j = 0; j < PTS; j++) { fine[j] = at(p_ref - (uint32_t)(DEC * (PTS - j))); e_ref += fine[j] * fine[j]; }
            }
            return;
        }
        if (state == FINE) {
            for (int k = 0; k < 8 && cand <= cand_end; k++, cand++) {
                float c[PTS], x, e;
                uint32_t q = place(cand) - (uint32_t)(DEC * PTS);
                for (int j = 0; j < PTS; j++) c[j] = at(q + (uint32_t)(DEC * j));
                dot<1>(fine, c, x, e);
                consider(x, e);
            }
            if (cand > cand_end) state = READY;
        }
    }
    template <int ST> static void dot(const float *a, const float *b, float &x, float &e)   /* (four sums: the work overlaps) */
    {
        float x0 = 0, x1 = 0, x2 = 0, x3 = 0, e0 = 0, e1 = 0;
        for (int j = 0; j < PTS; j += 4 * ST) {                    /* (ST 2: every other point) */
            float b0 = b[j], b1 = b[j + ST], b2 = b[j + 2 * ST], b3 = b[j + 3 * ST];
            x0 += a[j] * b0; x1 += a[j + ST] * b1; x2 += a[j + 2 * ST] * b2; x3 += a[j + 3 * ST] * b3;
            e0 += b0 * b0 + b2 * b2; e1 += b1 * b1 + b3 * b3;
        }
        x = (x0 + x1) + (x2 + x3); e = e0 + e1 + 1.0e-12f;
    }
    void consider(float x, float e)                                /* (the latest place wins only if about as good) */
    {
        float rho = x / os::sqrt(e * e_ref);
        int late = r > 1.0f ? cand - l_min : l_min + SPAN - cand;
        float sc = rho - 0.03f * (float)late * (1.0f / (float)SPAN);
        if (sc > best_sc) { best_sc = sc; best_rho = rho; best = cand; }
    }

    Ring line;
    float *dec = nullptr;
    Biquad lp, aa, aa2;
    float fs = 48000.0f, aa_hz = 0.0f;
    uint32_t t = 0;                                                /* samples written */
    float r = 1.0f, d = D_NEW, d_old = 0.0f;                       /* the heads: samples behind */
    float g = 0.0f, g_step = 0.0f, alike = 0.0f;                   /* the fade */
    float d_splice = 2000.0f;
    int l_min = 256, lead = 384, fade_len = 960;
    enum { IDLE, COARSE, FINE, READY } state = IDLE;
    bool was_up = false, pick = false, soft = false, big = false;
    uint32_t p_ref = 0;
    int cand = 0, cand_end = 0, best = 256;
    float best_sc = 0.0f, best_rho = 0.0f, e_ref = 0.0f, fine[PTS] = {};
    float fast = 0.0f, slow = 0.0f, last = 0.0f;                   /* the picks */
    int hold = 0, since = 0;
};

} // namespace os
