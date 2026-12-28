#!/usr/bin/env python3
"""The Effect Builder's player (firmware/sdk/graph), built for the Manager: python3 tools/graph.py OUTDIR
  player.osfx   the module every built effect is a copy of (the Manager writes its program, name, knobs and memory)
  player.wasm   the same code for the browser, to listen with and to find out how much memory a program takes
Needs what osfx.py needs, and for player.wasm Zig as the compiler (pip install ziglang; ZIG="python3 -m ziglang")."""
import os
import shlex
import subprocess
import sys

import osfx

GRAPH = os.path.join(osfx.SDK, "graph")
STACK = 2048                                        # (tests/graph_check.py measures what programs use)


def module(d):
    cxx, dsp = osfx.make_var("CXXFLAGS"), osfx.make_var("DSPFLAGS")
    elf = os.path.join(d, "player.elf")
    osfx.sh(["arm-none-eabi-g++", *cxx.split(), *os.environ.get("OPT", "-Os").split(), "-Wno-error", "-I" + osfx.SDK, "-nostdlib", "-Wl,-q", "-Wl,--gc-sections", "-T",
             os.path.join(osfx.SDK, "module/module.ld"), os.path.join(GRAPH, "entry.cpp"), *osfx.arm_objs(d, dsp), "-lm", "-lgcc",
             "-o", elf], "building player.osfx", cwd=osfx.FW)
    inf = dict(name="Effect", kind="Other", id="my.effect", author="", version=1, memory=0, ring_out=False, stereo=False, knobs=[])
    f = osfx.pack(elf, inf, STACK, 0)
    os.remove(elf)
    return f


def wasm(d):
    zig = shlex.split(os.environ.get("ZIG", f"{sys.executable} -m ziglang"))
    out = os.path.join(d, "player.wasm")
    cm = os.path.join(osfx.TP, "CMSIS-DSP")
    subprocess.run([*zig, "c++", "-target", "wasm32-wasi", "-O2", "-mexec-model=reactor", "-std=c++17", "-fno-exceptions", "-fno-rtti",
                    "-fno-math-errno", "-w", "-s", "-D__GNUC_PYTHON__", "-DARM_MATH_LOOPUNROLL", "-I" + os.path.join(cm, "Include"), "-I" + os.path.join(cm, "PrivateInclude"),
                    "-I" + os.path.join(osfx.FW, "dsp"), "-I" + osfx.SDK, os.path.join(GRAPH, "entry.cpp"),
                    *(x for c in osfx.CMSIS_SRC for x in ("-x", "c++", c)), "-o", out], check=True)
    return out


if __name__ == "__main__":
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    f = module(d)
    for o in os.listdir(d):
        if o.endswith(".o"):
            os.remove(os.path.join(d, o))
    open(os.path.join(d, "player.osfx"), "wb").write(f)
    print(f"player.osfx: {len(f):,} bytes; player.wasm: {os.path.getsize(wasm(d)):,} bytes")
