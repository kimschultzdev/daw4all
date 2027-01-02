/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* library.c -- what the user keeps beside the songs: favorites, the last sounds used, drum kits and one groove.
 * (Instruments of your own: sounds.c.) UI thread only.
 *
 *   library.txt            fav PLUGIN NAME / recent PLUGIN NAME, newest first / groove OFFSET*100 VELOCITY x 16
 *   kits/NAME.txt          base PRESET VOICE BANK TRIM / p SETTING VALUE ... / s PAD SETTING VALUE / pad PAD FILE
 *   kits/kit-NAME-01.wav   its pads, copied: a kit does not depend on the files it was made from */
#include "daw.h"
#include "sampler.h"
#include "library.h"
#include "wave.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

enum { MOST_NAMES = 512, MOST_RECENT = 24, MOST_KITS = 160 };
typedef struct { uint8_t plug; char name[64]; } Entry;
static Entry g_fav[MOST_NAMES], g_rec[NPLG * MOST_RECENT]; static int g_nfav, g_nrec;
static char g_kit[MOST_KITS][32], g_file[1200], g_dir[1200]; static int g_nkit;
static struct { int n, id[MOST_NAMES]; } g_ids[NPLG][2]; static int g_stale = 1;
Groove g_groove;

static void save(void) {
    char tmp[1210]; snprintf(tmp, sizeof tmp, "%s.tmp", g_file); FILE *f = fopen(tmp, "w"); if (!f) return;
    for (int i = 0; i < g_nfav; i++) fprintf(f, "fav %d %s\n", g_fav[i].plug, g_fav[i].name);
    for (int i = 0; i < g_nrec; i++) fprintf(f, "recent %d %s\n", g_rec[i].plug, g_rec[i].name);
    if (g_groove.on) { fputs("groove", f); for (int i = 0; i < 16; i++) fprintf(f, " %d %d", (int)(g_groove.at[i] * 100), g_groove.vel[i]); fputc('\n', f); }
    const int bad = ferror(f); if (fclose(f) || bad) { remove(tmp); return; }
    #ifdef _WIN32
    remove(g_file);
    #endif
    if (rename(tmp, g_file)) remove(tmp);
}
void library_save(void) { save(); }
static int kit_order(const void *a, const void *b) { return strcasecmp(a, b); }
static void kits_list(void) {
    DIR *d = opendir(g_dir); struct dirent *e; g_nkit = 0;
    while (d && (e = readdir(d)) && g_nkit < MOST_KITS) { const size_t l = strlen(e->d_name); if (e->d_name[0] != '.' && l > 4 && l < 36 && !strcasecmp(e->d_name + l - 4, ".txt")) snprintf(g_kit[g_nkit++], sizeof *g_kit, "%.*s", (int)l - 4, e->d_name); }
    if (d) closedir(d);
    qsort(g_kit, (size_t)g_nkit, sizeof *g_kit, kit_order);
}
void library_open(const char *data) {
    snprintf(g_file, sizeof g_file, "%s/library.txt", data); snprintf(g_dir, sizeof g_dir, "%s/kits", data); mkdir(g_dir, 0755); kits_list();
    FILE *f = fopen(g_file, "r"); char l[400]; g_nfav = g_nrec = 0; memset(&g_groove, 0, sizeof g_groove); g_stale = 1;
    while (f && fgets(l, sizeof l, f)) {
        int p = 0, at = 0; l[strcspn(l, "\r\n")] = 0;
        if (sscanf(l, "fav %d %n", &p, &at) == 1 && at && l[at] && (unsigned)p < NPLG && g_nfav < MOST_NAMES) { g_fav[g_nfav].plug = (uint8_t)p; snprintf(g_fav[g_nfav++].name, 64, "%s", l + at); }
        else if (sscanf(l, "recent %d %n", &p, &at) == 1 && at && l[at] && (unsigned)p < NPLG && g_nrec < NPLG * MOST_RECENT) { g_rec[g_nrec].plug = (uint8_t)p; snprintf(g_rec[g_nrec++].name, 64, "%s", l + at); }
        else if (!strncmp(l, "groove", 6)) {
            char *q = l + 6, *e; int k = 0;
            for (; k < 32; k++) { const long v = strtol(q, &e, 10); if (e == q) break; q = e; if (k & 1) g_groove.vel[k / 2] = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); else g_groove.at[k / 2] = (float)(v < -1200 ? -1200 : v > 1200 ? 1200 : v) / 100; }
            g_groove.on = k == 32;
        }
    }
    if (f) fclose(f);
}

/* ---- favorites and recent: kept by name, looked up as the menu's numbers when something changed ---- */
static void look_up(void) {
    static int had = -1; const int now = sounds_count() * 1000 + g_nkit * 7 + wave_preset_count();
    if (!g_stale && now == had) return;
    g_stale = 0; had = now; memset(g_ids, 0, sizeof g_ids);
    for (int k = 0; k < 2; k++) for (int i = 0; i < (k ? g_nrec : g_nfav); i++) {
        const Entry *e = k ? &g_rec[i] : &g_fav[i]; int id = -1;
        if (e->plug == PLG_SAMPLER) id = sounds_find(e->name);
        else { const int n = plg_count(e->plug, 0); for (int r = 0; r < n && id < 0; r++) { const int q = plg_id(e->plug, 0, r); if (!strcmp(plg_name(e->plug, q), e->name)) id = q; } }
        if (id >= 0 && g_ids[e->plug][k].n < MOST_NAMES) g_ids[e->plug][k].id[g_ids[e->plug][k].n++] = id;
    }
}
int library_list(int plug, int recent, const int **id) { look_up(); *id = g_ids[plug][recent].id; return g_ids[plug][recent].n; }
int library_fav(int plug, int id) { const int *v, n = library_list(plug, 0, &v); for (int i = 0; i < n; i++) if (v[i] == id) return 1; return 0; }
int library_fav_toggle(int plug, int id) {                                  /* 1 = it is one now, 0 = not any more, -1 = cannot be */
    const char *name = plg_name(plug, id); if (id < 0 || !name[0] || plug == PLG_MIDI || (plug == PLG_SAMPLER && id >= SMP_FILES)) return -1;
    for (int i = 0; i < g_nfav; i++) if (g_fav[i].plug == plug && !strcmp(g_fav[i].name, name)) { memmove(&g_fav[i], &g_fav[i + 1], sizeof *g_fav * (size_t)(--g_nfav - i)); g_stale = 1; save(); return 0; }
    if (g_nfav >= MOST_NAMES) return -1;
    g_fav[g_nfav].plug = (uint8_t)plug; snprintf(g_fav[g_nfav++].name, 64, "%s", name); g_stale = 1; save(); return 1;
}
void library_used(int plug, int id) {
    const char *name = plg_name(plug, id); if (id < 0 || !name[0] || plug == PLG_MIDI || (plug == PLG_SAMPLER && id >= SMP_FILES)) return;
    int at = -1, n = 0, last = -1;
    for (int i = 0; i < g_nrec; i++) if (g_rec[i].plug == plug) { n++; last = i; if (!strcmp(g_rec[i].name, name)) at = i; }
    if (at < 0) at = n >= MOST_RECENT || g_nrec >= NPLG * MOST_RECENT ? last : g_nrec++;
    if (at < 0) return;
    memmove(&g_rec[1], &g_rec[0], sizeof *g_rec * (size_t)at); g_rec[0].plug = (uint8_t)plug; snprintf(g_rec[0].name, 64, "%s", name); g_stale = 1; save();
}

/* ---- drum kits of your own ---- */
int library_kits(void) { return g_nkit; }
const char *library_kit(int i) { return i >= 0 && i < g_nkit ? g_kit[i] : ""; }
int library_kit_find(const char *name) { for (int i = 0; name[0] && i < g_nkit; i++) if (!strcmp(g_kit[i], name)) return i; return -1; }
int library_kit_put(Track *n, int i) {
    char p[1300], l[1200]; if (i < 0 || i >= g_nkit) return 0;
    snprintf(p, sizeof p, "%s/%s.txt", g_dir, g_kit[i]); FILE *f = fopen(p, "r"); if (!f) return 0;
    int lost = 0, pads = 0; Track t = *n; t.engine = ENG_SA; t.wave = 0; t.wsound = 0; memset(t.wmiss, 0, sizeof t.wmiss); memset(t.sa_pp, 0, sizeof t.sa_pp); t.nslice = 0; t.voice = 1; t.bank = 1; t.preset = 0;
    preset_apply(&t, ENG_SA, 0); memset(t.sa_slot, 0, sizeof t.sa_slot); sample_hold(-1);
    while (fgets(l, sizeof l, f)) {
        int a = 0, b = 0, c = 0, d = 0, at = 0; l[strcspn(l, "\r\n")] = 0;
        if (sscanf(l, "base %d %d %d %d", &a, &b, &c, &d) == 4) { if ((unsigned)a < SA_PRESETS && sa_kit(a)) { t.preset = (uint8_t)a; t.voice = b != 0; t.bank = c != 0; t.trim = (int8_t)d; } }
        else if (sscanf(l, "s %d %d %d", &a, &b, &c) == 3) { if ((unsigned)a < SA_PADS && (unsigned)b < SA_PP && (unsigned)c < 128) t.sa_pp[a][b] = (uint8_t)(c + 1); }
        else if (sscanf(l, "pad %d %n", &a, &at) == 1 && at && (unsigned)a < SA_PADS && l[at] && !strchr(l + at, '/')) {
            char w[1400]; snprintf(w, sizeof w, "%s/%s", g_dir, l + at); const int s = sample_load(w); if (s < 0) { lost++; continue; }
            sample_hold(s); t.sa_slot[t.preset][a] = (uint8_t)(s + 1); pads++;
        } else if (l[0] == 'p' && l[1] == ' ') for (char *q = l + 2, *e;;) { const long k = strtol(q, &e, 10); if (e == q) break; const long v = strtol(e, &q, 10); if (k >= 0 && k < NPARAMS && !param_mixer((int)k) && v >= 0 && v < 128) t.p[k] = (uint8_t)v; }
    }
    fclose(f); sample_hold(-1); snprintf(t.kitname, sizeof t.kitname, "%s", g_kit[i]); *n = t;
    if (lost) ui_toast("%s: %d of %d pads could not be read", g_kit[i], lost, lost + pads);
    return 1;
}
int library_kit_save(const char *name, const Track *tr) {
    char p[1300], tmp[1310], w[1300]; if (!track_kit(tr) || !name[0]) return 0;
    if (library_kit_find(name) < 0 && g_nkit >= MOST_KITS) return 0;
    snprintf(p, sizeof p, "%s/%s.txt", g_dir, name); snprintf(tmp, sizeof tmp, "%s.tmp", p); FILE *f = fopen(tmp, "w"); if (!f) return 0;
    fprintf(f, "base %d %d %d %d\np", tr->preset, tr->voice, tr->bank, tr->trim);
    for (int k = 0; k < NPARAMS; k++) if (!param_mixer(k)) fprintf(f, " %d %d", k, tr->p[k]);
    fputc('\n', f); int ok = 1;
    for (int k = 0; k < SA_PADS; k++) for (int q = 0; q < SA_PP; q++) if (tr->sa_pp[k][q]) fprintf(f, "s %d %d %d\n", k, q, tr->sa_pp[k][q] - 1);
    for (int k = 0; k < SA_PADS && ok; k++) {
        const int s = tr->sa_slot[tr->preset][k] - 1; if (s < 0 || s >= MAX_SAMPLES || !g_samples[s].data) continue;
        snprintf(w, sizeof w, "%s/kit-%s-%02d.wav", g_dir, name, k + 1); fprintf(f, "pad %d kit-%s-%02d.wav\n", k, name, k + 1);
        if (strcmp(w, g_samples[s].path)) { char wt[1310]; snprintf(wt, sizeof wt, "%s.tmp", w); ok = sample_write(wt, &g_samples[s]); if (ok) { remove(w); ok = !rename(wt, w); } if (ok) sample_refresh(w); else remove(wt); }
    }
    ok &= !ferror(f); ok &= !fclose(f); if (!ok) { remove(tmp); return 0; }
    remove(p); if (rename(tmp, p)) return 0;
    kits_list(); g_stale = 1; return 1;
}
