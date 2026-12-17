/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- GEN: seq4all's engines on this channel --------------------------------------------------- */
static void draw_gen(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, t = g_ui.track;
    const Track *tr = &g_song.tr[t];
    Col tc = TRACKC[t];
    int m = tr->gen ? tr->gen - 1 : -1;
    char s[200];
    int x0 = b.x + p, w = b.w - 2 * p, y = b.y + p;
    /* header */
    rbox(x0, y, w, u * 3, u / 4, PANEL);
    fill(x0, y, u / 4, u * 3, tc);
    text(F_BOLD, S_MD, x0 + u / 2, y + u / 3, TEXT, "GEN  \xC2\xB7  seq4all engines");
    snprintf(s, sizeof s, "%s  \xC2\xB7  %s", tr->name, m < 0 ? "not generating" : gen_running(m) ? (atomic_load(&g_play.playing) ? "PLAYING" : "ready: START plays it") : "starting...");
    text_r(F_BOLD, S_SM, x0 + w - u / 2, y + u / 3, m >= 0 ? ACCENT : FAINT, s);
    text_fit(F_SEMI, S_SM, x0 + u / 2, y + u * 1.6f, w - u, DIM,
             "The engine plays this channel's sound, in time with the song (loop + Link). Y = PRINT what it played into a clip.");
    y += u * 3 + p;
    int rh = u * 2 + u / 2;
    /* ENGINE + PART rows */
    for (int r = 0; r < 2; r++) {
        int sel = g_ui.gen_row == r;
        rbox(x0, y, w, rh, u / 5, sel ? PANEL2 : PANEL);
        if (sel) frame(x0, y, w, rh, 2, ACCENT);
        text(F_BOLD, S_SM, x0 + u / 2, vcen(S_SM, y, rh), FAINT, r == 0 ? "ENGINE" : "PART");
        if (r == 0) snprintf(s, sizeof s, "<  %s  >", m < 0 ? "OFF" : gen_mode_name(m));
        else snprintf(s, sizeof s, "<  %s  >", tr->gen_part ? gen_part_name(tr->gen_part - 1) : "ALL PARTS");
        text_c(F_BOLD, S_MD, x0 + w / 2.f, vcen(S_MD, y, rh), sel ? TEXT : (m < 0 && r == 1 ? FAINT : DIM), s);
        y += rh + p / 2;
    }
    if (m < 0) {
        int hy = y + u;
        static const char *L[] = {
            "Pick an engine with left / right on ENGINE (or A):",
            "STEPS  a step sequencer   \xC2\xB7   BUBBLES  physics notes   \xC2\xB7   MOODS  chord progressions",
            "TUNES  melodies   \xC2\xB7   SONG  chords + melody   \xC2\xB7   DICE  chance music   \xC2\xB7   DRUMMER  classic breaks",
            "The channel's instrument plays it (LITE, WAVE, SAMPLER or MIDI OUT). DRUMMER sends GM drum notes:",
            "choose a SAMPLE4ALL kit in SYNTH or use MIDI OUT.",
        };
        for (int i = 0; i < 5; i++) text_c(F_SEMI, S_SM, b.x + b.w / 2.f, hy + i * (text_h(S_SM) + 6), i ? DIM : TEXT, L[i]);
        return;
    }
    /* KNOBS: the engine's four + SELECT / TYPE / PRESET */
    char lab[4][16], val[4][16]; int pct[4];
    gen_knobs(m, lab, val, pct);
    int sel = g_ui.gen_row == 2;
    int kh = u * 4;
    rbox(x0, y, w, kh + u, u / 5, sel ? PANEL2 : PANEL);
    if (sel) frame(x0, y, w, kh + u, 2, ACCENT);
    text(F_BOLD, S_SM, x0 + u / 2, y + 4, FAINT, "KNOBS");
    int cw = (w - u) / 7;
    static const char *EXTRA[3] = { "SELECT", "TYPE", "PRESET" };
    for (int k = 0; k < 7; k++) {
        int cx = x0 + u / 2 + k * cw, cy = y + u;
        int foc = sel && g_ui.gen_col == k;
        rbox(cx + 2, cy, cw - 4, kh - 4, u / 6, foc ? alpha(ACCENT, 40) : alpha(LINE, 60));
        if (foc) frame(cx + 2, cy, cw - 4, kh - 4, 1, ACCENT);
        const char *l = k < 4 ? lab[k] : EXTRA[k - 4];
        text_fit(F_BOLD, S_SM, cx + u / 3, cy + 4, cw - u * 2 / 3, foc ? TEXT : DIM, l);
        if (k < 4) {
            text_fit(F_BOLD, S_MD, cx + u / 3, cy + 6 + text_h(S_SM), cw - u * 2 / 3, foc ? ACCENT : TEXT, val[k][0] ? val[k] : "--");
            fill(cx + u / 3, cy + kh - u, cw - u * 2 / 3, 3, LINE);
            fill(cx + u / 3, cy + kh - u, (cw - u * 2 / 3) * pct[k] / 100, 3, foc ? ACCENT : tc);
            axis_tag(cx + cw - u / 2 - text_h(S_SM) / 2, cy + 4, k, foc ? ACCENT : DIM);
        } else text_fit(F_SEMI, S_SM, cx + u / 3, cy + 6 + text_h(S_SM), cw - u * 2 / 3, FAINT, "turn");
    }
    y += kh + u + p / 2;
    /* TRICKS: eight switches */
    sel = g_ui.gen_row == 3;
    int th = u * 2 + u / 2;
    rbox(x0, y, w, th * 2 + u, u / 5, sel ? PANEL2 : PANEL);
    if (sel) frame(x0, y, w, th * 2 + u, 2, ACCENT);
    text(F_BOLD, S_SM, x0 + u / 2, y + 4, FAINT, "TRICKS");
    int tw = (w - u) / 4;
    for (int k = 0; k < 8; k++) {
        int cx = x0 + u / 2 + (k % 4) * tw, cy = y + u + (k / 4) * th;
        int on = gen_trick_on(m, k), foc = sel && g_ui.gen_col == k;
        rbox(cx + 2, cy + 2, tw - 4, th - 6, u / 6, on ? alpha(tc, 150) : alpha(LINE, 60));
        if (foc) frame(cx + 2, cy + 2, tw - 4, th - 6, 2, ACCENT);
        text_fit(F_BOLD, S_SM, cx + u / 3, vcen(S_SM, cy + 2, th - 6), tw - u * 2 / 3, on ? TEXT : (foc ? TEXT : DIM), gen_trick_name(m, k));
    }
    y += th * 2 + u + p / 2;
    if (y + text_h(S_SM) < b.y + b.h)
        text_fit(F_SEMI, S_SM, x0 + u / 2, b.y + b.h - text_h(S_SM) - p, w - u, FAINT,
                 "sticks: all four knobs   \xC2\xB7   hold A + d-pad / L2 R2: this one   \xC2\xB7   X / B: engine page   \xC2\xB7   A: trick   \xC2\xB7   Y: PRINT to a clip");
}
