/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* song.h -- the song model (tracks, clips, notes, automation, samples).
 *
 * Everything is a fixed-size array inside one Song struct. That buys three
 * things on a 1 GB handheld:
 *   - no allocation while playing (the audio thread only reads the struct),
 *   - undo is a plain memcpy of the whole song (~280 KB, well under 1 ms),
 *   - save / load is a straight walk over the arrays.
 *
 * Time is counted in ticks: TPB ticks per beat (96 since 1.20, so a 1/16 step
 * is 24 ticks, triplets fit, and an unquantised note lands within ~5 ms at
 * 120 BPM). Files up to 1.19 ("daw4all 1.1") were saved at 24 ticks per beat
 * and are scaled on load. Clip and note positions are ticks; the audio
 * thread converts ticks to samples with the current tempo.
 *
 * Sharing with the audio thread: the UI changes the song only between
 * song_lock() / song_unlock(). The audio thread takes the same spin lock
 * with a TRY-lock once per block; if the UI happens to hold it, that block
 * schedules no new notes (voices keep sounding) and the next block catches
 * up from where scheduling stopped, so nothing is lost, only delayed by one
 * block (~1.5 ms). The audio thread never waits. */
#pragma once
#include <stddef.h>
#include "wave.h"
#include "live.h"
#include <stdint.h>
#include "../third_party/sample4all/sample4all.h"

#define TPB          96          /* ticks per beat */
#define FILE1_TPB    24          /* ticks per beat in "daw4all 1.1" files (1.1 - 1.19) */
#define STEP_TICKS   (TPB / 4)   /* one 1/16 step */
#define BAR_TICKS    (TPB * 4)   /* 4/4 only */
#define MAX_TRACKS   16
#define NMETERS      (MAX_TRACKS + 3)       /* channels, master, FX A, FX B */
/* Large on purpose: what a song costs in time and memory (undo, autosave, playback) depends on the
 * clips it has (clip_top), not on these. */
#define MAX_CLIPS    1024
#define MAX_NOTES    512         /* per clip */
#define MAX_CLIP_BARS 16
#define MAX_STEPS    (MAX_CLIP_BARS * 16)   /* automation resolution: one point per 1/16 */
#define NLANES       2           /* automation lanes per clip (the two stick axes) */
#define LANE_EMPTY   255
#define MAX_SAMPLES  128         /* loaded audio files (48 until 1.4.1) */
#define OLD_SAMPLES  48          /* how many the sampler of songs before 1.3.5 spreads its SAMPLE knob over */
#define SLICE_MOST   64          /* slices of one sound */
#define SLICE_ONE    (1 << 24)   /* slice positions are parts of the whole sound, so they fit it at any rate */
#define NSCENES      64          /* PERFORM slots per track */

/* ---- instruments ------------------------------------------------------------
 * The main engine is the wavetable synthesizer (WAVETABLE). The names SYNTH,
 * BASS, KEYS, PAD, LEAD and PLUCK are the same engine with a different preset
 * bank and category, so the preset menu reads like a normal instrument list.
 * SAMPLER plays the sample pool; MIDI OUT sends the track's notes to MIDI.
 * Numbers are saved in songs: only ever ADD at the end. */
enum { ENG_SYNTH, ENG_BASS, ENG_KEYS, ENG_PAD, ENG_LEAD, ENG_PLUCK,
       ENG_SAMPLER, ENG_MIDI, ENG_SA, NENGINES };
enum { CAT_SYNTH, CAT_BASS, CAT_KEYS, CAT_PAD, CAT_LEAD, CAT_PLUCK,
       CAT_SAMPLE, CAT_MIDI, CAT_SA, NCATS };
extern const char *CAT_NAME[NCATS];
enum { PF_MONO = 2 };   /* one voice per track (basses and leads) */

/* Track parameters, all 0..127 like MIDI so the pad, the sticks, MIDI CCs and
 * automation lanes all speak the same unit.
 * P_M1..P_M8 are the eight knobs on the SYNTH tab (their meanings depend on
 * the engine; the names come from macro_name()). The rest are edited through
 * presets, the sticks and automation. */
enum { P_M1, P_M2, P_M3, P_M4, P_M5, P_M6, P_M7, P_M8,   /* engine macros */
       P_LEVEL1, P_LEVEL2, P_DETUNE, P_DRIVE,             /* oscillator mix and drive */
       P_LFO_RATE, P_LFO_AMT, P_LFO_DEST, P_NOISE,        /* modulation */
       P_ATK, P_DEC, P_SUS, P_REL,                        /* amp / filter envelope */
       P_VOL, P_PAN, P_SENDA, P_SENDB, P_EQLO, P_EQHI,    /* mixer strip */
       P_COMP,                                            /* one-knob channel compressor, 0 = off */
       /* 1.25 LITE voice: 0 = as before 1.25 (older songs read them as 0) */
       P_PITCH2,                                          /* oscillator 2 interval: 64 + semitones (0 = unison) */
       P_FDEC,                                            /* filter envelope decay (0 = follow the amp envelope) */
       P_VELF,                                            /* velocity opens the filter */
       P_SUB,                                             /* sine one octave down */
       P_WIDTH,                                           /* stereo spread of the unison voices */
       /* 1.25 mixer strip */
       P_EQMID,                                           /* EQ mid band, a bell at 1 kHz, 64 = flat (older songs: 64) */
       P_DUCK,                                            /* sidechain ducking from the DUCK source channel, 0 = off */
       P_FATK, P_FDCY, P_FSUS, P_FREL,                   /* filter envelope ADSR (all 0 = follow the amp envelope) */
       P_LFO2_RATE, P_LFO2_AMT, P_LFO2_DEST, P_LFO2_SHAPE, /* LFO 2 */
       P_LFO_SHAPE,                                  /* LFO 1 waveform */
       P_FKEY, P_ADEPTH, P_FCURVE,
       /* 1.3.4, LITE only: 0 = off / as before */
       P_FM,                                             /* oscillator 2 bends the phase of oscillator 1 */
       P_FTYPE,                                          /* filter type (lite_filter_name) */
       P_CHORUS,                                         /* stereo chorus on the whole channel */
       P_GLIDE,                                          /* slide between held notes, 12 ms .. 0.5 s */
       P_LSYNC,                                          /* LFO rates in note lengths instead of Hz */
       P_PENV,                                           /* the filter envelope raises the pitch, up to 4 octaves */
       P_POSENV,                                         /* the filter envelope moves POSITION 1 and 2 */
       NPARAMS };

/* the mixer strip: a preset never touches these */
int param_reaches(int t, int k);         /* synth.c: does it change the channel's sound? */
static inline int param_mixer(int k) { return (k >= P_VOL && k <= P_COMP) || k == P_EQMID || k == P_DUCK; }

typedef struct {
    uint16_t t, len;                     /* audible source ticks; scheduler and editors use these */
    uint8_t pitch, vel;
    struct {
        uint16_t t, len, applied_t, applied_len;
        uint8_t vel, applied_vel;
        uint16_t mode;                    /* 0 = unprocessed; otherwise 1-based quantise preset */
    } q;                                 /* travels with this note through sorting, copies and undo */
    int8_t micro;                         /* relative ticks, never changes source window membership */
    uint8_t miss, repeats;                /* 100 - chance, hits - 1: zero is legacy playback */
    uint8_t condition:4, accent:1, slide:1;
} Note;

enum { NOTE_ALWAYS, NOTE_FIRST, NOTE_LATER, NOTE_ODD, NOTE_EVEN, NOTE_FOURTH, NOTE_CONDITIONS };
#define MICRO_LIMIT (STEP_TICKS / 2)
#define NOTE_HITS 8

/* ---- modulation matrix ---------------------------------------------------------------
 * A slot adds `amount` (-127..127) of `src` to the normalized value of track
 * parameter `dst`. Every source here is live at block rate: the track LFO, the
 * four stick axes, the mod wheel, and the face/shoulder buttons while held.
 * Nothing here is a submenu: the MATRIX tab is a list of slots. */
enum { MOD_LFO, MOD_LX, MOD_LY, MOD_RX, MOD_RY, MOD_WHEEL,
       MOD_BTN_A, MOD_BTN_B, MOD_BTN_X, MOD_BTN_Y, MOD_BTN_L1, MOD_BTN_R1, MOD_BTN_L2, MOD_BTN_R2, NMODSRC };
extern const char *MOD_SRC_NAME[NMODSRC];

/* categorised lists for the MATRIX pickers (the UI opens these instead of raw
 * cycling, so a long parameter list stays readable) */
typedef struct { const char *name; uint8_t value; } PickItem;
typedef struct { const char *name; const PickItem *items; int n; } PickCat;
#define MOD_PICK_CAT_N   4
#define PARAM_PICK_CAT_N 9
extern const PickCat g_mod_pick[MOD_PICK_CAT_N];
extern const PickCat g_param_pick[PARAM_PICK_CAT_N];

#define MAX_MODS (NMODSRC * NPARAMS)       /* room for every source on every setting: nothing is out of reach */
typedef struct { uint8_t src, dst; int8_t amount; } ModSlot;

/* Non-destructive audio clip edits. The source sample is never changed:
 * audio_clip_render() (song.c) bakes these into a cached buffer whenever
 * they change, so playback is a plain copy and costs nothing extra. */
typedef struct {
    float   start, end;          /* trim, as 0..1 of the source */
    float   gain_db;
    float   fade_in, fade_out;   /* seconds */
    int8_t  semis, cents;        /* pitch */
    uint8_t keylock;             /* 0 = repitch (speed changes, like a turntable), 1 = key-locked */
    uint8_t reverse;
    float   stretch;             /* time stretch ratio, 1 = none (2 = twice as long) */
} AudioEdit;

/* Automation over song time, one lane per channel and one for the master:
 * points (tick, 0..127) sorted by tick, a straight line between them, the
 * first / last value held before / after. Only while playing, like clip lanes,
 * which win over it for their parameter inside the clip. */
#define ENV_POINTS 128
typedef struct { int32_t t; uint8_t v; } EnvPoint;
typedef struct { uint8_t param, n; EnvPoint pt[ENV_POINTS]; } Envelope;
/* Insert fields are append-only in fm insert; COMP shares the strip knob. */
enum { INS_ORDER, INS_WET, INS_MATCH, INS_DRIVE, INS_FREQ, INS_GAIN, INS_Q,
       INS_F2, INS_G2, INS_Q2, INS_F3, INS_G3, INS_Q3, INS_COMP, INS_COUNT };
enum { INS_EQ, INS_SAT, INS_DYN, INS_LANES = 4, INS_ORDERS = 6 };
typedef struct { uint8_t v[INS_COMP]; } Insert;
enum { INS_FACTORY = 5, INS_USER = 2 };
typedef struct { Insert chain; uint8_t comp, used; } InsertPreset;
extern const Insert INS_DEFAULT;
extern const uint8_t INS_PATH[INS_ORDERS][3];
static inline int insert_band(int k) { return k >= INS_FREQ && k < INS_COMP ? (k - INS_FREQ) / 3 : -1; }
enum { MENV_VOL, MENV_RET_A, MENV_RET_B, NMENV };   /* master lane targets */
static inline float env_value(const Envelope *e, double t) {   /* -1 = no points */
    if (!e->n) return -1;
    if (t <= e->pt[0].t) return e->pt[0].v;
    for (int i = 1; i < e->n; i++)
        if (t < e->pt[i].t) {
            const EnvPoint *a = &e->pt[i - 1], *b = &e->pt[i];
            return a->v + (b->v - a->v) * (float)((t - a->t) / (double)(b->t - a->t));
        }
    return e->pt[e->n - 1].v;
}

enum { CLIP_MIDI, CLIP_AUDIO };
#define MAX_DUB 6                         /* overdub takes on one audio clip */
typedef struct { int32_t at; int16_t sample; } Dub;      /* at: where the take starts, in ticks from the clip's start (may be < 0) */
typedef struct {
    uint8_t  used, track, kind, muted;    /* per placement, never mirrored to linked copies */
    uint8_t  link;                       /* linked copies share 1..255 (0 = own notes): edit one, all change */
    int32_t  start, len;                 /* ticks, song time */
    int32_t  region_start;               /* MIDI: source tick heard at the clip's start; the PLAY WINDOW is [region_start, region_start + len) */
    int32_t  source_len;                 /* MIDI: retained source extent; notes and lanes are stored in source time */
    uint16_t nnotes;
    Note     notes[MAX_NOTES];           /* kept sorted by t (song_sort_notes) */
    uint8_t  lane_param[NLANES];         /* which track parameter each lane drives (P_*) */
    uint8_t  lane[NLANES][MAX_STEPS];    /* value per 1/16 step, LANE_EMPTY = no point */
    int16_t  sample;                     /* CLIP_AUDIO: index into the sample pool */
    AudioEdit ed;
    /* 1.4.1. A frozen clip is an audio clip that kept its notes: unfreezing only puts the kind back. */
    int32_t  frozen;                     /* 0 = no, else the tempo it was rendered at, in 1/100 BPM */
    int32_t  ring;                       /* > 0: the audio goes on past the clip's end, as long as the clip has this length */
    uint8_t  ndub;
    Dub      dub[MAX_DUB];               /* takes recorded over the clip, each a file of its own; the last one can be taken off */
} Clip;
/* Notes and automation lanes live in SOURCE time. Clip-local time (0 = the clip's start in the
 * song) is source time - region_start. Everything that goes between the two uses these. */
static inline int clip_win_end(const Clip *c) { return c->region_start + c->len; }
static inline int clip_in_window(const Clip *c, int source_t) { return source_t >= c->region_start && source_t < clip_win_end(c); }
static inline int clip_source_end(const Clip *c) {      /* the end of everything kept: window, extent, notes */
    int end = clip_win_end(c);
    if (c->source_len > end) end = c->source_len;
    for (int i = 0; i < c->nnotes; i++) if (c->notes[i].t + c->notes[i].len > end) end = c->notes[i].t + c->notes[i].len;
    return end;
}

enum { SAP_ATK = 8, SAP_PAN = 12, SA_PP = 13 };   /* per-pad settings of a sample4all kit */
typedef struct {
    char    name[12];
    uint8_t engine, preset;
    uint8_t voice;                       /* 1 = the sound was picked in 1.3.4 or later. LITE plays the new synthesizer (src/lite) then, 0 = the one
                                          * older songs were made with; DUCK follows the channel by its own level then. A drum kit: 1 = recorded, 0 = computed */
    uint8_t bank;                        /* 1: 1.3.5 WAVE voicing or kit. Absent in older projects. */
    int8_t  trim;                        /* gain before the strip in half dB, set with the sound (sound_trim); 0 in older songs */
    uint8_t p[NPARAMS];
    uint8_t mute, solo;
    uint8_t armed;                       /* record-enabled channel */
    uint8_t auto_write;                  /* write stick matrix automation while recording */
    uint8_t stick_p[2];                  /* parameters the left stick moves (x, y) */
    uint16_t nmod;                       /* modulation routes in use; the rest of mod[] is zero */
    ModSlot mod[MAX_MODS];
    uint8_t gen;                         /* GEN: 0 = off, else 1 + seq4all engine (gen.c) */
    uint8_t gen_part;                    /* GEN: 0 = every part, else 1 + part (LEAD BASS CHORDS ...) */
    uint8_t  wave;                       /* synth channel: 1 = WAVE4ALL, 0 = WAVE4ALL LITE */
    WaveEdits wed;                       /* WAVE4ALL module controls, separate from automation destinations */
    uint16_t wsound;                     /* WAVE4ALL sound + 1, 0 = the first of its category (runtime number: saved by name) */
    char     wmiss[64];                  /* the song's sound is not in the folder: its name, kept for the next save */
    int8_t gen_octave;                   /* GEN output transpose in octaves, -4..4 */
    uint8_t sa_slot[SA_PRESETS][SA_PADS]; /* 0 factory, else sample pool index + 1 */
    uint8_t sa_pp[SLICE_MOST][SA_PP];    /* 1.25: each kit pad's own settings, value + 1 (0 = follow the channel). Pads use the first 16, slices all */
    uint8_t nslice;                      /* 1.4.2: SAMPLER: the channel's own cuts, 0 = the CUT setting decides */
    uint32_t slice[SLICE_MOST];          /* where they start, in 1/SLICE_ONE of the sound; slice[0] = 0 */
    char    kitname[32];                 /* 1.4.2: SAMPLE4ALL: the kit of your own it came from, for the screen */
    uint8_t swing;                       /* 0 = the song's swing, else 50..75 % */
    Insert insert;
    Envelope iauto[INS_LANES];
    Envelope env;                        /* channel automation over the song */
} Track;
int  mod_add(Track *tr, int src, int dst, int amount);     /* a new route at the end; its number, or -1 */
void mod_remove(Track *tr, int i);
/* sa_pp[pad][]: 0-7 the eight macros, 8-11 A D S R, 12 pan. k is a P_ index (-1: not per pad) */
static inline int sa_pp_index(int k) { return k >= P_M1 && k <= P_M8 ? k - P_M1 : k >= P_ATK && k <= P_REL ? 8 + k - P_ATK : -1; }
static inline int track_kit(const Track *tr) {
    return tr->engine == ENG_SA && sa_kit(tr->preset);
}
void synth_sa_snapshot(int t, const Track *tr);
/* kits.c: the drum kits' files. UI thread */
void kits_track(const Track *tr);            /* loads what this channel plays */
void kits_sync(void);                        /* ... and all of the song's channels: every frame */
void kits_ahead(const int *preset, int n);   /* the sound menu is open: read these too, in the background */
void synth_sa_forget(const int16_t *pcm, uint32_t frames);      /* ends every hit that reads this memory: before it is freed */
void kits_close(void);
SaSource kits_source(const Track *tr, int pad);
SaSource kits_hit(int p, int bank, int pad, int vel, unsigned turn);

/* Song-wide sidechain key. Pad zero follows the channel audio, 1..16 key on pad note-ons. */
typedef struct { uint16_t pad, attack, hold, release; } Duck; /* times in ms */
enum { DUCK_ATTACK_MAX = 500, DUCK_HOLD_MAX = 1000, DUCK_RELEASE_MAX = 2000, DUCK_RELEASE = 150 };
#define MAX_MARKS 16
enum { NMARKNAME = 9 };
extern const char *MARK_NAME[NMARKNAME];

enum { NLAUNCHQ = 5 };
extern const int LAUNCH_TICKS[NLAUNCHQ]; extern const char *const LAUNCH_NAME[NLAUNCHQ];
enum { REC_NOTES, REC_MIX, REC_INPUT, REC_CHANNELS, NREC_SRC };   /* saved by number: add at the end */
typedef struct {
    char    name[32];
    float   bpm;
    uint8_t key, scale;                  /* scale: 0 = minor, 1 = major (pads + roll highlight) */
    int32_t loop_start, loop_len;        /* ticks; the yellow band in ARRANGE */
    uint8_t loop_on;
    uint8_t track_count;                 /* active channels (1..MAX_TRACKS) */
    uint8_t master_vol, dly_time, dly_fb, rev_size, rev_damp, comp;
    uint8_t ret_a, ret_b;                /* send return levels (0..127) */
    uint8_t fx_type[2], fx_p3[2];        /* the effect on FX A and FX B (fx.h) and its third setting; the first two are
                                          * dly_time, dly_fb on A and rev_size, rev_damp on B, named after the effects they
                                          * had until 1.3.4 */
    uint8_t rec_src;
    uint8_t swing;                       /* 50..75 % (0 in old files = 50, straight) */
    LiveLane live_lane;                  /* absolute song time, independent of clip launches */
    uint8_t live_fx[8], live_set[8];     /* PERFORM: the effect on each stick direction and its setting (live.h) */
    uint8_t launch_q;                    /* PERFORM: when a launched clip starts (LAUNCH_TICKS) */
    Duck duck;
    uint8_t duck_src;                    /* 1.25: the channel DUCK follows, + 1 (0 = the first drum kit, else channel 1) */
    uint8_t mark_n;                      /* 1.25 song markers, sorted by tick, on bar lines */
    int32_t mark_t[MAX_MARKS];
    uint8_t mark_name[MAX_MARKS];        /* index into MARK_NAME */
    InsertPreset ipreset[INS_USER];
    Envelope menv;                       /* master automation: param is MENV_* */
    Track   tr[MAX_TRACKS];
    uint32_t gen_id;                     /* which GEN state belongs to it (gen_keep): not saved */
    uint16_t clip_top;                   /* clips from here on are unused */
    Clip    clip[MAX_CLIPS];
} Song;
static inline size_t song_size(const Song *s) { return offsetof(Song, clip) + s->clip_top * sizeof(Clip); }   /* bytes that say something */

/* the sample pool: decoded audio, float stereo at the engine's rate */
typedef struct {
    char   path[256];      /* file it came from ("" = free slot) */
    char   name[40];
    float *data;           /* interleaved stereo */
    int    frames;
    uint8_t *peaks;        /* waveform overview for drawing: one peak per PEAK_FRAMES frames, 0..255 */
    int    npeaks;
} Sample;
extern const Track *g_sample_keep;       /* the channel as it was when the preset menu opened: its files stay, too */
void sample_hold(int i);                 /* this entry stays until sample_hold(-1): nothing in the song points at it yet */
int  sample_write(const char *path, const Sample *s);      /* 1 = written, 32-bit float WAV */
void sample_refresh(const char *path);   /* the file changed: read it again if the pool has it */
#define PEAK_FRAMES 512

/* cached render of an audio clip (trim / pitch / stretch baked in) */
typedef struct {
    float *data;           /* interleaved stereo, NULL = nothing */
    int    frames;
    uint8_t *peaks; int npeaks;   /* overview, as Sample.peaks */
    uint32_t key;          /* hash of (sample, edits) it was rendered from */
} ClipCache;

extern Song      g_song;
extern Sample    g_samples[MAX_SAMPLES];
extern ClipCache g_cache[MAX_CLIPS];
extern const char *ENGINE_NAME[NENGINES];
extern const char *PARAM_NAME[NPARAMS];

/* MPC-style swing on 1/16 notes: inside each 1/8 the off-beat 1/16 moves from
 * 50 % to pct % of the 1/8. Time is warped piecewise-linearly, so any position
 * moves smoothly and nothing crosses a 1/8 line. Notes stay on the grid in the
 * song; only playback is warped, and recording un-warps what was played. */
static inline int swing_pct(const Song *s, int t) {
    int v = s->tr[t].swing ? s->tr[t].swing : s->swing;
    return v < 50 ? 50 : v > 75 ? 75 : v;
}
static inline double swing_warp(double tick, int pct) {
    if (pct <= 50) return tick;
    const double P = 2 * STEP_TICKS, S = STEP_TICKS, mid = P * pct / 100.0;
    double b = P * __builtin_floor(tick / P), x = tick - b;
    return b + (x < S ? x * mid / S : mid + (x - S) * (P - mid) / S);
}
static inline double swing_unwarp(double tick, int pct) {
    if (pct <= 50) return tick;
    const double P = 2 * STEP_TICKS, S = STEP_TICKS, mid = P * pct / 100.0;
    double b = P * __builtin_floor(tick / P), x = tick - b;
    return b + (x < mid ? x * S / mid : S + (x - mid) * S / (P - mid));
}

/* A stateless draw per source note and pass: block size, lock catch-up and
 * MIDI export must never change the result or reroll individual ratchets. */
static inline int note_fires(const Clip *c, const Note *n, unsigned pass) {
    switch (n->condition) {
    case NOTE_FIRST: if (pass) return 0; break;
    case NOTE_LATER: if (!pass) return 0; break;
    case NOTE_ODD: if (pass & 1) return 0; break;
    case NOTE_EVEN: if (!(pass & 1)) return 0; break;
    case NOTE_FOURTH: if ((pass & 3) != 3) return 0; break;
    }
    if (!n->miss) return 1;
    uint32_t x = (pass + 1) * 2654435761u ^ (uint32_t)c->start * 7919u ^
                 ((uint32_t)c->track << 24) ^ ((uint32_t)n->pitch << 16) ^ n->t;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x % 100 >= n->miss;
}

typedef struct { int at, span, count, vel; } NoteRun;
static inline NoteRun note_run(const Clip *c, const Note *n) {
    int at = n->t - c->region_start + n->micro;
    if (at < 0) at = 0;
    if (at >= c->len) at = c->len - 1;
    int span = n->len, vel = n->vel + (n->accent ? 24 : 0);
    if (span > c->len - at) span = c->len - at;
    /* A roll occupies at most one grid step, keeping audio look-behind bounded. */
    if (n->repeats && span > STEP_TICKS) span = STEP_TICKS;
    int count = n->repeats + 1;
    NoteRun r = { at, span, count > span ? span : count, vel > 127 ? 127 : vel };
    return r;
}
static inline int note_edge(NoteRun r, int k) { return r.at + r.span * k / r.count; }

/* Slide OUT: let the mono voice glide instead of retriggering. The one-tick
 * overlap also works on external legato synths. Never tie repeated keys or
 * bridge a rest longer than a step, a skipped trigger, or the clip end. */
static inline double note_slide_off(const Clip *c, int i, unsigned pass, double base, int sw,
                                    double on, double off) {
    const Note *n = &c->notes[i];
    for (int j = i + 1; j < c->nnotes; j++) {
        const Note *next = &c->notes[j];
        if (next->t == n->t) continue;
        if (next->t >= clip_win_end(c) || next->t > n->t + n->len + STEP_TICKS ||
            next->pitch == n->pitch || !note_fires(c, next, pass)) break;
        double to = swing_warp(base + note_run(c, next).at, sw);
        if (to > on && to + 1 <= base + c->len) return to + 1;
        break;
    }
    return off;
}

void song_lock(void);
void song_unlock(void);
int  song_trylock(void);                 /* audio thread */

void song_new(void);
void song_demo(void);
void song_sort_notes(Clip *c);
int  clip_alloc(int track, int32_t start, int32_t len, int kind);   /* -1 = full */
int  clip_at(int track, int32_t tick);   /* clip covering tick on track, or -1 */
int  clip_in_bar_range(int track, int32_t t0, int32_t t1);
void track_set_engine(int t, int engine, int preset);
int  song_add_track(void);                      /* append, returns index or -1 */
int  song_delete_track(int t);                  /* removes clips too */
int  song_move_track(int t, int dir);           /* -1 up / +1 down, returns new index */
int  song_duplicate_track(int t);               /* channel settings, no clips */
void track_clamp_ui(void);                      /* clamp track selections after a change */

/* undo: call undo_push() BEFORE a change (it snapshots the current song) */
void undo_init(void);
void undo_named(int key, const char *label); /* static strings only */
void undo_push(int coalesce_key);        /* same key within 0.6 s = one step (held buttons) */
void undo_push_track(int t, const Track *before);   /* the step goes back to `before` on channel t */
int  undo(void);
int  redo(void);

/* files */
int  song_save(const char *path);
int  song_load(const char *path);
int  sample_load(const char *path);      /* index in the pool, or -1 */
int  sample_from_buffer(const char *name, const float *stereo, int frames, const char *save_path);
void audio_clip_render(int ci);          /* refresh g_cache[ci] if the clip's edits changed */
void audio_clips_refresh(void);
void audio_clip_normalise(int ci);
void audio_clip_fit(int ci);             /* stretch so the trimmed audio fills the clip */
int  export_wav(const char *path, int32_t t0, int32_t t1);
int  export_region(const char *path, const uint8_t *mask, int32_t t0, int32_t t1, int tail);      /* mask: audio_render_only; tail: frames after t1 */
/* t0..t1 into memory, with up to `tail` frames until it is silent. dry_track < 0: the whole mix. -1 too long or no memory, -2 silent */
int  song_render(const uint8_t *mask, int32_t t0, int32_t t1, int dry_track, int tail, float **out, int *frames);
int  sample_from_render(const char *path, const float *stereo, int frames);      /* as a 32-bit float WAV and in the pool; -1 = not written */
int  clip_thaw(int ci);                  /* a frozen clip plays its notes again */
int  export_render(const char *mix_path, const char *stem_dir, int32_t t0, int32_t t1, int *nstems);   /* + stems */
extern void (*g_export_progress)(double frac);   /* set by the app: draws a progress frame now and then */
int32_t song_end(void);                  /* end of the last clip (ticks), 0 = empty */
/* MIDI files (midifile.c): standard MIDI file type 1, one track per channel */
int  midi_file_export(const char *path, char *msg, int n);              /* channels written, -1 = error */
int  midi_file_import(const char *path, int32_t at, char *msg, int n);  /* channels added, -1 = error */

/* engine-side presets (synth.c) */
int  preset_count(int engine);
const char *preset_name(int engine, int i);
void preset_apply(Track *t, int engine, int i);   /* never WAVE4ALL: see wave_apply */
const char *macro_name(int engine, int m);
int  plugin_cat(int engine);
int  plugin_flags(int engine);
const char *plugin_blurb(int engine);
int  plugin_stick(int engine, int axis);  /* default left-stick knob */

/* the preset menu, PLUGIN | CATEGORY | PRESET (synth.c). A sound is an id inside its plugin:
 * WAVE4ALL = the sound number, the others = engine * 256 + preset */
enum { PLG_WAVE, PLG_LITE, PLG_SA, PLG_SAMPLER, PLG_MIDI, NPLG };
extern const char *PLG_NAME[NPLG];
int  plg_of(const Track *tr);
int  plg_cats(int plg);
int  plg_cats_own(int plg);               /* without FAVORITES and RECENT */
const char *plg_cat_name(int plg, int cat);
int  plg_cat_engine(int plg, int cat);              /* whose colour the category wears */
int  plg_count(int plg, int cat);
int  plg_id(int plg, int cat, int n);               /* -1 = no such row */
int  plg_row(int plg, int cat, int id);             /* -1 = not in that category */
const char *plg_name(int plg, int id);
int  plg_track_id(const Track *tr);                 /* -1 = the song's sound is missing */
int  plg_track_cat(const Track *tr);
const char *plg_track_name(const Track *tr);
int  midi_channel(const Track *tr);                 /* 0..15 */
int  sound_trim(const Track *tr);                   /* half dB that bring the channel's sound to the level of the others */
int  sound_put(int t, int plg, int id);             /* what picking it in the menu does; 0 = no WAVE4ALL place free */
const char *plugin_knob_text(int engine, int knob, int value, char *buf, int n);
int  synth_selftest(void);