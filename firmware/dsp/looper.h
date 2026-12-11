/* Looper (v45): one mono loop in two int16 buffers (the SDRAM), with one level of undo / redo.
 *
 * The loop plays from buf[cur]. Overdubbing writes buf[cur] + the input into the other buffer, from where the layer
 * began, for one lap of the loop; when the lap is done the buffers swap (the other now holds the loop as it was: undo
 * swaps back, redo again), and further laps of the same overdub add in place: one overdub (A to A) is one layer, however
 * long. Stopping an overdub within its first lap lets the layer finish the lap (copying the rest of the loop: no
 * input) while it plays, so the swap happens back where it began; stopped, the main loop copies the rest (looper_poll).
 *
 * A footswitch press that begins an overdub and is then held (undo) must not cost the undo: the first bk_cap samples
 * an overdub writes over in the other buffer are kept in bk, and dropping the overdub puts them back (looper_poll).
 *
 * Threads: looper_process runs in the DSP interrupt; looper_cmd in the main loop with interrupts off (it only
 * changes a few fields, and the fade at the end of a recording: LOOP_FADE samples); looper_poll in the main loop
 * while stopped (the interrupt doesn't touch the buffers then). Gains ramp over a block: no clicks at starts / stops. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { LOOP_EMPTY, LOOP_REC, LOOP_PLAY, LOOP_DUB, LOOP_STOP };
enum { LOOP_A = 1,     /* record -> play (or overdub) -> overdub -> play ...; stopped: play */
       LOOP_B,         /* stop; stopped: play from the start */
       LOOP_UNDO,      /* recording: cancel; overdubbing: drop it (the whole overdub); else undo / redo the last one */
       LOOP_CLEAR };   /* fade out, then empty */
#define LOOP_FADE 64u               /* samples faded out at the end of a recording */
#define LOOP_MIN  4800u             /* a recording shorter than this (0.1 s) is dropped */

struct looper {
    int16_t *buf[2];
    uint32_t cap;                   /* samples per buffer */
    volatile uint32_t len, pos;     /* the loop's length (0: none); where it plays / records (stopped: see above) */
    volatile int state;             /* LOOP_* */
    volatile int cur;               /* the buffer that plays */
    volatile int layer;             /* 0 none, 1 overdubbing (its first lap, into buf[!cur]), 2 finishing that lap,
                                       3 overdubbing past it (in place in buf[cur]) */
    volatile int swap_at_end;       /* the finished layer becomes the loop (0: undone while finishing) */
    volatile uint32_t lap;          /* samples of the layer done */
    volatile int can_undo, can_redo;
    volatile int clearing;          /* LOOP_CLEAR: empty once faded out */
    int after_rec_dub;              /* after recording: overdub (1) or play (0) (the main loop sets it) */
    int16_t *bk;                    /* what an overdub's start wrote over (see above) */
    uint32_t bk_cap, p0;            /* its size; where the overdub began */
    volatile uint32_t restore_n;    /* dropped: samples of bk to put back (looper_poll) */
    int prev_undo, prev_redo;       /* undo / redo as they were before the overdub */
    float ig, pg;                   /* input (record) / playback gains, ramped per block */
};

void looper_init(struct looper *L, int16_t *a, int16_t *b, uint32_t cap, int16_t *bk, uint32_t bk_cap);
/* Interrupt: records `in` (when recording / overdubbing), writes the loop's playback to `out` (0 when none). */
void looper_process(struct looper *L, const float *in, float *out, int n);
/* Main loop, interrupts off. Returns: LOOP_UNDO 1 undone, 2 redone, 3 dropped; others 0; -1 nothing to do. */
int looper_cmd(struct looper *L, int cmd);
/* Main loop: put back what a dropped overdub wrote over; stopped with a layer still finishing: copy up to `max`
 * samples of the rest (0: all). 1 = still busy. */
int looper_poll(struct looper *L, uint32_t max);
/* Main loop: looper_poll may run (stopped, faded out). */
int looper_idle(const struct looper *L);

#ifdef __cplusplus
}
#endif
