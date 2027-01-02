/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* sounds.c -- the SAMPLER's library: sounds/index.txt says what there is, sounds/NAME.flac is one instrument.
 *
 * An instrument is read when a channel needs it, on a thread of its own, so the screen never waits. What no
 * channel plays any more stays in memory until all instruments together pass the limit; then the one that was
 * left alone longest goes. The audio thread only ever finds a whole instrument or none.
 *
 * index.txt, one thing per line; tools/sounds writes it:
 *   cat NAME                                                      the instruments below are in this category
 *   i FILE|NAME|half dB|what it is
 *   p SETTING VALUE ...                                           its settings that are not the usual ones
 *   z LOW HIGH ROOT SOFTEST LOUDEST TAKE CENTS START FRAMES LOOPSTART LOOPEND */
#include "daw.h"
#include "sampler.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../third_party/dr_flac.h"

enum { S_NONE, S_WANTED, S_LOADING, S_READY, S_MISSING, NCAT = 24, MOST = 1024 };
static SmpInst *g_inst; static int g_n; static char g_cat[NCAT][24]; static int g_ncat;
static char g_dir[1100]; static _Atomic size_t g_bytes; static uint32_t g_frame;
static SDL_Thread *g_th; static SDL_sem *g_wake; static _Atomic int g_quit;
static struct { const void *of; SmpCuts c[SMP_CUTS]; } g_file[MAX_SAMPLES];

static size_t limit(void) {                                                 /* D4A_SOUNDMEM: MB, for the test */
    static size_t mb;
    if (!mb) { const char *e = getenv("D4A_SOUNDMEM"); int ram = SDL_GetSystemRAM(); mb = e ? (size_t)atoi(e) : ram < 1500 ? 160 : ram < 5000 ? 384 : 1024; if (!mb) mb = 1; }
    return mb << 20;
}
static FILE *index_open(void) {
    const char *k = getenv("D4A_SOUNDS"), *w = getenv("D4A_WAVE"); char dir[4][1100] = { "", "", "sounds", "port/daw4all/sounds" };
    if (k) snprintf(dir[0], sizeof dir[0], "%s", k);
    if (w) snprintf(dir[1], sizeof dir[1], "%s/../sounds", w);
    for (int i = 0; i < 4; i++) {
        char p[1200]; if (!dir[i][0]) continue;
        snprintf(p, sizeof p, "%s/index.txt", dir[i]); FILE *f = fopen(p, "r");
        if (f) { snprintf(g_dir, sizeof g_dir, "%s", dir[i]); return f; }
    }
    return NULL;
}
void smp_usual(uint8_t p[NPARAMS]) {
    static const uint8_t D[][2] = { { SMP_END, 127 }, { SMP_LOOPB, 127 }, { SMP_XFADE, 40 }, { SMP_TUNE, 64 }, { SMP_FINE, 64 }, { SMP_CUTOFF, 127 }, { SMP_FENV, 64 }, { P_SUS, 127 }, { P_REL, 60 }, { P_FDCY, 70 }, { P_FSUS, 127 }, { P_FREL, 60 }, { P_LFO_RATE, 98 } };
    for (int k = 0; k < NPARAMS; k++) if (!param_mixer(k)) p[k] = 0;
    for (size_t i = 0; i < sizeof D / sizeof *D; i++) p[D[i][0]] = D[i][1];
}
void sounds_open(void) {
    FILE *f = index_open(); if (!f) { d4a_log("sounds: no library, the SAMPLER plays your own files"); return; }
    char l[512]; SmpInst *in = NULL; g_inst = calloc(MOST, sizeof *g_inst);
    while (g_inst && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0; char *q = l + 2;
        if (!strncmp(l, "cat ", 4) && g_ncat < NCAT) snprintf(g_cat[g_ncat++], sizeof *g_cat, "%s", l + 4);
        else if (l[0] == 'i' && l[1] == ' ' && g_ncat && g_n < MOST) {
            char *name = strchr(q, '|'), *trim = name ? strchr(name + 1, '|') : NULL, *info = trim ? strchr(trim + 1, '|') : NULL;
            in = NULL; if (!info || strchr(q, '/') || strstr(q, "..")) continue;
            *name++ = *trim++ = *info++ = 0; if (sounds_find(name) >= 0) continue;
            in = &g_inst[g_n++]; smp_usual(in->p); in->cat = (uint8_t)(g_ncat - 1); in->home = strcmp(g_cat[in->cat], "BASS") ? 60 : 36; in->trim = (int8_t)atoi(trim);
            snprintf(in->file, sizeof in->file, "%s", q); snprintf(in->name, sizeof in->name, "%s", name); snprintf(in->info, sizeof in->info, "%s", info);
        } else if (l[0] == 'k' && in) { const int k = atoi(q); if (k >= 21 && k <= 108) in->home = (uint8_t)k; }
        else if (l[0] == 'p' && in) for (;;) {
            char *e; long k = strtol(q, &e, 10); if (e == q) break;
            long v = strtol(e, &q, 10); if (k >= 0 && k < NPARAMS && v >= 0 && v <= 127) in->p[k] = (uint8_t)v;
        } else if (l[0] == 'z' && in && in->nz < 255) {
            int a[7]; unsigned u[4];
            if (sscanf(q, "%d %d %d %d %d %d %d %u %u %u %u", a, a + 1, a + 2, a + 3, a + 4, a + 5, a + 6, u, u + 1, u + 2, u + 3) != 11) continue;
            SmpZone *z = realloc(in->z, (size_t)(in->nz + 1) * sizeof *z); if (!z) continue;
            in->z = z; z[in->nz++] = (SmpZone){ (uint8_t)a[0], (uint8_t)a[1], (uint8_t)a[2], (uint8_t)a[3], (uint8_t)a[4], (uint8_t)a[5], (int8_t)a[6], u[0], u[1], u[2], u[3] };
        }
    }
    fclose(f); d4a_log("sounds: %d instruments in %d categories", g_n, g_ncat);
}
int sounds_count(void) { return g_n; }
SmpInst *sounds_get(int i) { return i >= 0 && i < g_n ? &g_inst[i] : NULL; }
int sounds_find(const char *name) { for (int i = 0; i < g_n; i++) if (!strcmp(g_inst[i].name, name)) return i; return -1; }
int sounds_cats(void) { return g_ncat; }
const char *sounds_cat(int c) { return c >= 0 && c < g_ncat ? g_cat[c] : ""; }

/* the whole file, checked against the index: a zone never points outside what was read */
static int inst_read(SmpInst *in) {
    char path[1200]; snprintf(path, sizeof path, "%s/%s.flac", g_dir, in->file);
    drflac *f = drflac_open_file(path, NULL); if (!f) return 0;
    const uint64_t n = f->totalPCMFrameCount; const int ch = f->channels;
    int16_t *pcm = (ch == 1 || ch == 2) && n > 64 && n < 1u << 27 && in->nz ? malloc((size_t)n * (size_t)ch * 2) : NULL;
    int ok = pcm && drflac_read_pcm_frames_s16(f, n, pcm) == n;
    in->rate = (int)f->sampleRate; in->ch = (uint8_t)ch; in->frames = (uint32_t)n; drflac_close(f);
    for (int i = 0; ok && i < in->nz; i++) { SmpZone *z = &in->z[i]; if (z->at >= n || z->frames > n - z->at || z->frames < 64 || z->loopb > z->frames || (z->loopb && z->loopa >= z->loopb)) ok = 0; }
    if (!ok) { free(pcm); return 0; }
    smp_find_cuts(pcm + (size_t)in->z[0].at * (size_t)ch, NULL, ch, in->rate, in->z[0].frames, in->cuts);
    atomic_fetch_add(&g_bytes, (size_t)n * (size_t)ch * 2); atomic_store_explicit(&in->pcm, pcm, memory_order_release);
    return 1;
}
static int take(SmpInst *in) {                                              /* reads it unless somebody does already */
    for (int was = S_NONE; was <= S_WANTED; was++) { int w = was; if (atomic_compare_exchange_strong(&in->state, &w, S_LOADING)) { atomic_store(&in->state, inst_read(in) ? S_READY : S_MISSING); return 1; } }
    return 0;
}
static _Atomic int g_first = -1;                                            /* somebody waits for this one: before the others */
static int late(void) { return !getenv("D4A_TEST") || getenv("D4A_SOUNDLATE"); }       /* read in the background? A test has it at once, unless it tests this */
static int reader(void *u) {
    (void)u; SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    while (!SDL_SemWait(g_wake) && !atomic_load(&g_quit)) for (;;) {
        int k = atomic_load(&g_first);
        if (k < 0 || atomic_load(&g_inst[k].state) != S_WANTED) for (k = 0; k < g_n && atomic_load(&g_inst[k].state) != S_WANTED; ) k++;
        if (k >= g_n || atomic_load(&g_quit)) break;
        take(&g_inst[k]);
    }
    return 0;
}
int sounds_need(int i, int wait) {
    SmpInst *in = sounds_get(i); if (!in) return 0;
    in->used = g_frame;
    if (!wait && late()) {
        int was = S_NONE; if (atomic_load(&in->state) != S_READY) atomic_store(&g_first, i);
        if (atomic_compare_exchange_strong(&in->state, &was, S_WANTED)) { if (!g_wake) g_wake = SDL_CreateSemaphore(0); if (!g_th) g_th = SDL_CreateThread(reader, "sounds", NULL); if (g_th) SDL_SemPost(g_wake); else take(in); }
        return atomic_load(&in->state) == S_READY;
    }
    if (atomic_load(&in->state) < S_LOADING) take(in);
    while (atomic_load(&in->state) == S_LOADING) SDL_Delay(1);
    return atomic_load(&in->state) == S_READY;
}
void sounds_ahead(const int *id, int n) { const int first = atomic_load(&g_first); if (late()) for (int i = 0; i < n; i++) if (id[i] >= 0) sounds_need(id[i], 0); atomic_store(&g_first, first); }
int sounds_loading(int i) { SmpInst *in = sounds_get(i); int s = in ? atomic_load(&in->state) : S_MISSING; return s == S_WANTED || s == S_LOADING; }
static void drop(SmpInst *in) {
    const int16_t *p = atomic_load(&in->pcm);
    audio_lock(); atomic_store(&in->pcm, NULL); smp_forget(p); audio_unlock();
    atomic_fetch_sub(&g_bytes, (size_t)in->frames * in->ch * 2); free((void *)p); atomic_store(&in->state, S_NONE);
}
SmpInst *smp_track_inst(const Track *tr) { return smp_track(tr) && tr->wsound && !tr->wmiss[0] ? sounds_get(tr->wsound - 1) : NULL; }
const Sample *smp_track_file(const Track *tr) { const int s = smp_track(tr) && !tr->wsound ? tr->sa_slot[0][0] - 1 : -1; return s >= 0 && s < MAX_SAMPLES ? &g_samples[s] : NULL; }
void smp_apply(Track *tr, int id) {
    const SmpInst *in = sounds_get(id); int s = id >= SMP_FILES ? id - SMP_FILES : tr->sa_slot[0][0] - 1;
    tr->engine = ENG_SAMPLER; tr->preset = 0; tr->wave = 0; tr->voice = SMP_VOICE; tr->bank = 0; tr->trim = in ? in->trim : 0;
    tr->wsound = in ? (uint16_t)(id + 1) : 0; memset(tr->wmiss, 0, sizeof tr->wmiss); memset(tr->sa_pp, 0, sizeof tr->sa_pp);
    if (!in) { if (s < 0 || s >= MAX_SAMPLES || !g_samples[s].path[0]) for (s = 0; s < MAX_SAMPLES && !g_samples[s].data; ) s++; tr->sa_slot[0][0] = (uint8_t)(s < MAX_SAMPLES ? s + 1 : 0); }
    if (in) { for (int k = 0; k < NPARAMS; k++) if (!param_mixer(k)) tr->p[k] = in->p[k]; } else smp_usual(tr->p);
}
const SmpCuts *smp_file_cuts(const Sample *s) { const int i = (int)(s - g_samples); return s->data && g_file[i].of == s->data ? g_file[i].c : NULL; }
void sounds_sync(int wait) {
    g_frame++;
    for (int t = 0; t < g_song.track_count; t++) {
        const Track *tr = &g_song.tr[t]; if (!smp_track(tr)) continue;
        if (tr->wsound && !tr->wmiss[0]) { sounds_need(tr->wsound - 1, wait); continue; }
        const Sample *s = smp_track_file(tr);
        if (s && s->data && !smp_file_cuts(s)) {
            SmpCuts c[SMP_CUTS]; const int i = (int)(s - g_samples); smp_find_cuts(NULL, s->data, 2, g_rate, (uint32_t)s->frames, c);
            audio_lock(); memcpy(g_file[i].c, c, sizeof c); g_file[i].of = s->data; audio_unlock();
        }
    }
    while (atomic_load(&g_bytes) > limit()) {
        SmpInst *old = NULL;
        for (int i = 0; i < g_n; i++) if (atomic_load(&g_inst[i].state) == S_READY && g_inst[i].used != g_frame && (!old || g_inst[i].used < old->used)) old = &g_inst[i];
        if (!old) break;                                                    /* the song itself needs all of it */
        d4a_log("sounds: %s leaves the memory", old->name); drop(old);
    }
}
void sounds_close(void) {
    atomic_store(&g_quit, 1); if (g_th) { SDL_SemPost(g_wake); SDL_WaitThread(g_th, NULL); g_th = NULL; }
}