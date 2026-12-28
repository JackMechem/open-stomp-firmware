/* The Effect Builder's player as a module (tools/graph.py): module/entry.cpp with the program in place of an effect.
 * On the pedal the program is the one the Manager wrote into the file's data; in the browser, the page writes it. */
#include "player.h"
#include "../os/slot.h"
#include "../os/osfx_abi.h"

using graph::Player;
#ifdef __wasm__
#define EXPORT(n) extern "C" __attribute__((export_name(#n)))
static graph::Program program;
#else
/* (in .data, found by its magic; volatile reads aren't needed: the compiler can't know the section's contents change,
 * so it is kept out of its sight) */
extern "C" { __attribute__((section(".data.graph"), used, aligned(8))) graph::Program program = {graph::MAGIC, graph::VERSION,
    0, 3, 0, 0, 0, 0, 1, 1, 0, 0, 0, {}, {}}; }
#endif
const graph::Program *Player::prog = &program;
os::Info Player::info_{"Effect", os::Kind::Other};

static os::Slot slot;
alignas(64) static unsigned char obj[sizeof(Player)];
static os::Descriptor desc;

static bool start(float *arena, uint32_t floats, float fs)
{
    Player::info_.tail = program.ring_out ? os::Tail::RingOut : os::Tail::None;
    Player::info_.io_ = program.stereo ? os::Io::Stereo : os::Io::Mono;
    Player::info_.warm_ms = program.warm_ms;
    desc = {&Player::info_, sizeof(Player), alignof(Player), &Player::make};
    return slot.start(desc, obj, arena, floats, fs, 32);
}

#ifdef __wasm__
static osfx_call call;
EXPORT(graph_program) graph::Program *graph_program() { return &program; }
EXPORT(graph_program_size) uint32_t graph_program_size() { return sizeof program; }
EXPORT(graph_call) osfx_call *graph_call() { return &call; }
/* how much memory the program takes (floats), 0: it doesn't start. Leaves the effect unstarted */
EXPORT(graph_memory) uint32_t graph_memory(float *arena, uint32_t floats)
{
    os::Host h;
    h.mem = arena; h.size = floats;
    return Player::make(obj, h) ? h.used_floats() : 0;
}
EXPORT(graph_start) int graph_start(float *arena, uint32_t floats, float fs) { return start(arena, floats, fs); }
EXPORT(graph_process) void graph_process()
{
    slot.process(call.x, program.stereo && call.chans == 2 ? call.y : nullptr, call.n, call.on != 0, call.kn, call.k_ctl, call.bpm);
}
#else
extern "C" void __cxa_pure_virtual() { for (;;) {} }
extern "C" int *__errno(void) { static int e; return &e; }
extern "C" __attribute__((section(".text.osfx_entry"), used)) void osfx_entry(osfx_call *c)
{
    if (c->op == OSFX_OP_START) {
        c->result = start(c->arena, c->arena_floats, c->fs) ? 1 : 0;
    } else if (c->op == OSFX_OP_PROCESS) {
        int n = c->n > OSFX_MAX_BLOCK ? OSFX_MAX_BLOCK : c->n;
        slot.process(c->x, program.stereo && c->chans == 2 ? c->y : nullptr, n, c->on != 0, c->kn, c->k_ctl, c->bpm);
        c->result = 1;
    }
}
#endif
