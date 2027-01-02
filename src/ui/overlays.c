/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- overlays: browser + settings ------------------------------------------------------- */
static void draw_list_overlay(const char *title, int n, const char *(*row)(int, int *), const char *const *names, const char *foot) {
    int u = g_lay.u, W = g_lay.W;
    SDL_Rect b = g_lay.body;
    int x = u, y = b.y + u / 2, w = W - 2 * u, h = b.h - u;
    fill(0, b.y, W, b.h, alpha(BG, 200));
    rbox(x, y, w, h, u / 3, PANEL);
    frame(x, y, w, h, 1, LINE2);
    text_fit(F_BOLD, S_MD, x + u / 2, y + u / 3, w - u, ACCENT, title);
    int rh = text_h(S_MD) + u / 2, ly = y + u * 3 / 2, rows = (h - u * 3) / rh;
    if (g_ui.ov_sel < g_ui.ov_scroll) g_ui.ov_scroll = g_ui.ov_sel;
    if (g_ui.ov_sel >= g_ui.ov_scroll + rows) g_ui.ov_scroll = g_ui.ov_sel - rows + 1;
    for (int i = g_ui.ov_scroll; i < n && i < g_ui.ov_scroll + rows; i++) {
        int yy = ly + (i - g_ui.ov_scroll) * rh, hdr = 0;
        const char *s = row ? row(i, &hdr) : names[i];
        if (i == g_ui.ov_sel) rbox(x + u / 4, yy, w - u / 2, rh - 2, u / 5, PANEL2);
        if (i == g_ui.ov_sel) fill(x + u / 4, yy, 3, rh - 2, ACCENT);
        text_fit(hdr ? F_SEMI : F_BOLD, S_MD, x + u, vcen(S_MD, yy, rh - 2), w - u * 2, hdr ? DIM : i == g_ui.ov_sel ? TEXT : mixc(TEXT, DIM, 0.3f), s);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { x + u / 4, yy, w - u / 2, rh - 2 },
                                               .id = UI_CTL_OVERLAY_ROW_BASE + i });
    }
    if (!n) text(F_SEMI, S_MD, x + u, ly, DIM, "(empty)");
    if (foot) text_fit(F_SEMI, S_SM, x + u / 2, y + h - text_h(S_SM) - u / 4, w - u, FAINT, foot);
}

/* ---- settings: category tabs + rows --------------------------------------------------- */
static const char *SET_TAB[SET_COUNT] = { "SONG", "RECORD", "RENDER", "SLICE", "THEME", "PADS", "MIDI / LINK" };
static const char *SET_SUB[SET_COUNT] = { "save / load / tempo / key", "what gets recorded + record source", "clips and ranges to audio", "cut sounds, fill pads, keep them",
                                          "colours and contrast", "gamepad layers and mappings",
                                          "USB / WiFi MIDI and Ableton Link" };
/* the sound and its cuts, under the rows of the SLICE page */
static void slice_strip(int x, int y, int w, int h) {
    const Track *tr = &g_song.tr[g_ui.track]; SmpView v; rbox(x, y, w, h, 3, BG);
    if (!smp_track(tr) || !smp_view(tr, 0, &v)) { text_c(F_SEMI, S_SM, x + w / 2.f, y + h / 2.f - text_h(S_SM) / 2.f, FAINT, "The cuts show here"); return; }
    const SmpCuts *c = smp_slices(tr) ? v.cuts : NULL; const int n = c ? c->n : 0, sel = n ? (g_ui.sa_pad < n ? g_ui.sa_pad : n - 1) : -1; int a0 = 0, a1 = w, pn, pz; float pp;
    if (n) { a0 = (int)((double)c->at[sel] / v.n * w); a1 = (int)((double)c->at[sel + 1] / v.n * w); fill(x + a0, y, a1 - a0 > 1 ? a1 - a0 : 1, h, PANEL2); }
    smp_wave(x, y, w, h, smp_columns(&v), 0, 1, a0, a1, TRACKC[g_ui.track]);
    for (int i = 0; i < n; i++) vline(x + (int)((double)c->at[i] / v.n * w), y, h, i == sel || i == sel + 1 ? ACCENT : alpha(TEXT, 110));
    if (smp_playing(g_ui.track, &pn, &pz, &pp)) fill(x + (int)(pp * w), y, 2, h, TEXT);
}
static void draw_settings(void) {
    int u = g_lay.u, W = g_lay.W;
    SDL_Rect b = g_lay.body;
    int x = u, y = b.y + u / 2, w = W - 2 * u, h = b.h - u;
    fill(0, b.y, W, b.h, alpha(BG, 200));
    rbox(x, y, w, h, u / 3, PANEL);
    frame(x, y, w, h, 1, LINE2);
    text_fit(F_BOLD, S_MD, x + u / 2, y + u / 3, w - u * 2, ACCENT, "SETTINGS");
    if (g_ui.set_page >= 0 && g_ui.set_page < SET_COUNT)
        text_r(F_SEMI, S_SM, x + w - u / 2, y + u / 2, DIM, SET_SUB[g_ui.set_page]);
    int ty = y + u * 3 / 2, th = u * 3 / 2;
    int tw = (w - u) / SET_SHOWN;
    for (int i = 0; i < SET_SHOWN; i++) {
        int tx = x + u / 2 + i * tw;
        int on = i == g_ui.set_page;
        rbox(tx, ty, tw - 2, th, u / 5, on ? PANEL2 : PANEL);
        if (on) fill(tx, ty + th - 3, tw - 2, 3, ACCENT);
        text_c(F_BOLD, S_SM, tx + (tw - 2) / 2.f, vcen(S_SM, ty, th), on ? TEXT : FAINT, SET_TAB[i]);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { tx, ty, tw - 2, th },
                                               .id = UI_CTL_SETTINGS_TAB_BASE + i });
    }
    int rh = text_h(S_MD) + u / 2;
    int ly = ty + th + u / 3;
    int foot = text_h(S_SM) + u / 3;
    int sw_h = g_ui.set_page == SET_THEME ? u * 2 : g_ui.set_page == SET_SLICE ? u * 4 : 0;
    int rows = (y + h - ly - foot - sw_h) / rh;
    if (rows < 1) rows = 1;
    int n = settings_rows();
    if (g_ui.ov_sel < g_ui.ov_scroll) g_ui.ov_scroll = g_ui.ov_sel;
    if (g_ui.ov_sel >= g_ui.ov_scroll + rows) g_ui.ov_scroll = g_ui.ov_sel - rows + 1;
    for (int i = g_ui.ov_scroll; i < n && i < g_ui.ov_scroll + rows; i++) {
        int yy = ly + (i - g_ui.ov_scroll) * rh, hdr = 0;
        const char *s = settings_row(i, &hdr);
        if (i == g_ui.ov_sel) rbox(x + u / 4, yy, w - u / 2, rh - 2, u / 5, PANEL2);
        if (i == g_ui.ov_sel) fill(x + u / 4, yy, 3, rh - 2, ACCENT);
        text_fit(hdr ? F_SEMI : F_BOLD, S_MD, x + u, vcen(S_MD, yy, rh - 2), w - u * 2, hdr ? DIM : i == g_ui.ov_sel ? TEXT : mixc(TEXT, DIM, 0.3f), s);
    }
    if (!n) text(F_SEMI, S_MD, x + u, ly, DIM, "(empty)");
    if (g_ui.set_page == SET_THEME) {
        int sy = y + h - foot - sw_h + u / 2;
        text(F_SEMI, S_SM, x + u / 2, sy - text_h(S_SM) - u / 4, FAINT, "PREVIEW");
        const Col sw[8] = { BG, PANEL2, TEXT, DIM, ACCENT, PLAYC, WARN, RECC }; int swid = (w - u) / 24;
        for (int i = 0; i < 24; i++) {
            int sx = x + u / 2 + i * swid;
            rbox(sx, sy, swid - 2, u, u / 5, i < 8 ? sw[i] : TRACKC[i - 8]);
            if (i < 2) frame(sx, sy, swid - 2, u, 1, LINE2);
        }
    }
    if (g_ui.set_page == SET_SLICE) slice_strip(x + u / 2, y + h - foot - sw_h + u / 4, w - u, sw_h - u / 2);
    text_fit(F_SEMI, S_SM, x + u / 2, y + h - foot, w - u, FAINT,
             "L1 / R1 category   \xC2\xB7   <> change   \xC2\xB7   A do it   \xC2\xB7   B close");
}

static void draw_overlay(void) {
    if (g_ui.overlay == OV_INSERT) { draw_insert(); return; }
    if (g_ui.overlay == OV_BROWSER) {
        int n; const char **names; const char *dir;
        browser_list(&n, &names, &dir);
        char t[200]; snprintf(t, sizeof t, "%s  \xC2\xB7  %s%s%s", g_ui.browse_for == 4 ? "RELINK OFFLINE SAMPLE" : g_ui.browse_for == 3 ? "IMPORT MIDI FILE (NEW CHANNELS)" : g_ui.browse_for == 2 ? "SAMPLE4ALL" : g_ui.browse_for ? "SAMPLE FOR THE SAMPLER" : "IMPORT AUDIO AT THE CURSOR", dir,
                             browser_query()[0] ? "  \xC2\xB7  SEARCH: \"" : "", browser_query()[0] ? browser_query() : "");
        draw_list_overlay(t, n, NULL, names, browser_selected_info());
    } else if (g_ui.overlay == OV_PLUGINS) {
        draw_plugins();
    } else if (g_ui.overlay == OV_SETTINGS) {
        draw_settings();
    }
}


/* ---- MATRIX source/destination picker -------------------------------------------------- */
static void draw_matrix_pick(void) {
    int u = g_lay.u, W = g_lay.W;
    SDL_Rect b = g_lay.body;
    int kind = g_ui.mat_pick;
    int nc;
    const PickCat *cats = matrix_categories(kind, &nc);
    int cat = g_ui.mat_pick_cat < 0 ? 0 : g_ui.mat_pick_cat >= nc ? nc - 1 : g_ui.mat_pick_cat;
    int x = u, y = b.y + u / 2, w = W - 2 * u, h = b.h - u;
    fill(0, b.y, W, b.h, alpha(BG, 215));
    rbox(x, y, w, h, u / 3, PANEL);
    frame(x, y, w, h, 1, ACCENT);
    char title[96];
    snprintf(title, sizeof title, "%s   \xC2\xB7   ROUTE %d", kind == 1 ? "MODULATION SOURCE" : "MODULATION DESTINATION", g_ui.mat_pick_row + 1);
    text_fit(F_BOLD, S_MD, x + u / 2, y + u / 3, w - u, ACCENT, title);

    int ty = y + u * 3 / 2, th = u * 3 / 2;
    int tw = (w - u) / nc;
    for (int i = 0; i < nc; i++) {
        int tx = x + u / 2 + i * tw;
        int on = i == cat;
        rbox(tx, ty, tw - 2, th, u / 5, on ? PANEL2 : PANEL);
        if (on) fill(tx, ty + th - 3, tw - 2, 3, ACCENT);
        text_c(F_BOLD, S_SM, tx + (tw - 2) / 2.f, vcen(S_SM, ty, th), on ? TEXT : FAINT, cats[i].name);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { tx, ty, tw - 2, th }, .id = UI_CTL_PICK_CAT_BASE + i });
    }

    const Track *tr = &g_song.tr[g_ui.track];
    int cur = g_ui.mat_pick_row >= tr->nmod ? -1 : kind == 1 ? tr->mod[g_ui.mat_pick_row].src : tr->mod[g_ui.mat_pick_row].dst;
    int rh = text_h(S_MD) + u / 2;
    int ly = ty + th + u / 3;
    int rows = (y + h - ly - text_h(S_SM) - u) / rh;
    int n = cats[cat].n;
    int sel = g_ui.mat_pick_sel < 0 ? 0 : g_ui.mat_pick_sel >= n ? n - 1 : g_ui.mat_pick_sel;
    int scroll = sel - rows + 1;
    if (scroll < 0) scroll = 0;
    for (int i = scroll; i < n && i < scroll + rows; i++) {
        int yy = ly + (i - scroll) * rh;
        const PickItem *it = &cats[cat].items[i];
        int on = i == sel, active = it->value == cur;
        if (on) rbox(x + u / 4, yy, w - u / 2, rh - 2, u / 5, PANEL2);
        if (on) fill(x + u / 4, yy, 3, rh - 2, ACCENT);
        Col c = on ? TEXT : active ? ACCENT : mixc(TEXT, DIM, 0.3f);
        text_fit(F_BOLD, S_MD, x + u, vcen(S_MD, yy, rh - 2), w - u * 4, c, it->name);
        if (active) text_r(F_BOLD, S_SM, x + w - u, vcen(S_SM, yy, rh - 2), ACCENT, "CURRENT");
        ui_input_add(&g_ui_input, (UiControl){ .rect = { x + u / 4, yy, w - u / 2, rh - 2 }, .id = UI_CTL_OVERLAY_ROW_BASE + i });
    }
    text_fit(F_SEMI, S_SM, x + u / 2, y + h - text_h(S_SM) - u / 4, w - u, FAINT,
             "L/R or L1/R1 category   \xC2\xB7   up/down item   \xC2\xB7   A choose   \xC2\xB7   B back");
}

/* the computer keyboard's shortcuts, from the table that runs them */
static void draw_keys_list(void) {
    SDL_Rect b = g_lay.body;
    const int u = g_lay.u, p = g_lay.pad, rh = text_h(S_SM) + p / 2 + 1, n = keys_shortcuts();
    const char *g, *k, *what, *last = "";
    int lines = 0, col = 0, w = b.w - 2 * p;
    for (int i = 0; i < n; i++) if (keys_shortcut(i, &g, &k, &what)) { if (strcmp(g, last)) lines += 1 + (lines > 0); last = g; lines++; }
    const int cols = w > u * 34 ? 2 : 1, per = (lines + cols - 1) / cols + 1, h = per * rh + u * 3;
    if (w > u * 60) w = u * 60;
    const int x0 = b.x + (b.w - w) / 2, y0 = b.y + (b.h - h) / 2 < b.y ? b.y : b.y + (b.h - h) / 2, cw = (w - u) / cols;
    fill(b.x, b.y, b.w, b.h, alpha(BG, 170));
    rbox(x0, y0, w, h, u / 3, PANEL); frame(x0, y0, w, h, 1, LINE2);
    text(F_BOLD, S_MD, x0 + u / 2, y0 + u / 2, ACCENT, "KEYBOARD");
    text_r(F_SEMI, S_SM, x0 + w - u / 2, y0 + u / 2, FAINT, "H or ESC closes");
    int row = 0; last = "";
    for (int i = 0; i < n; i++) {
        if (!keys_shortcut(i, &g, &k, &what)) continue;
        const int fresh = strcmp(g, last) != 0;
        if (fresh) { if (row) row++; if (row + 2 > per && col + 1 < cols) { col++; row = 0; } }
        else if (row >= per && col + 1 < cols) { col++; row = 0; }
        const int x = x0 + u / 2 + col * cw;
        if (fresh) { text(F_BOLD, S_SM, x, y0 + u * 2 + row * rh, FAINT, g); row++; last = g; }
        const float kw = cw * .38f;
        text_fit(F_BOLD, S_SM, x, y0 + u * 2 + row * rh, (int)kw - p, TEXT, k);
        text_fit(F_SEMI, S_SM, x + kw, y0 + u * 2 + row * rh, cw - (int)kw - u / 2, DIM, what);
        row++;
    }
}
