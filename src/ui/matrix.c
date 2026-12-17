/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- MATRIX: modulate the current track ---------------------------------------------------- */
static void draw_matrix(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, t = g_ui.track;
    const Track *tr = &g_song.tr[t];
    Col tc = TRACKC[t];
    int top = b.y + p + u * 3;
    int rowh = (b.h - (top - b.y) - p * 2) / MAX_MODS;
    if (rowh > u * 3) rowh = u * 3;
    if (rowh < u * 2) rowh = u * 2;
    rbox(b.x + p, b.y + p, b.w - 2 * p, u * 3, u / 4, PANEL);
    fill(b.x + p, b.y + p, u / 4, u * 3, tc);
    text(F_BOLD, S_MD, b.x + p + u / 2, b.y + p + u / 3, TEXT, "MODULATION MATRIX");
    char s[160];
    snprintf(s, sizeof s, "%s  \xC2\xB7  %s%s", g_song.tr[t].name, tr->armed ? "ARMED" : "not armed", tr->auto_write ? "  \xC2\xB7  AUTO WRITE" : "");
    text_r(F_BOLD, S_SM, b.x + b.w - p - u / 2, b.y + p + u / 3, tr->armed ? RECC : FAINT, s);
    text_r(F_SEMI, S_SM, b.x + b.w - p - u / 2, b.y + p + u * 1.5, tc, "sources: LFO / STICKS / MOD WHEEL / BUTTONS");
    int x0 = b.x + p, w = b.w - 2 * p;
    int cw[3] = { w * 30 / 100, w * 42 / 100, w * 28 / 100 };
    int cx[3] = { x0, x0 + cw[0], x0 + cw[0] + cw[1] };
    static const char *HEAD[3] = { "SOURCE", "DESTINATION", "AMOUNT" };
    { int hy = b.y + p + u * 3 + 2; for (int c = 0; c < 3; c++) text(F_BOLD, S_SM, cx[c] + u / 3, hy, FAINT, HEAD[c]); }
    for (int r = 0; r < MAX_MODS; r++) {
        int y = top + u / 2 + r * rowh, sel = g_ui.mat_row == r;
        rbox(x0 + 2, y, w - 4, rowh - 3, u / 5, sel ? PANEL2 : PANEL);
        if (sel) frame(x0 + 2, y, w - 4, rowh - 3, 1, LINE2);
        const ModSlot *m = &tr->mod[r];
        for (int c = 0; c < 3; c++) {
            int foc = sel && g_ui.mat_col == c;
            if (foc) fill(cx[c] + 2, y + 2, cw[c] - 4, rowh - 7, alpha(ACCENT, 24));
            char v[64];
            if (m->amount == 0) snprintf(v, sizeof v, c == 0 ? "FREE  (A adds)" : c == 1 ? "--" : "0");
            else if (c == 0) snprintf(v, sizeof v, "%s", MOD_SRC_NAME[m->src]);
            else if (c == 1) snprintf(v, sizeof v, "%s", track_param(t, m->dst));
            else snprintf(v, sizeof v, "%+d", m->amount);
            Col col = m->amount == 0 ? FAINT : (c == 2 ? (m->amount < 0 ? INFO : ACCENT) : TEXT);
            if (c == 2 && m->amount) {
                int barw = cw[2] - u;
                int mid = cx[2] + u / 2 + barw / 2;
                fill(cx[2] + u / 2, y + rowh - 8, barw, 3, LINE);
                int half = barw / 2;
                if (m->amount > 0) fill(mid, y + rowh - 8, half * m->amount / 127, 3, ACCENT);
                else fill(mid - half * (-m->amount) / 127, y + rowh - 8, half * (-m->amount) / 127, 3, INFO);
                text_c(F_BOLD, S_SM, cx[c] + cw[c] / 2.f, y + 2, col, v);
            } else {
                text_fit(foc ? F_BOLD : F_SEMI, S_MD, cx[c] + u / 2, vcen(S_MD, y, rowh - 3), cw[c] - u, foc ? TEXT : col, v);
            }
        }
    }
    char foot[160];
    snprintf(foot, sizeof foot, "%d slots  \xC2\xB7  A add/pick  \xC2\xB7  B clear  \xC2\xB7  X source list  \xC2\xB7  Y dest list  \xC2\xB7  L2/R2 amount  \xC2\xB7  %s",
             MAX_MODS, tr->armed ? (tr->auto_write ? "REC + play writes stick lanes" : "R arm in MIX / A auto to record") : "arm R in MIX to record");
    text_fit(F_SEMI, S_SM, x0 + u / 2, b.y + b.h - text_h(S_SM) - p, w - u, FAINT, foot);
}
