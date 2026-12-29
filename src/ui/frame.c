/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- frame ---------------------------------------------------------------------------- */
static void draw_toast(double t) {
    if (pad_grid() || !g_ui.toast[0] || t > g_ui.toast_until) return;
    int u = g_lay.u;
    float w = text_w(F_BOLD, S_MD, g_ui.toast) + u * 2;
    if (w > g_lay.W - u) w = g_lay.W - u;
    int h = u * 2, x = (int)((g_lay.W - w) / 2);
    int layer_toast = pad_layer() == LAYER_EDIT && (g_ui.tab == TAB_ARRANGE || g_ui.tab == TAB_ROLL);
    int y = layer_toast ? g_lay.body.y + u : g_lay.H - g_lay.hint_h - h - u;
    geo_flush(); text_flush();
    rbox(x, y, (int)w, h, u / 3, PANEL2);
    frame(x, y, (int)w, h, 1, LINE2);
    text_fit(F_BOLD, S_MD, x + u, vcen(S_MD, y, h), (int)w - 2 * u + 1, TEXT, g_ui.toast);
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

/* Large screens get an inspector rail, while the handheld canvas remains the
 * same product. These buttons enter the existing overlays, so pointer/touch
 * and pad actions converge on the same state machine. */
static void draw_desktop_panel(void) {
    if (!g_lay.desktop_mode) return;
    SDL_Rect p = g_lay.desktop_panel;
    int u = g_lay.u, x = p.x + u / 2, y = p.y + u / 2, w = p.w - u;
    fill(p.x, p.y, p.w, p.h, PANEL);
    fill(p.x, p.y, 2, p.h, LINE2);
    text(F_BOLD, S_MD, x, y, ACCENT, "CONTROL ROOM");
    text(F_SEMI, S_SM, x, y + text_h(S_MD) + u / 5, DIM, "gamepad / mouse / touch");
    int by = y + text_h(S_MD) + u * 2 / 3, bh = u * 2;
    rbox(x, by, w, bh, u / 4, PANEL2); frame(x, by, w, bh, 1, LINE2);
    text(F_BOLD, S_SM, x + u / 2, vcen(S_SM, by, bh), TEXT, "BROWSER");
    text_r(F_SEMI, S_SM, x + w - u / 2, vcen(S_SM, by, bh), ACCENT, "A / click");
    ui_input_add(&g_ui_input, (UiControl){ .rect = { x, by, w, bh }, .id = UI_CTL_DESKTOP_BROWSER });
    int sy = by + bh + u / 2;
    rbox(x, sy, w, bh, u / 4, PANEL2); frame(x, sy, w, bh, 1, LINE2);
    text(F_BOLD, S_SM, x + u / 2, vcen(S_SM, sy, bh), TEXT, "SETTINGS");
    text_r(F_SEMI, S_SM, x + w - u / 2, vcen(S_SM, sy, bh), ACCENT, "A / click");
    ui_input_add(&g_ui_input, (UiControl){ .rect = { x, sy, w, bh }, .id = UI_CTL_DESKTOP_SETTINGS });
    int cy = sy + bh + u;
    text(F_BOLD, S_SM, x, cy, DIM, "SELECTED TRACK");
    int t = g_ui.track;
    if (t >= 0 && t < g_song.track_count) {
        text_fit(F_BOLD, S_MD, x, cy + text_h(S_SM) + u / 4, w, TEXT, g_song.tr[t].name);
        const DeviceDescriptor *d = device_registry_builtin_for_engine(&g_device_registry, g_song.tr[t].engine);
        text_fit(F_SEMI, S_SM, x, cy + text_h(S_MD) + u / 2, w, ACCENT, d ? d->name : "internal device");
        text(F_SEMI, S_SM, x, cy + text_h(S_MD) + u * 6 / 5, DIM,
             g_song.tr[t].armed ? "ARMED" : g_song.tr[t].mute ? "MUTED" : "READY");
    }
    int fy = p.y + p.h - u * 3;
    text(F_BOLD, S_SM, x, fy, DIM, "QUICK NAV");
    text_fit(F_SEMI, S_SM, x, fy + text_h(S_SM) + u / 4, w, FAINT, "LB/RB tabs  ·  A select  ·  B back");
    text_fit(F_SEMI, S_SM, x, fy + text_h(S_SM) * 2 + u / 2, w, FAINT, "right stick edits  ·  touch taps");
}

static void draw_page(int tab, SDL_Rect where) {
    g_lay.body = where;
    g_ui_input.tag = tab + 1;                                   /* a click there moves the focus first */
    geo_flush(); text_flush(); SDL_RenderSetClipRect(R, g_lay.split ? &where : NULL);
    switch (tab) {
    case TAB_ARRANGE: draw_arrange(); break;
    case TAB_ROLL:    draw_roll(); break;
    case TAB_SYNTH:   draw_synth(); break;
    case TAB_GEN:     draw_gen(); break;
    case TAB_MATRIX:  draw_matrix(); break;
    case TAB_MIX:     draw_mix(); break;
    case TAB_PERFORM: draw_perform(); break;
    }
    geo_flush(); text_flush(); SDL_RenderSetClipRect(R, NULL);
}
void ui_draw(SDL_Renderer *r, double t) {
    R = r;
    ui_input_begin(&g_ui_input);
    col(BG); SDL_RenderClear(R);
    /* level meters: take the peaks the audio thread collected, fall back smoothly */
    for (int k = 0; k < NMETERS; k++) {
        /* meters read in dB like a DJ mixer: -42 dB .. 0 dB -> 0 .. 1, red above
         * about -2.5 dB. A linear scale pinned the drum bus red all the time. */
        float pk = atomic_exchange(&g_play.peak[k], 0) / 1000.f;
        float db = pk > 0.008f ? 20.f * log10f(pk) : -42.f;
        float v  = (db + 42.f) / 42.f; if (v > 1) v = 1; if (v < 0) v = 0;
        g_meter[k] = v > g_meter[k] ? v : g_meter[k] - 0.025f;   /* ~1 dB per frame fall */
        if (g_meter[k] < 0) g_meter[k] = 0;
    }
    const int tab = g_ui.tab, up = tab == TAB_ARRANGE || tab == TAB_PERFORM;
    if (up) g_ui.split_up = tab; else g_ui.split_low = tab;
    if (g_lay.split) {                                         /* the page with the focus last: g_lay.body stays its own */
        g_ui.tab = up ? g_ui.split_low ? g_ui.split_low : TAB_MIX : g_ui.split_up;
        draw_page(g_ui.tab, g_lay.pane[up]);
        g_ui.tab = tab;
        draw_page(tab, g_lay.pane[!up]);
        const SDL_Rect a = g_lay.pane[!up];
        fill(a.x, g_lay.pane[1].y - 3, a.w, 3, LINE2);
        frame(a.x, a.y, a.w, a.h, 2, alpha(ACCENT, 130));
    } else draw_page(tab, g_lay.full);
    g_ui_input.tag = 0;
    geo_flush(); text_flush();
    const SDL_Rect mine = g_lay.body;
    g_lay.body = g_lay.full;                                    /* menus cover both */
    draw_desktop_panel();
    draw_overlay();
    if (g_ui.mat_pick) draw_matrix_pick();
    draw_top();
    draw_shortcuts();
    draw_hints();
    geo_flush(); text_flush();
    draw_rec_strip();
    draw_tour();
    if (g_ui.keys_list && !g_ui.overlay) draw_keys_list();
    if (pad_layer() == LAYER_PLAIN || (pad_layer() == LAYER_EDIT && (g_ui.tab == TAB_ARRANGE || g_ui.tab == TAB_ROLL))) draw_toast(t);
    geo_flush(); text_flush();
    g_lay.body = mine;
}
