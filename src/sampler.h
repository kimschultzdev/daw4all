/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* sampler.h -- SAMPLER, the instrument sampler, since 1.3.5: sampler.c plays, sounds.c holds the library.
 *
 * An instrument is one FLAC with all its recordings one after the other, and a list of zones: which keys and
 * velocities a recording covers, its own pitch, its loop. A channel plays an instrument or a file of the
 * user's own, as KEYBOARD, ONE SHOT or SLICES (the file cut in up to 16 parts, one per key from C2).
 *
 * A channel with Track.voice = SMP_VOICE plays it. Songs from before 1.3.5 have 0 or 1 there and keep the old
 * sampler (render_sampler in synth.c). Track.wsound = the instrument + 1 (saved by name), 0 = the user's own file:
 * sa_slot[0][0] - 1 in the sample pool. The settings of a slice are sa_pp[slice], as for a drum pad. */
#pragma once
#include "song.h"

/* what the shared settings mean on a SAMPLER channel */
enum { SMP_START = P_M1, SMP_END = P_M2, SMP_LOOP = P_M3, SMP_LOOPA = P_M4, SMP_LOOPB = P_M5, SMP_XFADE = P_M6, SMP_TUNE = P_M7, SMP_CUTOFF = P_M8,
       SMP_RES = P_LEVEL1, SMP_FENV = P_LEVEL2, SMP_REVERSE = P_DETUNE, SMP_MODE = P_NOISE, SMP_VOICES = P_SUB, SMP_CUT = P_FM, SMP_FADE = P_PITCH2, SMP_FINE = P_WIDTH };
enum { SMP_VOICE = 2 };
enum { SMP_KEYS, SMP_ONESHOT, SMP_SLICE, SMP_MODES };
enum { SMP_OFF, SMP_FORWARD, SMP_PINGPONG, SMP_LOOPS };
enum { SMP_POLY, SMP_MONO, SMP_LEGATO, SMP_POLYS };
enum { SMP_LP12, SMP_LP24, SMP_HP, SMP_BP, SMP_FILTERS };
enum { SMP_TO_PITCH, SMP_TO_FILTER, SMP_TO_LEVEL, SMP_TO_PAN, SMP_DESTS };
enum { SMP_CUTS = 4, SMP_NSLICE = 16, SMP_ROOT_SLICE = 36, SMP_POOL = 64 };
static inline int smp_pick(float v, int n) { int i = (int)(v * n); return i < 0 ? 0 : i >= n ? n - 1 : i; }     /* a setting with n choices, v 0..1 */
extern const char *const smp_mode_name[SMP_MODES], *const smp_loop_name[SMP_LOOPS], *const smp_poly_name[SMP_POLYS], *const smp_filter_name[SMP_FILTERS],
                  *const smp_dest_name[SMP_DESTS], *const smp_cut_name[SMP_CUTS];

typedef struct {
    uint8_t  lo, hi, root, vlo, vhi, take;      /* keys lo..hi, recorded at root; velocities; repeats of the same note alternate */
    int8_t   cents;                             /* how far the recording is off its root */
    uint32_t at, frames;                        /* where it is in the file */
    uint32_t loopa, loopb;                      /* its loop, 0 0 = none */
} SmpZone;
typedef struct { uint32_t at[SMP_NSLICE + 1]; int n; } SmpCuts;
typedef struct {
    char     name[32], file[64], info[120];
    uint8_t  cat, ch, home;                     /* category, channels of the file, the key that shows it best */
    int      rate, nz;
    uint32_t frames;
    SmpZone *z;
    uint8_t  p[NPARAMS]; int8_t trim;           /* the preset: everything but the mixer strip */
    _Atomic(const int16_t *) pcm;               /* 0 until it is loaded */
    SmpCuts  cuts[SMP_CUTS];
    _Atomic int state; uint32_t used;           /* sounds.c */
} SmpInst;

/* ---- sampler.c, on the audio thread */
void smp_snapshot(int t, const Track *tr);                      /* what channel t plays from here on */
void smp_note_on(int t, int note, int vel, int delay, int gate, const float *p);
void smp_note_off(int t, int note);                             /* note < 0: all */
void smp_all_off(int t, int hard);                              /* t < 0: every channel */
void smp_forget(const void *pcm);                               /* ends every note that reads this memory: before it is freed */
int  smp_voices(int t);
int  smp_held(void);
int  smp_render(int t, float *l, float *r, int n, const float *p);      /* adds; 0 = the channel had nothing */
/* for the screen: the newest note of the channel. 0 = none; pos = where it plays, 0..1 of its recording */
int  smp_playing(int t, int *note, int *zone, float *pos);
float smp_filter_gain(int type, float hz, float res, float at);
float smp_hz(float v), smp_time(float v), smp_lfo_hz(float v), smp_tune(float v), smp_fine(float v);        /* Hz, seconds, Hz, semitones (half steps of one), semitones */
void smp_find_cuts(const int16_t *s16, const float *f32, int ch, int rate, uint32_t frames, SmpCuts c[SMP_CUTS]);
int  smp_zone(const SmpInst *in, int note, int vel, unsigned turn);     /* -1 = the instrument is empty */

/* ---- sounds.c, on the UI thread */
void sounds_open(void);                                         /* reads sounds/index.txt */
void sounds_close(void);
int  sounds_count(void);
SmpInst *sounds_get(int i);
int  sounds_find(const char *name);                             /* -1 = not there */
int  sounds_cats(void);
const char *sounds_cat(int c);
void sounds_ahead(const int *id, int n);                         /* the sound menu is open: read these too, in the background */
int  sounds_need(int i, int wait);                              /* starts loading it; 1 = it is in memory */
void sounds_sync(int wait);                                     /* every channel's instrument; frees what no song uses when memory runs short */
int  sounds_loading(int i);
void smp_usual(uint8_t p[NPARAMS]);                             /* the settings of a sampler nobody touched, the mixer strip left alone */
enum { SMP_FILES = 4096 };                                      /* ids in the sound menu: instruments from 0, the song's own files from here */
void smp_apply(Track *tr, int id);                              /* < 0: the file the channel has, or the first there is */
SmpInst *smp_track_inst(const Track *tr);                       /* 0 = the user's own file, or missing */
const Sample *smp_track_file(const Track *tr);
const SmpCuts *smp_file_cuts(const Sample *s);                  /* where a file of the user's own is cut; 0 = not known yet */
enum { SMP_PP = NPARAMS };                                      /* on the page: SMP_PP + SA_TUNE .. SAP_PAN = the selected slice's own setting */
const char *smp_label(int k);                                    /* NULL: not a setting of the SAMPLER */
int  smp_choices(int k);                                        /* of a setting that switches; 0 = it turns */
int  smp_slice_get(const Track *tr, int slice, int q);          /* 0..127, the usual value where it has none */
int  track_pad_note(const Track *tr);                           /* the note the page plays: the selected pad, slice or key */
/* where the picture is, for mouse and touch: the marks and the keys */
typedef struct { int x, y, w, h, n, k[4], at[4], a0, a1, kx, kw, ky, kh; int16_t key[129]; } SmpGeo;
extern SmpGeo g_smp_geo;
static inline int smp_track(const Track *tr) { return tr->engine == ENG_SAMPLER && tr->voice == SMP_VOICE; }
static inline int smp_mode(const Track *tr) { return smp_pick(tr->p[SMP_MODE] / 127.f, SMP_MODES); }
static inline int smp_slices(const Track *tr) { return smp_track(tr) && smp_mode(tr) == SMP_SLICE; }
static inline int track_pads(const Track *tr) { return track_kit(tr) || smp_slices(tr); }        /* sixteen pads instead of a scale */
static inline int pad_note(const Track *tr, int pad) { return smp_slices(tr) ? SMP_ROOT_SLICE + pad : sa_notes[pad]; }
