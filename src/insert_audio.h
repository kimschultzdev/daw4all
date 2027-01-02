/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Included by audio.c. Only the monitor request crosses threads here. */
#include "insert_eq.h"
static atomic_int ins_monitor;
void insert_monitor(int track, int band) {
    atomic_store(&ins_monitor, band < 0 ? 0 : 1 + track * 3 + band);
}
typedef struct {
    float z[3][2][2], power_in, power_out, match;
    int listen;
} InsertState;
static InsertState ins_state[MAX_TRACKS];
static void ins_process_eq(InsertState *st, const float *v, int listen, float y[2][BLK], int n) {
    for (int b = 0; b < 3; b++) {
        int k = INS_FREQ + 3*b;
        if (listen ? b+1 != listen : v[k+1] == 64) {
            memset(st->z[b], 0, sizeof st->z[b]); continue;
        }
        InsBell eq = ins_bell(ins_hz(v[k]), listen ? 0 : ins_db(v[k+1]), ins_q(v[k+2]), g_rate);
        float a = 1 / (1 + eq.g * (eq.g + eq.k)), h = eq.g * a;
        for (int c = 0; c < 2; c++) {
            float s = st->z[b][c][0], l = st->z[b][c][1];
            for (int i = 0; i < n; i++) {
                float x = y[c][i], bp = a*s + h*(x-l), lp = l + eq.g*bp;
                s = 2*bp - s; l = 2*lp - l;
                y[c][i] = listen ? bp*eq.k : x + eq.gain*eq.k*bp;
            }
            st->z[b][c][0] = s; st->z[b][c][1] = l;
        }
    }
}
static void ins_drive(float drive, float y[2][BLK], int n) {
    float g = exp2f(drive * (4.f/127));
    for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) {
        float x = y[c][i] * g;
        y[c][i] = x / (1 + fabsf(x));
    }
}
/* Stereo-linked energy ratio, bounded to +/-12 dB, frozen over silence.
 * Smooth power over 180 ms and slew gain over 80 ms before parallel mixing. */
static void ins_blend(InsertState *st, const float *v, float dry[2][BLK], float y[2][BLK], int n) {
    float wet = v[INS_WET] / 127.f, gain = st->match > 0 ? st->match : 1, target = gain;
    if (v[INS_MATCH]) {
        float a = 0, b = 0;
        for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) {
            a += dry[c][i]*dry[c][i]; b += y[c][i]*y[c][i];
        }
        float w = 1 - expf(-n / (.18f * g_rate));
        st->power_in += w*(a/n - st->power_in); st->power_out += w*(b/n - st->power_out);
        if (st->power_out > 1e-9f) target = fminf(4, fmaxf(.25f, sqrtf(st->power_in/st->power_out)));
    } else { gain = target = 1; st->power_in = st->power_out = 0; }
    float slew = 1 / (.08f * g_rate);
    for (int i = 0; i < n; i++) {
        gain += (target - gain) * slew;
        for (int c = 0; c < 2; c++) y[c][i] = (1-wet)*dry[c][i] + (wet*gain)*y[c][i];
    }
    st->match = gain;
}
