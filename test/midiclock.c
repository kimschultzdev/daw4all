/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* MIDI clock IN on its own: jittery pulses at 120 BPM, a jump to 128, start,
 * stop, song position + continue. Built and run by `make test`. */
#include "../src/midiclock.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static double jit(void) { return ((rand() % 2001) - 1000) / 1000.0 * 0.002; }   /* +-2 ms */

int main(void) {
    srand(7);
    mclk_reset();
    MclkSnap s;
    /* 2 s of clock at 120 BPM while stopped: tempo only */
    double t = 10.0, per = 60.0 / (120 * 24);
    int k = 0;
    for (; k < 96; k++) mclk_byte(0xF8, t + k * per + jit());
    double now = t + (k - 1) * per;
    CHECK(mclk_get(&s), "snapshot");
    double bpm = mclk_bpm(&s, now);
    printf("120 BPM with +-2 ms jitter: %.3f\n", bpm);
    CHECK(fabs(bpm - 120) < 0.3, "tempo %.3f", bpm);
    CHECK(!s.running, "running before start");

    /* start: the next pulse is beat 0 */
    double t_start = t + k * per - 0.004;
    mclk_byte(0xFA, t_start);
    mclk_get(&s);
    CHECK(s.running && mclk_beat(&s, t_start) == 0, "start: beat %.3f", mclk_beat(&s, t_start));
    double t0 = t + k * per;                     /* the downbeat pulse */
    double maxerr = 0;
    for (int i = 0; i < 24 * 8; i++, k++) {
        mclk_byte(0xF8, t + k * per + jit());
        mclk_get(&s);
        double w = t + k * per + per * 0.5;      /* half a pulse later */
        double want = (w - t0) / (per * 24), got = mclk_beat(&s, w);
        if (i > 24 && fabs(got - want) > maxerr) maxerr = fabs(got - want);
    }
    printf("position error after the first beat: %.2f ms\n", maxerr * 500);
    CHECK(maxerr * 500 < 1.5, "phase error %.2f ms", maxerr * 500);

    /* the DJ moves to 128: the fit follows within a second */
    double per2 = 60.0 / (128 * 24), tb = t + k * per;
    for (int i = 0; i < 48; i++) mclk_byte(0xF8, tb + i * per2 + jit());
    mclk_get(&s);
    bpm = mclk_bpm(&s, tb + 47 * per2);
    printf("after 2 beats at 128: %.3f\n", bpm);
    CHECK(fabs(bpm - 128) < 0.5, "new tempo %.3f", bpm);

    /* stop, song position bar 5 (64 sixteenths), continue */
    double te = tb + 48 * per2;
    mclk_byte(0xFC, te);
    mclk_spp(64, te + 0.01);
    mclk_get(&s);
    CHECK(!s.running && s.spp_beats == 16, "stop + SPP: running %d, spp %.2f", s.running, s.spp_beats);
    unsigned sid = s.start_id;
    mclk_byte(0xFB, te + 0.02);
    mclk_byte(0xF8, te + 0.02 + per2);
    mclk_get(&s);
    CHECK(s.start_id != sid && s.running, "continue");
    double b = mclk_beat(&s, te + 0.02 + per2);
    CHECK(fabs(b - 16) < 0.05, "continue from bar 5: beat %.3f", b);

    /* the cable is pulled: no tempo after half a second */
    CHECK(mclk_bpm(&s, te + 1.0) == 0, "stale clock still reports a tempo");
    /* without pulses the position stops two beats after the last one */
    CHECK(mclk_beat(&s, te + 5.0) <= b + 2 + 1e-9, "extrapolates more than two beats past the last pulse");

    printf(fails ? "midiclock: %d FAILED\n" : "midiclock: OK\n", fails);
    return fails ? 1 : 0;
}
