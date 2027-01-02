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
#include "sampler.h"
#include "library.h"
#include "daw.h"
#include "wave.h"
#include "lite/lite.h"
#include <math.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

/* ---- shared with audio.c --------------------------------------------------------- */
float g_tp[MAX_TRACKS][NPARAMS];     /* effective parameters, 0..1, set by audio.c */
int   g_teng[MAX_TRACKS];
int   g_tvoice[MAX_TRACKS];          /* Track.voice, as the audio thread last saw it */
int   g_wave_mode, g_wave_legacy;     /* see daw.h */
double g_engine_bpm = 120;

/* a synth channel (SYNTH..PLUCK) that has a wave4all instance plays WAVE */
static inline int wave_on(int t) { return g_teng[t] <= ENG_PLUCK && wave_live(t); }
/* ... one without plays LITE: the 1.3.4 synthesizer (src/lite), or in songs from before it the voice below */
static inline int smp_on(int t) { return g_teng[t] == ENG_SAMPLER && g_tvoice[t] == SMP_VOICE; }
static inline int lite_on(int t) { return g_teng[t] <= ENG_PLUCK && g_tvoice[t] && !wave_live(t); }
/* the channel on screen plays the 1.3.4 LITE */
int ui_lite(void) { int t = g_ui.track; return t >= 0 && t < g_song.track_count && g_song.tr[t].engine <= ENG_PLUCK && g_song.tr[t].voice && !(g_song.tr[t].wave && wave_has(t)); }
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
 * WAVE4ALL LITE: src/lite/presets.json, in Hz, ms and %; tools/lite-presets.py turns it into
 * presets.h. A song stores the knob positions, so changing a sound here never changes a song;
 * it also stores the sound's place in its bank, for the name: add at the end of a bank. */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "lite/presets.h"
/* How far each WAVE4ALL and SAMPLE4ALL sound is from the common level, in half dB (tools/levels.py
 * measures them; the LITE sounds are levelled in presets.json). It goes into Track.trim when a sound
 * is picked, so a channel starts at a good level with its fader at the default place, and the sounds
 * themselves, which older songs play too, stay as they are. */
#include "levels.h"
int sound_trim(const Track *tr) {
    if (tr->engine == ENG_SA) return SA_TRIM[tr->preset < SA_PRESETS ? tr->preset : 0];
    if (smp_track_inst(tr)) return smp_track_inst(tr)->trim;
    if (tr->engine > ENG_PLUCK || !tr->wave) return 0;
    const char *n = wave_preset_name(wave_sound(tr));
    for (size_t i = 0; n && i < sizeof WAVE_TRIM / sizeof *WAVE_TRIM; i++) if (!strcmp(WAVE_TRIM[i].name, n)) return WAVE_TRIM[i].trim;
    return 0;                                /* a file of your own */
}
/* Values are 0..127 like every other parameter in the song. */
typedef struct { const char *name; uint8_t m[8], x[8], adsr[4]; } Preset;

/* The sampler of songs from before 1.3.5: nothing makes such a channel any more, these are the names of its presets. */
#define NSAMPLER_PRESETS 8
static const char *const SAMPLER_OLD[NSAMPLER_PRESETS] = { "ONE SHOT", "LOOP", "REVERSE", "PITCH UP", "PITCH DOWN", "DARK", "BRIGHT", "START LATE" };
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
    case ENG_SAMPLER: return "The sampler of songs from before 1.3.5. Pick a preset to move this channel to the new one.";
    case ENG_MIDI:  return "Sends this track's notes to MIDI OUT. Set the channel and transpose below.";
    }
    return "";
}
int plugin_stick(int e, int a) {
    if (e == ENG_SA) return a ? P_M6 : P_M5;
    if (e == ENG_SAMPLER) return a ? SMP_RES : SMP_CUTOFF;
    if (e == ENG_MIDI) return a ? P_M1 : P_M2;
    return a ? P_M6 : P_M5;    /* left stick: cutoff / resonance */
}
int preset_count(int e) {
    if (e == ENG_SA) return SA_PRESETS;
    if (e >= 0 && e <= ENG_PLUCK) return NLITE;
    if (e == ENG_SAMPLER) return NSAMPLER_PRESETS;
    if (e == ENG_MIDI) return 16;
    return 1;
}
const char *preset_name(int e, int i) {
    static const char *CH[16] = { "CHANNEL 1", "CHANNEL 2", "CHANNEL 3", "CHANNEL 4", "CHANNEL 5", "CHANNEL 6", "CHANNEL 7", "CHANNEL 8",
        "CHANNEL 9", "CHANNEL 10", "CHANNEL 11", "CHANNEL 12", "CHANNEL 13", "CHANNEL 14", "CHANNEL 15", "CHANNEL 16" };
    if (e == ENG_SA) return sa_presets[(unsigned)i < SA_PRESETS ? i : 0].name;
    if (e >= 0 && e <= ENG_PLUCK) return (i >= 0 && i < NLITE) ? LITE_PRE[e][i].name : "INIT";
    if (e == ENG_SAMPLER) return (i >= 0 && i < NSAMPLER_PRESETS) ? SAMPLER_OLD[i] : "ONE SHOT";
    if (e == ENG_MIDI) return CH[(unsigned)i < 16 ? i : 0];
    return "INIT";
}
void preset_apply(Track *t, int e, int i) {
    if (!t) return;
    if (e == ENG_SAMPLER) { smp_apply(t, -1); return; }
    t->trim = 0; t->voice = 1; t->bank = 0;
    if (e == ENG_SA) {
        t->preset = (unsigned)i < SA_PRESETS ? i : 0;
        t->trim = SA_TRIM[t->preset]; t->bank = sa_kit(t->preset);
        const SaPreset *p = &sa_presets[t->preset];
        memcpy(t->p + P_M1, p->macro, sizeof p->macro);
        memcpy(t->p + P_ATK, p->adsr, sizeof p->adsr);
        /* Pitched SAMPLE4ALL voices: the source is unchanged. Like LITE these values live in tp. */
        switch (t->preset) {
        case 3: t->p[P_M5] = 111; t->p[P_ATK] = 5; t->p[P_DEC] = 81; t->p[P_REL] = 68; break; /* felt, let the hammer through */
        case 4: t->p[P_M5] = 113; t->p[P_DEC] = 80; t->p[P_SUS] = 31; t->p[P_REL] = 70; break; /* shorter glass ring */
        case 5: t->p[P_M5] = 91; t->p[P_ATK] = 1; t->p[P_DEC] = 56; t->p[P_REL] = 41; break; /* round, audible on a speaker */
        case 6: t->p[P_M5] = 85; t->p[P_ATK] = 62; t->p[P_DEC] = 88; t->p[P_REL] = 84; break; /* tape bloom */
        }
        return;
    }
    if (e >= 0 && e <= ENG_PLUCK) {          /* everything but the mixer strip */
        const uint8_t *p = LITE_PRE[e][i >= 0 && i < NLITE ? i : 0].p;
        for (int k = 0; k < NPARAMS; k++) if (!param_mixer(k)) t->p[k] = p[k];
        return;
    }
    const Preset *p = &MIDI_PRE;
    static const uint8_t X[8] = { P_LEVEL1, P_LEVEL2, P_DETUNE, P_DRIVE, P_LFO_RATE, P_LFO_AMT, P_LFO_DEST, P_NOISE };
    for (int k = 0; k < 8; k++) { t->p[P_M1 + k] = p->m[k]; t->p[X[k]] = p->x[k]; }
    for (int k = 0; k < 4; k++) t->p[P_ATK + k] = p->adsr[k];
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
    if (i < 0 || i >= wave_preset_count() || !wave_attach(t, i, 1, k)) return 0;
    int e = wave_preset_cat(i);
    tr->engine = (uint8_t)e; tr->preset = 0;
    memset(&tr->wed, 0, sizeof tr->wed);
    tr->bank = 1; tr->wave = 1; tr->wsound = (uint16_t)(i + 1); memset(tr->wmiss, 0, sizeof tr->wmiss);
    for (int m = 0; m < WAVE_KNOBS; m++) tr->p[P_M1 + m] = k[m];
    tr->trim = (int8_t)sound_trim(tr); tr->voice = 1;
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
/* every plugin but MIDI ends with FAVORITES and RECENT (library.c); plg_cats_own counts those before them */
int plg_cats(int plg) { return plg_cats_own(plg) + 2 * (plg != PLG_MIDI); }
int plg_cats_own(int plg) {
    return plg == PLG_WAVE ? (int)(sizeof WCAT / sizeof *WCAT) : plg == PLG_LITE ? ENG_PLUCK + 2 : plg == PLG_SA ? SA_CATS + 2 : plg == PLG_SAMPLER ? sounds_cats() + 2 : 1;
}
const char *plg_cat_name(int plg, int c) {
    if (c < 0 || c >= plg_cats(plg)) return "";
    if (c >= plg_cats_own(plg)) return c > plg_cats_own(plg) ? "RECENT" : "FAVORITES";
    if (plg == PLG_WAVE) return WCAT[c].name;
    if (plg == PLG_MIDI) return "CHANNELS";
    if (!c) return "ALL";
    if (plg == PLG_SAMPLER) return c <= sounds_cats() ? sounds_cat(c - 1) : "YOUR FILES";
    return plg == PLG_LITE ? CAT_NAME[c - 1] : c > SA_CATS ? "MY KITS" : sa_cat_names[c - 1];
}
int plg_cat_engine(int plg, int c) {
    if (plg == PLG_WAVE) return c >= 0 && c < plg_cats_own(plg) ? WCAT[c].engine : ENG_SYNTH;
    if (plg == PLG_LITE) return c > 0 && c < plg_cats_own(plg) ? c - 1 : ENG_SYNTH;
    return plg == PLG_SA ? ENG_SA : plg == PLG_SAMPLER ? ENG_SAMPLER : ENG_MIDI;
}
/* walks one category: its nth sound (want < 0), or the row of sound `want`; *n gets the count */
static int plg_walk(int plg, int cat, int nth, int want, int *n) {
    int seen = 0, hit = -1;
    if (cat >= plg_cats_own(plg)) {
        const int *v, k = library_list(plg, cat > plg_cats_own(plg), &v); if (n) *n = k;
        if (want < 0) return nth >= 0 && nth < k ? v[nth] : -1;
        for (int i = 0; i < k; i++) if (v[i] == want) return i;
        return -1;
    }
    if (plg == PLG_SAMPLER) {                                /* the library, then the files loaded in this song */
        for (int i = 0; i < sounds_count() + MAX_SAMPLES; i++) {
            const int s = i - sounds_count(), id = s < 0 ? i : SMP_FILES + s;
            if (s < 0 ? cat && sounds_get(i)->cat != cat - 1 : (cat && cat != sounds_cats() + 1) || !g_samples[s].data) continue;
            if (want >= 0 ? id == want : seen == nth) hit = want >= 0 ? seen : id;
            seen++;
        }
        if (n) *n = seen;
        return hit;
    }
    int e0 = plg == PLG_LITE ? (cat > 0 ? cat - 1 : 0) : plg_cat_engine(plg, cat), e1 = plg == PLG_LITE && !cat ? ENG_PLUCK : e0;
    if (plg == PLG_WAVE) e0 = e1 = 0;
    for (int e = e0; e <= e1; e++) {
        int count = plg == PLG_WAVE ? wave_preset_count() : plg == PLG_SA ? SA_PRESETS + library_kits() : preset_count(e);      /* kits of your own come after the bundled ones */
        for (int i = 0; i < count; i++) {
            if (plg == PLG_WAVE && WCAT[cat].style && strcmp(WCAT[cat].style, wave_preset_style(i))) continue;
            if (plg == PLG_SA && cat && cat - 1 != (i < SA_PRESETS ? sa_cat(i) : SA_CATS)) continue;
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
const char *plg_name(int plg, int id) { return id < 0 ? "" : plg == PLG_SAMPLER ? id >= SMP_FILES ? g_samples[(id - SMP_FILES) % MAX_SAMPLES].name : id < sounds_count() ? sounds_get(id)->name : "" : plg == PLG_WAVE ? wave_preset_name(id) : plg == PLG_SA && id % 256 >= SA_PRESETS ? library_kit(id % 256 - SA_PRESETS) : preset_name(id / 256, id % 256); }
int midi_channel(const Track *tr) { return tr->p[P_M1] * 15 / 127; }
int plg_track_id(const Track *tr) {
    if (plg_of(tr) == PLG_WAVE) return tr->wmiss[0] ? -1 : wave_sound(tr);
    if (tr->engine == ENG_SAMPLER) return !smp_track(tr) || tr->wmiss[0] ? -1 : tr->wsound ? tr->wsound - 1 : tr->sa_slot[0][0] ? SMP_FILES + tr->sa_slot[0][0] - 1 : -1;
    if (tr->engine == ENG_SA && tr->kitname[0]) { const int k = library_kit_find(tr->kitname); if (k >= 0) return ENG_SA * 256 + SA_PRESETS + k; }
    return tr->engine * 256 + (tr->engine == ENG_MIDI ? midi_channel(tr) : tr->preset);
}
int plg_track_cat(const Track *tr) {
    int plg = plg_of(tr), id = plg_track_id(tr);
    for (int c = 1; c < plg_cats(plg); c++) if (plg_row(plg, c, id) >= 0) return c;
    return 0;
}
const char *plg_track_name(const Track *tr) {
    if (tr->engine == ENG_SA && tr->kitname[0]) return tr->kitname;
    if (tr->engine == ENG_SAMPLER && !smp_track(tr)) return preset_name(ENG_SAMPLER, tr->preset);       /* the sampler of older songs */
    if (smp_track(tr) && !tr->wmiss[0] && !tr->wsound && (!smp_track_file(tr) || !smp_track_file(tr)->path[0])) return "NO SAMPLE";
    return (plg_of(tr) == PLG_WAVE || smp_track(tr)) && tr->wmiss[0] ? tr->wmiss : plg_name(plg_of(tr), plg_track_id(tr));
}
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
        case 0: { int want = (int)(v * (OLD_SAMPLES - 1) / 127.f), at = -1, seen = 0;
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
    if (ui_lite()) {
        if (k == 0 || k == 2) { snprintf(b, n, "%s", lite_table_name(lite_table(v / 127.f))); return b; }
        if (k == 7) { snprintf(b, n, "x%d", lite_unison(v / 127.f)); return b; }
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

/* ---- the SYNTH page ----
 * Seven panels: oscillators, filter, amp envelope, filter envelope, LFO 1, LFO 2, voice. A panel shows
 * six settings (the lower ones four), the sticks turn four of them, A moves on. The page and the
 * buttons both ask here. */
static const int8_t PANEL_OLD[7][2][6] = {
    { { P_M1, P_M2, P_M3, P_M4, P_DETUNE, P_LEVEL2 } }, { { P_M5, P_M6, P_FDEC, P_VELF, P_DRIVE, P_FKEY } },
    { { P_ATK, P_DEC, P_SUS, P_REL, P_VOL, P_ADEPTH } }, { { P_FATK, P_FDCY, P_FSUS, P_FREL, P_M7, P_FCURVE } },
    { { P_LFO_RATE, P_LFO_AMT, P_LFO_DEST, P_LFO_SHAPE, -1, -1 } }, { { P_LFO2_RATE, P_LFO2_AMT, P_LFO2_DEST, P_LFO2_SHAPE, -1, -1 } }, { { -1, -1, -1, -1, -1, -1 } } };
static const int8_t PANEL_LITE[7][2][6] = {
    { { P_M1, P_M2, P_M3, P_M4, P_DETUNE, P_LEVEL2 }, { P_LEVEL1, P_PITCH2, P_M8, P_WIDTH, P_SUB, P_NOISE } },
    { { P_M5, P_M6, P_FTYPE, P_VELF, P_DRIVE, P_FKEY } },
    { { P_ATK, P_DEC, P_SUS, P_REL, P_VOL, P_ADEPTH } },
    { { P_FATK, P_FDCY, P_FSUS, P_FREL, P_M7, P_FCURVE }, { P_M7, P_PENV, P_POSENV, P_FM, -1, -1 } },
    { { P_LFO_RATE, P_LFO_AMT, P_LFO_DEST, P_LFO_SHAPE, -1, -1 } }, { { P_LFO2_RATE, P_LFO2_AMT, P_LFO2_DEST, P_LFO2_SHAPE, -1, -1 } },
    { { P_FM, P_CHORUS, P_GLIDE, P_LSYNC, -1, -1 } } };
/* SAMPLE4ALL: pads (or keys), sample, envelope, tone and level; the three cells below are buttons.
 * On the pads the sticks turn the four settings one reaches for first. */
static const int8_t PANEL_SA[7][2][6] = {
    { { P_M1 + SA_TUNE, P_M1 + SA_LENGTH, P_M1 + SA_TONE, P_M1 + SA_GAIN, -1, -1 } }, { { P_M1 + SA_TUNE, P_M1 + SA_START, P_M1 + SA_LENGTH, P_M1 + SA_REVERSE, P_M1 + SA_MODE, -1 } },
    { { P_ATK, P_DEC, P_SUS, P_REL, -1, -1 } }, { { P_M1 + SA_TONE, P_M1 + SA_GAIN, P_M1 + SA_VELOCITY, P_PAN, -1, -1 } },
    { { -1, -1, -1, -1, -1, -1 } }, { { -1, -1, -1, -1, -1, -1 } }, { { -1, -1, -1, -1, -1, -1 } } };
/* SAMPLER: keys, sample, envelope (loudness, then filter), filter, LFO; 5 to 7 are buttons. SLICES: pads and the one slice. */
static const int8_t PANEL_SMP[8][2][6] = {
    { { SMP_TUNE, SMP_FINE, SMP_REVERSE, P_PAN, -1, -1 } }, { { SMP_START, SMP_END, SMP_LOOP, SMP_LOOPA, SMP_LOOPB, SMP_XFADE } },
    { { P_ATK, P_DEC, P_SUS, P_REL, -1, -1 }, { P_FATK, P_FDCY, P_FSUS, P_FREL, -1, -1 } }, { { SMP_CUTOFF, SMP_RES, SMP_FENV, P_DRIVE, P_FTYPE, P_VELF } },
    { { P_LFO_RATE, P_LFO_AMT, P_LFO_DEST, SMP_FADE, P_GLIDE, -1 } }, { { -1, -1, -1, -1, -1, -1 } }, { { -1, -1, -1, -1, -1, -1 } }, { { -1, -1, -1, -1, -1, -1 } } };
static const int8_t PANEL_SLICE[2][2][6] = {
    { { SMP_CUT, SMP_TUNE, SMP_FINE, -1, -1, -1 } }, { { SMP_PP + SA_START, SMP_PP + SA_LENGTH, SMP_PP + SA_TUNE, SMP_PP + SA_GAIN, SMP_PP + SAP_PAN, SMP_PP + SA_REVERSE } } };      /* the whole file; the one slice */
/* WAVE performance and channel controls. Editor modules follow the three buttons. */
static const int8_t PANEL_WAVE[7][2][6] = {
    { { P_M1, P_M2, P_M3, P_M4, -1, -1 } }, { { P_M5, P_M6, P_M7, P_M8, -1, -1 } },
    { { P_VOL, P_PAN, P_SENDA, P_SENDB, -1, -1 } }, { { P_EQLO, P_EQMID, P_EQHI, P_COMP, -1, -1 } },
    { { -1, -1, -1, -1, -1, -1 } }, { { -1, -1, -1, -1, -1, -1 } }, { { -1, -1, -1, -1, -1, -1 } } };
/* Which track parameters reach the sound? Dedicated module edits are not matrix destinations. */
int param_reaches(int t, int k) { return !is_wave_track(t) || k <= P_M8 || param_mixer(k); }
int synth_surface(const Track *tr) { return tr->engine <= ENG_PLUCK || tr->engine == ENG_SA || smp_track(tr); }
static int ui_smp(void) { int t = g_ui.track; return t >= 0 && t < g_song.track_count && smp_track(&g_song.tr[t]); }
static int ui_sa(void) { int t = g_ui.track; return t >= 0 && t < g_song.track_count && g_song.tr[t].engine == ENG_SA; }
static int panel_n(const int8_t *p) { int n = 0; while (n < 6 && p[n] >= 0 && (n < 4 || p[n])) n++; return n; }
int smp_slice_get(const Track *tr, int slice, int q) {
    const int v = tr->sa_pp[slice & (SLICE_MOST - 1)][q]; if (v) return v - 1;
    return q == SA_LENGTH ? 127 : q == SA_TUNE || q == SAP_PAN ? 64 : q == SA_GAIN ? 85 : q == SA_REVERSE ? tr->p[SMP_REVERSE] : 0;
}
int smp_choices(int k) {
    switch (k) {
    case SMP_LOOP: return SMP_LOOPS; case SMP_REVERSE: case SMP_PP + SA_REVERSE: return 2; case P_FTYPE: return SMP_FILTERS; case P_LFO_DEST: return SMP_DESTS;
    case SMP_MODE: return SMP_MODES; case SMP_VOICES: return SMP_POLYS; case SMP_CUT: return SMP_CUTS;
    }
    return 0;
}
int track_pad_note(const Track *tr) {
    if (track_pads(tr)) return pad_note(tr, g_ui.sa_pad);
    const SmpInst *in = smp_track_inst(tr); const int n = (in ? in->home : 60) + g_ui.smp_key; return n < 21 ? 21 : n > 108 ? 108 : n;
}
const char *smp_label(int k) {
    switch (k) {
    case SMP_START: return "START"; case SMP_END: return "END"; case SMP_LOOP: return "LOOP"; case SMP_LOOPA: return "LOOP START"; case SMP_LOOPB: return "LOOP END"; case SMP_XFADE: return "CROSSFADE";
    case SMP_TUNE: return "TUNE"; case SMP_FINE: return "FINE"; case SMP_CUTOFF: return "CUTOFF"; case SMP_RES: return "RESO"; case SMP_FENV: return "ENV"; case SMP_REVERSE: return "REVERSE";
    case SMP_MODE: return "PLAY AS"; case SMP_VOICES: return "VOICES"; case SMP_CUT: return "CUT"; case SMP_FADE: return "FADE IN"; case P_VELF: return "VELO"; case P_LFO_DEST: return "TO"; case P_LFO_AMT: return "AMOUNT";
    case P_FATK: return "ATTACK"; case P_FDCY: return "DECAY"; case P_FSUS: return "SUSTAIN"; case P_FREL: return "RELEASE";
    }
    return NULL;
}
static const char *secs_text(float s, char *b, int n) { snprintf(b, (size_t)n, s < 1 ? "%.0f ms" : "%.2f s", s < 1 ? s * 1000 : s); return b; }
static const char *smp_text(const Track *tr, int k, int v, char *b, int n) {
    const float x = v / 127.f; const SmpInst *in = smp_track_inst(tr); const Sample *f = smp_track_file(tr); double len = 0;
    if (in && in->nz) { const int z = smp_zone(in, track_pad_note(tr), 100, 0); len = in->z[z < 0 ? 0 : z].frames / (double)(in->rate ? in->rate : 44100); } else if (f && f->data) len = f->frames / (double)g_rate_f;
    if (k >= SMP_PP) switch (k - SMP_PP) {
        case SA_TUNE: snprintf(b, n, "%+.1f st", (v - 64) * .5f); return b; case SA_REVERSE: return v > 63 ? "ON" : "OFF";
        case SA_GAIN: snprintf(b, n, "%d%%", (v * 150 + 63) / 127); return b; case SAP_PAN: if (v == 64) return "CENTRE"; snprintf(b, n, "%s %d", v < 64 ? "L" : "R", abs(v - 64) * 100 / 63); return b;
        default: snprintf(b, n, "%d%%", v * 100 / 127); return b;
    }
    const int own = in && !tr->p[SMP_LOOPA] && tr->p[SMP_LOOPB] == 127 && in->nz && in->z[0].loopb;
    switch (k) {
    case SMP_START: case SMP_END: return secs_text((float)(len * x), b, n);
    case SMP_LOOP: return smp_loop_name[smp_pick(x, SMP_LOOPS)];
    case SMP_LOOPA: case SMP_LOOPB: if (smp_pick(tr->p[SMP_LOOP] / 127.f, SMP_LOOPS) == SMP_OFF) return "--"; if (own) return "RECORDED"; { const float a = tr->p[SMP_START] / 127.f, e = tr->p[SMP_END] / 127.f; return secs_text((float)(len * (a + (e - a) * x)), b, n); }
    case SMP_XFADE: if (smp_pick(tr->p[SMP_LOOP] / 127.f, SMP_LOOPS) != SMP_FORWARD) return "--"; if (own) return "RECORDED"; return secs_text(x * x * .5f, b, n);
    case SMP_TUNE: snprintf(b, n, "%+.1f st", (v - 64) * .5f); return b; case SMP_FINE: snprintf(b, n, "%+d ct", (v - 64) * 100 / 63); return b;
    case SMP_CUTOFF: { const float hz = smp_hz(x); snprintf(b, n, hz >= 1000 ? "%.1f kHz" : "%.0f Hz", hz >= 1000 ? hz / 1000 : hz); return b; }
    case SMP_FENV: snprintf(b, n, "%+.1f oct", (v - 64) / 8.f); return b; case SMP_REVERSE: return v > 63 ? "ON" : "OFF";
    case P_FTYPE: { static const char *S[SMP_FILTERS] = { "LP 12", "LP 24", "HP", "BP" }; return S[smp_pick(x, SMP_FILTERS)]; }
    case P_LFO_DEST: return smp_dest_name[smp_pick(x, SMP_DESTS)]; case P_LFO_RATE: snprintf(b, n, "%.1f Hz", smp_lfo_hz(x)); return b;
    case SMP_MODE: return smp_mode_name[smp_pick(x, SMP_MODES)]; case SMP_VOICES: return smp_poly_name[smp_pick(x, SMP_POLYS)]; case SMP_CUT: if (tr->nslice) { snprintf(b, n, "OWN %d", tr->nslice); return b; } return smp_cut_name[smp_pick(x, SMP_CUTS)];
    case P_ATK: case P_DEC: case P_REL: case P_FATK: case P_FDCY: case P_FREL: case SMP_FADE: return v || k == P_DEC || k == P_FDCY || k == P_REL || k == P_FREL ? secs_text(smp_time(x), b, n) : "0 ms";
    case P_GLIDE: return v ? secs_text(smp_time(x * .8f), b, n) : "OFF";
    }
    return NULL;
}
/* step = how often A was pressed: the page it shows and the first of the four knobs under the sticks */
int synth_panel(int panel, int step, int out[6], int *first) {
    if (panel >= WAVE_FIRST && panel < WAVE_PANELS && ui_wave()) {
        for (int j = 0; j < 6; j++) {
            int s = (panel - WAVE_FIRST) * 6 + j;
            out[j] = wave_label(g_ui.track, s) ? WAVE_PARAM + s : -1;
        }
        if (first) *first = step % 3;
        return 3;
    }
    const int smp = ui_smp(), slices = smp && smp_slices(&g_song.tr[g_ui.track]);
    const int8_t (*p)[6] = smp ? slices && panel >= 0 && panel < 2 ? PANEL_SLICE[panel] : PANEL_SMP[panel < 0 || panel > 7 ? 0 : panel] : (ui_sa() ? PANEL_SA : ui_wave() ? PANEL_WAVE : ui_lite() ? PANEL_LITE : PANEL_OLD)[panel < 0 || panel > 6 ? 0 : panel];
    const int n0 = panel_n(p[0]), two = smp ? panel == 2 : ui_lite() && (panel == 0 || panel == 3), n1 = two ? panel_n(p[1]) : 0, w0 = n0 > 4 ? n0 - 3 : 1, w1 = n1 > 4 ? 2 : n1 ? 1 : 0;
    step = ((step % (w0 + w1)) + w0 + w1) % (w0 + w1);
    const int page = step >= w0;
    for (int i = 0; i < 6; i++) out[i] = i < (page ? n1 : n0) ? p[page][i] : -1;
    if (first) *first = page ? (step - w0) * (n1 - 4) : step;
    return w0 + w1;
}
const char *synth_param_label(int k) {
    static const char *N[NPARAMS] = { [P_M1] = "W1", [P_M2] = "POS1", [P_M3] = "W2", [P_M4] = "POS2", [P_M5] = "CUTOFF", [P_M6] = "RES", [P_M7] = "AMOUNT", [P_M8] = "UNISON",
        [P_LEVEL1] = "LVL1", [P_LEVEL2] = "LVL2", [P_DETUNE] = "DETUNE", [P_DRIVE] = "DRIVE", [P_LFO_RATE] = "RATE", [P_LFO_AMT] = "AMT", [P_LFO_DEST] = "DEST", [P_NOISE] = "NOISE",
        [P_ATK] = "ATTACK", [P_DEC] = "DECAY", [P_SUS] = "SUSTAIN", [P_REL] = "RELEASE", [P_VOL] = "LEVEL", [P_PITCH2] = "PITCH2", [P_FDEC] = "F.DEC", [P_VELF] = "VELF", [P_SUB] = "SUB", [P_WIDTH] = "WIDTH",
        [P_FATK] = "F.ATT", [P_FDCY] = "F.DEC", [P_FSUS] = "F.SUS", [P_FREL] = "F.REL", [P_LFO2_RATE] = "RATE", [P_LFO2_AMT] = "AMT", [P_LFO2_DEST] = "DEST", [P_LFO2_SHAPE] = "SHAPE", [P_LFO_SHAPE] = "SHAPE",
        [P_FKEY] = "KEY", [P_ADEPTH] = "DEPTH", [P_FCURVE] = "CURVE", [P_FM] = "FM", [P_FTYPE] = "TYPE", [P_CHORUS] = "CHORUS", [P_GLIDE] = "GLIDE", [P_LSYNC] = "SYNC", [P_PENV] = "PITCH", [P_POSENV] = "POS",
        [P_SENDA] = "SEND A", [P_SENDB] = "SEND B", [P_EQLO] = "LOW", [P_EQMID] = "MID", [P_EQHI] = "HIGH", [P_COMP] = "COMP", [P_DUCK] = "DUCK" };
    static const char *SL[SA_PP] = { [SA_TUNE] = "TUNE", [SA_START] = "START", [SA_LENGTH] = "LENGTH", [SA_REVERSE] = "REVERSE", [SA_GAIN] = "GAIN", [SAP_PAN] = "PAN" };
    if (k >= SMP_PP) return k < SMP_PP + SA_PP && SL[k - SMP_PP] ? SL[k - SMP_PP] : "";
    if (ui_smp()) { const char *n = smp_label(k); if (n) return n; }
    if (k <= P_M8 && k >= P_M1 && ui_wave()) return wave_knob_name(g_ui.track, k);
    if (k == P_PAN) return "PAN";
    if (ui_sa() && k >= P_M1 && k <= P_M8) return sa_macros[k - P_M1];
    return (unsigned)k < NPARAMS && N[k] ? N[k] : "";
}
/* a setting in its own unit, short enough for a knob */
const char *synth_param_text(const Track *tr, int k, char *b, int n) {
    if (k >= SMP_PP || smp_track(tr)) { const char *q = smp_text(tr, k, k >= SMP_PP ? smp_slice_get(tr, g_ui.sa_pad, k - SMP_PP) : tr->p[k], b, n); if (q) return q; if (k >= SMP_PP) return ""; }
    const int v = tr->p[k], lite = ui_lite(); const float x = v / 127.f;
    static const char *DEST[3] = { "FILT", "PITCH", "WT" }, *SHAPE[4] = { "SIN", "TRI", "SQR", "SAW" }, *DEST6[6] = { "FILT", "PITCH", "WT", "LEVEL", "PAN", "FM" }, *SHAPE5[5] = { "SIN", "TRI", "SQR", "SAW", "RND" };
    if (k == P_PAN) { if (v == 64) return "CENTRE"; snprintf(b, n, "%s %d", v < 64 ? "L" : "R", abs(v - 64) * 100 / 63); return b; }
    if (tr->engine == ENG_SA && k <= P_M8) return plugin_knob_text(ENG_SA, k - P_M1, v, b, n);
    if (k <= P_M8 && tr->engine <= ENG_PLUCK && ui_wave()) { wave_knob_text(g_ui.track, k, v, b, n); return b; }
    if (k == P_EQLO || k == P_EQHI || k == P_EQMID) { if (v == 64) return "0dB"; snprintf(b, n, "%+.1fdB", 24.08f * (x - .5f)); return b; }
    switch (k) {
    case P_M5: { float hz = knob_hz(x); snprintf(b, n, hz >= 1000 ? "%.1fk" : "%.0fHz", hz >= 1000 ? hz / 1000 : hz); return b; }
    case P_ATK: case P_DEC: case P_REL: case P_FATK: case P_FDCY: case P_FREL: snprintf(b, n, "%.0fms", knob_time(x) * 1000); return b;
    case P_LFO_DEST: case P_LFO2_DEST: return lite ? DEST6[lite_dest(x)] : DEST[v * 3 / 128];
    case P_LFO_SHAPE: case P_LFO2_SHAPE: return lite ? SHAPE5[lite_shape(x)] : SHAPE[v * 4 / 128];
    }
    if (lite) switch (k) {
    case P_FTYPE: return lite_filter_name[lite_filter(x)];
    case P_M8: snprintf(b, n, "x%d", lite_unison(x)); return b;
    case P_DETUNE: snprintf(b, n, "%.0fct", lite_detune_cents(x)); return b;
    case P_PITCH2: snprintf(b, n, v == 64 || !v ? "0st" : "%+dst", v - 64); return b;
    case P_PENV: snprintf(b, n, "+%.1fst", x * x * 48); return b;
    case P_GLIDE: snprintf(b, n, v ? "%.0fms" : "OFF", 10 * exp2f(5.6f * x)); return b;
    case P_LSYNC: return v > 63 ? "NOTES" : "Hz";
    case P_LFO_RATE: case P_LFO2_RATE:
        if (tr->p[P_LSYNC] > 63) return lite_step_name[lite_step(x)];
        { float hz = .05f * exp2f(8.643856f * x); snprintf(b, n, hz < 1 ? "%.2fHz" : "%.1fHz", hz); return b; }
    }
    snprintf(b, n, "%d%%", v * 100 / 127);
    return b;
}

int synth_render_lite(int t, float *out, int n);
/* ---- voices ------------------------------------------------------------------------ */
enum { ST_OFF, ST_ATT, ST_DEC, ST_SUS, ST_REL };
typedef struct {
    uint8_t  st, track, note, eng;
    int32_t  delay;            /* samples until the note starts inside the block */
    int32_t  gate;             /* samples until release; < 0 = held */
    uint32_t age, rng;
    float    vel, freq, freq_to, accent;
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
    uint8_t  hit;              /* a hit of a recorded kit (1.3.4): stereo, through sa_render */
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
static uint8_t sa_new[MAX_TRACKS], sa_bank[MAX_TRACKS], sa_turn[MAX_TRACKS][SA_PADS];      /* recorded kits (Track.voice), hits so far of each pad */
static uint8_t sa_patch[MAX_TRACKS], sa_slots[MAX_TRACKS][SA_PADS], sa_pps[MAX_TRACKS][SA_PADS][SA_PP];
void synth_sa_snapshot(int t, const Track *tr) {
    sa_patch[t] = tr->preset; sa_new[t] = tr->voice; sa_bank[t] = tr->bank;
    memcpy(sa_slots[t], tr->sa_slot[tr->preset], SA_PADS);
    memcpy(sa_pps[t], tr->sa_pp, sizeof sa_pps[t]);
}
void synth_sa_forget(const int16_t *pcm, uint32_t frames) {
    #define READS(v) ((v).st != ST_OFF && (v).source.pcm16 && (v).source.pcm16 >= pcm && (v).source.pcm16 < pcm + 2 * (size_t)frames)
    for (int i = 0; pcm && i < MAXV; i++) if (READS(V[i])) V[i].st = ST_OFF;
    for (int i = 0; pcm && i < NGHOST; i++) if (READS(G[i])) G[i].st = ST_OFF;
    #undef READS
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

/* A hit of a recorded kit. Hats end each other, the kick ends its own tail (two long ones on top of each
 * other cancel or add up), and of any other pad at most three ring at once. */
static void hit_start(Voice *v, int note, int vel, const float *m, int instant) {
    if (!sa_start_hit(&v->sa, v->source, g_rate, v->pad, vel, m)) { v->st = ST_OFF; return; }
    v->hit = 1;
    if (v->sa.mode == SA_SHOT) v->gate = -1;
    if (instant) { v->env = 1; v->st = ST_DEC; }             /* ATTACK at 0: the stroke as it was recorded */
    Voice *oldest = NULL; int ringing = 0;
    for (int i = 0; i < MAXV; i++) {
        Voice *w = &V[i];
        if (w == v || w->st == ST_OFF || !w->hit || w->track != v->track || w->sa.fade) continue;
        if (v->sa.choke ? w->sa.choke == v->sa.choke : 0) sa_choke(&w->sa, v->delay > w->delay ? v->delay - w->delay : 0);
        else if (w->pad == v->pad) { ringing++; if (!oldest || w->age < oldest->age) oldest = w; }
    }
    if (ringing > 2) sa_choke(&oldest->sa, v->delay > oldest->delay ? v->delay - oldest->delay : 0);
}

void synth_clip_note(int t, int note, int vel, int delay, int gate, int accent) {
    int e = g_teng[t];
    if (note < 0 || note > 127) return;
    if (vel > 0) duck_note_on(t, note, delay);    /* clip, GEN or live pad, after scheduling */
    if (wave_on(t)) {
        wave_note(t, note, vel, delay, 1);
        if (gate >= 0) wave_note(t, note, 0, delay + gate, 0);
        return;
    }
    if (smp_on(t)) { smp_note_on(t, note, vel, delay, gate, g_tp[t]); return; }
    if (lite_on(t)) { lite_note_expr(t, note, vel, delay, gate, is_mono(e), g_tp[t], accent); return; }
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
                v->note = (uint8_t)note; v->gate = gate; v->vel = vel / 127.f; v->accent = accent;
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
    v->accent = accent;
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
        SaSource own = { 0 };
        if ((unsigned)slot < MAX_SAMPLES && g_samples[slot].data)
            own = (SaSource){g_samples[slot].data, g_samples[slot].frames, 2, g_rate};
        if (kit && sa_new[t]) {
            v->source = own.pcm ? own : kits_hit(sa_patch[t], sa_bank[t], pad, vel, sa_turn[t][pad]++);
            if (v->source.frames) { hit_start(v, note, vel, m, (o[8] ? o[8] - 1 : p[P_ATK]) <= 0); return; }
        }
        v->source = own.pcm ? own : sa_factory(sa_patch[t], pad);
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
        int want = (int)(p[P_M1] * (OLD_SAMPLES - 1)), at = -1, seen = 0;
        for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { if (seen++ == want) { at = i; break; } }
        if (at < 0) for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { at = i; break; }
        v->smp = at;
        if (at < 0) { v->st = ST_OFF; return; }
        int rev = p[P_M8] > 0.5f;
        v->sp = rev ? g_samples[at].frames - 2 : p[P_M2] * g_samples[at].frames;
    }
}

void synth_note_on(int t, int note, int vel, int delay, int gate) {
    synth_clip_note(t, note, vel, delay, gate, 0);
}

void synth_note_off(int t, int note) {
    if (wave_live(t)) { if (note < 0) wave_all_off(t, 0); else wave_note(t, note, 0, 0, 0); }
    lite_note_off(t, note); smp_note_off(t, note);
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
float g_cut_last[MAX_TRACKS][2];     /* audio.c: the last sample of every channel, for the fade when its instrument changes */
void synth_all_off(int hard) {
    if (hard) memset(g_cut_last, 0, sizeof g_cut_last);
    memset(sa_turn, 0, sizeof sa_turn);      /* the takes start over with the song */
    wave_all_off(-1, hard);
    lite_all_off(-1, hard); smp_all_off(-1, hard);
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
    lite_all_off(t, 1); smp_all_off(t, 1);
    for (int i = 0; i < MAXV; i++) if (V[i].track == t) V[i].st = ST_OFF;
    for (int i = 0; i < NGHOST; i++) if (G[i].track == t) G[i].st = ST_OFF;
    midi_live_off(t, -1);
    if (g_teng[t] == ENG_MIDI) { midi_held_off(t, -1, 0, 0); midi_out_cc(1 + (int)(g_tp[t][P_M1] * 15), 123, 0); }
}
/* another instrument on the channel: what the last one still plays ends here. Nobody else may read the new settings */
void synth_track_cut(int t) {
    wave_all_off(t, 1); lite_all_off(t, 1); smp_all_off(t, 1);
    for (int i = 0; i < MAXV; i++) if (V[i].track == t) V[i].st = ST_OFF;
    for (int i = 0; i < NGHOST; i++) if (G[i].track == t) G[i].st = ST_OFF;
    midi_held_off(t, -1, 0, 0); midi_live_off(t, -1);
}
/* test: LITE voices still held (gate < 0, not releasing) */
int synth_held(void) { int n = lite_held() + smp_held(); for (int i = 0; i < MAXV; i++) n += V[i].st != ST_OFF && V[i].st != ST_REL && V[i].gate < 0; return n; }
int synth_active(void) { int n = wave_voices() + lite_voices(-1) + smp_voices(-1); for (int i = 0; i < MAXV; i++) n += V[i].st != ST_OFF; return n; }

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
int synth_table_count(void) { return ui_lite() ? LITE_TABLES : NTAB; }
const char *synth_table_name(int table) { return ui_lite() ? lite_table_name(table) : (table >= 0 && table < NTAB) ? WT_NAME[table] : "OFF"; }

/* One cycle of a table at a morph position, for the SYNTH tab's display. This is
 * the same interpolation the oscillator uses; it reads the bright table, because
 * the screen has no Nyquist limit. */
void synth_wave_shape(int table, float pos, float *out, int n) {
    if (!out || n <= 0) return;
    if (ui_lite()) { lite_wave_shape(table, pos, out, n); return; }
    if (table <= 0 || table >= NTAB) { memset(out, 0, sizeof(float) * n); return; }
    if (pos < 0) pos = 0;
    if (pos > 1) pos = 1;
    for (int i = 0; i < n; i++) out[i] = wt_read(g_wt, table, pos, (float)i / n);
}

/* Analog low-pass magnitude of the state-variable filter, for the display only.
 * cutoff in Hz, res 0..1, hz the point to measure. */
float synth_filter_gain(float cutoff_hz, float res, float hz) {
    if (ui_lite()) return lite_filter_gain(lite_filter(g_song.tr[g_ui.track].p[P_FTYPE] / 127.f), cutoff_hz, res, hz);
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
            if (v->accent) cut += .16f * fe;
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

/* Track t's sound for n (<= 128) frames, added to l / r, in two halves: synth_render_job is the two
 * synthesizers, WAVE4ALL and LITE, and may run on another thread than synth_render_track, which is
 * the samplers and the LITE voice of older songs. */
static void render_voice(Voice *v, const float *p, float *out, int n);
static void render_hit(Voice *v, const float *p, float *l, float *r, int n);
static float *g_side_out;            /* 1.25: where LITE voices with WIDTH put left - right */
int synth_job_on(int t) { return wave_on(t) || lite_active(t); }
/* enough to do that waking another core pays */
int synth_job_heavy(void) { for (int t = 0; t < MAX_TRACKS; t++) if (wave_on(t)) return 1; return lite_voices(-1) >= 5; }
int synth_wave_on(int t) { return wave_on(t); }
int synth_render_wave(int t, float *l, float *r, int n) { return wave_render(t, l, r, n, g_tp[t] + P_M1, g_engine_bpm); }
int synth_render_job(int t, float *l, float *r, int n) {
    int any = wave_on(t) ? wave_render(t, l, r, n, g_tp[t] + P_M1, g_engine_bpm) : 0;
    return lite_render(t, l, r, n, g_tp[t], g_engine_bpm) || any;
}
int synth_render_track(int t, float *l, float *r, int n) {
    static float side[128];
    static float mono[128];
    int any = 0;
    memset(mono, 0, sizeof(float) * n);
    memset(side, 0, sizeof(float) * n);
    g_side_out = side;
    any = smp_render(t, l, r, n, g_tp[t]);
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
        if (v->st == ST_OFF || v->track != t || v->eng != ENG_SA) continue;
        if (v->hit) { render_hit(v, g_tp[t], l, r, n); any = 1; continue; }
        if (v->gl == 1 && v->gr == 1) continue;
        memset(one, 0, sizeof(float) * n);
        render_voice(v, g_tp[t], one, n);
        for (int j = 0; j < n; j++) { l[j] += one[j] * v->gl; r[j] += one[j] * v->gr; }
        any = 1;
    }
    for (int i = 0; i < NGHOST; i++) if (G[i].st != ST_OFF && G[i].track == t && G[i].hit) { render_hit(&G[i], g_tp[t], l, r, n); any = 1; }
    return any;
}
static void render_hit(Voice *v, const float *p, float *l, float *r, int n) {
    int off = 0;
    if (v->delay > 0) {
        if (v->delay >= n) { v->delay -= n; return; }
        off = v->delay; v->delay = 0;
    }
    float m[8], env[128]; sa_macros_for(v, p, m);
    int len = n - off, steady = v->st == ST_SUS && v->gate < 0;
    if (!steady) for (int j = 0; j < len; j++) {
        if (v->gate == 0) v->st = ST_REL;
        if (v->gate > 0) v->gate--;
        env[j] = env_step(v);
        if (!v->st) len = j;
    }
    float g = steady ? v->sus : 1;
    if (sa_render(&v->sa, v->source, m, steady ? NULL : env, v->gl * g, v->gr * g, l + off, r + off, len) < len) v->st = ST_OFF;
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
        if (V[i].st != ST_OFF && V[i].track == t && !(V[i].eng == ENG_SA && (V[i].hit || V[i].gl != 1 || V[i].gr != 1))) { any = 1; render_voice(&V[i], p, out, n); }
    for (int i = 0; i < NGHOST; i++)
        if (G[i].st != ST_OFF && G[i].track == t && !G[i].hit) { any = 1; render_voice(&G[i], p, out, n); }
    return any;
}

/* ---- init + self-test ------------------------------------------------------------- */
/* LITE's tables, computed at every start on all cores. SAMPLE4ALL's sounds come when a channel needs them (kits.c) */
static int bank_thread(void *u) { (void)u; lite_work(); return 0; }
static void bank_render(void) {
    SDL_Thread *th[3] = { 0 };
    int n = audio_cores() - 1;
    sa_plan();
    lite_plan((int)g_rate_f);
#if defined(__aarch64__) && !defined(__APPLE__)
    lite_voices_max(SDL_GetCPUCount() > 4 ? 96 : 32);        /* handhelds and boards; the R36 has four small cores */
#else
    lite_voices_max(SDL_GetCPUCount() > 4 ? 240 : 96);
#endif
    for (int i = 0; i < n && i < 3; i++) th[i] = SDL_CreateThread(bank_thread, "bank", NULL);
    lite_work();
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
    double lite_ms = 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / SDL_GetPerformanceFrequency();
    d4a_log("synth: wavetables %.1f ms; lite %.1f ms", tables_ms, lite_ms);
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
            g_tvoice[0] = tmp.voice;
            memset(V, 0, sizeof V); memset(G, 0, sizeof G); lite_all_off(-1, 1);
            if (e == ENG_SA) { tmp.engine = ENG_SA; kits_track(&tmp); synth_sa_snapshot(0, &tmp); }
            synth_note_on(0, e == ENG_SA && sa_kit(pr) ? 36 : 60, 100, 0, 48000);
            float peak = 0;
            for (int b = 0; b < 16; b++) {
                memset(out, 0, sizeof out);
                synth_render_job(0, out, out + 128, 128); synth_render_track(0, out, out + 128, 128);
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
        for (int pr = 0; pr < NLITE; pr++) {
            Track tmp; memset(&tmp, 0, sizeof tmp);
            preset_apply(&tmp, e, pr);
            for (int k = 0; k < NPARAMS; k++) g_tp[0][k] = tmp.p[k] / 127.f;
            g_teng[0] = e; g_tvoice[0] = tmp.voice;
            memset(V, 0, sizeof V); memset(G, 0, sizeof G); lite_all_off(-1, 1);
            int chord[3] = { 48, 52, 55 }, nn = 3;
            if (e == ENG_BASS) { chord[0] = 36; nn = 1; }
            if (e == ENG_LEAD) { chord[0] = 60; nn = 1; }
            for (int i = 0; i < nn; i++) synth_note_on(0, chord[i], 100, 0, 44100);
            FILE *dump = NULL;
            if (getenv("D4A_PRESETDUMP")) { char fn[512]; snprintf(fn, sizeof fn, "%s/%d-%d.raw", getenv("D4A_PRESETDUMP"), e, pr); dump = fopen(fn, "wb"); }
            double ss = 0, sd = 0, peak = 0, prev = 0, dz = 0; int n = 0, cross = 0;
            for (int b = 0; b < 2 * 44100 / 128; b++) {
                memset(l, 0, sizeof l); memset(r, 0, sizeof r);
                if (synth_job_on(0)) synth_render_job(0, l, r, 128);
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