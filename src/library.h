/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* library.h -- favorites, recent sounds, drum kits of your own, the groove (library.c); made hits (drumgen.c). */
#pragma once
#include "song.h"
void library_open(const char *data);
void library_save(void);
int  library_list(int plug, int recent, const int **id);        /* ids of the preset menu: favorites (0), recent (1) */
int  library_fav(int plug, int id);
int  library_fav_toggle(int plug, int id);
void library_used(int plug, int id);
int  library_kits(void);
const char *library_kit(int i);
int  library_kit_find(const char *name);
int  library_kit_put(Track *n, int i);                          /* loads its pads; 0 = cannot be read */
int  library_kit_save(const char *name, const Track *tr);
typedef struct { int on; float at[16]; uint8_t vel[16]; } Groove;       /* per 1/16 of a bar: ticks off the grid, loudness (0 = nothing was there) */
extern Groove g_groove;

enum { GEN_STYLES = 7 };
extern const char *const drumgen_style[GEN_STYLES];
int drumgen(int style, int pad, uint32_t seed, float **stereo);         /* one hit for a pad of sample4all; its frames at g_rate, 0 = no memory */
