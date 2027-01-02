/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* song.c -- the song model: clips, undo, save / load, samples, audio-clip
 * rendering (trim, pitch, time-stretch) and WAV export.
 *
 * Everything here runs on the main thread. Changes to g_song are made
 * between song_lock() / song_unlock(); swapping sample or cache buffers the
 * audio thread may be reading is done under audio_lock() (the SDL device
 * lock), which is held only for the pointer swap itself. */
#include "daw.h"
#include "sampler.h"
#include "fx.h"
#include "live.h"
#include "project.h"
#include "wave.h"
#include <math.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "../third_party/dr_wav.h"
#include "../third_party/dr_mp3.h"
#include "../third_party/dr_flac.h"

void synth_all_off(int hard);

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

Song      g_song;
Sample    g_samples[MAX_SAMPLES];
ClipCache g_cache[MAX_CLIPS];
/* --- categorised MATRIX pickers ------------------------------------------------------- */
static const PickItem MOD_LFO_ITEMS[] = { { "LFO", MOD_LFO } };
static const PickItem MOD_STICK_ITEMS[] = { { "STICK L X", MOD_LX }, { "STICK L Y", MOD_LY },
                                            { "STICK R X", MOD_RX }, { "STICK R Y", MOD_RY } };
static const PickItem MOD_WHEEL_ITEMS[] = { { "MOD WHEEL", MOD_WHEEL } };
static const PickItem MOD_BTN_ITEMS[] = { { "BTN A", MOD_BTN_A }, { "BTN B", MOD_BTN_B },
                                          { "BTN X", MOD_BTN_X }, { "BTN Y", MOD_BTN_Y },
                                          { "BTN L1", MOD_BTN_L1 }, { "BTN R1", MOD_BTN_R1 },
                                          { "BTN L2", MOD_BTN_L2 }, { "BTN R2", MOD_BTN_R2 } };
const PickCat g_mod_pick[MOD_PICK_CAT_N] = {
    { "LFO", MOD_LFO_ITEMS, 1 }, { "STICKS", MOD_STICK_ITEMS, 4 },
    { "CONTROLLERS", MOD_WHEEL_ITEMS, 1 }, { "BUTTONS", MOD_BTN_ITEMS, 8 }
};

static const PickItem PAR_WT_ITEMS[] = { { "WAVE 1", P_M1 }, { "POSITION 1", P_M2 },
                                         { "WAVE 2", P_M3 }, { "POSITION 2", P_M4 } };
static const PickItem PAR_FILTER_ITEMS[] = { { "CUTOFF", P_M5 }, { "RESONANCE", P_M6 }, { "FILTER DECAY", P_FDEC }, { "VEL > FILTER", P_VELF }, { "KEY TRACK", P_FKEY }, { "FILTER TYPE", P_FTYPE } };
static const PickItem PAR_ENV_ITEMS[] = { { "ENV AMOUNT", P_M7 }, { "ATTACK", P_ATK }, { "DECAY", P_DEC },
                                          { "SUSTAIN", P_SUS }, { "RELEASE", P_REL }, { "AMP DEPTH", P_ADEPTH } };
static const PickItem PAR_OSC_ITEMS[] = { { "LEVEL 1", P_LEVEL1 }, { "LEVEL 2", P_LEVEL2 },
                                          { "DETUNE", P_DETUNE }, { "DRIVE", P_DRIVE }, { "NOISE", P_NOISE },
                                          { "OSC 2 PITCH", P_PITCH2 }, { "SUB", P_SUB }, { "WIDTH", P_WIDTH }, { "FM", P_FM } };
static const PickItem PAR_LFO_ITEMS[] = { { "LFO RATE", P_LFO_RATE }, { "LFO AMOUNT", P_LFO_AMT }, { "LFO DEST", P_LFO_DEST },
                                          { "LFO SHAPE", P_LFO_SHAPE }, { "LFO SYNC", P_LSYNC } };
static const PickItem PAR_FENV_ITEMS[] = { { "F.ATTACK", P_FATK }, { "F.DECAY", P_FDCY }, { "F.SUSTAIN", P_FSUS }, { "F.RELEASE", P_FREL }, { "F.CURVE", P_FCURVE }, { "ENV > PITCH", P_PENV }, { "ENV > POSITION", P_POSENV } };
static const PickItem PAR_VOICE_ITEMS[] = { { "UNISON", P_M8 }, { "GLIDE", P_GLIDE }, { "CHORUS", P_CHORUS } };
static const PickItem PAR_MIX_ITEMS[] = { { "VOLUME", P_VOL }, { "PAN", P_PAN }, { "SEND A", P_SENDA },
                                          { "SEND B", P_SENDB }, { "EQ LOW", P_EQLO }, { "EQ HIGH", P_EQHI },
                                          { "COMP", P_COMP }, { "EQ MID", P_EQMID }, { "DUCK", P_DUCK } };
static const PickItem PAR_LFO2_ITEMS[] = { { "LFO2 RATE", P_LFO2_RATE }, { "LFO2 AMT", P_LFO2_AMT }, { "LFO2 DEST", P_LFO2_DEST }, { "LFO2 SHAPE", P_LFO2_SHAPE } };
#define ALL(items) items, sizeof items / sizeof *items
const PickCat g_param_pick[PARAM_PICK_CAT_N] = {          /* every setting once: test/docs.py */
    { "WAVETABLE", ALL(PAR_WT_ITEMS) }, { "FILTER", ALL(PAR_FILTER_ITEMS) },
    { "ENVELOPE", ALL(PAR_ENV_ITEMS) }, { "OSCILLATOR", ALL(PAR_OSC_ITEMS) },
    { "LFO", ALL(PAR_LFO_ITEMS) }, { "VOICE", ALL(PAR_VOICE_ITEMS) },
    { "MIXER", ALL(PAR_MIX_ITEMS) },
    { "FILTER ENV", ALL(PAR_FENV_ITEMS) }, { "LFO 2", ALL(PAR_LFO2_ITEMS) }
};
#undef ALL

const char *MARK_NAME[NMARKNAME] = { "INTRO", "VERSE", "PRE", "CHORUS", "BREAK", "DROP", "BRIDGE", "OUTRO", "END" };

const char *PARAM_NAME[NPARAMS] = {
    "WAVE 1", "POSITION 1", "WAVE 2", "POSITION 2", "CUTOFF", "RESONANCE", "ENV AMOUNT", "UNISON",
    "LEVEL 1", "LEVEL 2", "DETUNE", "DRIVE", "LFO RATE", "LFO AMOUNT", "LFO DEST", "NOISE",
    "ATTACK", "DECAY", "SUSTAIN", "RELEASE",
    "VOLUME", "PAN", "SEND A", "SEND B", "EQ LOW", "EQ HIGH", "COMP",
    "OSC 2 PITCH", "FILTER DECAY", "VEL > FILTER", "SUB", "WIDTH", "EQ MID", "DUCK",
    "F.ATTACK", "F.DECAY", "F.SUSTAIN", "F.RELEASE", "LFO2 RATE", "LFO2 AMT", "LFO2 DEST", "LFO2 SHAPE", "LFO SHAPE",
    "KEY TRACK", "AMP DEPTH", "F. CURVE",
    "FM", "FILTER TYPE", "CHORUS", "GLIDE", "LFO SYNC", "ENV > PITCH", "ENV > POSITION" };

const char *track_param(int t, int k) {
    if ((unsigned)k >= NPARAMS) return "?";
    if (k < 8 && g_song.tr[t].engine == ENG_SA) return sa_macros[k];
    if (k < 8 && is_wave_track(t)) return wave_knob_name(t, k);
    return PARAM_NAME[k];
}
const PickCat *matrix_categories(int kind, int *n) {
    static const PickItem macros[] = {
        {"TUNE",P_M1},{"START",P_M2},{"LENGTH",P_M3},{"REVERSE",P_M4},
        {"TONE",P_M5},{"GAIN",P_M6},{"VELOCITY",P_M7},{"MODE",P_M8}
    };
    static const PickCat sa[] = {
        {"SAMPLE4ALL",macros,8}, {"ENVELOPE",PAR_ENV_ITEMS+1,4},
        {"LFO",PAR_LFO_ITEMS,1}, {"MIXER",PAR_MIX_ITEMS,9}
    };
    if (kind == 1) { *n = MOD_PICK_CAT_N; return g_mod_pick; }
    if (g_song.tr[g_ui.track].engine == ENG_SA) { *n = sizeof sa / sizeof *sa; return sa; }
    if (is_wave_track(g_ui.track)) {                       /* the sound's own names, and only what reaches it */
        static PickItem own[8]; static PickCat w[2]; for (int k = 0; k < 8; k++) own[k] = (PickItem){ wave_knob_name(g_ui.track, k), (uint8_t)k };
        w[0] = (PickCat){ "SOUND", own, 8 }; w[1] = (PickCat){ "MIXER", PAR_MIX_ITEMS, 9 };
        *n = 2; return w;
    }
    *n = PARAM_PICK_CAT_N;
    return g_param_pick;
}

static SDL_SpinLock g_lock;

/* waveform overview: the UI draws clips from this, never from the raw audio
 * (scanning seconds of samples every frame would cost the R36 real CPU) */
static uint8_t *make_peaks(const float *st, int frames, int *n) {
    *n = (frames + PEAK_FRAMES - 1) / PEAK_FRAMES;
    uint8_t *p = malloc(*n ? *n : 1);
    if (!p) { *n = 0; return NULL; }
    for (int i = 0; i < *n; i++) {
        float m = 0;
        int a = i * PEAK_FRAMES, b = a + PEAK_FRAMES < frames ? a + PEAK_FRAMES : frames;
        for (int k = 2 * a; k < 2 * b; k += 2) { float v = fabsf(st[k]) + fabsf(st[k + 1]); if (v > m) m = v; }
        m *= 0.5f;
        p[i] = (uint8_t)(m >= 1 ? 255 : sqrtf(m) * 255);   /* sqrt: quiet parts stay visible */
    }
    return p;
}
void song_lock(void) { SDL_AtomicLock(&g_lock); }
void song_unlock(void) { SDL_AtomicUnlock(&g_lock); }
int  song_trylock(void) { return SDL_AtomicTryLock(&g_lock); }

/* ---- tracks + clips --------------------------------------------------------- */
static void set_engine(Track *tr, int e, int preset) {
    tr->engine = (uint8_t)e; tr->preset = (uint8_t)preset;
    memset(&tr->wed, 0, sizeof tr->wed);
    tr->wave = 0; tr->wsound = 0; memset(tr->wmiss, 0, sizeof tr->wmiss); tr->kitname[0] = 0; tr->nslice = 0;
    preset_apply(tr, e, preset);
    tr->stick_p[0] = (uint8_t)plugin_stick(e, 0); tr->stick_p[1] = (uint8_t)plugin_stick(e, 1);
}

void track_set_engine(int t, int e, int preset) { set_engine(&g_song.tr[t], e, preset); }

void song_sort_notes(Clip *c) {           /* insertion sort: clips are small and nearly sorted */
    for (int i = 1; i < c->nnotes; i++) {
        Note n = c->notes[i]; int j = i - 1;
        while (j >= 0 && (c->notes[j].t > n.t || (c->notes[j].t == n.t && c->notes[j].pitch > n.pitch))) { c->notes[j + 1] = c->notes[j]; j--; }
        c->notes[j + 1] = n;
    }
    c->source_len = clip_source_end(c);
}

int clip_alloc(int track, int32_t start, int32_t len, int kind) {
    if (track < 0 || track >= g_song.track_count) return -1;
    for (int i = 0; i < MAX_CLIPS; i++) {
        Clip *c = &g_song.clip[i];
        if (i < g_song.clip_top && c->used) continue;
        memset(c, 0, sizeof *c);
        if (i >= g_song.clip_top) g_song.clip_top = (uint16_t)(i + 1);
        c->used = 1; c->track = (uint8_t)track; c->kind = (uint8_t)kind;
        c->start = start; c->len = len; c->source_len = len; c->sample = -1;
        c->lane_param[0] = g_song.tr[track].stick_p[0]; c->lane_param[1] = g_song.tr[track].stick_p[1];
        memset(c->lane, LANE_EMPTY, sizeof c->lane);
        c->ed.start = 0; c->ed.end = 1; c->ed.stretch = 1;
        return i;
    }
    return -1;
}
int32_t song_end(void) {
    int32_t end = 0;
    for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].start + g_song.clip[i].len > end) end = g_song.clip[i].start + g_song.clip[i].len;
    return end;
}
int clip_at(int track, int32_t tick) {
    for (int i = 0; i < g_song.clip_top; i++) {
        const Clip *c = &g_song.clip[i];
        if (c->used && c->track == track && tick >= c->start && tick < c->start + c->len) return i;
    }
    return -1;
}
int clip_in_bar_range(int track, int32_t t0, int32_t t1) {
    for (int i = 0; i < g_song.clip_top; i++) {
        const Clip *c = &g_song.clip[i];
        if (c->used && c->track == track && c->start < t1 && c->start + c->len > t0) return i;
    }
    return -1;
}

const Insert INS_DEFAULT = {{ 0,127,0,0, 32,64,42, 72,64,42, 107,64,42 }};
const uint8_t INS_PATH[INS_ORDERS][3] = {
    { INS_EQ, INS_SAT, INS_DYN }, { INS_EQ, INS_DYN, INS_SAT }, { INS_SAT, INS_EQ, INS_DYN },
    { INS_SAT, INS_DYN, INS_EQ }, { INS_DYN, INS_EQ, INS_SAT }, { INS_DYN, INS_SAT, INS_EQ }
};
static void init_track(Track *tr, const char *name, int engine, int preset) {
    memset(tr, 0, sizeof *tr);
    tr->insert = INS_DEFAULT;
    snprintf(tr->name, sizeof tr->name, "%s", name);
    set_engine(tr, engine, preset);
    tr->p[P_VOL] = 80;   /* 1.25: -4 dB headroom by default */ tr->p[P_PAN] = 64; tr->p[P_SENDA] = 0; tr->p[P_SENDB] = 18;
    tr->p[P_EQLO] = 64; tr->p[P_EQHI] = 64; tr->p[P_EQMID] = 64;
    if (engine > ENG_PLUCK) { tr->p[P_FKEY] = 64; tr->p[P_ADEPTH] = 127; tr->p[P_FCURVE] = 64; }   /* a LITE preset has its own */
}

int song_add_track(void) {
    song_lock();
    if (g_song.track_count >= MAX_TRACKS) { song_unlock(); return -1; }
    int t = g_song.track_count++;
    init_track(&g_song.tr[t], "TRACK", ENG_SYNTH, 0);
    snprintf(g_song.tr[t].name, sizeof g_song.tr[t].name, "TRACK %d", t + 1);
    song_unlock();
    wave_new_channel(t);
    return t;
}

int song_delete_track(int t) {
    if (t < 0 || t >= g_song.track_count || g_song.track_count <= 1) return -1;
    audio_lock();
    song_lock();
    for (int i = 0; i < g_song.clip_top; i++) {
        Clip *c = &g_song.clip[i];
        if (!c->used) continue;
        if (c->track == t) {
            c->used = 0;
            free(g_cache[i].data); free(g_cache[i].peaks);
            memset(&g_cache[i], 0, sizeof g_cache[i]);
        } else if (c->track > t) c->track--;
    }
    for (int i = t; i < g_song.track_count - 1; i++) g_song.tr[i] = g_song.tr[i + 1];
    g_song.track_count--;
    song_unlock();
    synth_all_off(1);
    audio_unlock();
    return 0;
}

int song_move_track(int t, int dir) {
    if (t < 0 || t >= g_song.track_count) return t;
    int to = t + dir;
    if (to < 0 || to >= g_song.track_count) return t;
    song_lock();
    Track tmp = g_song.tr[t]; g_song.tr[t] = g_song.tr[to]; g_song.tr[to] = tmp;
    for (int i = 0; i < g_song.clip_top; i++) {
        Clip *c = &g_song.clip[i];
        if (!c->used) continue;
        if (c->track == t) c->track = (uint8_t)to;
        else if (c->track == to) c->track = (uint8_t)t;
    }
    song_unlock();
    cmd_send((Cmd){ CMD_PANIC, 0, 0, 0, 0 });
    return to;
}

int song_duplicate_track(int t) {
    if (t < 0 || t >= g_song.track_count) return -1;
    song_lock();
    if (g_song.track_count >= MAX_TRACKS) { song_unlock(); return -1; }
    int nt = g_song.track_count++;
    g_song.tr[nt] = g_song.tr[t];
    snprintf(g_song.tr[nt].name, sizeof g_song.tr[nt].name, "%.10s*", g_song.tr[t].name);
    song_unlock();
    return nt;
}

static void caches_free(void) {
    for (int i = 0; i < MAX_CLIPS; i++) { free(g_cache[i].data); free(g_cache[i].peaks); memset(&g_cache[i], 0, sizeof g_cache[i]); }
}
static void samples_free(void) {
    for (int i = 0; i < MAX_SAMPLES; i++) { free(g_samples[i].data); free(g_samples[i].peaks); memset(&g_samples[i], 0, sizeof g_samples[i]); }
}

const int LAUNCH_TICKS[NLAUNCHQ] = { 0, TPB, BAR_TICKS, 2 * BAR_TICKS, 4 * BAR_TICKS };
const char *const LAUNCH_NAME[NLAUNCHQ] = { "NOW", "NEXT BEAT", "NEXT BAR", "2 BARS", "4 BARS" };
static void song_defaults(Song *s) {
    for (int i = 0; i < s->clip_top; i++) s->clip[i].used = 0;
    memset(s, 0, offsetof(Song, clip));
    snprintf(s->name, sizeof s->name, "SONG");
    s->duck.release = DUCK_RELEASE;
    s->bpm = 124; s->key = 9; s->scale = 0;
    s->loop_start = 0; s->loop_len = 4 * BAR_TICKS;
    s->master_vol = 100; s->dly_time = 40; s->dly_fb = 50; s->rev_size = 80; s->rev_damp = 60; s->comp = 30;
    s->ret_a = 100; s->ret_b = 100;
    s->fx_type[0] = FX_DELAY; s->fx_type[1] = FX_REVERB; s->fx_p3[0] = 64; s->fx_p3[1] = 0;
    live_defaults(s->live_fx, s->live_set); s->launch_q = 2;
    static const struct { const char *n; int e, p; } T[MAX_TRACKS] = {
        { "SUB", ENG_BASS, 0 }, { "BASS", ENG_BASS, 5 }, { "LEAD", ENG_LEAD, 0 }, { "PAD", ENG_PAD, 0 },
        { "PLUCK", ENG_PLUCK, 0 }, { "KEYS", ENG_KEYS, 0 }, { "SYNTH", ENG_SYNTH, 6 }, { "AUDIO", ENG_SAMPLER, 0 },
        { "TRACK 9", ENG_SYNTH, 0 }, { "TRACK 10", ENG_SYNTH, 0 }, { "TRACK 11", ENG_SYNTH, 0 }, { "TRACK 12", ENG_SYNTH, 0 },
        { "TRACK 13", ENG_SYNTH, 0 }, { "TRACK 14", ENG_SYNTH, 0 }, { "TRACK 15", ENG_SYNTH, 0 }, { "TRACK 16", ENG_SYNTH, 0 },
    };
    for (int t = 0; t < MAX_TRACKS; t++) init_track(&s->tr[t], T[t].n, T[t].e, T[t].p);
    s->track_count = 4;                 /* a new song starts with four channels */
}

static void insert_close_for_song(void) {
    if (g_ui.overlay == OV_INSERT) g_ui.overlay = OV_NONE;
    ins_listen = -1; insert_monitor(-1, -1);
}
void song_new(void) {
    insert_close_for_song();
    g_ui.live_arm = g_ui.live_writing = 0;
    arrange_reset_cursor();
    audio_lock();
    song_lock();
    synth_all_off(1);
    caches_free(); samples_free();
    gen_keep(g_song.gen_id);
    static uint32_t id;
    song_defaults(&g_song);
    g_song.gen_id = ++id;
    song_unlock();
    audio_unlock();
    gen_reset();
    g_wave_legacy = 0;
    for (int t = 0; t < MAX_TRACKS; t++) wave_detach(t);
    wave_spare_wait(); wave_spare_drop(1);
    for (int t = 0; t < g_song.track_count; t++) wave_new_channel(t);
    cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });
}

static void add_note(int ci, int step, int len_steps, int pitch, int vel) {
    Clip *c = &g_song.clip[ci];
    if (c->nnotes >= MAX_NOTES) return;
    c->notes[c->nnotes++] = (Note){ (uint16_t)(step * STEP_TICKS), (uint16_t)(len_steps * STEP_TICKS), (uint8_t)pitch, (uint8_t)vel };
}

/* the demo: 16 bars of A-minor house at 124 so the first launch makes sound */
void song_demo(void) {
    song_new();
    song_lock();
    snprintf(g_song.name, sizeof g_song.name, "DEMO");
    g_song.track_count = 8;
    for (int b = 0; b < 16; b += 4) {                        /* sub pulse: every beat + an offbeat */
        int c = clip_alloc(0, b * BAR_TICKS, 4 * BAR_TICKS, CLIP_MIDI);
        for (int s = 0; s < 64; s++) {
            if (s % 4 == 0) add_note(c, s, 2, 36, 120);
            if (s % 8 == 6) add_note(c, s, 1, 43, b >= 8 ? 90 : 70);
            if (b >= 8 && s % 16 == 14) add_note(c, s, 2, 39, 80);
        }
        song_sort_notes(&g_song.clip[c]);
    }
    static const int ACID[16] = { 33, 0, 45, 33, 0, 33, 43, 0, 33, 36, 0, 33, 45, 0, 40, 33 };
    for (int b = 4; b < 16; b += 4) {                        /* acid line, 1 bar repeated, accents + slides */
        int c = clip_alloc(1, b * BAR_TICKS, 4 * BAR_TICKS, CLIP_MIDI);
        for (int r = 0; r < 4; r++)
            for (int s = 0; s < 16; s++) if (ACID[s]) add_note(c, r * 16 + s, (s == 5 || s == 11) ? 2 : 1, ACID[s], (s % 4 == 2) ? 120 : 90);
        song_sort_notes(&g_song.clip[c]);
    }
    static const int CH[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };   /* Am F C G */
    for (int b = 0; b < 16; b += 8) {                        /* pad chords, a bar each */
        int c = clip_alloc(3, b * BAR_TICKS, 4 * BAR_TICKS, CLIP_MIDI);
        for (int k = 0; k < 4; k++) for (int n = 0; n < 3; n++) add_note(c, k * 16, 16, CH[k][n], 80);
        song_sort_notes(&g_song.clip[c]);
    }
    {                                                         /* pluck arpeggio bars 5-8 */
        int c = clip_alloc(4, 4 * BAR_TICKS, 4 * BAR_TICKS, CLIP_MIDI);
        for (int k = 0; k < 4; k++) for (int s = 0; s < 16; s += 2) add_note(c, k * 16 + s, 2, CH[k][(s / 2) % 3] + 12, s % 4 ? 70 : 95);
        song_sort_notes(&g_song.clip[c]);
    }
    {                                                         /* FM lead bars 9-12 */
        static const int L[] = { 69, 72, 76, 74, 72, 69, 67, 69 };
        int c = clip_alloc(2, 8 * BAR_TICKS, 4 * BAR_TICKS, CLIP_MIDI);
        for (int k = 0; k < 8; k++) add_note(c, k * 8, k % 2 ? 6 : 4, L[k], 100);
        song_sort_notes(&g_song.clip[c]);
    }
    {                                                         /* keys stabs + chip arp bars 13-16 */
        int c = clip_alloc(5, 12 * BAR_TICKS, 4 * BAR_TICKS, CLIP_MIDI);
        for (int k = 0; k < 4; k++) for (int s = 2; s < 16; s += 4) for (int n = 0; n < 3; n++) add_note(c, k * 16 + s, 2, CH[k][n], 85);
        song_sort_notes(&g_song.clip[c]);
        c = clip_alloc(6, 12 * BAR_TICKS, 4 * BAR_TICKS, CLIP_MIDI);
        for (int k = 0; k < 4; k++) add_note(c, k * 16, 16, CH[k][0] + 12, 90);
        song_sort_notes(&g_song.clip[c]);
    }
    g_song.loop_start = 8 * BAR_TICKS; g_song.loop_len = 4 * BAR_TICKS;
    song_unlock();
    for (int t = 0; t < g_song.track_count; t++) wave_new_channel(t);
}

int mod_add(Track *tr, int src, int dst, int amount) {
    if (tr->nmod >= MAX_MODS) return -1;
    tr->mod[tr->nmod] = (ModSlot){ (uint8_t)src, (uint8_t)dst, (int8_t)amount };
    return tr->nmod++;
}
void mod_remove(Track *tr, int i) {
    if (i < 0 || i >= tr->nmod) return;
    memmove(&tr->mod[i], &tr->mod[i + 1], sizeof tr->mod[0] * (size_t)(tr->nmod - i - 1));
    memset(&tr->mod[--tr->nmod], 0, sizeof tr->mod[0]);
}

/* ---- undo --------------------------------------------------------------------- */
#define UNDO_N 64                      /* steps each way; one takes as much memory as the song is long */
static Song **g_undo, **g_redo; static size_t *g_undo_cap, *g_redo_cap;
/* the song as it is now into a step; 0 = no memory: the step is left out */
static int snap_take(Song **slot, size_t *cap) {
    int top = g_song.clip_top;
    while (top && !g_song.clip[top - 1].used) top--;
    size_t need = offsetof(Song, clip) + (size_t)top * sizeof(Clip);
    if (*cap < need || *cap > need * 4) {
        Song *n = realloc(*slot, need + 8 * sizeof(Clip));
        if (!n) return 0;
        *slot = n; *cap = need + 8 * sizeof(Clip);
    }
    memcpy(*slot, &g_song, need);
    (*slot)->clip_top = (uint16_t)top;
    return 1;
}
static const char *u_label[UNDO_N], *r_label[UNDO_N];
static int u_top, u_n, r_top, r_n;
static int u_key; static double u_t;
void undo_init(void) {
    g_undo = calloc(UNDO_N, sizeof *g_undo); g_undo_cap = calloc(UNDO_N, sizeof *g_undo_cap);
    g_redo = calloc(UNDO_N, sizeof *g_redo); g_redo_cap = calloc(UNDO_N, sizeof *g_redo_cap);
}
/* 1.25: the channel DUCK listens to */
int duck_source(const Song *s) {
    if (s->duck_src && s->duck_src <= s->track_count) return s->duck_src - 1;
    for (int t = 0; t < s->track_count; t++) if (track_kit(&s->tr[t])) return t;
    return 0;
}
int undo_steps(int redo) { return redo ? r_n : u_n; }
/* 1.25 undo history: what one step changed, found by comparing the song before and after it.
 * Nothing is recorded at edit time, so every undo_push in the app gets a name for free. */
static const char *tname(const Song *s, int t) { return t >= 0 && t < MAX_TRACKS ? s->tr[t].name : "?"; }
static void song_diff(const Song *a, const Song *b, char *o, int n) {
    if (a->track_count != b->track_count) { snprintf(o, n, a->track_count < b->track_count ? "CHANNEL ADDED" : "CHANNEL DELETED"); return; }
    int nc = 0, first = -1, kind = 0;                        /* 1 added 2 deleted 3 moved 4 notes 5 lanes 6 audio */
    static const Clip none;
    for (int i = 0; i < a->clip_top || i < b->clip_top; i++) {
        const Clip *x = i < a->clip_top ? &a->clip[i] : &none, *y = i < b->clip_top ? &b->clip[i] : &none;
        int k = 0;
        if (x->used != y->used) k = y->used ? 1 : 2;
        else if (!x->used) continue;
        else if (x->start != y->start || x->len != y->len || x->track != y->track || x->region_start != y->region_start) k = 3;
        else if (x->muted != y->muted) k = y->muted ? 7 : 8;
        else if (x->nnotes != y->nnotes || memcmp(x->notes, y->notes, sizeof(Note) * x->nnotes)) k = 4;
        else if (memcmp(x->lane, y->lane, sizeof x->lane) || memcmp(x->lane_param, y->lane_param, sizeof x->lane_param)) k = 5;
        else if (memcmp(&x->ed, &y->ed, sizeof x->ed) || x->link != y->link || x->sample != y->sample) k = 6;
        if (!k) continue;
        if (!nc++) { first = i; kind = k; }
    }
    if (nc) {
        static const char *K[] = { "", "CLIP ADDED", "CLIP DELETED", "CLIP MOVED", "NOTES", "LANE", "CLIP EDIT", "MUTE CLIP", "UNMUTE CLIP" };
        const Clip *c = first < b->clip_top && b->clip[first].used ? &b->clip[first] : &a->clip[first];
        if (nc > 1) snprintf(o, n, "%s +%d CLIPS", K[kind], nc - 1);
        else snprintf(o, n, "%s  %s", K[kind], tname(b, c->track));
        return;
    }
    for (int t = 0; t < MAX_TRACKS; t++) {
        const Track *x = &a->tr[t], *y = &b->tr[t];
        if (x->engine != y->engine || x->preset != y->preset || x->wave != y->wave || x->wsound != y->wsound) { snprintf(o, n, "INSTRUMENT  %s", tname(b, t)); return; }
        for (int k = 0; k < NPARAMS; k++) if (x->p[k] != y->p[k]) { snprintf(o, n, "%s  %s", PARAM_NAME[k], tname(b, t)); return; }
        if (memcmp(&x->wed, &y->wed, sizeof x->wed)) { snprintf(o, n, "WAVE4ALL  %s", tname(b, t)); return; }
        if (memcmp(&x->env, &y->env, sizeof x->env)) { snprintf(o, n, "AUTOMATION  %s", tname(b, t)); return; }
        if (x->nmod != y->nmod || memcmp(x->mod, y->mod, sizeof x->mod[0] * x->nmod)) { snprintf(o, n, "MATRIX  %s", tname(b, t)); return; }
        if (memcmp(x->sa_pp, y->sa_pp, sizeof x->sa_pp)) { snprintf(o, n, "PAD  %s", tname(b, t)); return; }
        if (x->mute != y->mute || x->solo != y->solo || x->armed != y->armed) { snprintf(o, n, "MUTE/SOLO  %s", tname(b, t)); return; }
        if (strcmp(x->name, y->name)) { snprintf(o, n, "NAME  %s", tname(b, t)); return; }
        if (memcmp(x, y, sizeof *x)) { snprintf(o, n, "CHANNEL  %s", tname(b, t)); return; }
    }
    if (a->mark_n != b->mark_n || memcmp(a->mark_t, b->mark_t, sizeof a->mark_t) || memcmp(a->mark_name, b->mark_name, sizeof a->mark_name)) { snprintf(o, n, "MARKER"); return; }
    if (a->loop_start != b->loop_start || a->loop_len != b->loop_len || a->loop_on != b->loop_on) { snprintf(o, n, "LOOP"); return; }
    if (a->bpm != b->bpm || a->swing != b->swing) { snprintf(o, n, "TEMPO / SWING"); return; }
    if (memcmp(&a->menv, &b->menv, sizeof a->menv)) { snprintf(o, n, "MASTER AUTOMATION"); return; }
    snprintf(o, n, "SONG SETTINGS");
}
/* k = 0 is the step Y (undo) or X (redo) takes next. 0 when there is no such step. */
int undo_describe(int redo, int k, char *o, int n) {
    o[0] = 0;
    if (!g_undo || k < 0 || k >= (redo ? r_n : u_n)) return 0;
    const char *label = (redo ? r_label : u_label)[((redo ? r_top : u_top) + UNDO_N - 1 - k) % UNDO_N];
    if (label) { snprintf(o, n, "%s", label); return 1; }
    if (!redo) {
        const Song *before = g_undo[(u_top + UNDO_N - 1 - k) % UNDO_N];
        const Song *after = k ? g_undo[(u_top + UNDO_N - k) % UNDO_N] : &g_song;
        song_diff(before, after, o, n);
    } else {
        const Song *after = g_redo[(r_top + UNDO_N - 1 - k) % UNDO_N];
        const Song *before = k ? g_redo[(r_top + UNDO_N - k) % UNDO_N] : &g_song;
        song_diff(before, after, o, n);
    }
    return 1;
}
void undo_push(int key) { undo_named(key, NULL); }
/* one step back to `before` on channel t: for a menu that previews on the live channel */
void undo_push_track(int t, const Track *before) {
    if (!g_undo) return;
    int had = u_top;
    undo_push(0);
    if (u_top != had) g_undo[(u_top + UNDO_N - 1) % UNDO_N]->tr[t] = *before;
}
void undo_named(int key, const char *label) {
    if (!g_undo) return;
    double t = now_seconds();
    if (key && key == u_key && t - u_t < 0.6) { u_t = t; return; }   /* a held button = one step */
    u_key = key; u_t = t;
    if (!snap_take(&g_undo[u_top], &g_undo_cap[u_top])) return;
    u_label[u_top] = label;
    u_top = (u_top + 1) % UNDO_N; if (u_n < UNDO_N) u_n++;
    r_n = 0;
}
/* another state of the song becomes the song; clips it does not have are marked unused */
static void song_put(const Song *n) {           /* with the song locked */
    int had = g_song.clip_top;
    memcpy(&g_song, n, song_size(n));
    for (int i = n->clip_top; i < had; i++) g_song.clip[i].used = 0;
}
static int swap_in(Song **from_stack, int *top, int *n, Song **to_stack, size_t *to_cap, int *ttop, int *tn) {
    if (!*n || !snap_take(&to_stack[*ttop], &to_cap[*ttop])) return 0;
    int src = (*top + UNDO_N - 1) % UNDO_N;
    if (from_stack == g_undo) r_label[*ttop] = u_label[src];
    else u_label[*ttop] = r_label[src];
    *ttop = (*ttop + 1) % UNDO_N; if (*tn < UNDO_N) (*tn)++;
    *top = (*top + UNDO_N - 1) % UNDO_N; (*n)--;
    uint32_t gen = g_song.gen_id;
    song_lock();
    g_ui.live_arm = g_ui.live_writing = 0;
    song_put(from_stack[*top]);
    song_unlock();
    if (g_song.gen_id != gen) { gen_keep(gen); gen_restore(g_song.gen_id); }
    u_key = 0;
    audio_clips_refresh();
    cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });
    return 1;
}
int undo(void) { return g_undo && swap_in(g_undo, &u_top, &u_n, g_redo, g_redo_cap, &r_top, &r_n); }
int redo(void) { return g_redo && swap_in(g_redo, &r_top, &r_n, g_undo, g_undo_cap, &u_top, &u_n); }

/* ---- samples ---------------------------------------------------------------------- */
float *dsp_resample(const float *in, int n, double speed, int *out_n);   /* dsp.cpp */
float *dsp_stretch(const float *in, int n, double time_ratio, double semis, int rate, int *out_n);
/* linear resample of interleaved stereo by `speed` (2 = twice as fast / half as long):
 * only a fallback now, if the sinc resampler (dsp.cpp) can't get memory */
static float *resample_linear(const float *in, int n, double speed, int *out_n);
static float *resample(const float *in, int n, double speed, int *out_n) {
    float *o = dsp_resample(in, n, speed, out_n);
    return o ? o : resample_linear(in, n, speed, out_n);
}
static float *resample_linear(const float *in, int n, double speed, int *out_n) {
    int m = (int)(n / speed);
    if (m < 1) m = 1;
    float *o = malloc(sizeof(float) * 2 * m);
    if (!o) { *out_n = 0; return NULL; }
    for (int i = 0; i < m; i++) {
        double x = i * speed; int k = (int)x; float f = (float)(x - k);
        if (k >= n - 1) { k = n - 2; f = 1; }
        if (k < 0) { k = 0; f = 0; }
        o[2 * i] = in[2 * k] + (in[2 * k + 2] - in[2 * k]) * f;
        o[2 * i + 1] = in[2 * k + 1] + (in[2 * k + 3] - in[2 * k + 1]) * f;
    }
    *out_n = m;
    return o;
}

static const char *base_name(const char *p) {
    const char *s = strrchr(p, '/'); const char *b = strrchr(p, '\\');
    if (b && (!s || b > s)) s = b;
    return s ? s + 1 : p;
}

/* Freezing again and again must not fill the pool: a freeze file nothing plays any more gives its place back. */
static int sample_used(const Song *s, int i) {
    for (int k = 0; k < s->clip_top; k++) {
        const Clip *c = &s->clip[k];
        if (!c->used) continue;
        if (c->sample == i && c->kind == CLIP_AUDIO) return 1;
        for (int d = 0; d < c->ndub; d++) if (c->dub[d].sample == i) return 1;
    }
    for (int t = 0; t < s->track_count; t++) {
        const Track *tr = &s->tr[t];
        if (tr->engine == ENG_SAMPLER && !smp_track(tr)) return 1;      /* the old sampler counts the files in the pool */
        for (int p = 0; p < SA_PRESETS; p++) for (int k = 0; k < SA_PADS; k++) if (tr->sa_slot[p][k] == i + 1) return 1;
    }
    return 0;
}
static uint8_t g_hold[MAX_SAMPLES];
void sample_hold(int i) { if (i < 0) memset(g_hold, 0, sizeof g_hold); else if (i < MAX_SAMPLES) g_hold[i] = 1; }
static int made_here(const char *n) { return !strncmp(n, "freeze-", 7) || !strncmp(n, "gen-", 4) || !strncmp(n, "kit-", 4); }       /* frozen clips, made hits, the pads of a kit looked at in the menu */
const Track *g_sample_keep;
static int kept(int i) { if (g_sample_keep) for (int p = 0; p < SA_PRESETS; p++) for (int k = 0; k < SA_PADS; k++) if (g_sample_keep->sa_slot[p][k] == i + 1) return 1; return 0; }
static int freeze_idle(int i) { return !g_hold[i] && !kept(i) && made_here(base_name(g_samples[i].path)) && !sample_used(&g_song, i); }
static int in_history(int i) {
    for (int k = 0; g_undo && k < u_n; k++) if (sample_used(g_undo[(u_top + UNDO_N - 1 - k) % UNDO_N], i)) return 1;
    for (int k = 0; g_redo && k < r_n; k++) if (sample_used(g_redo[(r_top + UNDO_N - 1 - k) % UNDO_N], i)) return 1;
    return 0;
}
static void sample_drop(int i) {
    audio_lock();
    if (g_samples[i].data && strncmp(base_name(g_samples[i].path), "freeze-", 7)) synth_all_off(1);      /* a pad may still be reading it */
    free(g_samples[i].data); free(g_samples[i].peaks); memset(&g_samples[i], 0, sizeof g_samples[i]);
    audio_unlock();
}
static int pool_slot(const char *path) {
    for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].path[0] && !strcmp(g_samples[i].path, path)) return i;
    for (int i = 0; i < MAX_SAMPLES; i++) if (!g_samples[i].path[0]) return i;
    for (int i = 0; i < MAX_SAMPLES; i++) if (freeze_idle(i) && !in_history(i)) { sample_drop(i); return i; }
    return -1;
}
static int pool_put(int i, const char *path, float *data, int frames, unsigned rate) {
    if (rate != (unsigned)g_rate) {
        int m; float *r = resample(data, frames, (double)rate / g_rate, &m);
        free(data); data = r; frames = m;
        if (!data) return -1;
    }
    int np; uint8_t *pk = make_peaks(data, frames, &np);
    audio_lock();
    if (g_samples[i].data) synth_all_off(1); /* release any borrowed PCM before replacement */
    free(g_samples[i].data); free(g_samples[i].peaks);
    g_samples[i].data = data; g_samples[i].frames = frames;
    g_samples[i].peaks = pk; g_samples[i].npeaks = np;
    snprintf(g_samples[i].path, sizeof g_samples[i].path, "%s", path);
    snprintf(g_samples[i].name, sizeof g_samples[i].name, "%s", base_name(path));
    char *dot = strrchr(g_samples[i].name, '.'); if (dot) *dot = 0;
    audio_unlock();
    return i;
}

#define SAMPLE_MAX_SEC 180              /* longer files are cut: memory stays predictable */
static int sample_decode(int i, const char *path);

int project_relink(int slot, const char *path) {
    if ((unsigned)slot >= MAX_SAMPLES || !g_samples[slot].path[0] || g_samples[slot].data ||
        strlen(path) >= sizeof g_samples[slot].path || strpbrk(path, "\r\n")) return -1;
    /* Decode straight into the reserved slot, even when the pool is full. */
    if (sample_decode(slot, path) < 0) return -1;
    audio_clips_refresh();
    return 0;
}

int sample_load(const char *path) {
    if (strpbrk(path, "\r\n")) { ui_toast("Invalid sample path"); return -1; }
    if (strlen(path) >= sizeof g_samples[0].path) { ui_toast("Sample path too long"); return -1; }
    int i = pool_slot(path);
    if (i < 0) { ui_toast("Sample pool full (%d)", MAX_SAMPLES); return -1; }
    if (g_samples[i].data && !strcmp(g_samples[i].path, path)) return i;
    if (g_samples[i].path[0]) return project_relink(i, path) ? -1 : i;
    return sample_decode(i, path);
}

static int sample_decode(int i, const char *path) {
    /* Bound the decode itself. An hour-long DJ set used to allocate the
     * entire source and then a second stereo copy before truncation. */
    const char *ext = strrchr(path, '.');
    drmp3 mp3;
    drwav wav;
    drflac *flac = NULL;
    int mp = ext && !strcasecmp(ext, ".mp3");
    unsigned ch, rate;
    uint64_t known = 0;
    if (mp) {
        if (!drmp3_init_file(&mp3, path, NULL)) goto fail;
        ch = mp3.channels; rate = mp3.sampleRate;
    } else if (ext && !strcasecmp(ext, ".flac")) {
        flac = drflac_open_file(path, NULL);
        if (!flac) goto fail;
        ch = flac->channels; rate = flac->sampleRate; known = flac->totalPCMFrameCount;
    } else {
        if (!drwav_init_file(&wav, path, NULL)) goto fail;
        ch = wav.channels; rate = wav.sampleRate; known = wav.totalPCMFrameCount;
    }
    int limit = rate >= 1000 && rate <= 384000 && ch && ch <= 32 ? (int)rate * SAMPLE_MAX_SEC : 0;
    if (known && known < (uint64_t)limit) limit = (int)known;
    float *st = NULL, scratch[8192];
    int n = 0, cap = 0;
    while (n < limit) {
        int count = (int)(8192 / ch);
        if (count > limit - n) count = limit - n;
        if (cap < n + count) {
            int grow = known ? limit : cap ? 2*cap : 16384;
            if (grow > limit) grow = limit;
            float *buf = realloc(st, (size_t)grow * 2 * sizeof *st);
            if (!buf) { n = 0; break; }
            st = buf; cap = grow;
        }
        float *dst = ch == 2 ? st + n*2 : scratch;
        int got = (int)(mp ? drmp3_read_pcm_frames_f32(&mp3, count, dst) :
                       flac ? drflac_read_pcm_frames_f32(flac, count, dst) :
                              drwav_read_pcm_frames_f32(&wav, count, dst));
        if (!got) break;
        if (ch != 2) for (int j = 0; j < got; j++) {
            st[(n+j)*2] = dst[j*ch];
            st[(n+j)*2+1] = dst[j*ch+(ch > 1)];
        }
        n += got;
    }
    if (mp) drmp3_uninit(&mp3);
    else if (flac) drflac_close(flac);
    else drwav_uninit(&wav);
    if (n < 2) { free(st); goto fail; }
    if (cap > n) {
        float *buf = realloc(st, (size_t)n * 2 * sizeof *st);
        if (buf) st = buf;
    }
    d4a_log("sample: %s, %d ch, %u Hz, %.1f s", path, ch, rate, (double)n / rate);
    return pool_put(i, path, st, n, rate);
fail:
    d4a_log("sample: cannot read %s", path);
    ui_toast("Can't read %s", base_name(path));
    return -1;
}

static int wav_write16(const char *path, const float *st, int frames) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    uint32_t data = (uint32_t)frames * 4, rate = (uint32_t)g_rate, riff = 36 + data, br = rate * 4;
    unsigned char h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data";
    memcpy(h + 4, &riff, 4); memcpy(h + 24, &rate, 4); memcpy(h + 28, &br, 4); memcpy(h + 40, &data, 4);
    fwrite(h, 1, 44, f);
    int16_t buf[1024];
    for (int i = 0; i < frames * 2; i += 1024) {
        int k = frames * 2 - i < 1024 ? frames * 2 - i : 1024;
        for (int j = 0; j < k; j++) { float v = st[i + j]; v = v > 1 ? 1 : v < -1 ? -1 : v; buf[j] = (int16_t)lrintf(v * 32767); }
        fwrite(buf, 2, k, f);
    }
    return fclose(f) == 0 ? 0 : -1;
}

static void wav_header_float(FILE *f, long frames);
/* a recording becomes a sample: saved as a WAV (so the project can reload it) */
int sample_from_buffer(const char *name, const float *st, int frames, const char *save_path) {
    if (save_path && wav_write16(save_path, st, frames) != 0) d4a_log("rec: cannot write %s", save_path);
    int i = pool_slot(save_path ? save_path : name);
    if (i < 0) return -1;
    float *copy = malloc(sizeof(float) * 2 * frames);
    if (!copy) return -1;
    memcpy(copy, st, sizeof(float) * 2 * frames);
    return pool_put(i, save_path ? save_path : name, copy, frames, (unsigned)g_rate);
}

int sample_from_render(const char *path, const float *st, int frames) {
    int i = strlen(path) < sizeof g_samples[0].path ? pool_slot(path) : -1;
    if (i < 0) { ui_toast(strlen(path) < sizeof g_samples[0].path ? "Sample pool full (%d)" : "Sample path too long", MAX_SAMPLES); return -1; }
    FILE *f = fopen(path, "wb");
    float *copy = malloc(sizeof(float) * 2 * frames);
    int ok = f && copy;
    if (ok) { wav_header_float(f, frames); ok = fwrite(st, sizeof(float) * 2, frames, f) == (size_t)frames; }
    if (f && fclose(f)) ok = 0;
    if (!ok) { free(copy); remove(path); ui_toast("Cannot write the audio file (card full?)"); return -1; }
    memcpy(copy, st, sizeof(float) * 2 * frames);
    return pool_put(i, path, copy, frames, (unsigned)g_rate);
}

int sample_write(const char *path, const Sample *s) {
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    wav_header_float(f, s->frames); const int ok = fwrite(s->data, sizeof(float) * 2, (size_t)s->frames, f) == (size_t)s->frames;
    return !fclose(f) && ok;
}
void sample_refresh(const char *path) { for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data && !strcmp(g_samples[i].path, path)) { sample_decode(i, path); return; } }

/* ---- audio clip rendering --------------------------------------------------------
 * Time-stretch is WSOLA: the output is built from overlapping Hann-windowed
 * grains taken from the input at the stretched rate; each grain's position
 * is nudged (+-search) to where it lines up best with the end of the last
 * one, which keeps the waveform continuous and the transients clean. It is
 * the same idea as decks4all's key lock, rewritten for offline use. Key-lock
 * pitch = resample (pitch) then stretch back to the original length. */
static float *wsola(const float *in, int n, double ratio, int *out_n) {
    const int W = g_rate / 40 & ~1;            /* 25 ms grains */
    const int Hs = W / 2, S = W / 4;
    int m = (int)(n * ratio);
    if (m < W || n < W * 2) return resample(in, n, 1 / ratio, out_n);   /* too short to stretch: repitch */
    float *o = calloc((size_t)2 * (m + W), sizeof(float));
    float *win = malloc(sizeof(float) * W);
    if (!o || !win) { free(o); free(win); *out_n = 0; return NULL; }
    for (int i = 0; i < W; i++) win[i] = 0.5f - 0.5f * cosf(6.2831853f * i / W);
    double Ha = Hs / ratio;
    int prev = 0;
    for (int k = 0; k * Hs < m; k++) {
        int target = (int)(k * Ha), best = target;
        if (k > 0) {
            int ref = prev + Hs;                    /* where the last grain would naturally continue */
            float bestc = -1e30f;
            for (int d = -S; d <= S; d += 2) {
                int p = target + d;
                if (p < 0 || p + W / 2 >= n || ref + W / 2 >= n) continue;
                float c = 0;
                for (int i = 0; i < W / 2; i += 8) c += (in[2 * (ref + i)] + in[2 * (ref + i) + 1]) * (in[2 * (p + i)] + in[2 * (p + i) + 1]);
                if (c > bestc) { bestc = c; best = p; }
            }
        }
        if (best < 0) best = 0;
        for (int i = 0; i < W; i++) {
            int si = best + i, oi = k * Hs + i;
            if (si >= n || oi >= m + W) break;
            o[2 * oi] += in[2 * si] * win[i];
            o[2 * oi + 1] += in[2 * si + 1] * win[i];
        }
        prev = best;
    }
    free(win);
    *out_n = m;
    return o;
}

/* Playback stops at the timeline edge even if CUT retains a longer sample. */
static int audio_fade_end(const Clip *c) {
    double frames = c->len * (60.0 * g_rate / (g_song.bpm * TPB));
    return (int)fmin(frames, INT32_MAX);
}

static uint32_t edit_key(const Clip *c) {
    uint32_t h = 2166136261u;
    const unsigned char *p = (const unsigned char *)&c->ed;
    for (size_t i = 0; i < sizeof c->ed; i++) h = (h ^ p[i]) * 16777619u;
    h = (h ^ (uint32_t)c->sample) * 16777619u;
    if (c->ed.fade_out > 0) h = (h ^ (uint32_t)audio_fade_end(c)) * 16777619u;
    if (c->sample >= 0 && c->sample < MAX_SAMPLES) h = (h ^ (uint32_t)(uintptr_t)g_samples[c->sample].data) * 16777619u;
    for (int k = 0; k < c->ndub; k++) h = ((h ^ (uint32_t)(uintptr_t)g_samples[c->dub[k].sample].data) * 16777619u ^ (uint32_t)c->dub[k].at) * 16777619u;
    if (c->ndub) h = (h ^ (uint32_t)audio_fade_end(c)) * 16777619u;
    return h | 1;
}

void audio_clip_render(int ci) {
    Clip *c = &g_song.clip[ci];
    ClipCache *cc = &g_cache[ci];
    if (!c->used || c->kind != CLIP_AUDIO || c->sample < 0 || !g_samples[c->sample].data) {
        if (cc->data) { audio_lock(); free(cc->data); free(cc->peaks); memset(cc, 0, sizeof *cc); audio_unlock(); }
        return;
    }
    uint32_t key = edit_key(c);
    if (cc->key == key && cc->data) return;
    const Sample *s = &g_samples[c->sample];
    const AudioEdit *e = &c->ed;
    int a = (int)(e->start * s->frames), b = (int)(e->end * s->frames);
    if (b > s->frames) b = s->frames;
    if (a < 0) a = 0;
    if (b - a < 16) b = a + 16 < s->frames ? a + 16 : s->frames;
    int n = b - a;
    float *buf = malloc(sizeof(float) * 2 * n);
    if (!buf) return;
    memcpy(buf, s->data + 2 * a, sizeof(float) * 2 * n);
    if (e->reverse)
        for (int i = 0; i < n / 2; i++) {
            float l = buf[2 * i], r = buf[2 * i + 1];
            buf[2 * i] = buf[2 * (n - 1 - i)]; buf[2 * i + 1] = buf[2 * (n - 1 - i) + 1];
            buf[2 * (n - 1 - i)] = l; buf[2 * (n - 1 - i) + 1] = r;
        }
    /* pitch + stretch. Key lock: Signalsmith Stretch shifts the pitch and sets the length in one
     * pass (no repitch-then-stretch artefacts). No key lock: sinc resample (turntable pitch),
     * then Signalsmith for any STRETCH. WSOLA stays as the fallback. */
    double semis = e->semis + e->cents / 100.0, pf = pow(2.0, semis / 12.0);
    double st = e->stretch > 0.05f ? e->stretch : 1;
    if (e->keylock) {
        if (fabs(semis) > 1e-3 || fabs(st - 1) > 1e-3) {
            int m; float *r = dsp_stretch(buf, n, st, semis, g_rate, &m);
            if (!r && fabs(semis) > 1e-3) { float *q = resample(buf, n, pf, &m); free(buf); buf = q; n = m; if (!buf) return; r = wsola(buf, n, pf * st, &m); }
            else if (!r) r = wsola(buf, n, st, &m);
            free(buf); buf = r; n = m; if (!buf) return;
        }
    } else {
        if (fabs(pf - 1) > 1e-4) { int m; float *r = resample(buf, n, pf, &m); free(buf); buf = r; n = m; if (!buf) return; }
        if (fabs(st - 1) > 1e-3) {
            int m; float *r = dsp_stretch(buf, n, st, 0, g_rate, &m);
            if (!r) r = wsola(buf, n, st, &m);
            free(buf); buf = r; n = m; if (!buf) return;
        }
    }
    float g = powf(10, e->gain_db / 20);
    int fi = (int)(e->fade_in * g_rate), fo = (int)(e->fade_out * g_rate);
    int end = fo ? audio_fade_end(c) : n;
    if (end > n) end = n;
    for (int i = 0; i < n; i++) {
        float k = g;
        if (i < fi) k *= (float)i / fi;
        if (i >= end) k = 0;
        else if (end - 1 - i < fo) k *= (float)(end - 1 - i) / fo;
        buf[2 * i] *= k; buf[2 * i + 1] *= k;
    }
    if (c->ndub) {                            /* overdubs: added at their own place, past the end of the clip's own audio too */
        int full = audio_fade_end(c);
        if (full > n) { float *q = realloc(buf, sizeof(float) * 2 * full); if (!q) { free(buf); return; } buf = q; memset(buf + 2 * (size_t)n, 0, sizeof(float) * 2 * (full - n)); n = full; }
        for (int k = 0; k < c->ndub; k++) {
            const Sample *d = &g_samples[c->dub[k].sample];
            long at = lround(c->dub[k].at * (60.0 * g_rate / (g_song.bpm * TPB)));
            for (long i = at < 0 ? -at : 0; d->data && i < d->frames && at + i < n; i++) { buf[2 * (at + i)] += d->data[2 * i]; buf[2 * (at + i) + 1] += d->data[2 * i + 1]; }
        }
    }
    int np; uint8_t *pk = make_peaks(buf, n, &np);
    audio_lock();
    float *old = cc->data; uint8_t *oldp = cc->peaks;
    cc->data = buf; cc->frames = n; cc->key = key; cc->peaks = pk; cc->npeaks = np;
    audio_unlock();
    free(old); free(oldp);
}
void audio_clips_refresh(void) { for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].kind == CLIP_AUDIO) audio_clip_render(i); else if (g_cache[i].data) audio_clip_render(i); }

void audio_clip_normalise(int ci) {          /* sets GAIN so the trimmed peak is -0.5 dB */
    Clip *c = &g_song.clip[ci];
    if (c->kind != CLIP_AUDIO || c->sample < 0 || !g_samples[c->sample].data) return;
    const Sample *s = &g_samples[c->sample];
    int a = (int)(c->ed.start * s->frames), b = (int)(c->ed.end * s->frames);
    float pk = 0;
    for (int i = 2 * a; i < 2 * b; i++) { float v = fabsf(s->data[i]); if (v > pk) pk = v; }
    if (pk > 1e-5f) c->ed.gain_db = roundf(20 * log10f(0.944f / pk) * 10) / 10;
}
/* back to the notes. The lanes, the PLAY WINDOW and the link were never touched. */
int clip_thaw(int ci) {
    Clip *c = &g_song.clip[ci];
    if (!c->used || !c->frozen) return 0;
    song_lock();
    c->kind = CLIP_MIDI; c->frozen = c->ring = 0; c->sample = -1; c->ndub = 0;
    c->ed = (AudioEdit){ .end = 1, .stretch = 1 };
    song_unlock();
    audio_clip_render(ci);                    /* frees the rendered audio */
    return 1;
}
void audio_clip_fit(int ci) {                /* stretch so the trimmed audio fills the clip exactly */
    Clip *c = &g_song.clip[ci];
    if (c->kind != CLIP_AUDIO || c->sample < 0 || !g_samples[c->sample].data) return;
    double src = (c->ed.end - c->ed.start) * g_samples[c->sample].frames;
    if (!c->ed.keylock) src /= pow(2.0, (c->ed.semis + c->ed.cents / 100.0) / 12.0);
    double want = c->len * 60.0 * g_rate / (g_song.bpm * TPB);
    float r = (float)(want / src);
    c->ed.stretch = r < 0.25f ? 0.25f : r > 4 ? 4 : roundf(r * 1000) / 1000;
}

/* ---- save / load: a small text format, one record per line -------------------------- */
/* "env T param n t:v t:v ..." (T = channel; "menv param n ..." for the master) */
static void env_write(FILE *f, const char *tag, int t, const Envelope *e) {
    if (t >= 0) fprintf(f, "%s %d %d %d", tag, t, e->param, e->n);
    else fprintf(f, "%s %d %d", tag, e->param, e->n);
    for (int i = 0; i < e->n; i++) fprintf(f, " %d:%d", e->pt[i].t, e->pt[i].v);
    fputc('\n', f);
}
static void env_read(const char *p, Envelope *e, int maxparam, int tk) {
    char *q;
    int param = (int)strtol(p, &q, 10), n = (int)strtol(q, &q, 10);
    if (param < 0 || param >= maxparam) return;
    memset(e, 0, sizeof *e);
    e->param = (uint8_t)param;
    for (int i = 0; i < n && e->n < ENV_POINTS; i++) {
        long t = strtol(q, &q, 10);
        if (*q != ':') break;
        long v = strtol(q + 1, &q, 10);
        if (t < 0 || t > 100000000 || (e->n && t <= e->pt[e->n - 1].t)) continue;   /* keep them sorted and unique */
        e->pt[e->n++] = (EnvPoint){ (int32_t)(t * tk), (uint8_t)clampi((int)v, 0, 127) };
    }
}

static int backup_project(const char *path, const char *replacement);

static int finish_project(FILE *f, const char *tmp, const char *path, int keep_previous) {
    int failed = ferror(f) || fflush(f);
#ifndef _WIN32
    if (!failed && fsync(fileno(f))) failed = 1;
#else
    if (!failed && _commit(_fileno(f))) failed = 1;
#endif
    if (fclose(f)) failed = 1;
    if (!failed && keep_previous && backup_project(path, tmp)) failed = 1;
    if (!failed && !(D4A_NO_OVERWRITE ? console_replace(tmp, path) : rename(tmp, path))) return 0;
    remove(tmp);
    return -1;
}

int song_save(const char *path) {
    char tmp[1300];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return -1;
    if (D4A_NO_OVERWRITE) console_recover(path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    const Song *s = &g_song;
    fprintf(f, "daw4all 1.2\nname %s\nbpm %.3f\nkey %d %d\nloop %d %d %d\ntracks %d\n", s->name, s->bpm, s->key, s->scale, s->loop_start, s->loop_len, s->loop_on, s->track_count);
    fprintf(f, "master %d %d %d %d %d %d %d %d %d %d %d %d %d", s->master_vol, s->dly_time, s->dly_fb, s->rev_size, s->rev_damp, s->comp, s->rec_src, s->ret_a, s->ret_b,
            s->fx_type[0], s->fx_type[1], s->fx_p3[0], s->fx_p3[1]);        /* older versions read the first nine */
    for (int k = 0; k < 8; k++) fprintf(f, " %d %d", s->live_fx[k], s->live_set[k]);
    fprintf(f, " %d\n", s->launch_q);
    for (int i = 0; i < s->live_lane.n; i++) {
        const LiveSpan *v = &s->live_lane.span[i];
        fprintf(f, "fm livefx %d %d", v->start, v->end);
        for (int k = 0; k < 4; k++) fprintf(f, " %d %d %d", v->axis[k].type, v->axis[k].set, v->axis[k].amount);
        fputc('\n', f);
    }
    if (s->swing > 50) fprintf(f, "swing %d\n", s->swing);
    if (s->duck.pad || s->duck.attack || s->duck.hold || s->duck.release != DUCK_RELEASE)
        fprintf(f, "duck %d %d %d %d %d\n", s->duck_src, s->duck.pad, s->duck.attack, s->duck.hold, s->duck.release);
    else if (s->duck_src) fprintf(f, "duck %d\n", s->duck_src);
    for (int m = 0; m < s->mark_n && m < MAX_MARKS; m++) fprintf(f, "mark %d %d\n", s->mark_t[m], s->mark_name[m]);
    for (int j = 0; j < INS_USER; j++) if (s->ipreset[j].used) {
        fprintf(f, "fm ipreset %d %d", j, s->ipreset[j].comp);
        for (int k = 0; k < INS_COMP; k++) fprintf(f, " %d", s->ipreset[j].chain.v[k]);
        fputc('\n', f);
    }
    if (s->menv.n) env_write(f, "menv", -1, &s->menv);
    for (int t = 0; t < s->track_count; t++) {
        const Track *tr = &s->tr[t];
        fprintf(f, "track %d %d %d %d %d %d %d %s\ntp %d", t, tr->engine, tr->preset, tr->mute, tr->solo, tr->stick_p[0], tr->stick_p[1], tr->name, t);
        int nparams = tr->voice ? NPARAMS : P_FCURVE + 1;
        if (!tr->voice && !tr->p[P_LFO2_DEST] && !tr->p[P_LFO2_SHAPE] && !tr->p[P_LFO_SHAPE] &&
            tr->p[P_FKEY] == 64 && tr->p[P_ADEPTH] == 127 && tr->p[P_FCURVE] == 64) nparams = P_LFO2_DEST;
        for (int k = 0; k < nparams; k++) fprintf(f, " %d", tr->p[k]);
        fprintf(f, "\nmods %d", t);
        for (int m = 0; m < tr->nmod; m++) fprintf(f, " %d %d %d", tr->mod[m].src, tr->mod[m].dst, tr->mod[m].amount);
        fprintf(f, "\narm %d %d %d %d %d", t, tr->armed, tr->auto_write, tr->voice, tr->trim);      /* older versions read the first three */
        if (tr->voice == 1 && tr->bank && (tr->wave || track_kit(tr))) fputs(" 1", f);
        if (smp_track(tr)) fprintf(f, " %.*s", (int)sizeof tr->wmiss - 1, tr->wmiss[0] ? tr->wmiss : smp_track_inst(tr) ? smp_track_inst(tr)->name : "");       /* the instrument, by name */
        /* The WAVE4ALL sound goes in by NAME, after the fields older versions read. The third number
         * is its place in the bundled list, so those versions still play the same sound. */
        const char *ws = tr->engine > ENG_PLUCK ? "" : tr->wmiss[0] ? tr->wmiss : tr->wsound || tr->wave ? wave_preset_name(wave_sound(tr)) : "";
        int place = wave_factory_index(tr->engine <= ENG_PLUCK ? tr->engine : 0, ws);
        fprintf(f, "\ngen %d %d %d %d %d", t, tr->gen, tr->gen_part, place < 0 ? 0 : place, tr->gen_octave);
        if (!g_wave_legacy) fprintf(f, " %d%s%.*s", tr->wave, *ws ? " " : "", WAVE_NAME - 1, ws);
        fputc('\n', f);
        if (tr->swing) fprintf(f, "chswing %d %d\n", t, tr->swing);
        if (memcmp(&tr->insert, &INS_DEFAULT, sizeof(Insert))) {
            fprintf(f, "fm insert %d", t);
            for (int k = 0; k < INS_COMP; k++) fprintf(f, " %d", tr->insert.v[k]);
            fputc('\n', f);
        }
        for (int j = 0; j < INS_LANES; j++) if (tr->iauto[j].n) env_write(f, "fm iauto", t, &tr->iauto[j]);
        if (tr->env.n) env_write(f, "env", t, &tr->env);
        for (int p = 0; p < SA_PRESETS; p++)
            for (int k = 0; k < SA_PADS; k++)
                if (tr->sa_slot[p][k])
                    fprintf(f, "sample4all %d %d %d %d\n", t, p, k, tr->sa_slot[p][k] - 1);
        /* 1.4.2. "fm " is a word versions before it skip, so they still open the song: without these cuts and this name */
        if (tr->wave) for (int k = 0; k < WAVE_SLOTS; k++) if (tr->wed.slot[k])
            fprintf(f, "fm wave %d %d %d\n", t, k, tr->wed.slot[k] - 1);
        if (smp_track(tr) && tr->nslice) { fprintf(f, "fm slices %d", t); for (int k = 0; k < tr->nslice; k++) fprintf(f, " %u", tr->slice[k]); fputc('\n', f); }
        if (tr->engine == ENG_SA && tr->kitname[0]) fprintf(f, "fm kit %d %s\n", t, tr->kitname);
        for (int k = 0; k < SLICE_MOST; k++)
            for (int q = 0; q < SA_PP; q++)
                if (tr->sa_pp[k][q]) fprintf(f, "sapad %d %d %d %d\n", t, k, q, tr->sa_pp[k][q] - 1);
    }
    for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].path[0] && !freeze_idle(i)) fprintf(f, "sample %d %s\n", i, g_samples[i].path);
    for (int i = 0; i < g_song.clip_top; i++) {
        const Clip *c = &s->clip[i];
        if (!c->used) continue;
        fprintf(f, "clip %d %d %d %d %d %d", i, c->track, c->kind, c->start, c->len, c->sample);
        if (c->frozen || c->ring || c->ndub) {                     /* 1.4.1, after what older versions read: they play a frozen clip as audio */
            fprintf(f, " %d %d %d", c->muted, c->frozen, c->ring);
            for (int k = 0; k < c->ndub; k++) fprintf(f, " %d:%d", c->dub[k].sample, c->dub[k].at);
        } else if (c->muted) fputs(" 1", f);
        fputc('\n', f);
        if (c->source_len > c->len)
            fprintf(f, "source %d %d\n", i, c->source_len);
        if (c->region_start > 0)
            fprintf(f, "region %d %d %d\n", i, c->region_start, c->len);
        if (c->link) fprintf(f, "link %d\n", c->link);
        const AudioEdit *e = &c->ed;
        fprintf(f, e->start == 0 && e->end == 1 ? "ed %.5f %.5f %.2f %.4f %.4f %d %d %d %d %.4f\n" :
                   "ed %.9g %.9g %.2f %.4f %.4f %d %d %d %d %.4f\n", e->start, e->end, e->gain_db, e->fade_in, e->fade_out, e->semis, e->cents, e->keylock, e->reverse, e->stretch);
        fprintf(f, "lanes %d %d\n", c->lane_param[0], c->lane_param[1]);
        for (int l = 0; l < NLANES; l++) {
            int last = -1;
            for (int k = 0; k < MAX_STEPS; k++) if (c->lane[l][k] != LANE_EMPTY) last = k;
            if (last < 0) continue;
            fprintf(f, "lane %d ", l);
            for (int k = 0; k <= last; k++) fprintf(f, "%02x", c->lane[l][k]);
            fputc('\n', f);
        }
        for (int k = 0; k < c->nnotes; k++) {
            const Note *n = &c->notes[k];
            fprintf(f, "n %d %d %d %d", n->t, n->len, n->pitch, n->vel);
            if (n->micro || n->miss || n->repeats || n->condition || n->accent || n->slide)
                fprintf(f, " %d %d %d %d %d %d", n->micro, 100 - n->miss, 1 + n->repeats, n->condition, n->accent, n->slide);
            fputc('\n', f);
            /* Optional companion record: old readers still play the effective note. */
            if (n->q.mode) fprintf(f, "nq %d %d %d %d %d\n", k, n->q.mode,
                n->t == n->q.applied_t ? n->q.t : n->t,
                n->len == n->q.applied_len ? n->q.len : n->len,
                n->vel == n->q.applied_vel ? n->q.vel : n->vel);
        }
    }
    gen_write(f);
    fprintf(f, "end\n");
    return finish_project(f, tmp, path, 1);
}

/* Parse into private storage: a rejected file must not touch PCM, history,
 * patterns or the live transport. Pool IDs are stable even for offline media. */
typedef struct {
    Song song;
    char path[MAX_SAMPLES][256];
    char gen[32769];
    int wave_legacy;                     /* no channel says whether it is WAVE4ALL (before 1.3) */
} Project;

/* What a song from before 1.3.4 leaves out has always come from the default channels of its time:
 * their settings, frozen, so those songs keep their sound whatever today's presets are. */
static void old_defaults(Song *s) {
    static const uint8_t P[9][P_FCURVE + 1] = {
    { 11,64,0,0,70,0,10,0,26,0,0,14,60,0,0,0,0,70,120,58,80,64,0,18,64,64,0,0,0,0,13,0,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 74,50,32,60,56,55,40,0,38,25,6,50,72,70,0,0,0,70,110,58,80,64,0,18,64,64,0,52,0,0,19,0,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 32,80,32,60,92,25,40,32,44,23,20,12,84,6,64,0,0,80,105,70,80,64,0,18,64,64,0,64,0,50,0,40,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 32,50,21,70,62,12,30,64,31,29,40,0,30,14,0,8,88,100,110,104,80,64,0,18,64,64,0,64,0,0,0,110,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 11,64,21,64,80,5,40,0,30,10,0,4,60,0,0,0,0,92,0,90,80,64,0,18,64,64,0,76,74,50,0,30,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 84,25,11,64,80,8,35,32,29,39,12,0,80,6,0,0,0,100,40,90,80,64,0,18,64,64,0,64,95,70,0,50,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 32,60,42,60,60,60,20,32,14,10,18,30,70,90,0,0,0,70,120,60,80,64,0,18,64,64,0,52,0,0,5,40,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 0,0,64,127,0,0,0,0,0,0,0,0,0,0,0,0,0,0,127,10,80,64,0,18,64,64,0,0,0,0,0,0,64,0,0,0,0,0,0,0,0,0,0,64,127,64 },
    { 32,64,0,0,90,10,30,0,34,0,20,0,60,0,0,0,0,70,110,60,80,64,0,18,64,64,0,0,0,0,0,0,64,0,0,0,0,0,0,0,0,0,0,64,127,64 } };
    for (int t = 0; t < MAX_TRACKS; t++) { memset(s->tr[t].p, 0, NPARAMS); memcpy(s->tr[t].p, P[t < 8 ? t : 8], sizeof P[0]); s->tr[t].bank = 0; s->tr[t].voice = 0; s->tr[t].trim = 0; }
    for (int t = 0; t < MAX_TRACKS; t++) { Track *tr = &s->tr[t]; tr->wsound = 0; memset(tr->wmiss, 0, sizeof tr->wmiss); memset(tr->sa_slot, 0, sizeof tr->sa_slot); memset(tr->sa_pp, 0, sizeof tr->sa_pp); tr->nslice = 0; memset(tr->slice, 0, sizeof tr->slice); memset(tr->kitname, 0, sizeof tr->kitname); }      /* nothing out of the song that is open */
}
static int project_parse(FILE *f, Project *pr) {
    static char line[40000];
    if (!fgets(line, sizeof line, f)) return -1;
    line[strcspn(line, "\r\n")] = 0;
    int legacy = !strcmp(line, "daw4all 1.1");
    if (!legacy && strcmp(line, "daw4all 1.2")) return -1;
    const int tk = legacy ? TPB / FILE1_TPB : 1;
    Song *s = &pr->song;
    song_defaults(s);
    old_defaults(s);
    s->track_count = 8;
    Clip *c = NULL;
    int end = 0, tempo = 0, tracks = 0, rows = 0, declared = 0;
    int place[MAX_TRACKS] = {0};         /* before 1.3: the WAVE sound's place in the bundled list */
    char inst[MAX_TRACKS][64] = {{0}};   /* the SAMPLER's instrument */
    pr->wave_legacy = 1;
    while (fgets(line, sizeof line, f)) {
        if (++rows > 100000 || (!strchr(line, '\n') && !feof(f))) return -1;
        line[strcspn(line, "\r\n")] = 0;
        if (!*line) continue;
        if (end) return -1;
        if (!strcmp(line, "end")) { end = 1; continue; }
        int a[24] = {0}; float x[10]; static char str[1200]; char extra; int used = 0;
        /* Refuse oversized integer tokens before scanf can narrow them. Names,
         * filenames, hex lanes and generator blobs are not decimal fields. */
        if (strncmp(line, "name ", 5) && strncmp(line, "gen4all ", 8)) {
            int fields = !strncmp(line, "track ", 6) ? 7 : !strncmp(line, "gen ", 4) ? 6 :
                         (!strncmp(line, "sample ", 7) || !strncmp(line, "lane ", 5)) ? 1 : 40000;
            const char *q = strchr(line, ' ');
            while (q && *q && fields-- > 0) {
                q += strspn(q, " \t");
                if (strspn(q + (*q == '-' || *q == '+'), "0123456789") > 9) return -1;
                q += strcspn(q, " \t");
            }
        }
        if (sscanf(line, "name %31[^\n]", str) == 1) snprintf(s->name, sizeof s->name, "%s", str);
        else if (sscanf(line, "bpm %f %c", &x[0], &extra) == 1) { if (tempo++ || !(x[0] >= 20 && x[0] <= 300)) return -1; s->bpm = x[0]; }
        else if (sscanf(line, "key %d %d", &a[0], &a[1]) == 2) { if ((unsigned)a[0] >= 12 || (unsigned)a[1] > 1) return -1; s->key = a[0]; s->scale = a[1]; }
        else if (sscanf(line, "loop %d %d %d", &a[0], &a[1], &a[2]) == 3) { if ((unsigned)a[0] > 100000000 || a[1] <= 0 || a[1] > 100000000) return -1; s->loop_start = a[0] * tk; s->loop_len = a[1] * tk; s->loop_on = a[2]; }
        else if (sscanf(line, "tracks %d %c", &a[0], &extra) == 1) {
            if (declared || a[0] < 1 || a[0] > MAX_TRACKS) return -1;
            declared = a[0]; s->track_count = (uint8_t)declared;
        }
        else if (sscanf(line, "swing %d", &a[0]) == 1) { s->swing = (uint8_t)clampi(a[0], 50, 75); }
        else if (!strncmp(line, "duck ", 5)) {
            int n = sscanf(line, "duck %d %d %d %d %d %c", &a[0], &a[1], &a[2], &a[3], &a[4], &extra);
            if (n != 1 && n != 5) return -1;
            s->duck_src = (uint8_t)clampi(a[0], 0, MAX_TRACKS);
            s->duck = (Duck){ clampi(a[1], 0, SA_PADS), clampi(a[2], 0, DUCK_ATTACK_MAX),
                              clampi(a[3], 0, DUCK_HOLD_MAX), n == 1 ? DUCK_RELEASE : clampi(a[4], 1, DUCK_RELEASE_MAX) };
        }
        else if (sscanf(line, "mark %d %d", &a[0], &a[1]) == 2) {
            if (s->mark_n < MAX_MARKS && (unsigned)a[0] <= 100000000) { s->mark_t[s->mark_n] = a[0] * tk; s->mark_name[s->mark_n] = (uint8_t)clampi(a[1], 0, NMARKNAME - 1); s->mark_n++; }
        }
        else if (!strncmp(line, "env ", 4)) { char *q; long t = strtol(line + 4, &q, 10); if (t >= 0 && t < MAX_TRACKS) env_read(q, &s->tr[t].env, NPARAMS, tk); }
        else if (!strncmp(line, "menv ", 5)) env_read(line + 5, &s->menv, NMENV, tk);
        else if (c && sscanf(line, "link %d", &a[0]) == 1) c->link = (uint8_t)clampi(a[0], 0, 255);
        else if (sscanf(line, "chswing %d %d", &a[0], &a[1]) == 2) { if ((unsigned)a[0] < MAX_TRACKS) s->tr[a[0]].swing = (uint8_t)(a[1] ? clampi(a[1], 50, 75) : 0); }
        else if (sscanf(line, "track %d %d %d %d %d %d %d %11[^\n]", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6], str) == 8 && a[0] >= 0 && a[0] < MAX_TRACKS) {
            if ((tracks & (1 << a[0])) || (unsigned)a[5] >= NPARAMS || (unsigned)a[6] >= NPARAMS) return -1;
            tracks |= 1 << a[0];
            Track *tr = &s->tr[a[0]];
            if (a[0] >= s->track_count) s->track_count = (uint8_t)(a[0] + 1);
            tr->engine = a[1] >= 0 && a[1] < NENGINES ? a[1] : 0;
            tr->preset = tr->engine == ENG_SA ? clampi(a[2], 0, SA_PRESETS-1) : a[2]; tr->mute = a[3]; tr->solo = a[4];
            tr->stick_p[0] = a[5]; tr->stick_p[1] = a[6]; snprintf(tr->name, sizeof tr->name, "%s", str);
        }
        else if (!strncmp(line, "master ", 7)) {
            int v[40], n = 0; char *p = line + 7, *e;
            while (n < 40) { long x = strtol(p, &e, 10); if (e == p) break; v[n++] = clampi((int)x, 0, 127); p = e; }
            if (n < 6) continue;
            s->master_vol = v[0]; s->dly_time = v[1]; s->dly_fb = v[2]; s->rev_size = v[3]; s->rev_damp = v[4]; s->comp = v[5]; if (n > 6) s->rec_src = v[6] < NREC_SRC ? v[6] : 0;
            if (n >= 9) { s->ret_a = v[7]; s->ret_b = v[8]; }
            if (n >= 13) for (int k = 0; k < 2; k++) { s->fx_type[k] = v[9 + k] < NFX ? v[9 + k] : k; s->fx_p3[k] = v[11 + k]; }      /* 1.3.4 */
            if (n >= 30) { for (int k = 0; k < 8; k++) { s->live_fx[k] = v[13 + 2 * k] < NLIVE ? v[13 + 2 * k] : LIVE_OFF; s->live_set[k] = v[14 + 2 * k]; } s->launch_q = v[29] < NLAUNCHQ ? v[29] : 2; }
        } else if (!strncmp(line, "tp ", 3)) {
            char *p = line + 3; int t = (int)strtol(p, &p, 10);
            if (t < 0 || t >= MAX_TRACKS) continue;
            int got = 0;
            for (int k = 0; k < NPARAMS; k++) { char *q = p; long v = strtol(p, &p, 10); if (p != q) { s->tr[t].p[k] = (uint8_t)clampi((int)v, 0, 127); got = k + 1; } }
            if (got <= P_EQMID) s->tr[t].p[P_EQMID] = 64;   /* before 1.25: no mid band = flat */
        } else if (!strncmp(line, "mods ", 5)) {
            char *p = line + 5; int t = (int)strtol(p, &p, 10);
            if (t < 0 || t >= MAX_TRACKS) continue;
            memset(s->tr[t].mod, 0, sizeof s->tr[t].mod); s->tr[t].nmod = 0;
            for (;;) {                                      /* any number; up to 1.3 always eight, 0 0 0 = free */
                char *q = p; long src = strtol(p, &p, 10); if (p == q) break;
                long dst = strtol(p, &p, 10), amt = strtol(p, &p, 10);
                if (src || dst || amt) mod_add(&s->tr[t], src < 0 || src >= NMODSRC ? 0 : (int)src, dst < 0 || dst >= NPARAMS ? 0 : (int)dst, (int)(amt < -127 ? -127 : amt > 127 ? 127 : amt));
            }
        } else if (!strncmp(line, "arm ", 4)) {
            char *p = line + 4; int t = (int)strtol(p, &p, 10);
            if (t >= 0 && t < MAX_TRACKS) {
                int ar = (int)strtol(p, &p, 10), aw = (int)strtol(p, &p, 10), vo = (int)strtol(p, &p, 10);
                s->tr[t].voice = vo == 1 || vo == SMP_VOICE ? (uint8_t)vo : 0;       /* not there = a song from before 1.3.4 */
                int tm = (int)strtol(p, &p, 10); s->tr[t].trim = (int8_t)(tm < -48 ? -48 : tm > 24 ? 24 : tm);
                s->tr[t].bank = vo == 1 && strtol(p, NULL, 10) == 1;
                if (vo == SMP_VOICE && *p == ' ') snprintf(inst[t], sizeof inst[t], "%s", p + 1);
                s->tr[t].armed = ar ? 1 : 0;
                s->tr[t].auto_write = aw ? 1 : 0;
            }
        } else if (!strncmp(line, "gen ", 4)) {
            char *p = line + 4; int t = (int)strtol(p, &p, 10);
            if (t >= 0 && t < MAX_TRACKS) {
                int g = (int)strtol(p, &p, 10), gp = (int)strtol(p, &p, 10), wp = (int)strtol(p, &p, 10);
                char *q = p; int go = (int)strtol(p, &p, 10);
                s->tr[t].gen = (uint8_t)clampi(g, 0, 7);
                s->tr[t].gen_part = (uint8_t)clampi(gp, 0, 8);
                s->tr[t].gen_octave = (int8_t)(q == p ? 0 : clampi(go, -4, 4));
                q = p; int wave = (int)strtol(p, &p, 10);
                if (q == p) place[t] = clampi(wp, 0, 255);
                else {
                    pr->wave_legacy = 0; place[t] = -1;
                    s->tr[t].wave = wave == 1;
                    if (*p == ' ') snprintf(s->tr[t].wmiss, sizeof s->tr[t].wmiss, "%s", p + 1);
                }
            }
        } else if (!strncmp(line, "gen4all ", 8)) {
            size_t n = strlen(line + 8);
            if (pr->gen[0] || n < 16 || n >= sizeof pr->gen || n % 2 ||
                strspn(line + 8, "0123456789abcdefABCDEF") != n) return -1;
            unsigned b0, b1, b2, b3;
            if (sscanf(line + 8, "53344144%2x%2x%2x%2x", &b0, &b1, &b2, &b3) != 4 ||
                (b0 | b1 << 8 | b2 << 16 | b3 << 24) != n / 2) return -1;
            memcpy(pr->gen, line + 8, n + 1);
        } else if (!strncmp(line, "fm livefx ", 10)) {
            LiveLane *lane = &s->live_lane;
            if (lane->n >= LIVE_SPANS || legacy) return -1;
            LiveSpan *v = &lane->span[lane->n];
            if (sscanf(line + 10, "%d %d%n", a, a + 1, &used) != 2 || a[0] < 0 || a[1] <= a[0] ||
                (lane->n && a[0] < v[-1].end)) return -1;
            v->start = a[0]; v->end = a[1];
            const char *q = line + 10 + used;
            int active = 0;
            for (int k = 0; k < 4; k++) {
                if (sscanf(q, "%d %d %d%n", a, a + 1, a + 2, &used) != 3 ||
                    (unsigned)a[1] > 127 || (unsigned)a[2] > 127) return -1;
                if (!a[0]) { if (a[1] || a[2]) return -1; }
                else if (!a[2] || !((a[0] > LIVE_CHANNEL && a[0] < NLIVE) ||
                         (k < 2 && a[0] == LIVE_THROW_A + k && !a[1]))) return -1;
                v->axis[k] = (LiveAxis){ a[0], a[1], a[2] };
                active |= a[2]; q += used;
            }
            if (!active || q[strspn(q, " \t")]) return -1;
            lane->n++;
        } else if (!strncmp(line, "fm wave ", 8)) {
            int t, k, v;
            if (sscanf(line + 8, "%d %d %d %c", &t, &k, &v, &extra) != 3 ||
                (unsigned)t >= MAX_TRACKS || (unsigned)k >= WAVE_SLOTS || (unsigned)v > 127) return -1;
            s->tr[t].wed.slot[k] = (uint8_t)(v + 1);
        } else if (!strncmp(line, "fm ", 3)) {
            int t = -1, at = 0;                                      /* "fm 0 ..." of the oldest songs: ignored */
            int comp = 0;
            int preset = sscanf(line, "fm ipreset %d %d%n", &t, &comp, &at) == 2 && at;
            if ((preset && (unsigned)t < INS_USER && (unsigned)comp <= 127) ||
                (sscanf(line, "fm insert %d%n", &t, &at) == 1 && at && (unsigned)t < MAX_TRACKS)) {
                Insert v = INS_DEFAULT;
                char *p = line + at;
                for (int k = 0; k < INS_COMP; k++) {
                    char *end; long val = strtol(p, &end, 10);
                    if (end == p) break;
                    int max = k == INS_ORDER ? INS_ORDERS - 1 : k == INS_MATCH ? 1 : 127;
                    v.v[k] = val < 0 ? 0 : val > max ? max : (int)val;
                    p = end;
                }
                if (preset) s->ipreset[t] = (InsertPreset){ v, (uint8_t)comp, 1 };
                else s->tr[t].insert = v;
            } else if (sscanf(line, "fm iauto %d%n", &t, &at) == 1 && at && (unsigned)t < MAX_TRACKS) {
                Envelope e = {0}; env_read(line + at, &e, INS_COUNT, tk);
                if (e.n && e.param != INS_MATCH && e.param != INS_ORDER)
                    for (int j = 0; j < INS_LANES; j++) {
                        Envelope *dst = &s->tr[t].iauto[j];
                        if (!dst->n || dst->param == e.param) { *dst = e; break; }
                    }
            } else if (sscanf(line, "fm slices %d%n", &t, &at) == 1 && at && (unsigned)t < MAX_TRACKS) {
                Track *tr = &s->tr[t]; tr->nslice = 0;
                for (char *q = line + at, *e; tr->nslice < SLICE_MOST; q = e) { const unsigned long v = strtoul(q, &e, 10); if (e == q) break; if (v >= SLICE_ONE || (tr->nslice ? v <= tr->slice[tr->nslice - 1] : v != 0)) return -1; tr->slice[tr->nslice++] = (uint32_t)v; }
            } else if (sscanf(line, "fm kit %d %n", &t, &at) == 1 && at && (unsigned)t < MAX_TRACKS) snprintf(s->tr[t].kitname, sizeof s->tr[t].kitname, "%s", line + at);
        } else if (sscanf(line, "sample4all %d %d %d %d", &a[0], &a[1], &a[2], &a[3]) == 4) {
            if ((unsigned)a[0] < MAX_TRACKS && (unsigned)a[1] < SA_PRESETS &&
                (unsigned)a[2] < SA_PADS && (unsigned)a[3] < MAX_SAMPLES)
                s->tr[a[0]].sa_slot[a[1]][a[2]] = (uint8_t)(a[3]+1);
        } else if (sscanf(line, "sapad %d %d %d %d", &a[0], &a[1], &a[2], &a[3]) == 4) {
            if ((unsigned)a[0] < MAX_TRACKS && (unsigned)a[1] < SLICE_MOST && (unsigned)a[2] < SA_PP && (unsigned)a[3] < 128)
                s->tr[a[0]].sa_pp[a[1]][a[2]] = (uint8_t)(a[3] + 1);
        } else if (sscanf(line, "sample %d %255[^\n]%n", &a[0], str, &used) == 2) {
            if ((unsigned)a[0] >= MAX_SAMPLES || pr->path[a[0]][0] || line[used]) return -1;
            strcpy(pr->path[a[0]], str);
        } else if (sscanf(line, "clip %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6 && a[0] >= 0 && a[0] < MAX_CLIPS) {
            c = &s->clip[a[0]];
            int mute = 0;
            if (sscanf(line, "clip %*d %*d %*d %*d %*d %*d %d", &mute) == 1 && (unsigned)mute > 1) return -1;
            if (c->used || (unsigned)a[1] >= s->track_count || (unsigned)a[2] > CLIP_AUDIO ||
                (unsigned)a[3] > 100000000 || a[4] <= 0 || a[4] > MAX_CLIP_BARS * BAR_TICKS / tk ||
                a[5] < -1 || a[5] >= MAX_SAMPLES) return -1;
            memset(c, 0, sizeof *c);
            if (a[0] >= s->clip_top) s->clip_top = (uint16_t)(a[0] + 1);
            c->used = 1; c->muted = (uint8_t)mute; c->track = a[1]; c->kind = a[2]; c->start = a[3] * tk; c->len = a[4] * tk; c->source_len = c->len; c->sample = (int16_t)a[5];
            memset(c->lane, LANE_EMPTY, sizeof c->lane);
            c->ed.end = 1; c->ed.stretch = 1;
            int fz = 0, rg = 0, at = 0;
            if (c->kind == CLIP_AUDIO && sscanf(line, "clip %*d %*d %*d %*d %*d %*d %*d %d %d%n", &fz, &rg, &at) == 2) {
                if (fz < 0 || fz > 30000 || rg < 0 || rg > MAX_CLIP_BARS * BAR_TICKS) return -1;
                c->frozen = fz; c->ring = rg;
                for (int got = 0; line[at]; at += got) {
                    int si, pos;
                    if (c->ndub >= MAX_DUB || sscanf(line + at, " %d:%d%n", &si, &pos, &got) != 2 || (unsigned)si >= MAX_SAMPLES || abs(pos) > MAX_CLIP_BARS * BAR_TICKS) return -1;
                    c->dub[c->ndub++] = (Dub){ pos, (int16_t)si };
                }
            }
        } else if (sscanf(line, "source %d %d", &a[0], &a[1]) == 2 &&
                   a[0] >= 0 && a[0] < MAX_CLIPS && s->clip[a[0]].used) {
            if ((unsigned)a[1] > 65535 / tk) return -1;
            s->clip[a[0]].source_len = clampi(a[1] * tk, s->clip[a[0]].len, 65535);
            c = &s->clip[a[0]];
        } else if (sscanf(line, "region %d %d %d", &a[0], &a[1], &a[2]) == 3 &&
                   a[0] >= 0 && a[0] < MAX_CLIPS && s->clip[a[0]].used) {
            c = &s->clip[a[0]];
            if ((unsigned)a[1] > 65535 / tk || (unsigned)a[2] > 65535 / tk) return -1;
            /* Audio stores its lane offset here; sample bounds live in ed. */
            c->region_start = clampi(a[1] * tk, 0, 65535);
            if (c->kind == CLIP_MIDI && a[2] > 0) c->len = clampi(a[2] * tk, 1, MAX_CLIP_BARS * BAR_TICKS);
        } else if (c && sscanf(line, "ed %f %f %f %f %f %d %d %d %d %f", &x[0], &x[1], &x[2], &x[3], &x[4], &a[0], &a[1], &a[2], &a[3], &x[5]) == 10) {
            if (!(x[0] >= 0 && x[0] <= x[1] && x[1] <= 1 && fabsf(x[2]) <= 120 &&
                  x[3] >= 0 && x[3] <= 10 && x[4] >= 0 && x[4] <= 10 && x[5] >= .25f && x[5] <= 4)
                || a[0] < -24 || a[0] > 24) return -1;
            c->ed = (AudioEdit){ x[0], x[1], x[2], x[3], x[4], (int8_t)a[0], (int8_t)a[1], (uint8_t)a[2], (uint8_t)a[3], x[5] };
        } else if (c && sscanf(line, "lanes %d %d", &a[0], &a[1]) == 2) { if ((unsigned)a[0] >= NPARAMS || (unsigned)a[1] >= NPARAMS) return -1; c->lane_param[0] = a[0]; c->lane_param[1] = a[1]; }
        else if (c && sscanf(line, "lane %d %1190s", &a[0], str) == 2 && a[0] >= 0 && a[0] < NLANES) {
            size_t n = strlen(str);
            if (n % 2 || n > 2 * MAX_STEPS || strspn(str, "0123456789abcdefABCDEF") != n) return -1;
            for (int k = 0; k < MAX_STEPS && str[2 * k] && str[2 * k + 1]; k++) { unsigned v; sscanf(str + 2 * k, "%2x", &v); c->lane[a[0]][k] = (uint8_t)v; }
        } else if (c && sscanf(line, "nq %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4]) == 5 &&
                   (unsigned)a[0] < c->nnotes && a[1] > 0 && a[1] <= UINT8_MAX &&
                   (unsigned)a[2] <= UINT16_MAX && a[3] > 0 && a[3] <= UINT16_MAX && (unsigned)a[4] <= 127) {
            Note *n = &c->notes[a[0]];
            n->q.mode = (uint8_t)a[1];
            n->q.t = (uint16_t)a[2]; n->q.len = (uint16_t)a[3]; n->q.vel = (uint8_t)a[4];
            n->q.applied_t = n->t; n->q.applied_len = n->len; n->q.applied_vel = n->vel;
        } else if (c && sscanf(line, "n %d %d %d %d %n", &a[0], &a[1], &a[2], &a[3], &used) == 4 && c->nnotes < MAX_NOTES) {
            if ((unsigned)a[0] > 65535 / tk || (unsigned)a[1] > 65535 / tk) return -1;
            c->notes[c->nnotes++] = (Note){ (uint16_t)clampi(a[0] * tk, 0, 65535), (uint16_t)clampi(a[1] * tk, 1, 65535), (uint8_t)clampi(a[2], 0, 127), (uint8_t)clampi(a[3], 0, 127) };
            if (line[used]) {
                if (sscanf(line + used, "%d %d %d %d %d %d %c", &a[4], &a[5], &a[6], &a[7], &a[8], &a[9], &extra) != 6 ||
                    a[4] < -MICRO_LIMIT || a[4] > MICRO_LIMIT || (unsigned)a[5] > 100 || a[6] < 1 || a[6] > NOTE_HITS ||
                    (unsigned)a[7] >= NOTE_CONDITIONS || (unsigned)a[8] > 1 || (unsigned)a[9] > 1) return -1;
                Note *n = &c->notes[c->nnotes - 1];
                n->micro = a[4]; n->miss = 100 - a[5]; n->repeats = a[6] - 1;
                n->condition = a[7]; n->accent = a[8]; n->slide = a[9];
            }
        } else return -1;
    }
    if (ferror(f) || !end || !tempo || !tracks || (declared && tracks != (1 << declared) - 1)) return -1;
    for (int t = 0; t < s->track_count; t++) {              /* a sound's name -> its number today */
        Track *tr = &s->tr[t];
        if (tr->engine > ENG_PLUCK) { tr->wave = 0; tr->wsound = 0; memset(tr->wmiss, 0, sizeof tr->wmiss); }
        if (tr->voice == SMP_VOICE && tr->engine != ENG_SAMPLER) tr->voice = 1;
        if (smp_track(tr) && inst[t][0]) { int i = sounds_find(inst[t]); if (i >= 0) tr->wsound = (uint16_t)(i + 1); else snprintf(tr->wmiss, sizeof tr->wmiss, "%s", inst[t]); }
        if (tr->engine > ENG_PLUCK) continue;
        if (place[t] >= 0) snprintf(tr->wmiss, sizeof tr->wmiss, "%s", wave_factory_name(tr->engine <= ENG_PLUCK ? tr->engine : 0, place[t]));
        int i = wave_preset_find(tr->wmiss);
        if (i >= 0) { tr->wsound = (uint16_t)(i + 1); memset(tr->wmiss, 0, sizeof tr->wmiss); }
    }
    for (int t = 0; t < s->track_count; t++)
        for (int preset = 0; preset < SA_PRESETS; preset++)
            for (int k = 0; k < SA_PADS; k++) {
                int slot = s->tr[t].sa_slot[preset][k];
                if (slot && !pr->path[slot - 1][0]) return -1;
            }
    for (int i = 0; i < s->clip_top; i++) {
        Clip *cl = &s->clip[i];
        if (!cl->used) continue;
        if (cl->track >= s->track_count || (cl->sample >= 0 && !pr->path[cl->sample][0])) return -1;
        for (int k = 0; k < cl->ndub; k++) if (!pr->path[cl->dub[k].sample][0]) return -1;
        song_sort_notes(cl);
    }
    return 0;
}

/* A partial/corrupt primary must never displace a good recovery copy. */
static int backup_project(const char *path, const char *replacement) {
    char bak[1300], tmp[1310];
    if (snprintf(bak, sizeof bak, "%s.bak", path) >= (int)sizeof bak) return -1;
    snprintf(tmp, sizeof tmp, "%s.tmp", bak);
    if (D4A_NO_OVERWRITE) console_recover(bak);
    FILE *in = fopen(path, "rb");
    if (!in) return errno == ENOENT ? 0 : -1;
    /* An unchanged quit-time autosave should not consume the recovery point. */
    FILE *fresh = fopen(replacement, "rb");
    if (!fresh) { fclose(in); return -1; }
    char a[4096], b[4096];
    int identical = 1;
    for (;;) {
        size_t n = fread(a, 1, sizeof a, in), m = fread(b, 1, sizeof b, fresh);
        if (n != m || memcmp(a, b, n)) { identical = 0; break; }
        if (!n) break;
    }
    int error = ferror(in) || ferror(fresh);
    if (fclose(fresh) || error || fseek(in, 0, SEEK_SET)) { fclose(in); return -1; }
    if (identical) { fclose(in); return 0; }
    Project *pr = calloc(1, sizeof *pr);
    if (!pr) { fclose(in); return -1; }
    int valid = project_parse(in, pr) == 0;
    free(pr);
    if (ferror(in) || fseek(in, 0, SEEK_SET)) { fclose(in); return -1; }
    if (!valid) { fclose(in); return 0; }
    FILE *out = fopen(tmp, "wb");
    if (!out) { fclose(in); return -1; }
    char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) != 0)
        if (fwrite(buf, 1, n, out) != n) break;
    int failed = ferror(in) || n != 0;
    if (fclose(in) || failed) { fclose(out); remove(tmp); return -1; }
    return finish_project(out, tmp, bak, 0);
}

int song_load(const char *path) {
    if (D4A_NO_OVERWRITE) console_recover(path);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    Project *pr = calloc(1, sizeof *pr);
    int ok = pr && !project_parse(f, pr);
    if (fclose(f) || !ok) { free(pr); return -1; }
    insert_close_for_song();
    cmd_send((Cmd){ CMD_STOP });
    g_ui.live_arm = g_ui.live_writing = 0;
    arrange_reset_cursor();
    audio_lock(); song_lock();
    synth_all_off(1);
    caches_free(); samples_free();
    song_put(&pr->song);
    g_wave_legacy = pr->wave_legacy;
    u_top = u_n = r_top = r_n = u_key = 0;
    if (pr->gen[0]) gen_read(pr->gen); else gen_reset();
    for (int i = 0; i < MAX_SAMPLES; i++) if (pr->path[i][0]) {
        strcpy(g_samples[i].path, pr->path[i]);
        snprintf(g_samples[i].name, sizeof g_samples[i].name, "OFFLINE %.30s", base_name(pr->path[i]));
    }
    song_unlock(); audio_unlock();
    for (int i = 0; i < MAX_SAMPLES; i++) if (pr->path[i][0]) sample_decode(i, pr->path[i]);
    int lost = 0;                             /* a freeze file is gone: the notes are still here, so play them */
    for (int i = 0; i < g_song.clip_top; i++) { Clip *c = &g_song.clip[i]; if (c->used && c->frozen && (c->sample < 0 || !g_samples[c->sample].data)) lost += clip_thaw(i); }
    for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].path[0] && freeze_idle(i)) sample_drop(i);
    if (lost) ui_toast("%d frozen clip%s without audio: playing the notes", lost, lost > 1 ? "s" : "");
    kits_sync(); sounds_sync(1);              /* its drum kits and instruments: it may play or be exported at once */
    free(pr);
    audio_clips_refresh();
    cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });
    return 0;
}

/* ---- export: renders t0..t1 offline (faster than real time, same engine) -----------
 * mix_path: the master as 16-bit WAV (NULL = none).
 * stem_dir: also one 32-bit float WAV per channel that makes a sound (after its
 * EQ / compressor / fader / pan, before the sends and the master), plus the FX A
 * (delay) and FX B (reverb) returns. Before the master volume, compressor and
 * limiter, so they add up to the mix before mastering and never clip. Files are
 * lined up from t0: dropped into another DAW at bar 1 they all sit in place.
 * One pass of the engine writes them all; silent stems are removed. */
void (*g_export_progress)(double frac);

static void wav_header16(FILE *f, long frames) {
    unsigned char h[44];
    uint32_t data = (uint32_t)frames * 4, rate = (uint32_t)g_rate, riff = 36 + data, br = rate * 4;
    memcpy(h, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data", 40);
    memcpy(h + 4, &riff, 4); memcpy(h + 24, &rate, 4); memcpy(h + 28, &br, 4); memcpy(h + 40, &data, 4);
    fseek(f, 0, SEEK_SET); fwrite(h, 1, 44, f);
}
static void wav_header_float(FILE *f, long frames) {   /* WAVE_FORMAT_IEEE_FLOAT, stereo, with the fact chunk */
    unsigned char h[58];
    uint32_t data = (uint32_t)frames * 8, rate = (uint32_t)g_rate, riff = 50 + data, br = rate * 8, fr = (uint32_t)frames;
    memcpy(h, "RIFF\0\0\0\0WAVEfmt \x12\0\0\0\x03\0\x02\0\0\0\0\0\0\0\0\0\x08\0\x20\0\0\0fact\x04\0\0\0\0\0\0\0data", 54);
    memcpy(h + 4, &riff, 4); memcpy(h + 24, &rate, 4); memcpy(h + 28, &br, 4); memcpy(h + 46, &fr, 4); memcpy(h + 54, &data, 4);
    fseek(f, 0, SEEK_SET); fwrite(h, 1, 58, f);
}
static void file_name_safe(char *dst, int n, const char *src) {
    int k = 0;
    for (const char *p = src; *p && k < n - 1; p++) {
        unsigned char c = (unsigned char)*p;
        dst[k++] = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_' ? (char)c : '_';
    }
    while (k > 0 && dst[k - 1] == ' ') k--;
    dst[k] = 0;
    if (!k) snprintf(dst, n, "CHANNEL");
}

#define EXP_BLOCK 1024
static int export_run(const char *mix_path, const char *stem_dir, const uint8_t *mask, int32_t t0, int32_t t1, int tail, int *nstems) {
    enum { NST = MAX_TRACKS + 2 };
    FILE *mf = NULL, *sf[NST] = { 0 };
    float *sb[NST] = { 0 }, peak[NST] = { 0 };
    char spath[NST][1300];
    int ntr = g_song.track_count, fail = 0;
    if (nstems) *nstems = 0;
    if (mix_path && !(mf = fopen(mix_path, "wb"))) return -1;
    if (mf) { unsigned char z[44] = { 0 }; fwrite(z, 1, 44, mf); }
    if (stem_dir) {
        for (int i = 0; i < NST; i++) {
            if (i < MAX_TRACKS && i >= ntr) continue;
            char nm[64];
            if (i < MAX_TRACKS) { char safe[40]; file_name_safe(safe, sizeof safe, g_song.tr[i].name); snprintf(nm, sizeof nm, "%02d %s", i + 1, safe); }
            else snprintf(nm, sizeof nm, i == MAX_TRACKS ? "FX A DELAY" : "FX B REVERB");
            snprintf(spath[i], sizeof spath[i], "%s/%s.wav", stem_dir, nm);
            sb[i] = malloc(sizeof(float) * 2 * EXP_BLOCK);
            sf[i] = sb[i] ? fopen(spath[i], "wb") : NULL;
            if (!sf[i]) { fail = 1; break; }
            unsigned char z[58] = { 0 }; fwrite(z, 1, 58, sf[i]);
        }
    }
    long done = 0;
    if (!fail) {
        audio_lock();
        int met = atomic_load(&g_play.metronome);
        audio_offline_start(t0);
        audio_render_only(mask, -1, NULL);                     /* also: once from t0 to t1, even with the loop on */
        if (stem_dir) audio_stem_taps(sb);
        double spt = 60.0 * g_rate / (g_song.bpm * TPB);
        long total = (long)((t1 - t0) * spt) + tail;
        float buf[2 * EXP_BLOCK]; int16_t pcm[2 * EXP_BLOCK];
        int chunks = 0;
        while (done < total) {
            int n = total - done < EXP_BLOCK ? (int)(total - done) : EXP_BLOCK;
            for (int i = 0; i < NST; i++) if (sb[i]) memset(sb[i], 0, sizeof(float) * 2 * n);
            audio_render(buf, n);
            if (mf) {
                for (int i = 0; i < 2 * n; i++) { float v = buf[i]; v = v > 1 ? 1 : v < -1 ? -1 : v; pcm[i] = (int16_t)lrintf(v * 32767); }
                if (fwrite(pcm, 2, 2 * n, mf) != (size_t)(2 * n)) fail = 1;
            }
            for (int i = 0; i < NST; i++) if (sf[i]) {
                for (int k = 0; k < 2 * n; k++) { float a = fabsf(sb[i][k]); if (a > peak[i]) peak[i] = a; }
                if (fwrite(sb[i], sizeof(float), 2 * n, sf[i]) != (size_t)(2 * n)) fail = 1;
            }
            done += n;
            if (fail) break;
            if (g_export_progress && (++chunks & 63) == 0) g_export_progress((double)done / total);
        }
        audio_offline_end(met);
        audio_unlock();
    }
    if (mf) { wav_header16(mf, done); if (fclose(mf) != 0) fail = 1; }
    for (int i = 0; i < NST; i++) {
        if (sf[i]) {
            wav_header_float(sf[i], done);
            if (fclose(sf[i]) != 0) fail = 1;
            if (peak[i] < 1e-5f) remove(spath[i]);              /* silent (or muted): no file */
            else if (nstems) (*nstems)++;
        }
        free(sb[i]);
    }
    return fail ? -1 : 0;
}
int export_render(const char *mix_path, const char *stem_dir, int32_t t0, int32_t t1, int *nstems) { return export_run(mix_path, stem_dir, NULL, t0, t1, g_rate * 2, nstems); }   /* + 2 s for tails */
int export_region(const char *path, const uint8_t *mask, int32_t t0, int32_t t1, int tail) { return export_run(path, NULL, mask, t0, t1, tail, NULL); }
int song_render(const uint8_t *mask, int32_t t0, int32_t t1, int dry_track, int tail, float **out, int *frames) {
    double len = (t1 - t0) * (60.0 * g_rate / (g_song.bpm * TPB));
    *out = NULL; *frames = 0;
    if (len < 1 || len > (double)g_rate * SAMPLE_MAX_SEC) return -1;
    int body = (int)ceil(len), total = body + tail, done = 0, last = 0;
    float *o = calloc((size_t)total * 2, sizeof(float)), mix[2 * EXP_BLOCK], peak = 0;
    if (!o) return -1;
    audio_lock();
    int met = atomic_load(&g_play.metronome);
    audio_offline_start(t0);
    for (int chunks = 0; done < total; ) {
        int n = total - done < EXP_BLOCK ? total - done : EXP_BLOCK;
        audio_render_only(mask, dry_track, dry_track < 0 ? NULL : o + 2 * (size_t)done);
        audio_render(mix, n);
        if (dry_track < 0) memcpy(o + 2 * (size_t)done, mix, sizeof(float) * 2 * n);
        for (int i = 0; i < 2 * n; i++) { float a = fabsf(o[2 * (size_t)done + i]); if (a > peak) peak = a; if (a > 1e-4f) last = done + i / 2 + 1; }
        done += n;
        if (done >= body && done - last > g_rate) break;       /* a second of silence after the end: nothing more comes */
        if (g_export_progress && (++chunks & 63) == 0) g_export_progress((double)done / total);
    }
    audio_offline_end(met);
    audio_unlock();
    if (peak < 1e-4f) { free(o); return -2; }
    *frames = last > body ? last : body;
    if (tail && *frames == total) for (int i = 0, f = g_rate / 50; i < f && i < tail; i++) { float g = (float)i / f; o[2 * (size_t)(total - 1 - i)] *= g; o[2 * (size_t)(total - 1 - i) + 1] *= g; }
    *out = o;
    return 0;
}
int export_wav(const char *path, int32_t t0, int32_t t1) { return export_render(path, NULL, t0, t1, NULL); }