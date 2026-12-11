/* Looper (v45): see looper.h. */
#include "looper.h"

static inline int16_t sat16(float x)
{
    x *= 32767.0f;
    if (x > 32767.0f) return 32767;
    if (x < -32768.0f) return -32768;
    return (int16_t)(x + (x >= 0.0f ? 0.5f : -0.5f));
}

void looper_init(struct looper *L, int16_t *a, int16_t *b, uint32_t cap, int16_t *bk, uint32_t bk_cap)
{
    L->buf[0] = a; L->buf[1] = b; L->cap = cap; L->bk = bk; L->bk_cap = bk_cap; L->restore_n = 0; L->p0 = 0;
    L->len = L->pos = L->lap = 0;
    L->state = LOOP_EMPTY; L->cur = 0; L->layer = 0; L->swap_at_end = 1;
    L->can_undo = L->can_redo = 0; L->clearing = 0; L->after_rec_dub = 0;
    L->ig = L->pg = 0.0f;
}

static void empty(struct looper *L)
{
    L->state = LOOP_EMPTY; L->len = L->pos = L->lap = 0; L->layer = 0;
    L->can_undo = L->can_redo = 0; L->clearing = 0; L->restore_n = 0;
}

static void layer_start(struct looper *L)
{
    L->prev_undo = L->can_undo; L->prev_redo = L->can_redo;
    L->layer = 1; L->lap = 0; L->p0 = L->pos; L->swap_at_end = 1; L->can_undo = L->can_redo = 0;
}

static void layer_done(struct looper *L)                   /* the layer's first lap is written */
{
    if (L->layer == 1) {                                   /* still overdubbing: it plays now, and the next laps add to it
                                                              in place (the loop as it was stays in the other buffer) */
        L->cur ^= 1; L->layer = 3;
        return;
    }
    L->layer = 0;
    if (L->swap_at_end) { L->cur ^= 1; L->can_undo = 1; L->can_redo = 0; }
    else { L->can_undo = 0; L->can_redo = 1; }
}

static void dub_end(struct looper *L)                      /* overdubbing stops */
{
    if (L->layer == 3) { L->layer = 0; L->can_undo = 1; L->can_redo = 0; }   /* (the first lap was done: it counts) */
    else L->layer = 2;                                     /* the first lap: it finishes (without input) */
}

static void rec_end(struct looper *L, int next)            /* the recording is the loop; next: PLAY / DUB / STOP */
{
    uint32_t n = L->pos;
    if (n < LOOP_MIN) { empty(L); return; }
    int16_t *b = L->buf[L->cur];
    for (uint32_t i = 0; i < LOOP_FADE && i < n; i++) b[n - 1 - i] = (int16_t)((int32_t)b[n - 1 - i] * (int32_t)i / (int32_t)LOOP_FADE);
    L->len = n; L->pos = 0; L->pg = 0.0f;
    L->state = next;
    if (next == LOOP_DUB) layer_start(L);
}

void looper_process(struct looper *L, const float *in, float *out, int n)
{
    int st = L->state;
    float ti = st == LOOP_REC || st == LOOP_DUB ? 1.0f : 0.0f;
    float tp = (st == LOOP_PLAY || st == LOOP_DUB) && !L->clearing ? 1.0f : 0.0f;
    float i0 = L->ig, p0 = L->pg, inv = 1.0f / (float)n;
    L->ig = ti; L->pg = tp;
    if (st == LOOP_EMPTY || (st == LOOP_STOP && p0 == 0.0f && i0 == 0.0f)) {
        for (int i = 0; i < n; i++) out[i] = 0.0f;
        if (st == LOOP_STOP && L->clearing) empty(L);       /* (faded out: now empty) */
        return;
    }
    if (st == LOOP_REC) {
        int16_t *b = L->buf[L->cur];
        uint32_t pos = L->pos;
        for (int i = 0; i < n; i++) {
            out[i] = 0.0f;
            if (pos >= L->cap) continue;
            b[pos++] = sat16(in[i] * (i0 + (ti - i0) * (float)(i + 1) * inv));
        }
        L->pos = pos;
        if (pos >= L->cap) rec_end(L, L->after_rec_dub ? LOOP_DUB : LOOP_PLAY);   /* full: as if A was pressed */
        return;
    }
    uint32_t pos = L->pos, len = L->len;
    const int16_t *c = L->buf[L->cur];
    int16_t *o = L->buf[L->cur ^ 1];
    if (L->layer == 3) {                                   /* overdubbing, after the first lap: in place */
        int16_t *w = L->buf[L->cur];
        for (int i = 0; i < n; i++) {
            float f = (float)(i + 1) * inv, s = (float)w[pos] * (1.0f / 32767.0f);
            out[i] = s * (p0 + (tp - p0) * f);
            w[pos] = sat16(s + in[i] * (i0 + (ti - i0) * f));
            if (++pos >= len) pos = 0;
        }
        L->pos = pos;
        return;
    }
    for (int i = 0; i < n; i++) {
        float f = (float)(i + 1) * inv, s = (float)c[pos] * (1.0f / 32767.0f);
        out[i] = s * (p0 + (tp - p0) * f);
        if (L->layer) {
            if (L->layer <= 2 && L->lap < L->bk_cap) L->bk[L->lap] = o[pos];   /* (kept: see looper.h; v59h: the
                                                              finishing lap too, which an A press can turn back into an
                                                              overdub that is then dropped) */
            o[pos] = sat16(s + in[i] * (i0 + (ti - i0) * f));
            if (++L->lap >= len) {
                layer_done(L);
                c = L->buf[L->cur]; o = L->buf[L->cur ^ 1];
            }
        }
        if (++pos >= len) pos = 0;
    }
    L->pos = pos;
}

int looper_cmd(struct looper *L, int cmd)
{
    int st = L->state;
    if (L->clearing && cmd != LOOP_CLEAR) { empty(L); st = LOOP_EMPTY; }   /* (mid-fade) */
    switch (cmd) {
    case LOOP_A:
        if (st == LOOP_EMPTY) { L->cur = 0; L->pos = L->len = 0; L->layer = 0; L->ig = 0.0f; L->state = LOOP_REC; return 0; }
        if (st == LOOP_REC) { rec_end(L, L->after_rec_dub ? LOOP_DUB : LOOP_PLAY); return 0; }
        if (st == LOOP_PLAY) {
            /* the last layer still finishing its lap: overdub into it (one layer); undone meanwhile: a new one, which
             * rewrites a whole lap before it counts */
            if (L->layer == 2 && L->swap_at_end) L->layer = 1;
            else layer_start(L);
            L->state = LOOP_DUB;
            return 0;
        }
        if (st == LOOP_DUB) { dub_end(L); L->state = LOOP_PLAY; return 0; }
        if (st == LOOP_STOP) { if (L->layer != 2) L->pos = 0; L->state = LOOP_PLAY; return 0; }   /* (see looper_poll) */
        return -1;
    case LOOP_B:
        if (st == LOOP_REC) { rec_end(L, LOOP_STOP); return 0; }
        if (st == LOOP_PLAY) { L->state = LOOP_STOP; return 0; }
        if (st == LOOP_DUB) { dub_end(L); L->state = LOOP_STOP; return 0; }
        if (st == LOOP_STOP) { if (L->layer != 2) L->pos = 0; L->state = LOOP_PLAY; return 0; }
        return -1;
    case LOOP_UNDO:
        if (st == LOOP_REC) { empty(L); return 3; }
        if (L->layer == 1) {                               /* dropped: the other buffer as it was, if bk holds it */
            int ok = L->lap <= L->bk_cap;
            L->restore_n = ok ? L->lap : 0;
            L->can_undo = ok && L->prev_undo; L->can_redo = ok && L->prev_redo;
            L->layer = 0;
            if (st == LOOP_DUB) L->state = LOOP_PLAY;
            return 3;
        }
        if (L->layer == 3) { L->cur ^= 1; L->layer = 0; L->can_undo = 0; L->can_redo = 1; L->state = LOOP_PLAY; return 1; }
        if (L->layer == 2) { L->swap_at_end = !L->swap_at_end; return L->swap_at_end ? 2 : 1; }
        if (L->can_undo) { L->cur ^= 1; L->can_undo = 0; L->can_redo = 1; return 1; }
        if (L->can_redo) { L->cur ^= 1; L->can_redo = 0; L->can_undo = 1; return 2; }
        return -1;
    case LOOP_CLEAR:
        if (st == LOOP_EMPTY) return -1;
        if (st == LOOP_REC) { empty(L); return 0; }
        if (L->layer == 1 || L->layer == 3) L->layer = 0;
        L->clearing = 1; L->state = LOOP_STOP;
        return 0;
    }
    return -1;
}

int looper_idle(const struct looper *L) { return L->state == LOOP_STOP && L->pg == 0.0f && L->ig == 0.0f; }

int looper_poll(struct looper *L, uint32_t max)
{
    if (L->restore_n && L->layer == 0 && L->len) {         /* (the interrupt doesn't write the other buffer now) */
        int16_t *o = L->buf[L->cur ^ 1];
        uint32_t p = L->p0, len = L->len;
        for (uint32_t i = 0; i < L->restore_n; i++) { o[p] = L->bk[i]; if (++p >= len) p = 0; }
        L->restore_n = 0;
    }
    if (L->layer != 2 || !looper_idle(L)) return 0;
    uint32_t len = L->len, pos = L->pos, k = len - L->lap;
    if (max && k > max) k = max;
    const int16_t *c = L->buf[L->cur];
    int16_t *o = L->buf[L->cur ^ 1];
    for (uint32_t i = 0, b = L->lap; i < k; i++, b++) {
        if (b < L->bk_cap) L->bk[b] = o[pos];              /* (v59h: as looper_process) */
        o[pos] = c[pos];
        if (++pos >= len) pos = 0;
    }
    L->pos = pos; L->lap += k;
    if (L->lap >= len) { layer_done(L); return 0; }
    return 1;
}
