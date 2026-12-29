/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* synth.c -- the instrument engine.
 *
 * The main sound is a compact wavetable synthesizer in the spirit of wave4all
 * (whose engine is Vital by Matt Tytel, GPL-3.0-or-later): wavetable oscillators
 * with a morphing frame position, a state-variable filter, one envelope and one
 * LFO. It is deliberately NOT the full Vital engine: no FFT per block, no effect
 * modules, no sample-accurate modulation matrix. That keeps a 16-voice polyphony
 * inside the R36 Ultra's Cortex-A35 budget. The two-oscillator + filter + ADSR
 * structure and the wavetable idea come from wave4all; every line of DSP here is
 * written for this project.
 *
 * Performance rules (same as the rest of the audio thread):
 *   - one shared voice pool, stolen oldest-first, so the CPU has a hard ceiling;
 *   - filter and LFO coefficients are worked out once per 16 samples, never per
 *     sample; the envelopes are per sample (cheap) so releases never click;
 *   - no libm in the per-sample loops: sine is a table, tanh a polynomial,
 *     noise an LCG;
 *   - two table mips: bright for low notes, band-limited for high notes;
 *   - voices free themselves as soon as the envelope is silent.
 *
 * No effects here by design. Delay and reverb are the mixer's two sends.
 *
 * The preset menu is plugin / category / preset. SYNTH, BASS, KEYS, PAD,
 * LEAD and PLUCK are the same engine with their own preset bank; SAMPLER and
 * MIDI OUT are the other two track types. Parameter names are the standard ones
 * (WAVE, POS, CUTOFF, RESONANCE, ENV AMT, UNISON, ATTACK, ...). */
#include "daw.h"
#include "wave.h"
#include <math.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

/* ---- shared with audio.c --------------------------------------------------------- */
float g_tp[MAX_TRACKS][NPARAMS];     /* effective parameters, 0..1, set by audio.c */
int   g_teng[MAX_TRACKS];
int   g_wave_mode, g_wave_legacy;     /* see daw.h */
double g_engine_bpm = 120;

/* a synth channel (SYNTH..PLUCK) that has a wave4all instance plays WAVE */
static inline int wave_on(int t) { return g_teng[t] <= ENG_PLUCK && wave_live(t); }
static int ui_wave(void) { int t = g_ui.track; return t >= 0 && t < MAX_TRACKS && is_wave_track(t); }
int is_wave_track(int t) {
    return t >= 0 && t < g_song.track_count && g_song.tr[t].wave && g_song.tr[t].engine <= ENG_PLUCK && wave_has(t);
}

#define MAXV 20                       /* voice pool: the CPU ceiling */
#define WT_N 1024                     /* samples per wavetable frame */
#define WT_FRAMES 4
#define NTAB 13                       /* 0 = off, then 12 shapes */
#define SINE_N 4096

static const char *WT_NAME[NTAB] = {
    "OFF", "SINE", "TRIANGLE", "SAW", "SQUARE", "PULSE 25", "ORGAN",
    "FORMANT", "BELL", "DIGITAL", "METAL", "SWEEP", "SUB" };

const char *CAT_NAME[NCATS] = { "SYNTH", "BASS", "KEYS", "PAD", "LEAD", "PLUCK", "SAMPLER", "MIDI", "SAMPLE4ALL" };
const char *MOD_SRC_NAME[NMODSRC] = { "LFO", "STICK L X", "STICK L Y", "STICK R X", "STICK R Y", "MOD WHEEL",
                                      "BTN A", "BTN B", "BTN X", "BTN Y", "BTN L1", "BTN R1", "BTN L2", "BTN R2" };
const char *ENGINE_NAME[NENGINES];   /* filled by synth_init */

static float g_rate_f = 44100, g_inv_rate = 1.f / 44100.f;
static float sine_tab[SINE_N + 1];
/* One table per octave: level L keeps the first 64 >> L harmonics. A voice
 * reads the richest level whose top harmonic stays under Nyquist. */
#define GLIDE_S 0.015f                /* mono legato glide time constant */
#define WT_LEVELS 7
#define WT_HARM   64
static float g_wtm[WT_LEVELS][NTAB][WT_FRAMES][WT_N + 1];
#define g_wt g_wtm[0]
static float note_hz[128];
#define KNOB_LUT_N 1024
static float knob_hz_tab[KNOB_LUT_N + 1], knob_time_tab[KNOB_LUT_N + 1], tan_tab[KNOB_LUT_N + 1];

static inline float fsin(float ph) {          /* ph is already wrapped to 0..1 */
    float x = ph * SINE_N;
    int i = (int)x;
    if (i >= SINE_N) i = SINE_N - 1;
    float f = x - i;
    return sine_tab[i] + (sine_tab[i + 1] - sine_tab[i]) * f;
}
static inline float ftanh(float x) {
    if (x > 3) return 1;
    if (x < -3) return -1;
    float x2 = x * x;
    return x * (27 + x2) / (27 + 9 * x2);
}
static inline float noise(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return (int32_t)*s * (1.0f / 2147483648.0f);
}
static inline float wrap1(float p) { return p >= 1 ? p - (int)p : p; }
static inline float lut_lerp(const float *tab, float v) {
    if (v < 0) v = 0; if (v > 1) v = 1;
    float x = v * KNOB_LUT_N;
    int i = (int)x;
    if (i >= KNOB_LUT_N) i = KNOB_LUT_N - 1;
    float f = x - i;
    return tab[i] + (tab[i + 1] - tab[i]) * f;
}
static inline float knob_hz(float v) { return lut_lerp(knob_hz_tab, v); }     /* 30 Hz .. 18 kHz */
static inline float knob_time(float v) { return lut_lerp(knob_time_tab, v); } /* 1 ms .. 4 s */

/* state-variable filter (topology-preserving, stable at any setting) */
typedef struct { float a1, a2, a3, k; } SvfC;
static inline void svf_set(SvfC *c, float hz, float res) {
    if (hz > g_rate_f * 0.45f) hz = g_rate_f * 0.45f;
    if (hz < 20) hz = 20;
    float fn = hz * g_inv_rate / 0.45f;
    float x = fn * KNOB_LUT_N;
    int i = (int)x; if (i < 0) i = 0; if (i >= KNOB_LUT_N) i = KNOB_LUT_N - 1;
    float g = tan_tab[i] + (tan_tab[i + 1] - tan_tab[i]) * (x - i);
    c->k = 2 - 2 * (res < 0 ? 0 : res > 0.95f ? 0.95f : res);
    c->a1 = 1 / (1 + g * (g + c->k)); c->a2 = g * c->a1; c->a3 = g * c->a2;
}
static inline float svf_lp(const SvfC *c, float *ic1, float *ic2, float x) {
    float v3 = x - *ic2;
    float v1 = c->a1 * *ic1 + c->a2 * v3;
    float v2 = *ic2 + c->a2 * *ic1 + c->a3 * v3;
    *ic1 = 2 * v1 - *ic1; *ic2 = 2 * v2 - *ic2;
    return v2;
}

/* ---- the wavetables ---------------------------------------------------------------
 * Each table has four frames: frame 0 is soft, frame 3 is bright. POS crossfades
 * between them. Every table is built at 7 harmonic limits (64, 32 ... 1), one per
 * octave, so no note aliases and high notes keep as much top end as fits.
 * All tables are additive, zero DC, normalised to 1. */
static void build_tables(void) {
    for (int i = 0; i <= SINE_N; i++) sine_tab[i] = (float)sin(2 * M_PI * i / SINE_N);
    for (int t = 0; t < NTAB; t++) {
        for (int f = 0; f < WT_FRAMES; f++) {
            float bright = 0.15f + 0.85f * f / (WT_FRAMES - 1);   /* frame brightness */
            static float cyc[WT_N];
            for (int i = 0; i < WT_N; i++) cyc[i] = 0;
            for (int h = 1; h <= WT_HARM; h++) {
                float a = 0;
                switch (t) {
                case 0: a = 0; break;                                             /* off */
                case 1: a = h == 1 ? 1 : 0; break;                                /* sine */
                case 2: a = (h & 1) ? ((h / 2) & 1 ? -1.f : 1.f) / (h * h) : 0; break;  /* triangle */
                case 3: a = 1.f / h; break;                                       /* saw */
                case 4: a = (h & 1) ? 1.f / h : 0; break;                         /* square */
                case 5: a = sinf(3.14159265f * h * 0.25f) / h; break;             /* 25 % pulse */
                case 6: a = (h == 1 || h == 2 || h == 3 || h == 4 || h == 6 || h == 8) ? 1.f / sqrtf((float)h) : 0; break;  /* organ drawbars */
                case 7: { float c1 = 3 + f * 2, c2 = 9 + f * 3; a = expf(-powf((h - c1) / 1.4f, 2)) + 0.55f * expf(-powf((h - c2) / 2.2f, 2)) + 0.18f / h; break; }  /* formant */
                case 8: a = (h == 1 || h == 2 || h == 4 || h == 5 || h == 7 || h == 9 || h == 11) ? powf(0.62f, (float)(h / 2)) : 0; break;  /* bell */
                case 9: a = ((h * 37) % 11) / 10.f / sqrtf((float)h); break;       /* digital */
                case 10: a = (h == 1 || h == 7 || h == 11 || h == 13 || h == 17 || h == 19 || h == 23) ? 1.f / sqrtf((float)h) : 0; break;  /* metal */
                case 11: { float c = 2 + f * 7; a = expf(-powf((h - c) / 2.1f, 2)) + 0.3f / h; break; }  /* sweep */
                case 12: a = (h == 1 || h == 2 || h == 3) ? 1.f / h : 0; break;    /* sub */
                }
                if (h > 1) a *= powf(bright, (h - 1) * 0.045f);                   /* frame morph: soft -> bright */
                if (a != 0)
                    for (int i = 0; i < WT_N; i++) {
                        /* One complete cycle per fundamental. Half a cycle
                         * rectifies the sine and pushes the mix into the limiter. */
                        cyc[i] += a * sine_tab[((SINE_N / WT_N) * h * i) & (SINE_N - 1)];
                    }
                if (h & (h - 1)) continue;                                        /* snapshot at 1, 2, 4 ... 64 */
                int lev = 0;
                while ((WT_HARM >> lev) > h) lev++;
                float peak = 0;
                for (int i = 0; i < WT_N; i++) if (fabsf(cyc[i]) > peak) peak = fabsf(cyc[i]);
                if (peak < 1e-6f) peak = 1;
                float *dst = g_wtm[lev][t][f];
                for (int i = 0; i < WT_N; i++) dst[i] = cyc[i] / peak;
                dst[WT_N] = dst[0];
            }
        }
    }
}

/* the richest table level whose top harmonic stays under Nyquist at fmax Hz */
static inline int wt_level(float fmax) {
    int lev = 0;
    while (lev < WT_LEVELS - 1 && (float)(WT_HARM >> lev) * fmax > 0.5f * g_rate_f) lev++;
    return lev;
}

/* ---- presets ----------------------------------------------------------------------
 * One row = name, [8 macros], [8 voicing values], [attack decay sustain release].
 * Macros: WAVE 1 / POS 1 / WAVE 2 / POS 2 / CUTOFF / RESONANCE / ENV AMT / UNISON.
 * Voicing: LEVEL 1 / LEVEL 2 / DETUNE / DRIVE / LFO RATE / LFO AMOUNT / LFO DEST / NOISE.
 * Values are 0..127 like every other parameter in the song. */
typedef struct {
    const char *name;
    uint8_t m[8], x[8], adsr[4];
    uint8_t y[5];          /* 1.25: OSC 2 PITCH, FILTER DECAY, VEL > FILTER, SUB, WIDTH */
    uint8_t z[12];         /* 1.3.1: filter A D S R, LFO 2 RATE AMT DEST SHAPE, LFO 1 SHAPE, KEY, AMP DEPTH, CURVE.
                            * AMP DEPTH 0 = a row from before 1.3.1: those controls stay at their defaults */
} Preset;

#define NPRESETS 12        /* songs store the position: add rows at the end of a bank, never in between */

/* 1.25: every LITE preset redesigned. Notes now end with a real release (a release knob of 20
 * was 4 ms: a click), plucks ring, pads are wide (unison + WIDTH), basses stay mono, bells use
 * an oscillator 2 interval, plucks and basses a filter envelope of their own. Loudness is
 * matched across presets (D4A_PRESETSTAT=1 measures it). Rows: name, macros (WAVE 1, POS 1,
 * WAVE 2, POS 2, CUTOFF, RES, ENV AMT, UNISON), voicing (LEVEL 1, LEVEL 2, DETUNE, DRIVE,
 * LFO RATE, LFO AMT, LFO DEST, NOISE), A D S R, then OSC 2 PITCH, FILTER DECAY, VEL > FILTER,
 * SUB, WIDTH. LFO DEST: 0 filter, 64 pitch, 127 wavetable position (1 or 2 would be the filter too). Waves: 11 SINE 21 TRI 32 SAW 42 SQUARE 53 PULSE 63 ORGAN 74 FORMANT 84 BELL
 * 95 DIGITAL 105 METAL 116 SWEEP 127 SUB. OSC 2 PITCH 64 = unison, 76 +12, 52 -12, 71 +7, 83 +19. */
static const Preset PRE[6][NPRESETS] = {
[ENG_SYNTH] = {
    { "INIT",        { 32,64, 0, 0, 90,10,30, 0 }, { 34,  0, 20,  0, 60,  0,  0,  0 }, { 0,70,110,60 }, { 0, 0, 0, 0, 0 } },
    { "SUPERSAW",    { 32,90,32,90, 96,12,30,127}, { 36, 28, 62,  6, 60,  0,  0,  0 }, { 2,80,110,85 }, {64, 0,30, 0,120 } },
    { "DREAM BRASS", { 32,70,32,60, 58,18,80,64 }, { 33, 21, 26, 10, 84,  5,  64,  0 }, {24,80,100,78 }, {76,86,50, 0,80 } },
    { "FUTURE CHORD",{ 32,80,42,60, 66,28,90,96 }, { 43, 28, 40,  8, 60,  0,  0,  0 }, { 0,84, 70,76 }, {64,74,60, 8,100 } },
    { "ORGAN",       { 63,70,63,90,105, 0, 0, 0 }, { 16, 11,  0, 12, 90,  5,  64,  0 }, { 0,40,127,55 }, {76, 0, 0, 6,30 } },
    { "GLASS BELL",  { 84,60,84,110,108,10,40,32 },{ 52, 27, 14,  0, 60,  0,  0,  0 }, { 0,96, 30,100}, {83, 0,60, 0,70 } },
    { "WOBBLE",      { 32,60,42,60, 60,60,20,32 }, { 14, 10, 18, 30, 70, 90,  0,  0 }, { 0,70,120,60 }, {52, 0, 0, 5,40 } },
    { "SWEEP",       {116,30,116,90, 85,30,50,64 },{ 92, 83, 40,  0, 30, 60,  127,  6 }, {40,95,110,100}, {64, 0, 0, 0,100 } },
    { "PWM SYNTH", {53,50,53,70,88,15,30,32}, {58,48,16,4,45,60,127,0}, {4,84,100,74}, {64,0,40,0,70},
      {0,0,0,0,29,20,0,0,32,80,127,64} },
    { "DETUNE STAB", {32,90,42,60,56,30,95,96}, {42,29,48,14,60,0,0,0}, {0,78,0,70}, {52,0,70,0,100},
      {0,66,0,60,0,0,0,0,0,80,127,80} },
    { "GATED SYNTH", {32,80,32,70,52,35,40,96}, {34,27,36,8,108,80,0,0}, {0,80,120,60}, {76,0,30,0,90},
      {0,0,0,0,29,20,127,0,64,64,127,64} },
    { "HOOVER SAW", {32,90,53,70,104,20,20,127}, {29,25,70,45,45,60,127,0}, {0,80,110,60}, {52,0,30,12,90},
      {0,0,0,0,29,20,0,0,32,80,127,64} },
},
[ENG_BASS] = {
    { "SINE SUB",    { 11,64, 0, 0, 70, 0,10, 0 }, { 26,  0,  0, 14, 60,  0,  0,  0 }, { 0,70,120,58 }, { 0, 0, 0,13, 0 } },
    { "REESE",       { 32,70,32,70, 58,20,30,32 }, { 25, 25, 34, 30, 34, 30,  127,  0 }, { 0,75,110,62 }, {64, 0, 0,18, 0 } },
    { "SYNTHWAVE BASS",{32,60,32,60,60,20,60, 0 }, { 26, 14, 14, 24, 60,  0,  0,  0 }, { 8,72,100,60 }, {52,70,50,14, 0 } },
    { "HOUSE BASS",  { 42,55, 0, 0, 48, 0,55, 0 }, { 33,  0,  0, 10, 60,  0,  0,  0 }, { 0,66, 80,56 }, { 0,66,50,18, 0 } },
    { "ACID",        { 32,40, 0, 0, 38,100,110,0 }, { 48,  0,  0, 45, 60,  0,  0,  0 }, { 0,62, 70,52 }, { 0,62,90,12, 0 } },
    { "GROWL",       { 74,50,32,60, 56,55,40, 0 }, { 38, 25,  6, 50, 72, 70,  0,  0 }, { 0,70,110,58 }, {52, 0, 0,19, 0 } },
    { "PLUCK BASS",  { 53,60,11,64, 50,30,90, 0 }, { 46, 34,  0, 15, 60,  0,  0,  0 }, { 0,76, 30,60 }, {52,60,60,26, 0 } },
    { "DRIVE BASS",  { 53,60,32,60, 60,30,55, 0 }, { 53, 37,  0, 70, 60,  0,  0,  0 }, { 0,72,100,60 }, {52,70,40,26, 0 } },
    { "808 LONG", {11,64,21,64,90,0,30,0}, {127,127,0,118,60,0,0,0}, {0,104,0,60}, {64,0,30,0,0},
      {0,60,0,50,0,0,0,0,0,80,127,64} },
    { "RUMBLE", {11,90,32,30,66,20,30,0}, {60,54,0,90,79,34,0,0}, {0,84,110,50}, {64,0,30,6,0},
      {0,0,0,0,0,0,0,0,96,80,127,64} },
    { "FM BASS", {84,24,11,64,76,8,70,0}, {36,49,0,24,60,0,0,0}, {0,78,70,48}, {64,0,80,4,0},
      {0,62,10,48,0,0,0,0,0,80,127,64} },
    { "HARD BASS", {32,60,42,60,70,35,60,0}, {127,127,10,95,60,0,0,0}, {0,68,90,42}, {64,0,60,8,0},
      {0,58,10,45,0,0,0,0,0,80,127,64} },
},
[ENG_KEYS] = {
    { "E.PIANO",     { 84,25,11,64, 80, 8,35,32 }, { 29, 39, 12,  0, 80,  6,  0,  0 }, { 0,100,40,90 }, {64,95,70, 0,50 } },
    { "LOFI KEYS",   { 21,64,11,64, 62, 6,30, 0 }, { 23, 17,  4,  6, 46,  8,  64, 14 }, { 2,94, 40,86 }, {76,90,50, 0,30 } },
    { "CLAV",        { 53,90,42,60, 92,45,50, 0 }, { 37, 14,  0, 15, 60,  0,  0,  0 }, { 0,70, 30,62 }, {76,68,80, 0,20 } },
    { "ORGAN KEYS",  { 63,80,63,100,110,0, 0,32 }, { 22, 13, 10, 18, 92,  6,  64,  0 }, { 0,30,127,58 }, {52, 0, 0, 8,60 } },
    { "BELL KEYS",   { 84,70,84,100,112,10,40,0 }, { 32, 18,  0,  0, 60,  0,  0,  0 }, { 0,100,20,100}, {88, 0,60, 0,50 } },
    { "SOFT KEYS",   { 21,64,11,100, 72, 8,30,32 },{ 44, 36, 14,  0, 60,  0,  0,  0 }, { 6,92, 50,88 }, {76, 0,50, 0,60 } },
    { "FUTURE KEYS", { 32,70,32,70, 64,25,90,64 }, { 45, 34, 30,  6, 60,  0,  0,  0 }, { 0,90, 40,84 }, {71,80,70, 0,90 } },
    { "GLASS KEYS",  { 84,90,11,64,112, 5,30,32 }, { 36, 34, 10,  0, 60,  0,  0,  0 }, { 0,98, 25,96 }, {88, 0,40, 0,80 } },
    { "DUB CHORD", {32,60,42,70,50,40,80,64}, {49,33,30,10,45,20,0,0}, {0,80,20,90}, {71,0,60,0,90},
      {0,72,10,70,0,0,0,0,0,80,127,64} },
    { "CHIP KEYS", {42,64,53,90,118,0,0,0}, {21,12,0,0,60,0,0,0}, {0,60,90,30}, {76,0,20,0,0},
      {0,0,0,0,0,0,0,0,0,64,127,64} },
    { "TREMOLO KEYS", {84,25,11,64,70,5,30,32}, {24,25,10,6,100,45,0,0}, {0,100,45,88}, {64,0,70,0,80},
      {0,80,30,70,0,0,0,0,0,90,127,64} },
    { "HARD STAB", {32,90,42,70,70,35,90,96}, {127,127,40,80,60,0,0,0}, {0,70,20,50}, {71,0,60,10,90},
      {0,60,10,50,0,0,0,0,0,80,127,64} },
},
[ENG_PAD] = {
    { "WARM PAD",    { 32,50,21,70, 62,12,30,64 }, { 31, 29, 40,  0, 30, 14,  0,  8 }, {88,100,110,104}, {64, 0, 0, 0,110 } },
    { "STRINGS",     { 32,70,32,90, 74, 8,25,96 }, { 44, 40, 52,  0, 70,  8,  64, 10 }, {84,100,112,102}, {76, 0,30, 0,120 } },
    { "GLASS PAD",   { 84,60,84,110,90,15,30,64 }, { 45, 32, 30,  0, 24, 25,  127,  0 }, {92,104,105,108}, {83, 0, 0, 0,110 } },
    { "DARK DRONE",  { 11,40,32,40, 48,20,20,64 }, { 22, 22, 46,  8, 20, 20,  0, 10 }, {96,104,112,110}, {52, 0, 0, 9,100 } },
    { "SWEEP PAD",   {116,40,116,80,74,30,40,96 }, {117, 82, 50,  0, 24, 60,  127,  4 }, {80,104,110,106}, {64, 0, 0, 0,120 } },
    { "CHOIR",       { 74,60,74,90, 88,25,25,64 }, {103, 93, 40,  0, 30, 22,  127, 12 }, {86,100,108,104}, {76, 0, 0, 0,110 } },
    { "SHIMMER",     { 32,80,84,90, 86,10,30,96 }, { 55, 33, 46,  0, 40, 25,  127,  0 }, {90,104,110,110}, {83, 0, 0, 0,127 } },
    { "AIR PAD",     { 11,64,21,64,100,10,20,64 }, { 32, 28, 40,  0, 24, 30,  0, 60 }, {96,104,110,110}, {76, 0, 0, 0,127 } },
    { "SLOW SWEEP PAD", {32,60,32,90,44,30,80,96}, {46,39,44,0,20,20,127,0}, {90,100,112,106}, {76,0,0,0,115},
      {108,100,90,100,29,20,0,0,0,64,127,64} },
    { "TAPE PAD", {21,64,32,40,56,10,20,64}, {31,21,34,10,52,6,64,8}, {86,100,108,104}, {52,0,0,0,90},
      {0,0,0,0,29,25,0,32,32,64,127,64} },
    { "FORMANT DRIFT", {74,30,74,90,92,20,25,64}, {82,72,30,0,34,70,127,0}, {90,104,110,108}, {76,0,0,6,110},
      {0,0,0,0,24,30,0,32,32,64,127,64} },
    { "INDUSTRIAL PAD", {105,60,32,30,60,45,30,64}, {10,10,30,60,24,60,0,40}, {60,100,120,90}, {52,0,0,20,100},
      {0,0,0,0,35,40,127,32,32,64,127,64} },
},
[ENG_LEAD] = {
    { "SAW LEAD",    { 32,80,32,60, 92,25,40,32 }, { 44, 23, 20, 12, 84,  6,  64,  0 }, { 0,80,105,70 }, {64, 0,50, 0,40 } },
    { "SQUARE LEAD", { 42,70, 0, 0, 88,25,40, 0 }, { 24,  0,  0, 10, 84,  6,  64,  0 }, { 0,75,105,68 }, { 0, 0,50, 7, 0 } },
    { "SYNC LEAD",   { 53,80,32,60, 96,35,60, 0 }, { 36, 28,  0, 20, 84,  6,  64,  0 }, { 2,78,100,70 }, {83,82,60, 0, 0 } },
    { "SUPERSAW LEAD",{32,90,32,90,100,20,40,96 }, { 55, 41, 44, 14, 84,  6,  64,  0 }, { 0,80,105,72 }, {76, 0,50, 0,60 } },
    { "SINE LEAD",   { 11,64,21,64, 74,10,25, 0 }, { 34, 23,  0,  6, 82, 10,  64,  4 }, {12,80,110,80 }, {76, 0,40, 0, 0 } },
    { "VIBRATO LEAD",{ 32,70,42,60, 90,20,35, 0 }, { 45, 25,  0,  8, 86, 14,  64,  0 }, { 4,78,110,74 }, {64, 0,40, 0, 0 } },
    { "ACID LEAD",   { 32,50, 0, 0, 62,90,80, 0 }, { 30,  0,  0, 25, 60,  0,  0,  0 }, { 0,74,100,68 }, { 0,76,70, 0, 0 } },
    { "OCTAVE LEAD", { 32,70,32,70, 94,22,40, 0 }, { 28, 22,  0, 10, 84,  6,  64,  0 }, { 0,78,105,70 }, {76, 0,50, 0, 0 } },
    { "FUNK LEAD", {42,80,53,90,100,30,30,0}, {23,17,0,50,60,0,0,0}, {0,70,110,50}, {64,0,50,0,0},
      {0,60,40,50,0,0,0,0,0,90,127,64} },
    { "PWM LEAD", {53,40,53,80,96,25,40,32}, {69,57,14,10,100,6,64,0}, {0,80,105,70}, {76,0,50,0,40},
      {0,0,0,0,50,50,127,32,0,80,127,64} },
    { "WHISTLE LEAD", {11,64,21,50,90,5,10,0}, {49,14,0,0,100,8,64,5}, {14,80,112,74}, {76,0,40,0,0},
      {0,0,0,0,0,0,0,0,0,80,127,64} },
    { "SCREECH", {53,90,116,80,80,95,80,0}, {106,80,0,90,94,50,0,0}, {0,70,110,45}, {76,0,50,0,0},
      {0,70,60,45,0,0,0,0,0,90,127,64} },
},
[ENG_PLUCK] = {
    { "SINE PLUCK",  { 11,64,21,64, 80, 5,40, 0 }, { 30, 10,  0,  4, 60,  0,  0,  0 }, { 0,92, 0,90 }, {76,74,50, 0,30 } },
    { "NYLON",       { 21,64,32,40, 70,15,70, 0 }, { 38, 17,  0,  0, 60,  0,  0,  0 }, { 0,96, 0,90 }, {76,80,60, 0,30 } },
    { "BELL PLUCK",  { 84,60,84,100,100,10,40,0 }, { 35, 18,  0,  0, 60,  0,  0,  0 }, { 0,100,0,96 }, {83, 0,60, 0,50 } },
    { "KOTO",        { 42,60,32,30, 72,35,80, 0 }, { 18, 12,  0,  6, 60,  0,  0,  0 }, { 0,94, 0,88 }, {76,76,70, 0,40 } },
    { "MUTED PLUCK", { 32,40, 0, 0, 56,25,60, 0 }, { 32,  0,  0,  8, 60,  0,  0,  0 }, { 0,88, 0,80 }, { 0,72,60, 9, 0 } },
    { "MARIMBA",     { 21,64,11,64, 84, 5,30, 0 }, { 43, 24,  0,  0, 60,  0,  0,  0 }, { 0,86, 0,80 }, {88,66,50, 8, 0 } },
    { "FUTURE PLUCK",{ 32,90,32,90, 60,30,100,96}, { 55, 45, 40, 10, 60,  0,  0,  0 }, { 0,90, 0,86 }, {64,72,70, 0,110 } },
    { "DIGITAL",     { 95,60,95,90, 80,30,70,32 }, { 70, 49, 16, 10, 60,  0,  0,  0 }, { 0,90, 0,86 }, {71,74,70, 0,60 } },
    { "TECHNO PLUCK", {32,80,53,60,46,40,100,64}, {53,38,28,14,60,0,0,0}, {0,88,0,84}, {52,0,70,0,80},
      {0,66,0,66,0,0,0,0,0,80,127,64} },
    { "CHIP PLUCK", {42,64,42,64,124,0,0,0}, {71,33,0,0,60,0,0,0}, {0,66,0,40}, {83,0,20,0,0},
      {0,0,0,0,0,0,0,0,0,64,127,64} },
    { "WOOD PLUCK", {21,64,84,30,82,10,50,0}, {70,25,0,0,60,0,0,6}, {0,76,0,74}, {88,0,80,10,20},
      {0,50,0,50,0,0,0,0,0,90,127,64} },
    { "METAL PLUCK", {105,70,95,60,90,30,60,0}, {127,127,0,70,60,0,0,0}, {0,66,0,50}, {71,0,70,0,20},
      {0,56,0,50,0,0,0,0,0,90,127,64} },
},
};

/* Sampler presets all play the sample in slot 1 (the bundled PLUCK on a fresh
 * install, or whichever sample the SAMPLE knob selects). They are real
 * presets: START, TUNE, CUTOFF, LOOP, DRIVE and REVERSE are set per row. */
#define NSAMPLER_PRESETS 8
static const Preset SAMPLER_PRE[NSAMPLER_PRESETS] = {
    { "ONE SHOT",   { 0, 0,64,127, 0,  0, 0, 0 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,10 } },
    { "LOOP",       { 0, 0,64,127, 0,127, 0, 0 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,20 } },
    { "REVERSE",    { 0, 0,64,127, 0,  0, 0,127 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,10 } },
    { "PITCH UP",   { 0, 0,88,120, 0,  0, 0, 0 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,10 } },
    { "PITCH DOWN", { 0, 0,36,100, 0,  0, 0, 0 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,10 } },
    { "DARK",       { 0, 0,64, 55,30,  0,20, 0 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,10 } },
    { "BRIGHT",     { 0, 0,64,120, 0,  0,30, 0 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,10 } },
    { "START LATE", { 0,60,64,127, 0,  0, 0, 0 }, { 0,0,0,0,0,0,0,0 }, { 0, 0,127,10 } },
};
static const Preset MIDI_PRE    = { "INIT", { 0, 0,64,127,64,64, 0, 0 }, { 0,0,0,0,0,0,0,0 }, { 0,64,127,20 } };

const char *ENGINE_NAME_BANK[NENGINES] = { "WAVETABLE", "WAVETABLE", "WAVETABLE", "WAVETABLE",
                                           "WAVETABLE", "WAVETABLE", "SAMPLER", "MIDI OUT", "SAMPLE4ALL" };

const char *macro_name(int e, int m) {
    static const char *W[8] = { "WAVE 1", "POSITION 1", "WAVE 2", "POSITION 2", "CUTOFF", "RESONANCE", "ENV AMOUNT", "UNISON" };
    static const char *S[8] = { "SAMPLE", "START", "TUNE", "CUTOFF", "RESONANCE", "LOOP", "DRIVE", "REVERSE" };
    static const char *M[8] = { "CHANNEL", "PROGRAM", "TRANSPOSE", "VELOCITY", "GATE", "OCTAVE", "FIXED VEL", "MUTE" };
    if (m < 0 || m > 7) return "?";
    if (e <= ENG_PLUCK && ui_wave()) return wave_knob_name(g_ui.track, m);
    if (e == ENG_SA) return sa_macros[m];
    if (e == ENG_SAMPLER) return S[m];
    if (e == ENG_MIDI) return M[m];
    return W[m];
}
int plugin_cat(int e) { return e >= 0 && e < NENGINES ? e : 0; }
int plugin_flags(int e) { return (e == ENG_BASS || e == ENG_LEAD) ? PF_MONO : 0; }
const char *plugin_blurb(int e) {
    switch (e) {
    case ENG_SYNTH: return "Two wavetable oscillators, morphing position, filter and envelope. No effects: the mixer sends do that.";
    case ENG_BASS:  return "The same engine voiced for bass: short envelopes, low cutoff, mono per track.";
    case ENG_KEYS:  return "Bell, organ and pluck voicings for chords and melodies.";
    case ENG_PAD:   return "Slow attacks and moving wavetables for pads and drones.";
    case ENG_LEAD:  return "Mono leads with unison, resonance and vibrato.";
    case ENG_PLUCK: return "Fast attacks and short decays for plucks and mallets.";
    case ENG_SA: return "X loads a sample. Y previews. B on the preset row restores the factory sound.";
    case ENG_SAMPLER: return "Sampler presets play the sample in slot 1: start, tune, filter, loop, reverse. Load your own with X.";
    case ENG_MIDI:  return "Sends this track's notes to MIDI OUT. Set the channel and transpose below.";
    }
    return "";
}
int plugin_stick(int e, int a) {
    if (e == ENG_SA) return a ? P_M6 : P_M5;
    if (e == ENG_SAMPLER) return a ? P_M3 : P_M2;
    if (e == ENG_MIDI) return a ? P_M1 : P_M2;
    return a ? P_M6 : P_M5;    /* left stick: cutoff / resonance */
}
int preset_count(int e) {
    if (e == ENG_SA) return SA_PRESETS;
    if (e >= 0 && e <= ENG_PLUCK) return NPRESETS;
    if (e == ENG_SAMPLER) return NSAMPLER_PRESETS;
    if (e == ENG_MIDI) return 16;
    return 1;
}
const char *preset_name(int e, int i) {
    static const char *CH[16] = { "CHANNEL 1", "CHANNEL 2", "CHANNEL 3", "CHANNEL 4", "CHANNEL 5", "CHANNEL 6", "CHANNEL 7", "CHANNEL 8",
        "CHANNEL 9", "CHANNEL 10", "CHANNEL 11", "CHANNEL 12", "CHANNEL 13", "CHANNEL 14", "CHANNEL 15", "CHANNEL 16" };
    if (e == ENG_SA) return sa_presets[(unsigned)i < SA_PRESETS ? i : 0].name;
    if (e >= 0 && e <= ENG_PLUCK) return (i >= 0 && i < NPRESETS) ? PRE[e][i].name : "INIT";
    if (e == ENG_SAMPLER) return (i >= 0 && i < NSAMPLER_PRESETS) ? SAMPLER_PRE[i].name : "ONE SHOT";
    if (e == ENG_MIDI) return CH[(unsigned)i < 16 ? i : 0];
    return "INIT";
}
static const Preset *preset_of(int e, int i) {
    if (e >= 0 && e <= ENG_PLUCK) return (i >= 0 && i < NPRESETS) ? &PRE[e][i] : &PRE[e][0];
    if (e == ENG_SAMPLER) return (i >= 0 && i < NSAMPLER_PRESETS) ? &SAMPLER_PRE[i] : &SAMPLER_PRE[0];
    if (e == ENG_MIDI) return &MIDI_PRE;
    return &PRE[ENG_SYNTH][0];
}
void preset_apply(Track *t, int e, int i) {
    if (!t) return;
    if (e == ENG_SA) {
        t->preset = (unsigned)i < SA_PRESETS ? i : 0;
        const SaPreset *p = &sa_presets[t->preset];
        memcpy(t->p + P_M1, p->macro, sizeof p->macro);
        memcpy(t->p + P_ATK, p->adsr, sizeof p->adsr);
        return;
    }
    const Preset *p = preset_of(e, i);
    for (int k = 0; k < 8; k++) t->p[P_M1 + k] = p->m[k];
    t->p[P_LEVEL1] = p->x[0]; t->p[P_LEVEL2] = p->x[1];
    t->p[P_DETUNE] = p->x[2]; t->p[P_DRIVE] = p->x[3];
    t->p[P_LFO_RATE] = p->x[4]; t->p[P_LFO_AMT] = p->x[5];
    t->p[P_LFO_DEST] = p->x[6]; t->p[P_NOISE] = p->x[7];
    for (int k = 0; k < 4; k++) t->p[P_ATK + k] = p->adsr[k];
    t->p[P_PITCH2] = p->y[0]; t->p[P_FDEC] = p->y[1]; t->p[P_VELF] = p->y[2]; t->p[P_SUB] = p->y[3]; t->p[P_WIDTH] = p->y[4];
    /* Rows before 1.3.1 keep the old behavior: filter follows amp, LFO 2 is off,
     * both LFOs use their first destination and sine shape. */
    static const uint8_t OLD[12] = { 0,0,0,0, 0,0,0,0, 0, 64,127,64 };
    static const uint8_t DST[12] = { P_FATK, P_FDCY, P_FSUS, P_FREL, P_LFO2_RATE, P_LFO2_AMT, P_LFO2_DEST, P_LFO2_SHAPE, P_LFO_SHAPE, P_FKEY, P_ADEPTH, P_FCURVE };
    for (int k = 0; k < 12; k++) t->p[DST[k]] = p->z[10] ? p->z[k] : OLD[k];
    if (e == ENG_MIDI) t->p[P_M1] = (uint8_t)((((unsigned)i < 16 ? i : 0) * 127 + 14) / 15);   /* CHANNEL */
}

/* ---- WAVE4ALL on a channel (UI thread) ---- */
static int wants_wave(const Track *tr) { return tr->wave && tr->engine <= ENG_PLUCK; }
int wave_wanted(void) {
    int n = 0;
    for (int t = 0; t < g_song.track_count; t++) n += wants_wave(&g_song.tr[t]);
    return n;
}
int wave_free_for(int t) { return wave_has(t) || wave_count() < wave_max(); }
int wave_sound(const Track *tr) {
    if (tr->wmiss[0]) { int i = wave_preset_find("INIT"); return i < 0 ? 0 : i; }
    return tr->wsound ? tr->wsound - 1 : wave_preset_first(tr->engine <= ENG_PLUCK ? tr->engine : 0);
}
int wave_apply(Track *tr, int t, int i) {
    unsigned char k[WAVE_KNOBS];
    if (i < 0 || i >= wave_preset_count() || !wave_attach(t, i, k)) return 0;
    int e = wave_preset_cat(i);
    if (tr->engine != e) { tr->engine = (uint8_t)e; tr->preset = 0; }
    tr->wave = 1; tr->wsound = (uint16_t)(i + 1); memset(tr->wmiss, 0, sizeof tr->wmiss);
    for (int m = 0; m < WAVE_KNOBS; m++) tr->p[P_M1 + m] = k[m];
    return 1;
}
void wave_new_channel(int t) {
    Track *tr = &g_song.tr[t];
    if (!g_wave_mode || tr->wave || tr->engine > ENG_PLUCK || wave_wanted() >= wave_max()) return;
    int i = wave_preset_find(tr->engine ? wave_factory_name(tr->engine, tr->preset) : "INIT");
    Track n = *tr;
    if (!wave_apply(&n, t, i < 0 ? wave_preset_first(tr->engine) : i)) return;
    song_lock(); *tr = n; song_unlock();
}
void wave_first_channels(int on) {
    song_lock();
    for (int t = 0, n = 0; t < g_song.track_count; t++) {
        Track *tr = &g_song.tr[t];
        tr->wave = on && tr->engine <= ENG_PLUCK && n < wave_max();
        n += tr->wave;
    }
    song_unlock();
}

/* ---- the preset menu's lists ---- */
const char *PLG_NAME[NPLG] = { "WAVE4ALL", "WAVE4ALL LITE", "SAMPLE4ALL", "SAMPLER", "MIDI" };
static const struct { const char *name, *style; int engine; } WCAT[] = {   /* preset_style -> category */
    { "ALL", NULL, ENG_SYNTH }, { "BASS", "Bass", ENG_BASS }, { "KEYS", "Keys", ENG_KEYS }, { "PAD", "Pad", ENG_PAD },
    { "LEAD", "Lead", ENG_LEAD }, { "PLUCK", "Pluck", ENG_PLUCK }, { "SEQUENCE", "Sequence", ENG_SYNTH },
    { "DRUMS", "Percussion", ENG_SAMPLER }, { "FX", "SFX", ENG_MIDI }, { "EXPERIMENTAL", "Experiment", ENG_SA } };
int plg_of(const Track *tr) {
    if (tr->engine <= ENG_PLUCK) return tr->wave ? PLG_WAVE : PLG_LITE;
    return tr->engine == ENG_SA ? PLG_SA : tr->engine == ENG_SAMPLER ? PLG_SAMPLER : PLG_MIDI;
}
int plg_cats(int plg) {
    return plg == PLG_WAVE ? (int)(sizeof WCAT / sizeof *WCAT) : plg == PLG_LITE ? ENG_PLUCK + 2 : plg == PLG_SA ? 3 : 1;
}
const char *plg_cat_name(int plg, int c) {
    if (c < 0 || c >= plg_cats(plg)) return "";
    if (plg == PLG_WAVE) return WCAT[c].name;
    if (plg == PLG_MIDI) return "CHANNELS";
    if (!c) return "ALL";
    return plg == PLG_LITE ? CAT_NAME[c - 1] : c == 1 ? "DRUM KITS" : "PITCHED";
}
int plg_cat_engine(int plg, int c) {
    if (plg == PLG_WAVE) return c >= 0 && c < plg_cats(plg) ? WCAT[c].engine : ENG_SYNTH;
    if (plg == PLG_LITE) return c > 0 ? c - 1 : ENG_SYNTH;
    return plg == PLG_SA ? ENG_SA : plg == PLG_SAMPLER ? ENG_SAMPLER : ENG_MIDI;
}
/* walks one category: its nth sound (want < 0), or the row of sound `want`; *n gets the count */
static int plg_walk(int plg, int cat, int nth, int want, int *n) {
    int seen = 0, hit = -1;
    int e0 = plg == PLG_LITE ? (cat > 0 ? cat - 1 : 0) : plg_cat_engine(plg, cat), e1 = plg == PLG_LITE && !cat ? ENG_PLUCK : e0;
    if (plg == PLG_WAVE) e0 = e1 = 0;
    for (int e = e0; e <= e1; e++) {
        int count = plg == PLG_WAVE ? wave_preset_count() : preset_count(e);
        for (int i = 0; i < count; i++) {
            if (plg == PLG_WAVE && WCAT[cat].style && strcmp(WCAT[cat].style, wave_preset_style(i))) continue;
            if (plg == PLG_SA && cat && (cat == 1) != sa_kit(i)) continue;
            int id = plg == PLG_WAVE ? i : e * 256 + i;
            if (want >= 0 ? id == want : seen == nth) hit = want >= 0 ? seen : id;
            seen++;
        }
    }
    if (n) *n = seen;
    return hit;
}
static int plg_ok(int plg, int cat) { return plg >= 0 && plg < NPLG && cat >= 0 && cat < plg_cats(plg); }
int plg_count(int plg, int cat) { int n = 0; if (plg_ok(plg, cat)) plg_walk(plg, cat, -1, -1, &n); return n; }
int plg_id(int plg, int cat, int n) { return plg_ok(plg, cat) && n >= 0 ? plg_walk(plg, cat, n, -1, NULL) : -1; }
int plg_row(int plg, int cat, int id) { return plg_ok(plg, cat) && id >= 0 ? plg_walk(plg, cat, -1, id, NULL) : -1; }
const char *plg_name(int plg, int id) { return id < 0 ? "" : plg == PLG_WAVE ? wave_preset_name(id) : preset_name(id / 256, id % 256); }
int midi_channel(const Track *tr) { return tr->p[P_M1] * 15 / 127; }
int plg_track_id(const Track *tr) {
    if (plg_of(tr) == PLG_WAVE) return tr->wmiss[0] ? -1 : wave_sound(tr);
    return tr->engine * 256 + (tr->engine == ENG_MIDI ? midi_channel(tr) : tr->preset);
}
int plg_track_cat(const Track *tr) {
    int plg = plg_of(tr), id = plg_track_id(tr);
    for (int c = 1; c < plg_cats(plg); c++) if (plg_row(plg, c, id) >= 0) return c;
    return 0;
}
const char *plg_track_name(const Track *tr) { return plg_of(tr) == PLG_WAVE && tr->wmiss[0] ? tr->wmiss : plg_name(plg_of(tr), plg_track_id(tr)); }
const char *plugin_knob_text(int e, int k, int v, char *b, int n) {
    if (v < 0) v = 0; if (v > 127) v = 127;
    if (e <= ENG_PLUCK && ui_wave()) { wave_knob_text(g_ui.track, k, v, b, n); return b; }
    if (e == ENG_SA) {
        if (k == SA_MODE) {
            static const char *modes[] = {"ONE SHOT", "GATE", "LOOP"};
            return modes[sa_mode(v / 127.f)];
        }
        if (k == SA_REVERSE) return v >= 64 ? "ON" : "OFF";
        if (k == SA_TUNE) snprintf(b, n, "%+.1f st", sa_tune(v / 127.f));
        else snprintf(b, n, "%d%%", (v * (k == SA_GAIN ? 150 : 100) + 63)/127);
        return b;
    }
    if (e == ENG_SAMPLER) {
        switch (k) {
        case 0: { int want = (int)(v * (MAX_SAMPLES - 1) / 127.f), at = -1, seen = 0;
            for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { if (seen++ == want) { at = i; break; } }
            if (at < 0) for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { at = i; break; }
            if (at < 0) snprintf(b, n, "NO SAMPLE");
            else snprintf(b, n, "%s", g_samples[at].name);
            return b; }
        case 1: snprintf(b, n, "%d%%", v * 100 / 127); return b;
        case 2: snprintf(b, n, "%+.1f st", (v - 64) * 24.f / 127.f); return b;
        case 3: snprintf(b, n, "%.0f Hz", knob_hz(v / 127.f)); return b;
        case 4: snprintf(b, n, "%d%%", v * 100 / 127); return b;
        case 5: snprintf(b, n, "%s", v > 63 ? "ON" : "OFF"); return b;
        case 6: snprintf(b, n, "%d%%", v * 100 / 127); return b;
        default: snprintf(b, n, "%s", v > 63 ? "ON" : "OFF"); return b;
        }
    }
    if (e == ENG_MIDI) {
        switch (k) {
        case 0: snprintf(b, n, "%d", 1 + v * 15 / 127); return b;
        case 1: snprintf(b, n, "%d", v); return b;
        case 2: snprintf(b, n, "%+d st", (v - 64) * 24 / 64); return b;
        case 3: snprintf(b, n, "%d%%", v * 100 / 127); return b;
        case 4: snprintf(b, n, "%d%%", v * 200 / 127); return b;
        case 5: snprintf(b, n, "%+d", v / 16 - 4); return b;
        case 6: snprintf(b, n, "%d", v); return b;
        default: snprintf(b, n, "%s", v > 63 ? "ON" : "OFF"); return b;
        }
    }
    switch (k) {
    case 0: case 2: { int t = (v * (NTAB - 1) + 63) / 127; snprintf(b, n, "%s", WT_NAME[t]); return b; }
    case 1: case 3: snprintf(b, n, "%d%%", v * 100 / 127); return b;
    case 4: snprintf(b, n, "%.0f Hz", knob_hz(v / 127.f)); return b;
    case 5: case 6: snprintf(b, n, "%d%%", v * 100 / 127); return b;
    case 7: snprintf(b, n, "x%d", 1 + v * 3 / 127); return b;
    default: snprintf(b, n, "%d", v); return b;
    }
}

int synth_render_lite(int t, float *out, int n);
/* ---- voices ------------------------------------------------------------------------ */
enum { ST_OFF, ST_ATT, ST_DEC, ST_SUS, ST_REL };
typedef struct {
    uint8_t  st, track, note, eng;
    int32_t  delay;            /* samples until the note starts inside the block */
    int32_t  gate;             /* samples until release; < 0 = held */
    uint32_t age, rng;
    float    vel, freq, freq_to;
    float    env, att_inc, dec_c, rel_c, sus;
    float    lfo;
    float    ph[2][4];         /* oscillator 1/2, up to 4 unison phases */
    int      uni;
    float    ic1, ic2;         /* filter state */
    float    sp;               /* sampler position */
    int      smp;
    SaVoice  sa;
    SaSource source;
    uint8_t  pad;              /* sample4all kit: the pad (its own settings, 1.25) */
    float    fenv, subph;      /* 1.25 LITE: filter envelope (legacy decay), sub oscillator phase */
    float    fenv_env;         /* filter envelope ADSR level 0..1 */
    uint8_t  fenv_st;          /* filter envelope stage (ST_ATT etc) */
    float    fenv_att_inc, fenv_dec_c, fenv_rel_c, fenv_sus;
    float    lfo2;             /* LFO 2 phase */
    float    ic3, ic4;         /* 1.25 LITE: right channel filter state (WIDTH) */
    float    gl, gr;           /* sample4all kit: the pad's pan (1, 1 = centre) */
    float    last;
} Voice;
static Voice V[MAXV];
static uint32_t g_age;
/* A stolen voice is copied here and faded out over ~10 ms instead of being
 * cut mid-cycle, which clicks. */
#define NGHOST 4
static Voice G[NGHOST];
static float g_steal_c;
static void ghost_keep(const Voice *v) {
    if (v->st == ST_OFF || v->delay > 0 || v->env < 0.001f) return;
    int g = 0; float least = 2;
    for (int i = 0; i < NGHOST; i++) {
        if (G[i].st == ST_OFF) { g = i; break; }
        if (G[i].env < least) { least = G[i].env; g = i; }
    }
    G[g] = *v;
    G[g].st = ST_REL; G[g].gate = 0; G[g].rel_c = g_steal_c;
}
static uint8_t sa_patch[MAX_TRACKS], sa_slots[MAX_TRACKS][SA_PADS], sa_pps[MAX_TRACKS][SA_PADS][SA_PP];
void synth_sa_snapshot(int t, const Track *tr) {
    sa_patch[t] = tr->preset;
    memcpy(sa_slots[t], tr->sa_slot[tr->preset], SA_PADS);
    memcpy(sa_pps[t], tr->sa_pp, sizeof sa_pps[t]);
}
/* a kit pad's eight macros: its own value where it has one, else the channel's (live) */
static inline void sa_macros_for(const Voice *v, const float *p, float *m) {
    const uint8_t *o = sa_pps[v->track][v->pad];
    int kit = sa_kit(sa_patch[v->track]);
    for (int k = 0; k < 8; k++) m[k] = kit && o[k] ? (o[k] - 1) / 127.f : p[P_M1 + k];
}

/* ---- MIDI OUT ---------------------------------------------------------------------- */
static inline int midi_note_for(int t, int note, const float *p) {
    (void)t;
    int tr = (int)((p[P_M3] - 0.5f) * 48);
    int oc = (int)(p[P_M6] * 8) - 4;
    return note + tr + oc * 12;
}
static inline int midi_vel_for(int vel, const float *p) {
    int v = (int)(vel * p[P_M4]);
    if (p[P_M7] > 0.01f) v = (int)(p[P_M7] * 127);   /* fixed velocity */
    return v < 1 ? 1 : v > 127 ? 127 : v;
}

/* ---- note on / off ----------------------------------------------------------------- */
static int is_mono(int e) { return (plugin_flags(e) & PF_MONO) != 0; }

/* MIDI OUT: a clip note's note-off waits here (samples to go), like a voice's gate.
 * Before 1.24 MIDI OUT notes left at the start of the audio block and clip notes
 * were only released by stop / all notes off. */
#define MIDI_HELD 128
static struct { int32_t left; uint8_t used, track, ch, note; } g_mheld[MIDI_HELD];
static void midi_held_off(int t, int ch, int note, int at) {   /* t < 0: every track */
    for (int i = 0; i < MIDI_HELD; i++)
        if (g_mheld[i].used && (t < 0 || g_mheld[i].track == t) && (ch < 0 || (g_mheld[i].ch == ch && g_mheld[i].note == note))) {
            if (at >= 0) midi_out_note_at(g_mheld[i].ch, g_mheld[i].note, 0, 0, at);
            g_mheld[i].used = 0;
        }
}
/* A live note (keys, pads, preview) is released on the channel and pitch it was played on, even if
 * CHANNEL, TRANSPOSE or the plugin changed while it was held. */
static struct { uint8_t ch, note; } g_mlive[MAX_TRACKS][128];     /* ch 0 = not held */
static int midi_live_off(int t, int note) {                       /* note < 0: all of them */
    int n = 0;
    for (int k = note < 0 ? 0 : note; k < 128 && (note < 0 || k == note); k++)
        if (g_mlive[t][k].ch) { midi_out_note(g_mlive[t][k].ch, g_mlive[t][k].note, 0, 0); g_mlive[t][k].ch = 0; n++; }
    return n;
}
/* once per engine segment of n samples, after its notes were scheduled */
void synth_midi_tick(int n) {
    for (int i = 0; i < MIDI_HELD; i++) {
        if (!g_mheld[i].used) continue;
        if (g_mheld[i].left < n) { midi_out_note_at(g_mheld[i].ch, g_mheld[i].note, 0, 0, g_mheld[i].left); g_mheld[i].used = 0; }
        else g_mheld[i].left -= n;
    }
}

void synth_note_on(int t, int note, int vel, int delay, int gate) {
    int e = g_teng[t];
    if (note < 0 || note > 127) return;
    if (wave_on(t)) {
        wave_note(t, note, vel, delay, 1);
        if (gate >= 0) wave_note(t, note, 0, delay + gate, 0);
        return;
    }
    const float *p = g_tp[t];
    if (e == ENG_MIDI) {
        int ch = 1 + (int)(p[P_M1] * 15);
        int v = midi_vel_for(vel, p), mn = midi_note_for(t, note, p);
        if (mn < 0 || mn > 127) return;
        midi_held_off(t, ch, mn, delay);         /* the same note still held: release it first */
        if (gate < 0) midi_live_off(t, note);
        midi_out_note_at(ch, mn, v, 1, delay);
        if (gate < 0) { g_mlive[t][note].ch = (uint8_t)ch; g_mlive[t][note].note = (uint8_t)mn; }
        if (gate >= 0) {
            int i = 0;
            while (i < MIDI_HELD && g_mheld[i].used) i++;
            if (i < MIDI_HELD) g_mheld[i] = (typeof(g_mheld[0])){ delay + (gate > 0 ? gate : 1), 1, (uint8_t)t, (uint8_t)ch, (uint8_t)mn };
            else midi_out_note_at(ch, mn, 0, 0, delay + (gate > 0 ? gate : 1));   /* table full: send the off now, timed */
        }
        return;
    }
    int pad = 0, kit = e == ENG_SA && sa_kit(sa_patch[t]);
    if (kit && (pad = sa_pad(note)) < 0) return;
    /* mono engines: retune the voice that is already playing */
    if (is_mono(e)) {
        for (int i = 0; i < MAXV; i++) {
            Voice *v = &V[i];
            if (v->st != ST_OFF && v->track == t && v->eng == e && v->st != ST_REL && v->delay == 0) {
                v->freq_to = note_hz[note];
                v->note = (uint8_t)note; v->gate = gate; v->vel = vel / 127.f;
                return;
            }
        }
    }
    int best = -1; uint32_t oldest = 0xFFFFFFFF;
    for (int i = 0; i < MAXV; i++) {
        if (V[i].st == ST_OFF) { best = i; break; }
        uint32_t a = V[i].age + (V[i].st == ST_REL ? 0 : 0x40000000u);
        if (a < oldest) { oldest = a; best = i; }
    }
    Voice *v = &V[best];
    ghost_keep(v);
    uint32_t seed = v->rng ? v->rng : 0x9E3779B9u * (best + 1);
    memset(v, 0, offsetof(Voice, last));
    v->rng = seed;
    v->st = ST_ATT; v->track = (uint8_t)t; v->note = (uint8_t)note; v->eng = (uint8_t)e;
    v->delay = delay; v->gate = gate; v->age = ++g_age;
    v->vel = vel / 127.f;
    v->freq = v->freq_to = note_hz[note];
    v->sus = p[P_SUS];
    v->fenv = 1; v->subph = 0; v->ic3 = v->ic4 = 0;
    {
        float at = knob_time(p[P_ATK]), de = knob_time(p[P_DEC]), re = knob_time(p[P_REL]);
        v->att_inc = 1.f / (at * g_rate_f);
        v->dec_c = 1.f - expf(-1.f / (de * g_rate_f));
        v->rel_c = expf(-1.f / (re * g_rate_f));
    }
    /* filter envelope ADSR: if all four params are 0, follow the amp envelope (backward compat) */
    {
        int fenv_on = p[P_FATK] > 0 || p[P_FDCY] > 0 || p[P_FSUS] > 0 || p[P_FREL] > 0;
        v->fenv_env = 0; v->fenv_st = fenv_on ? ST_ATT : ST_OFF;
        v->fenv_sus = p[P_FSUS];
        if (fenv_on) {
            float fat = knob_time(p[P_FATK]), fde = knob_time(p[P_FDCY]), fre = knob_time(p[P_FREL]);
            v->fenv_att_inc = 1.f / (fat * g_rate_f);
            v->fenv_dec_c = 1.f - expf(-1.f / (fde * g_rate_f));
            v->fenv_rel_c = expf(-1.f / (fre * g_rate_f));
        }
    }
    v->lfo2 = 0;
    if (e == ENG_SA) {
        const uint8_t *o = sa_pps[t][pad];
        v->pad = (uint8_t)pad; v->gl = v->gr = 1;
        if (kit) {                                         /* the pad's own envelope and pan */
            float at = knob_time(o[8] ? (o[8] - 1) / 127.f : p[P_ATK]), de = knob_time(o[9] ? (o[9] - 1) / 127.f : p[P_DEC]);
            float re = knob_time(o[11] ? (o[11] - 1) / 127.f : p[P_REL]);
            v->att_inc = 1.f / (at * g_rate_f);
            v->dec_c = 1.f - expf(-1.f / (de * g_rate_f));
            v->rel_c = expf(-1.f / (re * g_rate_f));
            if (o[10]) v->sus = (o[10] - 1) / 127.f;
            if (o[SAP_PAN]) { float x = ((o[SAP_PAN] - 1) - 64) / 63.f; x = x < -1 ? -1 : x > 1 ? 1 : x; v->gl = x > 0 ? 1 - x : 1; v->gr = x < 0 ? 1 + x : 1; }
        }
        float m[8]; sa_macros_for(v, p, m);
        int slot = sa_slots[t][pad] - 1;
        v->source = sa_factory(sa_patch[t], pad);
        if ((unsigned)slot < MAX_SAMPLES && g_samples[slot].data)
            v->source = (SaSource){g_samples[slot].data, g_samples[slot].frames, 2, g_rate};
        if (!sa_start(&v->sa, v->source, g_rate, kit, note, vel, m)) { v->st = ST_OFF; return; }
        if (v->sa.mode == SA_SHOT) v->gate = -1;
        if (v->sa.choke) for (int i = 0; i < MAXV; i++) {
            Voice *old = &V[i];
            if (old != v && old->st && old->track == t && old->eng == ENG_SA && old->sa.choke)
                sa_choke(&old->sa, delay > old->delay ? delay - old->delay : 0);
        }
        return;
    }
    v->uni = e == ENG_SAMPLER ? 1 : 1 + (int)(p[P_M8] * 3.99f);
    if (v->uni > 4) v->uni = 4;
    for (int k = 0; k < 4; k++) {
        v->ph[0][k] = ((seed >> (k * 5)) & 1023) * (1.f / 1024.f);          /* spread the unison starts */
        v->ph[1][k] = ((seed >> (k * 5 + 3)) & 1023) * (1.f / 1024.f);
    }
    if (e == ENG_SAMPLER) {
        int want = (int)(p[P_M1] * (MAX_SAMPLES - 1)), at = -1, seen = 0;
        for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { if (seen++ == want) { at = i; break; } }
        if (at < 0) for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { at = i; break; }
        v->smp = at;
        if (at < 0) { v->st = ST_OFF; return; }
        int rev = p[P_M8] > 0.5f;
        v->sp = rev ? g_samples[at].frames - 2 : p[P_M2] * g_samples[at].frames;
    }
}

void synth_note_off(int t, int note) {
    if (wave_live(t)) { if (note < 0) wave_all_off(t, 0); else wave_note(t, note, 0, 0, 0); }
    for (int i = 0; i < MAXV; i++) {
        Voice *v = &V[i];
        if (v->st == ST_OFF || v->st == ST_REL || v->track != t) continue;
        if (note >= 0 && v->eng == ENG_SA && v->sa.mode == SA_SHOT) continue;
        if (note < 0 || (v->note == note && v->gate < 0)) v->gate = 0;
    }
    if (midi_live_off(t, note > 127 ? 127 : note) && note >= 0) return;
    if (g_teng[t] == ENG_MIDI) {
        const float *p = g_tp[t];
        int ch = 1 + (int)(p[P_M1] * 15);
        int n = note < 0 ? -1 : midi_note_for(t, note, p);
        midi_out_note(ch, n < 0 ? 60 : n, 0, 0);
        if (note < 0) { midi_held_off(t, -1, 0, -1); for (int k = 0; k < 128; k++) midi_out_note(ch, midi_note_for(t, k, p), 0, 0); }
    }
}
void synth_all_off(int hard) {
    wave_all_off(-1, hard);
    for (int i = 0; i < MAXV; i++) {
        if (hard) V[i].st = ST_OFF;
        else if (V[i].st) { if (V[i].gate != 0) V[i].gate = 0; }
    }
    if (hard) for (int i = 0; i < NGHOST; i++) G[i].st = ST_OFF;
    midi_held_off(-1, -1, 0, 0);
    for (int t = 0; t < MAX_TRACKS; t++) midi_live_off(t, -1);
    for (int t = 0; t < MAX_TRACKS; t++) if (g_teng[t] == ENG_MIDI) {
        int ch = 1 + (int)(g_tp[t][P_M1] * 15);
        midi_out_cc(ch, 123, 0);                    /* all notes off on external gear */
        midi_out_cc(ch, 64, 0);                     /* sustain off */
    }
}
void synth_track_off(int t) {
    wave_all_off(t, 1);
    for (int i = 0; i < MAXV; i++) if (V[i].track == t) V[i].st = ST_OFF;
    for (int i = 0; i < NGHOST; i++) if (G[i].track == t) G[i].st = ST_OFF;
    midi_live_off(t, -1);
    if (g_teng[t] == ENG_MIDI) { midi_held_off(t, -1, 0, 0); midi_out_cc(1 + (int)(g_tp[t][P_M1] * 15), 123, 0); }
}
/* test: LITE voices still held (gate < 0, not releasing) */
int synth_held(void) { int n = 0; for (int i = 0; i < MAXV; i++) n += V[i].st != ST_OFF && V[i].st != ST_REL && V[i].gate < 0; return n; }
int synth_active(void) { int n = wave_voices(); for (int i = 0; i < MAXV; i++) n += V[i].st != ST_OFF; return n; }

/* ---- rendering ---------------------------------------------------------------------
 * Coefficients every 16 samples; the oscillator and envelope every sample. */
static inline float wt_read(const float (*tab)[WT_FRAMES][WT_N + 1], int t, float pos, float phase) {
    if (t <= 0) return 0;
    float x = pos * (WT_FRAMES - 1);
    int f = (int)x;
    if (f < 0) f = 0;
    if (f > WT_FRAMES - 2) f = WT_FRAMES - 2;
    float ff = x - f;
    const float *a = tab[t][f], *b = tab[t][f + 1];
    float ph = phase * WT_N;
    int i = (int)ph;
    if (i < 0 || i >= WT_N) {                    /* only if a phase ever slips out of 0..1 */
        phase -= floorf(phase);
        ph = phase * WT_N;
        i = (int)ph;
        if (i < 0) i = 0;
        if (i >= WT_N) i = WT_N - 1;
    }
    float fr = ph - i;
    float s0 = a[i] + (a[i + 1] - a[i]) * fr;
    float s1 = b[i] + (b[i + 1] - b[i]) * fr;
    return s0 + (s1 - s0) * ff;
}
int synth_table_count(void) { return NTAB; }
const char *synth_table_name(int table) { return (table >= 0 && table < NTAB) ? WT_NAME[table] : "OFF"; }

/* One cycle of a table at a morph position, for the SYNTH tab's display. This is
 * the same interpolation the oscillator uses; it reads the bright table, because
 * the screen has no Nyquist limit. */
void synth_wave_shape(int table, float pos, float *out, int n) {
    if (!out || n <= 0) return;
    if (table <= 0 || table >= NTAB) { memset(out, 0, sizeof(float) * n); return; }
    if (pos < 0) pos = 0;
    if (pos > 1) pos = 1;
    for (int i = 0; i < n; i++) out[i] = wt_read(g_wt, table, pos, (float)i / n);
}

/* Analog low-pass magnitude of the state-variable filter, for the display only.
 * cutoff in Hz, res 0..1, hz the point to measure. */
float synth_filter_gain(float cutoff_hz, float res, float hz) {
    if (cutoff_hz < 20) cutoff_hz = 20;
    if (cutoff_hz > 20000) cutoff_hz = 20000;
    if (res < 0) res = 0;
    if (res > 0.95f) res = 0.95f;
    float w0 = 6.2831853f * cutoff_hz, w = 6.2831853f * hz, k = 2.f - 2.f * res;
    float a = w0 * w0 - w * w, b = k * w0 * w;
    float d = sqrtf(a * a + b * b);
    return d < 1e-6f ? 1.f : (w0 * w0) / d;
}

static inline float env_step(Voice *v) {
    switch (v->st) {
    case ST_ATT: v->env += v->att_inc; if (v->env >= 1) { v->env = 1; v->st = ST_DEC; } break;
    case ST_DEC: v->env += (v->sus - v->env) * v->dec_c; if (fabsf(v->env - v->sus) < 0.0005f) { v->st = ST_SUS; if (v->sus < 0.001f) { v->st = ST_OFF; v->env = 0; } } break;
    case ST_SUS: v->env = v->sus; if (v->sus < 0.001f) { v->st = ST_OFF; v->env = 0; } break;
    case ST_REL: v->env *= v->rel_c; if (v->env < 0.0002f) { v->st = ST_OFF; v->env = 0; } break;
    }
    return v->env;
}

/* filter envelope ADSR: separate from the amp envelope, same shape */
static inline float fenv_step(Voice *v) {
    switch (v->fenv_st) {
    case ST_ATT: v->fenv_env += v->fenv_att_inc; if (v->fenv_env >= 1) { v->fenv_env = 1; v->fenv_st = ST_DEC; } break;
    case ST_DEC: v->fenv_env += (v->fenv_sus - v->fenv_env) * v->fenv_dec_c; if (fabsf(v->fenv_env - v->fenv_sus) < 0.0005f) v->fenv_st = ST_SUS; break;
    case ST_SUS: v->fenv_env = v->fenv_sus; break;
    case ST_REL: v->fenv_env *= v->fenv_rel_c; if (v->fenv_env < 0.0002f) v->fenv_env = 0; break;
    }
    return v->fenv_env;
}

static float lfo_shape(float phase, int shape) {
    if (shape == 1) return 1.f - 4.f * fabsf(phase - 0.5f);
    if (shape == 2) return phase < 0.5f ? 1.f : -1.f;
    if (shape == 3) return 2.f * phase - 1.f;
    return fsin(phase);
}

#define VOICE_GAIN 1.0f
static void render_wave(Voice *v, const float *p, float *out, float *side, int n) {
    int tab1 = (int)(p[P_M1] * (NTAB - 1) + 0.5f);
    int tab2 = (int)(p[P_M3] * (NTAB - 1) + 0.5f);
    float lvl1 = p[P_LEVEL1], lvl2 = p[P_LEVEL2];
    float pos1 = p[P_M2], pos2 = p[P_M4];
    float res = p[P_M6] * 0.95f;
    float envamt = p[P_M7] * 4.f;
    float drive = 1.f + p[P_DRIVE] * 7.f;
    float det = p[P_DETUNE] * 0.03f;
    float noise_amt = p[P_NOISE] * 0.5f;
    float lfo_rate = 0.05f * exp2f(8.643856f * p[P_LFO_RATE]);   /* 0.05 .. 20 Hz */
    float lfo_amt = p[P_LFO_AMT];
    int lfo_dest = (int)(p[P_LFO_DEST] * 2.99f); /* preserve the original three destinations */
    int lfo_shape1 = (int)(p[P_LFO_SHAPE] * 3.99f);
    int uni = v->uni < 1 ? 1 : v->uni;
    float inv_uni = 1.f / uni;
    /* 1.25 voice: oscillator 2 interval, own filter envelope, velocity -> filter, sub, width */
    int p2v = (int)(p[P_PITCH2] * 127 + .5f);
    float ratio2 = p2v ? exp2f((p2v - 64) / 12.f) : 1.f;
    float fdec_c = p[P_FDEC] > 0 ? expf(-1.f / (knob_time(p[P_FDEC]) * g_rate_f)) : 0;
    int fenv_adsr = v->fenv_st != ST_OFF;  /* filter ADSR is active */
    float velf = p[P_VELF] * (v->vel - 0.75f) * 0.6f;
    /* LFO 2 */
    float lfo2_rate = 0.05f * exp2f(8.643856f * p[P_LFO2_RATE]);
    float lfo2_amt = p[P_LFO2_AMT];
    int lfo2_dest = (int)(p[P_LFO2_DEST] * 2.99f);
    int lfo_shape2 = (int)(p[P_LFO2_SHAPE] * 3.99f);
    float lfo2_inc = lfo2_rate * g_inv_rate;
    float sub = p[P_SUB] * 0.8f, sub_inc = v->freq * 0.5f * g_inv_rate;
    float width = side ? p[P_WIDTH] : 0;
    int stereo = width > 0.01f && uni > 1;
    if (v->freq != v->freq_to) {                                /* mono legato: glide to the new note */
        v->freq += (v->freq_to - v->freq) * (1.f - expf(-n / (GLIDE_S * g_rate_f)));
        if (fabsf(v->freq - v->freq_to) < v->freq_to * 1e-4f) v->freq = v->freq_to;
    }
    float fmax = (v->freq > v->freq_to ? v->freq : v->freq_to) * (1.f + det) * (ratio2 > 1 ? ratio2 : 1);
    if (lfo_dest == 1) fmax *= exp2f(lfo_amt * 2.f / 12.f);
    const float (*tab)[WT_FRAMES][WT_N + 1] = g_wtm[wt_level(fmax)];
    float lfo_inc = lfo_rate * g_inv_rate;
    float pitch = v->freq * g_inv_rate;
    float keytrack = exp2f((v->note - 60) * (p[P_FKEY] / 127.f) / 12.f);
    SvfC c;
    for (int s = 0; s < n; s++) {
        if (v->gate > 0) { v->gate--; if (v->gate == 0) { v->st = ST_REL; if (fenv_adsr) v->fenv_st = ST_REL; } }
        else if (v->gate == 0 && v->st != ST_REL) { v->st = ST_REL; if (fenv_adsr) v->fenv_st = ST_REL; }
        float e = env_step(v);
        if (v->st == ST_OFF) break;
        /* filter envelope: ADSR takes priority, then legacy decay, then follows amp */
        float fe;
        if (fenv_adsr) fe = fenv_step(v);
        else if (fdec_c > 0) { v->fenv *= fdec_c; fe = v->fenv; }
        else fe = e;
        float curve = 1.f + (p[P_FCURVE] - 0.5f) * 2.f;
        fe = powf(fmaxf(fe, 0.f), curve);
        float amp_env = 1.f - p[P_ADEPTH] * (1.f - e);
        /* LFO 2: modulates filter cutoff */
        v->lfo2 = wrap1(v->lfo2 + lfo2_inc);
        v->lfo = wrap1(v->lfo + lfo_inc);
        float lfo2_val = lfo_shape(v->lfo2, lfo_shape2) * lfo2_amt;
        float lfo_val = lfo_shape(v->lfo, lfo_shape1) * lfo_amt;
        if ((s & 15) == 0) {
            float cut = p[P_M5] + envamt * fe * 0.25f + velf;
            if (cut < 0) cut = 0; if (cut > 1) cut = 1;
            float hz = knob_hz(cut) * keytrack;
            if (lfo_dest == 0) hz *= exp2f(lfo_val * 3.f);
            if (lfo2_dest == 0) hz *= exp2f(lfo2_val * 3.f);
            svf_set(&c, hz, res);
        }
        float vib = 1.f;
        if (lfo_dest == 1) vib *= exp2f(lfo_val * 2.f / 12.f);
        if (lfo2_dest == 1) vib *= exp2f(lfo2_val * 2.f / 12.f);
        float p1 = pos1, p2 = pos2;
        if (lfo_dest == 2) p1 += lfo_val * 0.5f;
        if (lfo2_dest == 2) p1 += lfo2_val * 0.5f;
        if (p1 < 0) p1 = 0; if (p1 > 1) p1 = 1;
        float o1 = 0, o2 = 0, d1 = 0, d2 = 0;             /* d: the left - right difference (WIDTH) */
        for (int k = 0; k < uni; k++) {
            float spread = uni > 1 ? (k - (uni - 1) * 0.5f) / ((uni - 1) * 0.5f) : 0;
            float ratio = (1.f + spread * det) * vib;
            float inc = pitch * ratio;
            float a = tab1 > 0 ? wt_read(tab, tab1, p1, v->ph[0][k]) : 0, b = tab2 > 0 ? wt_read(tab, tab2, p2, v->ph[1][k]) : 0;
            o1 += a; o2 += b;
            if (stereo) { d1 += a * spread; d2 -= b * spread; }
            v->ph[0][k] = wrap1(v->ph[0][k] + inc);
            v->ph[1][k] = wrap1(v->ph[1][k] + inc * ratio2);
        }
        float o = (o1 * lvl1 + o2 * lvl2) * inv_uni;
        if (sub > 0) { o += sub * fsin(v->subph); v->subph = wrap1(v->subph + sub_inc); }
        if (noise_amt > 0) o += noise(&v->rng) * noise_amt;
        float dn = drive > 2 ? drive * 0.5f : 1;
        if (stereo) {                                       /* two filtered channels: mid +- width x difference */
            float dd = (d1 * lvl1 + d2 * lvl2) * inv_uni * width;
            float yl = svf_lp(&c, &v->ic1, &v->ic2, ftanh((o + dd) * drive) / dn);
            float yr = svf_lp(&c, &v->ic3, &v->ic4, ftanh((o - dd) * drive) / dn);
            float g = amp_env * v->vel * VOICE_GAIN;
            out[s] += (yl + yr) * 0.5f * g;
            side[s] += (yl - yr) * 0.5f * g;
            continue;
        }
        o = ftanh(o * drive) / dn;
        float y = svf_lp(&c, &v->ic1, &v->ic2, o);
        out[s] += y * amp_env * v->vel * VOICE_GAIN;
    }
}

static void render_sampler(Voice *v, const float *p, float *out, int n) {
    if (v->smp < 0 || !g_samples[v->smp].data) { v->st = ST_OFF; return; }
    const Sample *sm = &g_samples[v->smp];
    float rate = exp2f((v->note - 60 + (p[P_M3] - 0.5f) * 24) / 12.f);
    int rev = p[P_M8] > 0.5f, loop = p[P_M6] > 0.5f;
    SvfC c;
    float res = p[P_M5] * 0.9f;
    float drive = 1.f + p[P_M7] * 4.f;
    float startf = p[P_M2] * sm->frames;
    for (int s = 0; s < n; s++) {
        if (v->gate > 0) { v->gate--; if (v->gate == 0) v->st = ST_REL; }
        else if (v->gate == 0 && v->st != ST_REL) v->st = ST_REL;
        float e = env_step(v);
        if (v->st == ST_OFF) break;
        if ((s & 15) == 0) svf_set(&c, knob_hz(p[P_M4]), res);
        int i = (int)v->sp;
        if (v->sp < 0 || i >= sm->frames - 1) {
            if (loop) { v->sp = rev ? sm->frames - 2 : startf; continue; }
            v->st = ST_OFF; break;
        }
        float f = v->sp - i;
        float l = sm->data[2 * i] + (sm->data[2 * i + 2] - sm->data[2 * i]) * f;
        float r = sm->data[2 * i + 1] + (sm->data[2 * i + 3] - sm->data[2 * i + 1]) * f;
        float y = svf_lp(&c, &v->ic1, &v->ic2, (l + r) * 0.5f);
        out[s] += ftanh(y * drive) / (drive > 2 ? drive * 0.5f : 1) * e * v->vel;
        v->sp += rev ? -rate : rate;
    }
}

/* Track t's sound for n (<= 128) frames, added to l / r, in two halves: synth_render_wave is the
 * WAVE4ALL engine (stereo: unison spread, chorus) and may run on another thread than
 * synth_render_track, which is everything else. LITE voices are mono (the mixer pans them). */
static void render_voice(Voice *v, const float *p, float *out, int n);
static float *g_side_out;            /* 1.25: where LITE voices with WIDTH put left - right */
int synth_wave_on(int t) { return wave_on(t); }
int synth_render_wave(int t, float *l, float *r, int n) { return wave_render(t, l, r, n, g_tp[t] + P_M1, g_engine_bpm); }
int synth_render_track(int t, float *l, float *r, int n) {
    static float side[128];
    static float mono[128];
    int any = 0;
    memset(mono, 0, sizeof(float) * n);
    memset(side, 0, sizeof(float) * n);
    g_side_out = side;
    int lite = synth_render_lite(t, mono, n);
    g_side_out = NULL;
    if (lite) {
        for (int i = 0; i < n; i++) { l[i] += mono[i] + side[i]; r[i] += mono[i] - side[i]; }
        any = 1;
    }
    /* sample4all pads with their own pan (synth_render_lite skips them) */
    static float one[128];
    for (int i = 0; i < MAXV; i++) {
        Voice *v = &V[i];
        if (v->st == ST_OFF || v->track != t || v->eng != ENG_SA || (v->gl == 1 && v->gr == 1)) continue;
        memset(one, 0, sizeof(float) * n);
        render_voice(v, g_tp[t], one, n);
        for (int j = 0; j < n; j++) { l[j] += one[j] * v->gl; r[j] += one[j] * v->gr; }
        any = 1;
    }
    return any;
}
static void render_voice(Voice *v, const float *p, float *out, int n) {
    int off = 0;
    if (v->delay > 0) {
        if (v->delay >= n) { v->delay -= n; return; }
        off = v->delay; v->delay = 0;
    }
    if (v->eng == ENG_SA) {
        float m[8]; sa_macros_for(v, p, m);
        for (int j = off; j < n; j++) {
            float sample;
            if (v->gate == 0) v->st = ST_REL;
            if (v->gate > 0) v->gate--;
            float amp = env_step(v);
            if (!v->st || !sa_next(&v->sa, v->source, m, &sample)) { v->st = ST_OFF; break; }
            out[j] += sample * amp;
        }
    } else if (v->eng == ENG_SAMPLER) render_sampler(v, p, out + off, n - off);
    else render_wave(v, p, out + off, g_side_out ? g_side_out + off : NULL, n - off);
}
int synth_render_lite(int t, float *out, int n) {
    const float *p = g_tp[t];
    int any = 0;
    for (int i = 0; i < MAXV; i++)
        if (V[i].st != ST_OFF && V[i].track == t && !(V[i].eng == ENG_SA && (V[i].gl != 1 || V[i].gr != 1))) { any = 1; render_voice(&V[i], p, out, n); }
    for (int i = 0; i < NGHOST; i++)
        if (G[i].st != ST_OFF && G[i].track == t) { any = 1; render_voice(&G[i], p, out, n); }
    return any;
}

/* ---- init + self-test ------------------------------------------------------------- */
/* sample4all's factory bank: two minutes of drums, computed at every start on all cores */
static int bank_thread(void *u) { (void)u; sa_work(); return 0; }
static void bank_render(void) {
    SDL_Thread *th[3] = { 0 };
    int n = audio_cores() - 1;
    sa_plan();
    for (int i = 0; i < n && i < 3; i++) th[i] = SDL_CreateThread(bank_thread, "bank", NULL);
    sa_work();
    for (int i = 0; i < 3; i++) if (th[i]) SDL_WaitThread(th[i], NULL);
}

void synth_init(int rate) {
    g_rate_f = (float)rate; g_inv_rate = 1.f / rate;
    for (int i = 0; i <= KNOB_LUT_N; i++) {
        float v = (float)i / KNOB_LUT_N;
        knob_hz_tab[i] = 30.f * powf(600.f, v);
        knob_time_tab[i] = 0.001f * powf(4000.f, v);
        tan_tab[i] = tanf(3.14159265f * v * 0.45f);
    }
    for (int n = 0; n < 128; n++) note_hz[n] = (float)(440.0 * pow(2.0, (n - 69) / 12.0));
    Uint64 t0 = SDL_GetPerformanceCounter();
    build_tables();
    double tables_ms = 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / SDL_GetPerformanceFrequency();
    t0 = SDL_GetPerformanceCounter();
    bank_render();
    double sample4all_ms = 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / SDL_GetPerformanceFrequency();
    d4a_log("synth: wavetables %.1f ms; sample4all %.1f ms", tables_ms, sample4all_ms);
    memset(V, 0, sizeof V);
    memset(G, 0, sizeof G);
    g_steal_c = expf(-1.f / (0.0015f * rate));
    for (int e = 0; e < NENGINES; e++) ENGINE_NAME[e] = ENGINE_NAME_BANK[e];
}

int synth_selftest(void) {
    float out[256];
    int bad = 0;
    synth_init(44100);
    for (int l = 0; l < WT_LEVELS; l++) for (int t = 1; t < NTAB; t++) for (int f = 0; f < WT_FRAMES; f++) {
        double dc = 0;
        for (int j = 0; j < WT_N; j++) dc += g_wtm[l][t][f][j];
        if (fabs(dc) > WT_N*1e-5) {
            printf("synth: DC offset in %s frame %d level %d\n", WT_NAME[t], f, l); bad++;
        }
    }
    for (int e = 0; e < NENGINES; e++) {
        if (e == ENG_MIDI || e == ENG_SAMPLER) continue;
        for (int pr = 0; pr < preset_count(e); pr++) {
            Track tmp; memset(&tmp, 0, sizeof tmp);
            preset_apply(&tmp, e, pr);
            for (int k = 0; k < NPARAMS; k++) g_tp[0][k] = tmp.p[k] / 127.f;
            g_teng[0] = e;
            memset(V, 0, sizeof V); memset(G, 0, sizeof G);
            if (e == ENG_SA) synth_sa_snapshot(0, &tmp);
            synth_note_on(0, e == ENG_SA && sa_kit(pr) ? 36 : 60, 100, 0, 48000);
            float peak = 0;
            for (int b = 0; b < 4; b++) {
                memset(out, 0, sizeof out);
                synth_render_lite(0, out, 256);
                for (int i = 0; i < 256; i++) {
                    if (!isfinite(out[i])) { bad++; break; }
                    if (fabsf(out[i]) > peak) peak = fabsf(out[i]);
                }
            }
            printf("synth: %-14s %-14s peak %5.3f\n", ENGINE_NAME[e], preset_name(e, pr), peak);
            if (peak < 1e-5f) { printf("synth: %s %s is silent\n", ENGINE_NAME[e], preset_name(e, pr)); bad++; }
        }
    }
    return bad == 0 ? 1 : 0;
}

/* 1.25: D4A_PRESETSTAT=1 -- every LITE preset through the real voice (stereo, WIDTH included):
 * a chord (a note for BASS / LEAD) held 1 s then released, at 44.1 kHz. Prints loudness (RMS),
 * peak, brightness (spectral centroid from zero crossings of the difference) and width. */
int synth_preset_stats(void) {
    synth_init(44100);
    static float l[128], r[128];
    for (int e = 0; e <= ENG_PLUCK; e++)
        for (int pr = 0; pr < NPRESETS; pr++) {
            Track tmp; memset(&tmp, 0, sizeof tmp);
            preset_apply(&tmp, e, pr);
            for (int k = 0; k < NPARAMS; k++) g_tp[0][k] = tmp.p[k] / 127.f;
            g_teng[0] = e;
            memset(V, 0, sizeof V); memset(G, 0, sizeof G);
            int chord[3] = { 48, 52, 55 }, nn = 3;
            if (e == ENG_BASS) { chord[0] = 36; nn = 1; }
            if (e == ENG_LEAD) { chord[0] = 60; nn = 1; }
            for (int i = 0; i < nn; i++) synth_note_on(0, chord[i], 100, 0, 44100);
            FILE *dump = NULL;
            if (getenv("D4A_PRESETDUMP")) { char fn[512]; snprintf(fn, sizeof fn, "%s/%d-%d.raw", getenv("D4A_PRESETDUMP"), e, pr); dump = fopen(fn, "wb"); }
            double ss = 0, sd = 0, peak = 0, prev = 0, dz = 0; int n = 0, cross = 0;
            for (int b = 0; b < 2 * 44100 / 128; b++) {
                memset(l, 0, sizeof l); memset(r, 0, sizeof r);
                if (wave_on(0)) synth_render_wave(0, l, r, 128);
                synth_render_track(0, l, r, 128);
                if (dump) for (int i = 0; i < 128; i++) { float lr[2] = { l[i], r[i] }; fwrite(lr, 4, 2, dump); }
                for (int i = 0; i < 128; i++, n++) {
                    double m = (l[i] + r[i]) * .5, d = (l[i] - r[i]) * .5;
                    ss += m * m; sd += d * d;
                    if (fabs(l[i]) > peak) peak = fabs(l[i]);
                    if (fabs(r[i]) > peak) peak = fabs(r[i]);
                    double df = m - prev; if ((df > 0) != (dz > 0)) cross++; dz = df; prev = m;
                }
            }
            if (dump) fclose(dump);
            double rms = sqrt(ss / n);
            printf("%-6s %-14s rms %6.1f dB  peak %6.1f dB  bright %5.0f Hz  width %5.2f\n", (e == 0 ? "SYNTH" : e == 1 ? "BASS" : e == 2 ? "KEYS" : e == 3 ? "PAD" : e == 4 ? "LEAD" : "PLUCK"), preset_name(e, pr),
                   20 * log10(rms + 1e-9), 20 * log10(peak + 1e-9), cross * 44100.0 / n / 2, sqrt(sd / n) / (rms + 1e-9));
        }
    return 1;
}
