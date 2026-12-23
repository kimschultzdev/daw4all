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
#include <math.h>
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
static const PickItem PAR_FILTER_ITEMS[] = { { "CUTOFF", P_M5 }, { "RESONANCE", P_M6 }, { "FILTER DECAY", P_FDEC }, { "VEL > FILTER", P_VELF }, { "KEY TRACK", P_FKEY } };
static const PickItem PAR_ENV_ITEMS[] = { { "ENV AMOUNT", P_M7 }, { "ATTACK", P_ATK }, { "DECAY", P_DEC },
                                          { "SUSTAIN", P_SUS }, { "RELEASE", P_REL }, { "AMP DEPTH", P_ADEPTH } };
static const PickItem PAR_OSC_ITEMS[] = { { "LEVEL 1", P_LEVEL1 }, { "LEVEL 2", P_LEVEL2 },
                                          { "DETUNE", P_DETUNE }, { "DRIVE", P_DRIVE }, { "NOISE", P_NOISE },
                                          { "OSC 2 PITCH", P_PITCH2 }, { "SUB", P_SUB }, { "WIDTH", P_WIDTH } };
static const PickItem PAR_LFO_ITEMS[] = { { "LFO RATE", P_LFO_RATE }, { "LFO AMOUNT", P_LFO_AMT }, { "LFO DEST", P_LFO_DEST },
                                          { "LFO2 RATE", P_LFO2_RATE }, { "LFO2 AMT", P_LFO2_AMT }, { "LFO2 DEST", P_LFO2_DEST }, { "LFO2 SHAPE", P_LFO2_SHAPE }, { "LFO SHAPE", P_LFO_SHAPE } };
static const PickItem PAR_FENV_ITEMS[] = { { "F.ATTACK", P_FATK }, { "F.DECAY", P_FDCY }, { "F.SUSTAIN", P_FSUS }, { "F.RELEASE", P_FREL }, { "F.CURVE", P_FCURVE } };
static const PickItem PAR_VOICE_ITEMS[] = { { "UNISON", P_M8 } };
static const PickItem PAR_MIX_ITEMS[] = { { "VOLUME", P_VOL }, { "PAN", P_PAN }, { "SEND A", P_SENDA },
                                          { "SEND B", P_SENDB }, { "EQ LOW", P_EQLO }, { "EQ HIGH", P_EQHI },
                                          { "COMP", P_COMP }, { "EQ MID", P_EQMID }, { "DUCK", P_DUCK } };
const PickCat g_param_pick[PARAM_PICK_CAT_N] = {
    { "WAVETABLE", PAR_WT_ITEMS, 4 }, { "FILTER", PAR_FILTER_ITEMS, 5 },
    { "ENVELOPE", PAR_ENV_ITEMS, 6 }, { "OSCILLATOR", PAR_OSC_ITEMS, 8 },
    { "LFO", PAR_LFO_ITEMS, 8 }, { "VOICE", PAR_VOICE_ITEMS, 1 },
    { "MIXER", PAR_MIX_ITEMS, 9 },
    { "FILTER ENV", PAR_FENV_ITEMS, 5 }, { "LFO 2", PAR_LFO_ITEMS + 3, 4 }
};

const char *MARK_NAME[NMARKNAME] = { "INTRO", "VERSE", "PRE", "CHORUS", "BREAK", "DROP", "BRIDGE", "OUTRO", "END" };

const char *PARAM_NAME[NPARAMS] = {
    "WAVE 1", "POSITION 1", "WAVE 2", "POSITION 2", "CUTOFF", "RESONANCE", "ENV AMOUNT", "UNISON",
    "LEVEL 1", "LEVEL 2", "DETUNE", "DRIVE", "LFO RATE", "LFO AMOUNT", "LFO DEST", "NOISE",
    "ATTACK", "DECAY", "SUSTAIN", "RELEASE",
    "VOLUME", "PAN", "SEND A", "SEND B", "EQ LOW", "EQ HIGH", "COMP",
    "OSC 2 PITCH", "FILTER DECAY", "VEL > FILTER", "SUB", "WIDTH", "EQ MID", "DUCK",
    "F.ATTACK", "F.DECAY", "F.SUSTAIN", "F.RELEASE", "LFO2 RATE", "LFO2 AMT", "LFO2 DEST", "LFO2 SHAPE", "LFO SHAPE",
    "KEY TRACK", "AMP DEPTH", "F. CURVE" };

const char *track_param(int t, int k) {
    if ((unsigned)k >= NPARAMS) return "?";
    if (k < 8 && g_song.tr[t].engine == ENG_SA) return sa_macros[k];
    return PARAM_NAME[k];
}
const PickCat *matrix_categories(int kind, int *n) {
    static const PickItem macros[] = {
        {"TUNE",P_M1},{"START",P_M2},{"LENGTH",P_M3},{"REVERSE",P_M4},
        {"TONE",P_M5},{"GAIN",P_M6},{"VELOCITY",P_M7},{"MODE",P_M8}
    };
    static const PickCat sa[] = {
        {"SAMPLE4ALL",macros,8}, {"ENVELOPE",PAR_ENV_ITEMS+1,4},
        {"LFO",PAR_LFO_ITEMS,1}, {"MIXER",PAR_MIX_ITEMS,7}
    };
    if (kind == 1) { *n = MOD_PICK_CAT_N; return g_mod_pick; }
    if (g_song.tr[g_ui.track].engine == ENG_SA) { *n = sizeof sa / sizeof *sa; return sa; }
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
void track_set_engine(int t, int e, int preset) {
    Track *tr = &g_song.tr[t];
    tr->engine = (uint8_t)e; tr->preset = (uint8_t)preset;
    preset_apply(tr, e, preset);
    tr->stick_p[0] = (uint8_t)plugin_stick(e, 0); tr->stick_p[1] = (uint8_t)plugin_stick(e, 1);
}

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
        if (c->used) continue;
        memset(c, 0, sizeof *c);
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
    for (int i = 0; i < MAX_CLIPS; i++) if (g_song.clip[i].used && g_song.clip[i].start + g_song.clip[i].len > end) end = g_song.clip[i].start + g_song.clip[i].len;
    return end;
}
int clip_at(int track, int32_t tick) {
    for (int i = 0; i < MAX_CLIPS; i++) {
        const Clip *c = &g_song.clip[i];
        if (c->used && c->track == track && tick >= c->start && tick < c->start + c->len) return i;
    }
    return -1;
}
int clip_in_bar_range(int track, int32_t t0, int32_t t1) {
    for (int i = 0; i < MAX_CLIPS; i++) {
        const Clip *c = &g_song.clip[i];
        if (c->used && c->track == track && c->start < t1 && c->start + c->len > t0) return i;
    }
    return -1;
}

static void track_defaults(int t, const char *name, int engine, int preset) {
    Track *tr = &g_song.tr[t];
    memset(tr, 0, sizeof *tr);
    snprintf(tr->name, sizeof tr->name, "%s", name);
    track_set_engine(t, engine, preset);
    tr->p[P_VOL] = 80;   /* 1.25: -4 dB headroom by default */ tr->p[P_PAN] = 64; tr->p[P_SENDA] = 0; tr->p[P_SENDB] = 18;
    tr->p[P_EQLO] = 64; tr->p[P_EQHI] = 64; tr->p[P_EQMID] = 64;
    tr->p[P_FKEY] = 64; tr->p[P_ADEPTH] = 127; tr->p[P_FCURVE] = 64;
}

int song_add_track(void) {
    song_lock();
    if (g_song.track_count >= MAX_TRACKS) { song_unlock(); return -1; }
    int t = g_song.track_count++;
    track_defaults(t, "TRACK", ENG_SYNTH, 0);
    snprintf(g_song.tr[t].name, sizeof g_song.tr[t].name, "TRACK %d", t + 1);
    song_unlock();
    return t;
}

int song_delete_track(int t) {
    if (t < 0 || t >= g_song.track_count || g_song.track_count <= 1) return -1;
    audio_lock();
    song_lock();
    for (int i = 0; i < MAX_CLIPS; i++) {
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
    for (int i = 0; i < MAX_CLIPS; i++) {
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

void song_new(void) {
    audio_lock();
    song_lock();
    synth_all_off(1);
    caches_free(); samples_free();
    memset(&g_song, 0, sizeof g_song);
    snprintf(g_song.name, sizeof g_song.name, "SONG");
    g_song.bpm = 124; g_song.key = 9; g_song.scale = 0;
    g_song.loop_start = 0; g_song.loop_len = 4 * BAR_TICKS;
    g_song.master_vol = 100; g_song.dly_time = 40; g_song.dly_fb = 50; g_song.rev_size = 80; g_song.rev_damp = 60; g_song.comp = 30;
    g_song.ret_a = 100; g_song.ret_b = 100;
    static const struct { const char *n; int e, p; } T[MAX_TRACKS] = {
        { "SUB", ENG_BASS, 0 }, { "BASS", ENG_BASS, 5 }, { "LEAD", ENG_LEAD, 0 }, { "PAD", ENG_PAD, 0 },
        { "PLUCK", ENG_PLUCK, 0 }, { "KEYS", ENG_KEYS, 0 }, { "SYNTH", ENG_SYNTH, 6 }, { "AUDIO", ENG_SAMPLER, 0 },
        { "TRACK 9", ENG_SYNTH, 0 }, { "TRACK 10", ENG_SYNTH, 0 }, { "TRACK 11", ENG_SYNTH, 0 }, { "TRACK 12", ENG_SYNTH, 0 },
        { "TRACK 13", ENG_SYNTH, 0 }, { "TRACK 14", ENG_SYNTH, 0 }, { "TRACK 15", ENG_SYNTH, 0 }, { "TRACK 16", ENG_SYNTH, 0 },
    };
    for (int t = 0; t < MAX_TRACKS; t++) track_defaults(t, T[t].n, T[t].e, T[t].p);
    g_song.track_count = 4;                 /* a new song starts with four channels */
    song_unlock();
    audio_unlock();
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
}

/* ---- undo --------------------------------------------------------------------- */
#define UNDO_N 64                      /* steps each way: 2 x 64 x ~277 KB = ~34 MB */
static Song *g_undo, *g_redo;
static int u_top, u_n, r_top, r_n;
static int u_key; static double u_t;
void undo_init(void) {
    g_undo = malloc(sizeof(Song) * UNDO_N);
    g_redo = malloc(sizeof(Song) * UNDO_N);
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
    for (int i = 0; i < MAX_CLIPS; i++) {
        const Clip *x = &a->clip[i], *y = &b->clip[i];
        int k = 0;
        if (x->used != y->used) k = y->used ? 1 : 2;
        else if (!x->used) continue;
        else if (x->start != y->start || x->len != y->len || x->track != y->track || x->region_start != y->region_start) k = 3;
        else if (x->nnotes != y->nnotes || memcmp(x->notes, y->notes, sizeof(Note) * x->nnotes)) k = 4;
        else if (memcmp(x->lane, y->lane, sizeof x->lane) || memcmp(x->lane_param, y->lane_param, sizeof x->lane_param)) k = 5;
        else if (memcmp(&x->ed, &y->ed, sizeof x->ed) || x->link != y->link || x->sample != y->sample) k = 6;
        if (!k) continue;
        if (!nc++) { first = i; kind = k; }
    }
    if (nc) {
        static const char *K[] = { "", "CLIP ADDED", "CLIP DELETED", "CLIP MOVED", "NOTES", "LANE", "CLIP EDIT" };
        const Clip *c = b->clip[first].used ? &b->clip[first] : &a->clip[first];
        if (nc > 1) snprintf(o, n, "%s +%d CLIPS", K[kind], nc - 1);
        else snprintf(o, n, "%s  %s", K[kind], tname(b, c->track));
        return;
    }
    for (int t = 0; t < MAX_TRACKS; t++) {
        const Track *x = &a->tr[t], *y = &b->tr[t];
        if (x->engine != y->engine || x->preset != y->preset) { snprintf(o, n, "INSTRUMENT  %s", tname(b, t)); return; }
        for (int k = 0; k < NPARAMS; k++) if (x->p[k] != y->p[k]) { snprintf(o, n, "%s  %s", PARAM_NAME[k], tname(b, t)); return; }
        if (memcmp(&x->env, &y->env, sizeof x->env)) { snprintf(o, n, "AUTOMATION  %s", tname(b, t)); return; }
        if (memcmp(x->mod, y->mod, sizeof x->mod)) { snprintf(o, n, "MATRIX  %s", tname(b, t)); return; }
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
    if (!redo) {
        const Song *before = &g_undo[(u_top + UNDO_N - 1 - k) % UNDO_N];
        const Song *after = k ? &g_undo[(u_top + UNDO_N - k) % UNDO_N] : &g_song;
        song_diff(before, after, o, n);
    } else {
        const Song *after = &g_redo[(r_top + UNDO_N - 1 - k) % UNDO_N];
        const Song *before = k ? &g_redo[(r_top + UNDO_N - k) % UNDO_N] : &g_song;
        song_diff(before, after, o, n);
    }
    return 1;
}
void undo_push(int key) {
    if (!g_undo) return;
    double t = now_seconds();
    if (key && key == u_key && t - u_t < 0.6) { u_t = t; return; }   /* a held button = one step */
    u_key = key; u_t = t;
    memcpy(&g_undo[u_top], &g_song, sizeof g_song);
    u_top = (u_top + 1) % UNDO_N; if (u_n < UNDO_N) u_n++;
    r_n = 0;
}
static int swap_in(Song *from_stack, int *top, int *n, Song *to_stack, int *ttop, int *tn) {
    if (!*n) return 0;
    memcpy(&to_stack[*ttop], &g_song, sizeof g_song);
    *ttop = (*ttop + 1) % UNDO_N; if (*tn < UNDO_N) (*tn)++;
    *top = (*top + UNDO_N - 1) % UNDO_N; (*n)--;
    song_lock();
    memcpy(&g_song, &from_stack[*top], sizeof g_song);
    song_unlock();
    u_key = 0;
    audio_clips_refresh();
    cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });
    return 1;
}
int undo(void) { return g_undo && swap_in(g_undo, &u_top, &u_n, g_redo, &r_top, &r_n); }
int redo(void) { return g_redo && swap_in(g_redo, &r_top, &r_n, g_undo, &u_top, &u_n); }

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

static int pool_slot(const char *path) {
    for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data && !strcmp(g_samples[i].path, path)) return i;
    for (int i = 0; i < MAX_SAMPLES; i++) if (!g_samples[i].data) return i;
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
int sample_load(const char *path) {
    if (strlen(path) >= sizeof g_samples[0].path) { ui_toast("Sample path too long"); return -1; }
    int i = pool_slot(path);
    if (i < 0) { ui_toast("Sample pool full (%d)", MAX_SAMPLES); return -1; }
    if (g_samples[i].data && !strcmp(g_samples[i].path, path)) return i;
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

static uint32_t edit_key(const Clip *c) {
    uint32_t h = 2166136261u;
    const unsigned char *p = (const unsigned char *)&c->ed;
    for (size_t i = 0; i < sizeof c->ed; i++) h = (h ^ p[i]) * 16777619u;
    h = (h ^ (uint32_t)c->sample) * 16777619u;
    if (c->sample >= 0 && c->sample < MAX_SAMPLES) h = (h ^ (uint32_t)(uintptr_t)g_samples[c->sample].data) * 16777619u;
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
    for (int i = 0; i < n; i++) {
        float k = g;
        if (i < fi) k *= (float)i / fi;
        if (n - 1 - i < fo) k *= (float)(n - 1 - i) / fo;
        buf[2 * i] *= k; buf[2 * i + 1] *= k;
    }
    int np; uint8_t *pk = make_peaks(buf, n, &np);
    audio_lock();
    float *old = cc->data; uint8_t *oldp = cc->peaks;
    cc->data = buf; cc->frames = n; cc->key = key; cc->peaks = pk; cc->npeaks = np;
    audio_unlock();
    free(old); free(oldp);
}
void audio_clips_refresh(void) { for (int i = 0; i < MAX_CLIPS; i++) if (g_song.clip[i].used && g_song.clip[i].kind == CLIP_AUDIO) audio_clip_render(i); else if (g_cache[i].data) audio_clip_render(i); }

void audio_clip_normalise(int ci) {          /* sets GAIN so the trimmed peak is -0.5 dB */
    Clip *c = &g_song.clip[ci];
    if (c->kind != CLIP_AUDIO || c->sample < 0 || !g_samples[c->sample].data) return;
    const Sample *s = &g_samples[c->sample];
    int a = (int)(c->ed.start * s->frames), b = (int)(c->ed.end * s->frames);
    float pk = 0;
    for (int i = 2 * a; i < 2 * b; i++) { float v = fabsf(s->data[i]); if (v > pk) pk = v; }
    if (pk > 1e-5f) c->ed.gain_db = roundf(20 * log10f(0.944f / pk) * 10) / 10;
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
        if (t < 0 || (e->n && t <= e->pt[e->n - 1].t)) continue;   /* keep them sorted and unique */
        e->pt[e->n++] = (EnvPoint){ (int32_t)(t * tk), (uint8_t)clampi((int)v, 0, 127) };
    }
}

int song_save(const char *path) {
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    const Song *s = &g_song;
    fprintf(f, "daw4all 1.2\nname %s\nbpm %.3f\nkey %d %d\nloop %d %d %d\ntracks %d\n", s->name, s->bpm, s->key, s->scale, s->loop_start, s->loop_len, s->loop_on, s->track_count);
    fprintf(f, "master %d %d %d %d %d %d %d %d %d\n", s->master_vol, s->dly_time, s->dly_fb, s->rev_size, s->rev_damp, s->comp, s->rec_src, s->ret_a, s->ret_b);
    if (s->swing > 50) fprintf(f, "swing %d\n", s->swing);
    if (s->duck_src) fprintf(f, "duck %d\n", s->duck_src);
    for (int m = 0; m < s->mark_n && m < MAX_MARKS; m++) fprintf(f, "mark %d %d\n", s->mark_t[m], s->mark_name[m]);
    if (s->menv.n) env_write(f, "menv", -1, &s->menv);
    for (int t = 0; t < s->track_count; t++) {
        const Track *tr = &s->tr[t];
        fprintf(f, "track %d %d %d %d %d %d %d %s\ntp %d", t, tr->engine, tr->preset, tr->mute, tr->solo, tr->stick_p[0], tr->stick_p[1], tr->name, t);
        int nparams = NPARAMS;
        if (!tr->p[P_LFO2_DEST] && !tr->p[P_LFO2_SHAPE] && !tr->p[P_LFO_SHAPE] &&
            tr->p[P_FKEY] == 64 && tr->p[P_ADEPTH] == 127 && tr->p[P_FCURVE] == 64) nparams = P_LFO2_DEST;
        for (int k = 0; k < nparams; k++) fprintf(f, " %d", tr->p[k]);
        fprintf(f, "\nmods %d", t);
        for (int m = 0; m < MAX_MODS; m++) fprintf(f, " %d %d %d", tr->mod[m].src, tr->mod[m].dst, tr->mod[m].amount);
        fprintf(f, "\narm %d %d %d", t, tr->armed, tr->auto_write);
        fprintf(f, "\ngen %d %d %d %d %d", t, tr->gen, tr->gen_part, tr->wpre, tr->gen_octave);
        fputc('\n', f);
        if (tr->swing) fprintf(f, "chswing %d %d\n", t, tr->swing);
        if (tr->env.n) env_write(f, "env", t, &tr->env);
        for (int p = 0; p < SA_PRESETS; p++)
            for (int k = 0; k < SA_PADS; k++)
                if (tr->sa_slot[p][k])
                    fprintf(f, "sample4all %d %d %d %d\n", t, p, k, tr->sa_slot[p][k] - 1);
        for (int k = 0; k < SA_PADS; k++)
            for (int q = 0; q < SA_PP; q++)
                if (tr->sa_pp[k][q]) fprintf(f, "sapad %d %d %d %d\n", t, k, q, tr->sa_pp[k][q] - 1);
    }
    for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) fprintf(f, "sample %d %s\n", i, g_samples[i].path);
    for (int i = 0; i < MAX_CLIPS; i++) {
        const Clip *c = &s->clip[i];
        if (!c->used) continue;
        fprintf(f, "clip %d %d %d %d %d %d\n", i, c->track, c->kind, c->start, c->len, c->sample);
        if (c->kind == CLIP_MIDI && c->source_len > c->len)
            fprintf(f, "source %d %d\n", i, c->source_len);
        if (c->kind == CLIP_MIDI && c->region_start > 0)
            fprintf(f, "region %d %d %d\n", i, c->region_start, c->len);
        if (c->link) fprintf(f, "link %d\n", c->link);
        const AudioEdit *e = &c->ed;
        fprintf(f, "ed %.5f %.5f %.2f %.4f %.4f %d %d %d %d %.4f\n", e->start, e->end, e->gain_db, e->fade_in, e->fade_out, e->semis, e->cents, e->keylock, e->reverse, e->stretch);
        fprintf(f, "lanes %d %d\n", c->lane_param[0], c->lane_param[1]);
        for (int l = 0; l < NLANES; l++) {
            int last = -1;
            for (int k = 0; k < MAX_STEPS; k++) if (c->lane[l][k] != LANE_EMPTY) last = k;
            if (last < 0) continue;
            fprintf(f, "lane %d ", l);
            for (int k = 0; k <= last; k++) fprintf(f, "%02x", c->lane[l][k]);
            fputc('\n', f);
        }
        for (int k = 0; k < c->nnotes; k++) fprintf(f, "n %d %d %d %d\n", c->notes[k].t, c->notes[k].len, c->notes[k].pitch, c->notes[k].vel);
    }
    gen_write(f);
    fprintf(f, "end\n");
    fflush(f);
#ifndef _WIN32
    fsync(fileno(f));                    /* the file must be on the card before it replaces the old one */
#endif
    if (fclose(f) != 0) return -1;
    if (D4A_CONSOLE) return console_replace(tmp, path);
    return rename(tmp, path) == 0 ? 0 : -1;
}

int song_load(const char *path) {
    if (D4A_CONSOLE) console_recover(path);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    static char line[40000];   /* the gen4all line (seq4all patterns) is long */
    int fmaj = 0, fmin = 0;
    if (!fgets(line, sizeof line, f) || sscanf(line, "daw4all %d.%d", &fmaj, &fmin) != 2 || fmaj != 1 || fmin < 1) { fclose(f); return -1; }
    if (fmin > 2) d4a_log("song: %s is from a newer daw4all (format 1.%d); loading what this version knows", path, fmin);
    const int tk = fmin == 1 ? TPB / FILE1_TPB : 1;   /* old files count 24 ticks per beat */
    song_new();
    g_song.track_count = 8;                 /* old files have up to eight tracks; "tracks N" overrides */
    audio_lock(); song_lock();
    for (int i = 0; i < MAX_CLIPS; i++) g_song.clip[i].used = 0;
    Clip *c = NULL;
    int remap[MAX_SAMPLES]; for (int i = 0; i < MAX_SAMPLES; i++) remap[i] = -1;
    char spath[MAX_SAMPLES][256]; int sidx[MAX_SAMPLES], ns = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        int a[24]; float x[10]; static char str[1200];
        Song *s = &g_song;
        if (sscanf(line, "name %31[^\n]", str) == 1) snprintf(s->name, sizeof s->name, "%s", str);
        else if (sscanf(line, "bpm %f", &x[0]) == 1) s->bpm = x[0];
        else if (sscanf(line, "key %d %d", &a[0], &a[1]) == 2) { s->key = a[0]; s->scale = a[1]; }
        else if (sscanf(line, "loop %d %d %d", &a[0], &a[1], &a[2]) == 3) { s->loop_start = a[0] * tk; s->loop_len = a[1] * tk; s->loop_on = a[2]; }
        else if (sscanf(line, "tracks %d", &a[0]) == 1) { s->track_count = (uint8_t)clampi(a[0], 1, MAX_TRACKS); }
        else if (sscanf(line, "swing %d", &a[0]) == 1) { s->swing = (uint8_t)clampi(a[0], 50, 75); }
        else if (sscanf(line, "duck %d", &a[0]) == 1) { s->duck_src = (uint8_t)clampi(a[0], 0, MAX_TRACKS); }
        else if (sscanf(line, "mark %d %d", &a[0], &a[1]) == 2) {
            if (s->mark_n < MAX_MARKS && a[0] >= 0) { s->mark_t[s->mark_n] = a[0] * tk; s->mark_name[s->mark_n] = (uint8_t)clampi(a[1], 0, NMARKNAME - 1); s->mark_n++; }
        }
        else if (!strncmp(line, "env ", 4)) { char *q; long t = strtol(line + 4, &q, 10); if (t >= 0 && t < MAX_TRACKS) env_read(q, &s->tr[t].env, NPARAMS, tk); }
        else if (!strncmp(line, "menv ", 5)) env_read(line + 5, &s->menv, NMENV, tk);
        else if (c && sscanf(line, "link %d", &a[0]) == 1) c->link = (uint8_t)clampi(a[0], 0, 255);
        else if (sscanf(line, "chswing %d %d", &a[0], &a[1]) == 2) { if ((unsigned)a[0] < MAX_TRACKS) s->tr[a[0]].swing = (uint8_t)(a[1] ? clampi(a[1], 50, 75) : 0); }
        else if (sscanf(line, "track %d %d %d %d %d %d %d %11s", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6], str) == 8 && a[0] >= 0 && a[0] < MAX_TRACKS) {
            Track *tr = &s->tr[a[0]];
            if (a[0] >= s->track_count) s->track_count = (uint8_t)(a[0] + 1);
            tr->engine = a[1] >= 0 && a[1] < NENGINES ? a[1] : 0;
            tr->preset = tr->engine == ENG_SA ? clampi(a[2], 0, SA_PRESETS-1) : a[2]; tr->mute = a[3]; tr->solo = a[4];
            tr->stick_p[0] = a[5]; tr->stick_p[1] = a[6]; snprintf(tr->name, sizeof tr->name, "%s", str);
        }
        else if ((a[9] = sscanf(line, "master %d %d %d %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6], &a[7], &a[8])) >= 6) {
            s->master_vol = a[0]; s->dly_time = a[1]; s->dly_fb = a[2]; s->rev_size = a[3]; s->rev_damp = a[4]; s->comp = a[5]; s->rec_src = a[6] < 3 ? a[6] : 0;
            if (a[9] >= 9) { s->ret_a = a[7]; s->ret_b = a[8]; }
        } else if (!strncmp(line, "tp ", 3)) {
            char *p = line + 3; int t = (int)strtol(p, &p, 10);
            if (t < 0 || t >= MAX_TRACKS) continue;
            int got = 0;
            for (int k = 0; k < NPARAMS; k++) { char *q = p; long v = strtol(p, &p, 10); if (p != q) { s->tr[t].p[k] = (uint8_t)clampi((int)v, 0, 127); got = k + 1; } }
            if (got <= P_EQMID) s->tr[t].p[P_EQMID] = 64;   /* before 1.25: no mid band = flat */
        } else if (!strncmp(line, "mods ", 5)) {
            char *p = line + 5; int t = (int)strtol(p, &p, 10);
            if (t < 0 || t >= MAX_TRACKS) continue;
            for (int m = 0; m < MAX_MODS; m++) {
                int src = (int)strtol(p, &p, 10), dst = (int)strtol(p, &p, 10), amt = (int)strtol(p, &p, 10);
                s->tr[t].mod[m].src = (uint8_t)(src < 0 || src >= NMODSRC ? 0 : src);
                s->tr[t].mod[m].dst = (uint8_t)(dst < 0 || dst >= NPARAMS ? 0 : dst);
                s->tr[t].mod[m].amount = (int8_t)(amt < -127 ? -127 : amt > 127 ? 127 : amt);
            }
        } else if (!strncmp(line, "arm ", 4)) {
            char *p = line + 4; int t = (int)strtol(p, &p, 10);
            if (t >= 0 && t < MAX_TRACKS) {
                int ar = (int)strtol(p, &p, 10), aw = (int)strtol(p, &p, 10);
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
                s->tr[t].wpre = (uint8_t)clampi(wp, 0, 255);
                s->tr[t].gen_octave = (int8_t)(q == p ? 0 : clampi(go, -4, 4));
            }
        } else if (!strncmp(line, "gen4all ", 8)) {
            gen_read(line + 8);
        } else if (!strncmp(line, "fm ", 3)) {
            /* old song format: ignored */
        } else if (sscanf(line, "sample4all %d %d %d %d", &a[0], &a[1], &a[2], &a[3]) == 4) {
            if ((unsigned)a[0] < MAX_TRACKS && (unsigned)a[1] < SA_PRESETS &&
                (unsigned)a[2] < SA_PADS && (unsigned)a[3] < MAX_SAMPLES)
                s->tr[a[0]].sa_slot[a[1]][a[2]] = (uint8_t)(a[3]+1);
        } else if (sscanf(line, "sapad %d %d %d %d", &a[0], &a[1], &a[2], &a[3]) == 4) {
            if ((unsigned)a[0] < MAX_TRACKS && (unsigned)a[1] < SA_PADS && (unsigned)a[2] < SA_PP && (unsigned)a[3] < 128)
                s->tr[a[0]].sa_pp[a[1]][a[2]] = (uint8_t)(a[3] + 1);
        } else if (sscanf(line, "sample %d %255[^\n]", &a[0], str) == 2 && ns < MAX_SAMPLES) {
            sidx[ns] = a[0]; snprintf(spath[ns], 256, "%s", str); ns++;
        } else if (sscanf(line, "clip %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6 && a[0] >= 0 && a[0] < MAX_CLIPS) {
            c = &s->clip[a[0]];
            memset(c, 0, sizeof *c);
            c->used = 1; c->track = a[1] % MAX_TRACKS; c->kind = a[2]; c->start = a[3] * tk; c->len = a[4] * tk; c->source_len = c->len; c->sample = (int16_t)a[5];
            memset(c->lane, LANE_EMPTY, sizeof c->lane);
            c->ed.end = 1; c->ed.stretch = 1;
        } else if (sscanf(line, "source %d %d", &a[0], &a[1]) == 2 &&
                   a[0] >= 0 && a[0] < MAX_CLIPS && g_song.clip[a[0]].used) {
            g_song.clip[a[0]].source_len = clampi(a[1] * tk, g_song.clip[a[0]].len, 65535);
            c = &g_song.clip[a[0]];
        } else if (sscanf(line, "region %d %d %d", &a[0], &a[1], &a[2]) == 3 &&
                   a[0] >= 0 && a[0] < MAX_CLIPS && g_song.clip[a[0]].used) {
            c = &g_song.clip[a[0]];
            if (c->kind == CLIP_MIDI) {
                c->region_start = clampi(a[1] * tk, 0, 65535);
                if (a[2] > 0) c->len = clampi(a[2] * tk, 1, MAX_CLIP_BARS * BAR_TICKS);
            }
        } else if (c && sscanf(line, "ed %f %f %f %f %f %d %d %d %d %f", &x[0], &x[1], &x[2], &x[3], &x[4], &a[0], &a[1], &a[2], &a[3], &x[5]) == 10) {
            c->ed = (AudioEdit){ x[0], x[1], x[2], x[3], x[4], (int8_t)a[0], (int8_t)a[1], (uint8_t)a[2], (uint8_t)a[3], x[5] };
        } else if (c && sscanf(line, "lanes %d %d", &a[0], &a[1]) == 2) { c->lane_param[0] = a[0]; c->lane_param[1] = a[1]; }
        else if (c && sscanf(line, "lane %d %1190s", &a[0], str) == 2 && a[0] >= 0 && a[0] < NLANES) {
            for (int k = 0; k < MAX_STEPS && str[2 * k] && str[2 * k + 1]; k++) { unsigned v; sscanf(str + 2 * k, "%2x", &v); c->lane[a[0]][k] = (uint8_t)v; }
        } else if (c && sscanf(line, "n %d %d %d %d", &a[0], &a[1], &a[2], &a[3]) == 4 && c->nnotes < MAX_NOTES)
            c->notes[c->nnotes++] = (Note){ (uint16_t)clampi(a[0] * tk, 0, 65535), (uint16_t)clampi(a[1] * tk, 1, 65535), (uint8_t)clampi(a[2], 0, 127), (uint8_t)clampi(a[3], 0, 127) };
    }
    fclose(f);
    for (int i = 0; i < MAX_CLIPS; i++) if (g_song.clip[i].used) song_sort_notes(&g_song.clip[i]);
    song_unlock(); audio_unlock();
    /* samples: load, then point the clips at the slots they landed in */
    for (int k = 0; k < ns; k++) { int got = sample_load(spath[k]); if (sidx[k] >= 0 && sidx[k] < MAX_SAMPLES) remap[sidx[k]] = got; }
    song_lock();
    int missing = 0;
    for (int t = 0; t < g_song.track_count; t++)
        for (int p = 0; p < SA_PRESETS; p++)
            for (int k = 0; k < SA_PADS; k++) {
                uint8_t *slot = &g_song.tr[t].sa_slot[p][k];
                if (*slot) {
                    *slot = (uint8_t)(remap[*slot-1]+1);
                    if (!*slot) missing++;
                }
            }
    if (missing) d4a_log("sample4all: %d missing assignments, using factory sounds", missing);
    for (int i = 0; i < MAX_CLIPS; i++) {
        Clip *cl = &g_song.clip[i];
        if (cl->used && cl->kind == CLIP_AUDIO) cl->sample = cl->sample >= 0 && cl->sample < MAX_SAMPLES ? (int16_t)remap[cl->sample] : -1;
    }
    song_unlock();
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
int export_render(const char *mix_path, const char *stem_dir, int32_t t0, int32_t t1, int *nstems) {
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
        if (stem_dir) audio_stem_taps(sb);
        double spt = 60.0 * g_rate / (g_song.bpm * TPB);
        long total = (long)((t1 - t0) * spt) + g_rate * 2;     /* + 2 s for tails */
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
int export_wav(const char *path, int32_t t0, int32_t t1) { return export_render(path, NULL, t0, t1, NULL); }
