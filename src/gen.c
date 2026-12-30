/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* gen.c -- GEN channels: seq4all's engines (STEP SEQUENCER, PARTICLES, HARMONY, MELODY, ALEATORIC,
 * BREAKBEAT, and the older SONG) play daw4all channels live, in time with the song, and PRINT turns what they played into
 * a normal clip.
 *
 * A channel follows one engine (Track.gen) and, if wanted, only one of its parts (Track.gen_part:
 * LEAD, BASS, CHORDS...). An engine runs while at least one channel follows it.
 *
 * Timing: the engines run on the AUDIO thread. Each 64-frame segment, the song ticks it covers
 * become seq4all pulses (96 per beat = GEN_PPT per daw4all tick) and every note lands on its exact
 * sample, on daw4all's grid -- so loops, locate and Ableton Link all apply to GEN channels too.
 * The UI changes engine settings between gen_lock()/gen_unlock(); the audio thread only tries
 * the lock and, if the UI holds it, catches up in the next segment (no waiting, no glitch). */
#include "daw.h"
#include "gen_core.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

void synth_note_on(int t, int note, int vel, int delay, int gate);
#define GEN_PPT (96 / TPB)                  /* seq4all pulses per daw4all tick */
_Static_assert(96 % TPB == 0, "seq4all runs at 96 pulses per beat");
void synth_note_off(int t, int note);

static atomic_flag g_gl = ATOMIC_FLAG_INIT;
static _Atomic int g_ready;   /* gen_init done: the audio thread may run the engines */
void gen_lock(void) { while (atomic_flag_test_and_set_explicit(&g_gl, memory_order_acquire)) {} }
void gen_unlock(void) { atomic_flag_clear_explicit(&g_gl, memory_order_release); }
static int gen_trylock(void) { return !atomic_flag_test_and_set_explicit(&g_gl, memory_order_acquire); }

/* ---- audio thread state -------------------------------------------------------------------- */
static int8_t  r_mode[MAX_TRACKS], r_part[MAX_TRACKS];   /* routing snapshot: -1 = not a GEN channel */
static int     r_count;
static double  g_seg_t0;                                  /* song tick where the current segment starts */
static int     g_delay;                                   /* the note being sent lands here in the segment */
static double  g_tick;                                    /* ... at this song tick */
static int64_t g_next = -1;                               /* next pulse to run */
static int     g_was_playing;
static uint8_t g_want_prev[16];
static int8_t r_octave[16];
static uint8_t a_held[MAX_TRACKS][128];                   /* notes each GEN channel holds right now */
static double  g_abs;                                     /* song ticks played since start (grows through loops) */
static _Atomic int64_t g_abs_x16;                         /* ... for the UI (PRINT), in 1/16 ticks */

/* release what a channel still holds (engine stopped, re-routed, transport stopped) */
static uint8_t a_any[MAX_TRACKS];         /* the channel may hold notes: nothing to look through otherwise */
static void release_held(int t) {
    if (!a_any[t]) return;
    a_any[t] = 0;
    for (int n = 0; n < 128; n++) if (a_held[t][n]) { a_held[t][n] = 0; synth_note_off(t, n); }
}

/* audio -> UI: notes as they were played, for PRINT */
typedef struct { float tick; double abs; uint8_t t, note, vel; } CapNote;
#define CAPN 4096
static CapNote cap_q[CAPN];
static _Atomic unsigned cap_head, cap_tail;

/* ---- a drum kit on a GEN channel (sounds picked in 1.3.4 or later; older songs keep what they had) --------
 * The engines' own drums go to their pads. The melodic engines send notes of the scale, and most of those
 * are no pad: PARTICLES lost three notes in four on a kit, MELODY and ALEATORIC all of them. Each step of
 * the key gets a drum: the root the kick, the fifth the snare, the third the closed hat, the seventh the
 * open hat. A melody leans on root and fifth on the strong beats, so its phrase comes out as a beat.
 * The step sequencer has drum lanes: its bass and chord lanes stay out of a kit unless PART asks for them
 * (the bass played TOM L). */
static uint8_t r_kit[MAX_TRACKS];                         /* 0 = no kit, else 1 + the song's key */
static double  k_tick[MAX_TRACKS][128];                   /* when each pad was last struck */
static int kit_note(int t, int src, int part, int note) { /* -1: not for a kit */
    static const uint8_t DRUM[12] = { 36, 37, 70, 42, 42, 47, 56, 38, 63, 63, 46, 46 };
    if (part == gc_part_drums()) return note;
    if (src == gc_mode_src(GM_STEPS) && r_part[t] < 0) return -1;
    return DRUM[(note + 12 - (r_kit[t] - 1)) % 12];
}

static int g_ui_edit;                     /* under the lock: a UI edit is running, not the audio thread */
static void on_note(int src, int part, int note, int vel) {
    for (int t = 0; t < r_count; t++) {
        if (r_mode[t] < 0 || !gc_mode_takes(r_mode[t], src)) continue;
        if (r_part[t] >= 0 && r_part[t] != part) continue;
        int out_note = note + g_song.tr[t].gen_octave * 12;
        out_note = out_note < 0 ? 0 : out_note > 127 ? 127 : out_note;
        if (r_kit[t]) {
            if ((out_note = kit_note(t, src, part, note)) < 0) continue;
            if (vel && k_tick[t][out_note] == g_tick && a_held[t][out_note]) continue;    /* two notes of a chord on one drum: one stroke */
            if (vel) k_tick[t][out_note] = g_tick;
        }
        if (vel) { synth_note_on(t, out_note, vel, g_delay, -1); a_held[t][out_note] = a_any[t] = 1;
                   if (g_notelog) fprintf(stderr, "notelog gen %d %.2f %d\n", t, g_tick, r_kit[t] ? out_note : note); }
        else {
            if (!a_held[t][out_note]) continue;
            if (g_ui_edit) cmd_send((Cmd){ CMD_NOTE_OFF, t, out_note, 0, 0 });   /* the voices belong to the audio thread */
            else synth_note_off(t, out_note);
            a_held[t][out_note] = 0;
        }
        unsigned h = atomic_load_explicit(&cap_head, memory_order_relaxed);
        if (h - atomic_load_explicit(&cap_tail, memory_order_acquire) < CAPN) {
            cap_q[h % CAPN] = (CapNote){ (float)g_tick, g_abs + (g_tick - g_seg_t0), (uint8_t)t, (uint8_t)out_note, (uint8_t)vel };
            atomic_store_explicit(&cap_head, h + 1, memory_order_release);
        }
    }
}

/* one render segment [t0, t1) of song ticks; locked = the song lock is held */
void gen_audio(double t0, double t1, double spt, int playing, double bpm, int locked) {
    if (!atomic_load_explicit(&g_ready, memory_order_acquire)) return;
    if (locked) {
        const Song *s = &g_song;
        for (int t = s->track_count; t < r_count; t++) release_held(t);   /* channel deleted */
        r_count = s->track_count;
        for (int t = 0; t < r_count; t++) {
            int8_t m = (int8_t)(s->tr[t].gen ? s->tr[t].gen - 1 : -1), pt = (int8_t)(s->tr[t].gen_part ? s->tr[t].gen_part - 1 : -1);
            int octave = s->tr[t].gen_octave;
            uint8_t kit = track_kit(&s->tr[t]) && s->tr[t].voice ? (uint8_t)(1 + s->key % 12) : 0;
            if (m != r_mode[t] || pt != r_part[t] || octave != r_octave[t] || kit != r_kit[t]) release_held(t); /* re-routed or transposed: release old notes */
            r_kit[t] = kit;
            r_mode[t] = m; r_part[t] = pt; r_octave[t] = (int8_t)octave;
        }
    }
    if (!gen_trylock()) return;
    uint8_t want[16] = { 0 };
    int any = 0;
    for (int t = 0; t < r_count; t++) if (r_mode[t] >= 0 && r_mode[t] < 16) { want[r_mode[t]] = 1; any = 1; }
    for (int m = 0; m < gc_modes(); m++)
        if (want[m] != g_want_prev[m]) { gc_run(m, want[m]); g_want_prev[m] = want[m]; }
    gc_set_bpm(bpm);
    if (!playing || !any) {
        if (gc_playing()) { g_delay = 0; g_tick = t0; g_seg_t0 = t0; gc_stop(); }
        for (int t = 0; t < MAX_TRACKS; t++) release_held(t);
        g_was_playing = playing;
        g_next = -1;
        gen_unlock();
        return;
    }
    int64_t p0 = (int64_t)ceil(t0 * GEN_PPT - 1e-9), p1 = (int64_t)ceil(t1 * GEN_PPT - 1e-9);
    /* (re)start: transport start, locate, loop wrap, or a GEN channel just appeared */
    if (!g_was_playing || !gc_playing() || g_next < 0 || g_next > p0 + 1 || g_next < p0 - 96) {
        g_delay = 0; g_tick = t0;
        gc_start((uint32_t)(p0 < 0 ? 0 : p0));
        g_next = p0;
    }
    g_was_playing = 1;
    g_seg_t0 = t0;
    for (int64_t p = g_next; p < p1; p++) {
        double d = ((double)p / GEN_PPT - t0) * spt;
        g_delay = d > 0 ? (int)d : 0;
        g_tick = (double)p / GEN_PPT;
        gc_pulse((uint32_t)p);
    }
    if (p1 > g_next) g_next = p1;
    g_abs += t1 - t0;
    atomic_store_explicit(&g_abs_x16, (int64_t)(g_abs * 16), memory_order_relaxed);
    gen_unlock();
}

/* ---- UI side ------------------------------------------------------------------------------- */
/* every note the GEN channels played, kept per channel (newest last), for PRINT */
typedef struct { float t0, t1; double abs; uint8_t note, vel; } Played;
#define PLAYED_MAX 2048
static Played g_played[MAX_TRACKS][PLAYED_MAX];
static int g_np[MAX_TRACKS];
static float g_open[MAX_TRACKS][128];     /* start tick of a note still sounding, < 0 = none */
static uint8_t g_open_vel[MAX_TRACKS][128];
static double g_open_abs[MAX_TRACKS][128];
static uint32_t g_toast_seen;

/* The engines' patterns, knobs and switches live outside the song (undo does not copy them), so a song
 * carries a number for them: NEW keeps the old ones under it and starts from the fresh state, and
 * undoing NEW gets them back. */
static uint8_t g_fresh[16384]; static int g_fresh_n;
static struct { uint32_t id; int n; uint8_t b[16384]; } g_kept[3];
void gen_keep(uint32_t id) { gen_lock(); g_kept[id % 3].n = gc_save(g_kept[id % 3].b, sizeof g_kept[0].b); gen_unlock(); g_kept[id % 3].id = id; }
void gen_reset(void) { gen_lock(); gc_load(g_fresh, g_fresh_n); gen_unlock(); }
void gen_restore(uint32_t id) {
    if (g_kept[id % 3].id != id || !g_kept[id % 3].n) { gen_reset(); return; }
    gen_lock(); gc_load(g_kept[id % 3].b, g_kept[id % 3].n); gen_unlock();
}
void gen_init(void) {
    gc_init(on_note);
    g_fresh_n = gc_save(g_fresh, sizeof g_fresh);
    for (int t = 0; t < MAX_TRACKS; t++) for (int n = 0; n < 128; n++) g_open[t][n] = -1;
    atomic_store(&g_ready, 1);
}

static void played_add(int t, float t0, float t1, double abs, int note, int vel) {
    if (g_np[t] == PLAYED_MAX) { memmove(g_played[t], g_played[t] + PLAYED_MAX / 4, sizeof(Played) * (PLAYED_MAX - PLAYED_MAX / 4)); g_np[t] -= PLAYED_MAX / 4; }
    g_played[t][g_np[t]++] = (Played){ t0, t1, abs, (uint8_t)note, (uint8_t)vel };
}

/* the notes the audio thread captured since the last call -> g_played / g_open */
static void gen_drain(void) {
    unsigned tl = atomic_load_explicit(&cap_tail, memory_order_relaxed);
    unsigned hd = atomic_load_explicit(&cap_head, memory_order_acquire);
    for (; tl != hd; tl++) {
        CapNote c = cap_q[tl % CAPN];
        if (c.t >= MAX_TRACKS || c.note > 127) continue;
        float *o = &g_open[c.t][c.note];
        /* 1.26: a note's length is measured in elapsed time (abs), not song ticks: a note held
         * over the loop end ends "before" it started in song time and used to print 1 tick long */
        double dur = *o >= 0 ? c.abs - g_open_abs[c.t][c.note] : 0;
        if (dur < 1) dur = 1;
        if (c.vel) {
            if (*o >= 0) played_add(c.t, *o, *o + (float)dur, g_open_abs[c.t][c.note], c.note, g_open_vel[c.t][c.note]);
            *o = c.tick; g_open_vel[c.t][c.note] = c.vel; g_open_abs[c.t][c.note] = c.abs;
        } else if (*o >= 0) {
            played_add(c.t, *o, *o + (float)dur, g_open_abs[c.t][c.note], c.note, g_open_vel[c.t][c.note]);
            *o = -1;
        }
    }
    atomic_store_explicit(&cap_tail, tl, memory_order_release);
}
/* once per frame: drain the played notes, run the physics engines, follow the song's key */
void gen_frame(void) {
    gen_drain();
    gen_lock();
    gc_set_key(g_song.key, g_song.scale == 0);
    gc_bg((uint32_t)(uint64_t)(now_seconds() * 1000));   /* wraps: a clock that counts from 1970 does not fit 32 bits */
    const char *a, *b;
    uint32_t seq = gc_toast(&a, &b);
    gen_unlock();
    if (seq != g_toast_seen) { g_toast_seen = seq; if (a[0]) ui_toast("%s  %s", a, b); }
}

int gen_modes(void) { return gc_modes(); }
int gen_mode_selectable(int mode) { return gc_mode_selectable(mode); }
const char *gen_mode_name(int m) { return gc_mode_name(m); }
int gen_parts(void) { return gc_parts(); }
const char *gen_part_name(int p) { return gc_part_name(p); }

void gen_knobs(int m, char label[4][16], char value[4][16], int pct[4]) { gen_lock(); gc_knobs(m, label, value, pct); gen_unlock(); }
static void edit_begin(void) { gen_lock(); g_ui_edit = 1; }
static void edit_end(void) { g_ui_edit = 0; gen_unlock(); }
void gen_turn(int m, int knob, int delta) { edit_begin(); gc_turn(m, knob, delta); edit_end(); }
void gen_view(int m, GenView *v) { gen_lock(); gc_view(m, v); gen_unlock(); }
void gen_set_turn(int m, int i, int dir) { edit_begin(); gc_set_turn(m, i, dir); edit_end(); }
void gen_seq_focus(int track, int step) {
    if (gc_seq_focused() == (track < 0 || step < 0 ? -1 : track * S4AV_STEPS + step)) return;   /* every frame: no lock */
    edit_begin(); gc_seq_focus(track, step); edit_end();
}
void gen_seq_toggle(int track, int step) { edit_begin(); gc_seq_toggle(track, step); edit_end(); }
void gen_seq_mute(int track) { edit_begin(); gc_seq_mute(track); edit_end(); }
int gen_seq_note(int track, int step, int *part) { gen_lock(); int n = gc_seq_note(track, step, part); gen_unlock(); return n; }
const char *gen_trick_name(int m, int t) { return gc_trick_name(m, t); }
int gen_trick_on(int m, int t) { return gc_trick_on(m, t); }
int gen_trick(int m, int t) { gen_lock(); int r = gc_trick(m, t); gen_unlock(); return r; }
int gen_running(int m) { return gc_running(m); }
void gen_panic(void) { gen_lock(); gc_panic(); gen_unlock(); }

/* PRINT: the notes channel t played in the loop (loop on) or in the last `bars` whole bars
 * before the playhead become a MIDI clip at the same place, so it lines up with the song.
 * If that place is taken on the channel, the clip goes after the channel's last clip. */
int gen_print(int t, int bars) {
    if (t < 0 || t >= g_song.track_count) return -1;
    double now = atomic_load(&g_play.tick_x1000) / 1000.0;
    int32_t a, len;
    if (g_song.loop_on && g_song.loop_len > 0) { a = g_song.loop_start; len = g_song.loop_len; }
    else {
        int32_t bar_now = (int32_t)(now / BAR_TICKS);
        if (bar_now < 1) bar_now = (int32_t)ceil(now / BAR_TICKS);
        len = bars * BAR_TICKS;
        a = bar_now * BAR_TICKS - len;
        if (a < 0) { a = 0; }
    }
    if (len > MAX_CLIP_BARS * BAR_TICKS) len = MAX_CLIP_BARS * BAR_TICKS;
    /* only the most recent pass over [a, a + len): a loop plays it again and again (maybe with other
     * engines or settings each time); before 1.25 every pass was printed on top of each other */
    gen_drain();                                       /* 1.26: up to the note GEN just played, not a frame behind */
    double abs_now = atomic_load_explicit(&g_abs_x16, memory_order_relaxed) / 16.0;
    double span = g_song.loop_on && g_song.loop_len > 0 ? len : now - a;
    double abs_from = abs_now - span - 0.5;
    /* gather */
    static Note tmp[MAX_NOTES];
    static Played all[PLAYED_MAX + 128];
    int na = 0;
    for (int i = 0; i < g_np[t]; i++) all[na++] = g_played[t][i];
    for (int k = 0; k < 128; k++)                      /* 1.26: notes still sounding (pads, long chords) count too */
        if (g_open[t][k] >= 0) all[na++] = (Played){ g_open[t][k], g_open[t][k] + (float)(abs_now - g_open_abs[t][k] > 1 ? abs_now - g_open_abs[t][k] : 1),
                                                     g_open_abs[t][k], (uint8_t)k, g_open_vel[t][k] };
    int sw = swing_pct(&g_song, t);
    int n = 0;
    for (int i = 0; i < na && n < MAX_NOTES; i++) {
        const Played *p = &all[i];
        if (p->t0 < a || p->t0 >= a + len || p->abs < abs_from) continue;
        /* 1.26: GEN plays at the times it chooses (its own swing included); a clip's notes get the
         * song's swing on playback, so the print stores them un-swung to sound where they did */
        double s0 = swing_unwarp(p->t0, sw), s1 = swing_unwarp(p->t1, sw);
        int st = (int)lround(s0 - a), ln = (int)lround(s1 - s0);
        if (st >= len) continue;
        if (ln < 1) ln = 1;
        if (st + ln > len) ln = len - st;
        tmp[n++] = (Note){ (uint16_t)st, (uint16_t)ln, p->note, p->vel ? p->vel : 100 };
    }
    if (!n) return -2;
    int32_t at = a;
    if (clip_in_bar_range(t, at, at + len) >= 0) {   /* taken: after the channel's last clip */
        int32_t end = 0;
        for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].track == t && g_song.clip[i].start + g_song.clip[i].len > end)
            end = g_song.clip[i].start + g_song.clip[i].len;
        at = (end + BAR_TICKS - 1) / BAR_TICKS * BAR_TICKS;
    }
    undo_push(0);
    song_lock();
    int ci = clip_alloc(t, at, len, CLIP_MIDI);
    if (ci >= 0) {
        Clip *c = &g_song.clip[ci];
        memcpy(c->notes, tmp, sizeof(Note) * n);
        c->nnotes = (uint16_t)n;
        song_sort_notes(c);
    }
    song_unlock();
    return ci;
}

/* the engines' patterns go into the song file as one hex line */
void gen_write(FILE *f) {
    static uint8_t buf[16384];
    gen_lock();
    int n = gc_save(buf, sizeof buf);
    gen_unlock();
    if (n <= 0) return;
    fprintf(f, "gen4all ");
    for (int i = 0; i < n; i++) fprintf(f, "%02x", buf[i]);
    fprintf(f, "\n");
}
/* what gen_write() would save, hashed: autosave notices edits made only on the GEN tab */
uint32_t gen_hash(void) {
    static uint8_t buf[16384];
    gen_lock();
    int n = gc_save(buf, sizeof buf);
    gen_unlock();
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) h = (h ^ buf[i]) * 16777619u;
    return h;
}
void gen_read(const char *hex) {
    static uint8_t buf[16384];
    int n = 0;
    while (hex[0] && hex[1] && n < (int)sizeof buf) {
        unsigned v;
        if (sscanf(hex, "%2x", &v) != 1) break;
        buf[n++] = (uint8_t)v;
        hex += 2;
    }
    gen_lock();
    gc_load(buf, n);
    gen_unlock();
}
