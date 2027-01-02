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
 *   z LOW HIGH ROOT SOFTEST LOUDEST TAKE CENTS START FRAMES LOOPSTART LOOPEND
 *
 * Two more places, in the data folder, since 1.4.2:
 *   instruments/NAME.txt + NAME.wav   your own (sounds_save), the same lines and: s SLICE SETTING VALUE, c CUT CUT ...
 *   sf2/FILE.sf2                      SoundFonts: every preset in them is an instrument (sf2.c) */
#include "daw.h"
#include "sampler.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <math.h>
#include <strings.h>
#include <sys/stat.h>
#include "../third_party/dr_flac.h"
#include "../third_party/dr_wav.h"

enum { S_NONE, S_WANTED, S_LOADING, S_READY, S_MISSING, NCAT = 24, MOST = 3000 };      /* under SMP_FILES */
static SmpInst *g_inst; static int g_n; static char g_cat[NCAT][24]; static int g_ncat;
static char g_dir[1100], g_mine[1100], g_fonts[1100]; static _Atomic size_t g_bytes; static uint32_t g_frame;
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
static int cat_id(const char *name) {
    for (int i = 0; i < g_ncat; i++) if (!strcmp(g_cat[i], name)) return i;
    if (g_ncat >= NCAT) return -1;
    snprintf(g_cat[g_ncat], sizeof *g_cat, "%s", name); return g_ncat++;
}
/* one line of an index or of an instrument of your own; *in is the instrument the lines belong to */
static void index_line(char *l, SmpInst **inp, int from) {
    SmpInst *in = *inp; l[strcspn(l, "\r\n")] = 0; char *q = l + 2;
    if (!strncmp(l, "cat ", 4) && from == SMP_LIBRARY) { if (g_ncat < NCAT) snprintf(g_cat[g_ncat++], sizeof *g_cat, "%s", l + 4); }
    else if (l[0] == 'i' && l[1] == ' ' && g_ncat && g_n < MOST) {
        char *name = strchr(q, '|'), *trim = name ? strchr(name + 1, '|') : NULL, *info = trim ? strchr(trim + 1, '|') : NULL;
        *inp = NULL; if (!info || strchr(q, '/') || strstr(q, "..")) return;
        *name++ = *trim++ = *info++ = 0; if (sounds_find(name) >= 0) return;
        *inp = in = &g_inst[g_n++]; smp_usual(in->p); in->from = (uint8_t)from; in->cat = (uint8_t)(g_ncat - 1); in->home = strcmp(g_cat[in->cat], "BASS") ? 60 : 36; in->trim = (int8_t)atoi(trim);
        snprintf(in->file, sizeof in->file, "%s", q); snprintf(in->name, sizeof in->name, "%s", name); snprintf(in->info, sizeof in->info, "%s", info);
    } else if (l[0] == 'k' && in) { const int k = atoi(q); if (k >= 21 && k <= 108) in->home = (uint8_t)k; }
    else if (l[0] == 'p' && in) for (;;) {
        char *e; long k = strtol(q, &e, 10); if (e == q) break;
        long v = strtol(e, &q, 10); if (k >= 0 && k < NPARAMS && v >= 0 && v <= 127) in->p[k] = (uint8_t)v;
    } else if (l[0] == 'z' && in && in->nz < 1024) {
        int a[7], x[9] = { 0 }; unsigned u[4]; float f[2] = { 0, 0 };
        const int got = sscanf(q, "%d %d %d %d %d %d %d %u %u %u %u %f %f %d %d %d %d %d %d %d %d", a, a + 1, a + 2, a + 3, a + 4, a + 5, a + 6, u, u + 1, u + 2, u + 3, f, f + 1, x, x + 1, x + 2, x + 3, x + 4, x + 5, x + 6, x + 7);
        if (got != 11 && got != 21) return;
        SmpZone *z = realloc(in->z, (size_t)(in->nz + 1) * sizeof *z); if (!z) return;
        in->z = z; z[in->nz] = (SmpZone){ (uint8_t)a[0], (uint8_t)a[1], (uint8_t)a[2], (uint8_t)a[3], (uint8_t)a[4], (uint8_t)a[5], (int8_t)a[6], u[0], u[1], u[2], u[3] };
        z += in->nz++; z->tune = f[0]; z->gain = f[1]; z->pan = (int8_t)x[0]; z->once = (uint8_t)x[1]; z->fixed = (uint8_t)x[2]; z->own_env = (uint8_t)x[3]; for (int i = 0; i < 4; i++) z->env[i] = (uint8_t)x[4 + i];
    } else if (l[0] == 's' && in && from == SMP_MINE) {
        int k, p, v; if (sscanf(q, "%d %d %d", &k, &p, &v) != 3 || (unsigned)k >= SLICE_MOST || (unsigned)p >= SA_PP || (unsigned)v > 127) return;
        if (!in->pp) in->pp = calloc(SLICE_MOST, sizeof *in->pp);
        if (in->pp) in->pp[k][p] = (uint8_t)(v + 1);
    } else if (l[0] == 'c' && in && from == SMP_MINE) {
        if (!in->slice) in->slice = calloc(SLICE_MOST, sizeof *in->slice);
        for (char *e; in->slice && in->nslice < SLICE_MOST; q = e) { const unsigned long v = strtoul(q, &e, 10); if (e == q || v >= SLICE_ONE || (in->nslice ? v <= in->slice[in->nslice - 1] : v != 0)) break; in->slice[in->nslice++] = (uint32_t)v; }
    } else if (l[0] == 'x' && in && from == SMP_MINE) in->drums = atoi(q) & 1, in->from = atoi(q) & 2 ? SMP_SF2 : SMP_MINE;       /* made from an SF2 preset: layers */
}
static void mine_read(const char *file) {                                   /* instruments/FILE.txt */
    char p[1300], l[1200]; snprintf(p, sizeof p, "%s/%s", g_mine, file); FILE *f = fopen(p, "r"); SmpInst *in = NULL; if (!f) return;
    const int c = cat_id("MY SOUNDS"), had = g_n; while (c >= 0 && fgets(l, sizeof l, f)) index_line(l, &in, SMP_MINE);
    if (g_n > had) { g_inst[had].cat = (uint8_t)c; g_inst[had].mine = 1; }
    fclose(f);
}
static int by_name(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }
static void folder(const char *dir, const char *ext, void (*each)(const char *)) {             /* its files A-Z: the order must not depend on the card */
    DIR *d = opendir(dir); struct dirent *e; char **n = NULL; int k = 0; if (!d) return;
    while ((e = readdir(d))) {
        const size_t l = strlen(e->d_name), x = strlen(ext); if (e->d_name[0] == '.' || l <= x || l > 120 || strcasecmp(e->d_name + l - x, ext)) continue;
        char **q = realloc(n, sizeof *n * (size_t)(k + 1)); if (!q) break; n = q; if ((n[k] = strdup(e->d_name))) k++;
    }
    closedir(d); if (k) qsort(n, (size_t)k, sizeof *n, by_name);
    for (int i = 0; i < k; i++) { each(n[i]); free(n[i]); }
    free(n);
}
static int font_add(const SmpInst *from) {
    const int c = cat_id("SF2"); if (g_n >= MOST || c < 0) return 0;
    SmpInst *in = &g_inst[g_n]; memcpy(in, from, sizeof *in); in->cat = (uint8_t)c;
    for (int k = 2; sounds_find(in->name) >= 0; k++) { if (k > 99) return 0; snprintf(in->name, sizeof in->name, "%.56s (%d)", from->name, k); }       /* two presets of one name */
    g_n++; return 1;
}
static void font_read(const char *file) {
    char p[1300]; snprintf(p, sizeof p, "%s/%s", g_fonts, file); const int n = sf2_open(p, file, font_add);
    if (n > 0) d4a_log("sounds: %s, %d instruments", file, n); else d4a_log("sounds: %s has no instruments this can play", file);
}
void sounds_open(const char *data) {
    FILE *f = index_open(); char l[512]; SmpInst *in = NULL; if (!(g_inst = calloc(MOST, sizeof *g_inst))) { if (f) fclose(f); return; }
    if (!f) d4a_log("sounds: no library, the SAMPLER plays your own files");
    while (f && fgets(l, sizeof l, f)) index_line(l, &in, SMP_LIBRARY);
    if (f) { fclose(f); d4a_log("sounds: %d instruments in %d categories", g_n, g_ncat); }
    snprintf(g_mine, sizeof g_mine, "%s/instruments", data); snprintf(g_fonts, sizeof g_fonts, "%s/sf2", data); mkdir(g_mine, 0755); mkdir(g_fonts, 0755);
    folder(g_mine, ".txt", mine_read); folder(g_fonts, ".sf2", font_read);
}
int sounds_count(void) { return g_n; }
SmpInst *sounds_get(int i) { return i >= 0 && i < g_n ? &g_inst[i] : NULL; }
int sounds_find(const char *name) { for (int i = 0; i < g_n; i++) if (!strcmp(g_inst[i].name, name)) return i; return -1; }
int sounds_cats(void) { return g_ncat; }
const char *sounds_cat(int c) { return c >= 0 && c < g_ncat ? g_cat[c] : ""; }

/* the whole file, checked against the index: a zone never points outside what was read */
static int16_t *flac_read(const char *path, SmpInst *in, uint32_t *frames) {
    drflac *f = drflac_open_file(path, NULL); if (!f) return NULL;
    const uint64_t n = f->totalPCMFrameCount; const int ch = f->channels;
    int16_t *pcm = (ch == 1 || ch == 2) && n > 64 && n < 1u << 27 && in->nz ? malloc((size_t)n * (size_t)ch * 2) : NULL;
    if (pcm && drflac_read_pcm_frames_s16(f, n, pcm) != n) { free(pcm); pcm = NULL; }
    in->rate = (int)f->sampleRate; in->ch = (uint8_t)ch; *frames = (uint32_t)n; drflac_close(f);
    return pcm;
}
static int16_t *wav_read(const char *path, SmpInst *in, uint32_t *frames) {
    drwav w; if (!drwav_init_file(&w, path, NULL)) return NULL;
    const uint64_t n = w.totalPCMFrameCount; const int ch = w.channels;
    int16_t *pcm = (ch == 1 || ch == 2) && n > 64 && n < 1u << 27 && in->nz ? malloc((size_t)n * (size_t)ch * 2) : NULL;
    if (pcm && drwav_read_pcm_frames_s16(&w, n, pcm) != n) { free(pcm); pcm = NULL; }
    in->rate = (int)w.sampleRate; in->ch = (uint8_t)ch; *frames = (uint32_t)n; drwav_uninit(&w);
    return pcm;
}
static int inst_read(SmpInst *in) {
    char path[1300]; uint32_t n = 0; snprintf(path, sizeof path, in->mine ? "%s/%s.wav" : in->from == SMP_SF2 ? "%s/%s" : "%s/%s.flac", in->mine ? g_mine : in->from == SMP_SF2 ? g_fonts : g_dir, in->file);
    int16_t *pcm = in->mine ? wav_read(path, in, &n) : in->from == SMP_SF2 ? sf2_read(path, in, &n) : flac_read(path, in, &n); int ok = pcm != NULL;
    const int ch = in->ch; in->frames = n;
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
    tr->wsound = in ? (uint16_t)(id + 1) : 0; memset(tr->wmiss, 0, sizeof tr->wmiss); memset(tr->sa_pp, 0, sizeof tr->sa_pp); tr->nslice = 0; memset(tr->slice, 0, sizeof tr->slice); tr->kitname[0] = 0;
    if (in && in->pp) memcpy(tr->sa_pp, in->pp, sizeof tr->sa_pp);
    if (in && in->nslice) { tr->nslice = (uint8_t)in->nslice; memcpy(tr->slice, in->slice, sizeof tr->slice); }
    if (!in) { if (s < 0 || s >= MAX_SAMPLES || !g_samples[s].path[0]) for (s = 0; s < MAX_SAMPLES && !g_samples[s].data; ) s++; tr->sa_slot[0][0] = (uint8_t)(s < MAX_SAMPLES ? s + 1 : 0); }
    if (in) { for (int k = 0; k < NPARAMS; k++) if (!param_mixer(k)) tr->p[k] = in->p[k]; } else smp_usual(tr->p);
}
const SmpCuts *smp_file_cuts(const Sample *s) { const int i = (int)(s - g_samples); return s->data && g_file[i].of == s->data ? g_file[i].c : NULL; }
const SmpCuts *smp_track_cuts(const Track *tr) {
    static SmpCuts own; const SmpInst *in = smp_track_inst(tr); const Sample *f = smp_track_file(tr);
    if (in ? !atomic_load(&in->pcm) || in->nz < 1 : !f || !f->data) return NULL;
    if (!tr->nslice) { const SmpCuts *k = in ? in->cuts : smp_file_cuts(f); return k ? k + smp_pick(tr->p[SMP_CUT] / 127.f, SMP_CUTS) : NULL; }
    const uint32_t all = in ? in->z[0].frames : (uint32_t)f->frames; own.n = tr->nslice; own.at[own.n] = all;
    for (int i = 0; i < own.n; i++) own.at[i] = (uint32_t)(((uint64_t)tr->slice[i] * all + SLICE_ONE / 2) >> 24);
    return &own;
}
/* ---- MY SOUNDS ---- */
static int wav16(const char *path, const int16_t *s, const float *f, float gain, int ch, int rate, uint32_t frames) {
    drwav_data_format d = { drwav_container_riff, DR_WAVE_FORMAT_PCM, (drwav_uint32)ch, (drwav_uint32)rate, 16 }; drwav w; if (!drwav_init_file_write(&w, path, &d, NULL)) return 0;
    int16_t b[2048]; uint32_t at = 0; int ok = 1;
    while (ok && at < frames) {
        const uint32_t most = (uint32_t)(2048 / ch), n = frames - at < most ? frames - at : most; const int16_t *from = s ? s + (size_t)at * (size_t)ch : b;
        if (!s) for (uint32_t i = 0; i < n * (uint32_t)ch; i++) b[i] = (int16_t)lrintf(f[(size_t)at * (size_t)ch + i] * gain * 32767);
        ok = drwav_write_pcm_frames(&w, n, from) == n; at += n;
    }
    return drwav_uninit(&w) == DRWAV_SUCCESS && ok;
}
int sounds_save(const char *name, const Track *tr) {
    const int old = sounds_find(name); SmpInst *in = smp_track_inst(tr); const Sample *f = smp_track_file(tr); char p[1300], tmp[1310], w[1300], wt[1310];
    if (!g_inst || !name[0] || (old >= 0 && !g_inst[old].mine)) return -1;
    if (in ? !sounds_need(tr->wsound - 1, 1) : !f || !f->data) return 0;
    snprintf(p, sizeof p, "%s/%s.txt", g_mine, name); snprintf(tmp, sizeof tmp, "%s.tmp", p); snprintf(w, sizeof w, "%s/%s.wav", g_mine, name); snprintf(wt, sizeof wt, "%s.tmp", w);
    float top = 0; if (!in) for (int i = 0; i < 2 * f->frames; i++) { const float x = fabsf(f->data[i]); if (x > top) top = x; }
    const float gain = top > 1 ? 1 / top : 1; int trim = tr->trim + (top > 1 ? (int)lroundf(40 * log10f(top)) : 0); trim = trim > 127 ? 127 : trim;
    if (!(in && in == (old >= 0 ? &g_inst[old] : NULL)) && !(in ? wav16(wt, atomic_load(&in->pcm), NULL, 1, in->ch, in->rate, in->frames) : wav16(wt, NULL, f->data, gain, 2, g_rate, (uint32_t)f->frames))) { remove(wt); return 0; }
    FILE *o = fopen(tmp, "w"); if (!o) { remove(wt); return 0; }
    fprintf(o, "i %s|%s|%d|Your own%s%.60s\nk %d\np", name, name, trim, in ? ", from " : "", in ? in->name : "", in ? in->home : 60);
    for (int k = 0; k < NPARAMS; k++) if (!param_mixer(k)) fprintf(o, " %d %d", k, tr->p[k]);
    fprintf(o, "\nx %d\n", in ? (in->drums != 0) | (in->from == SMP_SF2) << 1 : 0);
    if (!in) fprintf(o, "z 0 127 60 1 127 0 0 0 %d 0 0\n", f->frames);
    else for (int i = 0; i < in->nz; i++) {
        const SmpZone *z = &in->z[i]; fprintf(o, "z %d %d %d %d %d %d %d %u %u %u %u", z->lo, z->hi, z->root, z->vlo, z->vhi, z->take, z->cents, z->at, z->frames, z->loopa, z->loopb);
        fprintf(o, " %.4f %.3f %d %d %d %d", z->tune, z->gain, z->pan, z->once, z->fixed, z->own_env);
        for (int k = 0; k < 4; k++) fprintf(o, " %d", z->own_env ? (int)(z->env[k] + tr->p[P_ATK + k] - in->p[P_ATK + k] < 0 ? 0 : z->env[k] + tr->p[P_ATK + k] - in->p[P_ATK + k] > 127 ? 127 : z->env[k] + tr->p[P_ATK + k] - in->p[P_ATK + k]) : 0);
        fputc('\n', o);
    }
    for (int k = 0; k < SLICE_MOST; k++) for (int q = 0; q < SA_PP; q++) if (tr->sa_pp[k][q]) fprintf(o, "s %d %d %d\n", k, q, tr->sa_pp[k][q] - 1);
    if (tr->nslice) { fputs("c", o); for (int k = 0; k < tr->nslice; k++) fprintf(o, " %u", tr->slice[k]); fputc('\n', o); }
    const int bad = ferror(o); if (fclose(o) || bad) { remove(tmp); remove(wt); return 0; }
    FILE *fresh = fopen(wt, "rb"); if (fresh) { fclose(fresh); remove(w); if (rename(wt, w)) { remove(tmp); return 0; } }
    remove(p); if (rename(tmp, p)) return 0;
    if (old >= 0) {                                                         /* the same number: channels that play it get the new one */
        SmpInst *t = &g_inst[old]; while (sounds_loading(old)) SDL_Delay(1);
        if (atomic_load(&t->pcm)) drop(t);
        const int had = g_n; char file[140]; snprintf(file, sizeof file, "%s.txt", name); t->name[0] = 0;              /* read again under the next number, then moved here */
        if (had >= MOST) return 0;
        mine_read(file); if (g_n == had) { snprintf(t->name, sizeof t->name, "%s", name); return 0; }
        audio_lock(); SmpZone *z = t->z; uint8_t (*pp)[SA_PP] = t->pp; uint32_t *sl = t->slice; memcpy((void *)t, (void *)&g_inst[had], sizeof *t); memset((void *)&g_inst[had], 0, sizeof *t); g_n = had; audio_unlock();
        free(z); free(pp); free(sl);
    } else { char file[140]; snprintf(file, sizeof file, "%s.txt", name); mine_read(file); }
    return 1;
}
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