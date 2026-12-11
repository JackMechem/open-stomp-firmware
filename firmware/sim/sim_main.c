/* The firmware's main.c for the browser (sim/sim.c), with what its audio interrupt would add to the UI. */
#include "../apps/v7-ui/main.c"

/* The DSP load the footer shows, in tenths of %: the overload guard's own costs (ovl_cost, measured on the pedal, a
 * little on the high side) for the blocks on in the chain, scaled to about what the pedal shows. */
int sim_dsp_tenths(void)
{
    if (tun_on) return 150;
    float l = 2.0f;
    for (int k = 0; k < chain_len; k++) {
        int b = chain_list[k];
        float on = b < DSP_BLOCKS ? *base_on[b] : x_on[b - DSP_BLOCKS];
        if (on > 0.5f) l += ovl_cost(b) * 0.85f;
    }
    return (int)(l * 10.0f);
}
/* ... as the DSP interrupt's cycles in a block (main() measured the block: dsp_period) */
uint32_t sim_dsp_cycles(void) { return (uint32_t)((uint64_t)sim_dsp_tenths() * dsp_period / 1000u); }

/* An audio block's share of it: the overload guard, before the chain would run (proc). */
void sim_audio_block(void)
{
    if (!tun_on) ovl_guard(chain_len);
}
