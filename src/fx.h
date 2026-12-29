/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* fx.h -- the effects a return channel can hold (FX A and FX B in the mixer), since 1.3.4.
 * Each has three settings, 0..127. Type numbers are saved in songs: only ever add at the end. */
#pragma once
#include <stdint.h>
enum { FX_DELAY, FX_REVERB, FX_TAPE, FX_CHORUS, FX_FLANGER, FX_PHASER, FX_DRIVE, FX_CRUSH, FX_GATEVERB, FX_RESON, FX_PAN, FX_FILTER, NFX };
enum { NRETURNS = 2, FX_BLOCK = 128 };
typedef struct {
    uint8_t type, p[3];
    double  spt;                 /* samples per tick */
    double  tick;                /* the playhead, for effects that move in time with the song */
    int     playing, key, major;
} FxSet;
void fx_init(int rate);
/* n (<= FX_BLOCK) samples of `in` through return `unit`, times `ret`, added to `mix`; stem (interleaved
 * stereo) gets a copy. Returns the loudest sample. Audio thread only. */
float fx_render(int unit, const FxSet *s, float in[2][FX_BLOCK], float mix[2][FX_BLOCK], float ret, float *stem, int n);

/* for the screen */
extern const char *const FX_NAME[NFX], *const FX_ABOUT[NFX];
const char *fx_param_name(int type, int i);
const char *fx_param_text(int type, int i, int v, int key, char *b, int n);
const uint8_t *fx_default(int type);          /* the three settings a fresh effect starts with */
