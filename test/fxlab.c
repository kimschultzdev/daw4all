/* fxlab.c -- the send effects alone (test/fx.py builds and runs it). For every effect and a grid of
 * settings: finite, bounded, silent again after the input stops. Prints level and cost at the defaults. */
#include "../src/fx.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static unsigned rng = 1;
static float noise(void) { rng = rng * 1664525u + 1013904223u; return (int)rng * (1.f / 2147483648.f); }
static float hit(long i) { float t = (i % 22050) / 44100.f; return (sinf(6.2832f * (50 * t + 8 * (1 - expf(-t * 40)))) * expf(-t * 9) + noise() * 0.3f * expf(-t * 30)) * 0.8f; }
int main(void) {
    static float in[2][FX_BLOCK], mix[2][FX_BLOCK]; int bad = 0; const double spt = 60.0 * 44100 / (124 * 96);
    fx_init(44100);
    for (int ty = 0; ty < NFX; ty++) {
        float worst = 0, tail = 0; int at[3] = { 0, 0, 0 };
        for (int g = 0; g < 28; g++) {
            FxSet s = { .type = (unsigned char)ty, .spt = spt, .playing = g & 1, .key = g % 12 }; long pos = 0; float top = 0, last = 0;
            for (int k = 0; k < 3; k++) s.p[k] = g == 27 ? fx_default(ty)[k] : (unsigned char)((g / (k == 0 ? 1 : k == 1 ? 3 : 9)) % 3 * 63.5f);
            FxSet other = s; other.type = (unsigned char)((ty + 1) % NFX); memset(in, 0, sizeof in); memset(mix, 0, sizeof mix); fx_render(0, &other, in, mix, 1, NULL, 64);
            for (int b = 0; b < 4000; b++) {                  /* 4 s of drums, then 7.6 s of nothing */
                int n = b % 7 == 3 ? 37 : 128;
                for (int i = 0; i < n; i++, pos++) { float v = b < 1400 ? hit(pos) : 0; in[0][i] = v; in[1][i] = v * 0.8f; }
                memset(mix, 0, sizeof mix); s.tick = pos / spt; fx_render(0, &s, in, mix, 1, NULL, n);
                for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) { float a = fabsf(mix[c][i]); if (!isfinite(a)) { bad++; a = 99; } if (a > top) top = a; if (b > 3900 && a > last) last = a; }
            }
            if (top > worst) { worst = top; memcpy(at, (int[3]){ s.p[0], s.p[1], s.p[2] }, sizeof at); }
            if (last > tail) tail = last;
        }
        FxSet s = { .type = (unsigned char)ty, .p = { fx_default(ty)[0], fx_default(ty)[1], fx_default(ty)[2] }, .spt = spt, .playing = 1, .key = 9 }; double e = 0, ei = 0; float pk = 0; long pos = 0; double t = 0;
        for (int b = 0; b < 3000; b++) {
            for (int i = 0; i < 128; i++, pos++) { float v = hit(pos); in[0][i] = in[1][i] = v; ei += v * v; }
            memset(mix, 0, sizeof mix); s.tick = pos / spt; double t0 = now(); fx_render(0, &s, in, mix, 1, NULL, 128); t += now() - t0;
            for (int i = 0; i < 128; i++) { e += mix[0][i] * mix[0][i]; if (fabsf(mix[0][i]) > pk) pk = fabsf(mix[0][i]); }
        }
        int fail = worst > 6 || (ty != FX_DELAY && ty != FX_TAPE && ty != FX_RESON && ty != FX_REVERB && tail > 1e-3f);
        bad += fail;
        printf("%-13s level %+6.1f dB  peak %5.2f  loudest %5.2f at %3d %3d %3d  after 7 s %.6f  %6.1f ns/sample%s\n", FX_NAME[ty], 10 * log10(e / ei + 1e-12), pk, worst, at[0], at[1], at[2], tail, t / pos * 1e9, fail ? "  <-- FAIL" : "");
    }
    printf(bad ? "FX: %d problems\n" : "FX OK\n", bad);
    return bad != 0;
}
