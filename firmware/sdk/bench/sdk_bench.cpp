/* The SDK effects next to the firmware's own, compiled for the pedal (the firmware's flags) and timed by
 * tests/sdk_cost.py in the emulator: one block of each, the same input and knobs. */
#include "fx_types.h"
#include "od_fx.h"
#include "os4_fir.h"
#include "../effects/chorus.h"
#include "../effects/analog_delay.h"
#include "../effects/red_drive.h"
#include "../os/slot.h"

extern "C" void __cxa_pure_virtual() { for (;;) {} }

static const float FS = 48000.0f;
constexpr int N = 32;
static fxt::Mod old_mod;
static fxt::Delay old_dly;
static odfx::OdFx old_od;
static float mod_mem[fxt::Mod::LEN], dly_mem[fxt::Delay::LEN];
static float up_coef[160], up_state[160 / 4 + 64 - 1], down_state[160 + 4 * 64 - 1], ubuf[4 * 64];
static arm_fir_interpolate_instance_f32 up;
static arm_fir_decimate_instance_f32 down;

static float arena[(1u << 18) + 4096], ch_mem[4096];
alignas(16) static unsigned char s_ch[sizeof(Chorus)], s_dl[sizeof(AnalogDelay)], s_dr[sizeof(RedDrive)];
static os::Slot ch, dl;                            /* (chorus and delay: with the host's side, as the firmware's) */
static os::Instance *dr;

extern "C" {
float bench_in[N], bench_out[N];
float bench_k[4];                                  /* the knobs, 0..1: mapped to each effect's range below */

int bench_setup(void)
{
    old_mod.init(mod_mem, FS);
    old_dly.init(dly_mem, FS);
    old_dly.amt = 1.0f; old_dly.send = 1.0f;
    old_od.init(FS);
    for (int i = 0; i < 160; i++) up_coef[i] = os4_fir[i] * 4;
    arm_fir_interpolate_init_f32(&up, 4, 160, up_coef, up_state, N);
    arm_fir_decimate_init_f32(&down, 160, 4, os4_fir, down_state, 4 * N);
    static float dr_mem[64];
    os::Host h;
    h.fs = FS; h.mem = dr_mem; h.size = 64;
    dr = RedDrive::make(s_dr, h);
    return ch.start(os_effect_Chorus, s_ch, ch_mem, 4096, FS, N) && dl.start(os_effect_AnalogDelay, s_dl, arena, sizeof arena / 4, FS, N) && dr;
}
static const float KC = 32.0f / (32.0f + 480.0f);
void old_chorus(void)
{
    float kn[5] = {0.1f + 4.9f * bench_k[0], bench_k[1], bench_k[2], 0, 0};
    for (int i = 0; i < N; i++) bench_out[i] = bench_in[i];
    old_mod.process(bench_out, N, true, fxt::MOD_CHORUS, kn, KC);
}
void sdk_chorus(void)
{
    float kn[3] = {0.1f + 4.9f * bench_k[0], bench_k[1], bench_k[2]};
    for (int i = 0; i < N; i++) bench_out[i] = bench_in[i];
    ch.process(bench_out, N, true, kn, KC);
}
void old_delay(void)
{
    float kn[4] = {1.05f * bench_k[1], bench_k[2], bench_k[3], 0};
    for (int i = 0; i < N; i++) bench_out[i] = bench_in[i];
    old_dly.process(bench_out, N, true, fxt::DLY_ANALOG, 20.0f + 980.0f * bench_k[0], kn, KC);
}
void sdk_delay(void)
{
    float kn[4] = {20.0f + 980.0f * bench_k[0], 1.05f * bench_k[1], bench_k[2], bench_k[3]};
    for (int i = 0; i < N; i++) bench_out[i] = bench_in[i];
    dl.process(bench_out, N, true, kn, KC);
}
void old_drive(void)
{
    float kn[4] = {bench_k[0], bench_k[1], bench_k[2], 0};
    old_od.process(odfx::T_RED_DRIVE, kn, bench_in, bench_out, N, KC, &up, &down, ubuf);
}
void sdk_drive(void)
{
    float kn[3] = {bench_k[0], bench_k[1], bench_k[2]};
    dr->render(bench_in, bench_out, N, kn, KC);
}
}
