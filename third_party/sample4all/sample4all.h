/* sample4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

enum { SA_PADS = 16, SA_KITS = 3, SA_PRESETS = 88, SA_CATS = 11 };
enum { SA_MADE = 22 };                       /* the presets below also exist as computed sounds (sa_factory) */
/* presets 0-2 and 7 on are drum kits, 3-6 pitched instruments (1.25 added the kits after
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
extern const char *const sa_cat_names[SA_CATS];
int sa_cat(int preset);                      /* 0 .. SA_CATS - 1 */
int sa_pad(int note);                        /* GM note -> pad, -1 if unmapped */
int sa_mode(float value);
float sa_tune(float value);                  /* normalised macro -> semitones */

typedef struct {
    const float *pcm;                        /* immutable mono or interleaved stereo */
    int frames, channels, rate;
    const int16_t *pcm16;                    /* the same in 16 bit, always interleaved stereo: read when pcm is 0 (1.2) */
    int layers;                              /* velocities recorded of this hit; 0 = not known */
} SaSource;
void sa_init(void);                          /* once before audio starts */
/* sa_init in parts: sa_plan once, then sa_work on as many threads as you like; ready when all of them return */
void sa_plan(void);
void sa_work(void);
/* or, after sa_plan, only the presets you need: builds one preset, once. Not from the audio thread. */
void sa_make(int preset);
SaSource sa_factory(int preset, int pad);
typedef struct {
    double pos, step, inverse;
    int first, end, mode, choke, fade, fade_delay;
    float low, velocity, fade_gain;
    float right, soft, fade_step;            /* sa_render (1.2) */
} SaVoice;
/* Host owns voices and PCM. Pass the same source throughout a voice's life.
 * m[8] values are 0..1. Start, length, mode, direction, velocity and tune
 * latch at trigger time. Tone and gain follow the controls during playback. */
int sa_start(SaVoice *v, SaSource src, int output_rate, int kit, int note, int velocity, const float *m);
void sa_choke(SaVoice *v, int delay);
int sa_next(SaVoice *v, SaSource src, const float *m, float *out);

/* ---- recorded kits (1.2) ------------------------------------------------------------------
 * Every kit also exists as a file, kits/NAME.flac: 44.1 kHz, 16 bit, stereo, all hits one after the
 * other. A pad has up to three velocity layers and up to four takes of the same hit, so repeats
 * differ. The host decodes the file and hands it over; sa_factory keeps the sounds of 1.1. */
enum { SA_KIT_RATE = 44100 };
typedef struct { uint8_t layer, take, stereo; uint32_t at, frames; } SaHit;
uint32_t sa_kit_frames(int preset);          /* length of its file, 0 = no file */
int sa_kit_set(int preset, const int16_t *stereo, uint32_t frames);   /* kept, not copied; 0 = not this kit's file */
int sa_kit_ready(int preset);
/* gives the memory back to the host, who frees it once no voice reads it any more (SaVoice keeps the pointer in its source) */
const int16_t *sa_kit_drop(int preset);
/* the hit for this velocity; turn counts the hits of a pad, so takes alternate. pcm16 = 0 until the kit is there */
SaSource sa_hit(int preset, int pad, int velocity, unsigned turn);
float sa_velocity(float amount, int velocity);        /* gain of a hit: SA_VELOCITY 0..1, velocity 1..127 */
/* like sa_start, for a kit's pad. choke: 1 = hats, 2 = kick; a new hit ends older ones of its group */
int sa_start_hit(SaVoice *v, SaSource src, int output_rate, int pad, int velocity, const float *m);
/* adds up to n stereo samples; env = one gain per sample, or 0. Returns how many: fewer than n = it ended */
int sa_render(SaVoice *v, SaSource src, const float *m, const float *env, float gain_l, float gain_r, float *l, float *r, int n);
