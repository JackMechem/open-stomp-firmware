#include "usb_audio.h"
#include "tusb.h"

#define FRAME_BYTES (USB_AUDIO_CH * USB_AUDIO_SUBSLOT)
#define MAX_BLOCK   64
#define VOL_MIN     (-64 * 256)          /* 1/256 dB, like stock's 0..64 = -64..0 dB */
#define VOL_RES     256

static volatile uint8_t rec_on, play_on, play_primed;
static volatile uint32_t underruns, rec_blocks, play_blocks;
/* feature units: [0] = capture (2), [1] = playback (5); channel 0 = master, 1, 2 */
static uint8_t mute[2][3];
static int16_t vol[2][3];
static volatile float gain[2][2] = {{1, 1}, {1, 1}};

static float db_to_gain(int v)                           /* 1/256 dB, whole dB steps, -64..0 */
{
    int steps = (-v + VOL_RES / 2) / VOL_RES;
    float g = 1.0f;
    for (int i = 0; i < steps; i++) g *= 0.891250938f;   /* 10^(-1/20) */
    return g;
}
static void update_gains(int u)
{
    for (int c = 0; c < 2; c++)
        gain[u][c] = (mute[u][0] || mute[u][1 + c]) ? 0.0f : db_to_gain(vol[u][0]) * db_to_gain(vol[u][1 + c]);
}

/* ---- the DSP side --------------------------------------------------------------------------- */
static inline int32_t to_s32(float x)
{
    float v = x * 2147483648.0f;
    if (v >= 2147483520.0f) return 2147483520;
    if (v <= -2147483648.0f) return (int32_t)0x80000000;
    return (int32_t)v;
}

void usb_audio_record(const float *l, const float *r, int n)
{
    if (!rec_on || n > MAX_BLOCK) return;
    int32_t buf[MAX_BLOCK * USB_AUDIO_CH];
    float gl = gain[0][0], gr = gain[0][1];
    for (int i = 0; i < n; i++) { buf[2 * i] = to_s32(l[i] * gl); buf[2 * i + 1] = to_s32(r[i] * gr); }
    tud_audio_write(buf, (uint16_t)(n * FRAME_BYTES));
    rec_blocks++;
}

void usb_audio_play(float *l, float *r, int n)
{
    int got = 0;
    if (play_on && n <= MAX_BLOCK) {
        uint32_t have = tud_audio_available() / FRAME_BYTES;
        /* start (and restart after running dry) only once the FIFO is half full: TinyUSB's feedback holds it there */
        if (!play_primed && have >= CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ / FRAME_BYTES / 2) play_primed = 1;
        if (play_primed) {
            int32_t buf[MAX_BLOCK * USB_AUDIO_CH];
            got = tud_audio_read(buf, (uint16_t)(n * FRAME_BYTES)) / FRAME_BYTES;
            float gl = gain[1][0] * (1.0f / 2147483648.0f), gr = gain[1][1] * (1.0f / 2147483648.0f);
            for (int i = 0; i < got; i++) { l[i] = (float)buf[2 * i] * gl; r[i] = (float)buf[2 * i + 1] * gr; }
            if (got < n) { underruns++; play_primed = 0; }
            play_blocks++;
        }
    }
    for (int i = got; i < n; i++) l[i] = r[i] = 0.0f;
}

void usb_audio_get_stats(struct usb_audio_stats *s)
{
    s->rec = rec_on; s->play = play_on;
    s->rec_mute = mute[0][0]; s->play_mute = mute[1][0];
    s->rec_db = (int16_t)(vol[0][0] / 256); s->play_db = (int16_t)(vol[1][0] / 256);
    s->play_fifo = play_on ? tud_audio_available() / FRAME_BYTES : 0;
    s->underruns = underruns; s->rec_blocks = rec_blocks; s->play_blocks = play_blocks;
}

/* ---- TinyUSB callbacks (control requests run in tud_task, i.e. the main loop) ---------------- */
bool tud_audio_set_itf_cb(uint8_t rhport, tusb_control_request_t const *req)
{
    (void)rhport;
    uint8_t itf = tu_u16_low(req->wIndex), alt = tu_u16_low(req->wValue);
    if (itf == 1) { if (alt) tud_audio_clear_ep_in_ff(); rec_on = alt != 0; }
    if (itf == 2) { play_primed = 0; if (alt) tud_audio_clear_ep_out_ff(); play_on = alt != 0; }
    return true;
}

bool tud_audio_set_itf_close_ep_cb(uint8_t rhport, tusb_control_request_t const *req)
{
    (void)rhport;
    uint8_t itf = tu_u16_low(req->wIndex);
    if (itf == 1) rec_on = 0;
    if (itf == 2) { play_on = 0; play_primed = 0; }
    return true;
}

void tud_audio_feedback_params_cb(uint8_t func_id, uint8_t alt_itf, audio_feedback_params_t *p)
{
    (void)func_id; (void)alt_itf;
    p->method = AUDIO_FEEDBACK_METHOD_FIFO_COUNT;
    p->sample_freq = USB_AUDIO_RATE;
}

static int fu_index(uint8_t entity) { return entity == UA_FU_REC ? 0 : entity == UA_FU_PLAY ? 1 : -1; }

bool tud_audio_get_req_entity_cb(uint8_t rhport, tusb_control_request_t const *req)
{
    uint8_t ch = tu_u16_low(req->wValue), sel = tu_u16_high(req->wValue), entity = tu_u16_high(req->wIndex);
    if (entity == UA_CLOCK) {
        if (sel == AUDIO20_CS_CTRL_SAM_FREQ && req->bRequest == AUDIO20_CS_REQ_CUR) {
            audio20_control_cur_4_t cur = {.bCur = tu_htole32(USB_AUDIO_RATE)};
            return tud_audio_buffer_and_schedule_control_xfer(rhport, req, &cur, sizeof cur);
        }
        if (sel == AUDIO20_CS_CTRL_SAM_FREQ && req->bRequest == AUDIO20_CS_REQ_RANGE) {
            audio20_control_range_4_n_t(1) range = {.wNumSubRanges = tu_htole16(1)};
            range.subrange[0].bMin = USB_AUDIO_RATE; range.subrange[0].bMax = USB_AUDIO_RATE; range.subrange[0].bRes = 0;
            return tud_audio_buffer_and_schedule_control_xfer(rhport, req, &range, sizeof range);
        }
        if (sel == AUDIO20_CS_CTRL_CLK_VALID && req->bRequest == AUDIO20_CS_REQ_CUR) {
            audio20_control_cur_1_t cur = {.bCur = 1};
            return tud_audio_buffer_and_schedule_control_xfer(rhport, req, &cur, sizeof cur);
        }
        return false;
    }
    int u = fu_index(entity);
    if (u < 0 || ch > 2) return false;
    if (sel == AUDIO20_FU_CTRL_MUTE && req->bRequest == AUDIO20_CS_REQ_CUR) {
        audio20_control_cur_1_t cur = {.bCur = mute[u][ch]};
        return tud_audio_buffer_and_schedule_control_xfer(rhport, req, &cur, sizeof cur);
    }
    if (sel == AUDIO20_FU_CTRL_VOLUME && req->bRequest == AUDIO20_CS_REQ_CUR) {
        audio20_control_cur_2_t cur = {.bCur = (int16_t)tu_htole16((uint16_t)vol[u][ch])};
        return tud_audio_buffer_and_schedule_control_xfer(rhport, req, &cur, sizeof cur);
    }
    if (sel == AUDIO20_FU_CTRL_VOLUME && req->bRequest == AUDIO20_CS_REQ_RANGE) {
        audio20_control_range_2_n_t(1) range = {.wNumSubRanges = tu_htole16(1)};
        range.subrange[0].bMin = VOL_MIN; range.subrange[0].bMax = 0; range.subrange[0].bRes = VOL_RES;
        return tud_audio_buffer_and_schedule_control_xfer(rhport, req, &range, sizeof range);
    }
    return false;
}

bool tud_audio_set_req_entity_cb(uint8_t rhport, tusb_control_request_t const *req, uint8_t *buf)
{
    (void)rhport;
    uint8_t ch = tu_u16_low(req->wValue), sel = tu_u16_high(req->wValue), entity = tu_u16_high(req->wIndex);
    if (req->bRequest != AUDIO20_CS_REQ_CUR) return false;
    if (entity == UA_CLOCK)                                /* only 48 kHz */
        return sel == AUDIO20_CS_CTRL_SAM_FREQ && tu_unaligned_read32(buf) == USB_AUDIO_RATE;
    int u = fu_index(entity);
    if (u < 0 || ch > 2) return false;
    if (sel == AUDIO20_FU_CTRL_MUTE) mute[u][ch] = buf[0] ? 1 : 0;
    else if (sel == AUDIO20_FU_CTRL_VOLUME) {
        int v = (int16_t)tu_unaligned_read16(buf);
        vol[u][ch] = (int16_t)(v < VOL_MIN ? VOL_MIN : v > 0 ? 0 : v);
    } else return false;
    update_gains(u);
    return true;
}
