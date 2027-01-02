/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- do_action: the entry point from the pad, the keyboard and MIDI ------------------- */
static void transport_action(int a) {
    switch (a) {
    case ACT_PLAY_STOP:
        if (playing()) cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 });
        else cmd_send((Cmd){ CMD_PLAY, g_ui.rec && g_countin ? g_countin * BAR_TICKS : 0, 0, 0, 0 });
        break;
    case ACT_METRONOME: {
        int on = !atomic_load(&g_play.metronome);
        cmd_send((Cmd){ CMD_METRONOME, on, 0, 0, 0 }); atomic_store(&g_play.metronome, on);
        ui_toast("Metronome %s", on ? "on" : "off"); break;
    }
    case ACT_TEMPO_UP: case ACT_TEMPO_DOWN:
        song_lock(); g_song.bpm = (float)clampi((int)lroundf(g_song.bpm) + (a == ACT_TEMPO_UP ? 1 : -1), 20, 300); song_unlock();
        cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm }); atomic_store(&g_play.bpm_x100, (int)(g_song.bpm * 100));
        break;
    case ACT_REWIND: case ACT_FORWARD: {
        double b = floor(play_tick() / BAR_TICKS + 1e-6) + (a == ACT_FORWARD ? 1 : -1), to;
        if (b < 0) b = 0;
        to = b * BAR_TICKS;
        if (marker_jump(a == ACT_FORWARD ? 1 : -1, &to)) {
            for (int m = 0; m < g_song.mark_n; m++) if (g_song.mark_t[m] == (int32_t)to) ui_toast("%s  (bar %d)", MARK_NAME[g_song.mark_name[m]], (int)(to / BAR_TICKS) + 1);
        } else if (g_song.mark_n && a == ACT_REWIND) to = 0;
        cmd_send((Cmd){ CMD_LOCATE, 0, 0, 0, to }); atomic_store(&g_play.tick_x1000, (int64_t)(to * 1000));
        break;
    }
    case ACT_TO_START: cmd_send((Cmd){ CMD_LOCATE, 0, 0, 0, 0 }); atomic_store(&g_play.tick_x1000, 0); break;
    case ACT_LOOP: song_lock(); g_song.loop_on = !g_song.loop_on; song_unlock(); ui_toast("Loop %s: bars %d-%d", g_song.loop_on ? "on" : "off", g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len) / BAR_TICKS); break;
    case ACT_RECORD: rec_toggle(); break;
    case ACT_SAVE: {
        char p[1200]; slot_path(p, sizeof p, g_ui.slot);
        ui_toast(song_save(p) == 0 ? "Saved to slot %d" : "Could not save slot %d", g_ui.slot + 1);
        break;
    }
    case ACT_SETTINGS: g_ui.overlay = g_ui.overlay == OV_SETTINGS ? OV_NONE : OV_SETTINGS; g_ui.set_page = SET_SONG; g_ui.ov_sel = 0; g_ui.ov_scroll = 0; break;
    case ACT_UNDO: case ACT_REDO: {
        char desc[96];
        int forward = a == ACT_REDO;
        undo_describe(forward, 0, desc, sizeof desc);
        if (forward ? redo() : undo()) ui_toast("%s: %s", forward ? "Redo" : "Undo", desc);
        else ui_toast(forward ? "Nothing to redo" : "Nothing to undo");
        track_clamp_ui();
        if (g_ui.clip >= 0 && !g_song.clip[g_ui.clip].used) g_ui.clip = -1;
        break;
    }
    case ACT_TRACK_PREV: case ACT_TRACK_NEXT:
        g_ui.track = clampi(g_ui.track + (a == ACT_TRACK_NEXT ? 1 : -1), 0, g_song.track_count - 1);
        mix_select(g_ui.track);
        arr_follow();
        if (g_ui.tab == TAB_ROLL) {
            g_ui.step = g_ui.roll_scroll = 0;
            if (track_pads(&g_song.tr[g_ui.track])) g_ui.pitch = track_pad_note(&g_song.tr[g_ui.track]);
        }
        break;
    case ACT_TAP_TEMPO: tap_tempo(); break;
    case ACT_RESET_ZOOM:
        if (g_ui.tab == TAB_ROLL) {
            g_ui.roll_zoom = g_ui.roll_pitch_zoom = 2;
            g_ui.roll_scroll = 0;
            g_ui.dirty = 1;
            ui_toast("ROLL zoom reset");
            break;
        }
        g_ui.zoom = 2; g_ui.track_zoom = -1; g_ui.track_scroll = 0; g_ui.scroll_bar = 0; g_ui.dirty = 1;
        ui_toast("Zoom reset: horizontal 2, vertical fit");
        break;
    }
}

static void channel_action(int a) {
    int t = g_ui.track;
    Track *tr = &g_song.tr[t];
    switch (a) {
    case ACT_ARM: arm_toggle(t); break;
    case ACT_MUTE: case ACT_SOLO: {
        uint8_t *v = a == ACT_MUTE ? &tr->mute : &tr->solo;
        undo_push(0);
        song_lock(); *v ^= 1; song_unlock();
        ui_toast("%s  /  %s %s", tr->name, a == ACT_MUTE ? "Mute" : "Solo", *v ? "on" : "off");
        break;
    }
    case ACT_AUDITION: audition_sound(t, 105); break;
    case ACT_PRESET_PREV: case ACT_PRESET_NEXT: step_preset(t, a == ACT_PRESET_NEXT ? 1 : -1); break;
    case ACT_INSTRUMENT: g_ui.tab = TAB_SYNTH; g_ui.syn_row = g_ui.syn_col = 0; break;
    case ACT_HOLD_LEFT: case ACT_HOLD_RIGHT: live_hold(a == ACT_HOLD_RIGHT); break;
    case ACT_PADS: g_ui.tab = TAB_PERFORM; g_ui.pads = 1; g_ui.perf_zone = 0; g_ui.sa_bank = g_ui.sa_pad / 8; break;
    }
}

/* a page, opened where the work is */
static void page_open(int tab) {
    g_ui.tab = tab;
    if (g_ui.tab == TAB_MIX) {
        mix_select(g_ui.track);
    }
    if (g_ui.tab == TAB_ARRANGE || (g_ui.tab == TAB_ROLL &&
        (g_ui.clip < 0 || g_song.clip[g_ui.clip].track != g_ui.track))) arr_follow();
    if (g_ui.tab == TAB_MIX) ui_toast("MIX: the sticks turn the selected strip  \xC2\xB7  FX A / FX B hold any effect");
    if (g_ui.tab == TAB_ROLL && g_ui.clip >= 0 && g_song.clip[g_ui.clip].used) {   /* open where the notes are */
        Clip *c = &g_song.clip[g_ui.clip];
        g_ui.track = c->track;
        if (c->kind == CLIP_MIDI && c->nnotes) {
            int first = 0;
            for (int i = 0; i < c->nnotes; i++) if (clip_in_window(c, c->notes[i].t)) { first = i; break; }
            g_ui.pitch = c->notes[first].pitch; g_ui.pitch_top = g_ui.pitch + 8;
        }
        if (track_pads(&g_song.tr[c->track])) {
            if (!c->nnotes) g_ui.pitch = track_pad_note(&g_song.tr[c->track]);
            g_ui.pitch_top = g_ui.pitch + 14;
        }
        if (!clip_in_window(c, g_ui.step * STEP_TICKS)) g_ui.step = c->region_start / STEP_TICKS;
    }
}
/* another channel, or fewer slices: the selected pad stays one that is there */
static void pads_clamp(void) {
    const int t = g_ui.track; if (t < 0 || t >= g_song.track_count) return;
    const Track *tr = &g_song.tr[t]; const int sl = smp_slices(tr), n = sl ? smp_slice_count(tr) : SA_PADS, banks = pad_banks(tr, n);
    if (g_ui.sa_pad >= (sl && n > SA_PADS ? n : SA_PADS)) { g_ui.sa_pad %= SA_PADS; g_ui.sa_bank = g_ui.sa_pad / 8; }
    if (g_ui.sa_bank >= banks) g_ui.sa_bank = g_ui.sa_pad / 8 < banks ? g_ui.sa_pad / 8 : 0;
}
static void action_of(int a);
void do_action(int a) { action_of(a); pads_clamp(); }
static void action_of(int a) {
    g_ui.dirty = 1; g_act_at = now_seconds();
    if (a == ACT_LIVE_ARM || a == ACT_LIVE_CLEAR) { if (!g_ui.overlay) live_record_action(a); return; }
    if (a == ACT_PANIC) { cmd_send((Cmd){ CMD_PANIC }); ui_toast("All voices off"); return; }
    if (g_ui.mat_pick) { matrix_pick_action(a); return; }
    if ((a >= ACT_ARM && a <= ACT_PADS) || a == ACT_HOLD_LEFT || a == ACT_HOLD_RIGHT) { if (!g_ui.overlay) channel_action(a); return; }
    if (g_ui.overlay && (a == ACT_UNDO || a == ACT_REDO || a == ACT_SETTINGS)) {
        if (a == ACT_SETTINGS && g_ui.overlay == OV_SETTINGS) {
            if (g_ui.set_page == SET_PAD) mapping_save(g_data);
            if (g_ui.set_page == SET_MIDI) { g_midi_learn = 0; midi_save(g_data); }
            g_ui.overlay = OV_NONE;
        }
        return;
    }
    if (a == ACT_TRACK_PREV && g_ui.tab == TAB_ARRANGE && !g_ui.overlay && ok_held()) { clip_split_playhead(0); return; }   /* hold A + L3 */
    if (a == ACT_TRACK_NEXT && g_ui.tab == TAB_ARRANGE && !g_ui.overlay && ok_held()) { marker_at_playhead(); return; }    /* hold A + R3 */
    if (a == ACT_TRACK_PREV && g_ui.tab == TAB_ROLL && !g_ui.overlay && ok_held()) { roll_tool(a); return; }                /* hold A + L3: legato */
    if (a == ACT_UNDO || a == ACT_REDO || a == ACT_PLAY_STOP || a == ACT_METRONOME || a == ACT_TEMPO_UP || a == ACT_TEMPO_DOWN
        || a == ACT_REWIND || a == ACT_FORWARD || a == ACT_TO_START || a == ACT_LOOP || a == ACT_RECORD || a == ACT_SAVE
        || a == ACT_SETTINGS || a == ACT_TAP_TEMPO || a == ACT_RESET_ZOOM
        || ((a == ACT_TRACK_PREV || a == ACT_TRACK_NEXT) && !g_ui.overlay)) { transport_action(a); return; }
    if (g_ui.overlay == OV_BROWSER) { browser_action(a); return; }
    if (g_ui.overlay == OV_SETTINGS) { settings_action(a); return; }
    if (g_ui.overlay == OV_INSERT) {
        if (a != ACT_TAB_PREV && a != ACT_TAB_NEXT) { insert_action(a); return; }
        insert_action(ACT_BACK);  /* stop band audition before leaving MIX */
    }
    if (g_ui.overlay == OV_PLUGINS) { plugins_action(a); return; }
    if (a == ACT_TAB_PREV || a == ACT_TAB_NEXT) { page_open((g_ui.tab + (a == ACT_TAB_NEXT ? 1 : NTABS - 1)) % NTABS); return; }
    if (a == ACT_ZOOM_OUT || a == ACT_ZOOM_IN) {
        if (g_ui.tab == TAB_MATRIX) { matrix_action(a); return; }
        if (g_ui.tab == TAB_GEN) { gen_action(a); return; }
        if (g_ui.tab == TAB_SYNTH) { synth_action(a); return; }
        if (g_ui.tab == TAB_ARRANGE) { arrange_zoom(a, ok_held()); return; }
        if (g_ui.tab == TAB_MIX) { mix_action(a); return; }
        if (g_ui.tab == TAB_PERFORM) { perform_action(a); return; }
        if (g_ui.tab == TAB_ROLL && ok_held()) { roll_tool(a); return; }   /* hold A + L2 / R2: velocity */
        int *z = g_ui.tab == TAB_ROLL ? &g_ui.roll_zoom : &g_ui.zoom;
        *z = clampi(*z + (a == ACT_ZOOM_IN ? 1 : -1), 0, 5);
        return;
    }
    switch (g_ui.tab) {
    case TAB_ARRANGE: arrange_action(a); break;
    case TAB_ROLL:
        if (g_ui.clip < 0 || !g_song.clip[g_ui.clip].used) {
            if (a == ACT_OK) { g_ui.tab = TAB_ARRANGE; g_ui.arr_chan = g_ui.arr_loop = 0; arrange_action(ACT_OK); g_ui.tab = TAB_ROLL;
                g_ui.step = 0;
                if (track_pads(&g_song.tr[g_ui.track])) { g_ui.pitch = track_pad_note(&g_song.tr[g_ui.track]); g_ui.pitch_top = g_ui.pitch + 14; } }
            else ui_toast("No clip: press A to make one at the ARRANGE cursor");
            break;
        }
        if (g_song.clip[g_ui.clip].kind == CLIP_AUDIO) cut_action(a); else roll_action(a);
        break;
    case TAB_SYNTH: synth_action(a); break;
    case TAB_GEN: gen_action(a); break;
    case TAB_MATRIX: matrix_action(a); break;
    case TAB_MIX: mix_action(a); break;
    case TAB_PERFORM: perform_action(a); break;
    }
}
