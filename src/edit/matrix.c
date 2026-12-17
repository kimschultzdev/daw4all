/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- MATRIX ---------------------------------------------------------------------------
 * A list of modulation slots for the current track. No submenu: the d-pad moves
 * over SOURCE | DEST | AMOUNT, hold A + d-pad changes the field, A adds a free
 * slot, B clears it. Sources are the track LFO, both sticks, the mod wheel and
 * the face/shoulder buttons while held. */
/* ---- MATRIX source/destination pickers ------------------------------------------------ */
static void matrix_pick_open(int kind) {
    int t = g_ui.track;
    if (t < 0 || t >= g_song.track_count) return;
    int row = clampi(g_ui.mat_row, 0, MAX_MODS - 1);
    const Track *tr = &g_song.tr[t];
    int nc;
    const PickCat *cats = matrix_categories(kind, &nc);
    int cur = kind == 1 ? tr->mod[row].src : tr->mod[row].dst;
    int cat = 0, sel = 0;
    if (tr->mod[row].amount) {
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
    int t = g_ui.track, row = g_ui.mat_pick_row;
    if (t < 0 || t >= g_song.track_count) { g_ui.mat_pick = 0; return; }
    int v = cats[cat].items[sel].value;
    undo_push(900 + row * 4 + (kind == 1 ? 0 : 1));
    song_lock();
    if (kind == 1) {
        g_song.tr[t].mod[row].src = (uint8_t)v;
        g_ui.mat_col = 0;
    } else {
        g_song.tr[t].mod[row].dst = (uint8_t)v;
        g_ui.mat_col = 1;
    }
    if (!g_song.tr[t].mod[row].amount) g_song.tr[t].mod[row].amount = 64;
    if (g_song.tr[t].mod[row].amount && g_song.tr[t].mod[row].src >= MOD_LX && g_song.tr[t].mod[row].src <= MOD_RY)
        g_song.tr[t].auto_write = 1;
    song_unlock();
    ui_toast("Slot %d: %s -> %s", row + 1, MOD_SRC_NAME[g_song.tr[t].mod[row].src], track_param(t, g_song.tr[t].mod[row].dst));
    g_ui.mat_pick = 0;
}

static void matrix_action(int a) {
    int t = g_ui.track;
    if (t < 0 || t >= g_song.track_count) return;
    Track *tr = &g_song.tr[t];
    int row = clampi(g_ui.mat_row, 0, MAX_MODS - 1), col = clampi(g_ui.mat_col, 0, 2);
    int held = ok_held();
    if (!held) {
        switch (a) {
        case ACT_UP: g_ui.mat_row = clampi(row - 1, 0, MAX_MODS - 1); break;
        case ACT_DOWN: g_ui.mat_row = clampi(row + 1, 0, MAX_MODS - 1); break;
        case ACT_LEFT: g_ui.mat_col = clampi(col - 1, 0, 2); break;
        case ACT_RIGHT: g_ui.mat_col = clampi(col + 1, 0, 2); break;
        case ACT_OK:
            if (tr->mod[row].amount == 0) {
                undo_push(0); song_lock();
                tr->mod[row].src = MOD_LFO; tr->mod[row].dst = P_M5; tr->mod[row].amount = 64;
                song_unlock();
                ui_toast("Modulation %d: LFO -> %s +64", row + 1, track_param(t,P_M5));
            } else if (col == 0) matrix_pick_open(1);
            else if (col == 1) matrix_pick_open(2);
            else { audition(t, track_note(t), 100); ui_toast("Slot %d: %s -> %s", row + 1, MOD_SRC_NAME[tr->mod[row].src], track_param(t, tr->mod[row].dst)); }
            break;
        case ACT_BACK: case ACT_DELETE:
            if (tr->mod[row].amount) {
                undo_push(0); song_lock();
                tr->mod[row].amount = 0; tr->mod[row].src = 0; tr->mod[row].dst = 0;
                song_unlock();
                ui_toast("Modulation %d cleared", row + 1);
            }
            break;
        case ACT_ALT: matrix_pick_open(1); break;   /* X: source picker */
        case ACT_MENU: matrix_pick_open(2); break;  /* Y: destination picker */
        case ACT_ZOOM_OUT: case ACT_ZOOM_IN:        /* L2 / R2: amount */
            undo_push(900 + row * 3 + 2); song_lock();
            if (!tr->mod[row].amount) { tr->mod[row].amount = 64; tr->mod[row].src = MOD_LFO; tr->mod[row].dst = P_M5; }
            tr->mod[row].amount = (int8_t)clampi(tr->mod[row].amount + (a == ACT_ZOOM_IN ? 8 : -8), -127, 127);
            g_ui.mat_col = 2; song_unlock();
            ui_toast("Slot %d amount: %+d", row + 1, tr->mod[row].amount);
            break;
        }
        return;
    }
    int d = a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : a == ACT_UP ? 4 : a == ACT_DOWN ? -4 : 0;
    if (!d) return;
    undo_push(900 + row * 4 + col);
    song_lock();
    if (col == 0) tr->mod[row].src = (uint8_t)((tr->mod[row].src + d + NMODSRC) % NMODSRC);
    else if (col == 1) tr->mod[row].dst = (uint8_t)((tr->mod[row].dst + d + NPARAMS) % NPARAMS);
    else tr->mod[row].amount = (int8_t)clampi(tr->mod[row].amount + d * (a == ACT_UP || a == ACT_DOWN ? 4 : 2), -127, 127);
    if (tr->mod[row].amount && tr->mod[row].src >= MOD_LX && tr->mod[row].src <= MOD_RY) tr->auto_write = 1;
    song_unlock();
}
