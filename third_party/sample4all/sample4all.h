/* sample4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

enum { SA_PADS = 16, SA_KITS = 3, SA_PRESETS = 22 };
/* presets 0-2 and 7-21 are drum kits, 3-6 pitched instruments (1.25 added the kits after
 * the instruments so songs keep their preset numbers) */
static inline int sa_kit(int p) { return p < SA_KITS || p >= 7; }
enum { SA_TUNE, SA_START, SA_LENGTH, SA_REVERSE, SA_TONE, SA_GAIN, SA_VELOCITY, SA_MODE };
enum { SA_SHOT, SA_GATE, SA_LOOP };
typedef struct {
    const char *name;
    uint8_t macro[8], adsr[4];
} SaPreset;
extern const SaPreset sa_presets[SA_PRESETS];
extern const char *const sa_macros[8], *const sa_pad_names[SA_PADS];
extern const uint8_t sa_notes[SA_PADS];
int sa_pad(int note);                        /* GM note -> pad, -1 if unmapped */
int sa_mode(float value);
float sa_tune(float value);                  /* normalised macro -> semitones */

typedef struct {
    const float *pcm;                        /* immutable mono or interleaved stereo */
    int frames, channels, rate;
} SaSource;
void sa_init(void);                          /* once before audio starts */
/* sa_init in parts: sa_plan once, then sa_work on as many threads as you like; ready when all of them return */
void sa_plan(void);
void sa_work(void);
SaSource sa_factory(int preset, int pad);
typedef struct {
    double pos, step, inverse;
    int first, end, mode, choke, fade, fade_delay;
    float low, velocity, fade_gain;
} SaVoice;
/* Host owns voices and PCM. Pass the same source throughout a voice's life.
 * m[8] values are 0..1. Start, length, mode, direction, velocity and tune
 * latch at trigger time. Tone and gain follow the controls during playback. */
int sa_start(SaVoice *v, SaSource src, int output_rate, int kit, int note, int velocity, const float *m);
void sa_choke(SaVoice *v, int delay);
int sa_next(SaVoice *v, SaSource src, const float *m, float *out);
