/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* midiclock.h -- MIDI clock IN: tempo and song position from an external master.
 *
 * The MIDI reader thread feeds every realtime byte (0xF8 clock, 0xFA start,
 * 0xFB continue, 0xFC stop) and every song position pointer with the time it
 * was read. A straight line is fitted through the last 48 clock pulses (two
 * beats): its slope is the tempo and it says where the master's beat is at
 * any moment, so USB / WiFi jitter on single pulses cancels out.
 *
 * The audio thread reads a snapshot (seqlock, never waits) once per block.
 * Plain C, no SDL: test/midiclock.c checks it on its own. */
#pragma once
#include <stdint.h>

typedef struct {
    double   a, b;          /* fit: pulse g arrives at a + b * (g - g_last) seconds; b = seconds per pulse */
    int64_t  g_last;        /* index of the last pulse (counts up forever, -1 = none yet) */
    double   t_last;        /* when it arrived */
    int      n;             /* pulses in the fit */
    int      running;       /* the master is playing (start / continue seen, no stop since) */
    int64_t  g_start;       /* the pulse that is the song position pos0 (-1 = the next pulse) */
    double   pos0;          /* beats */
    unsigned start_id, stop_id, spp_id;   /* change on each start or continue / stop / song position */
    double   spp_beats;     /* last song position pointer, in beats */
} MclkSnap;

void   mclk_reset(void);
void   mclk_byte(uint8_t b, double t);           /* reader thread: 0xF8 / 0xFA / 0xFB / 0xFC */
void   mclk_spp(int sixteenths, double t);       /* reader thread: 0xF2 lsb msb */
int    mclk_get(MclkSnap *out);                  /* any thread: 1 = copied */
double mclk_bpm(const MclkSnap *s, double now);  /* 0 = no steady clock right now */
double mclk_beat(const MclkSnap *s, double w);   /* the master's song position (beats) at clock time w */
