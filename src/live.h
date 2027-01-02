/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* live.h -- effects played with the sticks on PERFORM (and the right stick on the ARRANGE FX layer).
 * Each of the eight stick directions is a slot that holds one of these, plus one setting 0..127.
 * How far the stick is pushed is the amount. Numbers are saved in songs: only ever add at the end. */
#pragma once
#include <stdint.h>
enum { LIVE_OFF, LIVE_CHANNEL, LIVE_HPF, LIVE_LPF, LIVE_BPF, LIVE_FXA, LIVE_FXB, LIVE_REPEAT, LIVE_GATE, LIVE_CRUSH, LIVE_STOP, LIVE_NOISE, LIVE_VOLUME, NLIVE };
enum { LIVE_SLOTS = 8 };         /* left stick: left right up down, right stick: left right up down */
extern const char *const LIVE_NAME[NLIVE], *const LIVE_ABOUT[NLIVE], *const LIVE_SETTING[NLIVE];
const char *live_setting_text(int type, int v, char *b, int n);
int  live_setting_step(int type);                     /* how far one press moves the setting */
int  live_default_setting(int type);
void live_defaults(uint8_t type[LIVE_SLOTS], uint8_t set[LIVE_SLOTS]);    /* as PERFORM was until 1.3.4 */
float live_channel_axis(const uint8_t type[LIVE_SLOTS], int axis, float v);

/* A gesture stores the sounding effect, not its slot. ARRANGE left-stick throws
 * have separate IDs so they can add to a simultaneous right-stick send. */
enum { LIVE_SPANS = 1024, LIVE_THROW_A = 126, LIVE_THROW_B = 127 };
typedef struct { uint8_t type, set, amount; } LiveAxis;
typedef struct { int32_t start, end; LiveAxis axis[4]; } LiveSpan;
typedef struct { int n; LiveSpan span[LIVE_SPANS]; } LiveLane;
const LiveSpan *live_at(const LiveLane *lane, double tick);

/* audio thread */
typedef struct { float amt[NLIVE]; uint8_t set[NLIVE]; } LiveMix;         /* 0..1 per effect */
void live_collect(LiveMix *m, const uint8_t type[LIVE_SLOTS], const uint8_t set[LIVE_SLOTS], const float stick[4], int from);
void live_replay(LiveMix *m, float thrown[2], const LiveSpan *v);
void live_init(int rate);
void live_render(float mix[2][128], int n, const LiveMix *m, int on, double spt, double tick, int playing);
