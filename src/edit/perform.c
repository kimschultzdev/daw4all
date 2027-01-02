/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- PERFORM -------------------------------------------------------------------------- */
/* slots of a track = its clips in time order (up to NSCENES) */
int perform_slots(int t, int out[NSCENES]) {
    int n = 0;
    for (int i = 0; i < g_song.clip_top && n < NSCENES; i++) if (g_song.clip[i].used && g_song.clip[i].track == t) out[n++] = i;
    for (int i = 1; i < n; i++) { int x = out[i], j = i - 1; while (j >= 0 && g_song.clip[out[j]].start > g_song.clip[x].start) { out[j + 1] = out[j]; j--; } out[j + 1] = x; }
    return n;
}
/* columns the d-pad walks over: as many as the fullest channel has clips, at least eight */
int perform_cols(void) {
    int most = 8, sl[NSCENES];
    for (int t = 0; t < g_song.track_count; t++) { int n = perform_slots(t, sl); if (n > most) most = n; }
    return most;
}
/* L3 / R3 (or Y on an effect): the stick stays where it is after you let go; again, centred, frees it */
static void live_hold(int side) {
    int v[2], far = 0;
    for (int k = 0; k < 2; k++) { v[k] = atomic_load(&g_play.stick[2 * side + k]); if (abs(v[k]) > 120) far = 1; }
    if (!far && !g_ui.hold[side]) { ui_toast("Push the %s stick, then press %s: it stays there", side ? "right" : "left", side ? "R3" : "L3"); return; }
    g_ui.hold[side] = far;
    for (int k = 0; k < 2; k++) g_ui.hold_v[2 * side + k] = far ? v[k] : 0;
    ui_toast(far ? "%s stick held" : "%s stick free", side ? "Right" : "Left");
    g_ui.dirty = 1;
}
static void live_sticks(void) {
    if (g_ui.tab != TAB_PERFORM && (g_ui.hold[0] || g_ui.hold[1])) g_ui.hold[0] = g_ui.hold[1] = 0;      /* leaving the page lets go */
    for (int k = 0; k < 4; k++) {                          /* a held stick follows the hand again while it is pushed */
        int v = atomic_load(&g_play.stick[k]), o = atomic_load(&g_play.stick[k ^ 1]);
        if (g_ui.hold[k / 2] && abs(v) < 120 && abs(o) < 120) v = g_ui.hold_v[k];
        atomic_store(&g_play.live[k], v);
    }
}
/* Replace only [start,end), retaining any old automation on either side.
 * UI is the sole writer. Lock only for the bounded array move, never for undo. */
static int live_punch(LiveSpan v, int first) {
    LiveLane *l = &g_song.live_lane;
    int i = 0, j, n = 0;
    LiveSpan put[3];
    while (i < l->n && l->span[i].end <= v.start) i++;
    j = i;
    while (j < l->n && l->span[j].start < v.end) j++;
    if (i < j && l->span[i].start < v.start) { put[n] = l->span[i]; put[n++].end = v.start; }
    put[n++] = v;
    if (i < j && l->span[j - 1].end > v.end) { put[n] = l->span[j - 1]; put[n++].start = v.end; }
    if (l->n - (j - i) + n > LIVE_SPANS) return 0;
    if (first) undo_named(0, "Record live FX");
    song_lock();
    if (i + n != j) memmove(l->span + i + n, l->span + j, (l->n - j) * sizeof v);
    memcpy(l->span + i, put, n * sizeof v);
    l->n += n - (j - i);
    song_unlock();
    return 1;
}
static void live_record_action(int a) {
    g_ui.live_writing = 0;
    if (a == ACT_LIVE_ARM) {
        g_ui.live_arm ^= 1;
        ui_toast(g_ui.live_arm ? "Live FX armed: play and move sticks" : "Live FX recording off");
    } else {
        g_ui.live_arm = 0;
        if (!g_song.live_lane.n) { ui_toast("No live FX recorded"); return; }
        undo_named(0, "Clear live FX");
        song_lock(); g_song.live_lane.n = 0; song_unlock();
        ui_toast("Live FX automation cleared");
    }
}
static void live_record_tick(void) {
    static LiveSpan last;
    if (!playing() || countin_left() > 0) { g_ui.live_writing = 0; return; }
    int tick = (int)play_tick(), layer = atomic_load(&g_play.fx_layer), active = 0;
    LiveSpan v = { .start = tick, .end = tick + 1 };
    if (layer) for (int k = 0; k < 4; k++) {
        int d = atomic_load(&g_play.live[k]) * (k & 1 ? -1 : 1);
        int slot = 4 * (k / 2) + (k & 1 ? (d > 0 ? 2 : 3) : (d > 0));
        int type = g_song.live_fx[slot], set = g_song.live_set[slot];
        if (layer == 1 && k < 2) {
            if (d <= 0) continue;
            type = LIVE_THROW_A + k; set = 0;
        } else if (type <= LIVE_CHANNEL || abs(d) < 50) continue;
        /* Round ties down: exactly halfway must NOT fire REPEAT or TAPE STOP. */
        v.axis[k] = (LiveAxis){ type, set, clampi((abs(d) * 127 + 499) / 1000, 1, 127) };
        active = 1;
    }
    /* Don't draw a line across a seek or loop wrap. Each update leaves a
     * closed span, so saving or stopping mid-gesture never leaves FX stuck. */
    if (g_ui.live_writing && (tick < last.end - 1 || tick - last.end > STEP_TICKS)) g_ui.live_writing = 0;
    if (g_ui.live_writing && !memcmp(v.axis, last.axis, sizeof v.axis)) v.start = last.start;
    else if (g_ui.live_writing && tick > last.end) {
        last.end = tick;
        if (!live_punch(last, 0)) goto full;
    }
    if (active && !live_punch(v, !g_ui.live_writing)) goto full;
    g_ui.live_writing = active;
    last = v;
    return;
full:
    g_ui.live_arm = g_ui.live_writing = 0;
    ui_toast("Live FX lane full: recording off");
}
void live_set_fx(int slot, int type) {
    const int left = slot < 4;
    type = (type + NLIVE) % NLIVE;
    if (type == LIVE_CHANNEL && !left) type = LIVE_HPF;     /* the right stick has no channel settings */
    undo_push(560 + slot); song_lock();
    g_song.live_fx[slot] = (uint8_t)type; g_song.live_set[slot] = (uint8_t)live_default_setting(type);
    song_unlock();
    ui_toast("%s  \xC2\xB7  %s", LIVE_NAME[type], LIVE_ABOUT[type]);
}
static void live_turn(int slot, int d) {
    int type = g_song.live_fx[slot];
    if (type == LIVE_OFF) return;
    undo_push(570 + slot); song_lock();
    if (type == LIVE_CHANNEL) {                             /* which of the channel's settings: both directions share it */
        uint8_t *sp = &g_song.tr[g_ui.track].stick_p[slot / 2];
        do *sp = (uint8_t)((*sp + (d > 0 ? 1 : NPARAMS - 1)) % NPARAMS); while (!param_reaches(g_ui.track, *sp) || (!*synth_param_label(*sp) && !param_mixer(*sp)));
    } else g_song.live_set[slot] = (uint8_t)clampi(g_song.live_set[slot] + d * live_setting_step(type), 0, 127);
    song_unlock();
}
static void launch(int t, int clip) { cmd_send((Cmd){ CMD_LAUNCH, t, clip, LAUNCH_TICKS[g_song.launch_q], 0 }); }
static void pads_bank(int d, int round) {                 /* eight pads each: two of a kit, up to eight of a cut sound */
    const Track *tr = &g_song.tr[g_ui.track]; const int n = pad_banks(tr, smp_slices(tr) ? smp_slice_count(tr) : 0);
    g_ui.sa_bank = round ? (g_ui.sa_bank + d + n) % n : clampi(g_ui.sa_bank + d, 0, n - 1);
}
/* the cells beside the clips: LOOP, RECORD, LAUNCH, PADS */
static void side_action(int a, int held) {
    const int d = a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : 0, v = a == ACT_UP ? 1 : a == ACT_DOWN ? -1 : 0, cell = g_ui.perf_side;
    if (!held && a != ACT_OK) return;
    if (cell == 0) {
        if (!held) { do_action(ACT_LOOP); return; }
        undo_push(580); song_lock();
        if (g_song.loop_len <= 0) g_song.loop_len = 4 * BAR_TICKS;
        g_song.loop_start = clampi(g_song.loop_start + d * g_song.loop_len, 0, 4096 * BAR_TICKS);
        if (v > 0 && g_song.loop_len < 64 * BAR_TICKS) g_song.loop_len *= 2;
        if (v < 0 && g_song.loop_len > BAR_TICKS) g_song.loop_len /= 2;
        song_unlock();
    } else if (cell == 1) { if (!held) do_action(ACT_RECORD); }
    else if (cell == 2) {
        int q = held ? clampi(g_song.launch_q + (d ? d : v), 0, NLAUNCHQ - 1) : (g_song.launch_q + 1) % NLAUNCHQ;
        undo_push(581); song_lock(); g_song.launch_q = (uint8_t)q; song_unlock();
    } else if (!held) { g_ui.pads = !g_ui.pads; if (g_ui.pads) g_ui.perf_zone = 0; ui_toast(g_ui.pads ? "Pads on: L2 turns them off" : "Pads off"); }
    else if (track_pads(&g_song.tr[g_ui.track])) pads_bank(1, 1);
    else g_ui.pad_oct = clampi(g_ui.pad_oct + (d ? d : v), 1, 7);
}
/* the effects: eight directions around two sticks. Columns 0-2 are the left stick, 3-5 the right. */
static void live_action(int a, int held) {
    int s = g_ui.perf_fx, side = s / 4, dir = s % 4, col = side * 3 + (dir == 0 ? 0 : dir == 1 ? 2 : 1);
    if (held) {
        if (a == ACT_LEFT || a == ACT_RIGHT) { int d = a == ACT_RIGHT ? 1 : -1, ty = g_song.live_fx[s] + d; if (s >= 4 && (ty + NLIVE) % NLIVE == LIVE_CHANNEL) ty += d; live_set_fx(s, ty); }
        if (a == ACT_UP || a == ACT_DOWN) live_turn(s, a == ACT_UP ? 1 : -1);
        return;
    }
    switch (a) {
    case ACT_LEFT: case ACT_RIGHT:
        col += a == ACT_RIGHT ? 1 : -1;
        if (col < 0 || col > 5) return;
        g_ui.perf_fx = col / 3 * 4 + (col % 3 == 0 ? 0 : col % 3 == 2 ? 1 : dir == 3 ? 3 : 2);
        break;
    case ACT_UP: if (dir == 3) g_ui.perf_fx = side * 4 + 2; else g_ui.perf_zone = 0; break;
    case ACT_DOWN: if (dir != 3) g_ui.perf_fx = side * 4 + 3; break;
    case ACT_OK: { int ty = g_song.live_fx[s] + 1; if (s >= 4 && ty == LIVE_CHANNEL) ty++; live_set_fx(s, ty); break; }
    case ACT_BACK: { uint8_t t[LIVE_SLOTS], v[LIVE_SLOTS]; live_defaults(t, v); live_set_fx(s, t[s]); break; }
    case ACT_ALT: live_set_fx(s, LIVE_OFF); break;
    case ACT_MENU: live_hold(side); break;
    }
}
static void perform_action(int a) {
    int t = g_ui.track, sl[NSCENES], n = perform_slots(t, sl), cols = perform_cols(), held = ok_held();
    if (g_ui.pads) g_ui.perf_zone = 0;
    if (a != ACT_ZOOM_OUT && a != ACT_ZOOM_IN && a != ACT_NUDGE_UP && a != ACT_NUDGE_DOWN) {
        if (g_ui.perf_zone == 2) { live_action(a, held); return; }
        if (g_ui.perf_zone == 1) {
            if (held || a == ACT_OK) { side_action(a, held); return; }
            if (a == ACT_LEFT) g_ui.perf_zone = 0;
            else if (a == ACT_UP) g_ui.perf_side = clampi(g_ui.perf_side - 1, 0, 3);
            else if (a == ACT_DOWN) { if (g_ui.perf_side == 3) { g_ui.perf_zone = 2; g_ui.perf_fx = 6; } else g_ui.perf_side++; }
            if (a == ACT_LEFT || a == ACT_UP || a == ACT_DOWN || a == ACT_RIGHT) return;
        }
    }
    switch (a) {
    case ACT_UP: g_ui.track = clampi(t - 1, 0, g_song.track_count - 1); break;
    case ACT_DOWN: if (t >= g_song.track_count - 1) { g_ui.perf_zone = 2; g_ui.perf_fx = g_ui.perf_fx / 4 * 4 + 2; } else g_ui.track = t + 1; break;
    case ACT_LEFT: g_ui.perf_col = clampi(g_ui.perf_col - 1, 0, cols - 1); break;
    case ACT_RIGHT: if (g_ui.perf_col >= cols - 1) g_ui.perf_zone = 1; else g_ui.perf_col++; break;
    case ACT_OK: if (g_ui.perf_col < n) launch(t, sl[g_ui.perf_col]); break;
    case ACT_BACK: launch(t, LAUNCH_STOP); break;
    case ACT_MENU: launch(t, LAUNCH_FOLLOW); ui_toast("%s follows the arrangement", g_song.tr[t].name); break;
    case ACT_ALT:                                         /* scene: this column on every track */
        for (int k = 0; k < g_song.track_count; k++) {
            int s2[NSCENES], m = perform_slots(k, s2);
            launch(k, g_ui.perf_col < m ? s2[g_ui.perf_col] : LAUNCH_STOP);
        }
        ui_toast("Scene %d", g_ui.perf_col + 1);
        break;
    case ACT_ZOOM_OUT:
        g_ui.pads = !g_ui.pads;
        if (g_ui.pads) g_ui.perf_zone = 0;
        ui_toast(g_ui.pads ? "Pads on" : "Pads off"); break;
    case ACT_ZOOM_IN:
        if (track_pads(&g_song.tr[t])) { pads_bank(1, 1); g_ui.pads = 1; g_ui.perf_zone = 0; }
        else g_ui.pad_oct = g_ui.pad_oct >= 7 ? 1 : g_ui.pad_oct + 1;
        break;
    case ACT_NUDGE_UP: case ACT_NUDGE_DOWN:
        if (track_pads(&g_song.tr[t])) pads_bank(a == ACT_NUDGE_UP ? 1 : -1, 0);
        else g_ui.pad_oct = clampi(g_ui.pad_oct + (a == ACT_NUDGE_UP ? 1 : -1), 1, 7);
        break;
    }
}

/* the eight pads: d-pad + face buttons, up the song's scale (drums: the kit) */
static const int PAD_BTN[8] = { B_LEFT, B_DOWN, B_RIGHT, B_UP, B_Y, B_B, B_A, B_X };
static int g_pad_note[B_COUNT], g_pad_track[B_COUNT];
int perform_note(int k) { return clampi(scale_note(k, g_ui.pad_oct), 1, 127); }
static void note_track(int t, int on, int note, int vel);
int perform_pad(int b, int down) {
    /* Ownership follows the attack, even across a tab, bank or track change. */
    if (!down) {
        if (!g_pad_note[b]) return 0;
        note_track(g_pad_track[b], 0, g_pad_note[b], 0);
        g_pad_note[b] = 0;
        return 1;
    }
    if (g_ui.tab != TAB_PERFORM || !g_ui.pads || g_ui.overlay || pad_layer() != LAYER_PLAIN) return 0;
    for (int k = 0; k < 8; k++) {
        if (PAD_BTN[k] != b) continue;
        int t = g_ui.track;
        if (track_pads(&g_song.tr[t])) {
            g_ui.sa_pad = k + g_ui.sa_bank * 8;
            g_pad_note[b] = pad_note(&g_song.tr[t], g_ui.sa_pad);
        } else g_pad_note[b] = perform_note(k);
        g_pad_track[b] = t;
        note_track(t, 1, g_pad_note[b], 105);
        return 1;
    }
    return 0;
}
