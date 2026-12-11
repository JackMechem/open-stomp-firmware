/* Tuner: the pitch of the dry input. Hardware-independent (the firmware and the desktop harness share it).
 *
 * tuner_feed() runs in the audio interrupt and only filters and stores samples; tuner_poll() runs in the main loop,
 * analyses the latest audio (about every 10 ms) and keeps the reading steady (note hysteresis, median, smoothing, a
 * short hold after the note stops). Range 25..1300 Hz: a 5-string bass's low B (31 Hz) and drop tunings down to
 * low A (27.5 Hz), up to a guitar's high notes and 12th-fret harmonics. Details: dsp/tuner.cpp. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define TUNER_FS     48000
#define TUNER_LO_HZ  25.0f
#define TUNER_HI_HZ  1300.0f

struct tuner_reading {
    uint8_t valid;          /* a note to show (live, or held for a moment after the signal stopped) */
    uint8_t live;           /* the note is sounding now (0: held) */
    int16_t note;           /* MIDI note number (69 = A4), when valid */
    float cents;            /* from that note, smoothed: about -60..+60 (the note changes past +-60) */
    float hz;               /* smoothed frequency */
    float level_db;         /* input RMS of the latest window, dBFS (-120: silence) */
};

/* Forget the reading and restart the capture (call when the tuner opens; the interrupt applies it at its next feed). */
void tuner_reset(void);
/* Audio interrupt: n samples of the dry input (-1..1), any block size. */
void tuner_feed(const float *x, int n);
/* Main loop: if at least 10 ms of new audio has arrived, analyse and update *r (returns 1), else return 0 (r unchanged).
 * a4_hz: the reference pitch. */
int tuner_poll(float a4_hz, struct tuner_reading *r);

/* One analysis of the latest audio without the tracking (tests): the frequency (0: no pitch), its clarity (0..1, the
 * normalised autocorrelation at the period) and the level. Returns 0 until enough audio has arrived. */
int tuner_estimate(float *hz, float *clarity, float *level_db);

/* Note helpers. */
const char *tuner_note_name(int note);     /* "C", "C#", ... */
int tuner_note_octave(int note);           /* scientific pitch: A4 = 69, E1 = 28 */

#ifdef __cplusplus
}
#endif
