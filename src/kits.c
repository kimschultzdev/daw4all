/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* kits.c -- SAMPLE4ALL's recorded drum kits: kits/NAME.flac -> memory, when a channel needs one.
 *
 * A kit is 0.3 to 3 MB on disk and up to 8 MB in memory. kits_sync() runs on the UI thread every frame and before a
 * new sound is heard, so the audio thread only ever finds a whole kit or none. While the sound menu is open a thread
 * reads the kits next to the selected one ahead, so stepping through them does not stutter. Kits no channel uses stay
 * until a limit is passed (all 84 are 290 MB); then the one unused longest goes.
 * Songs from before 1.3.4 (Track.voice 0) keep the kits they were made with. Those, and the pitched
 * sounds, are computed: also only the ones a song uses. */
#include "daw.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../third_party/dr_flac.h"

#include "kits_134.h"
/* Reserve separate cache slots, not different menu entries. An old and a new track
 * can play different generations of the same kit at the same time. */
enum { K_NONE, K_LOADING, K_READY, K_MISSING, AHEAD = 6, SLOTS = SA_PRESETS + SA_MADE };
static _Atomic(const int16_t *) old_pcm[SA_MADE];
static int kit_id(int p, int bank) { return !bank && (unsigned)p < SA_MADE && OLD_FRAMES[p] ? SA_PRESETS + p : p; }
static uint32_t frames(int p) { return p < SA_PRESETS ? sa_kit_frames(p) : OLD_FRAMES[p - SA_PRESETS]; }
static const char *kit_name(int p) { return sa_presets[p % SA_PRESETS].name; }
SaSource kits_hit(int p, int bank, int pad, int vel, unsigned turn) {
    if (kit_id(p, bank) < SA_PRESETS) return sa_hit(p, pad, vel, turn);
    if ((unsigned)p >= SA_MADE || (unsigned)pad >= SA_PADS) return (SaSource){0};
    const int16_t *pcm = atomic_load(&old_pcm[p]);
    if (!pcm) return (SaSource){0};
    const SaHit *h = OLD_HITS + OLD_AT[p][pad], *end = OLD_HITS + OLD_AT[p][pad + 1];
    if (h == end) return (SaSource){0};
    int layers = end[-1].layer + 1, want = layers == 1 ? 0 : layers == 2 ? vel > 72 : (vel > 48) + (vel > 92);
    while (h < end && h->layer != want) h++;
    if (h == end) return (SaSource){0};
    unsigned takes = 1;
    while (h + takes < end && h[takes].layer == want) takes++;
    h += turn % takes;
    return (SaSource){ 0, (int)h->frames, 2 - !h->stereo, SA_KIT_RATE, pcm + 2 * (size_t)h->at, layers };
}
static _Atomic int g_state[SLOTS], g_quit, g_want[AHEAD];          /* preset + 1, 0 = nothing */
static uint32_t g_used[SLOTS], g_frame;                            /* UI thread */
static _Atomic size_t g_bytes;
static SDL_Thread *g_th; static SDL_sem *g_wake;

static size_t limit(void) {                                             /* D4A_KITMEM: MB, for the test */
    static size_t mb;
    if (!mb) { const char *e = getenv("D4A_KITMEM"); const int ram = SDL_GetSystemRAM(); mb = e ? (size_t)atoi(e) : ram < 1500 ? 72 : ram < 5000 ? 160 : 400; if (!mb) mb = 1; }
    return mb << 20;
}

static int kit_path(int p, char *b, int n) {
    const char *k = getenv("D4A_KITS"), *w = getenv("D4A_WAVE");
    char dir[4][1100] = { "", "", "kits", "port/daw4all/kits" };           /* the last one: run from the source folder */
    if (k) snprintf(dir[0], sizeof dir[0], "%s", k);
    if (w) snprintf(dir[1], sizeof dir[1], "%s/../kits", w);               /* a launcher from before 1.3.4 */
    for (int i = 0; i < 4; i++) {
        if (!dir[i][0]) continue;
        snprintf(b, (size_t)n, "%s/%s%s.flac", dir[i], p >= SA_PRESETS ? "1.3.4/" : "", kit_name(p));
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
    uint32_t n = frames(p);
    int16_t *pcm = f->channels == 2 && f->totalPCMFrameCount == n ? malloc((size_t)n * 4) : NULL;
    int ok = pcm && drflac_read_pcm_frames_s16(f, n, pcm) == n;
    if (ok && p >= SA_PRESETS) atomic_store(&old_pcm[p - SA_PRESETS], pcm);
    else if (ok) ok = sa_kit_set(p, pcm, n);
    drflac_close(f);
    if (!ok) free(pcm); else atomic_fetch_add(&g_bytes, (size_t)n * 4);
    return ok;
}
/* the kit is in memory, or cannot be, when this returns. The log and its clock belong to the UI thread */
static int kit_need(int p, int ui) {
    int was = K_NONE;
    if (atomic_compare_exchange_strong(&g_state[p], &was, K_LOADING)) {
        Uint64 t0 = SDL_GetPerformanceCounter();
        int ok = kit_read(p);
        if (ui && ok) d4a_log("kits: %s, %.0f ms", kit_name(p), 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / (double)SDL_GetPerformanceFrequency());
        if (ui && !ok) d4a_log("kits: %s.flac is missing or damaged: a computed kit plays", kit_name(p));
        atomic_store(&g_state[p], ok ? K_READY : K_MISSING);
        return ok;
    }
    while (atomic_load(&g_state[p]) == K_LOADING) SDL_Delay(1);
    return atomic_load(&g_state[p]) == K_READY;
}
void kits_track(const Track *tr) {
    if (tr->engine != ENG_SA || tr->preset >= SA_PRESETS) return;
    int slot = kit_id(tr->preset, tr->bank);
    g_used[slot] = g_frame;
    if (!frames(slot) || !tr->voice || !kit_need(slot, 1)) sa_make(tr->preset);
}
static void kit_drop(int p) {
    audio_lock(); const int16_t *pcm = p < SA_PRESETS ? sa_kit_drop(p) : atomic_exchange(&old_pcm[p - SA_PRESETS], NULL); synth_sa_forget(pcm, frames(p)); audio_unlock();
    atomic_fetch_sub(&g_bytes, (size_t)frames(p) * 4); free((void *)pcm); atomic_store(&g_state[p], K_NONE);
}
void kits_sync(void) {
    g_frame++;
    for (int t = 0; t < g_song.track_count; t++) kits_track(&g_song.tr[t]);
    while (atomic_load(&g_bytes) > limit()) {
        int old = -1;
        for (int p = 0; p < SLOTS; p++) if (atomic_load(&g_state[p]) == K_READY && g_used[p] != g_frame && (old < 0 || g_used[p] < g_used[old])) old = p;
        if (old < 0) break;                                             /* the song itself needs all of it */
        d4a_log("kits: %s leaves the memory", kit_name(old)); kit_drop(old);
    }
}

static int reader(void *u) {
    (void)u;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    while (!SDL_SemWait(g_wake) && !atomic_load(&g_quit))
        for (int i = 0; i < AHEAD && !atomic_load(&g_quit); i++) { const int p = atomic_exchange(&g_want[i], 0) - 1; if (p >= 0 && sa_kit_frames(p)) kit_need(p, 0); }
    return 0;
}
/* the menu shows kits: read those next to the selected one, nearest first */
void kits_ahead(const int *preset, int n) {
    if (getenv("D4A_TEST") && !getenv("D4A_KITMEM")) return;
    for (int i = 0; i < AHEAD; i++) { const int p = i < n ? preset[i] : -1; if (p >= 0 && p < SA_PRESETS) g_used[p] = g_frame; atomic_store(&g_want[i], p >= 0 && p < SA_PRESETS ? p + 1 : 0); }
    if (!g_wake) g_wake = SDL_CreateSemaphore(0);
    if (g_wake && !g_th) g_th = SDL_CreateThread(reader, "kits", NULL);
    if (g_th) SDL_SemPost(g_wake);
}
void kits_close(void) {
    atomic_store(&g_quit, 1);
    if (g_th) { SDL_SemPost(g_wake); SDL_WaitThread(g_th, NULL); }
    g_th = NULL;
}
/* what a pad plays without a file of the user's own, for the pictures */
SaSource kits_source(const Track *tr, int pad) {
    if (tr->voice && sa_kit(tr->preset)) { SaSource s = kits_hit(tr->preset, tr->bank, pad, 127, 0); if (s.pcm16) return s; }
    return sa_factory(tr->preset, pad);
}