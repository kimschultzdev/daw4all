/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* gen_view.h -- one read-only snapshot of a GEN engine, for the picture the GEN tab draws.
 * seq4all's own views (s4a_view.h) plus the names and settings they do not carry. Plain C data. */
#pragma once
#ifndef S4A_VIEW
#define S4A_VIEW
#endif
#include "../third_party/seq4all/core/s4a_view.h"

#define GEN_SETS 5
enum { GM_STEPS, GM_PARTICLES, GM_HARMONY, GM_MELODY, GM_SONG, GM_ALEATORIC, GM_BREAKBEAT };   /* seq4all's mode order */

typedef struct {
    int mode;
    union {                                  /* the member that belongs to `mode` */
        S4ASeqView seq;
        S4APartView part;
        S4AMoodsView moods;
        S4ATunesView tunes;
        S4ADiceView dice;
        S4ABreaksView brk;
    } e;
    char title[28], info[44];                /* the picture's two captions */
    char nickname[16];                       /* HARMONY: the progression's everyday name, "" elsewhere */
    char degree[16][12];                     /* HARMONY: the chords' functions in the key, as roman numerals */
    int  nset;                               /* settings that have no knob */
    char set_label[GEN_SETS][16], set_value[GEN_SETS][20];
    int8_t set_pct[GEN_SETS];                /* 0..100: a bar shows where it stands; -1: a choice from a list */
    char name[32][16];                       /* STEPS: tracks, HARMONY: chords, ALEATORIC: the steps' notes */
    float box[4];                            /* PARTICLES: x0 y0 x1 y1 of the physics box */
    int  scale_n;                            /* PARTICLES: scale notes per octave */
} GenView;
