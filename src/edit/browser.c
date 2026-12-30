/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- browser ------------------------------------------------------------------------- */
#define BR_MAX 400
#include "../project.h"
static int relink_slot;
static char g_br_dir[1100];
static char g_br_query[64];
static char g_br_name[BR_MAX][128]; static const char *g_br_ptr[BR_MAX]; static uint8_t g_br_isdir[BR_MAX]; static int g_br_n;
static int has_ext(const char *n) {
    const char *e = strrchr(n, '.');
    if (g_ui.browse_for == 3) return e && (!strcasecmp(e, ".mid") || !strcasecmp(e, ".midi") || !strcasecmp(e, ".smf"));
    return e && (!strcasecmp(e, ".wav") || !strcasecmp(e, ".mp3") || !strcasecmp(e, ".flac"));
}
static int br_match(const char *name) {
    if (!g_br_query[0]) return 1;
    for (const char *p = name; *p; p++) {
        const char *a = p, *b = g_br_query;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
        if (!*b) return 1;
    }
    return 0;
}
static void midi_import_pick(const char *path);
static void br_scan(void) {
    g_br_n = 0;
    if (!g_br_dir[0]) {                                       /* the roots */
        const char *RA[3] = { "SAMPLES/", "RECORDINGS/", "MUSIC/" }, *RM[3] = { "MIDI/", "RENDERS/", "MUSIC/" };
        const char **R = g_ui.browse_for == 3 ? RM : RA;
        for (int i = 0; i < 3; i++) { snprintf(g_br_name[g_br_n], 128, "%s", R[i]); g_br_isdir[g_br_n] = 1; g_br_ptr[g_br_n] = g_br_name[g_br_n]; g_br_n++; }
        return;
    }
    snprintf(g_br_name[0], 128, "../"); g_br_isdir[0] = 1; g_br_ptr[0] = g_br_name[0]; g_br_n = 1;
    DIR *d = opendir(g_br_dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && g_br_n < BR_MAX) {
        if (e->d_name[0] == '.') continue;
        char p[1300]; struct stat st;
        snprintf(p, sizeof p, "%s/%s", g_br_dir, e->d_name);
        if (stat(p, &st) != 0) continue;
        int dir = S_ISDIR(st.st_mode);
        if (!dir && (!has_ext(e->d_name) || !br_match(e->d_name))) continue;
        snprintf(g_br_name[g_br_n], 128, dir ? "%s/" : "%s", e->d_name);
        g_br_isdir[g_br_n] = (uint8_t)dir;
        g_br_n++;
    }
    closedir(d);
    /* folders first, then names A-Z (simple insertion sort, a few hundred entries at most) */
    for (int i = 2; i < g_br_n; i++) {
        char tmp[128]; uint8_t td = g_br_isdir[i]; memcpy(tmp, g_br_name[i], 128);
        int j = i - 1;
        while (j >= 1 && (g_br_isdir[j] < td || (g_br_isdir[j] == td && strcasecmp(g_br_name[j], tmp) > 0))) { memcpy(g_br_name[j + 1], g_br_name[j], 128); g_br_isdir[j + 1] = g_br_isdir[j]; j--; }
        memcpy(g_br_name[j + 1], tmp, 128); g_br_isdir[j + 1] = td;
    }
    for (int i = 0; i < g_br_n; i++) g_br_ptr[i] = g_br_name[i];
}
void browser_list(int *n, const char ***names, const char **dir) {
    static int scanned_for = -1;
    int qhash = 0; for (const unsigned char *q = (const unsigned char *)g_br_query; *q; q++) qhash = qhash * 33 + *q;
    int key = (g_ui.overlay * 10 + (g_ui.browse_for == 3)) * 10000 + (int)strlen(g_br_dir) + qhash;
    if (scanned_for != key) { br_scan(); scanned_for = key; }
    *n = g_br_n; *names = g_br_ptr; *dir = g_br_dir[0] ? g_br_dir : "Choose a folder";
}
const char *browser_selected_info(void) {
    static char info[160];
    if (g_ui.ov_sel < 0 || g_ui.ov_sel >= g_br_n || g_br_isdir[g_ui.ov_sel]) return "folder  \xC2\xB7  A opens  \xC2\xB7  B backs out";
    char p[1300]; struct stat st;
    snprintf(p, sizeof p, "%s/%s", g_br_dir, g_br_name[g_ui.ov_sel]);
    if (stat(p, &st) != 0) return "file  \xC2\xB7  A loads";
    snprintf(info, sizeof info, "file  \xC2\xB7  %lld bytes  \xC2\xB7  A loads  \xC2\xB7  B back", (long long)st.st_size);
    return info;
}
const char *browser_query(void) { return g_br_query; }
void browser_query_append(const char *text) {
    if (!text) return;
    size_t n = strlen(g_br_query), left = sizeof g_br_query - n - 1;
    if (left) { strncat(g_br_query, text, left); g_ui.ov_sel = g_ui.ov_scroll = 0; g_ui.dirty = 1; }
}
void browser_query_backspace(void) {
    size_t n = strlen(g_br_query);
    if (n) { g_br_query[n - 1] = 0; g_ui.ov_sel = g_ui.ov_scroll = 0; g_ui.dirty = 1; }
}
void browser_query_clear(void) { g_br_query[0] = 0; g_ui.ov_sel = g_ui.ov_scroll = 0; g_ui.dirty = 1; }
static void br_enter(const char *name) {
    if (!g_br_dir[0]) {
        const char *root = !strcmp(name, "SAMPLES/") ? g_samples_dir : !strcmp(name, "RECORDINGS/") ? g_rec_dir
                         : !strcmp(name, "MIDI/") ? g_midi_dir : !strcmp(name, "RENDERS/") ? g_renders_dir : g_music_dir;
        snprintf(g_br_dir, sizeof g_br_dir, "%s", root);
    } else if (!strcmp(name, "../")) {
        char *s = strrchr(g_br_dir, '/');
        if (!strcmp(g_br_dir, g_samples_dir) || !strcmp(g_br_dir, g_rec_dir) || !strcmp(g_br_dir, g_music_dir)
            || !strcmp(g_br_dir, g_midi_dir) || !strcmp(g_br_dir, g_renders_dir) || !s) g_br_dir[0] = 0;
        else *s = 0;
    } else {
        size_t l = strlen(g_br_dir);
        snprintf(g_br_dir + l, sizeof g_br_dir - l, "/%s", name);
        l = strlen(g_br_dir); if (l && g_br_dir[l - 1] == '/') g_br_dir[l - 1] = 0;
    }
    g_ui.ov_sel = 0; g_ui.ov_scroll = 0;
    br_scan();
}
static void br_pick(const char *name) {
    char p[1300]; snprintf(p, sizeof p, "%s/%s", g_br_dir, name);
    if (g_ui.browse_for == 3) { midi_import_pick(p); return; }
    if (g_ui.browse_for == 4) {
        if (project_relink(relink_slot, p)) { ui_toast("Relink failed: %s", name); return; }
        g_ui.overlay = OV_NONE;
        ui_toast("Relinked: %s", name);
        return;
    }
    ui_toast("Loading %s ...", name);
    int si = sample_load(p);
    if (si < 0) return;
    g_ui.overlay = OV_NONE;
    if (g_ui.browse_for == 2) { assign_sample(g_ui.track, si); return; }
    if (g_ui.browse_for == 1 && smp_track(&g_song.tr[g_ui.track])) {      /* since 1.3.5: the channel points at the file */
        const int t = g_ui.track; Track n = g_song.tr[t]; const uint8_t mode = n.p[SMP_MODE], own = !n.wsound && !n.wmiss[0];
        smp_apply(&n, SMP_FILES + si); if (own || smp_mode(&g_song.tr[t]) == SMP_SLICE) n.p[SMP_MODE] = mode;
        undo_push(0); song_lock(); g_song.tr[t] = n; song_unlock(); sounds_sync(0); audition(t, track_note(t), 104);
        ui_toast("%s on %s", g_samples[si].name, g_song.tr[t].name);
        return;
    }
    if (g_ui.browse_for == 1) {                               /* the SAMPLER engine plays pool entries in load order */
        int idx = 0;
        for (int i = 0; i < si; i++) if (g_samples[i].data) idx++;
        undo_push(0); set_param(g_ui.track, P_M1, (idx * 127 + MAX_SAMPLES - 2) / (MAX_SAMPLES - 1));
        ui_toast("%s on %s", g_samples[si].name, g_song.tr[g_ui.track].name);
        return;
    }
    double spt = 60.0 * g_rate / (g_song.bpm * TPB);
    int32_t len = (int32_t)ceil(g_samples[si].frames / spt / BAR_TICKS) * BAR_TICKS;
    if (len > MAX_CLIP_BARS * BAR_TICKS) len = MAX_CLIP_BARS * BAR_TICKS;
    int t = g_ui.track; int32_t at = arr_tick();
    while (len > BAR_TICKS && !clip_fits(t, at, len, -1)) len -= BAR_TICKS;
    if (!clip_fits(t, at, len, -1)) { ui_toast("No room at the cursor (sample is in the pool)"); return; }
    undo_push(0);
    song_lock();
    int ci = clip_alloc(t, at, len, CLIP_AUDIO);
    if (ci >= 0) g_song.clip[ci].sample = (int16_t)si;
    song_unlock();
    if (ci >= 0) {
        char wmsg[96];
        int warped = warp_clip(ci, wmsg, sizeof wmsg);
        audio_clip_render(ci); g_ui.clip = ci;
        if (warped) ui_toast("%s -- %s", g_samples[si].name, wmsg);
        else ui_toast("%s -- R1 to trim / pitch / stretch", g_samples[si].name);
    }
}
/* WARP: a loop (up to 64 s) that reads as 1/2/4/8/16 whole bars at a tempo near the song's
 * is fitted to the song tempo with key lock (Signalsmith Stretch, rendered once). A DJ's
 * sync button for loops. Anything else lands as it is; CUT's STRETCH / FIT still work. */
static int warp_clip(int ci, char *msg, int n) {
    Clip *c = &g_song.clip[ci];
    if (c->kind != CLIP_AUDIO || c->sample < 0 || !g_samples[c->sample].data) return 0;
    double dur = (double)g_samples[c->sample].frames / g_rate;
    if (dur < 0.4 || dur > 64) return 0;
    static const int BARS[5] = { 1, 2, 4, 8, 16 };
    int best = -1; double bestd = 1e9, best_bpm = 0;
    for (int i = 0; i < 5; i++) {
        double bpm = BARS[i] * 4 * 60.0 / dur;
        if (bpm < 60 || bpm > 200) continue;
        double d = fabs(log(bpm / g_song.bpm));
        if (d < bestd) { bestd = d; best = BARS[i]; best_bpm = bpm; }
    }
    if (best < 0 || bestd > log(1.34)) return 0;               /* more than a third away: not a loop for this song */
    int32_t len = best * BAR_TICKS;
    if (len > MAX_CLIP_BARS * BAR_TICKS || !clip_fits(c->track, c->start, len, ci)) return 0;
    song_lock();
    c->len = len;
    c->ed.keylock = 1;
    audio_clip_fit(ci);
    song_unlock();
    if (fabs(best_bpm - g_song.bpm) < 0.05) snprintf(msg, n, "WARP: %d bar%s, already at %.0f BPM", best, best > 1 ? "s" : "", g_song.bpm);
    else snprintf(msg, n, "WARP: %d bar%s at %.1f BPM -> %.0f BPM (key lock)", best, best > 1 ? "s" : "", best_bpm, g_song.bpm);
    return 1;
}
int edit_warp(int ci, char *msg, int n) { return warp_clip(ci, msg, n); }
static void browser_action(int a) {
    int n; const char **names; const char *dir;
    browser_list(&n, &names, &dir);
    switch (a) {
    case ACT_UP: g_ui.ov_sel = clampi(g_ui.ov_sel - 1, 0, n - 1); break;
    case ACT_DOWN: g_ui.ov_sel = clampi(g_ui.ov_sel + 1, 0, n - 1); break;
    case ACT_LEFT: g_ui.ov_sel = clampi(g_ui.ov_sel - 10, 0, n - 1); break;
    case ACT_RIGHT: g_ui.ov_sel = clampi(g_ui.ov_sel + 10, 0, n - 1); break;
    case ACT_OK: if (n) { if (g_br_isdir[g_ui.ov_sel]) br_enter(names[g_ui.ov_sel]); else br_pick(names[g_ui.ov_sel]); } break;
    case ACT_BACK: if (g_br_dir[0]) br_enter("../"); else g_ui.overlay = OV_NONE; break;
    case ACT_ALT: case ACT_MENU: g_ui.overlay = OV_NONE; break;
    }
}
