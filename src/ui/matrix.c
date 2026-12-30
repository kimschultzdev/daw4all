/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- MATRIX: the selected channel's modulation routes ------------------------------------------
 * As many rows as there are routes and an empty one to add the next; the list scrolls. The bar under a
 * source is what it does now, the bar in AMOUNT how far it moves the setting, from the middle out. */
static void route_bar(int x, int y, int w, float v, Col c) {      /* v: -1..1 */
    int mid = x + w / 2, q = (int)(fabsf(v) * w / 2);
    fill(x, y, w, 3, LINE); fill(mid, y - 1, 1, 5, DIM);
    if (q > 0) fill(v > 0 ? mid : mid - q, y, q, 3, c);
}
static void draw_matrix(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, t = g_ui.track, th = text_h(S_SM);
    const Track *tr = &g_song.tr[t];
    Col tc = TRACKC[t % 16];
    int x0 = b.x + p, w = b.w - 2 * p, hh = text_h(S_MD) + 2 * p, n = tr->nmod;
    rbox(x0, b.y + p, w, hh, u / 4, PANEL);
    fill(x0, b.y + p, u / 4, hh, tc);
    char s[96];
    float tw = text(F_BOLD, S_MD, x0 + u / 2, b.y + 2 * p, TEXT, tr->name);
    snprintf(s, sizeof s, n == 0 ? "no routes yet" : n == 1 ? "1 route" : "%d routes", n);
    text(F_SEMI, S_MD, x0 + u + tw, b.y + 2 * p, DIM, s);
    text_r(F_BOLD, S_SM, x0 + w - u / 2, b.y + 2 * p + 2, tr->armed ? RECC : FAINT, tr->auto_write ? tr->armed ? "ARMED: sticks are recorded" : "arm the channel to record the sticks" : "");
    int cw[3] = { w * 30 / 100, w * 40 / 100, w * 30 / 100 }, cx[3] = { x0, x0 + cw[0], x0 + cw[0] + cw[1] };
    static const char *HEAD[3] = { "SOURCE", "DESTINATION", "AMOUNT" };
    int hy = b.y + 2 * p + hh; for (int c = 0; c < 3; c++) text(F_BOLD, S_SM, cx[c] + u / 2, hy, FAINT, HEAD[c]);
    int top = hy + th + p, room = b.y + b.h - p - top, rowh = text_h(S_MD) + th + p, rows = room / rowh, all = n + (n < MAX_MODS);
    if (g_ui.mat_row > n) g_ui.mat_row = n;
    if (g_ui.mat_row < g_ui.mat_top) g_ui.mat_top = g_ui.mat_row;
    if (g_ui.mat_row >= g_ui.mat_top + rows) g_ui.mat_top = g_ui.mat_row - rows + 1;
    if (g_ui.mat_top > all - rows) g_ui.mat_top = all - rows;
    if (g_ui.mat_top < 0) g_ui.mat_top = 0;
    for (int i = 0; i < rows && g_ui.mat_top + i < all; i++) {
        int r = g_ui.mat_top + i, y = top + i * rowh, sel = g_ui.mat_row == r, h = rowh - 3;
        if (r == n) {                                           /* the empty one */
            rbox(x0, y, w, h, u / 5, sel ? PANEL2 : alpha(PANEL, 120));
            if (sel) frame(x0, y, w, h, 2, ACCENT);
            text(F_BOLD, S_MD, x0 + u / 2, vcen(S_MD, y, h), sel ? ACCENT : FAINT, "+");
            text(F_SEMI, S_MD, x0 + u * 3 / 2, vcen(S_MD, y, h), sel ? TEXT : FAINT, n ? "ADD ROUTE" : "ADD ROUTE: let the LFO, a stick or a button move a setting");
            ui_input_add(&g_ui_input, (UiControl){ .rect = { x0, y, w, h }, .id = UI_CTL_MATRIX_BASE + i * 4 + 3 });
            continue;
        }
        const ModSlot *m = &tr->mod[r];
        rbox(x0, y, w, h, u / 5, sel ? PANEL2 : PANEL);
        fill(x0, y + 2, 3, h - 4, m->amount ? tc : LINE2);
        const float now = atomic_load(&g_play.mod_now[m->src % NMODSRC]) / 1000.f;
        for (int c = 0; c < 3; c++) {
            int foc = sel && g_ui.mat_col == c, tx = cx[c] + u / 2, mw = cw[c] - u, ty = y + p / 2 + 1;
            Col col = m->amount == 0 ? FAINT : TEXT;
            if (c == 0) { text_fit(foc ? F_BOLD : F_SEMI, S_MD, tx, ty, mw, col, MOD_SRC_NAME[m->src % NMODSRC]); route_bar(tx, y + h - th / 2 - 2, mw, now, tc); }
            else if (c == 1) {                                  /* where the setting stands, and where the route takes it */
                text_fit(foc ? F_BOLD : F_SEMI, S_MD, tx, ty, mw, col, track_param(t, m->dst));
                float at = tr->p[m->dst] / 127.f, to = at + now * m->amount / 127.f; to = to < 0 ? 0 : to > 1 ? 1 : to;
                int by = y + h - th / 2 - 2, xa = tx + (int)(at * mw), xb = tx + (int)(to * mw);
                fill(tx, by, mw, 3, LINE); fill(xa < xb ? xa : xb, by, abs(xb - xa), 3, alpha(ACCENT, 150)); fill(xa - 1, by - 2, 2, 7, DIM); fill(xb - 2, by - 2, 4, 7, m->amount ? ACCENT : FAINT);
            } else {
                snprintf(s, sizeof s, "%+d", m->amount); text(F_BOLD, S_MD, tx, ty, m->amount < 0 ? INFO : m->amount ? ACCENT : FAINT, m->amount ? s : "0");
                route_bar(tx, y + h - th / 2 - 2, mw, m->amount / 127.f, m->amount < 0 ? INFO : ACCENT);
            }
            if (foc) frame(cx[c] + 4, y, cw[c] - 5, h, 2, ACCENT);
            ui_input_add(&g_ui_input, (UiControl){ .rect = { cx[c], y, cw[c], h }, .id = UI_CTL_MATRIX_BASE + i * 4 + c });
        }
    }
    if (all > rows) { int x = b.x + b.w - 3, hgt = rows * rowh; fill(x, top, 3, hgt, LINE); fill(x, top + hgt * g_ui.mat_top / all, 3, hgt * rows / all, ACCENT); }
}
