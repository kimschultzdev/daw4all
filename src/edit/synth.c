/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- SYNTH ------------------------------------------------------------------------ *
 * Rows: 0 instrument, 1 preset, 2-3 the eight macros, 4 envelope, 5 stick assignment.
 * The preset browser is category | preset; choosing a category selects the engine
 * (SYNTH, BASS, KEYS, PAD, LEAD, PLUCK, SAMPLER, MIDI OUT) and its first preset. */
int synth_rows(int engine);
static int syn_cols(int row) { return row == 5 ? 2 : row <= 1 ? 1 : 4; }

/* Instrument surface focus: OSC/FILTER, AMP/FILTER ENV, then LFO1/LFO2/ENGINE. */
static int panel_from_rc(int r, int c) {
    static const int MAP[3][3] = { {0,1,-1}, {2,3,-1}, {4,5,6} };
    if (r < 0 || r > 2 || c < 0) return 0;
    if (c > (r == 2 ? 2 : 1)) c = r == 2 ? 2 : 1;
    return MAP[r][c];
}
static void panel_to_rc(int panel, int *r, int *c) {
    static const int R[] = {0,0,1,1,2,2,2}, C[] = {0,1,0,1,0,1,2};
    if (panel < 0 || panel > 6) panel = 0;
    *r = R[panel]; *c = C[panel];
}
static void panel_nav(int dir) {
    int r, c;
    panel_to_rc(g_ui.syn_panel, &r, &c);
    if (dir == ACT_UP) r--;
    if (dir == ACT_DOWN) r++;
    if (dir == ACT_LEFT) c--;
    if (dir == ACT_RIGHT) c++;
    if (r < 0) r = 0;
    if (r > 2) r = 2;
    if (c < 0) c = 0;
    int mc = r == 2 ? 3 : 2;
    if (c >= mc) c = mc - 1;
    int next = panel_from_rc(r, c);
    if (next != g_ui.syn_panel) g_ui.syn_knob_bank = 0;
    g_ui.syn_panel = next;
}

static Track g_pb_saved;
static int g_pb_saved_track = -1;
static void plugins_open(void) {
    int t = g_ui.track; Track *tr = &g_song.tr[t];
    g_pb_saved = *tr; g_pb_saved_track = t;
    undo_push(0);
    g_ui.pb_cat = plugin_cat(tr->engine);
    g_ui.pb_pre = tr->preset; g_ui.pb_col = 1;
    g_ui.overlay = OV_PLUGINS;
}
static void plugins_load(int listen) {
    int t = g_ui.track;
    if (g_ui.pb_cat < 0) g_ui.pb_cat = 0;
    if (g_ui.pb_cat >= NENGINES) g_ui.pb_cat = NENGINES - 1;
    int e = g_ui.pb_cat;
    if (g_ui.pb_pre >= preset_count(e)) g_ui.pb_pre = 0;
    song_lock();
    Track *tr = &g_song.tr[t];
    if (tr->engine != e || tr->preset != g_ui.pb_pre) {
        tr->engine = (uint8_t)e; tr->preset = (uint8_t)g_ui.pb_pre;
        preset_apply(tr, e, g_ui.pb_pre);
        tr->stick_p[0] = (uint8_t)plugin_stick(e, 0);
        tr->stick_p[1] = (uint8_t)plugin_stick(e, 1);
    }
    song_unlock();
    g_ui.dirty = 1;
    if (listen) audition(t, track_note(t), 100);
}
static void plugins_action(int a) {
    int e = g_ui.pb_cat;
    int d = a == ACT_DOWN ? 1 : a == ACT_UP ? -1 : 0;
    switch (a) {
    case ACT_LEFT: g_ui.pb_col = clampi(g_ui.pb_col - 1, 0, 1); break;
    case ACT_RIGHT: g_ui.pb_col = clampi(g_ui.pb_col + 1, 0, 1); break;
    case ACT_UP: case ACT_DOWN:
        if (g_ui.pb_col == 0) { g_ui.pb_cat = (g_ui.pb_cat + d + NENGINES) % NENGINES; g_ui.pb_pre = 0; plugins_load(1); }
        else { int np = preset_count(e); g_ui.pb_pre = (g_ui.pb_pre + d + np) % np; plugins_load(1); }
        break;
    case ACT_MENU: audition(g_ui.track, track_note(g_ui.track), 100); break;
    case ACT_OK: g_ui.overlay = OV_NONE; ui_toast("%s: %s", CAT_NAME[g_ui.pb_cat], preset_name(g_ui.pb_cat, g_ui.pb_pre)); break;
    case ACT_BACK: case ACT_ALT:
        if (g_pb_saved_track >= 0) { song_lock(); g_song.tr[g_pb_saved_track] = g_pb_saved; song_unlock(); }
        g_ui.overlay = OV_NONE; break;
    }
}

static void step_preset(int t, int d) {
    Track *tr = &g_song.tr[t];
    int e = tr->engine, count = preset_count(e);
    if (count < 2) return;
    undo_push(401 + t * 1000);
    song_lock();
    tr->preset = (uint8_t)((tr->preset + d + count) % count);
    preset_apply(tr, e, tr->preset);
    song_unlock();
    audition(t, track_note(t), 100);
    if (g_ui.tab != TAB_SYNTH) ui_toast("%s  /  %s", tr->name, preset_name(e, tr->preset));
}
static void assign_sample(int t, int si) {
    Track *tr = &g_song.tr[t];
    int pad = track_kit(tr) ? g_ui.sa_pad : 0;
    undo_push(0);
    song_lock();
    tr->sa_slot[tr->preset][pad] = (uint8_t)(si + 1);
    song_unlock();
    audition(t, track_note(t), 104);
    ui_toast("%s  /  %s", track_kit(tr) ? sa_pad_names[pad] : "C4", si < 0 ? "Factory sound" : g_samples[si].name);
}

/* 1.25: a kit's pads have their own settings. In THIS PAD mode (A on the knob rows) the knobs,
 * envelope and sticks edit the selected pad; a setting the pad never had follows the channel. */
static int syn_pad_mode(const Track *tr) { return track_kit(tr) && g_ui.sa_scope; }
static int syn_get(int t, int k) {
    const Track *tr = &g_song.tr[t];
    int q = sa_pp_index(k);
    if (syn_pad_mode(tr) && q >= 0 && tr->sa_pp[g_ui.sa_pad][q]) return tr->sa_pp[g_ui.sa_pad][q] - 1;
    return tr->p[k];
}
static void syn_set(int t, int k, int v) {
    Track *tr = &g_song.tr[t];
    int q = sa_pp_index(k);
    if (syn_pad_mode(tr) && q >= 0) {
        song_lock(); tr->sa_pp[g_ui.sa_pad][q] = (uint8_t)(clampi(v, 0, 127) + 1); song_unlock();
        g_ui.dirty = 1;
        return;
    }
    set_param(t, k, v);
}
static void syn_pad_pan(int t, int d) {
    Track *tr = &g_song.tr[t];
    uint8_t *pp = &tr->sa_pp[g_ui.sa_pad][SAP_PAN];
    int v = *pp ? *pp - 1 : 64;
    undo_push(470 + g_ui.sa_pad);
    song_lock(); *pp = (uint8_t)(clampi(v + d, 0, 127) + 1); song_unlock();
}

static void synth_action(int a) {
    int t = g_ui.track, held = ok_held();
    Track *tr = &g_song.tr[t];
    int e = tr->engine, nrows = synth_rows(e);
    if (g_ui.syn_row >= nrows) g_ui.syn_row = nrows - 1;
    int row = g_ui.syn_row;
    if (a == ACT_NUDGE_UP || a == ACT_NUDGE_DOWN) { g_ui.track = clampi(t + (a == ACT_NUDGE_DOWN ? 1 : -1), 0, g_song.track_count - 1); return; }
    if (a == ACT_ZOOM_OUT || a == ACT_ZOOM_IN) {
        int d = a == ACT_ZOOM_IN ? 1 : -1;
        if (track_kit(tr)) {
            g_ui.sa_pad = (g_ui.sa_pad + d + SA_PADS) % SA_PADS;
            g_ui.sa_bank = g_ui.sa_pad / 8;
            audition(t, track_note(t), 104);
        } else step_preset(t, d);
        return;
    }
    if (a == ACT_BACK && e == ENG_SA && row == 1) { assign_sample(t, -1); return; }
    if (a == ACT_ALT) {
        if (e == ENG_SAMPLER || e == ENG_SA) { g_ui.overlay = OV_BROWSER; g_ui.browse_for = e == ENG_SA ? 2 : 1; g_ui.ov_sel = 0; g_ui.ov_scroll = 0; }
        else plugins_open();
        return;
    }
    if (a == ACT_MENU) { audition(t, track_note(t), 100); return; }
    if (a == ACT_OK && !held && e <= ENG_PLUCK && row >= 2 && g_ui.syn_panel < 4) {
        g_ui.syn_knob_bank = (g_ui.syn_knob_bank + 1) % 3;
        g_ui.dirty = 1;
        return;
    }
    if (a == ACT_OK && !held) {
        if (row <= 1) { plugins_open(); return; }
        if (track_kit(tr) && row == 5 && g_ui.sa_scope && g_ui.syn_col == 1) {   /* RESET PAD */
            undo_push(0); song_lock(); memset(tr->sa_pp[g_ui.sa_pad], 0, SA_PP); song_unlock();
            ui_toast("%s follows the channel again", sa_pad_names[g_ui.sa_pad]); return;
        }
        if (track_kit(tr) && row >= 2 && row <= 4) {          /* A: ALL PADS <-> THIS PAD */
            g_ui.sa_scope ^= 1;
            ui_toast(g_ui.sa_scope ? "Editing %s only (L2 / R2: other pad, A: all pads)" : "Editing ALL PADS (the channel)%s",
                     g_ui.sa_scope ? sa_pad_names[g_ui.sa_pad] : "");
            return;
        }
        audition(t, track_note(t), 100);
        return;
    }
    if (row <= 1 && (a == ACT_LEFT || a == ACT_RIGHT)) {
        int d = a == ACT_RIGHT ? 1 : -1;
        if (row == 1) { step_preset(t, d); return; }
        undo_push(400);
        song_lock();
        track_set_engine(t, (e + d + NENGINES) % NENGINES, 0);
        song_unlock();
        g_ui.syn_col = 0;
        audition(t, track_note(t), 100);
        return;
    }
    /* instrument surface panel navigation (e <= ENG_PLUCK, rows >= 2) */
    int inst_surf = e <= ENG_PLUCK && row >= 2;
    if (!held && inst_surf && (a == ACT_UP || a == ACT_DOWN || a == ACT_LEFT || a == ACT_RIGHT)) {
        if (a == ACT_UP && row == 2) {
            /* leaving the instrument surface upward */
            g_ui.syn_row = 1;
            g_ui.syn_col = 0;
            g_ui.syn_knob_bank = 0;
            return;
        }
        panel_nav(a);
        return;
    }
    if (!held) {
        if (a == ACT_UP) g_ui.syn_row = clampi(row - 1, 0, nrows - 1);
        if (a == ACT_DOWN) g_ui.syn_row = clampi(row + 1, 0, nrows - 1);
        if (a == ACT_LEFT) g_ui.syn_col--;
        if (a == ACT_RIGHT) g_ui.syn_col++;
        /* entering the instrument surface from above */
        if (e <= ENG_PLUCK && g_ui.syn_row >= 2 && row < 2) { g_ui.syn_panel = 0; g_ui.syn_knob_bank = 0; }
        g_ui.syn_col = clampi(g_ui.syn_col, 0, syn_cols(g_ui.syn_row) - 1);
        if (a == ACT_BACK && row >= 2 && row <= 4) {        /* B: back to the preset's value (a pad: follow the channel) */
            int k = row == 4 ? P_ATK + g_ui.syn_col : P_M1 + (row - 2) * 4 + g_ui.syn_col;
            undo_push(0);
            if (syn_pad_mode(tr)) { song_lock(); tr->sa_pp[g_ui.sa_pad][sa_pp_index(k)] = 0; song_unlock(); }
            else { Track tmp = *tr; preset_apply(&tmp, e, tr->preset); set_param(t, k, tmp.p[k]); }
        }
        if (a == ACT_BACK && row == 5 && syn_pad_mode(tr) && g_ui.syn_col == 0) {   /* B on PAN: centre */
            undo_push(0); song_lock(); tr->sa_pp[g_ui.sa_pad][SAP_PAN] = 0; song_unlock();
        }
        return;
    }
    int d = a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : a == ACT_UP ? 8 : a == ACT_DOWN ? -8 : 0;
    if (!d || row < 2) return;
    if (row == 5 && syn_pad_mode(tr)) { if (g_ui.syn_col == 0) syn_pad_pan(t, d); return; }
    if (row == 5) {                                        /* which settings the left stick moves */
        undo_push(0); song_lock();
        uint8_t *sp = &tr->stick_p[g_ui.syn_col];
        uint8_t top = P_REL + 1;
        *sp = (uint8_t)((*sp + (d > 0 ? 1 : -1) + top) % top);
        song_unlock(); return;
    }
    int k = row == 4 ? P_ATK + g_ui.syn_col : P_M1 + (row - 2) * 4 + g_ui.syn_col;
    undo_push(410 + k);
    syn_set(t, k, syn_get(t, k) + d);
}
