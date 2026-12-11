/* USB audio (UAC2) glue between TinyUSB's audio class and the DSP interrupt. See analysis/usb-audio.md.
 * usb_audio_record / usb_audio_play run in the DSP interrupt, once per block; TinyUSB moves the packets in the
 * USB interrupt (a FIFO in each direction, single producer / single consumer). */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* entity IDs, as stock */
enum { UA_IT_MIC = 1, UA_FU_REC = 2, UA_OT_USB = 3, UA_IT_USB = 4, UA_FU_PLAY = 5, UA_OT_SPK = 6, UA_CLOCK = 16 };

/* n frames to the computer (left, right; nothing is sent while it isn't recording) */
void usb_audio_record(const float *l, const float *r, int n);
/* n frames from the computer into l, r (silence while it isn't playing, or while the FIFO refills) */
void usb_audio_play(float *l, float *r, int n);

struct usb_audio_stats {
    uint8_t rec, play;            /* streams the computer has open */
    uint8_t rec_mute, play_mute;  /* master mute set by the computer */
    int16_t rec_db, play_db;      /* master volume, dB */
    uint32_t play_fifo;           /* frames waiting in the playback FIFO */
    uint32_t underruns;           /* playback blocks short of data (after it had started) */
    uint32_t rec_blocks, play_blocks;
};
void usb_audio_get_stats(struct usb_audio_stats *s);

#ifdef __cplusplus
}
#endif
