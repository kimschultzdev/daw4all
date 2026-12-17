/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* wave.h -- the WAVE engine (wave.cpp): wave4all's sound engine as a channel instrument. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

#define WAVE_KNOBS 8          /* P_M1..P_M8 */
#define WAVE_NCATS 6          /* SYNTH BASS KEYS PAD LEAD PLUCK (= ENG_SYNTH..ENG_PLUCK) */
#define WAVE_MAX_TRACKS 16

/* UI thread */
int  wave_init(int rate, int max_tracks, const char *preset_dir);   /* presets found */
void wave_set_max(int n);
int  wave_max(void);
int  wave_preset_count(int cat);
const char *wave_preset_name(int cat, int i);
int  wave_count(void);                    /* instances in use */
int  wave_has(int t);
int  wave_attach(int t, int cat, int i, unsigned char knobs_out[WAVE_KNOBS]);   /* 0 = none free */
void wave_detach(int t);
void wave_move(int from, int to);
const char *wave_knob_name(int t, int k);
void wave_knob_text(int t, int k, int v127, char *buf, int len);

/* audio thread */
int  wave_live(int t);
void wave_note(int t, int note, int vel, int delay, int on);
void wave_all_off(int t, int hard);      /* t < 0 = every instance */
int  wave_render(int t, float *l, float *r, int n, const float *p, double bpm);
int  wave_voices(void);

#ifdef __cplusplus
}
#endif
