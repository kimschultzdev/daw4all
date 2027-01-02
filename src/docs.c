/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* docs.c -- docs/daw4all.json: what the program has, written by the program from the tables it runs on
 * (make docs-json). test/docs.py fails when the file in the repository is not what this writes. */
#include <stdio.h>
#include <string.h>
#include "daw.h"
#include "sampler.h"
#include "fx.h"
#include "live.h"
#include "lite/lite.h"

static FILE *F;
static int depth, fresh = 1;                   /* fresh = nothing in this list or object yet */
static void put(const char *s) {
    fputc('"', F);
    for (; *s; s++) { if (*s == '"' || *s == '\\') fputc('\\', F); if ((unsigned char)*s >= 32) fputc(*s, F); }
    fputc('"', F);
}
static void next(const char *key, int line) {
    if (!fresh) fputc(',', F);
    if (line) { fputc('\n', F); for (int i = 0; i < depth; i++) fputs("  ", F); } else if (!fresh) fputc(' ', F);
    fresh = 0;
    if (key) { put(key); fputs(": ", F); }
}
/* line = on a line of its own */
static void open_(const char *key, char c, int line) { next(key, line); fputc(c, F); depth++; fresh = 1; }
static void close_(char c, int line) { depth--; if (line) { fputc('\n', F); for (int i = 0; i < depth; i++) fputs("  ", F); } fputc(c, F); fresh = 0; }
static void str(const char *key, const char *v, int line) { next(key, line); put(v); }
static void num(const char *key, int v, int line) { next(key, line); fprintf(F, "%d", v); }

int docs_write(const char *path) {
    F = fopen(path, "wb");
    if (!F) return -1;
    depth = 0; fresh = 1; fputc('{', F); depth = 1;
    str("name", "daw4all", 1); str("version", D4A_VERSION, 1);
    str("about", "Written by the program from its own tables: make docs-json. Numbers are what songs store. CTRL is CMD on a Mac. The gamepad table is what a button does where the page has nothing special for it.", 1);
    str("song_format", "song-format.json", 1);

    open_("limits", '{', 1);
    num("channels", MAX_TRACKS, 1); num("clips", MAX_CLIPS, 1); num("notes_per_clip", MAX_NOTES, 1);
    num("matrix_routes_per_channel", MAX_MODS, 1); num("audio_files", MAX_SAMPLES, 1); num("launcher_clips_per_channel", NSCENES, 1);
    num("song_markers", MAX_MARKS, 1); num("automation_points_per_lane", ENV_POINTS, 1); num("effect_returns", NRETURNS, 1);
    num("live_effect_slots", LIVE_SLOTS, 1); num("ui_size_min_percent", UI_SIZE_MIN, 1); num("ui_size_max_percent", UI_SIZE_MAX, 1);
    close_('}', 1);
    open_("time", '{', 1); num("ticks_per_beat", TPB, 0); num("ticks_per_bar", BAR_TICKS, 0); close_('}', 0);
    open_("pages", '[', 1); for (int i = 0; i < NTABS; i++) str(NULL, TAB_NAME[i], 0); close_(']', 0);

    open_("instruments", '[', 1);
    for (int p = 0; p < NPLG; p++) {
        open_(NULL, '{', 1); str("name", PLG_NAME[p], 0); open_("categories", '[', 0);
        for (int c = plg_cats(p) > 1; c < plg_cats(p); c++) {          /* category 0 is ALL */
            open_(NULL, '{', 1); str("name", plg_cat_name(p, c), 0); open_("sounds", '[', 0);
            for (int i = 0; i < plg_count(p, c); i++) str(NULL, plg_name(p, plg_id(p, c, i)), 0);
            close_(']', 0); close_('}', 0);
        }
        close_(']', 1); close_('}', 0);
    }
    close_(']', 1);
    open_("sampler_settings", '[', 1);                                  /* they use the numbers of channel_settings under names of their own */
    for (int k = 0; k < NPARAMS; k++) {
        const char *n = smp_label(k); char s[40];
        if (!n && ((k >= P_ATK && k <= P_REL) || k == P_DRIVE || k == P_LFO_RATE || k == P_GLIDE || k == P_FTYPE)) n = synth_param_label(k);       /* the names it shares */
        if (!n || !*n) continue;
        snprintf(s, sizeof s, "%s%s", k == P_FATK || k == P_FDCY || k == P_FSUS || k == P_FREL || k == P_FTYPE ? "FILTER " : k == P_LFO_RATE || k == P_LFO_AMT || k == P_LFO_DEST ? "LFO " : "", n); n = s;
        const char *const *w = k == SMP_MODE ? smp_mode_name : k == SMP_LOOP ? smp_loop_name : k == SMP_VOICES ? smp_poly_name : k == P_FTYPE ? smp_filter_name : k == P_LFO_DEST ? smp_dest_name : k == SMP_CUT ? smp_cut_name : NULL;
        open_(NULL, '{', 1); num("number", k, 0); str("name", n, 0);
        if (w) { open_("choices", '[', 0); for (int i = 0; i < smp_choices(k); i++) str(NULL, w[i], 0); close_(']', 0); }
        close_('}', 0);
    }
    close_(']', 1);
    open_("lite_wavetables", '[', 1); for (int i = 0; i < synth_table_count(); i++) str(NULL, synth_table_name(i), 0); close_(']', 0);
    open_("lite_filters", '[', 1); for (int i = 0; i < LITE_FILTERS; i++) str(NULL, lite_filter_name[i], 0); close_(']', 0);

    open_("channel_settings", '[', 1);
    for (int c = 0; c < PARAM_PICK_CAT_N; c++) for (int i = 0; i < g_param_pick[c].n; i++) {
        open_(NULL, '{', 1); num("number", g_param_pick[c].items[i].value, 0); str("name", g_param_pick[c].items[i].name, 0); str("group", g_param_pick[c].name, 0); close_('}', 0);
    }
    close_(']', 1);
    open_("matrix_sources", '[', 1);
    for (int i = 0; i < NMODSRC; i++) { open_(NULL, '{', 1); num("number", i, 0); str("name", MOD_SRC_NAME[i], 0); close_('}', 0); }
    close_(']', 1);

    open_("return_effects", '[', 1);
    for (int i = 0; i < NFX; i++) {
        open_(NULL, '{', 1); num("number", i, 0); str("name", FX_NAME[i], 0); str("does", FX_ABOUT[i], 0); open_("settings", '[', 0);
        for (int k = 0; k < 3; k++) { open_(NULL, '{', 0); str("name", fx_param_name(i, k), 0); num("default", fx_default(i)[k], 0); close_('}', 0); }
        close_(']', 0); close_('}', 0);
    }
    close_(']', 1);
    open_("live_effects", '[', 1);
    for (int i = 0; i < NLIVE; i++) { open_(NULL, '{', 1); num("number", i, 0); str("name", LIVE_NAME[i], 0); str("does", LIVE_ABOUT[i], 0); str("setting", LIVE_SETTING[i] ? LIVE_SETTING[i] : "", 0); num("default", live_default_setting(i), 0); close_('}', 0); }
    close_(']', 1);
    open_("launch_times", '[', 1); for (int i = 0; i < NLAUNCHQ; i++) str(NULL, LAUNCH_NAME[i], 0); close_(']', 0);

    open_("gen_engines", '[', 1);
    for (int m = 0; m < gen_modes(); m++) {                        /* songs store engine + 1, 0 = off */
        if (!gen_mode_selectable(m)) continue;
        open_(NULL, '{', 1); num("number", m + 1, 0); str("name", gen_mode_name(m), 0); open_("switches", '[', 0);
        for (int k = 0; k < 8; k++) { const char *n = gen_trick_name(m, k); if (n && *n) str(NULL, n, 0); }
        close_(']', 0); close_('}', 0);
    }
    close_(']', 1);

    open_("actions", '[', 1);
    for (int i = 0; i < NACT; i++) { open_(NULL, '{', 1); num("number", i, 0); str("key", ACT_KEY[i], 0); str("name", ACT_NAME[i], 0); num("repeats", ACT_REPEAT[i], 0); close_('}', 0); }
    close_(']', 1);
    open_("gamepad", '[', 1);
    for (int l = 0; l < NLAYERS; l++) {
        open_(NULL, '{', 1); str("layer", LAYER_NAME[l], 0); open_("buttons", '{', 0);
        for (int b = 0; b < B_COUNT; b++) if (g_pad_map[l][b] != ACT_NONE) str(BNAME[b], ACT_NAME[g_pad_map[l][b]], 0);
        close_('}', 0); close_('}', 0);
    }
    close_(']', 1);
    open_("keyboard", '[', 1);
    for (int i = 0; i < keys_shortcuts(); i++) {
        const char *g, *k, *what; char b[48];
        if (!keys_shortcut(i, &g, &k, &what)) continue;
        if (!strncmp(k, "CMD", 3)) { snprintf(b, sizeof b, "CTRL%s", k + 3); k = b; }      /* the same file from every system */
        open_(NULL, '{', 1); str("group", g, 0); str("keys", k, 0); str("does", what, 0); close_('}', 0);
    }
    close_(']', 1);
    open_("themes", '[', 1); for (int i = 0; i < theme_count(); i++) str(NULL, theme_name(i), 0); close_(']', 0);
    close_('}', 1); fputc('\n', F);
    int bad = ferror(F); return fclose(F) || bad ? -1 : 0;
}
