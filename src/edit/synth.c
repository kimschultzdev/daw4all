/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- SYNTH ------------------------------------------------------------------------ *
 * Rows: 0 instrument, 1 preset, 2-3 the eight macros, 4 envelope, 5 stick assignment.
 * The preset menu is PLUGIN | CATEGORY | PRESET (the lists are plg_* in synth.c). It previews on
 * the live channel; one undo step is recorded only when a different sound is kept. */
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
    if (is_wave_track(g_ui.track) && (g_ui.syn_panel >= WAVE_FIRST || (g_ui.syn_panel >= 4 && dir == ACT_DOWN))) {
        int at = g_ui.syn_panel - WAVE_FIRST;
        int next = at < 0 ? WAVE_FIRST + (g_ui.syn_panel == 6) :
                   dir == ACT_UP ? (at < 2 ? 4 + 2 * at : g_ui.syn_panel - 2) :
                   dir == ACT_DOWN ? (at < WAVE_MODULES - 2 ? g_ui.syn_panel + 2 : g_ui.syn_panel) :
                   WAVE_FIRST + (at / 2) * 2 + (dir == ACT_RIGHT);
        if (next != g_ui.syn_panel) g_ui.syn_knob_bank = 0;
        g_ui.syn_panel = next;
        return;
    }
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
static int g_pb_track;
static int plugins_full(void) { return g_ui.pb_plug == PLG_WAVE && !wave_free_for(g_pb_track); }
static void wave_full_toast(void) { ui_toast("WAVE4ALL: %d of %d in use", wave_count(), wave_max()); }
static void plugins_find(const Track *tr) {       /* the row of tr's own sound; -1 = it is missing */
    g_ui.pb_plug = plg_of(tr);
    g_ui.pb_cat = plg_track_cat(tr);
    g_ui.pb_pre = plg_row(g_ui.pb_plug, g_ui.pb_cat, plg_track_id(tr));
}
static void plugins_open(void) {
    g_pb_track = g_ui.track;
    g_pb_saved = g_song.tr[g_pb_track];
    plugins_find(&g_pb_saved);
    g_ui.pb_col = plugins_full() ? 0 : 2;
    g_ui.overlay = OV_PLUGINS; g_sample_keep = &g_pb_saved;
}
/* sound `id` of a plugin on a copy of the channel; 0 = WAVE4ALL has no instance free */
static int plugin_put(Track *n, int t, int plug, int id) {
    /* Nothing of the last instrument stays: not its settings, not those of its pads or slices, not its file or kit. */
    const Track was = *n;
    if (plug != PLG_MIDI || n->engine != ENG_MIDI) { Track m = *n; preset_apply(&m, ENG_SYNTH, 0); memcpy(n->p, m.p, sizeof n->p); }
    memset(&n->wed, 0, sizeof n->wed);
    memset(n->sa_pp, 0, sizeof n->sa_pp); n->nslice = 0; memset(n->slice, 0, sizeof n->slice);
    if (plug != PLG_SAMPLER && n->engine == ENG_SAMPLER) n->sa_slot[0][0] = 0;
    if (n->kitname[0]) { memset(n->sa_slot, 0, sizeof n->sa_slot); n->kitname[0] = 0; }
    if (plug == PLG_WAVE) { if (!wave_apply(n, t, id)) { *n = was; return 0; } }
    else if (plug == PLG_SAMPLER) smp_apply(n, id);
    else if (plug == PLG_SA && id % 256 >= SA_PRESETS) { if (!library_kit_put(n, id % 256 - SA_PRESETS)) { *n = was; ui_toast("This kit cannot be read"); return 0; } }
    else {
        int e = id / 256, i = id % 256;
        n->wsound = 0; memset(n->wmiss, 0, sizeof n->wmiss);
        if (e == ENG_MIDI && n->engine == ENG_MIDI) {      /* another channel, same transpose and velocity */
            Track m = *n; preset_apply(&m, e, i);
            n->p[P_M1] = m.p[P_M1]; n->preset = (uint8_t)i;
            return 1;
        }
        n->engine = (uint8_t)e; n->preset = (uint8_t)i; n->wave = 0; n->kitname[0] = 0; n->nslice = 0;
        preset_apply(n, e, i);
    }
    n->stick_p[0] = (uint8_t)plugin_stick(n->engine, 0);
    n->stick_p[1] = (uint8_t)plugin_stick(n->engine, 1);
    return 1;
}
int sound_put(int t, int plug, int id) {
    if (t < 0 || t >= g_song.track_count || id < 0) return 0;
    Track n = g_song.tr[t];
    if (!plugin_put(&n, t, plug, id)) return 0;
    undo_push(0); song_lock(); g_song.tr[t] = n; song_unlock();
    if (plug != PLG_WAVE) wave_detach(t);
    return 1;
}
static void plugins_load(void) {
    int t = g_pb_track, plug = g_ui.pb_plug, id = plg_id(plug, g_ui.pb_cat, g_ui.pb_pre);
    Track *tr = &g_song.tr[t], n = g_pb_saved;
    g_ui.dirty = 1;
    if (!plugins_full()) {
        if (id < 0) return;
        if (plg_of(tr) != plug || plg_track_id(tr) != id) {
            /* back on the sound the channel came with: exactly as it was, edits included */
            int own = plg_of(&g_pb_saved) == plug && plg_track_id(&g_pb_saved) == id;
            if (own ? plug == PLG_WAVE && !wave_attach(t, id, n.bank, NULL) : !plugin_put(&n, t, plug, id)) return;
        } else n = *tr;
    }
    song_lock(); *tr = n; song_unlock();      /* WAVE4ALL full: the channel keeps its own sound */
    if (plg_of(tr) != PLG_WAVE) wave_park(t);
    if (plug == PLG_SAMPLER) {                /* the next steps through the menu */
        static const int NEAR[3] = { 1, -1, 2 }; int near[3];
        for (int i = 0; i < 3; i++) { const int k = plg_id(plug, g_ui.pb_cat, g_ui.pb_pre + NEAR[i]); near[i] = k < sounds_count() ? k : -1; }
        sounds_sync(0); sounds_ahead(near, 3);
    }
    if (plug == PLG_SA) {
        static const int NEAR[6] = { 1, 2, -1, 3, -2, 4 }; int near[6];
        for (int i = 0; i < 6; i++) { const int k = plg_id(plug, g_ui.pb_cat, g_ui.pb_pre + NEAR[i]); near[i] = k < 0 ? -1 : k % 256; }
        kits_ahead(near, 6);
    }
    kits_sync();
    audition_stop();                          /* choosing is silent: Y plays the sound */
}
static void plugins_cancel(void) {
    song_lock(); g_song.tr[g_pb_track] = g_pb_saved; song_unlock();
    audition_stop(); g_sample_keep = NULL;
    wave_sync();                              /* before the menu closes: its place is still reserved */
    g_ui.overlay = OV_NONE;
}
static void plugins_action(int a) {
    int plug = g_ui.pb_plug, cat = g_ui.pb_cat, n = plg_count(plug, cat);
    int d = a == ACT_DOWN ? 1 : a == ACT_UP ? -1 : 0, page = a == ACT_ZOOM_IN ? 8 : a == ACT_ZOOM_OUT ? -8 : 0;
    switch (a) {
    case ACT_LEFT: g_ui.pb_col = clampi(g_ui.pb_col - 1, 0, 2); break;
    case ACT_RIGHT: if (!plugins_full()) g_ui.pb_col = clampi(g_ui.pb_col + 1, 0, 2); break;
    case ACT_UP: case ACT_DOWN: case ACT_ZOOM_OUT: case ACT_ZOOM_IN:
        if (g_ui.pb_col == 0) {
            if (page) break;
            plug = (plug + d + NPLG) % NPLG;
            if (plug == plg_of(&g_pb_saved)) plugins_find(&g_pb_saved);
            else {                            /* BASS stays BASS where the plugin has it */
                int c = plg_cats(plug) - 1;
                while (c > 0 && strcmp(plg_cat_name(plug, c), plg_cat_name(g_ui.pb_plug, cat))) c--;
                if (!plg_count(plug, c)) c = 0;
                g_ui.pb_plug = plug; g_ui.pb_cat = c; g_ui.pb_pre = 0;
            }
        } else if (g_ui.pb_col == 1) {
            int id = plg_id(plug, cat, g_ui.pb_pre), nc = plg_cats(plug);
            g_ui.pb_cat = page ? clampi(cat + page, 0, nc - 1) : (cat + d + nc) % nc;
            const int go = d ? d : page > 0 ? -1 : 1;             /* over the empty ones: there is nothing to hear in them */
            for (int i = 0; i < nc && !plg_count(plug, g_ui.pb_cat); i++) g_ui.pb_cat = (g_ui.pb_cat + go + nc) % nc;
            g_ui.pb_pre = plg_row(plug, g_ui.pb_cat, id);        /* the same sound if it is in there too */
            if (g_ui.pb_pre < 0) g_ui.pb_pre = 0;
        } else {
            if (!n) break;
            int p = g_ui.pb_pre;
            g_ui.pb_pre = page ? clampi(p + page, 0, n - 1) : p < 0 ? (d > 0 ? 0 : n - 1) : (p + d + n) % n;
        }
        plugins_load();
        break;
    case ACT_MENU: audition_sound(g_pb_track, 100); break;
    case ACT_OK: {
        const Track *tr = &g_song.tr[g_pb_track];
        g_ui.overlay = OV_NONE; g_sample_keep = NULL;
        if (plugins_full()) { wave_full_toast(); break; }
        if (memcmp(tr, &g_pb_saved, sizeof *tr)) undo_push_track(g_pb_track, &g_pb_saved);
        library_used(plg_of(tr), plg_track_id(tr));
        ui_toast("%s: %s", PLG_NAME[plg_of(tr)], plg_track_name(tr));
        break; }
    case ACT_ALT: {                           /* X: a favorite, or not any more */
        const int id = plg_id(plug, cat, g_ui.pb_pre), on = g_ui.pb_col == 2 ? library_fav_toggle(plug, id) : -1;
        if (g_ui.pb_col != 2) { ui_toast("X marks a PRESET as a favorite"); break; }
        if (on < 0) { ui_toast("Files of this song cannot be favorites: SAVE SOUND first"); break; }
        ui_toast(on ? "%s is a favorite" : "%s is no longer a favorite", plg_name(plug, id));
        if (plg_id(plug, cat, g_ui.pb_pre) == id) break;
        n = plg_count(plug, cat);                 /* it has left the list: on to the next one, or to its own category */
        if (!n) { const Track *tr = &g_song.tr[g_pb_track]; g_ui.pb_cat = plg_track_cat(tr); g_ui.pb_pre = plg_row(plug, g_ui.pb_cat, id); break; }
        if (g_ui.pb_pre >= n) g_ui.pb_pre = n - 1;
        plugins_load();
        break; }
    case ACT_BACK: plugins_cancel(); break;
    }
}

/* The next sound of the plugin. The end of a category leads into the next one, so left / right alone
 * reaches every sound. */
static void step_preset(int t, int d) {
    Track *tr = &g_song.tr[t], n = *tr;
    int plug = plg_of(tr), cat = plg_track_cat(tr), cats = plg_cats_own(plug), row = plg_row(plug, cat, plg_track_id(tr));
    if (plug == PLG_WAVE && !wave_free_for(t)) { wave_full_toast(); return; }
    if (plg_count(plug, 0) < 2) return;
    row = row < 0 ? (d > 0 ? 0 : plg_count(plug, cat) - 1) : row + d;
    for (int i = 0; i < cats && cats > 1 && (row < 0 || row >= plg_count(plug, cat)); i++) {
        cat = 1 + (cat - 1 + d + cats - 1) % (cats - 1);            /* 0 is ALL */
        row = d > 0 ? 0 : plg_count(plug, cat) - 1;
    }
    if (cats == 1) { int count = plg_count(plug, cat); row = (row + count) % count; }
    if (!plugin_put(&n, t, plug, plg_id(plug, cat, row))) return;
    undo_push(401 + t * 1000);
    memcpy(n.stick_p, tr->stick_p, sizeof n.stick_p);
    song_lock(); *tr = n; song_unlock();
    kits_sync();
    if (plug == PLG_SAMPLER) { int next[2]; for (int i = 0; i < 2; i++) { const int k = plg_id(plug, cat, row + d * (i + 1)); next[i] = k < sounds_count() ? k : -1; } sounds_sync(0); sounds_ahead(next, 2); }
    if (plug == PLG_SA) { int next[2]; for (int i = 0; i < 2; i++) { const int k = plg_id(plug, cat, row + d * (i + 1)); next[i] = k < 0 ? -1 : k % 256; } kits_ahead(next, 2); }
    audition_stop();                          /* silent, as in the menu */
    if (g_ui.tab != TAB_SYNTH) ui_toast("%s  /  %s", tr->name, plg_track_name(tr));
}
/* The next plugin: WAVE4ALL, WAVE4ALL LITE, SAMPLE4ALL, SAMPLER, MIDI. BASS stays BASS where the plugin
 * has it, and going back to a plugin brings back the sound this channel had there, edits included. */
static void step_plugin(int t, int d) {
    static Track last[MAX_TRACKS][NPLG];
    static uint8_t have[MAX_TRACKS][NPLG];
    Track *tr = &g_song.tr[t], n = *tr;
    int from = plg_of(tr), to = from, cat = plg_track_cat(tr);
    last[t][from] = *tr; have[t][from] = 1;
    do to = (to + d + NPLG) % NPLG; while (to == PLG_WAVE && (!wave_preset_count() || !wave_free_for(t)) && to != from);
    if (to == from) return;
    int skipped = (from + d + NPLG) % NPLG != to;
    int back = have[t][to] && !strcmp(last[t][to].name, tr->name);
    if (back) {
        const Track *l = &last[t][to];
        n.engine = l->engine; n.preset = l->preset; n.wave = l->wave; n.wsound = l->wsound;
        n.wed = l->wed;
        memcpy(n.wmiss, l->wmiss, sizeof n.wmiss);
        for (int k = 0; k < NPARAMS; k++) if (!param_mixer(k)) n.p[k] = l->p[k];   /* the mixer strip stays */
        n.voice = l->voice; n.trim = l->trim; n.bank = l->bank;
        n.nslice = l->nslice; memcpy(n.slice, l->slice, sizeof n.slice); memcpy(n.kitname, l->kitname, sizeof n.kitname);
        if (to == PLG_SA || to == PLG_SAMPLER) { memcpy(n.sa_pp, l->sa_pp, sizeof n.sa_pp); n.sa_slot[0][0] = l->sa_slot[0][0]; }       /* the pads of a kit, the slices of a loop */
        if (to == PLG_SA && l->kitname[0]) {       /* a kit of your own: its files may have left the pool */
            Track k = n; const int i = library_kit_find(l->kitname); if (i >= 0 && library_kit_put(&k, i)) memcpy(n.sa_slot, k.sa_slot, sizeof n.sa_slot);
        } else if (n.sa_slot[0][0] && from == PLG_SA && tr->kitname[0]) { const uint8_t own = n.sa_slot[0][0]; memset(n.sa_slot, 0, sizeof n.sa_slot); n.sa_slot[0][0] = to == PLG_SAMPLER ? own : 0; }
        memcpy(n.stick_p, l->stick_p, sizeof n.stick_p);
        if (to == PLG_WAVE && !wave_attach(t, wave_sound(&n), n.bank, NULL)) return;
    } else {
        int c = plg_cats(to) - 1;
        while (c > 0 && strcmp(plg_cat_name(to, c), plg_cat_name(from, cat))) c--;
        if (!plugin_put(&n, t, to, plg_id(to, c, 0))) return;
    }
    undo_push(400);
    song_lock(); *tr = n; song_unlock();
    if (to != PLG_WAVE) wave_park(t);
    g_ui.syn_col = 0;
    kits_sync();
    audition_stop();
    if (skipped && !wave_free_for(t)) wave_full_toast();
}
static void assign_sample(int t, int si) {
    Track *tr = &g_song.tr[t];
    int pad = track_kit(tr) ? g_ui.sa_pad : 0;
    undo_push(0);
    song_lock();
    tr->sa_slot[tr->preset][pad] = (uint8_t)(si + 1);
    song_unlock();
    audition_sound(t, 104);
    ui_toast("%s  /  %s", track_kit(tr) ? sa_pad_names[pad] : "C4", si < 0 ? "Factory sound" : g_samples[si].name);
}

/* 1.25: a kit's pads have their own settings. In THIS PAD mode (A on the knob rows) the knobs,
 * envelope and sticks edit the selected pad; a setting the pad never had follows the channel. */
static int syn_pad_mode(const Track *tr) { return track_kit(tr) && g_ui.sa_scope; }
static int pp_index(int k) { return k == P_PAN ? SAP_PAN : sa_pp_index(k); }
static int syn_get(int t, int k) {
    const Track *tr = &g_song.tr[t];
    if (k >= WAVE_PARAM) return wave_setting(t, k - WAVE_PARAM, &tr->wed, tr->p);
    if (k >= SMP_PP) return smp_slice_get(tr, g_ui.sa_pad, k - SMP_PP);
    int q = pp_index(k);
    if (k == P_PAN && syn_pad_mode(tr)) return tr->sa_pp[g_ui.sa_pad][SAP_PAN] ? tr->sa_pp[g_ui.sa_pad][SAP_PAN] - 1 : 64;   /* a pad's PAN adds to the channel's */
    if (syn_pad_mode(tr) && q >= 0 && tr->sa_pp[g_ui.sa_pad][q]) return tr->sa_pp[g_ui.sa_pad][q] - 1;
    return tr->p[k];
}
static void syn_set(int t, int k, int v) {
    Track *tr = &g_song.tr[t];
    if (k >= WAVE_PARAM) {
        const int s = k - WAVE_PARAM, alias = wave_alias(t, s);
        if (!is_wave_track(t) || s >= WAVE_SLOTS) return;
        if (alias >= 0) set_param(t, alias, v < 0 ? wave_knob_default(t, alias) : v);
        else { song_lock(); tr->wed.slot[s] = (uint8_t)(clampi(v, -1, 127) + 1); song_unlock(); }
        g_ui.dirty = 1;
        return;
    }
    int q = k >= SMP_PP ? k - SMP_PP : pp_index(k);
    if (k >= SMP_PP || (syn_pad_mode(tr) && q >= 0)) {
        song_lock(); tr->sa_pp[g_ui.sa_pad][q] = (uint8_t)(clampi(v, 0, 127) + 1); song_unlock();
        g_ui.dirty = 1;
        return;
    }
    if (smp_track(tr) && k == SMP_CUT && tr->nslice) { song_lock(); tr->nslice = 0; song_unlock(); }
    set_param(t, k, v);
}
static void syn_pad_pan(int t, int d) {
    Track *tr = &g_song.tr[t];
    uint8_t *pp = &tr->sa_pp[g_ui.sa_pad][SAP_PAN];
    int v = *pp ? *pp - 1 : 64;
    undo_push(470 + g_ui.sa_pad);
    song_lock(); *pp = (uint8_t)(clampi(v + d, 0, 127) + 1); song_unlock();
}

/* SAMPLE4ALL's own panels. Returns 1 when the button is used up. */
static int sample_action(int t, int a, int held) {
    Track *tr = &g_song.tr[t];
    int panel = g_ui.syn_panel, kit = track_kit(tr), pad = kit ? g_ui.sa_pad : 0;
    if (panel == 0 && held && kit) {                      /* hold A + d-pad walks over the 4 x 4 pads */
        int r = pad / 4, c = pad % 4;
        if (a == ACT_UP) r = (r + 3) % 4;
        if (a == ACT_DOWN) r = (r + 1) % 4;
        if (a == ACT_LEFT) c = (c + 3) % 4;
        if (a == ACT_RIGHT) c = (c + 1) % 4;
        if (a < ACT_UP || a > ACT_RIGHT) return 0;
        g_ui.sa_pad = r * 4 + c; g_ui.sa_bank = g_ui.sa_pad / 8;
        audition_sound(t, 104);
        return 1;
    }
    if (held) return 0;
    if (a == ACT_BACK && panel == 6) { assign_sample(t, -1); return 1; }
    if (a != ACT_OK) return 0;
    if (panel == 4 && kit) {
        g_ui.sa_scope ^= 1;
        ui_toast(g_ui.sa_scope ? "Knobs edit %s only" : "Knobs edit the whole kit%s", g_ui.sa_scope ? sa_pad_names[pad] : "");
    } else if (panel == 4) do_action(ACT_PADS);
    else if (panel == 5 && kit) {
        undo_push(0); song_lock(); memset(tr->sa_pp[pad], 0, SA_PP); song_unlock();
        ui_toast("%s follows the kit again", sa_pad_names[pad]);
    } else if (panel == 5) assign_sample(t, -1);
    else if (panel == 6) { g_ui.overlay = OV_BROWSER; g_ui.browse_for = 2; g_ui.ov_sel = 0; g_ui.ov_scroll = 0; }
    else if (panel == 1) return 0;
    else audition_sound(t, 104);
    return 1;
}
/* ---- SAMPLER: the panels lie in rows (draw_sampler_surface). KEYBOARD, ONE SHOT: sample | keys | envelope, filter,
 * LFO | three buttons. SLICES: pads, sample | envelope, filter, LFO | the buttons. */
static int smp_panel_at(int slices, int r, int c) {
    static const int8_t K[4][3] = { { 1, 1, 1 }, { 0, 0, 0 }, { 2, 3, 4 }, { 5, 6, 7 } }, S[3][3] = { { 0, 1, 1 }, { 2, 3, 4 }, { 5, 6, 7 } };
    c = clampi(c, 0, 2); return slices ? S[clampi(r, 0, 2)][c] : K[clampi(r, 0, 3)][c];
}
static void smp_nav(int t, int a) {
    static int col; const int sl = smp_slices(&g_song.tr[t]), rows = sl ? 3 : 4; int r = 0, c = 0;
    for (int i = 0; i < rows * 3; i++) if (smp_panel_at(sl, i / 3, i % 3) == g_ui.syn_panel) { r = i / 3; c = i % 3; break; }
    if (r >= rows - 2) col = c; else if (sl) col = c;                     /* over the wide panels the column stays */
    if (a == ACT_UP && !r) { g_ui.syn_row = 1; g_ui.syn_col = 0; g_ui.syn_knob_bank = 0; return; }
    if (a == ACT_UP || a == ACT_DOWN) { r = clampi(r + (a == ACT_DOWN ? 1 : -1), 0, rows - 1); c = col; }
    else if (a == ACT_LEFT || a == ACT_RIGHT) c = clampi(c + (a == ACT_RIGHT ? 1 : -1), 0, sl && !r ? 1 : 2);
    const int next = smp_panel_at(sl, r, c); if (next != g_ui.syn_panel) { g_ui.syn_panel = next; g_ui.syn_knob_bank = 0; }
}
/* A loop that came with the recording has no numbers of its own (LOOP START 0, LOOP END 127). The first touch gives it those of
 * the note on the screen, so that the marks move on from where they are drawn. */
static void smp_loop_own(int t, int k) {
    Track *tr = &g_song.tr[t]; const SmpInst *in = smp_track(tr) ? smp_track_inst(tr) : NULL;
    if ((k != SMP_LOOPA && k != SMP_LOOPB && k != SMP_XFADE) || !in || !in->nz || tr->p[SMP_LOOPA] || tr->p[SMP_LOOPB] != 127 || smp_pick(tr->p[SMP_LOOP] / 127.f, SMP_LOOPS) == SMP_OFF) return;
    const int i = smp_zone(in, track_note(t), 100, 0), s = tr->p[SMP_START], e = tr->p[SMP_END] > s ? tr->p[SMP_END] : s + 1; const SmpZone *z = &in->z[i < 0 ? 0 : i]; if (z->loopb <= z->loopa) return;
    const int a = clampi((int)lround((z->loopa * 127. / z->frames - s) * 127 / (e - s)), 1, 126), b = clampi((int)lround((z->loopb * 127. / z->frames - s) * 127 / (e - s)), a + 1, 127);
    set_param(t, SMP_LOOPA, a); set_param(t, SMP_LOOPB, b);
}
static int smp_slice_count(const Track *tr) {
    const SmpCuts *k = smp_track_cuts(tr); return k && k->n > 0 ? k->n : 1;
}
static void smp_pick_slice(int t, int i) { const int n = smp_slice_count(&g_song.tr[t]); g_ui.sa_pad = (i % n + n) % n; g_ui.sa_bank = g_ui.sa_pad / 8; audition_sound(t, 104); }
/* the next choice of a setting that switches, one step of one that turns */
static void syn_turn(int t, int k, int d, int step) {
    if (k >= WAVE_PARAM) {
        const int choices = wave_steps(t, k - WAVE_PARAM), cur = syn_get(t, k);
        int v = cur + d * step;
        if (choices > 1) {
            int i = (cur * (choices - 1) + 63) / 127 + d;
            v = (i * 127 + (choices - 1) / 2) / (choices - 1);
        }
        syn_set(t, k, clampi(v, 0, 127));
        return;
    }
    const int n = smp_track(&g_song.tr[t]) ? smp_choices(k) : 0; smp_loop_own(t, k);
    if (n && k == SMP_CUT && g_song.tr[t].nslice) { syn_set(t, k, syn_get(t, k)); return; }      /* from its own cuts back to those of the setting */
    if (!n) { syn_set(t, k, clampi(syn_get(t, k) + d * step, 0, 127)); return; }
    const int i = clampi(smp_pick(syn_get(t, k) / 127.f, n) + d, 0, n - 1); syn_set(t, k, (i * 2 + 1) * 127 / (2 * n));
}
static void smp_reset(int t, int k) {                     /* as the sound came */
    Track *tr = &g_song.tr[t], was = *tr;
    if (k >= SMP_PP) { song_lock(); tr->sa_pp[g_ui.sa_pad][k - SMP_PP] = 0; song_unlock(); g_ui.dirty = 1; return; }
    smp_apply(&was, plg_track_id(tr)); set_param(t, k, k == P_PAN ? 64 : was.p[k]);
}
static int smp_action(int t, int a, int held) {
    Track *tr = &g_song.tr[t]; const int panel = g_ui.syn_panel, sl = smp_slices(tr), dir = a >= ACT_UP && a <= ACT_RIGHT;
    if (dir && !held) { smp_nav(t, a); return 1; }
    if (dir && panel == 0) {                              /* hold A + d-pad: another slice, another key */
        if (sl) smp_pick_slice(t, g_ui.sa_pad + (a == ACT_UP ? -4 : a == ACT_DOWN ? 4 : a == ACT_LEFT ? -1 : 1));
        else { const int was = g_ui.smp_key, n = track_note(t); g_ui.smp_key += a == ACT_UP ? 12 : a == ACT_DOWN ? -12 : a == ACT_LEFT ? -1 : 1; if (track_note(t) == n) g_ui.smp_key = was; audition_sound(t, 104); }
        return 1;
    }
    if (panel < 5) return 0;
    const int k = panel == 5 ? SMP_MODE : SMP_VOICES;
    if (panel == 7) { if (a == ACT_OK && !held) { g_ui.overlay = OV_BROWSER; g_ui.browse_for = 1; g_ui.ov_sel = 0; g_ui.ov_scroll = 0; return 1; } return dir || a == ACT_BACK; }
    if (a == ACT_BACK) { undo_push(0); smp_reset(t, k); return 1; }
    if (a != ACT_OK && !dir) return 0;
    const int n = smp_choices(k), i = smp_pick(tr->p[k] / 127.f, n), d = a == ACT_LEFT || a == ACT_DOWN ? n - 1 : 1;
    undo_push(0); set_param(t, k, ((i + d) % n * 2 + 1) * 127 / (2 * n)); ui_toast("%s: %s", synth_param_label(k), k == SMP_MODE ? smp_mode_name[(i + d) % n] : smp_poly_name[(i + d) % n]);
    return 1;
}
static int mix_default(int ch, int row); static int mix_row_of(int k);
static int wave_buttons(int t, int panel) {               /* WAVE4ALL's three cells */
    if (panel < 4 || panel >= WAVE_FIRST || !is_wave_track(t)) return 0;
    if (panel == 4) plugins_open(); else if (panel == 5) g_ui.tab = TAB_MATRIX;
    else { g_ui.overlay = OV_SETTINGS; g_ui.set_page = SET_SONG; g_ui.ov_sel = 13; g_ui.ov_scroll = 0; }
    return 1;
}
/* another channel can have fewer panels: the cursor never stays on one that is not drawn */
void synth_focus(void) { const int t = g_ui.track; if (t >= 0 && t < g_song.track_count && g_ui.syn_panel > (is_wave_track(t) ? WAVE_PANELS - 1 : smp_track(&g_song.tr[t]) ? 7 : 6)) { g_ui.syn_panel = 6; g_ui.syn_knob_bank = 0; } }
static void synth_action(int a) {
    int t = g_ui.track, held = ok_held();
    Track *tr = &g_song.tr[t];
    int e = tr->engine, nrows = synth_rows(e);
    if (g_ui.syn_row >= nrows) g_ui.syn_row = nrows - 1;
    int row = g_ui.syn_row;
    synth_focus();
    if (a == ACT_NUDGE_UP || a == ACT_NUDGE_DOWN) { g_ui.track = clampi(t + (a == ACT_NUDGE_DOWN ? 1 : -1), 0, g_song.track_count - 1); return; }
    if (a == ACT_ZOOM_OUT || a == ACT_ZOOM_IN) {
        int d = a == ACT_ZOOM_IN ? 1 : -1;
        if (track_kit(tr)) {
            g_ui.sa_pad = (g_ui.sa_pad + d + SA_PADS) % SA_PADS;
            g_ui.sa_bank = g_ui.sa_pad / 8;
            audition_sound(t, 104);
        } else if (smp_slices(tr) && row >= 2) smp_pick_slice(t, g_ui.sa_pad + d);
        else step_preset(t, d);
        return;
    }
    if (a == ACT_BACK && e == ENG_SA && row == 1) { assign_sample(t, -1); return; }
    if (e == ENG_SA && row >= 2 && sample_action(t, a, held)) return;
    if (smp_track(tr) && row >= 2 && smp_action(t, a, held)) return;
    if (a == ACT_ALT) {
        if (e == ENG_SAMPLER || e == ENG_SA) { g_ui.overlay = OV_BROWSER; g_ui.browse_for = e == ENG_SA ? 2 : 1; g_ui.ov_sel = 0; g_ui.ov_scroll = 0; }
        else plugins_open();
        return;
    }
    if (a == ACT_MENU) { audition_sound(t, 100); return; }
    int pp[6], first, steps = synth_surface(tr) && row >= 2 ? synth_panel(g_ui.syn_panel, 0, pp, &first) : 0;
    if (a == ACT_OK && !held && steps > 1) {
        g_ui.syn_knob_bank = (g_ui.syn_knob_bank + 1) % steps;
        g_ui.dirty = 1;
        return;
    }
    if (a == ACT_OK && !held) {
        if (row <= 1) { plugins_open(); return; }
        if (synth_surface(tr) && wave_buttons(t, g_ui.syn_panel)) return;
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
        audition_sound(t, 100);
        return;
    }
    if (row <= 1 && (a == ACT_LEFT || a == ACT_RIGHT)) {
        int d = a == ACT_RIGHT ? 1 : -1;
        if (row == 1) step_preset(t, d);
        else step_plugin(t, d);
        return;
    }
    /* instrument surface panel navigation (e <= ENG_PLUCK, rows >= 2) */
    int inst_surf = synth_surface(tr) && row >= 2;
    if (!held && inst_surf && (a == ACT_UP || a == ACT_DOWN || a == ACT_LEFT || a == ACT_RIGHT)) {
        if (a == ACT_UP && g_ui.syn_panel < 2) {
            /* leaving the instrument surface upward */
            g_ui.syn_row = 1;
            g_ui.syn_col = 0;
            g_ui.syn_knob_bank = 0;
            return;
        }
        panel_nav(a);
        return;
    }
    if (inst_surf && held) {                              /* no sticks: hold A, left / right = first knob, up / down = second */
        int k = pp[0], d = a == ACT_RIGHT || a == ACT_UP ? 1 : a == ACT_LEFT || a == ACT_DOWN ? -1 : 0;
        synth_panel(g_ui.syn_panel, g_ui.syn_knob_bank, pp, &first);
        k = pp[first + (a == ACT_UP || a == ACT_DOWN)];
        static double last; static int run;                /* single steps, faster while the button stays down */
        double now = now_seconds(); run = now - last < 0.12 ? run + 1 : 0; last = now;
        if (d && k >= 0) { undo_push(410 + k); syn_turn(t, k, d, run < 5 ? 1 : run < 12 ? 3 : 6); }
        return;
    }
    if (inst_surf && a == ACT_BACK) {                     /* B: these four back to the preset's values */
        synth_panel(g_ui.syn_panel, g_ui.syn_knob_bank, pp, &first);
        if (is_wave_track(t) && g_ui.syn_panel >= WAVE_FIRST) {
            undo_push(0);
            for (int j = 0; j < 4; ++j) if (pp[first + j] >= WAVE_PARAM) syn_set(t, pp[first + j], -1);
            return;
        }
        Track was = *tr; unsigned char kn[WAVE_KNOBS];
        if (e == ENG_SA) {                                /* a pad follows the kit again, the kit its preset */
            if (pp[0] < 0) return;
            preset_apply(&was, e, tr->preset); undo_push(0);
            for (int i = 0; i < 4; i++) {
                int k = pp[first + i];
                if (k < 0) continue;
                if (syn_pad_mode(tr)) { song_lock(); tr->sa_pp[g_ui.sa_pad][pp_index(k)] = 0; song_unlock(); }
                else set_param(t, k, k == P_PAN ? 64 : was.p[k]);
            }
            return;
        }
        if (smp_track(tr)) { if (pp[0] < 0) return; undo_push(0); for (int i = 0; i < 4; i++) if (pp[first + i] >= 0) smp_reset(t, pp[first + i]); ui_toast("%s", "Back to the sound's own settings"); return; }
        int wave = is_wave_track(t);
        if (wave ? !wave_attach(t, wave_sound(tr), tr->bank, kn) : !tr->voice) return;      /* an old LITE channel: its preset is gone */
        if (!wave) preset_apply(&was, e, tr->preset);
        undo_push(0);
        for (int i = 0; i < 4; i++) {
            int k = pp[first + i];
            if (k < 0 || (k == P_VOL && !wave)) continue;
            set_param(t, k, wave && param_mixer(k) ? mix_default(t, mix_row_of(k)) : wave ? kn[k - P_M1] : was.p[k]);
        }
        ui_toast("Back to the preset: %s %s %s %s", synth_param_label(pp[first]), synth_param_label(pp[first + 1]), synth_param_label(pp[first + 2]), synth_param_label(pp[first + 3]));
        return;
    }
    if (!held) {
        if (a == ACT_UP) g_ui.syn_row = clampi(row - 1, 0, nrows - 1);
        if (a == ACT_DOWN) g_ui.syn_row = clampi(row + 1, 0, nrows - 1);
        if (a == ACT_LEFT) g_ui.syn_col--;
        if (a == ACT_RIGHT) g_ui.syn_col++;
        /* entering the instrument surface from above */
        if (synth_surface(tr) && g_ui.syn_row >= 2 && row < 2) { g_ui.syn_panel = smp_track(tr) && !smp_slices(tr); g_ui.syn_knob_bank = 0; }
        g_ui.syn_col = clampi(g_ui.syn_col, 0, syn_cols(g_ui.syn_row) - 1);
        if (a == ACT_BACK && row >= 2 && row <= 4) {        /* B: back to the preset's value (a pad: follow the channel) */
            int k = row == 4 ? P_ATK + g_ui.syn_col : P_M1 + (row - 2) * 4 + g_ui.syn_col;
            undo_push(0);
            if (syn_pad_mode(tr)) { song_lock(); tr->sa_pp[g_ui.sa_pad][sa_pp_index(k)] = 0; song_unlock(); }
            else if (is_wave_track(t)) {                    /* the sound's own knob positions */
                unsigned char kn[WAVE_KNOBS];
                if (k <= P_M8 && wave_attach(t, wave_sound(tr), tr->bank, kn)) set_param(t, k, kn[k - P_M1]);
            }
            else { Track tmp = *tr; preset_apply(&tmp, e, e == ENG_MIDI ? midi_channel(tr) : tr->preset); set_param(t, k, tmp.p[k]); }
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