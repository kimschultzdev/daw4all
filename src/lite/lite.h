/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* lite.h -- WAVE4ALL LITE, the built-in synthesizer (lite.cpp), since 1.3.4.
 *
 * A channel with Track.voice = 1 plays it. Channels of older songs have voice = 0 and keep the
 * voice they were made with (synth.c), so those songs sound as they always did.
 *
 * Threads: lite_init, lite_note_on / off and lite_all_off run where the audio is rendered.
 * lite_render may run on several threads at once, one per channel: a channel's voices, its chorus
 * and nothing else are touched, so the result does not depend on who rendered what. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum { LITE_TABLES = 25, LITE_FILTERS = 9, LITE_SHAPES = 5, LITE_DESTS = 6, LITE_POOL = 64 };
extern const char *const lite_filter_name[LITE_FILTERS];
extern const char *const lite_dest_name[LITE_DESTS];
extern const char *const lite_shape_name[LITE_SHAPES];
extern const char *const lite_step_name[];          /* LFO SYNC: the note lengths */

void lite_plan(int rate);                           /* once, then lite_work on as many threads as you like */
void lite_work(void);
void lite_voices_max(int n);                        /* 4 .. LITE_POOL notes at once, all channels together */
int  lite_voices_limit(void);
void lite_note_on(int t, int note, int vel, int delay, int gate, int mono, const float *p);
void lite_note_off(int t, int note);                /* note < 0: all of them */
void lite_all_off(int t, int hard);                 /* t < 0: every channel */
int  lite_active(int t);                            /* is there anything to render (notes or a chorus tail) */
int  lite_voices(int t);                            /* notes sounding, t < 0: every channel */
int  lite_held(void);
/* adds n (<= 128) samples of channel t; p = its settings, 0..1 (P_*) */
int  lite_render(int t, float *l, float *r, int n, const float *p, double bpm);

/* what the knobs mean, for the screen */
int  lite_table(float v);
const char *lite_table_name(int table);
int  lite_unison(float v);
int  lite_filter(float v);
int  lite_dest(float v);
int  lite_shape(float v);
int  lite_step(float rate);                         /* LFO SYNC: index into lite_step_name */
float lite_detune_cents(float v);
void lite_wave_shape(int table, float pos, float *out, int n);           /* one cycle, -1..1 */
float lite_filter_gain(int type, float cutoff_hz, float res, float hz);  /* response, linear */
#ifdef __cplusplus
}
#endif
