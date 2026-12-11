/* Open Stomp NAM engine: runs a model's A2-Lite submodel (one WaveNet layer array, no gating,
 * LeakyReLU/ReLU, layer1x1, head conv), as converted by tools/nam2os.py. Mono, float, any block
 * size. Static memory only: weights and per-layer history live in fixed pools (no allocation).
 * Checked against open-stomp-lib's WaveNet (a port of NeuralAmpModelerCore) by harness/nam_check. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Same checks as nam_load without touching the running model: 0 = loadable. */
int nam_validate(const void *blob, size_t len);
/* 0 = ok; <0 = rejected (bad magic/version, too big for the pools, inconsistent sizes). */
int nam_load(const void *blob, size_t len);
/* Clear the history and run silence through it (NeuralAmpModelerCore's reset + prewarm). */
void nam_reset(void);
void nam_unload(void);             /* no model: nam_process passes audio through */
void nam_process(const float *in, float *out, int n);
const char *nam_name(void);
int nam_loaded(void);
int nam_channels(void);
int nam_layers(void);
uint32_t nam_ring_floats(void);   /* history memory in use */

#ifdef __cplusplus
}
#endif
