/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 *
 * s4a_view.h: read-only snapshots of the engines for a front-end that is not the FM-1's screen (the R36 port).
 * The engines keep their state private; these small views are filled on request and change nothing. Built only
 * with S4A_VIEW defined (the R36 Makefile does), so the firmware is untouched. */
#pragma once
#include <stdint.h>

#ifdef S4A_VIEW

#define S4AV_TRACKS 8
#define S4AV_STEPS 64

typedef struct {
    uint8_t on, vel, chance, roll, chord, cond, accent, slide, note;
    int8_t push;
} S4AStepView;

typedef struct {
    uint8_t len, rate, dir, part, type, voice, lock, mute, solo, vel, gate;
    int8_t transpose;
} S4ATrackView;

typedef struct {
    S4ATrackView tr[S4AV_TRACKS];
    S4AStepView st[S4AV_TRACKS][S4AV_STEPS];
    int8_t sel, page, view, kpage;
    uint8_t running;
    int8_t play_pos[S4AV_TRACKS];
    uint8_t play_live[S4AV_TRACKS];
    uint32_t pulse;
} S4ASeqView;
void seq_view(S4ASeqView *v);
void seq_toggle_mute(int track);
void seq_toggle_solo(int track);

typedef struct {
    float x, y, vx, vy;
    uint8_t type, alive, life, flash;
} S4APtView;

typedef struct {
    S4APtView pt[64];
    int n;
    uint8_t count, type, world, octaves;
    int8_t grav, bounce, energy;
    uint8_t pegs_n;
    float pegs[48][2];
    uint8_t running;
} S4APartView;
void particles_view(S4APartView *v);
void particles_wind(float vx, float vy);      /* the R36's left stick: an extra push on every particle */
void particles_gravity(int g);                /* -100..100, as K2 */
void particles_clear(void);
void particles_remove_one(void);
void particles_fill(void);                   /* top up to BC.count, for a fresh page */

typedef struct {
    uint8_t root, q, bass, fn, has_chord, ntones, tones[8];
    char roman[16], symbol[24];
    int8_t ci;
    uint8_t prog, nprog;
    int8_t step_root[16];
    uint8_t step_q[16], step_beats[16];
    uint8_t running;
    uint16_t beat_ms;
} S4AMoodsView;
void moods_view(S4AMoodsView *v);

typedef struct {
    int16_t at, len;              /* pulses from the phrase start, and length */
    int8_t deg;
    uint8_t vel, flags;
} S4ANoteView;

typedef struct {
    S4ANoteView phr[128];
    int n;
    uint8_t style, density, leaps, repeat, phrase;
    int8_t reg;
    uint8_t running;
    int8_t cur_note;
    uint16_t play;                /* pulses into the phrase */
    uint16_t len;                 /* the phrase's length, pulses */
} S4ATunesView;
void tunes_view(S4ATunesView *v);

typedef struct {
    char name[24];
    uint8_t style, sec, parts, build_bars, dens, running;
    uint16_t build;               /* 0..1000 */
    char prog[28];
} S4ASongView;
void song_view(S4ASongView *v);

typedef struct {
    uint8_t algo, lock, dens, range, len, rate;
    int8_t deg[32];
    uint8_t on[32], vel[32], n;
    int8_t pos;
    uint8_t running;
} S4ADiceView;
void dice_view(S4ADiceView *v);

typedef struct {
    char name[24], credit[32];
    uint8_t brk, chop, ghosts, feel, loop, bars, slices, running;
    int8_t cur16;
    uint8_t hits[6][64];          /* kick, snare, ghost, hat, ride, perc, over loop16() 16ths */
    uint8_t n16;
} S4ABreaksView;
void breaks_view(S4ABreaksView *v);

#endif
