/* Loaded effect modules: the loader and the sandbox (modfx.h). */
#include "modfx.h"
#include "rt.h"

#define SCB_CFSR   REG32(0xE000ED28u)
#define SCB_HFSR   REG32(0xE000ED2Cu)
#define SCB_MMFAR  REG32(0xE000ED34u)
#define SCB_BFAR   REG32(0xE000ED38u)
#define SCB_ABFSR  REG32(0xE000EFA8u)                       /* (a write clears it) */
#define SCB_CCR    REG32(0xE000ED14u)
#define SCB_SHPR2  REG32(0xE000ED1Cu)
#define FPU_FPCCR  REG32(0xE000EF34u)
#define MPU_TYPE   REG32(0xE000ED90u)
#define MPU_RNR    REG32(0xE000ED98u)
#define MPU_RBAR   REG32(0xE000ED9Cu)
#define MPU_RASR   REG32(0xE000EDA0u)

uint32_t modfx_limit_process = 6, modfx_limit_start = 6000;     /* 1 ms a block; 1 s to start */
uint32_t modfx_limit_all = 9000;                                /* 1.5 s: before the hang watch's 2 s */
static int code_region = -1;
static uint32_t dsp_basepri;

/* ---- the call into a module -------------------------------------------------------------------------------- */
/* (offsets used by the assembly below) */
struct ctx {
    uint32_t entry;          /*  0: its entry point (odd: Thumb) */
    uint32_t arg;            /*  4: r0 for it: its struct osfx_call */
    uint32_t psp_top;        /*  8: its stack */
    uint32_t basepri;        /* 12: BASEPRI while it runs */
    uint32_t sp;             /* 16: the caller's: */
    uint32_t psp;            /* 20 */
    uint32_t control;        /* 24 */
    uint32_t old_basepri;    /* 28 */
    uint32_t ipsr;           /* 32: 0: called from Thread mode */
    struct ctx *outer;       /* 36: the call this one interrupted (the DSP, while a module starts) */
    uint32_t fpscr;          /* 40 */
    volatile int32_t why;    /* 44: MODFX_OK, or what ended it */
    volatile uint32_t ticks; /* 48 */
    uint32_t limit;          /* 52 */
    uint32_t pc, cfsr, addr; /* 56: a fault */
    uint32_t all, limit_all; /* 68: every tick since it started, the DSP's too (ticks: only those that find it running) */
    uint32_t bus;            /* 76: ABFSR at the fault */
    uint32_t late;           /* 80: late errors on the peripheral bus since it started */
};
_Static_assert(__builtin_offsetof(struct ctx, why) == 44 && __builtin_offsetof(struct ctx, fpscr) == 40, "modfx: ctx");

struct ctx *volatile modfx_cur;          /* the call running now (innermost) */
static int ram_region = -1;              /* the effects' */
static volatile int guest_ram = -1;      /* the region of a guest (a shell) running or interrupted now; -1: none */

/* Where a module returns to, and where it is sent to end a call early: the SVC below. In ITCM like all code:
 * unprivileged code may run it. */
__attribute__((naked, used)) void modfx_thunk(void)
{
    __asm volatile("svc #0\n"
                   "b modfx_thunk\n");
}

/* int modfx_enter(struct ctx *c): run c->entry(c->arg) unprivileged on its own stack; returns c->why */
__attribute__((naked, used)) static int modfx_enter(struct ctx *c __attribute__((unused)))
{
    __asm volatile(
        "push {r3-r11, lr}\n"
        "vpush {s16-s31}\n"
        "vmrs r1, fpscr\n"          "str r1, [r0, #40]\n"
        "mov r1, sp\n"              "str r1, [r0, #16]\n"
        "mrs r1, psp\n"             "str r1, [r0, #20]\n"
        "mrs r1, control\n"         "str r1, [r0, #24]\n"
        "mrs r1, basepri\n"         "str r1, [r0, #28]\n"
        "mrs r1, ipsr\n"            "str r1, [r0, #32]\n"
        "movs r1, #0\n"             "str r1, [r0, #44]\n"     "str r1, [r0, #48]\n"
        "ldr r1, [r0, #12]\n"       "msr basepri, r1\n"
        "ldr r2, =modfx_cur\n"      "ldr r1, [r2]\n"          "str r1, [r0, #36]\n"
        "str r0, [r2]\n"                                       /* (from here its ticks count) */
        "ldr r1, [r0, #32]\n"
        "cmp r1, #0\n"
        "beq 1f\n"
        /* from an exception: a frame on its stack, then return from this exception into it */
        "ldr r1, [r0, #8]\n"        "subs r1, #32\n"
        "ldr r3, [r0, #4]\n"        "str r3, [r1, #0]\n"
        "movs r3, #0\n"
        "str r3, [r1, #4]\n"        "str r3, [r1, #8]\n"      "str r3, [r1, #12]\n"     "str r3, [r1, #16]\n"
        "ldr r3, =modfx_thunk\n"    "str r3, [r1, #20]\n"
        "ldr r3, [r0, #0]\n"        "bic r3, r3, #1\n"        "str r3, [r1, #24]\n"
        "mov r3, #0x01000000\n"     "str r3, [r1, #28]\n"
        "msr psp, r1\n"
        "mrs r3, control\n"         "orr r3, r3, #1\n"        "msr control, r3\n"
        "isb\n"
        "mvn lr, #2\n"                                         /* 0xFFFFFFFD: Thread, PSP, no FP state */
        "bx lr\n"
        /* from Thread mode: this thread goes unprivileged onto its stack, and calls it */
        "1:\n"
        "ldr r1, [r0, #8]\n"        "msr psp, r1\n"
        "ldr r1, [r0, #0]\n"
        "ldr r0, [r0, #4]\n"
        "ldr lr, =modfx_thunk\n"
        "movs r3, #3\n"             "msr control, r3\n"       /* nPRIV, SPSEL: PSP */
        "isb\n"
        "bx r1\n"
        ".ltorg\n");
}

/* back in Thread mode, privileged, after a call from Thread mode (r0 = its ctx) */
__attribute__((naked, used)) static void modfx_resume(void)
{
    __asm volatile(
        "ldr r0, [r0, #44]\n"
        "vpop {s16-s31}\n"
        "pop {r3-r11, pc}\n");
}

/* The module's SVC (from modfx_thunk): back to the caller, as it was. */
__attribute__((naked, used)) void SVC_Handler(void)
{
    __asm volatile(
        "ldr r2, =modfx_cur\n"      "ldr r0, [r2]\n"
        "cmp r0, #0\n"              "beq 9f\n"
        "and r1, lr, #0xC\n"        "cmp r1, #0xC\n"          "bne 9f\n"   /* (only from Thread mode on PSP) */
        "ldr r1, [r0, #36]\n"       "str r1, [r2]\n"
        "ldr r1, [r0, #20]\n"       "msr psp, r1\n"
        "ldr r1, [r0, #24]\n"       "msr control, r1\n"
        "ldr r1, [r0, #28]\n"       "msr basepri, r1\n"
        "ldr r2, =0xE000EF34\n"     "ldr r1, [r2]\n"          "bic r1, r1, #1\n"   "str r1, [r2]\n"  /* FPCCR.LSPACT:
                                                               the module's lazy FP state is dropped */
        "isb\n"
        "ldr r1, [r0, #40]\n"       "vmsr fpscr, r1\n"
        "ldr r1, [r0, #32]\n"
        "cmp r1, #0\n"              "beq 1f\n"
        /* called from an exception: the caller carries on here, in this one (SVC's priority: just above the DSP) */
        "ldr r1, [r0, #16]\n"       "mov sp, r1\n"
        "ldr r0, [r0, #44]\n"
        "vpop {s16-s31}\n"
        "pop {r3-r11, pc}\n"
        /* called from Thread mode: return to it, privileged, on its stack, at modfx_resume */
        "1:\n"
        "ldr r1, [r0, #16]\n"       "subs r1, #32\n"          "mov sp, r1\n"   /* (first: interrupts push below) */
        "str r0, [sp, #0]\n"
        "movs r2, #0\n"
        "str r2, [sp, #4]\n"        "str r2, [sp, #8]\n"      "str r2, [sp, #12]\n"
        "str r2, [sp, #16]\n"       "str r2, [sp, #20]\n"
        "ldr r2, =modfx_resume\n"   "bic r2, r2, #1\n"        "str r2, [sp, #24]\n"
        "mov r2, #0x01000000\n"     "str r2, [sp, #28]\n"
        "mvn lr, #6\n"                                         /* 0xFFFFFFF9: Thread, MSP, no FP state */
        "bx lr\n"
        "9:\n"
        "b fault_handler\n"                                    /* an SVC from anything else: a crash */
        ".ltorg\n");
}

/* end the running call: it next runs modfx_thunk (frame: its stacked registers, valid) */
static void send_home(uint32_t *frame)
{
    frame[6] = (uint32_t)modfx_thunk & ~1u;
    frame[7] = 0x01000000u;                                    /* Thumb; no IT block */
}

void modfx_tick(uint32_t *frame, uint32_t exc_return)
{
    struct ctx *c = modfx_cur;
    if (!c) return;
    c->all++;
    if ((exc_return & 0xCu) != 0xCu) return;                   /* (it must be what was running) */
    /* build 187: only its own time counts: with the DSP at 90 % a shell's picture takes ten times as long, and it was ended
     * for that. One tick a block at least finds it (the DSP starts after one), so one that hangs ends; at limit_all in any case. */
    c->ticks++;
    if (c->why || (c->ticks <= c->limit && c->all <= c->limit_all)) return;
    c->why = c->cfsr ? MODFX_FAULT : MODFX_TIME;              /* (cfsr: modfx_fault gave up its floats) */
    c->pc = frame[6];
    send_home(frame);
}

struct modfx_lost modfx_lost;
#define LATE_MOST 100u                                     /* in one call: more isn't chance, and it ends */

/* Build 193 (issue #126): a write refused late (IMPRECISERR alone) and on the peripheral bus only (ABFSR: AHBP). A module or a shell has
 * no access to that bus (the MPU ends it with another fault, before the write), so this one is not its doing: the call goes on. Seen
 * on the pedal every ten seconds to a minute of drawing in the Experimental shell's Glass, which it ended each time; whose write it is
 * isn't known. */
int modfx_late(uint32_t cfsr, uint32_t bus) { return cfsr == 0x400u && (bus & 0x1Fu) == 4u; }

uint32_t modfx_fault(uint32_t *frame, uint32_t exc_return)
{
    struct ctx *c = modfx_cur;
    uint32_t cfsr = SCB_CFSR;
    if (c && (exc_return & 0xCu) != 0xCu && (cfsr & 0x2020u) && (FPU_FPCCR & 2u)) {
        /* MLSPERR, LSPERR (FPCCR.USER: unprivileged code's): an interrupt used a float first, so the module's floats
         * went to its stack only now, and there is no memory where its stack pointer says: the module's crime, not the
         * interrupt's. They are given up, the interrupt carries on, and the module ends at the next tick (or by itself:
         * they can't be read back either). */
        c->cfsr = cfsr;
        c->limit = 0;
        FPU_FPCCR &= ~1u;
        SCB_CFSR = cfsr;
        SCB_HFSR = SCB_HFSR;
        return exc_return;
    }
    if (!c || (exc_return & 0xCu) != 0xCu) return 0;          /* not a module's (privileged code, or no call) */
    const uint32_t bus = SCB_ABFSR;
    SCB_ABFSR = 0;
    if ((modfx_late(cfsr, bus) && c->late++ < LATE_MOST) || (cfsr == 0x400u && modfx_lost.n < modfx_lost.most)) {
        /* IMPRECISERR alone: a write the bus refused some time ago, maybe an interrupt's. It can't be done again; the call goes on */
        uint32_t i = modfx_lost.n++ % 4u;
        modfx_lost.pc[i] = frame[6];
        modfx_lost.semc |= REG32(0x402F003Cu);
        modfx_lost.bus |= bus;
        SCB_CFSR = cfsr;
        SCB_HFSR = SCB_HFSR;
        return exc_return;
    }
    c->why = MODFX_FAULT;
    c->cfsr = cfsr;
    c->bus = bus;
    c->addr = (cfsr & 0x80u) ? SCB_MMFAR : (cfsr & 0x8000u) ? SCB_BFAR : 0;
    c->pc = (cfsr & 0x1818u) ? 0 : frame[6];                   /* (stacking failed: no frame to read) */
    SCB_CFSR = cfsr;
    SCB_HFSR = SCB_HFSR;
    uint32_t *f = (uint32_t *)(c->psp_top - 32u);             /* a fresh frame: its own may be what failed */
    for (int i = 0; i < 6; i++) f[i] = 0;
    send_home(f);
    __asm volatile("msr psp, %0" :: "r"(f));
    FPU_FPCCR &= ~1u;
    return 0xFFFFFFFDu;                                        /* Thread, PSP, no FP state */
}

/* the fault vector (startup.c: weak, fault_handler unless this is linked): a module's fault ends its call */
__attribute__((naked, used)) void fault_entry(void)
{
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "mov r1, lr\n"
        "push {r0, lr}\n"
        "bl modfx_fault\n"
        "mov r2, r0\n"
        "pop {r0, lr}\n"
        "cmp r2, #0\n"
        "beq 1f\n"
        "bx r2\n"
        "1:\n"
        "b fault_handler\n");
}

/* a RAM region for unprivileged code (1) or not (0); its type, size and base stay (interrupts off, or in the DSP's) */
static void region_open(int r, int open)
{
    MPU_RNR = (uint32_t)r;
    MPU_RASR = (MPU_RASR & ~(7u << 24)) | (open ? 3u : 1u) << 24;
}

int modfx_guest(uint32_t entry, void *arg, uint32_t stack_top, int region, uint32_t limit, struct modfx_end *end)
{
    struct ctx c;
    c.entry = entry;
    c.arg = (uint32_t)arg;
    c.psp_top = stack_top;
    c.basepri = 0;
    c.limit = limit;
    c.limit_all = modfx_limit_all;
    c.all = c.pc = c.cfsr = c.addr = c.bus = c.late = 0;
    uint32_t pm = irq_save();
    if (ram_region >= 0) region_open(ram_region, 0);
    region_open(region, 1);
    guest_ram = region;
    __asm volatile("dsb\n isb");
    irq_restore(pm);
    int why = modfx_enter(&c);
    pm = irq_save();
    guest_ram = -1;
    region_open(region, 0);
    if (ram_region >= 0) region_open(ram_region, 1);
    __asm volatile("dsb\n isb");
    irq_restore(pm);
    *end = (struct modfx_end){c.pc, c.cfsr, c.addr, c.ticks, c.all, c.bus};
    return why;
}

static int call(struct modfx *m, uint32_t limit)
{
    struct ctx c;
    uint32_t ipsr;
    __asm volatile("mrs %0, ipsr" : "=r"(ipsr));
    c.entry = m->entry;
    c.arg = (uint32_t)m->call;
    c.psp_top = m->stack_top;
    c.basepri = ipsr ? dsp_basepri : 0u;                       /* (from the main loop: the DSP may interrupt it) */
    c.limit = limit;
    c.limit_all = ipsr ? ~0u : modfx_limit_all;
    c.all = c.pc = c.cfsr = c.addr = c.late = 0;
    int g = guest_ram;
    if (__builtin_expect(g >= 0, 0)) {                         /* it interrupted a shell: neither gets at the other's memory */
        uint32_t f;
        __asm volatile("vmrs %0, fpscr" : "=r"(f));            /* (the shell's floats to its stack now, while it is open) */
        (void)f;
        region_open(g, 0);
        region_open(ram_region, 1);
        __asm volatile("dsb\n isb");
    }
    int why = modfx_enter(&c);
    if (__builtin_expect(g >= 0, 0)) {
        region_open(ram_region, 0);
        region_open(g, 1);
        __asm volatile("dsb\n isb");
    }
    if (why) { m->pc = c.pc; m->cfsr = c.cfsr; m->addr = c.addr; }
    return why;
}

static void off(struct modfx *m, int why) { m->why = why; m->state = MODFX_OFF; }

/* ---- MPU ----------------------------------------------------------------------------------------------------- */
int modfx_sandbox_init(int code_reg, int ram_reg, uint32_t ram_base, int ram_log2, uint32_t ram_srd, uint32_t dsp_prio)
{
    uint32_t n = (MPU_TYPE >> 8) & 0xFFu;
    if ((uint32_t)code_reg >= n || (uint32_t)ram_reg >= n || ram_log2 < 5 || (ram_srd && ram_log2 < 8)) return -1;
    uint32_t pm = irq_save();
    __asm volatile("dsb\n isb");
    for (uint32_t r = 0; r < n; r++) {
        if ((int)r == code_reg || (int)r == ram_reg) continue;
        MPU_RNR = r;
        uint32_t rasr = MPU_RASR, ap = (rasr >> 24) & 7u;
        if (!(rasr & 1u)) continue;
        uint32_t nap = (ap == 2u || ap == 3u) ? 1u : (ap == 6u || ap == 7u) ? 5u : ap;   /* unprivileged: none */
        MPU_RASR = (rasr & ~(7u << 24)) | (nap << 24);
    }
    MPU_RNR = (uint32_t)ram_reg;                               /* the module RAM: all may read / write, never run */
    MPU_RASR = 0;
    MPU_RBAR = ram_base & ~((1u << ram_log2) - 1u);
    MPU_RASR = (1u << 28) | (3u << 24) | (1u << 19) | (1u << 17) | (1u << 16) | ((ram_srd & 0xFFu) << 8) |
               ((uint32_t)(ram_log2 - 1) << 1) | 1u;
    __asm volatile("dsb\n isb");
    SCB_ABFSR = 0;                                             /* (nothing from before) */
    code_region = code_reg;
    ram_region = ram_reg;
    dsp_basepri = dsp_prio & 0xFFu;
    SCB_SHPR2 = (SCB_SHPR2 & 0x00FFFFFFu) | (((dsp_prio & 0xF0u) - 0x10u) << 24);   /* SVC: one level above */
    SCB_CCR |= 1u;                                             /* NONBASETHRDENA: Thread mode from inside an exception */
    irq_restore(pm);
    return 0;
}

/* ---- loading ------------------------------------------------------------------------------------------------- */
#define A64(v) (((v) + 63u) & ~63u)
#define MAX_PART (1u << 28)                                /* (more: refused before the sum could wrap) */

/* Apply the relocations of one segment (data: bit 31 of each entry set) to its copy at seg: a word pointing into the
 * module's data (bit 30) moves to where its data is now, one pointing into its code to where its code is. (Checked
 * before: modfx_relocs_ok.) */
void modfx_relocate(uint8_t *seg, int data, const uint8_t *rel, uint32_t nrel, uint32_t data_at, uint32_t code_at)
{
    for (uint32_t i = 0; i < nrel; i++) {
        uint32_t r = rd32le(rel + 4u * i);
        if ((int)(r >> 31) != data) continue;
        uint8_t *p = seg + (r & 0x3FFFFFFFu);
        uint32_t v = rd32le(p);
        wr32le(p, (r >> 30) & 1u ? v - OSFX_DATA_BASE + data_at : v + code_at);
    }
}

int modfx_relocs_ok(const uint8_t *code, uint32_t code_size, const uint8_t *data, uint32_t data_size, uint32_t bss_size,
                    const uint8_t *rel, uint32_t nrel)
{
    for (uint32_t i = 0; i < nrel; i++) {
        uint32_t r = rd32le(rel + 4u * i), off = r & 0x3FFFFFFFu, seg = (r >> 31) ? data_size : code_size;
        if (off + 4u > seg) return 0;
        uint32_t v = rd32le(((r >> 31) ? data : code) + off);
        if ((r >> 30) & 1u ? (v < OSFX_DATA_BASE || v - OSFX_DATA_BASE > data_size + bss_size) : v > code_size + 1u) return 0;
    }
    return 1;
}

uint32_t modfx_ram_need(const struct osfx_header *h)
{
    if (h->stack > MAX_PART || h->data_size > MAX_PART || h->bss_size > MAX_PART || h->arena > MAX_PART) return ~0u;
    return A64(A64(h->stack + (uint32_t)sizeof(struct osfx_call)) + h->data_size + h->bss_size) + h->arena;
}

int modfx_load(struct modfx *m, const uint8_t *f, uint32_t size, uint8_t *code_at, uint32_t code_room,
               uint8_t *ram_at, uint32_t ram_room)
{
    m->state = MODFX_EMPTY;
    m->why = MODFX_OK;
    m->pc = m->cfsr = m->addr = 0;
    if (size < sizeof(struct osfx_header)) return MODFX_E_FORMAT;
    struct osfx_header h;
    for (uint32_t i = 0; i < sizeof h; i++) ((uint8_t *)&h)[i] = f[i];
    if (h.magic != OSFX_MAGIC || h.format != OSFX_FORMAT || h.abi != OSFX_ABI || h.file_size != size) return MODFX_E_FORMAT;
    if (crc32_image(f, size, 12) != h.crc) return MODFX_E_CRC;
    uint32_t o = (uint32_t)sizeof h + 32u * h.nknobs + 12u * h.nlabels;
    if (h.nknobs > OSFX_MAX_KNOBS || h.code_size > (1u << 24) || h.data_size > (1u << 24) || h.nreloc > (1u << 20) ||
        (h.code_size | h.stack | h.data_size) & 3u || h.stack < 256u || !(h.entry & 1u) || h.entry >= h.code_size ||
        o + h.code_size + h.data_size + 4u * h.nreloc != size) return MODFX_E_LAYOUT;
    uint32_t need = modfx_ram_need(&h);
    if (h.code_size > code_room || need > ram_room || ((uint32_t)code_at & 7u) || ((uint32_t)ram_at & 63u)) return MODFX_E_ROOM;
    const uint8_t *code = f + o, *data = code + h.code_size, *rel = data + h.data_size;
    uint32_t call = (uint32_t)ram_at + h.stack, data_at = A64(call + (uint32_t)sizeof(struct osfx_call));
    if (!modfx_relocs_ok(code, h.code_size, data, h.data_size, h.bss_size, rel, h.nreloc)) return MODFX_E_LAYOUT;   /* (before
                                                              anything is written) */
    /* the code: into ITCM, which is read-only (code_region) except for this moment, with interrupts off (a
     * module running in the meantime couldn't run its code) */
    uint32_t pm = irq_save(), rasr = 0;
    if (code_region >= 0) { MPU_RNR = (uint32_t)code_region; rasr = MPU_RASR; MPU_RASR = rasr & ~1u; __asm volatile("dsb\n isb"); }
    for (uint32_t i = 0; i < h.code_size; i += 4) *(volatile uint32_t *)(code_at + i) = rd32le(code + i);
    modfx_relocate(code_at, 0, rel, h.nreloc, data_at, (uint32_t)code_at);
    if (code_region >= 0) { MPU_RNR = (uint32_t)code_region; MPU_RASR = rasr; }
    __asm volatile("dsb\n isb");
    irq_restore(pm);
    /* its RAM: data, relocated; bss zeroed (the arena: Host::alloc zeroes what it hands out) */
    uint8_t *d = (uint8_t *)data_at;
    for (uint32_t i = 0; i < h.data_size; i++) d[i] = data[i];
    modfx_relocate(d, 1, rel, h.nreloc, data_at, (uint32_t)code_at);
    for (uint32_t i = 0; i < h.bss_size; i++) d[h.data_size + i] = 0;
    m->h = h;
    m->code = code_at;
    m->ram = ram_at;
    m->ram_used = need;
    m->call = (struct osfx_call *)call;
    m->stack_top = call;
    m->entry = (uint32_t)code_at + h.entry;
    m->state = MODFX_LOADED;
    return 0;
}

int modfx_start(struct modfx *m, float fs)
{
    if (m->state != MODFX_LOADED) return MODFX_E_STATE;
    struct osfx_call *c = m->call;
    c->op = OSFX_OP_START;
    c->result = 0;
    c->fs = fs;
    c->arena = (float *)(m->ram + m->ram_used - m->h.arena);
    c->arena_floats = m->h.arena / 4u;
    int why = call(m, modfx_limit_start);
    if (why) { off(m, why); return why; }
    if (c->result != 1) { off(m, MODFX_REFUSED); return MODFX_REFUSED; }
    m->state = MODFX_READY;
    return 0;
}

static int sane(const float *v, int n)                     /* every sample a number, and not absurdly loud */
{
    for (int i = 0; i < n; i++) if (!(v[i] > -1.0e6f && v[i] < 1.0e6f)) return 0;
    return 1;
}

int modfx_process(struct modfx *m, float *x, float *y, int n, int on, const float *kn, float k_ctl, float bpm)
{
    if (m->state != MODFX_READY || n < 1 || n > OSFX_MAX_BLOCK) return 0;
    if (!(m->h.flags & OSFX_FLAG_STEREO)) y = 0;              /* (a mono module: always a mono block) */
    struct osfx_call *c = m->call;
    c->op = OSFX_OP_PROCESS;
    c->n = n;
    c->on = on;
    c->k_ctl = k_ctl;
    c->bpm = bpm;
    c->chans = y ? 2 : 1;
    for (int i = 0; i < m->h.nknobs; i++) c->kn[i] = kn[i];
    for (int i = 0; i < n; i++) c->x[i] = x[i];
    if (y) for (int i = 0; i < n; i++) c->y[i] = y[i];
    int why = call(m, modfx_limit_process);
    if (why) { off(m, why); return 0; }
    if (!sane(c->x, n) || (y && !sane(c->y, n))) { off(m, MODFX_NAN); return 0; }
    for (int i = 0; i < n; i++) x[i] = c->x[i];
    if (y) for (int i = 0; i < n; i++) y[i] = c->y[i];
    return 1;
}
