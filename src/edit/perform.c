/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- PERFORM -------------------------------------------------------------------------- */
/* slots of a track = its clips in time order (up to NSCENES) */
int perform_slots(int t, int out[NSCENES]) {
    int n = 0;
    for (int i = 0; i < MAX_CLIPS && n < NSCENES; i++) if (g_song.clip[i].used && g_song.clip[i].track == t) out[n++] = i;
    for (int i = 1; i < n; i++) { int x = out[i], j = i - 1; while (j >= 0 && g_song.clip[out[j]].start > g_song.clip[x].start) { out[j + 1] = out[j]; j--; } out[j + 1] = x; }
    return n;
}
static void perform_action(int a) {
    int t = g_ui.track, sl[NSCENES], n = perform_slots(t, sl);
    switch (a) {
    case ACT_UP: g_ui.track = clampi(t - 1, 0, g_song.track_count - 1); break;
    case ACT_DOWN: g_ui.track = clampi(t + 1, 0, g_song.track_count - 1); break;
    case ACT_LEFT: g_ui.perf_col = clampi(g_ui.perf_col - 1, 0, NSCENES - 1); break;
    case ACT_RIGHT: g_ui.perf_col = clampi(g_ui.perf_col + 1, 0, NSCENES - 1); break;
    case ACT_OK: if (g_ui.perf_col < n) cmd_send((Cmd){ CMD_LAUNCH, t, sl[g_ui.perf_col], 0, 0 }); break;
    case ACT_BACK: cmd_send((Cmd){ CMD_LAUNCH, t, LAUNCH_STOP, 0, 0 }); break;
    case ACT_MENU: cmd_send((Cmd){ CMD_LAUNCH, t, LAUNCH_FOLLOW, 0, 0 }); ui_toast("%s follows the arrangement", g_song.tr[t].name); break;
    case ACT_ALT:                                         /* scene: this column on every track */
        for (int k = 0; k < g_song.track_count; k++) {
            int s2[NSCENES], m = perform_slots(k, s2);
            cmd_send((Cmd){ CMD_LAUNCH, k, g_ui.perf_col < m ? s2[g_ui.perf_col] : LAUNCH_STOP, 0, 0 });
        }
        ui_toast("Scene %d", g_ui.perf_col + 1);
        break;
    case ACT_ZOOM_OUT:
        g_ui.pads = !g_ui.pads;
        ui_toast(g_ui.pads ? "Pads on" : "Pads off"); break;
    case ACT_ZOOM_IN:
        if (track_kit(&g_song.tr[t])) { g_ui.sa_bank ^= 1; g_ui.pads = 1; }
        else g_ui.pad_oct = g_ui.pad_oct >= 7 ? 1 : g_ui.pad_oct + 1;
        break;
    case ACT_NUDGE_UP: case ACT_NUDGE_DOWN:
        if (track_kit(&g_song.tr[t])) g_ui.sa_bank = a == ACT_NUDGE_UP;
        else g_ui.pad_oct = clampi(g_ui.pad_oct + (a == ACT_NUDGE_UP ? 1 : -1), 1, 7);
        break;
    }
}

/* the eight pads: d-pad + face buttons, up the song's scale (drums: the kit) */
static const int PAD_BTN[8] = { B_LEFT, B_DOWN, B_RIGHT, B_UP, B_Y, B_B, B_A, B_X };
static int g_pad_note[B_COUNT], g_pad_track[B_COUNT];
static void note_track(int t, int on, int note, int vel);
int perform_pad(int b, int down) {
    /* Ownership follows the attack, even across a tab, bank or track change. */
    if (!down) {
        if (!g_pad_note[b]) return 0;
        note_track(g_pad_track[b], 0, g_pad_note[b], 0);
        g_pad_note[b] = 0;
        return 1;
    }
    if (g_ui.tab != TAB_PERFORM || !g_ui.pads || g_ui.overlay || pad_layer() != LAYER_PLAIN) return 0;
    for (int k = 0; k < 8; k++) {
        if (PAD_BTN[k] != b) continue;
        int t = g_ui.track;
        if (track_kit(&g_song.tr[t])) {
            g_ui.sa_pad = k + g_ui.sa_bank * 8;
            g_pad_note[b] = sa_notes[g_ui.sa_pad];
        } else g_pad_note[b] = clampi(scale_note(k, g_ui.pad_oct), 1, 127);
        g_pad_track[b] = t;
        note_track(t, 1, g_pad_note[b], 105);
        return 1;
    }
    return 0;
}
