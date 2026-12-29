/* Effect Builder: the wiring of an effect drawn in Open Stomp Manager, as data. One module (graph/player.h) holds every
 * box; the Manager writes a program into a copy of its file, so making an effect needs no compiler. The Manager's side
 * is app/src/builder/compile.ts: the two must agree (VERSION goes up when this layout or an op's meaning changes).
 *
 * Audio goes between boxes in buffers (0: silence, 1 and 2: the input), control values in cells, all 0..1. */
#pragma once
#include <stdint.h>

namespace graph {

constexpr uint32_t MAGIC = 0x4752504Fu;                            /* "OPRG" */
constexpr uint32_t VERSION = 1;
constexpr int MAX_OPS = 40, MAX_BUFS = 64, MAX_CELLS = 40, MAX_KNOBS = 8, PARAMS = 4, CONST = 0xFF;

enum class Type : uint8_t {
    None, Lfo, Envelope, Math,                                     /* make control values: out[0] is a cell */
    Gain, Level, Mix, Add, Multiply, Pan, Oscillator,
    Drive, Crush, Filter, Eq, Phaser, Pitch, Compressor, Gate, Reverb,
    Delay, DelayRead, DelayWrite,                                  /* Read and Write: a Delay inside a loop, in two
                                                                      halves (ref: the Read's op, for the Write) */
    Count
};

struct Param {                                                     /* a setting: lo, or lo..hi moved by a cell */
    uint8_t cell, log;                                             /* CONST: just lo; log: in ratios (lo, hi > 0) */
    uint16_t zero;
    float lo, hi;
};
struct Op {
    uint8_t type, mode, sync, ref;                                 /* sync: 0 off, else 1 + os::Note */
    uint8_t in[4], out[2];
    uint16_t zero;
    uint32_t mem;                                                  /* Delay: its longest time, in samples */
    Param p[PARAMS];
};
struct KnobRange { float lo, hi; uint32_t log; };                  /* as the pedal's knob, to make 0..1 of it */
struct Program {
    uint32_t magic, version;
    uint8_t nops, nbufs, ncells, nknobs;                           /* the knobs are cells 0..nknobs-1 */
    uint8_t ring_out, stereo, out_l, out_r;
    uint8_t mix_in, zero;                                          /* mix_in: buffer 1 is left and right mixed */
    uint16_t warm_ms;
    KnobRange knob[MAX_KNOBS];
    Op op[MAX_OPS];
};
static_assert(sizeof(Op) == 64 && sizeof(Program) == 20 + 96 + 64 * MAX_OPS, "program layout (compile.ts)");

} // namespace graph
