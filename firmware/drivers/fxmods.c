/* The effect engines on the pedal: dsp/fx_host.h's host, with every engine a module (fxmods.h). */
#include "fxmods.h"
#include "fxstore.h"
#include "flash.h"
#include "modfx.h"
#include "../dsp/fx_host.h"
#include "rt.h"

extern uint8_t __modcode_start[], __modcode_end[];         /* app.ld: the ITCM after the app */

/* only the main loop's, and rarely: in flash, as ui.h's UI_COLD (harness/qemu_fxdsp has no such section) */
#ifdef FXMODS_NO_COLD
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))
#endif

#define STAGE      FXSTORE_FILE_MAX                        /* (v77: an installed module can be this big) */

/* The two pools the slots share, first fit: the code pool (ITCM) and, since build 169 (#103), the module RAM (before,
 * each slot had a fixed part of it). RAM_GAP: left free above each module's RAM, where the next one's stack ends (it
 * grows down): a small overflow lands there. */
enum { CODE, RAM, POOLS };
#define RAM_GAP    1024u
struct span { uint32_t off, len; };

struct slot {
    struct modfx m;
    volatile int state, why;                               /* published (FXH_*), for the DSP */
    volatile int32_t type;
    /* the DSP's latest request: kind and type (-1: none), then req (written last; the main loop reads req, the two,
     * req again: the same, or it reads again) */
    volatile int32_t req_type;
    volatile int req_kind;
    volatile uint32_t req;
    uint32_t done;                                         /* the request the main loop carried out last */
    struct span at[POOLS];                                 /* its part of each pool (len 0: none) */
    uint32_t lack[POOLS];                                  /* no room for it: what it needs of each (else 0) */
    uint32_t loads;
    const struct fxreg *reg;                               /* v77: what it plays (the registry's entry) */
    uint32_t reg_num;                                      /* build 80: which module that was (fxmods_reload): its */
    uint8_t reg_where, reg_at;                             /* number, factory or installed, and its place */
};
static struct slot S[FXH_SLOTS];
static uint32_t seq;
static float fs_ = 48000.0f;
static __attribute__((section(".sdram.stage"), aligned(8))) uint8_t stage[STAGE];   /* (the file, read out of flash
                                                              first: the copy into ITCM runs with interrupts off; build
                                                              139: in SDRAM, to leave OCRAM for the second Amp, Cab) */
volatile float fxmods_bpm = 120.0f;                        /* v77: the tempo modules get (tap tempo, MIDI clock) */
volatile uint32_t fxmods_fails;                            /* how many times a module failed (the UI watches it) */
volatile int fxmods_fail_slot = -1;

static int ok(int s) { return s >= 0 && s < FXH_SLOTS; }

/* ---- the DSP's side ------------------------------------------------------------------------------------------ */
void fxh_init(float fs)
{
    fs_ = fs;
    for (int s = 0; s < FXH_SLOTS; s++) fxh_drop(s);
}
void fxh_tick(void) {}                                     /* (the main loop loads: fxmods_poll) */
int fxh_state(int s) { return ok(s) ? S[s].state : FXH_EMPTY; }
int32_t fxh_type(int s) { return ok(s) ? S[s].type : -1; }
void fxh_want(int s, int kind, int32_t type)
{
    if (!ok(s)) return;
    S[s].state = FXH_LOADING;                              /* (first: from here the DSP doesn't run it) */
    S[s].req_kind = kind; S[s].req_type = type < 0 ? 0 : type;
    __asm volatile("dmb" ::: "memory");
    S[s].req = ++seq;
}
void fxh_drop(int s)
{
    if (!ok(s)) return;
    S[s].state = FXH_EMPTY;
    S[s].req_type = -1;
    __asm volatile("dmb" ::: "memory");
    S[s].req = ++seq;
}
int fxh_stereo(int s)
{
    return ok(s) && S[s].state == FXH_READY && (S[s].m.h.flags & OSFX_FLAG_STEREO) ? 1 : 0;
}
int fxh_process(int s, float *x, float *y, int n, int on, const float *k, float k_ctl, unsigned flags)
{
    if (!ok(s) || S[s].state != FXH_READY) return 0;
    struct slot *p = &S[s];
    p->m.call->flags = flags;
    if (modfx_process(&p->m, x, y, n, on, k, k_ctl, fxmods_bpm)) return 1;
    if (p->m.state == MODFX_OFF) {                         /* it failed now: dry from here, until asked again */
        p->why = p->m.why;
        p->state = FXH_FAILED;
        fxmods_fail_slot = s;
        fxmods_fails++;
    }
    return 0;
}

/* ---- the main loop's side ------------------------------------------------------------------------------------ */

static uint32_t pool_size(int w) { return w == RAM ? FXMODS_RAM_SIZE : (uint32_t)(__modcode_end - __modcode_start); }
static uint32_t pool_left(int w)
{
    uint32_t used = 0;
    for (int i = 0; i < FXH_SLOTS; i++) used += S[i].at[w].len;
    return pool_size(w) - used;
}
/* first fit in pool w, among the other slots' parts (len a multiple of the pool's alignment: so is every offset) */
static int pool_fit(int s, int w, uint32_t len, uint32_t *off)
{
    uint32_t at = 0, size = pool_size(w);
    if (len > size) return -1;
    for (int moved = 1; moved; ) {                         /* (at only grows: past each block it overlaps) */
        moved = 0;
        for (int i = 0; i < FXH_SLOTS; i++) {
            uint32_t a = S[i].at[w].off, e = a + S[i].at[w].len;
            if (i != s && a < e && a < at + len && e > at) { at = e; moved = 1; }
        }
    }
    if (at + len > size) return -1;
    *off = at;
    return 0;
}
/* the slot's parts of the pools given back (the DSP doesn't run it: its state isn't FXH_READY) */
static void release(struct slot *p)
{
    p->m.state = MODFX_EMPTY;
    for (int w = 0; w < POOLS; w++) p->at[w].len = p->lack[w] = 0;
}
/* load it (again) at the next polls */
static void again(struct slot *p)
{
    p->state = FXH_LOADING;                                /* (first: the DSP plays it dry from here) */
    __asm volatile("dmb" ::: "memory");
    release(p);
    p->done = p->req - 1u;
}
static int enough(const uint32_t *need) { return need[CODE] <= pool_left(CODE) && need[RAM] <= pool_left(RAM); }

uint32_t fxmods_code_free(void) { return pool_left(CODE); }
uint32_t fxmods_code_size(void) { return pool_size(CODE); }
COLD uint8_t *fxmods_code_spare(uint32_t len)
{
    uint32_t at;
    return pool_fit(-1, CODE, (len + 7u) & ~7u, &at) ? 0 : __modcode_start + at;
}
uint32_t fxmods_ram_free(void) { return pool_left(RAM); }

/* load and start what a slot was asked for */
static void carry_out(int s, uint32_t r, int kind, int32_t type)
{
    struct slot *p = &S[s];
    int st = FXH_EMPTY, why = FXH_WHY_NONE;
    release(p);                                            /* (the DSP isn't running it: it asked for this) */
    p->reg = 0;
    if (type >= 0) {
        uint32_t size = 0, off[POOLS] = {0, 0}, fo = 0;
        const uint8_t *f = 0;
        const struct fxreg *g = fxreg_play(kind, type, &f, &fo);   /* v77: factory (the pack) or installed (flash) */
        st = FXH_FAILED;
        if (g) size = g->size;
        if (!g) why = FXH_WHY_MISSING;
        else if (size > STAGE || size < sizeof(struct osfx_header)) why = FXH_WHY_BAD;
        else if (!f && flash_read(fo, stage, size)) why = FXH_WHY_BAD;
        else {
            p->reg = g; p->reg_num = g->num; p->reg_where = g->where; p->reg_at = g->at;
            if (f) for (uint32_t i = 0; i < size; i++) stage[i] = f[i];
            const struct osfx_header *h = (const struct osfx_header *)stage;
            uint32_t ram = modfx_ram_need(h), code = h->code_size;   /* (a damaged header's: modfx_load refuses it) */
            uint32_t need[POOLS] = {code > pool_size(CODE) ? ~0u : (code + 7u) & ~7u,
                                    ram > FXMODS_RAM_SIZE ? ~0u : ((ram + 63u) & ~63u) + RAM_GAP};
            /* first, what every slot asked for something else had is given back: a preset's new modules fit wherever its
             * old ones were (here, not before the file was read: the DSP may have asked for more meanwhile) */
            for (int i = 0; i < FXH_SLOTS; i++) if (S[i].req != S[i].done) release(&S[i]);
            if (pool_fit(s, CODE, need[CODE], &off[CODE]) || pool_fit(s, RAM, need[RAM], &off[RAM])) {
                if (enough(need)) {                        /* room, but in pieces: every slot loads again, packed from
                                                              the start (this one stays asked for) */
                    for (int i = 0; i < FXH_SLOTS; i++) {
                        if (i == s || !S[i].at[CODE].len) continue;
                        if (S[i].state == FXH_FAILED) release(&S[i]);   /* (it was switched off: stays off) */
                        else again(&S[i]);
                    }
                    return;
                }
                why = FXH_WHY_ROOM;
                for (int w = 0; w < POOLS; w++) p->lack[w] = need[w];   /* (tried again when there is: fxmods_poll) */
            } else {
                int e = modfx_load(&p->m, stage, size, __modcode_start + off[CODE], need[CODE],
                                   (uint8_t *)(FXMODS_RAM_BASE + off[RAM]), need[RAM] - RAM_GAP);
                if (e == MODFX_E_ROOM) why = FXH_WHY_ROOM;
                else if (e) why = FXH_WHY_BAD;
                else {
                    for (int w = 0; w < POOLS; w++) p->at[w] = (struct span){off[w], need[w]};
                    p->loads++;
                    int w = modfx_start(&p->m, fs_);
                    if (w) why = w;                         /* (MODFX_FAULT .. MODFX_REFUSED = FXH_WHY_*) */
                    else st = FXH_READY;
                }
            }
        }
    }
    uint32_t pm = irq_save();
    if (p->req == r) {                                     /* (not asked for something else meanwhile) */
        p->type = type; p->why = why; p->state = st;
        if (st == FXH_FAILED) { fxmods_fail_slot = s; fxmods_fails++; }
    }
    irq_restore(pm);
    p->done = r;
}

int fxmods_poll(void)
{
    for (int s = 0; s < FXH_SLOTS; s++) {
        uint32_t r = S[s].req;
        if (r == S[s].done) continue;
        int kind;
        int32_t type;
        do { r = S[s].req; __asm volatile("dmb" ::: "memory"); kind = S[s].req_kind; type = S[s].req_type;
             __asm volatile("dmb" ::: "memory"); } while (r != S[s].req);
        carry_out(s, r, kind, type);                       /* (one a pass: each takes a while) */
        return 1;
    }
    for (int s = 0; s < FXH_SLOTS; s++) {                  /* all done: one that had no room, and now there is */
        struct slot *p = &S[s];
        if (p->state != FXH_FAILED || !p->lack[CODE] || !enough(p->lack)) continue;
        again(p);
        return 1;
    }
    return 0;
}

/* v77: the modules changed (one installed, deleted, hidden, shown again): a slot whose type value now means another
 * module, or none, or one where there was none, loads again. Build 80: only those; the rest play on (every slot
 * reloaded before: a short silence in each). An install always goes to a new place, so the same id installed again
 * is another module here. The registry was built again: each slot's entry is looked up afresh. */
COLD void fxmods_reload(void)
{
    for (int s = 0; s < FXH_SLOTS; s++) {
        struct slot *p = &S[s];
        if (p->done != p->req || p->req_type < 0 || p->state == FXH_EMPTY) continue;   /* (one asked for: loads anyway) */
        const uint8_t *f;
        uint32_t fo;
        const struct fxreg *g = fxreg_play(p->req_kind, p->req_type, &f, &fo);
        if (g && p->reg && g->num == p->reg_num && g->where == p->reg_where && g->at == p->reg_at) {
            p->reg = g;                                    /* the same module: it plays on */
            continue;
        }
        if (!g && p->state == FXH_FAILED && p->why == FXH_WHY_MISSING) continue;   /* (still none) */
        p->reg = 0;
        p->state = FXH_LOADING;                            /* (the DSP: dry until it's back) */
        p->done = p->req - 1u;
    }
}

/* the most one module may take (checked when it is installed): so that one can't fill the pool */
COLD uint32_t fxmods_ram_room(int kind) { return kind == 6 ? 0x108000u : kind == 7 ? 0x80000u : 0x20000u; }

int fxmods_init(void)
{
    int r = modfx_sandbox_init(7, 15, FXMODS_MPU_BASE, FXMODS_MPU_LOG2, FXMODS_MPU_SRD, 0xC0u);   /* (fxmods.h) */
    for (int s = 0; s < FXH_SLOTS; s++) {
        S[s].req = S[s].done = 0; S[s].req_type = -1; S[s].state = FXH_EMPTY; S[s].type = -1; S[s].reg = 0;
        release(&S[s]);
    }
    return r;
}

COLD void fxmods_slot(int s, struct fxmods_info *o)
{
    if (!ok(s)) return;
    o->state = S[s].state; o->type = S[s].type; o->why = S[s].why;
    o->code = S[s].at[CODE].len; o->ram = S[s].at[RAM].len ? S[s].m.ram_used : 0; o->ram_at = S[s].at[RAM].off; o->loads = S[s].loads;
    o->pc = S[s].m.pc; o->cfsr = S[s].m.cfsr; o->addr = S[s].m.addr;
    const struct fxreg *g = S[s].reg ? fxreg_find(S[s].req_kind, S[s].req_type) : 0;   /* (reg itself: only whether there is one) */
    o->name = g ? g->name : "";
}

COLD const char *fxmods_why(int why)
{
    static const char *const t[] = {"", "it crashed", "took too long", "bad output", "refused to start", "not installed",
                                    "no room", "damaged"};
    return why >= 0 && why < (int)(sizeof t / sizeof t[0]) ? t[why] : "?";
}
