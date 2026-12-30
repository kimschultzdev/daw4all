/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* kits.c -- SAMPLE4ALL's recorded drum kits: kits/NAME.flac -> memory, when a channel needs one.
 *
 * A kit is 0.3 to 3 MB on disk and up to 6 MB in memory; what is loaded stays until the program ends.
 * kits_sync() runs on the UI thread every frame and before a new sound is heard, so the audio thread
 * only ever finds a whole kit or none. While the sound menu is open a thread reads the other kits
 * ahead, so stepping through them does not stutter.
 * Songs from before 1.3.4 (Track.voice 0) keep the kits they were made with. Those, and the pitched
 * sounds, are computed: also only the ones a song uses. */
#include "daw.h"
#include <SDL.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../third_party/dr_flac.h"

enum { K_NONE, K_LOADING, K_READY, K_MISSING };
static _Atomic int g_state[SA_PRESETS], g_quit, g_ahead;
static SDL_Thread *g_th;

static int kit_path(int p, char *b, int n) {
    const char *k = getenv("D4A_KITS"), *w = getenv("D4A_WAVE");
    char dir[4][1100] = { "", "", "kits", "port/daw4all/kits" };           /* the last one: run from the source folder */
    if (k) snprintf(dir[0], sizeof dir[0], "%s", k);
    if (w) snprintf(dir[1], sizeof dir[1], "%s/../kits", w);               /* a launcher from before 1.3.4 */
    for (int i = 0; i < 4; i++) {
        if (!dir[i][0]) continue;
        snprintf(b, (size_t)n, "%s/%s.flac", dir[i], sa_presets[p].name);
        FILE *f = fopen(b, "rb");
        if (f) { fclose(f); return 1; }
    }
    return 0;
}
static int kit_read(int p) {
    char path[1200];
    if (!kit_path(p, path, sizeof path)) return 0;
    drflac *f = drflac_open_file(path, NULL);
    if (!f) return 0;
    uint32_t n = sa_kit_frames(p);
    int16_t *pcm = f->channels == 2 && f->totalPCMFrameCount == n ? malloc((size_t)n * 4) : NULL;
    int ok = pcm && drflac_read_pcm_frames_s16(f, n, pcm) == n && sa_kit_set(p, pcm, n);
    drflac_close(f);
    if (!ok) free(pcm);
    return ok;
}
/* the kit is in memory, or cannot be, when this returns. The log and its clock belong to the UI thread */
static int kit_need(int p, int ui) {
    int was = K_NONE;
    if (atomic_compare_exchange_strong(&g_state[p], &was, K_LOADING)) {
        Uint64 t0 = SDL_GetPerformanceCounter();
        int ok = kit_read(p);
        if (ui && ok) d4a_log("kits: %s, %.0f ms", sa_presets[p].name, 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / (double)SDL_GetPerformanceFrequency());
        if (ui && !ok) d4a_log("kits: %s.flac is missing or damaged: the computed kit plays", sa_presets[p].name);
        atomic_store(&g_state[p], ok ? K_READY : K_MISSING);
        return ok;
    }
    while (atomic_load(&g_state[p]) == K_LOADING) SDL_Delay(1);
    return atomic_load(&g_state[p]) == K_READY;
}
void kits_track(const Track *tr) {
    if (tr->engine != ENG_SA || tr->preset >= SA_PRESETS) return;
    if (!sa_kit_frames(tr->preset) || !tr->voice || !kit_need(tr->preset, 1)) sa_make(tr->preset);
}
void kits_sync(void) {
    for (int t = 0; t < g_song.track_count; t++) kits_track(&g_song.tr[t]);
}

static int ahead(void *u) {
    (void)u;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (int i = 0, from = atomic_load(&g_ahead) - 1; i < SA_PRESETS && !atomic_load(&g_quit); i++) {
        int p = (from + i) % SA_PRESETS;
        if (sa_kit_frames(p)) kit_need(p, 0);
    }
    return 0;
}
/* the menu shows kits: read them all, the selected one and those below it first */
void kits_ahead(int preset) {
    if (g_th || getenv("D4A_TEST")) return;
    atomic_store(&g_ahead, (preset >= 0 && preset < SA_PRESETS ? preset : 0) + 1);
    g_th = SDL_CreateThread(ahead, "kits", NULL);
}
void kits_close(void) {
    atomic_store(&g_quit, 1);
    if (g_th) SDL_WaitThread(g_th, NULL);
    g_th = NULL;
}
/* what a pad plays without a file of the user's own, for the pictures */
SaSource kits_source(const Track *tr, int pad) {
    if (tr->voice && sa_kit(tr->preset)) { SaSource s = sa_hit(tr->preset, pad, 127, 0); if (s.pcm16) return s; }
    return sa_factory(tr->preset, pad);
}
