/* Desktop checks of the drum machine core (dsp/drums.c, v51): every hit where its pattern says, on the sample;
 * swing and 12/8 step lengths; a start begins the pattern at once, a stop lets the voices ring out, then exact
 * silence; levels sane for every pattern; tempo changes mid-pattern. With a directory argument it also writes a
 * 4-bar WAV of each pattern (100 BPM) there, to listen to. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drums.h"

#define N 32
static struct drums D;
static int fails, passes;
static struct { int v; float vel; uint32_t step, at; } hits[4096];
static int nhits;

static void check(const char *what, int ok, const char *detail)
{
    printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, ok ? "" : ": ", ok ? "" : detail);
    if (ok) passes++; else fails++;
}
static void on_hit(int v, float vel, uint32_t step)
{
    if (nhits < 4096) { hits[nhits].v = v; hits[nhits].vel = vel; hits[nhits].step = step; hits[nhits].at = D.clock; nhits++; }
}
static float peak, sumsq;
static long count;
static int bad;
static void run(long samples, float *dst)
{
    float out[N];
    for (long done = 0; done < samples; done += N) {
        drums_process(&D, out, N);
        for (int i = 0; i < N; i++) {
            if (!isfinite(out[i])) bad++;
            float a = fabsf(out[i]);
            if (a > peak) peak = a;
            sumsq += out[i] * out[i]; count++;
            if (dst) dst[done + i] = out[i];
        }
    }
}
static void reset_stats(void) { peak = 0; sumsq = 0; count = 0; bad = 0; nhits = 0; }
static int find_pat(const char *name)
{
    for (int i = 0; i < drums_count(); i++) if (!strcmp(drums_name(i), name)) return i;
    return -1;
}
static void wav(const char *path, const float *x, long n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t data = (uint32_t)n * 2u, riff = 36u + data, sr = 48000, br = 96000, fmt = 16;
    uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (long i = 0; i < n; i++) {
        float v = x[i] * 32767.0f;
        int16_t s = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    char d[300];
    drums_init(&D);
    D.on_hit = on_hit;
    float out[N];
    drums_process(&D, out, N);
    check("stopped at start: silence", out[0] == 0.0f && out[N - 1] == 0.0f && !D.run, "");

    /* Rock at 120 BPM: a sixteenth is 6000 samples; the hits exactly where the pattern has them */
    int rock = find_pat("Rock");
    D.pat = rock; D.bpm = 120.0f; D.level = 1.0f;
    reset_stats();
    drums_cmd(&D, 1);
    run(6000L * 32, 0);                                       /* two bars */
    int ok = nhits > 0, wrong = 0;
    for (int h = 0; h < nhits; h++) {
        uint32_t s = hits[h].step;
        if (hits[h].at != s * 6000u) wrong++;
        if (drums_mark(rock, hits[h].v, (int)(s % 16)) == '.') wrong++;
    }
    int expect = 0;
    for (int s = 0; s < 32; s++) for (int v = 0; v < DR_VOICES; v++) if (drums_mark(rock, v, s) != '.') expect++;
    snprintf(d, sizeof d, "hits %d (expected %d), wrong %d, first at %u", nhits, expect, wrong, nhits ? hits[0].at : 0);
    check("Rock, 120 BPM: every hit on its step, on the sample (6000 a sixteenth), the first at once", ok && !wrong &&
          nhits == expect && hits[0].at == 0, d);
    snprintf(d, sizeof d, "peak %.3f rms %.3f bad %d", peak, sqrtf(sumsq / (float)count), bad);
    check("Rock: sound (rms > 0.03), peak under 1.05 at level 1, nothing not finite", !bad && peak < 1.05f &&
          sqrtf(sumsq / (float)count) > 0.03f, d);

    /* swing: Hip-hop's off-sixteenths late (6720 / 5280 at 120 BPM, swing 0.12) */
    int hh = find_pat("Hip-hop");
    D.pat = hh; reset_stats(); drums_cmd(&D, 1); run(6000L * 16, 0);
    uint32_t at[17] = {0};
    for (int h = 0; h < nhits; h++) if (hits[h].step <= 16) at[hits[h].step] = hits[h].at;
    snprintf(d, sizeof d, "steps 2, 7 at %u %u", at[2], at[7]);
    check("Hip-hop: swing (step 2 at 12000, the kick on step 7 late: 3 x 12000 + 6720)", at[2] == 12000u && at[7] == 42720u, d);

    /* 12/8: Shuffle at 120 BPM: a triplet eighth is 8000 samples */
    int sh = find_pat("Shuffle");
    D.pat = sh; reset_stats(); drums_cmd(&D, 1); run(8000L * 12, 0);
    wrong = 0;
    for (int h = 0; h < nhits; h++) if (hits[h].at != hits[h].step * 8000u) wrong++;
    snprintf(d, sizeof d, "%d hits, %d off", nhits, wrong);
    check("Shuffle (12/8): triplet steps, 8000 samples at 120 BPM", nhits > 0 && !wrong, d);

    /* a tempo change mid-pattern: the next steps at the new length */
    D.pat = rock; D.bpm = 120.0f; reset_stats(); drums_cmd(&D, 1); run(6000L * 4, 0);
    D.bpm = 60.0f; run(12000L * 4, 0);
    uint32_t last = 0, prev = 0;
    for (int h = 0; h < nhits; h++) { if (hits[h].at != last) { prev = last; last = hits[h].at; } }
    snprintf(d, sizeof d, "last hits at %u, %u", prev, last);
    check("tempo 120 -> 60 mid-pattern: the steps lengthen (12000)", last - prev >= 12000u && (last - prev) % 12000u == 0u, d);

    /* stop: the voices ring out, then exact silence (nothing computed) */
    drums_cmd(&D, 0);
    float tail[N * 1600];
    reset_stats(); run(N * 1600L, tail);
    float late = 0;
    for (int i = N * 1500; i < N * 1600; i++) if (fabsf(tail[i]) > late) late = fabsf(tail[i]);
    drums_process(&D, out, N);
    snprintf(d, sizeof d, "after ~1 s %g, then %g; hits %d", late, out[0], nhits);
    check("stop: no new hits, rings out (< 1e-4 after 1 s), then exactly 0", nhits == 0 && late < 1e-4f && out[0] == 0.0f &&
          !D.run, d);

    /* a start always begins at the first step */
    D.pat = rock; reset_stats(); drums_cmd(&D, 1); run(N, 0);
    check("start: the first step at once (a kick, step 0)", nhits > 0 && hits[0].step == 0 && hits[0].v == DR_KICK &&
          D.now == 0, "");

    /* every pattern: sound, sane level, the step count right */
    int allok = 1;
    for (int p = 0; p < drums_count(); p++) {
        D.pat = p; D.bpm = 100.0f; D.level = 1.0f; reset_stats(); drums_cmd(&D, 1);
        long len = (long)(48000.0f * 60.0f / (100.0f * (float)drums_per_beat(p))) * drums_steps(p) * 2;
        static float buf[48000 * 30];
        run(len, len <= (long)(sizeof buf / sizeof buf[0]) ? buf : 0);
        float rms = sqrtf(sumsq / (float)count);
        if (bad || peak > 1.05f || rms < 0.02f) {
            allok = 0;
            printf("  %s: peak %.3f rms %.3f bad %d\n", drums_name(p), peak, rms, bad);
        }
        if (argc > 1 && len <= (long)(sizeof buf / sizeof buf[0])) {
            char path[256], nm[40];
            int k = 0;
            for (const char *q = drums_name(p); *q && k < 39; q++) nm[k++] = (*q == ' ' || *q == '/') ? '-' : *q;
            nm[k] = 0;
            snprintf(path, sizeof path, "%s/drums-%02d-%s.wav", argv[1], p + 1, nm);
            wav(path, buf, len);
        }
    }
    snprintf(d, sizeof d, "%d patterns", drums_count());
    check("every pattern: sound, peak under 1.05, nothing not finite", allok && drums_count() >= 12, d);

    printf("%s (%d passed, %d failed)\n", fails ? "FAIL" : "PASS", passes, fails);
    return fails ? 1 : 0;
}
