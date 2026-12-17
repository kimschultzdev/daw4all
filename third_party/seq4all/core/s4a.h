/* SPDX-License-Identifier: GPL-3.0-or-later
 * seq4all: a MIDI sequencer firmware for the M-VAVE FM-1.
 * Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 *
 * s4a.h: everything the core shares. The core is plain C11 with no platform calls except the pf_* functions below,
 * so the same code runs on the FM-1 (app) and in the simulator (platform/sim). */
#pragma once
#include <stdint.h>
#include "s4a_lib.h"
#include "s4a_platform.h"

#define S4A_NAME "seq4all"
#define S4A_VERSION "0.11"
#define S4A_CREDIT "Kim Schultz"
#define S4A_CREDIT2 "@kimschultz.jpg"
#define S4A_CREDIT3 "kimschultz.com.br"

#define SW 240
#define SH 240
#define PPQN 96                      /* pulses per quarter note */
#define P16 (PPQN / 4)               /* pulses per 16th note */
#define PBAR (PPQN * 4)              /* pulses per 4/4 bar */

#define BIT(n) (1u << (n))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* ------------------------------------------------------------------ controls (fm1-base's order) --- */
enum { B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP, NBTN };
enum { E_SELECT, E_ALGO, E_PRESET, E_K1, E_K2, E_K3, E_K4, NENC };
#define NKEYS S4A_NKEYS
#define NWHITE 16
#define NBLACK 11
extern const uint8_t WHITE_KEY[NWHITE];   /* key index of white key i */
extern const uint8_t BLACK_KEY[NBLACK];
extern const uint8_t TRICK_BTN[8];        /* FX SEL ENV LFO EDIT GLO ARP SEQ */
int white_index(int key);                 /* key -> white key number, -1 */
int black_index(int key);

typedef S4AInput Input;
_Static_assert(NBTN == S4A_NBTN && NENC == S4A_NENC, "the platform header's sizes");

/* ------------------------------------------------------------------ platform --- */
/* the pf_* functions are in s4a_platform.h */
#define PORT_USB S4A_PORT_USB
#define PORT_BLE S4A_PORT_BLE
#define PORT_BLEDEV S4A_PORT_BLEDEV
#define PORT_ALL 7u

/* store objects (app/app.h maps them to flash) */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_PROJ0 };
#define NPROJ 8
#define PROJ_OBJS 3                  /* per project: pattern half A, half B, engines */
#define OBJ_COUNT (OBJ_PROJ0 + NPROJ * PROJ_OBJS)
_Static_assert(OBJ_COUNT == S4A_OBJ_COUNT, "the platform header's object count");

/* ------------------------------------------------------------------ parts and routing --- */
enum { PART_LEAD, PART_BASS, PART_CHORDS, PART_BUBBLES, PART_DICE, PART_AUXA, PART_AUXB, PART_DRUMS, NPARTS };
enum { VEL_PLAYED, VEL_FIXED, VEL_SCALED };
typedef struct {
    uint8_t ch;                      /* 0..15 */
    uint8_t ports;                   /* PORT_* */
    int8_t transpose;                /* semitones */
    uint8_t lo, hi;                  /* note range; outside folds by octaves */
    uint8_t vel_mode, vel_val;       /* VEL_*, the fixed value or the scale % */
    uint8_t gate;                    /* % of the written length, 10..200 */
    uint8_t prog;                    /* 0..127, 128 = off */
    uint8_t mute;
} PartCfg;

/* drum voices */
enum { DV_KICK, DV_SNARE, DV_GHOST, DV_RIM, DV_CLAP, DV_CH, DV_OH, DV_RIDE, DV_CRASH, DV_TOMLO, DV_TOMMID, DV_TOMHI,
       DV_PERC1, DV_PERC2, NDV };
enum { DMAP_GM, DMAP_TR8S, DMAP_VOLCA, DMAP_CHAN, DMAP_CUSTOM, NDMAP };
extern const char *const DV_NAME[NDV];
extern const char *const PART_NAME[NPARTS];

/* ------------------------------------------------------------------ settings --- */
enum { CLK_INTERNAL, CLK_AUTO, CLK_USB, CLK_BLE, CLK_TRS, NCLKSRC };
enum { CLKOUT_OFF, CLKOUT_PLAYING, CLKOUT_ALWAYS };
enum { MASTER_OFF, MASTER_CC, MASTER_ENERGY };
enum { ANIM_OFF, ANIM_CALM, ANIM_FULL };
typedef struct {
    uint32_t magic;
    uint16_t version, size;
    uint8_t nerd, ask_boot, br_symbols, solfege;
    uint8_t theme, anim, backlight, leds;
    uint8_t clock_src, clock_out, clock_ports, transport_out, thru, launch_q;
    uint8_t keys_part, key_vel_fixed, key_vel;          /* key_vel_fixed: 0 = touch */
    uint8_t master_fn, master_cc, master_part;
    uint8_t drum_map;
    uint8_t drum_note[NDV], drum_ch[NDV];               /* the CUSTOM map (the presets are tables) */
    uint8_t ble_on, usb_host;
    uint8_t stop_others;                                /* entering a mode stops the other engines */
    uint8_t capture_bars;                               /* 1, 2, 4 */
    PartCfg part[NPARTS];
    uint8_t reserved[16];
    uint32_t crc;
} Settings;
extern Settings S;
#define NN(plain_, nerd_) (S.nerd ? (nerd_) : (plain_))
void settings_defaults(void);
void settings_load(void);
void settings_save(void);
int settings_dirty(void);
void settings_touch(void);

/* ------------------------------------------------------------------ transport / scheduler (clock.c) --- */
typedef struct {
    uint16_t bpm10;                  /* tempo x10: 400..3000 */
    uint8_t swing;                   /* 50..75 % */
    uint8_t energy;                  /* 25..150 %: every velocity */
    volatile uint8_t running;
    volatile uint32_t pulse;         /* the pulse being played (tick-owned) */
    uint8_t ext_locked;              /* following an external clock */
} Transport;
extern Transport T;
void clock_init(void);
void clock_tick(void);               /* 1 kHz, from the timer interrupt (or the simulator) */
void clock_start(void);
void clock_stop(void);
void clock_toggle(void);
void clock_service(void);            /* main loop: generate ahead, poll */
void clock_midi_in(uint8_t st, uint8_t d1, uint8_t d2, int port);   /* 0..2: USB, BLE, TRS */
uint32_t clock_now(void);            /* the pulse playing now */
uint32_t clock_gen(void);            /* the pulse being generated */
void clock_tap(void);
void clock_set_bpm10(int bpm10);
int clock_bar(uint32_t p);           /* bar number */
int clock_beat(uint32_t p);          /* 0..3 */
uint32_t swing_at(uint32_t p, int swing);   /* p shifted by swing if it is an off 16th */
void panic(void);

/* output: everything musical goes through these (they schedule, route, and record for capture) */
void out_note(int part, int note, int vel, uint32_t at, uint32_t len);
void out_set_oct(int semis);   /* per-tab octave transpose at the port */
void out_drum(int voice, int vel, uint32_t at, uint32_t len);
void out_cc(int part, int cc, int val, uint32_t at);
void out_live_on(int part, int note, int vel);      /* live keys: now */
void out_live_off(int part, int note);
void out_live_drum(int voice, int vel);
int out_part_ch(int part);
int out_drum_note(int voice, int *ch);
uint32_t out_activity(int part);     /* ms of the last note on the part */
void out_release_part(int part);     /* the part's sounding notes off now */

/* capture: the generators' last bars, for REC */
#define CAP_MAX 512
typedef struct { uint32_t at, len; uint8_t part, note, vel, drum; } CapEv;
int capture_collect(uint32_t from, uint32_t to, int src, CapEv *out, int max);
enum { SRC_SEQ, SRC_BUBBLES, SRC_CHORDS, SRC_MELODY, SRC_DICE, SRC_BREAKS, SRC_LIVE, NSRC };
extern uint8_t out_src;              /* who is generating now (set by the engine loop) */

/* ------------------------------------------------------------------ theory (theory.c) --- */
#define NSCALES 19
typedef struct {
    const char *nerd, *normal;
    uint8_t face;                    /* FACE_* */
    uint8_t n;
    uint8_t iv[12];
} Scale;
extern const Scale SCALES[NSCALES];
enum { SC_IONIAN, SC_LYDIAN, SC_MIXO, SC_MAJPENT, SC_LYDDOM, SC_DORIAN, SC_MINPENT, SC_BLUES, SC_MELMIN, SC_AEOLIAN,
       SC_HARMMIN, SC_PHRYG, SC_PHRYGDOM, SC_HUNGMIN, SC_HIRAJ, SC_LOCRIAN, SC_WHOLE, SC_OCTA, SC_CHROM };

typedef struct {
    const char *us, *br, *nerd, *normal;
    uint8_t face;
    uint8_t n;
    uint8_t iv[6];
} Quality;
#define NQUAL 29
extern const Quality QUAL[NQUAL];
enum { Q_MAJ, Q_MIN, Q_DIM, Q_AUG, Q_SUS2, Q_SUS4, Q_POW, Q_MAJ7, Q_MIN7, Q_DOM7, Q_HDIM, Q_DIM7, Q_MINMAJ7, Q_SIX,
       Q_MIN6, Q_ADD9, Q_MADD9, Q_MAJ9, Q_MIN9, Q_DOM9, Q_7SUS4, Q_7B9, Q_7S9, Q_MIN11, Q_QUARTAL, Q_MAJ7S11, Q_DOM13,
       Q_69, Q_DOM7B13 };

typedef struct { int8_t root; uint8_t q; int8_t bass; uint8_t beats; } ChordStep;   /* root, bass: semitones from the key */
#define NPROG 36
typedef struct {
    const char *normal, *nerd;
    uint8_t scale;                   /* the mode it lives in */
    uint8_t n;
    ChordStep c[12];
} Progression;
extern const Progression PROGS[NPROG];

enum { FN_T, FN_TR, FN_SD, FN_SDR, FN_D, FN_SEC, FN_SUBV, FN_BORROW, FN_PASS, FN_OTHER, NFN };
extern const char *const FN_NERD[NFN];
extern const char *const FN_NORMAL[NFN];
extern const uint16_t FN_COLOR[NFN];

typedef struct {
    int8_t root;                     /* pitch class 0..11, absolute */
    uint8_t q;
    int8_t bass;                     /* pitch class or -1 */
    uint8_t fn;                      /* FN_* */
    char roman[12];                  /* "V7/ii", "bVI", "SubV7"... */
} ChordInfo;

int scale_has(int key, int scale, int note);
int scale_snap(int key, int scale, int note);                       /* the nearest scale note */
int scale_step(int key, int scale, int note, int steps);            /* move by scale steps */
int scale_degree_note(int key, int scale, int degree, int octave);  /* degree 0.. (wraps) */
int scale_degree_of(int key, int scale, int note);                  /* -1 if outside */
int chord_notes(int root_pc, int q, int out[8]);                    /* intervals + root, pitch classes ascending from root */
int diatonic_quality(int key, int scale, int degree, int level);    /* triad .. ninth stacked in the scale */
int quality_color(int q, int level, int dominant);                  /* COLOUR knob: upgrade a quality */
int quality_identify(const int *iv, int n);
void chord_analyse(int key, int major_ctx, int root_pc, int q, int bass_pc, int next_root_pc, ChordInfo *ci);
void chord_symbol(int root_pc, int q, int bass_pc, int key, char *out);   /* US/BR per settings, flats by key */
void note_name(int note, int key, char *out, int octave);           /* letters or solfège */
int key_uses_flats(int key, int scale);
enum { VOICE_CLOSE, VOICE_OPEN, VOICE_DROP2, VOICE_SPREAD, VOICE_SHELL, VOICE_QUARTAL, VOICE_POWER, NVOICE };
extern const char *const VOICE_NAME[NVOICE][2];
int voice_chord(int root_pc, int q, int bass_pc, int style, int center, const int *prev, int nprev, int out[8]);

/* ------------------------------------------------------------------ harmony shared between engines --- */
typedef struct {
    uint8_t key, scale;
    uint8_t has_chord;               /* a chord engine sets the chord */
    int8_t root;                     /* pitch class */
    uint8_t q;
    uint8_t fn;
    uint8_t tones[8], ntones;        /* pitch classes of the chord */
    uint8_t section;                 /* SONG: 0 calm, 1 groove, 2 build, 3 drop */
    uint16_t build;                  /* 0..1000: how far into a build */
    int8_t center;                   /* melody centre steered by a held key, -1 none */
} Harmony;
extern Harmony H;
void harmony_default_chord(void);    /* the scale's I chord */

/* ------------------------------------------------------------------ randomness --- */
uint32_t rnd(void);
uint32_t rnd_n(uint32_t n);          /* 0..n-1 */
int rnd_chance(int pct);
typedef struct { uint32_t s; } Rng;
uint32_t rng_next(Rng *r);
uint32_t rng_n(Rng *r, uint32_t n);

/* ------------------------------------------------------------------ engines and pages --- */
enum { M_STEPS, M_BUBBLES, M_MOODS, M_TUNES, M_SONG, M_DICE, M_BREAKS, M_SETTINGS, NMODES, M_HUB = 100, M_BOOT, M_SAVE };
enum { TR_FX, TR_SEL, TR_ENV, TR_LFO, TR_EDIT, TR_GLO, TR_ARP, TR_SEQ, NTRICK };
enum { TK_LATCH, TK_ONESHOT };
typedef struct {
    const char *normal, *nerd;
    uint8_t kind;
    const char *pn[4][2];            /* the knobs' names: normal, nerd */
    int8_t lo[4], hi[4], def[4];
    uint16_t color;
} TrickDef;
typedef struct { uint8_t on, held, turned, was; int8_t p[4]; uint32_t down_ms; } TrickState;

/* the knob bar's four labels and values, filled by the page */
typedef struct { const char *label[4]; char value[4][12]; uint8_t pct[4]; uint16_t color; } KnobBar;

typedef struct Engine {
    const char *normal, *nerd;       /* the mode's names */
    uint8_t src;                     /* SRC_* */
    uint8_t running;
    const TrickDef *tricks;          /* 8 */
    TrickState ts[NTRICK];
    void (*init)(void);
    void (*start)(void);             /* transport start or the engine switched on */
    void (*stop)(void);
    void (*pulse)(uint32_t p);       /* generate pulse p (ahead of time) */
    void (*bg)(uint32_t now_ms);     /* main loop, every pass (physics) */
    void (*input)(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup);
    void (*knobs)(KnobBar *kb);
    void (*draw)(void);
    void (*trick)(int t, int ev);    /* TEV_* */
    void (*capture)(void);           /* REC */
    void (*help)(const char **lines, int *n);
    int (*save)(uint8_t *buf, int max);
    void (*load)(const uint8_t *buf, int n);
    void (*leds)(uint32_t *btn, uint32_t *keys);
} Engine;
enum { TEV_PRESS, TEV_RELEASE, TEV_TAP, TEV_PARAM, TEV_RESET, TEV_COMMIT };
extern Engine *ENG[NMODES];          /* M_SETTINGS has none; M_SONG shares MOODS+TUNES */
extern Engine E_STEPS, E_BUBBLES, E_MOODS, E_TUNES, E_SONG, E_DICE, E_BREAKS;
int trick_active(const Engine *e, int t);
int trick_p(const Engine *e, int t, int k);
void engine_set_running(int mode, int on);

/* shared UI services (app.c) */
void toast(const char *a, const char *b);
extern uint32_t now_ms;
extern int cur_mode;
extern uint32_t frame_no;
void ui_knob_val(KnobBar *kb, int i, const char *label, const char *val, int pct);
void ui_knob_int(KnobBar *kb, int i, const char *label, int v, int lo, int hi);
void enc_add(int *v, int d, int lo, int hi);          /* clamp */
void enc_wrap(int *v, int d, int n);
int enc_accel(int d);
int s4_fmt(char *out, int max, const char *fmt, ...);   /* %d %u %s %c, width, 0, + */
uint32_t s4_crc32(const void *p, int n);
#define KEY_NOTE0 53                 /* the lowest key is F3 */

int app_trick_held(void);             /* the trick held now on this page, or -1 */
void app_keys_play(const Input *in, uint32_t kdown, uint32_t kup, int part, int transpose);   /* keys as a keyboard */
int app_launch_pulses(void);          /* the launch quantum in pulses (0 = now) */
int app_engine_visible(const Engine *e);
const char *app_mode_name(int m);      /* the name the hub and the top bar show (short in nerd mode) */

/* the platform calls s4a_init, s4a_loop, s4a_input, s4a_tick, s4a_midi_in, s4a_panic, s4a_say (s4a_platform.h) */

/* the MOODS and TUNES pieces SONG drives (chords.c, melody.c) */
typedef struct { uint8_t prog, colour, rhythm, voicing, len, bass; int8_t reg; } MoodsCfg;
typedef struct { uint8_t style, density, leaps, repeat, phrase; int8_t reg; } TunesCfg;
extern MoodsCfg MC;
extern TunesCfg TC;
void moods_reset(uint32_t p);
void moods_gen(uint32_t p, int chords_on, int bass_on, int boost);   /* boost 0..100: denser, brighter (a build) */
void tunes_reset(uint32_t p);
void tunes_gen(uint32_t p, int boost);
void moods_draw_chord(int y, int big);   /* the current chord card */
void capture_to_steps(int src, int drums);   /* REC in a generator: the last bars into STEPS */

/* STEPS hooks used by capture */
int seq_capture(const CapEv *ev, int n, uint32_t from, int bars, int mode);   /* mode: 0 notes into a track, 1 drums */

/* settings page (settings.c) */
void settings_page_input(const Input *in, uint32_t pressed, uint32_t kdown);
void settings_page_draw(void);
void settings_page_knobs(KnobBar *kb);
void settings_page_open(void);

/* save page (app.c) */
int project_save(int slot);
int project_load(int slot);
int project_exists(int slot);
