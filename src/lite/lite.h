/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* lite.h -- WAVE4ALL LITE, the built-in synthesizer (lite.cpp), since 1.3.4.
 *
 * A channel with Track.voice = 1 plays it. Channels of older songs have voice = 0 and keep the
 * voice they were made with (synth.c), so those songs sound as they always did.
 *
 * Threads: lite_init, lite_note_on / off and lite_all_off run where the audio is rendered.
 * Only lite_group may run on several threads at once. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum { LITE_TABLES = 25, LITE_FILTERS = 9, LITE_SHAPES = 5, LITE_DESTS = 6, LITE_POOL = 240 };
extern const char *const lite_filter_name[LITE_FILTERS];
extern const char *const lite_dest_name[LITE_DESTS];
extern const char *const lite_shape_name[LITE_SHAPES];
extern const char *const lite_step_name[];          /* LFO SYNC: the note lengths */

void lite_plan(int rate);                           /* once, then lite_work on as many threads as you like */
void lite_work(void);
void lite_voices_max(int n);                        /* 4 .. LITE_POOL notes at once, all channels together */
int  lite_voices_limit(void);
void lite_note_on(int t, int note, int vel, int delay, int gate, int mono, const float *p);
void lite_note_expr(int t, int note, int vel, int delay, int gate, int mono, const float *p, int accent);
void lite_note_off(int t, int note);                /* note < 0: all of them */
void lite_all_off(int t, int hard);                 /* t < 0: every channel */
int  lite_active(int t);                            /* is there anything to render (notes or a chorus tail) */
int  lite_voices(int t);                            /* notes sounding, t < 0: every channel */
int  lite_held(void);
/* One segment of n (<= 128) samples: lite_begin on the audio thread says how many groups there are, every
 * lite_group(0 .. groups - 1) once on any thread, then lite_end adds each channel up. p[t] = the settings
 * of channel t, 0..1 (P_*). The result does not depend on who rendered what. */
int  lite_begin(int tracks, const float (*p)[NPARAMS], int n, double bpm);
void lite_group(int g);
int  lite_end(int t, float *l, float *r);           /* 0 = the channel had nothing */
/* the same for channel t alone, all in one go */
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
