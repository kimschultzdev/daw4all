/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* audio.c -- the audio thread: transport, sequencer, mixer, effects.
 *
 * Signal flow per 64-frame sub-block:
 *
 *   commands from the UI (lock-free ring)
 *   -> effective parameters per track (song value, automation lane, stick)
 *   -> sequencer: notes of the clips under the playhead start voices
 *      (sample-accurate: a note starts on its own sample inside the block)
 *   -> per track: synth voices (mono) + audio clips (stereo)
 *      -> 2-band EQ -> volume / pan -> mute / solo -> send A, send B
 *   -> send A and send B: one effect each, a delay and a reverb unless changed (fx.c)
 *   -> master: stick FX (DJ filter, echo throw, beat roll), glue
 *      compressor, peak limiter, volume
 *   -> metronome, recorder, output.
 *   MIDI: clip notes on MIDI OUT channels and the MIDI clock (SEND) are queued
 *   with the sample they belong to; with FOLLOW the tempo and the playhead
 *   follow an external MIDI clock (midiclock.c), like Ableton Link.
 *
 * Rules that keep it safe on the handheld: no malloc, no file access, no
 * waiting on a lock in here. The song is read under a TRY-lock (see song.h);
 * everything else the UI needs to say comes through the Cmd ring.
 *
 * audio_render() is the whole engine: the SDL callback, the offline test
 * mode and the WAV export all call it, so they all sound the same. */
#include "daw.h"
#include "sampler.h"
#include "fx.h"
#include "live.h"
#include "wave.h"
#include "midiclock.h"
#include <math.h>
#include <string.h>
#ifndef _WIN32
#include <sched.h>
#endif

#if defined(__aarch64__)
/* flush denormals to zero: decaying filters / reverbs otherwise hit slow
 * denormal maths on ARM cores and the CPU load jumps in quiet passages */
static void ftz_on(void) { uint64_t r; __asm__ volatile("mrs %0, fpcr" : "=r"(r)); r |= 1 << 24; __asm__ volatile("msr fpcr, %0" ::"r"(r)); }
static uint64_t fp_get(void) { uint64_t r; __asm__ volatile("mrs %0, fpcr" : "=r"(r)); return r; }
static void fp_set(uint64_t r) { __asm__ volatile("msr fpcr, %0" ::"r"(r)); }
static void cpu_pause(void) { __asm__ volatile("yield"); }
#elif defined(__x86_64__) || defined(__i386__)
#include <xmmintrin.h>
static void ftz_on(void) { _mm_setcsr(_mm_getcsr() | 0x8040); }
static uint64_t fp_get(void) { return _mm_getcsr() & ~0x3Fu; }      /* without the sticky error flags */
static void fp_set(uint64_t r) { _mm_setcsr((unsigned)r); }
static void cpu_pause(void) { _mm_pause(); }
#else
static void ftz_on(void) {}
static uint64_t fp_get(void) { return 0; }
static void fp_set(uint64_t r) { (void)r; }
static void cpu_pause(void) {}
#endif

#include "master_meter.h"
PlayState g_play;
int g_rate = 44100;

/* synth.c */
extern float g_tp[MAX_TRACKS][NPARAMS];
extern int   g_teng[MAX_TRACKS], g_tvoice[MAX_TRACKS];
void synth_init(int rate);
void synth_note_on(int t, int note, int vel, int delay, int gate);
void synth_clip_note(int t, int note, int vel, int delay, int gate, int accent);
void synth_note_off(int t, int note);
void synth_all_off(int hard);
int  synth_render_track(int t, float *l, float *r, int n);
int  synth_render_job(int t, float *l, float *r, int n);
int  synth_job_on(int t);
int  synth_wave_on(int t);
int  synth_render_wave(int t, float *l, float *r, int n);
#include "lite/lite.h"
enum { JOB_LITE = 64 };                  /* job numbers from here on are LITE groups */
int  synth_job_heavy(void);
int  synth_active(void);
void synth_midi_tick(int n);

/* ---- command ring: UI -> audio, single producer / single consumer ---------- */
#define QN 512                      /* power of two */
static Cmd q_buf[QN];
static _Atomic unsigned q_head, q_tail;   /* head: written by the UI, tail: by audio */

int cmd_send(Cmd c) {
    unsigned h = atomic_load_explicit(&q_head, memory_order_relaxed);
    unsigned t = atomic_load_explicit(&q_tail, memory_order_acquire);
    if (h - t >= QN) return 0;
    q_buf[h & (QN - 1)] = c;
    atomic_store_explicit(&q_head, h + 1, memory_order_release);
    return 1;
}
static int cmd_recv(Cmd *c) {
    unsigned t = atomic_load_explicit(&q_tail, memory_order_relaxed);
    unsigned h = atomic_load_explicit(&q_head, memory_order_acquire);
    if (t == h) return 0;
    *c = q_buf[t & (QN - 1)];
    atomic_store_explicit(&q_tail, t + 1, memory_order_release);
    return 1;
}

/* Only the audio thread touches this snapshot. When song_trylock fails,
 * even the mixer and the UI meters can keep using the previous block. */
typedef struct {
    uint8_t track_count, muted[MAX_TRACKS];
    float   trim[MAX_TRACKS];
    float   insert[MAX_TRACKS][INS_COMP];
    uint8_t master_vol, comp, ret_a, ret_b;
    FxSet   fx[NRETURNS];
    uint8_t live_fx[LIVE_SLOTS], live_set[LIVE_SLOTS];
    LiveSpan live_auto;
    uint8_t duck_rel;                                     /* the source is a channel from 1.3.4 or later */
    int8_t  duck_src;                                     /* 1.25: the channel DUCK follows */
    Duck duck;
    int duck_note;
} MixState;
static MixState mix_state;

/* ---- engine state (audio thread only) -------------------------------------- */
#define BLK 128              /* longest segment. Songs without a WAVE4ALL channel use 64, see audio_render */
typedef struct { int mode, clip; double t0; int pend, pend_clip; double pend_at; } Launch;   /* PERFORM state per track */
typedef struct { int ci; int32_t start, len; double launch_t0; int launched; int ring; } AudioPlay;
typedef struct { int ci; uint32_t key; long pos, end; } Ring;       /* an audio clip that sounds past its end */
static double g_link_beat0, g_link_tick0;
static int g_link_align = 1;
static int g_straight;                     /* an export goes from start to end, whatever the loop switch says */
static int g_offline;                      /* export / bench: no MIDI out, no external clock */
#include "insert_audio.h"
static int g_clk_on, g_clk_reloc;          /* MIDI clock SEND: start sent / a locate needs a new position */
static unsigned g_x_start, g_x_stop, g_x_spp; static int g_x_was, g_x_wait;   /* MIDI clock FOLLOW: events seen */
/* stems (export_render): each channel's signal after its fader, and the two FX
 * returns, copied into these interleaved buffers at g_stem_off frames */
static const uint8_t *g_only; static float *g_dry; static int g_dry_track = -1;      /* audio_render_only */
static float *g_stem[MAX_TRACKS + 2]; static int g_stem_on, g_stem_off;
static struct {
    int     playing, metronome, rec;
    double  bpm, spt;          /* samples per tick */
    unsigned pass;             /* arrangement loop wraps since start / locate */
    double  tick, sched;       /* playhead, and how far notes have been scheduled */
    double  pre;               /* count-in ticks left: the playhead waits, only the click sounds */
    int     click_i, click_len, click_hi, click_test;   /* click_test: one click while stopped (settings preview) */
    Launch  ln[MAX_TRACKS];
    AudioPlay ap[MAX_TRACKS];
    Ring    was[MAX_TRACKS], ring[MAX_TRACKS];           /* the clip of the last segment, and the tail still sounding */
    float   eqlo[MAX_TRACKS][2], eqhi[MAX_TRACKS][2];   /* EQ filter states */
    float   eqm[MAX_TRACKS][2][2];                        /* 1.25 EQ MID: band-pass state per side */
    float   duck_env, duck_ref, duck_g[MAX_TRACKS];                 /* 1.25 ducking: the source's level, each channel's gain */
    float   tc_env[MAX_TRACKS], tc_gain[MAX_TRACKS];    /* channel compressor: level follower, gain now */
    float   peak[NMETERS];
    float   mod_lfo[MAX_TRACKS];    /* phase of the matrix LFO, one per track */
    /* master */
    float   comp_env, lim_gain;
    int     rec_src;
    struct {
        uint8_t hit[BLK];
        int rise, hold;
        float level, step;
    } key;
} E;

/* Called on the audio thread at note dispatch, not while rendering voice jobs.
 * A silent fader can key a pad, but mute/solo still suppresses the trigger. */
void duck_note_on(int t, int note, int delay) {
    if (mix_state.duck.pad && t == mix_state.duck_src && note == mix_state.duck_note && !mix_state.muted[t])
        E.key.hit[delay < 0 ? 0 : delay >= BLK ? BLK - 1 : delay] = 1;
}

/* One envelope shared by all destinations. Retrigger from the present depth. */
static void duck_pad(const Duck *d, float *depth, int n) {
    float fall = 1000.f / (d->release * g_rate);
    for (int i = 0; i < n; i++) {
        if (E.key.hit[i]) {
            E.key.rise = d->attack * g_rate / 1000;
            E.key.hold = d->hold * g_rate / 1000;
            E.key.step = E.key.rise ? (1 - E.key.level) / E.key.rise : 0;
            if (!E.key.rise) E.key.level = 1;
        }
        depth[i] = E.key.level;
        if (E.key.rise) {
            E.key.level += E.key.step;
            if (!--E.key.rise) E.key.level = 1;
        } else if (E.key.hold) E.key.hold--;
        else if (E.key.level > 0) E.key.level = fmaxf(0, E.key.level - fall);
    }
    memset(E.key.hit, 0, sizeof E.key.hit);
}

/* recorder (REC_MIX / REC_INPUT): 16-bit stereo, buffer set up by the UI before arming */
int16_t *g_rec_buf; int g_rec_cap; _Atomic int g_rec_frames; _Atomic int g_rec_on; static _Atomic int g_rec_loose; double g_rec_start_tick;
int g_rec_ch[16], g_rec_nch; static int g_rec_w;      /* REC_CHANNELS: where this segment goes, -1 = not recording */

#define CLICK_MS 60
/* 1.25: metronome sound and volume (settings > RECORD). The UI writes, the audio thread reads. */
_Atomic int g_click_snd, g_click_vol = 8;            /* sound 0..NCLICK-1, volume 0..10 */
const char *CLICK_NAME[NCLICK] = { "BEEP", "WOOD", "STICK", "COWBELL", "HAT" };
static float click_tab[NCLICK][2][48000 * CLICK_MS / 1000 + 1];

static void click_build(void) {
    E.click_len = g_rate * CLICK_MS / 1000;
    if (E.click_len > (int)(sizeof click_tab[0][0] / sizeof click_tab[0][0][0])) E.click_len = sizeof click_tab[0][0] / sizeof click_tab[0][0][0];
    uint32_t rng = 12345;
    for (int s = 0; s < NCLICK; s++)
        for (int k = 0; k < 2; k++) {                 /* k = 1: the downbeat, higher like a hardware clicker */
            double hp = 0, prev = 0;
            for (int i = 0; i < E.click_len; i++) {
                double t = (double)i / g_rate, v = 0;
                rng = rng * 1664525u + 1013904223u;
                double nz = (int32_t)rng / 2147483648.0;
                switch (s) {
                case 0: v = exp(-t * 160) * sin(2 * M_PI * (k ? 1760.0 : 1320.0) * t); break;          /* BEEP (the old click) */
                case 1: { double f = k ? 1250.0 : 900.0;                                              /* WOOD: block */
                    v = exp(-t * 90) * (sin(2 * M_PI * f * t) + 0.4 * sin(2 * M_PI * f * 2.7 * t) * exp(-t * 200)); break; }
                case 2: hp = 0.6 * (hp + nz - prev); prev = nz;                                       /* STICK: rim click */
                    v = exp(-t * 260) * (0.7 * hp + 0.6 * sin(2 * M_PI * (k ? 2200.0 : 1700.0) * t)); break;
                case 3: { double f = k ? 800.0 : 560.0;                                               /* COWBELL: two square partials */
                    v = exp(-t * 45) * 0.5 * (tanh(6 * sin(2 * M_PI * f * t)) + tanh(6 * sin(2 * M_PI * f * 1.48 * t))) * 0.6; break; }
                case 4: hp = 0.5 * (hp + nz - prev); prev = nz;                                       /* HAT: closed hat */
                    v = exp(-t * (k ? 70 : 120)) * hp * 1.6; break;
                }
                if (i < 32) v *= i / 32.0;             /* tiny fade-in: no pop */
                click_tab[s][k][i] = (float)(0.4 * v);
            }
        }
    E.click_i = E.click_len;
}

static void set_tempo(double bpm) {
    E.bpm = bpm < 20 ? 20 : bpm > 300 ? 300 : bpm;
    E.spt = 60.0 * g_rate / (E.bpm * TPB);
}

static void rings_off(void) { for (int t = 0; t < MAX_TRACKS; t++) E.was[t].ci = E.ring[t].ci = -1; }
static void apply(const Cmd *c) {
    switch (c->type) {
    case CMD_PLAY:
        if (!E.playing && E.pre <= 0) {
            E.pass = 0;
            if (c->i > 0) E.pre = c->i;
            else { E.playing = 1; E.sched = E.tick; g_link_align = 1; }
        }
        break;
    case CMD_STOP:
        memset(&E.key, 0, sizeof E.key);
        E.playing = 0; E.pre = 0; E.click_i = E.click_len; synth_all_off(0); g_link_align = 1; rings_off();
        for (int t = 0; t < MAX_TRACKS; t++) { E.ln[t].pend = 0; }
        break;
    case CMD_LOCATE: memset(&E.key, 0, sizeof E.key); E.pass = 0; E.tick = E.sched = c->d < 0 ? 0 : c->d; synth_all_off(0); rings_off(); g_link_align = 1; if (E.playing) g_clk_reloc = 1; break;
    case CMD_TEMPO: set_tempo(c->d); break;
    case CMD_METRONOME: E.metronome = c->i; break;
    case CMD_CLICK_TEST: E.click_i = 0; E.click_hi = 1; E.click_test = 1; break;
    case CMD_NOTE_ON: synth_note_on(c->i, c->j, c->k, 0, -1); break;
    case CMD_NOTE_OFF: synth_note_off(c->i, c->j); break;
    case CMD_ALL_OFF: synth_all_off(c->i); break;
    case CMD_LAUNCH: {   /* i = track, j = clip (or LAUNCH_FOLLOW / LAUNCH_STOP), k = the grid it waits for in ticks, 0 = now */
        Launch *l = &E.ln[c->i];
        double at = E.playing && c->k > 0 ? ceil((E.tick + 0.01) / c->k) * c->k : E.tick;
        l->pend = 1; l->pend_clip = c->j; l->pend_at = at;
        break;
    }
    case CMD_REC_SRC: E.rec_src = c->i; break;
    case CMD_PANIC: synth_all_off(1); break;
    }
}

/* ---- sequencer --------------------------------------------------------------- */
/* binary search: first note with t >= lt (notes are sorted) */
static int first_note(const Clip *c, int lt) {
    int lo = 0, hi = c->nnotes;
    while (lo < hi) { int m = (lo + hi) / 2; if (c->notes[m].t < lt) lo = m + 1; else hi = m; }
    return lo;
}
/* start the notes of clip c whose clip-local time is in [l0, l1); song time
 * of local 0 is base. Notes before the block start (catch-up) start at 0. */
static void sched_clip(int t, const Clip *c, double l0, double l1, double base, double blk_t0, int seg_off, int sw, unsigned pass) {
    int source_start = c->region_start, source_end = clip_win_end(c);
    if (l0 < 0) l0 = 0;
    if (l1 > c->len) l1 = c->len;
    if (l1 <= l0) return;
    int lo = (int)ceil(l0 - 1e-9);
    if (sw > 50) lo -= STEP_TICKS;                    /* a swung note sounds up to half a 1/16 late */
    lo -= MICRO_LIMIT + STEP_TICKS;                   /* delayed notes and later ratchets */
    int source_lo = source_start + (lo < 0 ? 0 : lo);
    const double eps = sw > 50 ? 1e-9 : 0;            /* warped times are rounded; the same at both ends, so a note is in one block only */
    for (int i = first_note(c, source_lo); i < c->nnotes; i++) {
        const Note *n = &c->notes[i];
        if (n->t >= source_start + l1 + MICRO_LIMIT || n->t >= source_end) break;
        if (!note_fires(c, n, pass)) continue;
        NoteRun r = note_run(c, n);
        for (int k = 0; k < r.count; k++) {
            int at = note_edge(r, k);
            double st = swing_warp(base + at, sw);
            if (st >= base + l1 - eps) break;
            if (st < base + l0 - eps) continue;
            int delay = (int)((st - blk_t0) * E.spt);
            if (delay < 0) delay = 0;
            int end = note_edge(r, k + 1);
            double len = end - at;
            if (r.count > 1) len = swing_warp(base + end, sw) - st;
            if (n->slide && k + 1 == r.count) len = note_slide_off(c, i, pass, base, sw, st, st + len) - st;
            if (c->kind == CLIP_AUDIO) { duck_note_on(t, n->pitch, delay + seg_off); continue; }      /* frozen: the audio plays, the notes still trigger DUCK */
            synth_clip_note(t, n->pitch, r.vel, delay + seg_off, (int)(len * E.spt) - 1, n->accent);
            if (g_notelog) fprintf(stderr, "notelog clip %d %.2f %d\n", t, st, n->pitch);
        }
    }
}

/* One pass over the sparse pool for all channels in a segment. Reverse
 * insertion keeps clip order and therefore voice stealing deterministic. */
static int first_clip[MAX_TRACKS], next_clip[MAX_CLIPS];
static void index_clips(const Song *s) {
    for (int t = 0; t < MAX_TRACKS; t++) first_clip[t] = -1;
    for (int i = s->clip_top - 1; i >= 0; i--) {
        const Clip *c = &s->clip[i];
        if (!c->used || (g_only ? !g_only[i] : c->muted) || c->track >= s->track_count) continue;
        next_clip[i] = first_clip[c->track];
        first_clip[c->track] = i;
    }
}

/* schedule [a, b) of song time for every track; called with the song locked */
static void sched_range(double a, double b, double blk_t0, int seg_off) {
    const Song *s = &g_song;
    int any_solo = 0;
    for (int t = 0; t < s->track_count; t++) any_solo |= s->tr[t].solo;
    for (int t = 0; t < s->track_count; t++) {
        if (!g_only && (s->tr[t].mute || (any_solo && !s->tr[t].solo))) continue;
        const int key = mix_state.duck.pad && t == mix_state.duck_src;
        Launch *l = &E.ln[t];
        int sw = swing_pct(s, t);
        if (l->mode == LAUNCH_FOLLOW) {
            for (int ci = first_clip[t]; ci >= 0; ci = next_clip[ci]) {
                const Clip *c = &s->clip[ci];
                if (!c->used || c->track != t || (c->kind != CLIP_MIDI && !(key && c->frozen))) continue;
                if (c->start >= b || c->start + c->len + (sw > 50 ? STEP_TICKS : 0) <= a) continue;
                sched_clip(t, c, a - c->start, b - c->start, c->start, blk_t0, seg_off, sw, E.pass);
            }
        } else if (l->mode >= 0) {                       /* a launched clip, looping */
            const Clip *c = &s->clip[l->mode];
            if (!c->used || c->muted || (c->kind != CLIP_MIDI && !(key && c->frozen)) || c->len <= 0) continue;
            double la = a - l->t0, lb = b - l->t0;
            if (lb <= 0) continue;
            if (la < 0) la = 0;
            double k = floor(la / c->len), base = l->t0 + k * c->len;
            double x0 = la - k * c->len, x1 = lb - k * c->len;
            sched_clip(t, c, x0, x1, base, blk_t0, seg_off, sw, (unsigned)k);
            if (x1 > c->len) sched_clip(t, c, 0, x1 - c->len, base + c->len, blk_t0, seg_off, sw, (unsigned)k + 1);
        }
    }
}

/* the clip each track is sounding at tick t (for automation and audio clips) */
static int active_clip(int t, double tick, int kind, double *local) {
    Launch *l = &E.ln[t];
    if (l->mode >= 0) {
        const Clip *c = &g_song.clip[l->mode];
        if (!c->used || c->muted || c->len <= 0 || tick < l->t0) return -1;
        *local = fmod(tick - l->t0, c->len);
        return (kind < 0 || c->kind == kind) ? l->mode : -1;
    }
    if (l->mode == LAUNCH_STOP) return -1;
    for (int ci = first_clip[t]; ci >= 0; ci = next_clip[ci]) {
        const Clip *c = &g_song.clip[ci];
        if (c->used && c->track == t && (kind < 0 || c->kind == kind) && tick >= c->start && tick < c->start + c->len) {
            *local = tick - c->start; return ci;
        }
    }
    return -1;
}

/* per-block parameter update, song locked: song value -> automation -> stick */
static float mod_source(int src, float lfo) {
    int bits = atomic_load_explicit(&g_play.mod_buttons, memory_order_relaxed);
    switch (src) {
    case MOD_LFO: return lfo;
    case MOD_LX: return atomic_load_explicit(&g_play.stick[0], memory_order_relaxed) / 1000.f;
    case MOD_LY: return -atomic_load_explicit(&g_play.stick[1], memory_order_relaxed) / 1000.f;
    case MOD_RX: return atomic_load_explicit(&g_play.stick[2], memory_order_relaxed) / 1000.f;
    case MOD_RY: return -atomic_load_explicit(&g_play.stick[3], memory_order_relaxed) / 1000.f;
    case MOD_WHEEL: return atomic_load_explicit(&g_play.mod_wheel, memory_order_relaxed) / 127.f;
    case MOD_BTN_A: return (bits & 1) ? 1.f : 0.f;
    case MOD_BTN_B: return (bits & 2) ? 1.f : 0.f;
    case MOD_BTN_X: return (bits & 4) ? 1.f : 0.f;
    case MOD_BTN_Y: return (bits & 8) ? 1.f : 0.f;
    case MOD_BTN_L1: return (bits & 16) ? 1.f : 0.f;
    case MOD_BTN_R1: return (bits & 32) ? 1.f : 0.f;
    case MOD_BTN_L2: return (bits & 64) ? 1.f : 0.f;
    case MOD_BTN_R2: return (bits & 128) ? 1.f : 0.f;
    }
    return 0;
}

/* Continuous parameters glide to their target (~5 ms) so sticks, faders and
 * automation never step audibly. Selectors (wavetable, unison, LFO target,
 * sample, MIDI channel, ...) and the envelope, which is read at note on, jump. */
#define SMOOTH_MS 5.f
_Static_assert(NPARAMS <= 64, "sm_mask holds one bit per parameter");
static float sm_val[MAX_TRACKS][NPARAMS];
static int   sm_eng[MAX_TRACKS], sm_pre[MAX_TRACKS], sm_wave[MAX_TRACKS], sm_init;
static uint64_t sm_mask(int engine, int wave) {
    if (wave < 0) return 1ull << SMP_TUNE | 1ull << SMP_FINE | 1ull << SMP_CUTOFF | 1ull << SMP_RES | 1ull << SMP_FENV | 1ull << P_DRIVE | 1ull << P_LFO_RATE | 1ull << P_LFO_AMT |   /* the new SAMPLER: the rest are choices, or read at note on */
        1ull << P_VOL | 1ull << P_PAN | 1ull << P_SENDA | 1ull << P_SENDB | 1ull << P_EQLO | 1ull << P_EQHI | 1ull << P_COMP | 1ull << P_EQMID | 1ull << P_DUCK;
    static uint64_t mask[NENGINES][2]; static int built;
    if (!built) {
        uint64_t all = 0;
        static const uint8_t ALWAYS[] = { P_LEVEL1, P_LEVEL2, P_DETUNE, P_DRIVE, P_LFO_RATE, P_LFO_AMT, P_NOISE,
                                          P_VOL, P_PAN, P_SENDA, P_SENDB, P_EQLO, P_EQHI, P_COMP, P_EQMID, P_DUCK,
                                          P_FATK, P_FDCY, P_FSUS, P_FREL, P_FKEY, P_ADEPTH, P_FCURVE,
                                          P_LFO2_RATE, P_LFO2_AMT, P_LFO2_DEST, P_LFO2_SHAPE, P_LFO_SHAPE,
                                          P_FM, P_CHORUS };
        for (unsigned i = 0; i < sizeof ALWAYS; i++) all |= 1ull << ALWAYS[i];
        for (int e = 0; e < NENGINES; e++) {
            uint64_t m = all;
            if (e <= ENG_PLUCK) m |= 1ull << P_M2 | 1ull << P_M4 | 1ull << P_M5 | 1ull << P_M6 | 1ull << P_M7;
            else if (e == ENG_SAMPLER) m |= 1ull << P_M3 | 1ull << P_M4 | 1ull << P_M5 | 1ull << P_M7;
            else if (e == ENG_SA) m |= 1ull << (P_M1 + SA_TONE) | 1ull << (P_M1 + SA_GAIN);
            mask[e][0] = m; mask[e][1] = all;
        }
        built = 1;
    }
    return mask[engine < NENGINES ? engine : 0][wave ? 1 : 0];
}
/* What makes the channel a different instrument: everything else is a setting of the one it has. */
extern float g_cut_last[MAX_TRACKS][2]; void synth_track_cut(int t);
static float cut_tail[MAX_TRACKS][2]; static uint32_t cut_id[MAX_TRACKS]; static float cut_trim[MAX_TRACKS];
static void instrument_changed(int t, const Track *tr) {
    uint32_t id = tr->engine | (uint32_t)tr->voice << 4 | (uint32_t)(tr->wave != 0) << 8 | (uint32_t)(tr->engine == ENG_MIDI ? 0 : tr->preset) << 9;
    if (smp_track(tr) || tr->wave) id = id * 31 + tr->wsound;
    if (smp_track(tr) && !tr->wsound) id = id * 31 + tr->sa_slot[0][0];
    if (tr->engine == ENG_SA) for (const char *c = tr->kitname; *c; c++) id = id * 31 + (uint8_t)*c;
    const float trim = mix_state.trim[t];
    if (sm_init && id != cut_id[t]) {
        for (int c = 0; c < 2; c++) { cut_tail[t][c] += g_cut_last[t][c] * (trim > 0 ? cut_trim[t] / trim : 1); g_cut_last[t][c] = 0; }
        synth_track_cut(t);
    }
    cut_id[t] = id; cut_trim[t] = trim;
}
static void smooth_params(int t, const Track *tr, float a) {
    int wave = smp_track(tr) ? -1 - tr->wsound : wave_live(t);
    int snap = !sm_init || sm_eng[t] != tr->engine || sm_pre[t] != tr->preset || sm_wave[t] != wave;
    sm_eng[t] = tr->engine; sm_pre[t] = tr->preset; sm_wave[t] = wave;
    uint64_t m = snap ? 0 : sm_mask(tr->engine, wave);
    for (int k = 0; k < NPARAMS; k++) {
        if (!(m >> k & 1)) { sm_val[t][k] = g_tp[t][k]; continue; }
        sm_val[t][k] += (g_tp[t][k] - sm_val[t][k]) * a;
        g_tp[t][k] = sm_val[t][k];
    }
}

static void update_params(int locked, int n) {
    if (!locked) return;                       /* keep last block's values */
    const Song *s = &g_song;
    if (E.playing) index_clips(s);
    int src = duck_source(s), note = s->duck.pad ? pad_note(&s->tr[src], s->duck.pad - 1) : -1;
    if (src != mix_state.duck_src || note != mix_state.duck_note) {
        memset(&E.key, 0, sizeof E.key);
        if (mix_state.duck.pad || s->duck.pad) E.duck_env = E.duck_ref = 0;
    }
    mix_state = (MixState){ .track_count = s->track_count, .master_vol = s->master_vol,
        .comp = s->comp, .ret_a = s->ret_a, .ret_b = s->ret_b,
        .fx = { { .type = s->fx_type[0], .p = { s->dly_time, s->dly_fb, s->fx_p3[0] }, .key = s->key, .major = s->scale },
                { .type = s->fx_type[1], .p = { s->rev_size, s->rev_damp, s->fx_p3[1] }, .key = s->key, .major = s->scale } },
        .duck_src = (int8_t)src, .duck_rel = s->tr[src].voice, .duck = s->duck, .duck_note = note };
    if (E.playing && s->menv.n) {                 /* master lane */
        uint8_t v = (uint8_t)(env_value(&s->menv, E.tick) + 0.5f);
        if (s->menv.param == MENV_VOL) mix_state.master_vol = v;
        else if (s->menv.param == MENV_RET_A) mix_state.ret_a = v;
        else mix_state.ret_b = v;
    }
    if (E.playing && !g_only && s->live_lane.n) {
        const LiveSpan *v = live_at(&s->live_lane, E.tick);
        if (v) mix_state.live_auto = *v;
    }
    memcpy(mix_state.live_fx, s->live_fx, sizeof s->live_fx); memcpy(mix_state.live_set, s->live_set, sizeof s->live_set);
    int any_solo = 0;
    for (int t = 0; t < s->track_count; t++) { any_solo |= s->tr[t].solo; mix_state.trim[t] = s->tr[t].trim ? exp2f(s->tr[t].trim * 0.0830482f) : 1; }   /* half dB */
    float sm_a = n > 0 ? 1.f - expf(-(float)n / (SMOOTH_MS * 0.001f * g_rate)) : 0.f;
    int cur = atomic_load_explicit(&g_play.cur_track, memory_order_relaxed);
    float sx = atomic_load_explicit(&g_play.live[0], memory_order_relaxed) / 1000.f;
    float sy = -atomic_load_explicit(&g_play.live[1], memory_order_relaxed) / 1000.f;
    for (int t = 0; t < s->track_count; t++) {
        const Track *tr = &s->tr[t];
        mix_state.muted[t] = !g_only && (tr->mute || (any_solo && !tr->solo));
        instrument_changed(t, tr);
        g_teng[t] = tr->engine; g_tvoice[t] = tr->voice;
        if (tr->engine == ENG_SA) synth_sa_snapshot(t, tr);
        if (smp_track(tr)) smp_snapshot(t, tr);
        for (int k = 0; k < NPARAMS; k++) g_tp[t][k] = tr->p[k] * (1.f / 127);
        if (E.playing && tr->env.n && tr->env.param < NPARAMS)   /* channel lane; clip lanes below win */
            g_tp[t][tr->env.param] = env_value(&tr->env, E.tick) * (1.f / 127);
        double local;
        int ci = E.playing ? active_clip(t, E.tick, -1, &local) : -1;
        if (ci >= 0) {
            /* a straight line from each automation point to the next one in the clip */
            const Clip *c = &s->clip[ci];
            double src = local + c->region_start;             /* lanes follow the PLAY WINDOW, like the notes */
            int step = (int)(src / STEP_TICKS);
            float frac = (float)(src / STEP_TICKS - step);
            for (int ln = 0; ln < NLANES; ln++) {
                if (step >= MAX_STEPS || c->lane[ln][step] == LANE_EMPTY || c->lane_param[ln] >= NPARAMS) continue;
                float v = c->lane[ln][step];
                int nx = step + 1;
                if (nx < MAX_STEPS && nx * STEP_TICKS < clip_win_end(c) && c->lane[ln][nx] != LANE_EMPTY)
                    v += (c->lane[ln][nx] - v) * frac;
                g_tp[t][c->lane_param[ln]] = v * (1.f / 127);
            }
        }
        int stick_edit = atomic_load_explicit(&g_play.stick_edit, memory_order_relaxed);
        int fx_layer = atomic_load_explicit(&g_play.fx_layer, memory_order_relaxed);
        int zoom_layer = atomic_load_explicit(&g_play.zoom_layer, memory_order_relaxed);
        if (t == cur && !stick_edit && fx_layer != 1 && !zoom_layer) {   /* left stick: moves two settings from where they are */
            float d[2] = { sx, sy };
            if (fx_layer == 2) for (int a = 0; a < 2; a++) d[a] = live_channel_axis(s->live_fx, a, d[a]);
            for (int a = 0; a < 2; a++) {
                int k = tr->stick_p[a];
                if (k >= NPARAMS || d[a] == 0) continue;
                float v = g_tp[t][k] + d[a] * 0.5f;
                g_tp[t][k] = v < 0 ? 0 : v > 1 ? 1 : v;
            }
        }
        /* modulation matrix: block-rate sources (LFO, sticks, wheel, buttons) */
        float rate = 0.05f * exp2f(8.643856f * tr->p[P_LFO_RATE] / 127.f);
        E.mod_lfo[t] += rate * n / g_rate;
        if (E.mod_lfo[t] >= 1) E.mod_lfo[t] -= (int)E.mod_lfo[t];
        if (tr->nmod || t == cur) {
        float srcs[NMODSRC];
        const float lfo = sinf(6.2831853f * E.mod_lfo[t]);
        for (int k = 0; k < NMODSRC; k++) srcs[k] = mod_source(k, lfo);
        if (t == cur) for (int k = 0; k < NMODSRC; k++) atomic_store_explicit(&g_play.mod_now[k], (int)(srcs[k] * 1000), memory_order_relaxed);
        for (int m = 0; m < tr->nmod; m++) {
            const ModSlot *ms = &tr->mod[m];
            if (!ms->amount || ms->dst >= NPARAMS) continue;
            if (zoom_layer == 2 && ((ms->src >= MOD_LX && ms->src <= MOD_RY) || ms->src == MOD_BTN_R2)) continue;
            float srcv = srcs[ms->src < NMODSRC ? ms->src : 0];
            if (srcv == 0) continue;
            float v = g_tp[t][ms->dst] + srcv * ((float)ms->amount / 127.f);
            g_tp[t][ms->dst] = v < 0 ? 0 : v > 1 ? 1 : v;
        }
        }
        float *iv = mix_state.insert[t];
        for (int k = 0; k < INS_COMP; k++) iv[k] = tr->insert.v[k];
        if (E.playing) for (int j = 0; j < INS_LANES; j++) {
            const Envelope *lane = &tr->iauto[j];
            if (!lane->n) continue;
            if (lane->param == INS_COMP) g_tp[t][P_COMP] = env_value(lane, E.tick) / 127.f;
            else if (lane->param < INS_COMP && lane->param > INS_ORDER) iv[lane->param] = env_value(lane, E.tick);
        }
        smooth_params(t, tr, sm_a);
        if (tr->wave) wave_snapshot(t, &tr->wed);
        /* audio clip snapshot for this block */
        AudioPlay *ap = &E.ap[t];
        /* Reuse the first lookup for audio. Preserve overlapping legacy clips. */
        ap->ci = ci >= 0 && s->clip[ci].kind == CLIP_AUDIO ? ci : -1;
        if (ci >= 0 && ap->ci < 0) ap->ci = active_clip(t, E.tick, CLIP_AUDIO, &local);
        if (ap->ci >= 0) { ap->start = (int32_t)(E.tick - local); ap->len = s->clip[ap->ci].len; ap->ring = s->clip[ap->ci].ring == ap->len; }
    }
    sm_init = 1;
}

/* ---- the render loop ---------------------------------------------------------- */
static float abuf[2][BLK], mix[2][BLK], snda[2][BLK], sndb[2][BLK];

static inline float soft(float x) { return x > 1.5f ? 1 : x < -1.5f ? -1 : x - x * x * x * (4.f / 27); }

/* ---- voices on more than one core -----------------------------------------------
 * One WAVE4ALL engine costs up to a whole core of the R36, so each channel's engine is a job; the LITE
 * voices of all channels are cut into groups of four, each a job (lite/render.h). The audio
 * thread renders everything else, takes jobs too, waits for the rest and mixes in channel order:
 * the result is the same whichever thread did what. Helpers sleep between callbacks and poll
 * inside one, because a segment is over before a sleeping thread would wake up. */
static float tbuf[MAX_TRACKS][2][BLK], wbuf[MAX_TRACKS][2][BLK];
static int   tvoices[MAX_TRACKS], wvoices[MAX_TRACKS];
static struct {
    SDL_sem *wake;
    SDL_Thread *th[6];
    int helpers, n; uint8_t track[128];   /* a channel, or JOB_LITE + a group of LITE voices */
    uint64_t fp;                          /* the audio thread's float mode, so helpers round alike */
    atomic_int open, done, quit;
    atomic_uint ticket;                   /* segment number << 16 | jobs << 8 | next job */
} J;

int audio_cores(void) {
    static int n;
    if (!n) {
        const char *e = getenv("D4A_CORES");
        n = e ? atoi(e) : D4A_CONSOLE ? 1 : SDL_GetCPUCount();
        if (n < 1) n = 1;
    }
    return n;
}
static int job_take(void) {               /* one job, if there is one */
    unsigned k = atomic_load_explicit(&J.ticket, memory_order_acquire);
    if ((k & 255) >= (k >> 8 & 255)) return 0;
    if (!atomic_compare_exchange_strong_explicit(&J.ticket, &k, k + 1, memory_order_acq_rel, memory_order_relaxed)) return 1;
    int t = J.track[k & 255];             /* the job is ours: track, n and fp stay put until it is done */
    fp_set(J.fp);
    if (t >= JOB_LITE) lite_group(t - JOB_LITE);          /* four LITE voices, of any channels */
    else { memset(wbuf[t], 0, sizeof wbuf[t]); wvoices[t] = synth_render_wave(t, wbuf[t][0], wbuf[t][1], J.n); }
    atomic_fetch_add_explicit(&J.done, 1, memory_order_release);
    return 1;
}
static void jobs_close(void) { atomic_store_explicit(&J.open, 0, memory_order_release); }
static void job_idle(int *spins) {
    if (++*spins < 64) cpu_pause(); else {                         /* let the screen have the core if it wants it */
        *spins = 0;
#ifdef _WIN32
        SDL_Delay(0);
#else
        sched_yield();
#endif
    }
}
static int job_thread(void *u) {
    (void)u;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_TIME_CRITICAL);
    for (;;) {
        SDL_SemWait(J.wake);
        if (atomic_load_explicit(&J.quit, memory_order_acquire)) return 0;
        for (int spins = 0; atomic_load_explicit(&J.open, memory_order_acquire); ) {
            if ((atomic_load_explicit(&J.ticket, memory_order_acquire) & 255) < (atomic_load_explicit(&J.ticket, memory_order_acquire) >> 8 & 255)) {
                if (job_take()) spins = 0;
            } else job_idle(&spins);
        }
    }
}
/* before SDL_Quit, which forgets its threads: a helper must not call SDL while the process is torn down */
static void jobs_quit(void) {
    atomic_store_explicit(&J.quit, 1, memory_order_release);
    jobs_close();
    for (int i = 0; i < J.helpers; i++) SDL_SemPost(J.wake);
    for (int i = 0; i < J.helpers; i++) SDL_WaitThread(J.th[i], NULL);
    J.helpers = 0;
}
static void jobs_init(void) {
    if (J.wake) return;
    J.wake = SDL_CreateSemaphore(0);
    int want = audio_cores() >= 4 ? audio_cores() - 2 : audio_cores() - 1;      /* on four cores: one stays free for the screen */
    if (want > 6) want = 6;
    for (int i = 0; J.wake && i < want; i++) {
        if (!(J.th[i] = SDL_CreateThread(job_thread, "wave", NULL))) break;
        J.helpers++;
    }
}
static void jobs_open(void) {
    atomic_store_explicit(&J.open, 1, memory_order_release);
    for (int i = 0; i < J.helpers; i++) SDL_SemPost(J.wake);
}
/* every channel's sound for this segment -> tbuf, tvoices */
/* D4A_BENCH: where the time goes, by part */
int g_parts_on; double g_parts[NPARTS_T]; static Uint64 g_part_t;
static void part_mark(int k) { Uint64 t = SDL_GetPerformanceCounter(); if (k >= 0) g_parts[k] += (double)(t - g_part_t); g_part_t = t; }
#define PART(k) do { if (g_parts_on) part_mark(k); } while (0)
/* the channel the SYNTH page shows, for its picture. Costs nothing while nobody looks. */
static void scope_put(int t, const float *l, const float *r, int n) {
    if (t != atomic_load_explicit(&g_play.scope_track, memory_order_relaxed)) return;
    unsigned at = atomic_load_explicit(&g_play.scope_at, memory_order_relaxed);
    if (!l && !atomic_load_explicit(&g_play.scope_live, memory_order_relaxed)) return;
    int loud = 0;
    for (int i = 0; i < n; i++) {
        float x = l ? (l[i] + r[i]) * 16000 : 0; int v = (int)(x > 32000 ? 32000 : x < -32000 ? -32000 : x);
        loud |= v; atomic_store_explicit(&g_play.scope[(at + (unsigned)i) % SCOPE_N], (short)v, memory_order_relaxed);
    }
    static int quiet; quiet = loud ? 0 : quiet + n;                  /* the ring is empty before the picture stops */
    atomic_store_explicit(&g_play.scope_live, quiet < SCOPE_N, memory_order_relaxed);
    atomic_store_explicit(&g_play.scope_at, at + (unsigned)n, memory_order_release);
}
static void render_tracks(int tracks, int n) {
    int jobs = 0;
    for (int t = 0; t < tracks; t++) if (synth_wave_on(t)) J.track[jobs++] = (uint8_t)t;
    const int wave = jobs, groups = lite_begin(tracks, (const float (*)[NPARAMS])g_tp, n, g_engine_bpm);
    for (int g = 0; g < groups; g++) J.track[jobs++] = (uint8_t)(JOB_LITE + g);
    if (jobs) {
        J.n = n; J.fp = fp_get();
        atomic_store_explicit(&J.done, 0, memory_order_relaxed);
        unsigned seg = atomic_load_explicit(&J.ticket, memory_order_relaxed) >> 16;
        atomic_store_explicit(&J.ticket, (seg + 1) << 16 | (unsigned)jobs << 8, memory_order_release);
    }
    for (int t = 0; t < tracks; t++) {
        memset(tbuf[t][0], 0, sizeof(float) * n); memset(tbuf[t][1], 0, sizeof(float) * n);
        tvoices[t] = synth_render_track(t, tbuf[t][0], tbuf[t][1], n);
    }
    if (jobs) {
        while (job_take()) {}
        for (int spins = 0; atomic_load_explicit(&J.done, memory_order_acquire) < jobs; ) job_idle(&spins);
    }
    for (int j = 0; j < wave; j++) {
        int t = J.track[j];
        if (!wvoices[t]) continue;
        for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) tbuf[t][c][i] += wbuf[t][c][i];
        tvoices[t] = 1;
    }
    for (int t = 0; t < tracks; t++) if (lite_end(t, tbuf[t][0], tbuf[t][1])) tvoices[t] = 1;
    for (int t = 0; t < tracks; t++) for (int c = 0; c < 2; c++) {            /* the old instrument goes to zero in 5 ms instead of at once: no click */
        float x = cut_tail[t][c];
        if (x != 0) { const float k = expf(-1.f / (.0012f * g_rate)); for (int i = 0; i < n; i++) tbuf[t][c][i] += x *= k; cut_tail[t][c] = fabsf(x) < 1e-5f ? 0 : x; tvoices[t] = 1; }
        g_cut_last[t][c] = tvoices[t] ? tbuf[t][c][n - 1] : 0;
    }
}

static void render_seg(float *out, int n) {
    const MixState *s = &mix_state;
    render_tracks(s->track_count, n);
    PART(PT_VOICES);
    memset(mix, 0, sizeof mix); memset(snda, 0, sizeof snda); memset(sndb, 0, sizeof sndb);
    int duck_src = s->duck_src;
    float duck_pk = 0, depth[BLK];
    if (s->duck.pad) duck_pad(&s->duck, depth, n);
    static float kl, kh, mg, c_rl; static int at_rate;          /* the same for every channel, for ever */
    if (at_rate != g_rate) { at_rate = g_rate; kl = 1 - expf(-6.2832f * 250 / g_rate); kh = 1 - expf(-6.2832f * 4000 / g_rate); mg = tanf(3.14159f * 1000 / g_rate); c_rl = expf(-1.f / (0.120f * g_rate)); }
    for (int t = 0; t < s->track_count; t++) {
        int voices = tvoices[t];
        int have_audio = 0;
        /* audio clip: copy from its rendered cache (trim / pitch / stretch already baked in) */
        AudioPlay *ap = &E.ap[t];
        if (ap->ci >= 0 && E.playing) {
            const ClipCache *cc = &g_cache[ap->ci];
            if (cc->data) {
                double local = E.tick - ap->start;
                if (E.ln[t].mode >= 0 && ap->len > 0) local = fmod(local, ap->len);
                long fpos = (long)(local * E.spt + (ap->ring || g_only ? 1e-3 : 0));      /* a rendered clip: on the very frame, or a rounding error repeats one */
                long clip_frames = (long)(ap->len * E.spt);
                Ring *w = &E.was[t];
                if (w->ci >= 0 && (w->ci != ap->ci || fpos + BLK < w->pos)) { if (w->pos + BLK >= w->end) E.ring[t] = *w; w->ci = -1; }
                if (ap->ring) { *w = (Ring){ ap->ci, cc->key, fpos + n, clip_frames }; clip_frames = cc->frames; }
                for (int i = 0; i < n; i++, fpos++) {
                    if (fpos < 0 || fpos >= cc->frames || fpos >= clip_frames) { abuf[0][i] = abuf[1][i] = 0; continue; }
                    abuf[0][i] = cc->data[2 * fpos]; abuf[1][i] = cc->data[2 * fpos + 1];
                }
                have_audio = 1;
            }
        } else if (E.playing && E.was[t].ci >= 0) { if (E.was[t].pos + BLK >= E.was[t].end) E.ring[t] = E.was[t]; E.was[t].ci = -1; }
        if (E.ring[t].ci >= 0 && E.playing) {                 /* the release and echoes of a rendered clip, over whatever comes next */
            Ring *w = &E.ring[t]; const ClipCache *cc = &g_cache[w->ci];
            if (!cc->data || cc->key != w->key || w->pos >= cc->frames) w->ci = -1;
            else {
                if (!have_audio) memset(abuf, 0, sizeof abuf);
                for (int i = 0; i < n && w->pos < cc->frames; i++, w->pos++) { abuf[0][i] += cc->data[2 * w->pos]; abuf[1][i] += cc->data[2 * w->pos + 1]; }
                have_audio = 1;
            }
        }
        const float *p = g_tp[t], trim = s->trim[t];          /* exactly 1 in songs from before 1.3.4 */
        int muted = s->muted[t];
        if (muted || (!voices && !have_audio)) scope_put(t, NULL, NULL, n);
        if (muted || (!voices && !have_audio)) {   /* no signal: keep the EQ / compressor state clean and skip the strip */
            E.eqlo[t][0] = E.eqlo[t][1] = E.eqhi[t][0] = E.eqhi[t][1] = 0;
            memset(E.eqm[t], 0, sizeof E.eqm[t]);
            E.tc_env[t] = 0; E.tc_gain[t] = 1;
            memset(&ins_state[t], 0, sizeof ins_state[t]);
            continue;
        }
        /* EQ: low shelf (one-pole at ~250 Hz) and high shelf (~4 kHz), +-12 dB */
        float gl = exp2f((p[P_EQLO] - 0.5f) * 4) - 1, gh = exp2f((p[P_EQHI] - 0.5f) * 4) - 1;
        float v = p[P_VOL] * 1.27f; v *= v;                  /* 100 = unity, 127 = +4 dB */
        float pan = p[P_PAN];
        float pl = v * sqrtf(1 - pan) * 1.4142f, pr = v * sqrtf(pan) * 1.4142f;
        float sa = p[P_SENDA], sb = p[P_SENDB];
        float pk = 0;
        /* Channel compressor, one knob (P_COMP, 0 = bypassed and free). The knob moves the
         * threshold from -4 to -24 dB and the ratio from 2:1 to 6:1 together, with 75 % of
         * the static gain reduction given back as make-up, so turning it up makes the track
         * denser and punchier, not just quieter.
         * Peak-hold level follower, stereo-linked: instant attack (the gain drops on the very
         * sample a new peak arrives, so hits can't sneak through with the make-up boost on
         * them), 120 ms release. The gain curve needs a log2, so while the level falls it is
         * only recomputed every 4 samples; the gain glides back up (~5 ms), no zipper noise. */
        float camt = p[P_COMP];
        float thr_db = -4 - 20 * camt, slope = 1 - 1 / (2 + 4 * camt);
        float makeup_db = -thr_db * slope * 0.75f;
        float env = E.tc_env[t], cg = E.tc_gain[t] > 0 ? E.tc_gain[t] : 1, cg_to = cg;
        /* 1.25 EQ MID: a +-12 dB bell at 1 kHz (TPT state-variable band-pass, Q 0.8) */
        float gm = exp2f((p[P_EQMID] - 0.5f) * 4) - 1, mk = 1 / 0.8f;
        float ma1 = 1 / (1 + mg * (mg + mk)), ma2 = mg * ma1;
        int eqm_on = fabsf(gm) > 0.01f;
        /* 1.25 DUCK: the gain follows the source channel's level (one segment behind, ~1 ms) */
        float dk = p[P_DUCK], dg0 = E.duck_g[t] > 0 ? E.duck_g[t] : 1, dg1 = 1;
        if (!s->duck.pad && dk > 0.004f && t != duck_src) {
            float lv = s->duck_rel ? E.duck_ref > 0.003f ? 1.25f * E.duck_env / E.duck_ref : 0 : E.duck_env * 2.5f;
            if (lv > 1) lv = 1;
            dg1 = 1 - dk * 0.9f * lv;
            if (s->duck.attack && dg1 < dg0) dg1 += (dg0 - dg1) * expf(-n / (0.001f * s->duck.attack * g_rate));
        }
        float ddg = (dg1 - dg0) / n;
        float *stem = g_stem_on && g_stem[t] ? g_stem[t] + 2 * g_stem_off : NULL;
        /* One thing at a time over the whole segment, so each loop keeps its state in registers and the
         * plain ones run four samples at once. The arithmetic and its order are those of 1.0: songs
         * from then render the same samples. */
        float y[2][BLK];
        for (int c = 0; c < 2; c++) {
            const float *restrict v0 = tbuf[t][c], *restrict au = abuf[c]; float *restrict x = y[c];
            if (have_audio) for (int i = 0; i < n; i++) x[i] = v0[i] * trim + au[i];
            else for (int i = 0; i < n; i++) x[i] = v0[i] * trim + 0;
        }
        if (g_dry && t == g_dry_track) { float *d = g_dry + 2 * g_stem_off; for (int i = 0; i < n; i++) { d[2 * i] = y[0][i]; d[2 * i + 1] = y[1][i]; } }
        {
            float l0 = E.eqlo[t][0], h0 = E.eqhi[t][0], l1 = E.eqlo[t][1], h1 = E.eqhi[t][1];
            for (int i = 0; i < n; i++) {
                float x0 = y[0][i], x1 = y[1][i];
                l0 += (x0 - l0) * kl; h0 += (x0 - h0) * kh;
                l1 += (x1 - l1) * kl; h1 += (x1 - h1) * kh;
                y[0][i] = x0 + gl * l0 + gh * (x0 - h0);
                y[1][i] = x1 + gl * l1 + gh * (x1 - h1);
            }
            E.eqlo[t][0] = l0; E.eqhi[t][0] = h0; E.eqlo[t][1] = l1; E.eqhi[t][1] = h1;
        }
        if (eqm_on) for (int k = 0; k < 2; k++) {
            float s0 = E.eqm[t][k][0], s1 = E.eqm[t][k][1];
            for (int i = 0; i < n; i++) {
                float x = y[k][i], v1 = ma1 * s0 + ma2 * (x - s1), v2 = s1 + mg * v1;
                s0 = 2 * v1 - s0; s1 = 2 * v2 - s1;
                y[k][i] = x + gm * mk * v1;
            }
            E.eqm[t][k][0] = s0; E.eqm[t][k][1] = s1;
        }
        const float *iv = s->insert[t];
        InsertState *is = &ins_state[t];
        int monitor = g_offline ? 0 : atomic_load_explicit(&ins_monitor, memory_order_relaxed);
        int listen = monitor > 3*t && monitor <= 3*t+3 ? monitor - 3*t : 0;
        if (is->listen != listen) { memset(is, 0, sizeof *is); is->listen = listen; }
        int blend = !listen && (iv[INS_MATCH] || iv[INS_WET] < 127);
        float dry[2][BLK];
        if (blend) for (int c = 0; c < 2; c++) memcpy(dry[c], y[c], n*sizeof(float));
        if (listen) ins_process_eq(is, iv, listen, y, n);
        else for (int slot = 0; slot < 3; slot++) {
            int unit = INS_PATH[(int)iv[INS_ORDER]][slot];
            if (unit == INS_EQ) { ins_process_eq(is, iv, 0, y, n); continue; }
            if (unit == INS_SAT) { if (iv[INS_DRIVE]) ins_drive(iv[INS_DRIVE], y, n); continue; }
            if (camt > 0.004f) for (int i = 0; i < n; i++) {
                float a0 = fabsf(y[0][i]), a1 = fabsf(y[1][i]), lv = a0 > a1 ? a0 : a1;
                int now = lv > env;
                if (now) env = lv; else env *= c_rl;
                if (now || (i & 3) == 0) {
                    float over = env > 1e-5f ? 6.0206f * log2f(env) - thr_db : -1;   /* dB above threshold */
                    cg_to = exp2f((makeup_db - (over > 0 ? over * slope : 0)) * 0.1661f);   /* 0.1661 = log2(10)/20 */
                }
                if (cg_to < cg) cg = cg_to; else cg += (cg_to - cg) * 0.004f;
                y[0][i] *= cg; y[1][i] *= cg;
            }
        }
        if (blend) ins_blend(is, iv, dry, y, n);
        else is->match = is->power_in = is->power_out = 0;
        for (int i = 0; i < n; i++) y[0][i] *= pl;
        for (int i = 0; i < n; i++) y[1][i] *= pr;
        if (s->duck.pad && dk > 0.004f && t != duck_src) {
            for (int i = 0; i < n; i++) {
                float gain = 1 - dk * 0.9f * depth[i];
                y[0][i] *= gain; y[1][i] *= gain;
            }
        } else if (dk > 0.004f) for (int i = 0; i < n; i++) { dg0 += ddg; y[0][i] *= dg0; y[1][i] *= dg0; }
        scope_put(t, y[0], y[1], n);
        if (stem) for (int i = 0; i < n; i++) { stem[2 * i] = y[0][i]; stem[2 * i + 1] = y[1][i]; }
        if (g_rec_w >= 0) for (int k = 0; k < g_rec_nch; k++) if (g_rec_ch[k] == t) {      /* 6 dB down: a channel may be louder than full scale */
            int16_t *d = g_rec_buf + 2 * ((size_t)(g_rec_cap / g_rec_nch) * k + g_rec_w);
            for (int i = 0; i < n; i++) for (int c = 0; c < 2; c++) { float x = y[c][i] * 0.5f; d[2 * i + c] = (int16_t)((x > 1 ? 1 : x < -1 ? -1 : x) * 32767); }
        }
        int32_t top = 0;                                      /* the highest |sample|, compared as integers: same order, and vectorises */
        for (int c = 0; c < 2; c++) {
            const float *restrict x = y[c]; float *restrict m = mix[c], *restrict ga = snda[c], *restrict gb = sndb[c];
            for (int i = 0; i < n; i++) m[i] += x[i];
            if (sa != 0) for (int i = 0; i < n; i++) ga[i] += x[i] * sa;
            if (sb != 0) for (int i = 0; i < n; i++) gb[i] += x[i] * sb;
            int32_t b[BLK]; memcpy(b, x, sizeof(float) * n);
            for (int i = 0; i < n; i++) { int32_t a = b[i] & 0x7fffffff; top = a > top ? a : top; }
        }
        memcpy(&pk, &top, sizeof pk);
        E.tc_env[t] = env; E.tc_gain[t] = cg;
        E.duck_g[t] = dk > 0.004f ? dg1 : 1;
        if (t == duck_src) duck_pk = pk;
        if (pk > E.peak[t]) E.peak[t] = pk;
    }
    if (!s->duck.pad) {   /* Channel detector; preserve the original follower at default settings. */
        const Duck *d = &s->duck;
        if (!d->attack && !d->hold && d->release == DUCK_RELEASE) {
            float rl = expf(-n / (0.150f * g_rate));
            E.duck_env = duck_pk > E.duck_env ? duck_pk : E.duck_env * rl;
        } else {
            if (duck_pk > E.duck_env) {
                E.duck_env = duck_pk;
                E.key.hold = d->hold * g_rate / 1000;
            } else if (E.key.hold > 0) E.key.hold -= n;
            else E.duck_env *= expf(-n / (0.001f * d->release * g_rate));
        }
        /* 1.3.4: against the source's own peaks of the last seconds, so a quiet kick ducks as deep as a loud one */
        E.duck_ref = E.duck_env > E.duck_ref ? E.duck_env : E.duck_ref * expf(-n / (4.f * g_rate));
    }
    PART(PT_STRIPS);
    int fx = atomic_load_explicit(&g_play.fx_layer, memory_order_relaxed);
    float stk[4]; LiveMix lm; memset(&lm, 0, sizeof lm);
    for (int k = 0; k < 4; k++) stk[k] = atomic_load_explicit(&g_play.live[k], memory_order_relaxed) / (k & 1 ? -1000.f : 1000.f);
    if (fx) live_collect(&lm, s->live_fx, s->live_set, stk, fx == 1 ? 4 : 0);       /* live.c */
    float thrown[2] = { lm.amt[LIVE_FXA] * lm.set[LIVE_FXA] / 127.f, lm.amt[LIVE_FXB] * lm.set[LIVE_FXB] / 127.f };
    if (fx == 1) for (int k = 0; k < 2; k++) if (stk[k] > 0) thrown[k] += stk[k] * 0.6f;          /* ARRANGE: the left stick is the two sends */
    /* Take over the whole gesture while the player is touching an FX axis.
     * Never sum a recorded throw with its live monitor during a punch. */
    if (s->live_auto.end && E.playing) {
        int manual = thrown[0] > 0 || thrown[1] > 0;
        for (int t = LIVE_CHANNEL + 1; t < NLIVE; t++) manual |= lm.amt[t] > 0;
        if (!manual) {
            live_replay(&lm, thrown, &s->live_auto);
            fx = 2;
        }
    }
    /* the two returns, FX A then FX B (fx.c). PERFORM and the ARRANGE FX layer throw the whole mix in. */
    float ret_a = s->ret_a / 127.f * 1.25f, ret_b = s->ret_b / 127.f * 1.25f;
    for (int k = 0; k < NRETURNS; k++) {
        float (*in)[BLK] = k ? sndb : snda, thr = thrown[k];
        if (thr > 0) for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) in[c][i] = in[c][i] + mix[c][i] * thr;
        FxSet set = s->fx[k]; set.spt = E.spt; set.tick = E.tick; set.playing = E.playing;
        float top = fx_render(k, &set, in, mix, k ? ret_b : ret_a, g_stem_on && g_stem[MAX_TRACKS + k] ? g_stem[MAX_TRACKS + k] + 2 * g_stem_off : NULL, n);
        if (top > E.peak[MAX_TRACKS + 1 + k]) E.peak[MAX_TRACKS + 1 + k] = top;
    }
    PART(PT_RETURNS);
    live_render(mix, n, &lm, fx, E.spt, E.tick, E.playing);
    /* glue compressor (COMP knob) + peak limiter at -0.5 dB: never clips */
    float mv = s->master_vol / 100.f; mv *= mv;
    float camt = s->comp / 127.f, thr = 1 - camt * 0.7f;
    float rel = 1 - expf(-1.f / (0.12f * g_rate));
    float pkm = 0;
    for (int i = 0; i < n; i++) {
        float l = mix[0][i] * mv, r = mix[1][i] * mv;
        float a = fabsf(l) > fabsf(r) ? fabsf(l) : fabsf(r);
        E.comp_env += (a - E.comp_env) * (a > E.comp_env ? 0.01f : 0.0003f);
        float cg = E.comp_env > thr ? 1 - (1 - thr / E.comp_env) * 0.6f * camt * 1.4f : 1;
        if (cg < 0.25f) cg = 0.25f;
        l *= cg * (1 + camt * 0.5f); r *= cg * (1 + camt * 0.5f);
        a = fabsf(l) > fabsf(r) ? fabsf(l) : fabsf(r);
        float want = a * E.lim_gain > 0.944f ? 0.944f / a : 1;
        if (want < E.lim_gain) E.lim_gain = want; else E.lim_gain += (1 - E.lim_gain) * rel;
        l = soft(l * E.lim_gain); r = soft(r * E.lim_gain);
        if (!g_offline) loud_push(l,r);
        out[2 * i] += l; out[2 * i + 1] += r;
        if (a * E.lim_gain > pkm) pkm = a * E.lim_gain;
    }
    if (pkm > E.peak[MAX_TRACKS]) E.peak[MAX_TRACKS] = pkm;
    PART(PT_MASTER);
}

static void click_seg(float *out, int n, double t0, int force) {
    if (!force && (!E.playing || !E.metronome) && !E.click_test) { return; }
    if (!E.playing && !force) {                       /* the preview: play out the one click, start no new ones */
        if (E.click_i >= E.click_len) { E.click_test = 0; return; }
        goto play;
    }
    /* a beat inside this segment starts a click */
    double b0 = t0 / TPB, b1 = (t0 + n / E.spt) / TPB;
    double nb = ceil(b0 - 1e-9);
    if (nb < b1) {
        int at = (int)((nb * TPB - t0) * E.spt);
        if (at >= 0 && at < n) { E.click_i = -at; E.click_hi = ((long)nb % 4) == 0; }
    }
play:;
    int snd = atomic_load_explicit(&g_click_snd, memory_order_relaxed);
    if ((unsigned)snd >= NCLICK) snd = 0;
    float vol = atomic_load_explicit(&g_click_vol, memory_order_relaxed) / 8.f;
    vol *= vol;                                       /* 8 = the old level, 10 = +4 dB, 0 = silent */
    for (int i = 0; i < n; i++, E.click_i++) {
        if (E.click_i < 0 || E.click_i >= E.click_len) continue;
        float c = click_tab[snd][E.click_hi][E.click_i] * vol;
        out[2 * i] += c; out[2 * i + 1] += c;
    }
}

static double g_out_latency;   /* seconds from rendering a block to hearing it (one device block) */
static int g_block_have;
int audio_block(void) { return g_block_have; }
double audio_heard_tick(double wall) {
    double tps = atomic_load_explicit(&g_play.tps_x1000, memory_order_relaxed) / 1000.0;
    if (tps <= 0) return atomic_load_explicit(&g_play.tick_x1000, memory_order_relaxed) / 1000.0;
    double t0 = atomic_load_explicit(&g_play.blk_tick_x1000, memory_order_relaxed) / 1000.0;
    double dt = wall - atomic_load_explicit(&g_play.blk_wall_us, memory_order_relaxed) / 1e6 - g_out_latency;
    if (dt > 0.2) dt = 0.2;
    if (dt < -0.2) dt = -0.2;
    double t = t0 + dt * tps;
    const Song *s = &g_song;   /* the UI thread owns the song: reading the loop is safe here */
    if (s->loop_on && s->loop_len > 0) {
        double ls = s->loop_start, le = ls + s->loop_len;
        if (t0 < le && t >= le) t -= s->loop_len;
        else if (t0 >= ls && t < ls) t += s->loop_len;
    }
    return t < 0 ? 0 : t;
}

void audio_render(float *out, int frames) {
    const double blk_wall = now_seconds(), blk_tick = E.tick;
    const int blk_rolling = E.playing && E.pre <= 0;
    const double heard0 = blk_wall + g_out_latency;   /* when this block's first sample is heard */
    const int cmode = g_offline ? MCLK_OFF : atomic_load_explicit(&g_midi_clock, memory_order_relaxed);
    midi_out_frame0(heard0, g_rate);
    /* Refresh voice parameters before the first live note on a new instrument.
     * Keep queue order (including stop/locate) and never wait on the UI. */
    Cmd c;
    static Cmd held; static int waits;                     /* a note whose instrument could not be read: first in the next block */
    while (waits || cmd_recv(&c)) {
        if (waits) { c = held; waits = 0; }
        if (c.type == CMD_NOTE_ON) {                       /* every one: the instrument may have changed since the last */
            if (!song_trylock()) { held = c; waits = 1; break; }
            update_params(1, 0);
            song_unlock();
        }
        apply(&c);
    }
    memset(out, 0, sizeof(float) * 2 * frames);
    /* Ableton Link: tempo follows the session, and the playhead follows its beat
       when the loop is off (the loop keeps the internal clock). */
    double link_beat = 0, link_bpm = 0;
    int link_on = link_audio_beat(2.0 * frames / g_rate, &link_beat, &link_bpm) && !g_offline;      /* an export runs at its own speed */
    static int g_link_was;
    if (link_on != g_link_was) { g_link_align = 1; g_link_was = link_on; }   /* re-align when Link comes on */
    if (link_on) {
        float b = (float)link_bpm;
        if (b < 20) b = 20;
        if (b > 300) b = 300;
        if (fabs((double)b - E.bpm) > 0.01) { E.bpm = b; E.spt = 60.0 * g_rate / (E.bpm * TPB); }
    }
    /* MIDI clock FOLLOW (Link wins when both are on): tempo from the pulses, start /
       continue / stop / song position from the master, the playhead locked to its beat */
    MclkSnap xs;
    int ext = !link_on && cmode == MCLK_FOLLOW && mclk_get(&xs);
    if (ext && !g_x_was) { g_x_start = xs.start_id; g_x_stop = xs.stop_id; g_x_spp = xs.spp_id; }   /* only what happens from now on */
    g_x_was = ext;
    if (ext) {
        double xb = mclk_bpm(&xs, blk_wall);
        if (xb > 0) {
            if (xb < 20) xb = 20;
            if (xb > 300) xb = 300;
            /* smoothed (~0.3 s), so a jittery clock does not make the delay waver; the phase
               lock below keeps the position exact. A real tempo jump is taken at once. */
            double nb = fabs(xb - E.bpm) > 2 ? xb : E.bpm + (xb - E.bpm) * (1 - exp(-(double)frames / g_rate / 0.3));
            if (fabs(nb - E.bpm) > 1e-4) { E.bpm = nb; E.spt = 60.0 * g_rate / (E.bpm * TPB); }
        }
        if (xs.stop_id != g_x_stop) {
            g_x_stop = xs.stop_id;
            if (!xs.running && (E.playing || E.pre > 0)) { Cmd c = { CMD_STOP, 0, 0, 0, 0 }; apply(&c); }
        }
        if (xs.spp_id != g_x_spp) {
            g_x_spp = xs.spp_id;
            if (!E.playing && E.pre <= 0) { E.tick = E.sched = xs.spp_beats * TPB; synth_all_off(0); }
        }
        if (xs.start_id != g_x_start) {               /* start / continue: roll on the master's next pulse */
            g_x_start = xs.start_id;
            if (xs.running) {
                if (E.playing) { Cmd c = { CMD_STOP, 0, 0, 0, 0 }; apply(&c); }
                E.tick = E.sched = xs.pos0 * TPB; E.pre = 0;
                g_x_wait = 1;
            }
        }
        if (g_x_wait && !xs.running) g_x_wait = 0;
        if (g_x_wait && xs.g_start >= 0) {            /* the downbeat came: play from where the master is now */
            g_x_wait = 0;
            E.tick = mclk_beat(&xs, heard0) * TPB; E.sched = xs.pos0 * TPB; E.playing = 1;
            if (E.tick - E.sched > TPB) E.sched = E.tick;   /* very late: skip, don't burst */
        }
    } else g_x_wait = 0;
    /* The WAVE4ALL engine does a fixed amount of work per segment, so 128 frames cost a third less
     * than 64. A song without it keeps 64, and sounds exactly as it always did. */
    int jobs = 0, blk = 64;
    for (int t = 0; t < MAX_TRACKS; t++) jobs |= synth_job_on(t) || (g_tvoice[t] && g_teng[t] <= ENG_PLUCK);
    if (jobs) { blk = BLK; if (synth_job_heavy()) jobs_open(); }
    int done = 0;
    while (done < frames) {
        int n = frames - done < blk ? frames - done : blk;
        const Song *s = &g_song;
        midi_out_frame0(heard0 + done / (double)g_rate, g_rate);   /* before anything below queues MIDI */
        int locked = song_trylock();
        if (E.pre > 0 && link_on) { E.pre = 0; E.playing = 1; E.sched = E.tick; g_link_align = 1; }   /* Link sets the start */
        if (E.pre > 0) {                            /* count-in: clicks on the song's beats before the playhead */
            int m = (int)ceil(E.pre * E.spt);
            if (m < n) n = m < 1 ? 1 : m;
            update_params(locked, n);
            if (locked) song_unlock();
            synth_midi_tick(n);
            g_stem_off = done;
            render_seg(out + 2 * done, n);          /* live pads and tails keep sounding */
            click_seg(out + 2 * done, n, E.tick - E.pre, 1);
            E.pre -= n / E.spt;
            if (E.pre <= 1e-6) { E.pre = 0; E.playing = 1; E.sched = E.tick; g_link_align = 1; }
            done += n;
            continue;
        }
        if (locked && E.playing && link_on && !s->loop_on) {
            if (g_link_align) { g_link_beat0 = link_beat; g_link_tick0 = E.tick; g_link_align = 0; }
            else {
                double want = g_link_tick0 + (link_beat - g_link_beat0) * TPB;
                if (want > E.tick) E.tick = E.sched = want;
            }
        }
        double trim = 1;                            /* FOLLOW: play up to 3 % faster / slower to stay on the master's beat */
        if (ext && xs.running && E.playing && locked && !g_x_wait && mclk_bpm(&xs, blk_wall) > 0) {   /* pulses stopped: keep playing, free */
            double want = mclk_beat(&xs, heard0 + done / (double)g_rate) * TPB, err = want - E.tick;
            int lp = s->loop_on && s->loop_len > 0;
            if (lp) {                               /* the loop keeps its own place: lock the phase inside it */
                double L = s->loop_len;
                err = fmod(err, L);
                if (err > L / 2) err -= L;
                if (err < -L / 2) err += L;
            }
            if (!lp && (err < -TPB / 2.0 || err > TPB)) { E.tick = E.sched = want < 0 ? 0 : want; synth_all_off(0); }   /* far off: jump */
            else if (err > 3 && err <= TPB && (!lp || E.tick + err < s->loop_start + s->loop_len)) E.tick += err;   /* behind: catch up, passed notes still play */
            else { double c = err / TPB * 0.5; trim = 1 + (c > 0.03 ? 0.03 : c < -0.03 ? -0.03 : c); }
        }
        double t0 = E.tick;
        /* loop region: cut the segment at the loop end */
        int looping = locked && E.playing && s->loop_on && s->loop_len > 0 && !g_straight;
        double lend = looping ? s->loop_start + s->loop_len : 0;
        if (looping && t0 >= lend) { E.pass++; E.tick = E.sched = t0 = s->loop_start; }
        if (looping && t0 + n / E.spt > lend) { int m = (int)((lend - t0) * E.spt); n = m < 1 ? 1 : m; }
        double t1 = t0 + n / E.spt * trim;
        int tracks = locked ? s->track_count : mix_state.track_count;
        if (E.playing) {
            /* PERFORM launches due now */
            for (int t = 0; t < tracks; t++) {
                Launch *l = &E.ln[t];
                if (l->pend && t0 + 1e-6 >= l->pend_at - n / E.spt) {
                    l->pend = 0; l->mode = l->pend_clip; l->t0 = l->pend_at;
                    if (l->mode != LAUNCH_FOLLOW) synth_note_off(t, -1);
                }
            }
        } else {
            for (int t = 0; t < tracks; t++) if (E.ln[t].pend) { E.ln[t].pend = 0; E.ln[t].mode = E.ln[t].pend_clip; E.ln[t].t0 = 0; }
        }
        PART(-1);
        update_params(locked, n);
        PART(PT_PARAMS);
        if (E.playing && locked) { sched_range(E.sched, t1, t0, 0); E.sched = t1; }
        g_engine_bpm = E.bpm;
        gen_audio(t0, t1, E.spt, E.playing && !g_only, E.bpm, locked);   /* GEN channels: seq4all's engines, on this grid */
        if (locked) song_unlock();
        PART(PT_NOTES);
        if (cmode == MCLK_SEND && E.playing) {
            /* MIDI clock out: 24 pulses per beat (every 4 ticks), each on its own sample.
               Starting (or after a locate): song position, then start (bar 1) or continue. */
            if (!g_clk_on || g_clk_reloc) {
                if (g_clk_on) midi_out_rt(0xFC, 0);
                midi_out_spp((int)floor(t0 / STEP_TICKS + 1e-6), 0);
                midi_out_rt(t0 < 1e-6 ? 0xFA : 0xFB, 0);
                g_clk_on = 1; g_clk_reloc = 0;
            }
            for (double k = ceil(t0 / 4 - 1e-9); k * 4 < t1 - 1e-9; k++) {
                int at = (int)((k * 4 - t0) * E.spt / trim);
                midi_out_rt(0xF8, at < 0 ? 0 : at >= n ? n - 1 : at);
            }
        }
        synth_midi_tick(n);
        g_stem_off = done;
        if (atomic_load_explicit(&g_rec_on, memory_order_relaxed) && E.playing && E.rec_src == REC_CHANNELS && g_rec_buf && g_rec_nch) {
            int w = atomic_load_explicit(&g_rec_frames, memory_order_relaxed), cap = g_rec_cap / g_rec_nch;
            if (w == 0) g_rec_start_tick = t0;
            if (w + n <= cap) { g_rec_w = w; for (int k = 0; k < g_rec_nch; k++) memset(g_rec_buf + 2 * ((size_t)cap * k + w), 0, sizeof(int16_t) * 2 * n); }
        }
        render_seg(out + 2 * done, n);
        if (g_rec_w >= 0) { atomic_store_explicit(&g_rec_frames, g_rec_w + n, memory_order_relaxed); g_rec_w = -1; }
        click_seg(out + 2 * done, n, t0, 0);
        /* recorder: the master (REC_MIX); REC_INPUT is written by the capture callback */
        if (g_rec_buf && ((atomic_load_explicit(&g_rec_on, memory_order_relaxed) && E.playing && E.rec_src == REC_MIX) || atomic_load_explicit(&g_rec_loose, memory_order_relaxed) == 2)) {
            int w = atomic_load_explicit(&g_rec_frames, memory_order_relaxed);
            if (w == 0) g_rec_start_tick = t0;          /* where the recording lands in the song */
            for (int i = 0; i < n && w < g_rec_cap; i++, w++) {
                float l = out[2 * (done + i)], r = out[2 * (done + i) + 1];
                g_rec_buf[2 * w] = (int16_t)(l * 32767); g_rec_buf[2 * w + 1] = (int16_t)(r * 32767);
            }
            atomic_store_explicit(&g_rec_frames, w, memory_order_relaxed);
        }
        if (E.playing) E.tick = t1;
        done += n;
    }
    if (jobs) jobs_close();
    if (g_clk_on && (cmode != MCLK_SEND || !E.playing)) { midi_out_rt(0xFC, 0); g_clk_on = 0; g_clk_reloc = 0; }
    /* publish to the UI */
    for (int t = 0; t < NMETERS; t++) {
        int v = (int)(E.peak[t] * 1000);
        if (v > atomic_load_explicit(&g_play.peak[t], memory_order_relaxed)) atomic_store_explicit(&g_play.peak[t], v, memory_order_relaxed);
        E.peak[t] = 0;
    }
    for (int t = 0; t < MAX_TRACKS; t++) {
        atomic_store_explicit(&g_play.ln_mode[t], t < mix_state.track_count ? E.ln[t].mode : LAUNCH_FOLLOW, memory_order_relaxed);
        atomic_store_explicit(&g_play.ln_pend[t], t < mix_state.track_count && E.ln[t].pend ? E.ln[t].pend_clip : LAUNCH_NONE, memory_order_relaxed);
    }
    atomic_store_explicit(&g_play.tick_x1000, (int64_t)(E.tick * 1000), memory_order_relaxed);
    atomic_store_explicit(&g_play.playing, E.playing || E.pre > 0, memory_order_relaxed);
    atomic_store_explicit(&g_play.countin_x1000, (int)(E.pre * 1000), memory_order_relaxed);
    atomic_store_explicit(&g_play.blk_tick_x1000, (int64_t)(blk_tick * 1000), memory_order_relaxed);
    atomic_store_explicit(&g_play.blk_wall_us, (int64_t)(blk_wall * 1e6), memory_order_relaxed);
    atomic_store_explicit(&g_play.tps_x1000, blk_rolling && E.playing && E.pre <= 0 ? (int)(E.bpm * TPB / 60.0 * 1000) : 0, memory_order_relaxed);
    atomic_store_explicit(&g_play.bpm_x100, (int)lround(E.bpm * 100), memory_order_relaxed);
    atomic_store_explicit(&g_play.metronome, E.metronome, memory_order_relaxed);
    atomic_store_explicit(&g_play.voices, synth_active(), memory_order_relaxed);
}

/* ---- device ---------------------------------------------------------------------- */
static SDL_AudioDeviceID g_dev, g_cap;
static double g_load;

static void callback(void *ud, Uint8 *stream, int len) {
    (void)ud;
    static int ftz;
    if (!ftz) { ftz_on(); ftz = 1; if (D4A_CONSOLE) console_audio_thread(); }
    Uint64 t0 = SDL_GetPerformanceCounter();
    int frames = len / (int)(2 * sizeof(float));
    audio_render((float *)stream, frames);
    double used = (double)(SDL_GetPerformanceCounter() - t0) / SDL_GetPerformanceFrequency();
    double avail = (double)frames / g_rate;
    g_load += (used / avail - g_load) * 0.05;          /* smoothed */
    if (used > avail * 0.9) atomic_fetch_add_explicit(&g_play.late, 1, memory_order_relaxed);
    atomic_store_explicit(&g_play.cpu_x10, (int)(g_load * 1000), memory_order_relaxed);
}

/* RECORD TO PADS: takes the input (1) or the mix (2) while the song may stand still. -1 only asks */
int audio_rec_free(int what) { if (what >= 0) atomic_store(&g_rec_loose, what); return atomic_load(&g_rec_loose); }
/* line / mic input (REC_INPUT): written straight into the record buffer */
static void cap_callback(void *ud, Uint8 *stream, int len) {
    (void)ud;
    const int loose = atomic_load_explicit(&g_rec_loose, memory_order_relaxed) == 1;
    if (!loose && (!atomic_load_explicit(&g_rec_on, memory_order_relaxed) || !atomic_load_explicit(&g_play.playing, memory_order_relaxed))) return;
    if (!g_rec_buf || (!loose && atomic_load_explicit(&g_play.countin_x1000, memory_order_relaxed))) return;   /* not during the count-in */
    const float *in = (const float *)stream;
    int frames = len / (int)(2 * sizeof(float));
    int w = atomic_load_explicit(&g_rec_frames, memory_order_relaxed);
    if (w == 0) g_rec_start_tick = atomic_load_explicit(&g_play.tick_x1000, memory_order_relaxed) / 1000.0;
    for (int i = 0; i < frames && w < g_rec_cap; i++, w++) {
        float l = in[2 * i], r = in[2 * i + 1];
        l = l > 1 ? 1 : l < -1 ? -1 : l; r = r > 1 ? 1 : r < -1 ? -1 : r;
        g_rec_buf[2 * w] = (int16_t)(l * 32767); g_rec_buf[2 * w + 1] = (int16_t)(r * 32767);
    }
    atomic_store_explicit(&g_rec_frames, w, memory_order_relaxed);
}
static float input_tone(void) { static float hz = -1; if (hz < 0) { const char *e = getenv("D4A_TEST") ? getenv("D4A_INPUT_TONE") : NULL; hz = e ? (float)atof(e) : 0; } return hz; }
void audio_test_input(int frames) {
    static double ph, pulse = -1; float buf[2 * 2048]; if (pulse < 0) pulse = getenv("D4A_INPUT_PULSE") ? atof(getenv("D4A_INPUT_PULSE")) : 0;      /* one hit every so many seconds */
    if (input_tone() <= 0 || frames > 2048 || (E.rec_src != REC_INPUT && atomic_load(&g_rec_loose) != 1)) return;
    for (int i = 0; i < frames; i++) { buf[2 * i] = buf[2 * i + 1] = 0.25f * (float)sin(ph) * (pulse ? expf(-(float)fmod(ph / 6.283185307 / input_tone(), pulse) * 18) : 1); ph += 2 * M_PI * input_tone() / g_rate; }
    cap_callback(NULL, (Uint8 *)buf, (int)sizeof(float) * 2 * frames);
}
int audio_input_open(void) {
    if (g_cap || input_tone() > 0) return 0;
    SDL_AudioSpec want = { 0 }, have;
    want.freq = g_rate; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 512; want.callback = cap_callback;
    g_cap = SDL_OpenAudioDevice(NULL, 1, &want, &have, 0);
    if (!g_cap) { d4a_log("input: %s", SDL_GetError()); return -1; }
    SDL_PauseAudioDevice(g_cap, 0);
    d4a_log("input: open, %d Hz", have.freq);
    return 0;
}

/* export_render: buffers of `frames` stereo frames per channel (+ FX A, FX B), or NULL */
void audio_stem_taps(float **bufs) {
    for (int i = 0; i < MAX_TRACKS + 2; i++) g_stem[i] = bufs ? bufs[i] : NULL;
    g_stem_on = bufs != NULL;
}

void audio_lock(void) { if (g_dev) SDL_LockAudioDevice(g_dev); }
void audio_unlock(void) { if (g_dev) SDL_UnlockAudioDevice(g_dev); }

/* offline render (WAV export): the device is locked by the caller */
void audio_offline_start(double tick) {
    /* A just-queued STOP must not silence the first block of the export. */
    Cmd c;
    while (cmd_recv(&c)) apply(&c);
    if (g_clk_on) { midi_out_frame0(now_seconds(), g_rate); midi_out_rt(0xFC, 0); g_clk_on = 0; }   /* gear following us stops too */
    g_offline = 1; midi_out_mute(1);
    synth_all_off(1);
    set_tempo(g_song.bpm);
    memset(&E.key, 0, sizeof E.key);
    memset(E.eqlo, 0, sizeof E.eqlo);
    memset(E.eqhi, 0, sizeof E.eqhi);
    memset(E.tc_env, 0, sizeof E.tc_env);
    memset(ins_state, 0, sizeof ins_state);
    memset(E.tc_gain, 0, sizeof E.tc_gain);
    E.pass = 0; E.playing = 1; E.pre = 0; E.tick = E.sched = tick; E.metronome = 0;
    for (int t = 0; t < MAX_TRACKS; t++) { E.ln[t].mode = LAUNCH_FOLLOW; E.ln[t].pend = 0; }
    fx_init(g_rate); live_init(g_rate); E.lim_gain = 1; E.comp_env = 0; rings_off();
}
void audio_render_only(const uint8_t *mask, int dry_track, float *dry) { g_only = mask; g_dry_track = dry_track; g_dry = dry; g_straight = 1; }
void audio_offline_end(int metronome) {
    E.playing = 0; E.pre = 0; synth_all_off(1); E.metronome = metronome; E.tick = E.sched = 0;
    g_offline = 0; midi_out_mute(0); g_stem_on = 0; g_only = NULL; g_dry = NULL; g_straight = 0; rings_off();
}

int audio_init(int rate, int block, int open_device) {
    g_rate = rate;
    jobs_init();
    E.metronome = 0; E.lim_gain = 1; g_rec_w = -1; rings_off();
    for (int t = 0; t < MAX_TRACKS; t++) { E.ln[t].mode = LAUNCH_FOLLOW; E.ap[t].ci = -1; }
    set_tempo(120);
    if (open_device) {
        SDL_AudioSpec want = { 0 }, have;
        want.freq = rate; want.format = AUDIO_F32SYS; want.channels = 2;
        want.samples = (Uint16)block; want.callback = callback;
        g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
        if (!g_dev) { d4a_log("audio: %s", SDL_GetError()); }
        else { g_rate = have.freq; g_out_latency = (double)have.samples / have.freq; g_block_have = have.samples; d4a_log("audio: %d Hz, block %d, %s", have.freq, have.samples, SDL_GetCurrentAudioDriver()); }
    }
    loud_init(g_rate);
    synth_init(g_rate);
    click_build();
    fx_init(g_rate);
    set_tempo(120);
    atomic_store(&g_play.bpm_x100, 12000);
    if (g_dev) SDL_PauseAudioDevice(g_dev, 0);
    return open_device && !g_dev ? -1 : 0;
}

void audio_close(void) {
    if (g_cap) SDL_CloseAudioDevice(g_cap);
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    g_dev = g_cap = 0;
    jobs_quit();
}
