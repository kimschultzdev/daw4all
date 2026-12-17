/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
 * link.h -- the C interface to Ableton Link (src/link.cpp). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void   link_enable(int on);
int    link_enabled(void);
int    link_peers(void);
double link_tempo(void);
void   link_set_tempo(double bpm);
int    link_audio_beat(double latency_s, double *beat, double *bpm);   /* audio thread */
#ifdef __cplusplus
}
#endif
