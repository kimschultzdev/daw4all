/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* 1.3.5: the SAMPLER's voices, alone, on sounds whose right answer is known. "bench" as argument: what a voice costs. */
#include "sampler.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int g_rate = 44100; Sample g_samples[MAX_SAMPLES];
static SmpInst I; static SmpCuts file_cuts[SMP_CUTS]; static int use_file;
SmpInst *smp_track_inst(const Track *tr) { (void)tr; return use_file ? 0 : &I; }
const Sample *smp_track_file(const Track *tr) { (void)tr; return use_file ? &g_samples[0] : 0; }
const SmpCuts *smp_file_cuts(const Sample *s) { (void)s; return file_cuts; }
static int bad;
#define OK(c, ...) do { if (!(c)) { bad++; printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

enum { LEN = 44100 * 2 };
static int16_t pcm[LEN * 2 * 4]; static SmpZone Z[8]; static Track T; static float P[NPARAMS], L[LEN * 4], R[LEN * 4];
static void init(void) {
    static const struct { int k; float v; } D[] = { { SMP_END, 1 }, { SMP_LOOPB, 1 }, { SMP_TUNE, 64 / 127.f }, { SMP_FINE, 64 / 127.f }, { SMP_CUTOFF, 1 }, { SMP_FENV, 64 / 127.f }, { P_SUS, 1 }, { P_REL, .3f }, { P_FSUS, 1 } };
    memset(P, 0, sizeof P); for (size_t i = 0; i < sizeof D / sizeof *D; i++) P[D[i].k] = D[i].v;
    memset(&T, 0, sizeof T); smp_all_off(-1, 1);
}
static void inst(int ch, int nz) { memset(&I, 0, sizeof I); I.ch = (uint8_t)ch; I.rate = 44100; I.z = Z; I.nz = nz; I.frames = LEN; atomic_store(&I.pcm, pcm); memset(Z, 0, sizeof Z); Z[0] = (SmpZone){ 0, 127, 60, 1, 127, 0, 0, 0, LEN, 0, 0 }; }
static void sine(int16_t *d, int n, int ch, double hz, double amp) { for (int i = 0; i < n; i++) for (int c = 0; c < ch; c++) d[i * ch + c] = (int16_t)lrint(32767 * amp * sin(6.283185307179586 * hz * i / 44100)); }
static int run(int n, int block) { memset(L, 0, sizeof L); memset(R, 0, sizeof R); int any = 0; for (int i = 0; i < n; i += block) any |= smp_render(0, L + i, R + i, n - i < block ? n - i : block, P); return any; }
static void on(int note, int vel, int delay, int gate) { smp_snapshot(0, &T); smp_note_on(0, note, vel, delay, gate, P); }
static double pitch(const float *x, int n) { int c = 0, a = -1, b = -1; for (int i = 1; i < n; i++) if (x[i - 1] < 0 && x[i] >= 0) { if (a < 0) a = i; else c++; b = i; } double fa = x[a - 1] / (x[a - 1] - x[a]), fb = x[b - 1] / (x[b - 1] - x[b]); return c * 44100.0 / (b + fb - a - fa); }
static double rms(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += x[i] * x[i]; return sqrt(s / n); }
static double jump(const float *x, int n) { double m = 0; for (int i = 2; i < n; i++) { double d = fabs(x[i] - 2 * x[i - 1] + x[i - 2]); if (d > m) m = d; } return m; }     /* a click is a large second difference */
static double cents(double a, double b) { return 1200 * log2(a / b); }

static void t_pitch(void) {
    init(); inst(1, 1); sine(pcm, LEN, 1, 440, .5);
    on(60, 127, 0, -1); run(30000, 64);
    double e = 0; for (int i = 32; i < 30000; i++) { double d = fabs(L[i] - pcm[i] / 32768.0); if (d > e) e = d; }
    OK(e < 1e-6, "its own key does not play the recording itself: %g", e); OK(!memcmp(L, R, sizeof L), "mono is not in the middle");
    for (int n = 36; n <= 84; n += 7) { init(); on(n, 127, 0, -1); run(30000, 64); double c = cents(pitch(L + 100, 20000), 440 * pow(2, (n - 60) / 12.0)); OK(fabs(c) < .3, "key %d is %.2f cents off", n, c); }
    init(); P[SMP_TUNE] = (64 + 24) / 127.f; on(60, 127, 0, -1); run(30000, 64); double c = cents(pitch(L + 100, 20000), 880); OK(fabs(c) < .3, "TUNE +12 is %.2f cents off", c);
    init(); P[SMP_FINE] = 1; on(60, 127, 0, -1); run(30000, 64); c = cents(pitch(L + 100, 20000), 440); OK(fabs(c - 100) < .5, "FINE at its end is %.2f cents", c);
    init(); Z[0].cents = -30; on(60, 127, 0, -1); run(30000, 64); c = cents(pitch(L + 100, 20000), 440); OK(fabs(c - 30) < .5, "a recording 30 cents flat is moved by %.2f", c);
    init(); inst(1, 1); I.rate = 22050; on(60, 127, 0, -1); run(30000, 64); c = cents(pitch(L + 100, 20000), 220); OK(fabs(c) < .3, "a 22050 Hz file is %.2f cents off", c);
}
static void t_zones(void) {
    init(); inst(1, 5); for (int i = 0; i < 5; i++) sine(pcm + i * 10000, 10000, 1, 300 + 100 * i, .5);
    Z[0] = (SmpZone){ 40, 59, 50, 1, 80, 0, 0, 0, 10000, 0, 0 }; Z[1] = (SmpZone){ 40, 59, 50, 81, 127, 0, 0, 10000, 10000, 0, 0 }; Z[2] = (SmpZone){ 60, 80, 70, 1, 127, 0, 0, 20000, 10000, 0, 0 }; Z[3] = (SmpZone){ 60, 80, 70, 1, 127, 1, 0, 30000, 10000, 0, 0 }; Z[4] = (SmpZone){ 90, 99, 95, 1, 127, 0, 0, 40000, 10000, 0, 0 };
    static const int K[][3] = { { 50, 80, 300 }, { 50, 81, 400 }, { 70, 100, 500 }, { 70, 100, 600 }, { 70, 100, 500 }, { 95, 9, 700 } };
    for (int i = 0; i < 6; i++) { on(K[i][0], K[i][1], 0, -1); run(8000, 64); smp_forget(pcm); double c = cents(pitch(L + 100, 6000), K[i][2]); if (i < 2) smp_all_off(0, 1); OK(fabs(c) < 3, "note %d velocity %d plays the wrong recording: %.0f Hz", K[i][0], K[i][1], pitch(L + 100, 6000)); }
    OK(smp_zone(&I, 20, 100, 0) == 1 && smp_zone(&I, 110, 100, 0) == 4 && smp_zone(&I, 84, 100, 3) == 3, "keys without a recording do not take the nearest"); I.nz = 0; OK(smp_zone(&I, 60, 100, 0) == -1, "an empty instrument");
}
static void t_loop(void) {
    for (int rev = 0; rev < 2; rev++) for (int kind = SMP_FORWARD; kind <= SMP_PINGPONG; kind++) for (int own = 0; own < 2; own++) for (int ch = 1; ch <= 2; ch++) {
        init(); inst(ch, 1); sine(pcm, LEN, ch, 441, .5);                    /* 100 samples a cycle */
        P[SMP_LOOP] = (kind + .5f) / SMP_LOOPS; P[SMP_REVERSE] = (float)rev;
        if (own) { Z[0].loopa = 20025; Z[0].loopb = 40025; if (kind == SMP_FORWARD) memset(rev ? pcm : pcm + 40025 * ch, 0, (size_t)(rev ? 20025 : LEN - 40025) * (size_t)ch * 2); } else { P[SMP_LOOPA] = .3f; P[SMP_LOOPB] = .7f; P[SMP_XFADE] = .3f; }
        on(64, 127, 0, -1); run(LEN * 4, 64); double r = rms(L + LEN * 3, LEN), j = jump(L + 64, LEN * 4 - 64), plain = 2 * .5 * pow(6.2832 * 441 * pow(2, 4 / 12.) / 44100, 2);
        OK(r > .30 && r < .42, "loop %d rev %d own %d: %.2f loud after its length", kind, rev, own, r); if (own && kind == SMP_FORWARD && rev) j = jump(L + 44100, LEN * 3); OK(kind == SMP_PINGPONG || j < plain * (own ? 1 : 1.6), "loop %d rev %d ch %d clicks: %.4f, %.4f is clean", kind, rev, ch, j, plain);
        smp_note_off(0, 64); run(44100, 64); OK(!smp_voices(-1) && rms(L + 30000, 10000) == 0, "a loop does not end after its release");
    }
}
static void t_play(void) {
    init(); inst(1, 1); sine(pcm, LEN, 1, 441, .5);
    on(60, 127, 37, -1); run(4000, 64); int i = 0; while (!L[i]) i++; OK(i >= 37 && i <= 39, "a delay of 37 starts at %d", i);
    init(); P[P_REL] = 0; on(60, 127, 0, 1000); run(4000, 64); i = 3999; while (i && !L[i]) i--; OK(i > 1000 && i < 1300, "a gate of 1000 ends at %d", i);
    init(); P[SMP_MODE] = .5f; on(60, 127, 0, 1000); smp_note_off(0, 60); run(LEN + 64, 64); OK(rms(L + 60000, 10000) > .3, "ONE SHOT stops with its key"); OK(!smp_voices(-1), "ONE SHOT is still there after its end");
    init(); on(60, 127, 0, -1); on(64, 127, 0, -1); on(67, 127, 0, -1); run(2000, 64); OK(smp_voices(0) == 3 && smp_held() == 3, "a chord has %d notes", smp_voices(0));
    init(); P[SMP_VOICES] = .5f; on(60, 127, 0, -1); run(500, 64); on(67, 127, 0, -1); run(2000, 64); OK(smp_voices(0) == 1, "ONE AT A TIME plays %d", smp_voices(0)); double c = cents(pitch(L + 500, 1400), 441 * pow(2, 7 / 12.)); OK(fabs(c) < 4, "and it is the new one: %.1f", c);
    init(); P[SMP_VOICES] = 1; P[P_GLIDE] = .8f; on(60, 127, 0, -1); run(500, 64); on(72, 127, 0, -1); run(40000, 64); OK(smp_voices(0) == 1, "LEGATO plays %d", smp_voices(0)); double p0 = pitch(L, 1200), p1 = pitch(L + 28000, 9000); OK(p0 < 600 && fabs(cents(p1, 882)) < 3, "LEGATO glides from %.0f to %.0f Hz", p0, p1);
    int note, zone; float pos; init(); on(60, 127, 0, -1); run(LEN / 2, 64); OK(smp_playing(0, &note, &zone, &pos) && note == 60 && fabs(pos - .5) < .01, "the screen is told %d %.2f", note, pos); smp_forget(pcm); run(64, 64); OK(!smp_voices(-1) && !smp_playing(0, &note, &zone, &pos), "a note outlives its memory");
    for (int cut = 0; cut < 2; cut++) { init(); P[cut ? SMP_START : SMP_END] = .4142f; on(60, 127, 0, -1); run(LEN, 64); double j = jump(L, LEN); if (cut) j = fmax(j, fabs(L[0])); OK(j < .06, "%s clicks: %.3f", cut ? "START" : "END", j); }
}
static void t_blocks(void) {                                                 /* the same sound whatever the size of the blocks */
    static float a[2][20000]; static const int B[4] = { 128, 64, 7, 1 };
    for (int k = 0; k < 4; k++) {
        init(); inst(2, 1); srand(1); for (int i = 0; i < LEN * 2; i++) pcm[i] = (int16_t)(rand() % 20000 - 10000);
        P[SMP_LOOP] = .5f; P[SMP_LOOPA] = .02f; P[SMP_LOOPB] = .06f; P[SMP_XFADE] = .2f; P[SMP_CUTOFF] = .6f; P[SMP_RES] = .5f; P[P_LFO_AMT] = .4f; P[P_LFO_RATE] = .6f; P[P_DRIVE] = .3f; P[SMP_FENV] = .8f; P[P_FSUS] = .2f; P[P_FDCY] = .4f; P[P_FTYPE] = .3f;
        on(57, 90, 0, 9000); run(20000, B[k]); if (!k) { memcpy(a[0], L, sizeof a[0]); memcpy(a[1], R, sizeof a[1]); }
        double e = 0; for (int i = 0; i < 20000; i++) { e = fmax(e, fabs(L[i] - a[0][i])); e = fmax(e, fabs(R[i] - a[1][i])); } OK(e < 2e-4, "blocks of %d sound different: %g", B[k], e);
    }
}
static void t_filter(void) {
    static const float HZ[] = { 200, 1000, 5000 };
    for (int type = 0; type < SMP_FILTERS; type++) for (int f = 0; f < 3; f++) for (int q = 0; q < 2; q++) {
        init(); inst(1, 1); sine(pcm, LEN, 1, HZ[f], .25); P[P_FTYPE] = (type + .5f) / SMP_FILTERS; P[SMP_CUTOFF] = logf(1000 / 30.f) / logf(600); P[SMP_RES] = q * .6f; on(60, 127, 0, -1); run(30000, 64);
        double got = 20 * log10(rms(L + 10000, 20000) / (.25 / sqrt(2)) + 1e-9), want = 20 * log10(smp_filter_gain(type, 1000, P[SMP_RES], HZ[f])); OK(fabs(got - want) < 1.2 || (want < -45 && got < -45), "%s at %.0f Hz: %.1f dB, drawn as %.1f", smp_filter_name[type], HZ[f], got, want);
    }
    init(); inst(1, 1); sine(pcm, LEN, 1, 3000, .25); P[SMP_CUTOFF] = .45f; P[SMP_FENV] = 1; P[P_FSUS] = 0; P[P_FDCY] = .5f; on(60, 127, 0, -1); run(60000, 64); OK(rms(L + 200, 1000) > 8 * rms(L + 50000, 5000), "the filter envelope does not close the filter");
    init(); P[SMP_CUTOFF] = .6f; P[P_VELF] = 1; on(60, 127, 0, -1); run(9000, 64); double hard = rms(L + 4000, 4000); smp_all_off(-1, 1); on(60, 30, 0, -1); run(9000, 64); OK(hard > 30 * rms(L + 4000, 4000), "VELOCITY does not reach the filter");
}
static void t_slices(void) {
    static const int AT[8] = { 0, 9000, 17000, 30000, 41000, 52000, 66000, 77000 }; init(); inst(1, 1); memset(pcm, 0, sizeof pcm);
    for (int k = 0; k < 8; k++) for (int i = 0; i < 6000; i++) pcm[AT[k] + i] = (int16_t)(20000 * exp(-i / 1500.) * sin(6.2832 * (300 + 100 * k) * i / 44100));
    smp_find_cuts(pcm, 0, 1, 44100, LEN, I.cuts); OK(I.cuts[0].n == 8, "%d hits found, 8 are there", I.cuts[0].n);
    for (int k = 0; k < 8 && k < I.cuts[0].n; k++) OK(abs((int)I.cuts[0].at[k] - AT[k]) < 220, "hit %d is cut at %u, it is at %d", k, I.cuts[0].at[k], AT[k]);
    OK(I.cuts[1].n == 16 && I.cuts[1].at[4] == LEN / 4 && I.cuts[3].n == 8 && I.cuts[1].at[16] == LEN, "even cuts");
    P[SMP_MODE] = 1; for (int k = 0; k < 8; k++) { smp_all_off(-1, 1); on(SMP_ROOT_SLICE + k, 127, 0, 100); run(6000, 64); double hz = pitch(L + 100, 4000); OK(fabs(cents(hz, 300 + 100 * k)) < 25, "key %d plays %.0f Hz", SMP_ROOT_SLICE + k, hz); }
    T.sa_pp[2][SA_TUNE] = 1 + 64 + 24; smp_all_off(-1, 1); on(SMP_ROOT_SLICE + 2, 127, 0, 100); run(6000, 64); OK(fabs(cents(pitch(L + 60, 2000), 1000)) < 25, "a slice's own TUNE"); T.sa_pp[2][SA_TUNE] = 0;
    T.sa_pp[3][SA_GAIN] = 1 + 0; smp_all_off(-1, 1); on(SMP_ROOT_SLICE + 3, 127, 0, 100); run(6000, 64); OK(rms(L, 6000) == 0, "a slice's own GAIN");
}
static float rnd(void) { int r = rand() % 8; return r == 0 ? 0 : r == 1 ? 1 : (float)(rand() % 128) / 127; }
static void t_anything(int rounds) {                                           /* every setting anywhere: no reading outside, no overflow, no endless note */
    static float own[5000 * 2]; float *file = malloc(sizeof own);
    for (int k = 0; k < rounds; k++) {
        srand((unsigned)k); init(); use_file = rand() % 3 == 0; const int ch = 1 + rand() % 2, len = 16 + rand() % (rand() % 4 ? 5000 - 16 : 60); inst(ch, 2);
        int16_t *exact = malloc((size_t)len * (size_t)ch * 4); for (int i = 0; i < len * ch * 2; i++) exact[i] = (int16_t)(rand() % 65536 - 32768);
        atomic_store(&I.pcm, exact); for (int z = 0; z < 2; z++) { Z[z] = (SmpZone){ (uint8_t)(z * 60), 127, (uint8_t)(rand() % 128), 1, 127, 0, (int8_t)(rand() % 200 - 100), (uint32_t)(z * len), (uint32_t)len, 0, 0 }; if (rand() % 2) { Z[z].loopa = (uint32_t)(rand() % len); Z[z].loopb = Z[z].loopa + (uint32_t)(rand() % (len - (int)Z[z].loopa) + 1); } }
        I.frames = (uint32_t)len * 2; smp_find_cuts(exact, 0, ch, 44100, I.frames, I.cuts);
        file = realloc(file, (size_t)len * 8); for (int i = 0; i < len * 2; i++) file[i] = (float)(rand() % 2000 - 1000) / 1000; g_samples[0].data = file; g_samples[0].frames = len; smp_find_cuts(0, file, 2, 44100, (uint32_t)len, file_cuts);
        for (int i = 0; i < NPARAMS; i++) P[i] = rnd(); for (int i = 0; i < SA_PADS * SA_PP; i++) if (rand() % 3 == 0) T.sa_pp[i / SA_PP][i % SA_PP] = (uint8_t)(rand() % 129);
        for (int n = 0; n < 6; n++) { on(rand() % 128, 1 + rand() % 127, rand() % 200, rand() % 2 ? -1 : rand() % 3000); run(rand() % 2000, 1 + rand() % 128); if (rand() % 4 == 0) for (int i = 0; i < NPARAMS; i++) P[i] = rnd(); if (rand() % 3 == 0) smp_note_off(0, -1); }
        double top = 0; for (int i = 0; i < 2000; i++) { top = fmax(top, fabs(L[i])); if (!(fabsf(L[i]) < 200) || !(fabsf(R[i]) < 200)) top = 1e9; } OK(top < 200, "round %d: %g", k, top);
        if (smp_pick(P[SMP_MODE], SMP_MODES) == SMP_KEYS) { smp_all_off(-1, 0); P[P_REL] = .3f; }
        smp_forget(exact); smp_forget(file); OK(!smp_voices(-1), "round %d: a note is left", k); free(exact);
    }
    use_file = 0; free(file); g_samples[0].data = 0;
}
static void bench(void) {
    static const char *N[] = { "plain", "pitched", "stereo pitched", "+ loop", "+ LP24 with envelope", "+ LFO, drive" };
    for (int k = 0; k < 6; k++) {
        init(); inst(k >= 2 ? 2 : 1, 1); srand(1); for (int i = 0; i < LEN * 2; i++) pcm[i] = (int16_t)(rand() % 20000 - 10000);
        P[SMP_LOOP] = .5f; Z[0].loopa = k >= 3 ? 1000 : 200; Z[0].loopb = k >= 3 ? 9000 : LEN - 400; if (k >= 4) { P[SMP_CUTOFF] = .6f; P[SMP_FENV] = .8f; P[P_FSUS] = .3f; P[P_FDCY] = .7f; P[P_FTYPE] = .3f; } if (k >= 5) { P[P_LFO_AMT] = .4f; P[P_LFO_RATE] = .5f; P[P_DRIVE] = .3f; }
        for (int i = 0; i < 32; i++) on(k ? 48 + i % 24 + (i % 24 == 12) : 60, 100, i, -1);
        struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); for (int i = 0; i < 44100 * 4; i += 128) { memset(L, 0, 512); memset(R, 0, 512); smp_render(0, L, R, 128, P); } clock_gettime(CLOCK_MONOTONIC, &b);
        printf("%-22s %.3f %% of a core per note\n", N[k], ((b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) * 1e-9) / 4 * 100 / 32);
    }
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "bench")) { bench(); return 0; }
    t_pitch(); t_zones(); t_loop(); t_play(); t_blocks(); t_filter(); t_slices(); t_anything(argc > 1 ? atoi(argv[1]) : 1500);
    if (!bad) puts("sampler: OK, pitch, zones, takes, loops, voices, blocks, filters, slices, random settings");
    return bad != 0;
}
