/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * theme: the colour sets and the Frutiger Aero backgrounds (sky, swooshes, soap bubbles). */
#pragma once
#include <stdint.h>

enum { DECO_BUBBLES, DECO_SWOOSH, DECO_AURORA, DECO_PETALS, DECO_GRID, DECO_NONE };
typedef struct {
    const char *name;
    uint16_t sky0, sky1, sky2;       /* background: top, middle, bottom */
    uint16_t glass;                  /* panel tint */
    uint16_t accent, accent2, accent3;
    uint16_t text, dim, on_accent;   /* text on glass, quiet text, text on a jelly button */
    uint16_t cell, cell_line, beat;  /* the sequencer grid */
    uint16_t play;                   /* playhead */
    uint8_t dark;
    uint8_t deco;
} Theme;
#define NTHEMES 9
extern const Theme THEMES[NTHEMES];
extern const Theme *TH;
void theme_set(int i);
void theme_bg(uint32_t t);           /* paint the background into the current band; t = animation time in ms */
uint16_t theme_part_color(int part); /* one colour per MIDI part */
uint16_t theme_track_color(int i);   /* 8 track colours */
