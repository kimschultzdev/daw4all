/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- mouse and touch ----------------------------------------------------------------------
 * The usual ways of a desktop DAW, on the same state and mostly the same functions as the pad:
 *   anything that turns   drag up / down (Shift: fine), wheel, double click = back to its default
 *   ARRANGE               click selects, drag moves (Ctrl: a copy), drag an edge trims, double click
 *                         opens a clip or makes one, right click deletes; ruler: click = playhead,
 *                         drag = loop
 *   ROLL                  click adds a note and drag sets its length, drag moves, drag its end
 *                         resizes, right click deletes; the strip below: draw the values
 * A drag is one undo step. In a split view a click also moves the focus to its page. */
enum { DR_NONE, DR_VALUE, DR_CLIP, DR_CLIP_R, DR_CLIP_L, DR_LOOP, DR_NOTE, DR_NOTE_LEN, DR_LANE, DR_STICK, DR_PAD, DR_KEY, DR_CUT, DR_PAN, DR_SMP };
static struct {
    int kind, id, x, y, moved, key;           /* what is dragged, from where */
    float acc;
    int tick0, track0, ci, ni, grab;          /* clips and notes */
    int n, ids[MAX_CLIPS], starts[MAX_CLIPS];
    uint8_t rows[MAX_CLIPS];
} D;
static int drag_key;                          /* a new undo group for every drag */
static int ptr_tick(int x) { return g_arr_geo.bar_w ? g_arr_geo.bar * BAR_TICKS + (int)((double)(x - g_arr_geo.x) * BAR_TICKS / g_arr_geo.bar_w) : 0; }
static int ptr_snap(int tick) { int s = arrange_snap_ticks(); return tick < 0 ? 0 : tick / s * s; }
static int ptr_round(int d) { int s = arrange_snap_ticks(); return (int)lround((double)d / s) * s; }
static int ptr_track(int y) { return clampi(g_arr_geo.first + (y - g_arr_geo.y) / (g_arr_geo.rh > 0 ? g_arr_geo.rh : 1), 0, g_song.track_count - 1); }
static int roll_ptr_step(int x) { return g_roll_geo.step + (g_roll_geo.cw ? (x - g_roll_geo.x) / g_roll_geo.cw : 0); }
static int roll_ptr_pitch(int y) {
    int r = g_roll_geo.rh ? (y - g_roll_geo.y) / g_roll_geo.rh : 0, k = g_roll_geo.top - clampi(r, 0, g_roll_geo.rows - 1);
    return g_roll_geo.kit ? g_roll_geo.pitch[clampi(k, 0, 127)] : clampi(k, 0, 127);
}

/* ---- things that turn: n steps, n > 0 = up ---- */
static int wave_dial(int id) {
    int slot = id - UI_CTL_SYNTH_KNOB_BASE - WAVE_PARAM;
    return (unsigned)slot < WAVE_SLOTS && is_wave_track(g_ui.track);
}
static int turn_is(int id) {
    if (wave_dial(id)) return 1;
    return (id >= UI_CTL_SYNTH_KNOB_BASE && id < UI_CTL_SYNTH_KNOB_BASE + SMP_PP + SA_PP) || (id >= UI_CTL_GEN_KNOB_BASE && id < UI_CTL_GEN_KNOB_BASE + 4) ||
           (id >= UI_CTL_GEN_SET_BASE && id < UI_CTL_GEN_SET_BASE + GEN_SETS) || (id >= UI_CTL_MIX_BASE && id < UI_CTL_MIX_BASE + (MAX_TRACKS + 4) * 16) ||
           (id >= UI_CTL_MATRIX_BASE && id < UI_CTL_MATRIX_BASE + 4 * 200) || (id >= UI_CTL_LIVE_BASE && id < UI_CTL_LIVE_BASE + LIVE_SLOTS) || (id >= UI_CTL_CUT_BASE && id < UI_CTL_CUT_BASE + NCUT);
}
static int turn_pixels(int id) {              /* how far the mouse goes for one step */
    int u = g_lay.u;
    if (wave_dial(id) && wave_steps(g_ui.track, id - UI_CTL_SYNTH_KNOB_BASE - WAVE_PARAM)) return u;
    if (id >= UI_CTL_GEN_KNOB_BASE && id < UI_CTL_GEN_KNOB_BASE + 4) return u / 3 + 1;
    if (id >= UI_CTL_GEN_SET_BASE && id < UI_CTL_GEN_SET_BASE + GEN_SETS) return u * 2 / 3;
    if (id >= UI_CTL_LIVE_BASE && id < UI_CTL_LIVE_BASE + LIVE_SLOTS) return u;
    if (id >= UI_CTL_MIX_BASE && id < UI_CTL_MATRIX_BASE && (id - UI_CTL_MIX_BASE) % 16 == MIX_FX_TYPE && (id - UI_CTL_MIX_BASE) / 16 < 3) return u;
    if (id >= UI_CTL_MATRIX_BASE && (id - UI_CTL_MATRIX_BASE) % 4 < 2) return u;
    return u / 9 + 1;                         /* 0..127: about 14 units for the whole way */
}
static void turn_focus(int id) {              /* the pad's cursor goes where the mouse is */
    if (wave_dial(id)) {
        int s = id - UI_CTL_SYNTH_KNOB_BASE - WAVE_PARAM;
        g_ui.syn_row = 2; g_ui.syn_panel = WAVE_FIRST + s / 6;
        g_ui.syn_knob_bank = clampi(s % 6 - 3, 0, 2);
        return;
    }
    if (id >= UI_CTL_SYNTH_KNOB_BASE && id < UI_CTL_SYNTH_KNOB_BASE + SMP_PP + SA_PP) {
        g_ui.syn_row = g_ui.syn_row < 2 ? 2 : g_ui.syn_row;
        if (is_wave_track(g_ui.track)) {
            for (int panel = 0; panel < 4; panel++) {
                int pp[6]; synth_panel(panel, 0, pp, NULL);
                for (int j = 0; j < 4; j++) if (pp[j] == id - UI_CTL_SYNTH_KNOB_BASE) {
                    g_ui.syn_panel = panel; g_ui.syn_knob_bank = 0; return;
                }
            }
        }
        return;
    }
    if (id >= UI_CTL_GEN_KNOB_BASE && id < UI_CTL_GEN_KNOB_BASE + 4) { g_ui.gen_in = 0; g_ui.gen_row = GR_KNOBS; g_ui.gen_col = id - UI_CTL_GEN_KNOB_BASE; return; }
    if (id >= UI_CTL_GEN_SET_BASE && id < UI_CTL_GEN_SET_BASE + GEN_SETS) { int m = gen_mode_of(g_ui.track); if (m >= 0) { if (!gen_inside()) gen_picture_enter(m); g_ui.gen_box = id - UI_CTL_GEN_SET_BASE; } return; }
    if (id >= UI_CTL_LIVE_BASE && id < UI_CTL_LIVE_BASE + LIVE_SLOTS) { g_ui.pads = 0; g_ui.perf_zone = 2; g_ui.perf_fx = id - UI_CTL_LIVE_BASE; return; }
    if (id >= UI_CTL_CUT_BASE && id < UI_CTL_CUT_BASE + NCUT) { g_ui.cut_field = id - UI_CTL_CUT_BASE; return; }
    if (id >= UI_CTL_MATRIX_BASE) { int k = id - UI_CTL_MATRIX_BASE; g_ui.mat_row = g_ui.mat_top + k / 4; if (k % 4 < 3) g_ui.mat_col = k % 4; return; }
    if (id >= UI_CTL_MIX_BASE) { int k = id - UI_CTL_MIX_BASE, row = k % 16; if (row != 15) g_ui.mix_row = row; mix_select(k / 16 - 4); if (row != 15) g_ui.mix_row = row; }
}
static void turn_by(int id, int n) {
    if (!n) return;
    const int one = n > 0 ? 1 : -1, t = g_ui.track; Track *tr = &g_song.tr[t];
    undo_push(drag_key);
    if (wave_dial(id)) { syn_turn(t, id - UI_CTL_SYNTH_KNOB_BASE, one, abs(n)); return; }
    if (id >= UI_CTL_SYNTH_KNOB_BASE && id < UI_CTL_SYNTH_KNOB_BASE + SMP_PP + SA_PP) { int k = id - UI_CTL_SYNTH_KNOB_BASE; smp_loop_own(t, k); syn_set(t, k, clampi(syn_get(t, k) + n, 0, 127)); }
    else if (id >= UI_CTL_GEN_KNOB_BASE && id < UI_CTL_GEN_KNOB_BASE + 4) { int m = gen_mode_of(t); for (int i = 0; m >= 0 && i < abs(n); i++) gen_turn(m, id - UI_CTL_GEN_KNOB_BASE, one); }
    else if (id >= UI_CTL_GEN_SET_BASE && id < UI_CTL_GEN_SET_BASE + GEN_SETS) { int m = gen_mode_of(t); for (int i = 0; m >= 0 && i < abs(n); i++) gen_set_turn(m, id - UI_CTL_GEN_SET_BASE, one); }
    else if (id >= UI_CTL_LIVE_BASE && id < UI_CTL_LIVE_BASE + LIVE_SLOTS) live_action(one > 0 ? ACT_RIGHT : ACT_LEFT, 1);
    else if (id >= UI_CTL_CUT_BASE && id < UI_CTL_CUT_BASE + NCUT) {
        Clip *c = &g_song.clip[g_ui.clip]; double len = c->sample >= 0 && g_samples[c->sample].data ? (double)g_samples[c->sample].frames / g_rate : 1;
        song_lock(); cut_nudge(c, &c->ed, id - UI_CTL_CUT_BASE, n, 0, len); song_unlock(); g_render_at = now_seconds() + 0.15;
    } else if (id >= UI_CTL_MATRIX_BASE) {
        int k = id - UI_CTL_MATRIX_BASE, r = g_ui.mat_top + k / 4;
        if (r < tr->nmod) { song_lock(); ModSlot *m = &tr->mod[r];
            if (k % 4 == 0) m->src = (uint8_t)((m->src + one + NMODSRC) % NMODSRC); else if (k % 4 == 1) do m->dst = (uint8_t)((m->dst + one + NPARAMS) % NPARAMS); while (!param_reaches(t, m->dst)); else m->amount = (int8_t)clampi(m->amount + n * 2, -127, 127);
            route_wrote(tr, r); song_unlock(); }
    } else if (id >= UI_CTL_MIX_BASE) mix_turn((id - UI_CTL_MIX_BASE) / 16 - 4, (id - UI_CTL_MIX_BASE) % 16, n);
    g_ui.dirty = 1;
}
static void turn_reset(int id) {
    int t = g_ui.track;
    if (wave_dial(id)) { undo_push(0); syn_set(t, id - UI_CTL_SYNTH_KNOB_BASE, -1); return; }
    if (id >= UI_CTL_SYNTH_KNOB_BASE && id < UI_CTL_SYNTH_KNOB_BASE + SMP_PP + SA_PP) {        /* as the sound has it */
        if (smp_track(&g_song.tr[t])) { undo_push(0); smp_reset(t, id - UI_CTL_SYNTH_KNOB_BASE); return; }
        Track was = g_song.tr[t]; int k = id - UI_CTL_SYNTH_KNOB_BASE, own = is_wave_track(t) ? wave_knob_default(t, k) : -1;
        if (param_mixer(k) && is_wave_track(t)) { mix_reset(t, mix_row_of(k)); return; }
        if (own >= 0) was.p[k] = (uint8_t)own; else preset_apply(&was, was.engine, was.preset);
        undo_push(0);
        if (syn_pad_mode(&g_song.tr[t]) && pp_index(k) >= 0) { song_lock(); g_song.tr[t].sa_pp[g_ui.sa_pad][pp_index(k)] = 0; song_unlock(); }
        else syn_set(t, k, k == P_PAN ? 64 : was.p[k]);
    } else if (id >= UI_CTL_MATRIX_BASE && id < UI_CTL_ARR_RULER) { if ((id - UI_CTL_MATRIX_BASE) % 4 < 2 && g_ui.mat_row < g_song.tr[t].nmod) matrix_pick_open((id - UI_CTL_MATRIX_BASE) % 4 + 1); }
    else if (id >= UI_CTL_MIX_BASE && id < UI_CTL_MATRIX_BASE) mix_reset((id - UI_CTL_MIX_BASE) / 16 - 4, (id - UI_CTL_MIX_BASE) % 16);
    else if (id >= UI_CTL_LIVE_BASE && id < UI_CTL_LIVE_BASE + LIVE_SLOTS) live_action(ACT_BACK, 0);
    else if (id >= UI_CTL_CUT_BASE && id < UI_CTL_CUT_BASE + NCUT) cut_action(ACT_BACK);
    g_ui.dirty = 1;
}

/* ---- SAMPLER: the marks on the waveform and the keys ---- */
static void smp_wave_drag(int x) {
    const SmpGeo *g = &g_smp_geo; const int t = g_ui.track, k = D.key; if (k < 0) return;
    x -= D.x; undo_push(drag_key); smp_loop_own(t, k);
    const int from = k == SMP_LOOPA || k == SMP_LOOPB ? g->a0 : k == SMP_PP + SA_LENGTH ? g->at[0] : g->x, wide = k == SMP_LOOPA || k == SMP_LOOPB ? g->a1 - g->a0 : k == SMP_PP + SA_LENGTH ? g->x + g->w - g->at[0] : g->w;
    syn_set(t, k, clampi((int)lround((double)(x - from) * 127 / (wide > 0 ? wide : 1)), 0, 127));
}
static void smp_wave_down(int x, int y) {                 /* the nearest mark, or a listen. START and END have their flags at the top, the loop its name below: there each goes first */
    const SmpGeo *g = &g_smp_geo; int best = -1, far = g_lay.u; g_ui.syn_row = 2; if (g_ui.syn_panel != 1) { g_ui.syn_panel = 1; g_ui.syn_knob_bank = 0; }
    for (int i = 0; i < g->n; i++) { const int d = abs(x - g->at[i]) + (g->n > 2 && (i > 1) != (y > g->y + g->h / 2) ? g_lay.u / 2 : 0); if (d < far || (d == far && x > g->at[i])) { far = d; best = i; } }
    if (best < 0) { audition_sound(g_ui.track, 104); return; }
    D.kind = DR_SMP; D.key = g->k[best]; D.x = x - g->at[best];           /* it does not jump to the finger */
}
static void smp_key_down(int x, int y) {
    const SmpGeo *g = &g_smp_geo; const int t = g_ui.track, flat = y >= g->ky && y < g->ky + g->kh * 3 / 5; int n = -1;
    for (int i = 21; i <= 108; i++) { const int black = 0x54A >> (i % 12) & 1; if (black ? flat && x >= g->key[i] && x < g->key[i] + (g->key[i + 1] - g->key[i]) * 2 : x >= g->key[i]) n = i; }
    if (n < 0) return;
    g_ui.syn_row = 2; if (g_ui.syn_panel) { g_ui.syn_panel = 0; g_ui.syn_knob_bank = 0; }
    g_ui.smp_key += n - track_note(t); audition_sound(t, 104);
}

/* ---- ARRANGE ---- */
static int clip_under(int x, int y) { int tick = ptr_tick(x); return x < g_arr_geo.x || y < g_arr_geo.y || y >= g_arr_geo.y + g_arr_geo.vis * g_arr_geo.rh ? -1 : clip_at(ptr_track(y), tick); }
static int drag_set_fits(int dt, int dr) {
    for (int k = 0; k < D.n; k++) {
        const Clip *c = &g_song.clip[D.ids[k]]; int s = D.starts[k] + dt, r = D.rows[k] + dr;
        if (s < 0 || r < 0 || r >= g_song.track_count) return 0;
        for (int i = 0; i < g_song.clip_top; i++) {
            const Clip *o = &g_song.clip[i]; int mine = 0;
            if (!o->used || o->track != r || o->start >= s + c->len || o->start + o->len <= s) continue;
            for (int q = 0; q < D.n; q++) mine |= D.ids[q] == i;
            if (!mine) return 0;
        }
    }
    return 1;
}
static void arr_down(int x, int y, int button, int clicks, int mods) {
    int ci = clip_under(x, y), tick = ptr_tick(x), t = ptr_track(y);
    g_ui.arr_env = g_ui.arr_loop = g_ui.arr_chan = 0; g_ui.arr_edge = ACT_NONE;
    g_ui.track = t;
    if (ci < 0) {
        group_clear(); g_ui.arr_sel_clip = -1; arr_seek(ptr_snap(tick)); arr_follow();
        if (button == 0 && clicks == 2) do_action(ACT_OK);                                    /* a new clip */
        return;
    }
    Clip *c = &g_song.clip[ci];
    if (button == 1) {                                                                         /* right: delete */
        undo_named(0, "Delete clip"); song_lock(); c->used = 0; song_unlock();
        g_ui.arr_group[ci] = 0; g_ui.arr_sel_clip = -1; arr_seek(ptr_snap(tick)); arr_follow(); ui_toast("Clip deleted  \xC2\xB7  Ctrl + Z brings it back"); return;
    }
    if (mods & 1) { g_ui.arr_group[ci] ^= 1; return; }                                         /* Shift: more than one */
    if (!g_ui.arr_group[ci]) group_clear();
    g_ui.arr_sel_clip = g_ui.clip = ci; arr_seek(c->start);
    if (clicks == 2) { g_ui.arr_sel_clip = -1; g_ui.clip = ci; page_open(TAB_ROLL); return; }
    int x0 = g_arr_geo.x + (int)((double)(c->start - g_arr_geo.bar * BAR_TICKS) * g_arr_geo.bar_w / BAR_TICKS), x1 = x0 + (int)((double)c->len * g_arr_geo.bar_w / BAR_TICKS), grip = g_lay.u / 3;
    if (grip > (x1 - x0) / 4) grip = (x1 - x0) / 4;
    D.kind = x >= x1 - grip ? DR_CLIP_R : x < x0 + grip ? DR_CLIP_L : DR_CLIP; D.ci = ci; D.tick0 = tick; D.track0 = t; D.grab = mods & 2; D.n = 0;
    for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && (i == ci || g_ui.arr_group[i])) { D.ids[D.n] = i; D.starts[D.n] = g_song.clip[i].start; D.rows[D.n++] = g_song.clip[i].track; }
}
static void clip_drag(int x, int y) {
    Clip *c = &g_song.clip[D.ci];
    if (D.kind == DR_CLIP) {
        int dt = ptr_round(ptr_tick(x) - D.tick0), dr = ptr_track(y) - D.track0;
        if (!drag_set_fits(dt, dr)) { if (drag_set_fits(dt, 0)) dr = 0; else if (drag_set_fits(0, dr)) dt = 0; else return; }
        if (!dt && !dr && !D.moved) return;
        if (!D.moved) { undo_named(0, D.grab ? "Copy clip" : "Move clip"); D.moved = 1;
            if (D.grab) for (int k = 0; k < D.n; k++) {                                        /* Ctrl: the original stays, a copy moves */
                int ni = clip_alloc(D.rows[k], D.starts[k], g_song.clip[D.ids[k]].len, CLIP_MIDI); if (ni < 0) { ui_toast("No more clips"); D.kind = DR_NONE; return; }
                song_lock(); g_song.clip[ni] = g_song.clip[D.ids[k]]; g_song.clip[ni].link = 0; song_unlock();
                g_ui.arr_group[ni] = g_ui.arr_group[D.ids[k]]; g_ui.arr_group[D.ids[k]] = 0; if (D.ids[k] == D.ci) D.ci = g_ui.arr_sel_clip = g_ui.clip = ni;
                D.ids[k] = ni; if (g_song.clip[ni].kind == CLIP_AUDIO) audio_clip_render(ni);
            } }
        song_lock();
        for (int k = 0; k < D.n; k++) { g_song.clip[D.ids[k]].start = D.starts[k] + dt; g_song.clip[D.ids[k]].track = (uint8_t)(D.rows[k] + dr); }
        song_unlock();
        g_ui.track = g_song.clip[D.ci].track; arr_seek(g_song.clip[D.ci].start);
        return;
    }
    if (clip_ice(D.ci)) { D.kind = DR_NONE; return; }
    int left = D.kind == DR_CLIP_L, want = ptr_round(ptr_tick(x) - (left ? c->start : c->start + c->len)), extent = clip_source_end(c);
    if (!want) return;
    int start = c->start + (left ? want : 0), len = c->len + (left ? -want : want), off = c->region_start + (left ? want : 0);
    if (c->kind == CLIP_MIDI && !left && off + len > extent) extent = off + len;                /* a MIDI clip can grow to the right */
    AudioEdit ed = c->ed;
    if (off < 0 || off + len > extent || off + len > UINT16_MAX || !clip_fits(c->track, start, len, D.ci) || (left && c->kind == CLIP_AUDIO && !audio_window(D.ci, want, -1, &ed))) return;
    if (!D.moved) { undo_named(0, left ? "Trim left" : "Trim right"); D.moved = 1; }
    song_lock(); c->source_len = extent; c->start = start; c->len = len; c->region_start = off; c->ed = ed; if (left) clip_dubs_move(c, want); song_unlock();
    if (c->kind == CLIP_AUDIO) audio_clip_render(D.ci);
}

/* ---- ROLL ---- */
static int note_under(const Clip *c, int x, int y, int *edge) {
    int pitch = roll_ptr_pitch(y); double tick = (g_roll_geo.step + (double)(x - g_roll_geo.x) / (g_roll_geo.cw ? g_roll_geo.cw : 1)) * STEP_TICKS;
    for (int i = c->nnotes - 1; i >= 0; i--) {
        const Note *n = &c->notes[i];
        if (n->pitch != pitch || tick < n->t || tick >= n->t + n->len) continue;
        double grip = g_lay.u / 3.0 / g_roll_geo.cw * STEP_TICKS; if (grip > n->len / 3.0) grip = n->len / 3.0;
        *edge = tick >= n->t + n->len - grip; return i;
    }
    return -1;
}
static Clip *roll_clip(void) { return g_ui.clip >= 0 && g_ui.clip < g_song.clip_top && g_song.clip[g_ui.clip].used && g_song.clip[g_ui.clip].kind == CLIP_MIDI ? &g_song.clip[g_ui.clip] : NULL; }
static void roll_down(int x, int y, int button) {
    Clip *c = roll_clip(); int edge = 0, ni;
    if (!c) return;
    ni = note_under(c, x, y, &edge); g_ui.lane = LANE_NOTES; g_ui.pitch = roll_ptr_pitch(y); g_ui.step = clampi(roll_ptr_step(x), 0, roll_extent_steps(c) - 1);
    if (button == 1) { if (ni >= 0) { undo_named(0, "Delete note"); song_lock(); c->notes[ni] = c->notes[--c->nnotes]; song_sort_notes(c); song_unlock(); } return; }
    if (ni < 0) {
        if (c->nnotes >= MAX_NOTES || g_ui.step * STEP_TICKS > UINT16_MAX) { ui_toast("Clip is full (%d notes)", MAX_NOTES); return; }
        undo_named(0, "Add note"); song_lock();
        c->notes[c->nnotes++] = (Note){ (uint16_t)(g_ui.step * STEP_TICKS), (uint16_t)(g_ui.note_len < STEP_TICKS ? STEP_TICKS : g_ui.note_len), (uint8_t)g_ui.pitch, (uint8_t)clampi(g_ui.note_vel, 1, 127) };
        song_sort_notes(c); song_unlock();
        for (int i = 0; i < c->nnotes; i++) if (c->notes[i].t == g_ui.step * STEP_TICKS && c->notes[i].pitch == g_ui.pitch) ni = i;
        D.moved = 1; edge = 1;
    }
    if (ni < 0) return;
    const Note *n = &c->notes[ni]; audition(c->track, n->pitch, n->vel); g_ui.note_len = n->len; g_ui.note_vel = n->vel;
    D.kind = edge ? DR_NOTE_LEN : DR_NOTE; D.tick0 = n->t; D.track0 = n->pitch; D.grab = (int)((g_roll_geo.step + (double)(x - g_roll_geo.x) / g_roll_geo.cw) * STEP_TICKS) - n->t;
}
static void note_drag(int x, int y) {
    Clip *c = roll_clip(); int ni = -1;
    if (!c) return;
    for (int i = 0; i < c->nnotes; i++) if (c->notes[i].t == D.tick0 && c->notes[i].pitch == D.track0) ni = i;
    if (ni < 0) return;
    int tick = (int)((g_roll_geo.step + (double)(x - g_roll_geo.x) / (g_roll_geo.cw ? g_roll_geo.cw : 1)) * STEP_TICKS), fine = SDL_GetModState() & KMOD_ALT, q = fine ? 1 : STEP_TICKS;
    Note n = c->notes[ni];
    if (D.kind == DR_NOTE_LEN) { int len = clampi((tick - n.t + q - 1) / q * q, q, UINT16_MAX - n.t); if (len == n.len) return; n.len = (uint16_t)len; }
    else {
        int end = roll_extent_steps(c) * STEP_TICKS - 1, t = clampi((int)lround((double)(tick - D.grab) / q) * q, 0, end < UINT16_MAX ? end : UINT16_MAX), p = roll_ptr_pitch(y);
        if (t == n.t && p == n.pitch) return;
        for (int i = 0; i < c->nnotes; i++) if (i != ni && c->notes[i].t == t && c->notes[i].pitch == p) return;
        if (p != n.pitch) audition(c->track, p, n.vel);
        n.t = (uint16_t)t; n.pitch = (uint8_t)p;
    }
    if (!D.moved) { undo_named(0, D.kind == DR_NOTE ? "Move note" : "Note length"); D.moved = 1; }
    song_lock(); c->notes[ni] = n; song_sort_notes(c); song_unlock();
    D.tick0 = n.t; D.track0 = n.pitch; g_ui.pitch = n.pitch; g_ui.step = clampi(n.t / STEP_TICKS, 0, roll_extent_steps(c) - 1); g_ui.note_len = n.len;
}
static void lane_draw(int x, int y, int erase) {         /* velocities, or the automation lane that is shown */
    Clip *c = roll_clip(); int st = roll_ptr_step(x), v = clampi(127 - (y - g_roll_geo.lane_y - 4) * 127 / (g_roll_geo.lane_h > 8 ? g_roll_geo.lane_h - 8 : 1), 0, 127);
    if (!c || st < 0 || st >= MAX_STEPS) return;
    if (!D.moved) { undo_named(0, "Draw values"); D.moved = 1; }
    song_lock();
    if (g_ui.lane >= LANE_A) c->lane[g_ui.lane - LANE_A][st] = erase ? LANE_EMPTY : (uint8_t)v;
    else for (int i = 0; i < c->nnotes; i++) if (c->notes[i].t / STEP_TICKS == st) c->notes[i].vel = (uint8_t)(v < 1 ? 1 : v);
    song_unlock(); g_ui.step = clampi(st, 0, roll_extent_steps(c) - 1);
}
static void cut_wave(int x) {                             /* the nearer of START and END */
    Clip *c = &g_song.clip[g_ui.clip]; const UiControl *w = ui_input_find(&g_ui_input, UI_CTL_CUT_WAVE);
    if (!w || w->rect.w < 2) return;
    float at = (float)(x - w->rect.x) / w->rect.w; at = at < 0 ? 0 : at > 1 ? 1 : at;
    if (!D.moved) { undo_named(0, "Audio trim"); D.moved = 1; D.grab = fabsf(at - c->ed.start) > fabsf(at - c->ed.end); }
    song_lock(); if (D.grab) c->ed.end = at < c->ed.start + .001f ? c->ed.start + .001f : at; else c->ed.start = at > c->ed.end - .001f ? c->ed.end - .001f : at; song_unlock();
    g_ui.cut_field = D.grab ? CUT_END : CUT_START; g_render_at = now_seconds() + 0.15;
}
static void stick_drag(int x, int y) {                    /* PERFORM: the mouse is the stick while it is down */
    const UiControl *c = ui_input_find(&g_ui_input, D.id); int side = D.id - UI_CTL_STICK_BASE;
    if (!c) return;
    float dx = (x - c->rect.x - c->rect.w / 2.f) / (c->rect.w / 3.f), dy = (y - c->rect.y - c->rect.h / 2.f) / (c->rect.h / 3.f);
    atomic_store(&g_play.stick[2 * side], clampi((int)(dx * 1000), -1000, 1000)); atomic_store(&g_play.stick[2 * side + 1], clampi((int)(dy * 1000), -1000, 1000));
}

/* the preset menu: a click listens, a second one on the same sound keeps it */
static void preset_click(int col, int i) {
    const int same = col == g_ui.pb_col && i == (col == 0 ? g_ui.pb_plug : col == 1 ? g_ui.pb_cat : g_ui.pb_pre);
    if (same) { if (col == 2) plugins_action(ACT_OK); return; }
    g_ui.pb_col = col;
    if (col == 0) { for (int k = 0; k < NPLG && g_ui.pb_plug != i; k++) plugins_action(ACT_DOWN); return; }
    if (col == 1) { int id = plg_id(g_ui.pb_plug, g_ui.pb_cat, g_ui.pb_pre); g_ui.pb_cat = i; g_ui.pb_pre = plg_row(g_ui.pb_plug, i, id); if (g_ui.pb_pre < 0) g_ui.pb_pre = 0; }
    else g_ui.pb_pre = i;
    plugins_load();
}

/* ---- what main.c calls. button: 0 left, 1 right, 2 middle. mods: 1 Shift, 2 Ctrl / Cmd, 4 Alt ---- */
void pointer_down(int x, int y, int button, int clicks, int mods) {
    const UiControl *hit = ui_input_at(&g_ui_input, x, y);
    memset(&D, 0, offsetof(__typeof__(D), n)); drag_key = 0x40000000 | (drag_key + 1); g_ui.dirty = 1;
    if (!hit) { if (button == 1 && (g_ui.overlay || g_ui.mat_pick)) do_action(ACT_BACK); return; }
    const int id = hit->id, page = (int)hit->flags - 1; D.id = id; D.x = x; D.y = y;
    if (g_ui.overlay || g_ui.mat_pick) {
        if (button == 1) { do_action(ACT_BACK); return; }
        if (g_ui.overlay == OV_INSERT && id != UI_CTL_PLAY) {
            int k = id - UI_CTL_OVERLAY_ROW_BASE;
            static const int buttons[] = { ACT_LEFT, ACT_RIGHT, ACT_OK, ACT_ALT, ACT_MENU, ACT_BACK, ACT_ZOOM_OUT, ACT_ZOOM_IN };
            if (k >= 0 && k <= INS_COUNT) { g_ui.ov_sel = k; insert_action(ACT_NONE); }
            else if (k >= 60 && k < 68) do_action(buttons[k-60]);
            return;
        }
        if (id >= UI_CTL_SETTINGS_TAB_BASE && id < UI_CTL_SETTINGS_TAB_BASE + SET_COUNT) { g_ui.set_page = id - UI_CTL_SETTINGS_TAB_BASE; g_ui.ov_sel = g_ui.ov_scroll = 0; return; }
        if (g_ui.mat_pick) {                                                                   /* source / destination picker */
            if (id >= UI_CTL_PICK_CAT_BASE && id < UI_CTL_PICK_CAT_BASE + 16) { g_ui.mat_pick_cat = id - UI_CTL_PICK_CAT_BASE; g_ui.mat_pick_sel = 0; }
            else if (id >= UI_CTL_OVERLAY_ROW_BASE && id < UI_CTL_OVERLAY_ROW_BASE + 400) { g_ui.mat_pick_sel = id - UI_CTL_OVERLAY_ROW_BASE; do_action(ACT_OK); }
            else do_action(ACT_BACK);
            return;
        }
        if (id >= UI_CTL_PRESET_BASE) { preset_click((id - UI_CTL_PRESET_BASE) / 1000, (id - UI_CTL_PRESET_BASE) % 1000); return; }
        if (id >= UI_CTL_OVERLAY_ROW_BASE && id < UI_CTL_OVERLAY_ROW_BASE + 400) { g_ui.ov_sel = id - UI_CTL_OVERLAY_ROW_BASE; do_action(ACT_OK); return; }
        if (!(id >= UI_CTL_TAB_BASE && id <= UI_CTL_PLAY)) return;
    }
    if (id >= UI_CTL_TAB_BASE && id < UI_CTL_TAB_BASE + NTABS) { g_ui.overlay = OV_NONE; g_ui.mat_pick = 0; page_open(id - UI_CTL_TAB_BASE); return; }
    if (page >= 0 && page < NTABS && page != g_ui.tab) { g_ui.tab = page; }
    if (id == UI_CTL_PLAY) { do_action(ACT_PLAY_STOP); return; }
    if (id == UI_CTL_DESKTOP_SETTINGS) { do_action(ACT_SETTINGS); return; }
    if (id == UI_CTL_DESKTOP_BROWSER) { g_ui.overlay = OV_BROWSER; g_ui.browse_for = 0; g_ui.ov_sel = g_ui.ov_scroll = 0; return; }
    if (id == UI_CTL_ARR_CANVAS) { if (button == 2) D.kind = DR_PAN; else arr_down(x, y, button, clicks, mods); return; }
    if (id == UI_CTL_ARR_RULER) { double tk = ptr_snap(ptr_tick(x)); arr_seek((int)tk); if (button == 0) { cmd_send((Cmd){ CMD_LOCATE, 0, 0, 0, tk }); D.kind = DR_LOOP; D.tick0 = (int)tk; } else do_action(ACT_LOOP); return; }
    if (id >= UI_CTL_ARR_HEAD_BASE && id < UI_CTL_ARR_HEAD_BASE + MAX_TRACKS * 4) {
        int k = id - UI_CTL_ARR_HEAD_BASE; g_ui.track = k / 4;
        if (k % 4) channel_action(k % 4 == 1 ? ACT_ARM : k % 4 == 2 ? ACT_MUTE : ACT_SOLO); else if (clicks == 2) channel_action(ACT_INSTRUMENT); else arr_follow();
        return;
    }
    if (id == UI_CTL_ROLL_CANVAS) { roll_down(x, y, button); return; }
    if (id == UI_CTL_ROLL_KEYS) { g_ui.pitch = roll_ptr_pitch(y); if (g_ui.clip >= 0) audition(g_song.clip[g_ui.clip].track, g_ui.pitch, 100); return; }
    if (id == UI_CTL_ROLL_LANE) { if (g_ui.lane == LANE_NOTES) g_ui.lane = LANE_VEL; D.kind = DR_LANE; D.grab = button == 1; lane_draw(x, y, D.grab); return; }
    if (id == UI_CTL_CUT_WAVE) { D.kind = DR_CUT; cut_wave(x); return; }
    if (id == UI_CTL_SYN_PLUGIN || id == UI_CTL_SYN_PRESET) { g_ui.syn_row = id - UI_CTL_SYN_PLUGIN; if (button == 0) do_action(ACT_OK); return; }
    if (id >= UI_CTL_SYNTH_PANEL_BASE && id < UI_CTL_SYNTH_PANEL_BASE + WAVE_PANELS) {
        int i = id - UI_CTL_SYNTH_PANEL_BASE; if (g_ui.syn_panel != i) g_ui.syn_knob_bank = 0; g_ui.syn_row = 2; g_ui.syn_panel = i;
        if (g_song.tr[g_ui.track].engine == ENG_SA && i >= 4) sample_action(g_ui.track, button == 1 ? ACT_BACK : ACT_OK, 0);
        else if (smp_track(&g_song.tr[g_ui.track])) { if (i >= 5) smp_action(g_ui.track, button == 1 ? ACT_BACK : ACT_OK, 0); }
        else if (button == 0) wave_buttons(g_ui.track, i);
        return;
    }
    if (id >= UI_CTL_SA_PAD_BASE && id < UI_CTL_SA_PAD_BASE + SA_PADS) { g_ui.syn_row = 2; g_ui.syn_panel = 0; g_ui.sa_pad = id - UI_CTL_SA_PAD_BASE + (smp_slices(&g_song.tr[g_ui.track]) ? g_ui.sa_pad / SA_PADS * SA_PADS : 0); g_ui.sa_bank = g_ui.sa_pad / 8; audition_sound(g_ui.track, 110); return; }
    if (id == UI_CTL_SMP_WAVE) { smp_wave_down(x, y); return; }
    if (id == UI_CTL_SMP_KEYS) { smp_key_down(x, y); return; }
    if (id == UI_CTL_GEN_PREV || id == UI_CTL_GEN_NEXT) { g_ui.gen_in = 0; g_ui.gen_row = GR_ENGINE; gen_do(id == UI_CTL_GEN_NEXT ? ACT_RIGHT : ACT_LEFT); return; }
    if (id == UI_CTL_GEN_PICTURE) { int m = gen_mode_of(g_ui.track); if (m >= 0 && !gen_inside()) gen_picture_enter(m); return; }
    if (id >= UI_CTL_GEN_TRICK_BASE && id < UI_CTL_GEN_TRICK_BASE + 8) { g_ui.gen_in = 0; g_ui.gen_row = GR_TRICKS; g_ui.gen_col = id - UI_CTL_GEN_TRICK_BASE; gen_do(ACT_OK); return; }
    if (id >= UI_CTL_CLIP_BASE) { int k = id - UI_CTL_CLIP_BASE; g_ui.perf_zone = 0; g_ui.track = k / NSCENES; g_ui.perf_col = k % NSCENES; if (button == 0) { int sl[NSCENES], n = perform_slots(g_ui.track, sl); if (g_ui.perf_col < n) launch(g_ui.track, sl[g_ui.perf_col]); } else launch(g_ui.track, button == 1 ? LAUNCH_STOP : LAUNCH_FOLLOW); return; }
    if (id >= UI_CTL_PERF_SIDE_BASE && id < UI_CTL_PERF_SIDE_BASE + 4) { g_ui.perf_zone = 1; g_ui.perf_side = id - UI_CTL_PERF_SIDE_BASE; side_action(ACT_OK, 0); return; }
    if (id >= UI_CTL_PERF_PAD_BASE && id < UI_CTL_PERF_PAD_BASE + 8) {
        int k = id - UI_CTL_PERF_PAD_BASE, t = g_ui.track; D.key = track_kit(&g_song.tr[t]) ? sa_notes[k + 8 * g_ui.sa_bank] : perform_note(k); D.track0 = t; D.kind = DR_PAD;
        note_track(t, 1, D.key, 110); return;
    }
    if (id == UI_CTL_LIVE_BASE + LIVE_SLOTS || id == UI_CTL_LIVE_BASE + LIVE_SLOTS + 1) {
        if (!button) do_action(id == UI_CTL_LIVE_BASE + LIVE_SLOTS ? ACT_LIVE_ARM : ACT_LIVE_CLEAR);
        return;
    }
    if (id >= UI_CTL_STICK_BASE && id < UI_CTL_STICK_BASE + 2) { D.kind = DR_STICK; stick_drag(x, y); return; }
    if (!turn_is(id)) return;
    turn_focus(id);
    if (id >= UI_CTL_MIX_BASE && id < UI_CTL_MATRIX_BASE) {                                     /* strips: buttons, and the "+" */
        int ch = (id - UI_CTL_MIX_BASE) / 16 - 4, row = (id - UI_CTL_MIX_BASE) % 16;
        if (!button && clicks >= 2 && ch >= 0 && (row == 3 || row == 4 || row == 11)) { mix_action(ACT_OK); return; }
        if (ch == MIX_ADD || (ch >= 0 && row >= 7 && row <= 10) || (row == MIX_FX_TYPE && ch < 0)) { mix_action(button == 1 ? ACT_BACK : ACT_OK); return; }
        if (row == 15) return;
    }
    if (id >= UI_CTL_MATRIX_BASE && id < UI_CTL_ARR_RULER) { if (button == 1) { matrix_action(ACT_BACK); return; } if ((id - UI_CTL_MATRIX_BASE) % 4 == 3) { matrix_action(ACT_OK); return; } }
    if (id >= UI_CTL_CUT_BASE && id < UI_CTL_CUT_BASE + NCUT && (g_ui.cut_field == CUT_MODE || g_ui.cut_field >= CUT_REVERSE)) { cut_action(ACT_OK); return; }
    if (button == 1 && id >= UI_CTL_LIVE_BASE && id < UI_CTL_LIVE_BASE + LIVE_SLOTS) { live_action(ACT_ALT, 0); return; }
    if (clicks == 2 || button == 1) { turn_reset(id); return; }
    D.kind = DR_VALUE;
}
void pointer_move(int x, int y, int mods) {
    switch (D.kind) {
    case DR_NONE: return;
    case DR_VALUE: {
        float px = (float)turn_pixels(D.id) * (mods & 1 ? 5 : 1); D.acc += (D.y - y) / px; D.y = y;
        int n = (int)D.acc; D.acc -= n; turn_by(D.id, n); break; }
    case DR_CLIP: case DR_CLIP_L: case DR_CLIP_R: clip_drag(x, y); break;
    case DR_LOOP: {
        int a = ptr_snap(ptr_tick(x)), b = D.tick0; if (abs(x - D.x) < g_lay.u / 2 && !D.moved) break;
        if (a < b) { int q = a; a = b; b = q; }
        if (a - b < STEP_TICKS) break;
        if (!D.moved) { undo_named(0, "Loop"); D.moved = 1; }
        song_lock(); g_song.loop_start = b; g_song.loop_len = a - b; g_song.loop_on = 1; song_unlock(); break; }
    case DR_NOTE: case DR_NOTE_LEN: note_drag(x, y); break;
    case DR_LANE: lane_draw(x, y, D.grab); break;
    case DR_CUT: cut_wave(x); break;
    case DR_SMP: smp_wave_drag(x); break;
    case DR_STICK: stick_drag(x, y); break;
    case DR_PAN: { int d = (D.x - x) / (g_arr_geo.bar_w > 0 ? g_arr_geo.bar_w : 1); if (d) { arr_seek(clampi(g_arr_geo.bar + d + (d > 0 ? g_lay.body.w / g_arr_geo.bar_w - 8 : 0), 0, 998) * BAR_TICKS); D.x = x; } break; }
    }
    g_ui.dirty = 1;
}
void pointer_up(void) {
    if (D.kind == DR_PAD) note_track(D.track0, 0, D.key, 0);
    if (D.kind == DR_STICK) { int s = D.id - UI_CTL_STICK_BASE; atomic_store(&g_play.stick[2 * s], 0); atomic_store(&g_play.stick[2 * s + 1], 0); }
    if ((D.kind == DR_CLIP || D.kind == DR_CLIP_L || D.kind == DR_CLIP_R) && !D.moved && D.n > 1) group_clear();
    D.kind = DR_NONE; g_ui.dirty = 1;
}
void pointer_wheel(int x, int y, int dx, int dy, int mods) {
    const UiControl *hit = ui_input_at(&g_ui_input, x, y); int id = hit ? hit->id : -1, page = hit ? (int)hit->flags - 1 : g_ui.tab;
    if (mods & 1) { dx = dy; dy = 0; }
    g_ui.dirty = 1;
    if (g_ui.overlay || g_ui.mat_pick) { if (dy) do_action(dy > 0 ? ACT_UP : ACT_DOWN); return; }
    if (page >= 0 && page < NTABS && page != g_ui.tab) g_ui.tab = page;
    if (id >= 0 && turn_is(id) && !(id >= UI_CTL_MIX_BASE && id < UI_CTL_MATRIX_BASE && (id - UI_CTL_MIX_BASE) % 16 >= 7 && (id - UI_CTL_MIX_BASE) % 16 != 11 && (id - UI_CTL_MIX_BASE) % 16 != 12)) {
        static double last; double now = now_seconds(); if (now - last > .6) drag_key = 0x40000000 | (drag_key + 1); last = now;
        if (dy) { turn_focus(id); turn_by(id, dy * (turn_pixels(id) < g_lay.u / 3 ? 3 : 1)); } return;
    }
    if (mods & 2) { do_action(dy > 0 ? ACT_ZOOM_IN : ACT_ZOOM_OUT); return; }
    if (g_ui.tab == TAB_ARRANGE) { if (dy) { g_ui.track = clampi(g_ui.track - dy, 0, g_song.track_count - 1); arr_follow(); } if (dx) arr_seek((clampi(dx < 0 ? g_arr_geo.bar + g_lay.body.w / (g_arr_geo.bar_w > 0 ? g_arr_geo.bar_w : 1) - 7 - dx : g_arr_geo.bar - dx, 0, 998)) * BAR_TICKS); }
    else if (g_ui.tab == TAB_ROLL) { Clip *c = roll_clip(); if (c && dy) { g_ui.pitch = g_roll_geo.kit ? roll_move(c, dy > 0 ? 1 : -1) : clampi((dy > 0 ? g_roll_geo.top : g_roll_geo.top - g_roll_geo.rows + 1) + dy * 2, 0, 127); } if (c && dx) g_ui.step = clampi((dx < 0 ? g_roll_geo.step + g_roll_geo.cols - 1 : g_roll_geo.step) - dx * 4, 0, roll_extent_steps(c) - 1); }
    else if (g_ui.tab == TAB_MIX) mix_action(dy + dx < 0 ? ACT_RIGHT : ACT_LEFT);
    else do_action(dy > 0 ? ACT_UP : dy < 0 ? ACT_DOWN : dx > 0 ? ACT_LEFT : ACT_RIGHT);
}
