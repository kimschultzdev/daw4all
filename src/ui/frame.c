/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- frame ---------------------------------------------------------------------------- */
static void draw_toast(double t) {
    if (!g_ui.toast[0] || t > g_ui.toast_until) return;
    int u = g_lay.u;
    float w = text_w(F_BOLD, S_MD, g_ui.toast) + u * 2;
    int h = u * 2, x = (int)((g_lay.W - w) / 2), y = g_lay.H - g_lay.hint_h - h - u;
    geo_flush(); text_flush();
    rbox(x, y, (int)w, h, u / 3, PANEL2);
    frame(x, y, (int)w, h, 1, LINE2);
    text_c(F_BOLD, S_MD, g_lay.W / 2.f, vcen(S_MD, y, h), TEXT, g_ui.toast);
}

/* REC on: one line saying exactly what will be recorded, above the hints */
static void draw_rec_strip(void) {
    char s[200];
    if (g_ui.overlay || g_ui.tab == TAB_MIX || !rec_summary(s, sizeof s)) return;   /* MIX: its R buttons show it */
    int u = g_lay.u, h = u * 9 / 10, y = g_lay.H - g_lay.hint_h - h - 1, x = g_lay.pad * 2;
    int run = atomic_load(&g_play.playing);
    if (!run) { size_t l = strlen(s); snprintf(s + l, sizeof s - l, "  \xC2\xB7  START records"); }
    int w = (int)text_w(F_BOLD, S_SM, s) + u * 2;
    if (w > g_lay.W - x * 2) w = g_lay.W - x * 2;
    geo_flush(); text_flush();
    rbox(x, y, w, h, h / 2, run ? RECC : PANEL2);
    frame(x, y, w, h, 1, RECC);
    disc(x + h / 2.f, y + h / 2.f, h * 0.22f, run ? BG : RECC);
    text_fit(F_BOLD, S_SM, x + h, vcen(S_SM, y, h), w - h - u / 2, run ? BG : TEXT, s);
}
/* the first-run walkthrough card */
static void draw_tour(void) {
    const char *l1, *l2; int st, n;
    if (g_ui.overlay || !tour_card(&l1, &l2, &st, &n)) return;
    int u = g_lay.u, w = g_lay.W - u * 4, x = u * 2, h = u * 4 + u / 2;
    int y = g_lay.body.y + g_lay.body.h - h - u * 4;
    geo_flush(); text_flush();
    rbox(x, y, w, h, u / 3, alpha(PANEL2, 245));
    frame(x, y, w, h, 2, ACCENT);
    char hd[48]; snprintf(hd, sizeof hd, "WALKTHROUGH  %d / %d", st, n);
    text(F_BOLD, S_SM, x + u, y + u / 3, ACCENT, hd);
    text_r(F_SEMI, S_SM, x + w - u, y + u / 3, FAINT, "SETTINGS > SONG turns it off");
    text_fit(F_BOLD, S_MD, x + u, y + u * 3 / 2, w - u * 2, TEXT, l1);
    text_fit(F_SEMI, S_SM, x + u, y + u * 3, w - u * 2, DIM, l2);
    for (int i = 0; i < n; i++) fill(x + w - u - (n - i) * u * 2 / 3, y + h - u * 2 / 3, u / 2, u / 5, i < st ? ACCENT : LINE2);
}

void ui_draw(SDL_Renderer *r, double t) {
    R = r;
    ui_input_begin(&g_ui_input);
    col(BG); SDL_RenderClear(R);
    /* level meters: take the peaks the audio thread collected, fall back smoothly */
    for (int k = 0; k <= MAX_TRACKS; k++) {
        /* meters read in dB like a DJ mixer: -42 dB .. 0 dB -> 0 .. 1, red above
         * about -2.5 dB. A linear scale pinned the drum bus red all the time. */
        float pk = atomic_exchange(&g_play.peak[k], 0) / 1000.f;
        float db = pk > 0.008f ? 20.f * log10f(pk) : -42.f;
        float v  = (db + 42.f) / 42.f; if (v > 1) v = 1; if (v < 0) v = 0;
        g_meter[k] = v > g_meter[k] ? v : g_meter[k] - 0.025f;   /* ~1 dB per frame fall */
        if (g_meter[k] < 0) g_meter[k] = 0;
    }
    switch (g_ui.tab) {
    case TAB_ARRANGE: draw_arrange(); break;
    case TAB_ROLL:    draw_roll(); break;
    case TAB_SYNTH:   draw_synth(); break;
    case TAB_GEN:     draw_gen(); break;
    case TAB_MATRIX:  draw_matrix(); break;
    case TAB_MIX:     draw_mix(); break;
    case TAB_PERFORM: draw_perform(); break;
    }
    geo_flush(); text_flush();
    draw_overlay();
    if (g_ui.mat_pick) draw_matrix_pick();
    draw_top();
    draw_shortcuts();
    draw_hints();
    geo_flush(); text_flush();
    draw_rec_strip();
    draw_tour();
    if (pad_layer() == LAYER_PLAIN) draw_toast(t);
    geo_flush(); text_flush();
}
