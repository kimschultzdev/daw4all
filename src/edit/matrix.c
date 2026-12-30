/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- MATRIX ---------------------------------------------------------------------------
 * The channel's modulation routes, SOURCE | DESTINATION | AMOUNT, as many as wanted: the row after
 * the last one is empty and A there adds a route. The d-pad moves over the cells, hold A + d-pad
 * changes one, B removes the route. Sources are the channel LFO, both sticks, the mod wheel and the
 * face / shoulder buttons while held. */
/* a stick as a source also means: record it */
static void route_wrote(Track *tr, int row) { if (row < tr->nmod && tr->mod[row].amount && tr->mod[row].src >= MOD_LX && tr->mod[row].src <= MOD_RY) tr->auto_write = 1; }
/* a new route: the LFO on the first of the usual destinations it does not move yet */
static int route_new(Track *tr) {
    static const uint8_t USUAL[8] = { P_M5, P_M2, P_PAN, P_M7, P_M6, P_M8, P_M1, P_SENDA };
    for (int k = 0; k < 8; k++) {
        int used = 0;
        for (int m = 0; m < tr->nmod; m++) used |= tr->mod[m].src == MOD_LFO && tr->mod[m].dst == USUAL[k];
        if (!used) return mod_add(tr, MOD_LFO, USUAL[k], 64);
    }
    return mod_add(tr, MOD_LFO, P_M5, 64);
}
static void matrix_pick_open(int kind) {
    int t = g_ui.track;
    if (t < 0 || t >= g_song.track_count) return;
    const Track *tr = &g_song.tr[t];
    int nc, row = clampi(g_ui.mat_row, 0, tr->nmod), cat = 0, sel = 0;
    const PickCat *cats = matrix_categories(kind, &nc);
    if (row < tr->nmod) {
        int cur = kind == 1 ? tr->mod[row].src : tr->mod[row].dst;
        for (int c = 0; c < nc; c++)
            for (int i = 0; i < cats[c].n; i++)
                if (cats[c].items[i].value == cur) { cat = c; sel = i; }
    }
    g_ui.mat_pick = kind; g_ui.mat_pick_row = row; g_ui.mat_pick_cat = cat; g_ui.mat_pick_sel = sel;
}

static void matrix_pick_action(int a) {
    int kind = g_ui.mat_pick;
    int nc;
    const PickCat *cats = matrix_categories(kind, &nc);
    int cat = clampi(g_ui.mat_pick_cat, 0, nc - 1);
    int sel = clampi(g_ui.mat_pick_sel, 0, cats[cat].n - 1);
    if (a == ACT_BACK || a == ACT_ALT || a == ACT_MENU) { g_ui.mat_pick = 0; return; }
    if (a == ACT_TAB_PREV || a == ACT_LEFT) {
        g_ui.mat_pick_cat = (cat + nc - 1) % nc; g_ui.mat_pick_sel = 0; return;
    }
    if (a == ACT_TAB_NEXT || a == ACT_RIGHT) {
        g_ui.mat_pick_cat = (cat + 1) % nc; g_ui.mat_pick_sel = 0; return;
    }
    if (a == ACT_UP) { g_ui.mat_pick_sel = clampi(sel - 1, 0, cats[cat].n - 1); return; }
    if (a == ACT_DOWN) { g_ui.mat_pick_sel = clampi(sel + 1, 0, cats[cat].n - 1); return; }
    if (a != ACT_OK) return;
    g_ui.mat_pick = 0;
    int t = g_ui.track, row = g_ui.mat_pick_row, v = cats[cat].items[sel].value;
    if (t < 0 || t >= g_song.track_count) return;
    Track *tr = &g_song.tr[t];
    undo_push(0); song_lock();
    if (row >= tr->nmod) row = route_new(tr);
    if (row >= 0) { if (kind == 1) tr->mod[row].src = (uint8_t)v; else tr->mod[row].dst = (uint8_t)v; if (!tr->mod[row].amount) tr->mod[row].amount = 64; route_wrote(tr, row); }
    song_unlock();
    if (row < 0) return;
    g_ui.mat_row = row; g_ui.mat_col = kind == 1 ? 0 : 1;
    ui_toast("Route %d: %s -> %s", row + 1, MOD_SRC_NAME[tr->mod[row].src], track_param(t, tr->mod[row].dst));
}

static void matrix_action(int a) {
    int t = g_ui.track;
    if (t < 0 || t >= g_song.track_count) return;
    Track *tr = &g_song.tr[t];
    int row = g_ui.mat_row = clampi(g_ui.mat_row, 0, tr->nmod), col = clampi(g_ui.mat_col, 0, 2), fresh = row >= tr->nmod;
    if (!ok_held()) {
        switch (a) {
        case ACT_UP: g_ui.mat_row = clampi(row - 1, 0, tr->nmod); break;
        case ACT_DOWN: g_ui.mat_row = clampi(row + 1, 0, tr->nmod); break;
        case ACT_LEFT: g_ui.mat_col = clampi(col - 1, 0, 2); break;
        case ACT_RIGHT: g_ui.mat_col = clampi(col + 1, 0, 2); break;
        case ACT_OK:
            if (fresh) {
                undo_push(0); song_lock(); int ok = route_new(tr); song_unlock();
                if (ok < 0) ui_toast("Every source already has its own route to every setting"); else ui_toast("Route %d: LFO -> %s +64", row + 1, track_param(t, tr->mod[ok].dst));
                g_ui.mat_col = 0;
            } else if (col < 2) matrix_pick_open(col + 1);
            else audition(t, track_note(t), 100);
            break;
        case ACT_BACK: case ACT_DELETE:
            if (fresh) break;
            undo_push(0); song_lock(); mod_remove(tr, row); song_unlock();
            ui_toast("Route %d removed", row + 1);
            break;
        case ACT_ALT: matrix_pick_open(1); break;   /* X: source picker */
        case ACT_MENU: matrix_pick_open(2); break;  /* Y: destination picker */
        case ACT_ZOOM_OUT: case ACT_ZOOM_IN:        /* L2 / R2: amount */
            undo_push(fresh ? 0 : 900 + row * 4 + 2); song_lock();
            if (fresh) route_new(tr);
            else tr->mod[row].amount = (int8_t)clampi(tr->mod[row].amount + (a == ACT_ZOOM_IN ? 8 : -8), -127, 127);
            song_unlock(); g_ui.mat_col = 2;
            break;
        }
        return;
    }
    int d = a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : a == ACT_UP ? 4 : a == ACT_DOWN ? -4 : 0;
    if (!d || fresh) return;
    undo_push(900 + row * 4 + col);
    song_lock();
    if (col == 0) tr->mod[row].src = (uint8_t)((tr->mod[row].src + d + NMODSRC) % NMODSRC);
    else if (col == 1) do tr->mod[row].dst = (uint8_t)((tr->mod[row].dst + d + NPARAMS) % NPARAMS); while (!param_reaches(t, tr->mod[row].dst) && (d = d > 0 ? 1 : -1));
    else tr->mod[row].amount = (int8_t)clampi(tr->mod[row].amount + d * (a == ACT_UP || a == ACT_DOWN ? 4 : 2), -127, 127);
    route_wrote(tr, row);
    song_unlock();
}
