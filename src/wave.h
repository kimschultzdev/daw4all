/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* wave.h -- the WAVE engine (wave.cpp): wave4all's sound engine as a channel instrument. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

#define WAVE_KNOBS 8          /* P_M1..P_M8 */
#define WAVE_NAME 64          /* longest sound name a song keeps, with the 0 */
#define WAVE_MAX_TRACKS 16

/* The first seven panels are the performance controls, strip and shortcuts.
 * Each subsequent module has six slots. Slot numbers are part of the song format. */
enum { WAVE_FIRST = 7, WAVE_MODULES = 12, WAVE_SLOTS = WAVE_MODULES * 6,
       WAVE_PANELS = WAVE_FIRST + WAVE_MODULES, WAVE_PARAM = 500 };
typedef struct { unsigned char slot[WAVE_SLOTS]; } WaveEdits; /* zero = exact preset, else value + 1 */
int wave_alias(int t, int slot);    /* shared performance knob or -1 */
int wave_setting(int t, int slot, const WaveEdits *ed, const unsigned char *knobs);
int wave_steps(int t, int slot);     /* 0 = continuous */
const char *wave_label(int t, int slot);
void wave_value_text(int t, int slot, const WaveEdits *ed, const unsigned char *knobs, char *out, int n);
void wave_graph(int t, int module, const WaveEdits *ed, const unsigned char *knobs,
                float *points, int n, char *info, int len);
void wave_snapshot(int t, const WaveEdits *ed);  /* audio: before dispatching render jobs */

/* UI thread */
int  wave_init(int rate, int max_tracks, const char *preset_dir);   /* presets found */
void wave_set_max(int n);
int  wave_max(void);
/* sounds are numbered 0.. in name order; the number is only valid while the app runs */
int  wave_preset_count(void);
const char *wave_preset_name(int i);
const char *wave_preset_style(int i);     /* the file's preset_style: "Bass", "SFX"... */
int  wave_preset_cat(int i);              /* ENG_SYNTH .. ENG_PLUCK */
int  wave_preset_find(const char *name);  /* -1 = not in the folder */
int  wave_preset_first(int cat);          /* 0 when the category is empty */
/* songs before 1.3 stored a position in the bundled list: position <-> name */
const char *wave_factory_name(int cat, int n);
int  wave_factory_index(int cat, const char *name);
int  wave_count(void);                    /* instances in use */
int  wave_has(int t);
int  wave_loaded(int t);                  /* the sound track t's instance holds, -1 = none */
int  wave_bank(int t);
int  wave_attach(int t, int i, int bank, unsigned char knobs_out[WAVE_KNOBS]);   /* 0 = none free */
void wave_detach(int t);
void wave_park(int t);                    /* as wave_detach, but its engine stays ready for the next channel */
void wave_spare_build(void);              /* any thread, one at a time: an engine for the next channel */
int  wave_spare_ready(void);
void wave_spare_drop(int used_only);
void wave_spare_wait(void);               /* gen.c: until the builder is done */
void wave_move(int from, int to);
int  wave_knob_default(int t, int k);     /* the loaded sound's own value, 0..127, -1 = none loaded */
void wave_wakes(int t, int on);           /* a control of a module the sound leaves off switches it on when turned */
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