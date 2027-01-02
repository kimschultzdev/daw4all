/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- what REC will record, in one line (shown while REC is on) ------------------------ */
int rec_summary(char *b, int n) {
    if (!g_ui.rec) return 0;
    char who[64] = "";
    int k = 0, sticks = 0;
    for (int t = 0; t < g_song.track_count; t++) {
        if (!g_song.tr[t].armed) continue;
        if (g_song.tr[t].auto_write) sticks = 1;
        if (k < 3) snprintf(who + strlen(who), sizeof who - strlen(who), "%s%s", k ? ", " : "", g_song.tr[t].name);
        k++;
    }
    if (k > 3) snprintf(who + strlen(who), sizeof who - strlen(who), " +%d", k - 3);
    if (!k) snprintf(who, sizeof who, "no armed channel (" FN_KEY " + A)");
    char extra[64] = "";
    if (g_countin) snprintf(extra, sizeof extra, "  \xC2\xB7  count-in %d bar%s", g_countin, g_countin > 1 ? "s" : "");
    if (g_song.rec_src == REC_NOTES)
        snprintf(b, n, "REC  notes%s into %s  \xC2\xB7  %s%s%s", sticks ? " + sticks" : "", who,
                 g_rec_replace ? "REPLACE" : "OVERDUB", g_rec_quant ? (g_rec_quant == 1 ? "  \xC2\xB7  1/32" : "  \xC2\xB7  unquantised") : "", extra);
    else if (g_song.rec_src == REC_CHANNELS) snprintf(b, n, "REC  %s, each into an audio channel of its own%s", who, extra);
    else
        snprintf(b, n, "REC  %s into a new audio clip on %s%s", g_song.rec_src == REC_MIX ? "the mix" : "audio input",
                 g_song.tr[clampi(g_ui.track, 0, g_song.track_count - 1)].name, extra);
    return 1;
}

/* ---- first-run walkthrough: a card that moves on when you do each step --------------- */
static int g_tour = -1, g_tour_base, g_tour_seen_play;
static double g_tour_done_at;
static const char *TOUR[][2] = {
    { "This is ARRANGE: channels down, bars across.", "Move with the d-pad. A on an empty bar makes a clip; on a clip, selects it." },
    { "Tap R1 to open ROLL/CUT, the clip's piano roll.", "A places a note, the d-pad moves, hold A + d-pad sets length / pitch. Place four." },
    { "Tap START to play. Tap START again to stop.", "Hold START to see the project shortcuts (tempo, loop, save...)." },
    { "Hold " FN_KEY " to see the channel shortcuts.", FN_KEY " + A arms this channel for recording (R lights up)." },
    { "START + A turns REC on. The strip at the bottom says what it records.", "SETTINGS > RECORD sets count-in, OVERDUB / REPLACE and quantise." },
    { "Tap START and play: pads (" FN_KEY " + R3), the keyboard or MIDI.", "Tap START to stop. SELECT + Y undoes, SELECT + X redoes." },
    { "That is the loop: clip, notes, play, arm, record.", "START + X: SETTINGS (save, tempo, swing, this walkthrough). Have fun." },
};
#define TOUR_N ((int)(sizeof TOUR / sizeof TOUR[0]))
void tour_start(void) { g_tour = 0; g_tour_base = 0; g_tour_seen_play = 0; g_tour_done_at = 0; g_ui.dirty = 1; }
int tour_card(const char **l1, const char **l2, int *step, int *steps) {
    if (g_tour < 0) return 0;
    *l1 = TOUR[g_tour][0]; *l2 = TOUR[g_tour][1]; *step = g_tour + 1; *steps = TOUR_N;
    return 1;
}
static void tour_next(void) { g_tour++; g_tour_seen_play = 0; g_ui.dirty = 1; }
static void tour_tick(double t) {
    if (g_tour < 0) return;
    const Clip *c = g_ui.clip >= 0 && g_song.clip[g_ui.clip].used ? &g_song.clip[g_ui.clip] : NULL;
    switch (g_tour) {
    case 0: if (c && c->kind == CLIP_MIDI) { g_tour_base = c->nnotes; tour_next(); } break;
    case 1: if (g_ui.tab == TAB_ROLL && c && c->nnotes >= g_tour_base + 4) tour_next(); break;
    case 2: if (playing()) g_tour_seen_play = 1; else if (g_tour_seen_play) tour_next(); break;
    case 3: for (int i = 0; i < g_song.track_count; i++) if (g_song.tr[i].armed) { tour_next(); break; } break;
    case 4: if (g_ui.rec) tour_next(); break;
    case 5: if (playing()) g_tour_seen_play = 1; else if (g_tour_seen_play) { tour_next(); g_tour_done_at = t; } break;
    default:
        if (g_tour_done_at == 0) g_tour_done_at = t;
        if (t - g_tour_done_at > 10) { g_tour = -1; g_ui.dirty = 1; app_settings_save(); }
    }
}
