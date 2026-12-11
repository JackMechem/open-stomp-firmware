/* Desktop checks of the looper core (dsp/looper.c, v45): record, play, overdub layers, undo / redo, stop, clear, the
 * fades. Constant inputs make each layer recognisable in the output. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "looper.h"

#define N   32
#define CAP 40000
static int16_t A[CAP], B[CAP], BK[2400];
static struct looper L;
static float out[N], last;
static int fails, passes;
static float maxstep;                                     /* the largest jump between two output samples */

static void check(const char *what, int ok, const char *detail)
{
    printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, ok ? "" : ": ", ok ? "" : detail);
    if (ok) passes++; else fails++;
}
static void run(int blocks, float x)                        /* `blocks` blocks of input x */
{
    float in[N];
    for (int i = 0; i < N; i++) in[i] = x;
    for (int b = 0; b < blocks; b++) {
        looper_process(&L, in, out, N);
        for (int i = 0; i < N; i++) { float d = fabsf(out[i] - last); if (d > maxstep) maxstep = d; last = out[i]; }
    }
}
static float at_pos(uint32_t p, float x)                    /* run (input x) until the loop plays position p; its output */
{
    for (int guard = 0; guard < 100000; guard++) {
        uint32_t p0 = L.pos;
        float in[N];
        for (int i = 0; i < N; i++) in[i] = x;
        looper_process(&L, in, out, N);
        for (int i = 0; i < N; i++) last = out[i];
        uint32_t d = (p + L.len - p0) % L.len;
        if (d < N) return out[d];
    }
    return NAN;
}
static int near(float a, float b) { return fabsf(a - b) < 0.002f; }

int main(void)
{
    char d[200];
    looper_init(&L, A, B, CAP, BK, 2400);
    run(4, 0.3f);
    check("empty: silence, nothing recorded", L.state == LOOP_EMPTY && out[N - 1] == 0.0f, "");

    /* record 313 blocks (10016 samples) of 0.25, then play */
    looper_cmd(&L, LOOP_A); run(313, 0.25f); looper_cmd(&L, LOOP_A);
    snprintf(d, sizeof d, "state %d len %u", L.state, L.len);
    check("record, A again: plays, the loop is as long as the recording (10016)", L.state == LOOP_PLAY && L.len == 10016, d);
    float m = at_pos(5000, 0.0f);
    snprintf(d, sizeof d, "%f", m);
    check("playback: the recorded 0.25 (the input, 0 now, isn't recorded)", near(m, 0.25f), d);
    snprintf(d, sizeof d, "%d %d %f %f", A[0], A[10015], (float)A[31] / 32767, (float)A[10015 - 32] / 32767);
    check("the recording fades in over a block and out over 64 samples (no click at the loop point)",
          abs(A[0]) < 300 && A[10015] == 0 && near((float)A[31] / 32767, 0.25f) && near((float)A[10015 - 64] / 32767, 0.25f), d);

    /* overdub a whole lap of 0.125 from position ~5000: the layer counts once the lap is done */
    at_pos(5000, 0.0f); looper_cmd(&L, LOOP_A);
    run(10016 / N + 1, 0.125f); looper_cmd(&L, LOOP_A);
    float m1 = at_pos(2000, 0.0f), m2 = at_pos(8000, 0.0f);
    snprintf(d, sizeof d, "%f %f undo %d", m1, m2, L.can_undo);
    check("overdub a lap, A: plays base + layer everywhere (0.375); undo possible", near(m1, 0.375f) && near(m2, 0.375f) && L.can_undo, d);
    /* a press that begins an overdub, then held for undo: the overdub is dropped, the undo still works */
    at_pos(6000, 0.0f); looper_cmd(&L, LOOP_A); run(1500 / N, 0.3f);
    int rd1 = looper_cmd(&L, LOOP_UNDO), busy0 = looper_poll(&L, 0);
    float dropped = at_pos(6500, 0.0f);
    snprintf(d, sizeof d, "%d %d undo %d %f", rd1, busy0, L.can_undo, dropped);
    check("an overdub begun and dropped at once (a press held for undo): not heard, and the last layer can still be undone",
          rd1 == 3 && L.can_undo && near(dropped, 0.375f), d);
    int r1 = looper_cmd(&L, LOOP_UNDO); float u = at_pos(3000, 0.0f), u2 = at_pos(6500, 0.0f);
    int r2 = looper_cmd(&L, LOOP_UNDO); float rd = at_pos(3000, 0.0f);
    snprintf(d, sizeof d, "%d %f %f %d %f", r1, u, u2, r2, rd);
    check("undo: the loop as before (0.25, also where the dropped overdub wrote); redo: the layer back (0.375)",
          r1 == 1 && near(u, 0.25f) && near(u2, 0.25f) && r2 == 2 && near(rd, 0.375f), d);

    /* a short overdub (positions 1000..~3000 of 0.1), stopped mid-lap: it finishes its lap while playing */
    at_pos(1000, 0.0f); looper_cmd(&L, LOOP_A); run(2000 / N, 0.1f); looper_cmd(&L, LOOP_A);
    int lay = L.layer;
    float during = at_pos(9000, 0.0f); int lay9 = L.layer;
    float after = at_pos(2000, 0.0f), outside = at_pos(6000, 0.0f);
    snprintf(d, sizeof d, "layer %d, %f (layer %d) -> %f %f, now layer %d", lay, during, lay9, after, outside, L.layer);
    check("a part overdub: finishes its lap first (heard from the next lap: 0.475 where dubbed, 0.375 elsewhere)",
          lay == 2 && near(during, 0.375f) && lay9 == 2 && near(after, 0.475f) && near(outside, 0.375f) && L.layer == 0, d);

    /* undone while finishing: the lap completes without the layer; redo brings it */
    at_pos(1000, 0.0f); looper_cmd(&L, LOOP_A); run(1000 / N, 0.2f); looper_cmd(&L, LOOP_A);
    int ru = looper_cmd(&L, LOOP_UNDO);
    float a1 = at_pos(1500, 0.0f), a2 = at_pos(1500, 0.0f);
    int r3 = looper_cmd(&L, LOOP_UNDO); float a3 = at_pos(1500, 0.0f);
    snprintf(d, sizeof d, "%d %f %f %d %f", ru, a1, a2, r3, a3);
    check("undo while the layer finishes: not heard (0.475), redo afterwards: heard (0.675)",
          ru == 1 && near(a1, 0.475f) && near(a2, 0.475f) && r3 == 2 && near(a3, 0.675f), d);
    looper_cmd(&L, LOOP_UNDO);                              /* (back to 0.475) */

    /* stop while overdubbing: the main loop copies the rest; play starts from the top */
    at_pos(4000, 0.0f); looper_cmd(&L, LOOP_A); run(1000 / N, 0.1f);
    maxstep = 0; last = out[N - 1];
    looper_cmd(&L, LOOP_B); run(1, 0.0f);
    float fade_step = maxstep;
    int idle = looper_idle(&L), busy = looper_poll(&L, 1000), polls = 1;
    while (looper_poll(&L, 1000)) polls++;
    snprintf(d, sizeof d, "idle %d busy %d polls %d layer %d step %f", idle, busy, polls, L.layer, fade_step);
    check("stop while overdubbing: fades out in a block (no click), then the main loop finishes the layer",
          L.state == LOOP_STOP && idle && busy == 1 && polls >= 5 && L.layer == 0 && L.can_undo && fade_step < 0.02f, d);
    run(2, 0.3f);
    check("stopped: silence, the input not recorded", out[N - 1] == 0.0f && L.state == LOOP_STOP, "");
    looper_cmd(&L, LOOP_B); uint32_t p_play = L.pos;
    float s1 = at_pos(4500, 0.0f);
    snprintf(d, sizeof d, "pos %u, %f", p_play, s1);
    check("B when stopped: plays from the top; the stopped overdub is in (0.475)", p_play == 0 && near(s1, 0.475f), d);

    /* overdub over two laps: one layer; undo drops all of it, redo brings it back */
    float pre = at_pos(8000, 0.0f);
    at_pos(0, 0.0f); looper_cmd(&L, LOOP_A); run(10016 / N + 100, 0.05f);
    int lay2 = L.layer; float lap2 = at_pos(1000, 0.05f);
    int ru2 = looper_cmd(&L, LOOP_UNDO);
    float l2 = at_pos(8000, 0.0f);
    int rr2 = looper_cmd(&L, LOOP_UNDO); float l3 = at_pos(8000, 0.0f), l4 = at_pos(1000, 0.0f);
    snprintf(d, sizeof d, "pre %f layer %d lap2 %f undo %d state %d %f redo %d %f %f", pre, lay2, lap2, ru2, L.state, l2, rr2, l3, l4);
    check("overdubbing past a lap: further laps add (heard: +0.05 per lap); it is one layer: undo drops all of it, "
          "redo brings it all", lay2 == 3 && near(lap2, pre + 0.10f) && ru2 == 1 && near(l2, pre)
          && rr2 == 2 && near(l3, pre + 0.10f) && near(l4, pre + 0.15f), d);   /* (the probes go on overdubbing) */
    looper_cmd(&L, LOOP_A); run(10, 0.0f); looper_cmd(&L, LOOP_A); run(10016 / N + 2, 0.0f);   /* (a quiet layer: undo set) */

    /* clear: fades out, then empty */
    maxstep = 0; looper_cmd(&L, LOOP_CLEAR); run(2, 0.0f);
    snprintf(d, sizeof d, "state %d len %u step %f", L.state, L.len, maxstep);
    check("clear: fades out over a block, then empty", L.state == LOOP_EMPTY && L.len == 0 && maxstep < 0.03f, d);

    /* too short a recording is dropped; a full buffer stops recording by itself */
    looper_cmd(&L, LOOP_A); run(10, 0.2f); looper_cmd(&L, LOOP_A);
    check("a recording under 0.1 s is dropped", L.state == LOOP_EMPTY, "");
    L.after_rec_dub = 1;
    looper_cmd(&L, LOOP_A); run(CAP / N + 5, 0.2f);
    snprintf(d, sizeof d, "state %d len %u layer %d", L.state, L.len, L.layer);
    check("recording fills the buffer: the loop is the whole buffer, overdubbing goes on (After recording: Overdub)",
          L.state == LOOP_DUB && L.len == CAP && L.layer == 1, d);
    looper_cmd(&L, LOOP_UNDO); looper_cmd(&L, LOOP_UNDO);
    int nothing = looper_cmd(&L, LOOP_UNDO);
    check("undo with nothing to undo: says so", nothing == -1, "");
    looper_cmd(&L, LOOP_A); run(100, 0.2f); int ru3 = looper_cmd(&L, LOOP_UNDO);
    check("undo while overdubbing its first lap: the overdub is dropped", ru3 == 3 && L.state == LOOP_PLAY, "");
    looper_cmd(&L, LOOP_CLEAR); run(2, 0.0f);
    looper_cmd(&L, LOOP_A); run(400, 0.2f); int ru4 = looper_cmd(&L, LOOP_UNDO);
    check("undo while recording the first loop: empty again", ru4 == 3 && L.state == LOOP_EMPTY, "");

    /* v59h: an overdub stopped (its lap finishing), resumed, then dropped: what the finishing part wrote over is put back
     * too (bk held stale samples there: the undo then played them) */
    looper_init(&L, A, B, CAP, BK, 2400);
    looper_cmd(&L, LOOP_A); run(313, 0.25f); looper_cmd(&L, LOOP_A);
    at_pos(5000, 0.0f); looper_cmd(&L, LOOP_A); run(10016 / N + 1, 0.125f); looper_cmd(&L, LOOP_A);   /* a layer: 0.375 */
    for (int i = 0; i < 2400; i++) BK[i] = 30000;           /* (stale) */
    at_pos(1000, 0.0f); looper_cmd(&L, LOOP_A); run(320 / N, 0.3f);   /* overdub ~320 samples */
    looper_cmd(&L, LOOP_A); int lyr2 = L.layer; run(640 / N, 0.0f);    /* stopped: the lap finishes */
    looper_cmd(&L, LOOP_A); int lyr1 = L.layer; run(320 / N, 0.3f);    /* resumed */
    int rdrop = looper_cmd(&L, LOOP_UNDO); looper_poll(&L, 0);
    float kept = at_pos(1600, 0.0f);
    int rundo = looper_cmd(&L, LOOP_UNDO);
    float b1 = at_pos(1100, 0.0f), b2 = at_pos(1500, 0.0f), b3 = at_pos(2100, 0.0f);
    snprintf(d, sizeof d, "layers %d %d, drop %d, %f, undo %d: %f %f %f", lyr2, lyr1, rdrop, kept, rundo, b1, b2, b3);
    check("overdub, stop, resume, drop: not heard; undo then plays the loop before (no stale samples)",
          lyr2 == 2 && lyr1 == 1 && rdrop == 3 && near(kept, 0.375f) && rundo == 1 && near(b1, 0.25f) && near(b2, 0.25f)
          && near(b3, 0.25f), d);

    printf("%d passed, %d failed\n", passes, fails);
    return fails != 0;
}
