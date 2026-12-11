# Native NAM on the RT1040: feasibility (2026-12-06)

Stock runs no neural network: an AMP slot is `G2 ⊛ f(G1 ⊛ x)` (two 512-tap FIRs and a fixed saturation),
about 1k MAC/sample (open-stomp-lib docs/nam). Native NAM means running the WaveNet itself.

Per-sample cost of the local models (`tools/nam_cost.py`; CPU estimate at ~1.6 cycles/MAC, scalar FPU,
600 MHz, 48 kHz):

| Model | Channels | Layers | MAC/sample | est. CPU |
|---|---|---|---|---|
| NAM 0.7 SlimmableContainer, small submodel (all of the user's bass models, Jcm800, A2) | 3 | 23 | 1,800 | ~23 % |
| same files, full submodel | 8 | 23 | 11,960 | ~153 % |
| A1 "standard" (NAM 0.5) | 16 / 8 | 20 | 15,880 | ~203 % |

Conclusion: the full-size models cannot run in real time on a 600 MHz Cortex-M7 (even at 1 cycle/MAC the
8-channel submodel needs ~96 % of the core). The **3-channel A2 submodel**, which NAM 0.7 ships for
exactly this kind of device, should fit with room for the rest of the chain. Next: a lean C++ engine for
it, checked sample-for-sample against open-stomp-lib's WaveNet (`src/nam/wavenet.rs`, a port of
NeuralAmpModelerCore), then measured on the pedal.
