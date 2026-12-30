/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* gen_core.h -- the plain-C surface of seq4all's engines inside daw4all (gen_core.c).
 * Nothing from seq4all's or daw4all's headers leaks through here. */
#pragma once
#include <stdint.h>
#include "gen_view.h"

#define GC_PPQN 96   /* seq4all pulses per beat (daw4all ticks x 4) */

typedef void (*gc_note_fn)(int src, int part, int note, int vel);   /* vel 0 = note off */

void gc_init(gc_note_fn fn);
int  gc_modes(void);                     /* STEP SEQUENCER .. BREAKBEAT (gen_view.h GM_*) */
int  gc_mode_selectable(int m);          /* SONG remains loadable for old tracks but is not in the chooser */
const char *gc_mode_name(int m);
int  gc_mode_takes(int m, int src);
int  gc_parts(void);
int  gc_part_drums(void);                /* the part the engines' drums are sent on */
int  gc_mode_src(int m);                 /* the src of its notes */
const char *gc_part_name(int p);
int  gc_running(int m);
void gc_run(int m, int on);
void gc_set_key(int key, int minor);
void gc_set_bpm(double bpm);
void gc_start(uint32_t pulse);
void gc_stop(void);
int  gc_playing(void);
void gc_pulse(uint32_t pulse);
void gc_bg(uint32_t ms);
void gc_panic(void);
void gc_knobs(int m, char label[4][16], char value[4][16], int pct[4]);
void gc_turn(int m, int knob, int delta);   /* 0..3 K1..K4, 4 SELECT, 5 ALGO, 6 PRESET */
void gc_page(int m, int dir);
void gc_view(int m, GenView *v);
void gc_set_turn(int m, int i, int dir);  /* setting i of the view, one value up or down */
/* STEP SEQUENCER cursor: while a step is focused, the four knobs are that step's. -1 = the track's */
void gc_seq_focus(int track, int step);
int  gc_seq_focused(void);                /* track * 64 + step, or -1 */
void gc_seq_toggle(int track, int step);
void gc_seq_mute(int track);
int  gc_seq_note(int track, int step, int *part);   /* the MIDI note a step sends, -1 if it is off */
const char *gc_trick_name(int m, int t);
int  gc_trick_on(int m, int t);
int  gc_trick(int m, int t);             /* 0 off, 1 on, 2 one-shot fired */
uint32_t gc_toast(const char **a, const char **b);
int  gc_save(uint8_t *buf, int max);
void gc_load(const uint8_t *buf, int len);
