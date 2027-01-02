/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- GEN ------------------------------------------------------------------------------
 * The channel follows one of seq4all's engines. ENGINE is on top; under it KNOBS (four engine
 * parameters), PICTURE (the engine itself) and TRICKS (eight switches) stand side by side.
 * A enters the picture and B leaves it: the STEP SEQUENCER edits its steps there, the others the
 * settings that have no knob. Y prints what the channel played into a clip. */
enum { GR_ENGINE, GR_KNOBS, GR_TRICKS, GR_PICTURE, NGROWS };
#define GEN_NKNOBS 4
static int g_gen_last = GM_HARMONY;   /* the engine A brings back */
static int gen_mode_of(int t) { return t >= 0 && t < g_song.track_count && g_song.tr[t].gen ? g_song.tr[t].gen - 1 : -1; }
static void gen_set(int t, int gen, int part) {
    undo_push(0);
    song_lock();
    g_song.tr[t].gen = (uint8_t)gen;
    g_song.tr[t].gen_part = (uint8_t)part;
    song_unlock();
}
static int gen_next_choice(int current, int dir) {
    int nm = gen_modes(), candidate = current;
    for (int i = 0; i <= nm; i++) {
        candidate = (candidate + dir + nm + 1) % (nm + 1);
        if (!candidate || gen_mode_selectable(candidate - 1)) return candidate;
    }
    return current;
}
static void gen_print_now(int t) {
    int bars = g_song.loop_on && g_song.loop_len > 0 ? g_song.loop_len / BAR_TICKS : 4;
    int ci = gen_print(t, 4);
    if (ci == -2) ui_toast("Nothing to print yet: let the GEN channel play a few bars");
    else if (ci < 0) ui_toast("No room for a new clip");
    else {
        g_ui.clip = ci; g_ui.bar = g_song.clip[ci].start / BAR_TICKS;
        ui_toast("PRINT: %d bar%s into a clip at bar %d -- ROLL edits it", bars, bars == 1 ? "" : "s", g_song.clip[ci].start / BAR_TICKS + 1);
    }
}
/* inside the picture: only while this channel plays the engine it was entered on */
int gen_inside(void) { int m = gen_mode_of(g_ui.track); return m >= 0 && g_ui.tab == TAB_GEN && g_ui.gen_in == m + 1; }
/* the engine's step cursor follows ours, and lets go when we are somewhere else */
static int gen_euclid;   /* E_PRESET page 1 is for track edits only, never a held step */
static void gen_steps_bank(int euclid) {
    if (euclid == gen_euclid) return;
    gen_turn(GM_STEPS, 6, euclid ? 1 : -1);
    gen_euclid = euclid;
}
static void gen_sync(void) {
    int in = gen_inside();
    if (in || g_ui.tab != TAB_GEN || g_ui.gen_row != GR_KNOBS || gen_mode_of(g_ui.track) != GM_STEPS)
        gen_steps_bank(0);
    if (!in) g_ui.gen_in = 0;
    in = in && g_ui.gen_in == GM_STEPS + 1;
    gen_seq_focus(in ? g_ui.gen_trk : -1, in ? g_ui.gen_step : -1);
}
static void gen_hear_step(void) {      /* stopped: hear the step that changed; playing: the sequencer does it */
    int t = g_ui.track, part = 0, only = g_song.tr[t].gen_part;
    if (playing()) return;
    int n = gen_seq_note(g_ui.gen_trk, g_ui.gen_step, &part);
    if (n >= 0 && (!only || only - 1 == part)) audition(t, clampi(n + 12 * g_song.tr[t].gen_octave, 0, 127), 100);
}
static void gen_steps_action(int a) {
    static GenView v;
    int d = a == ACT_RIGHT || a == ACT_UP || a == ACT_ZOOM_IN ? 1 : -1;
    if (ok_held() && (a == ACT_UP || a == ACT_DOWN)) { gen_turn(GM_STEPS, 0, d); gen_hear_step(); return; }
    if (ok_held() && (a == ACT_LEFT || a == ACT_RIGHT)) { gen_turn(GM_STEPS, 1, d); return; }
    gen_view(GM_STEPS, &v);
    switch (a) {
    case ACT_UP: g_ui.gen_trk--; break;
    case ACT_DOWN: g_ui.gen_trk++; break;
    case ACT_LEFT: case ACT_RIGHT: g_ui.gen_step += d; break;
    case ACT_ZOOM_OUT: case ACT_ZOOM_IN: {
        int len = v.e.seq.tr[g_ui.gen_trk].len, to = g_ui.gen_step + d * 16;
        if (to >= 0 && to / 16 * 16 < len) g_ui.gen_step = to;
        else if (d > 0 && len <= 16) ui_toast("This track has %d steps: LENGTH (B, then stick L sideways) adds more", len);
        break;
    }
    case ACT_OK: gen_seq_toggle(g_ui.gen_trk, g_ui.gen_step); gen_hear_step(); break;
    case ACT_ALT:
        gen_seq_mute(g_ui.gen_trk);
        ui_toast("%s %s", v.name[g_ui.gen_trk], v.e.seq.tr[g_ui.gen_trk].mute ? "plays" : "muted");
        break;
    }
    g_ui.gen_trk = clampi(g_ui.gen_trk, 0, S4AV_TRACKS - 1);
    int len = v.e.seq.tr[g_ui.gen_trk].len;
    g_ui.gen_step = clampi(g_ui.gen_step, 0, clampi(len, 1, S4AV_STEPS) - 1);
}
static void gen_picture_action(int m, int a) {
    static GenView v;
    if (a == ACT_BACK) { g_ui.gen_in = 0; return; }
    if (m == GM_STEPS) { gen_steps_action(a); return; }
    gen_view(m, &v);
    if (a == ACT_LEFT) g_ui.gen_box--;
    if (a == ACT_RIGHT) g_ui.gen_box++;
    g_ui.gen_box = clampi(g_ui.gen_box, 0, v.nset > 0 ? v.nset - 1 : 0);
    if (a == ACT_UP || a == ACT_DOWN) gen_set_turn(m, g_ui.gen_box, a == ACT_UP ? 1 : -1);
}
static void gen_picture_enter(int m) {
    g_ui.gen_row = GR_PICTURE; g_ui.gen_col = 0;
    g_ui.gen_in = m + 1;
    g_ui.gen_box = 0;
    if (m == GM_STEPS) gen_steps_action(ACT_NONE);   /* the cursor inside the track, whatever its length is now */
}
static void gen_do(int a) {
    int t = g_ui.track;
    if (t < 0 || t >= g_song.track_count) return;
    Track *tr = &g_song.tr[t];
    int m = gen_mode_of(t);
    int row = m < 0 ? GR_ENGINE : clampi(g_ui.gen_row, 0, NGROWS - 1);
    if (m < 0) { g_ui.gen_row = GR_ENGINE; g_ui.gen_col = 0; }
    int ncol = row == GR_KNOBS ? GEN_NKNOBS : row == GR_TRICKS ? 8 : 1;
    int col = clampi(g_ui.gen_col, 0, ncol - 1);
    int held = ok_held();
    if (a == ACT_MENU) { gen_print_now(t); return; }                  /* Y: PRINT */
    if (a == ACT_NUDGE_UP || a == ACT_NUDGE_DOWN) {
        undo_push(0);
        song_lock();
        tr->gen_octave = (int8_t)clampi(tr->gen_octave + (a == ACT_NUDGE_UP ? 1 : -1), -4, 4);
        int octave = tr->gen_octave;
        song_unlock();
        ui_toast("GEN octave %s: %+d", a == ACT_NUDGE_UP ? "up" : "down", octave);
        return;
    }
    if (gen_inside()) { gen_picture_action(m, a); return; }
    if (m == GM_STEPS && row == GR_KNOBS && a == ACT_ALT && pad_layer() == LAYER_PLAIN) {
        gen_steps_bank(!gen_euclid);
        return;
    }
    if (held && row == GR_KNOBS && (a == ACT_LEFT || a == ACT_RIGHT || a == ACT_UP || a == ACT_DOWN)) {
        gen_turn(m, col, a == ACT_RIGHT || a == ACT_UP ? 1 : -1);    /* hold A + d-pad turns the knob */
        return;
    }
    switch (a) {
    case ACT_UP:                                                     /* KNOBS and TRICKS are columns */
        if (col > 0) g_ui.gen_col = col - 1;
        else { g_ui.gen_row = GR_ENGINE; g_ui.gen_col = 0; }
        break;
    case ACT_DOWN:
        if (m < 0) break;
        if (row == GR_ENGINE) { g_ui.gen_row = GR_PICTURE; g_ui.gen_col = 0; }
        else g_ui.gen_col = clampi(col + 1, 0, ncol - 1);
        break;
    case ACT_LEFT: case ACT_RIGHT: {
        int d = a == ACT_RIGHT ? 1 : -1;
        if (row == GR_ENGINE) {
            int g = gen_next_choice(tr->gen, d);
            gen_set(t, g, tr->gen_part);
            if (g) {
                if (gen_mode_selectable(g - 1)) g_gen_last = g - 1;
                ui_toast("%s plays %s%s", tr->name, gen_mode_name(g - 1), playing() ? "" : "  --  START to hear it");
            } else ui_toast("%s: GEN off", tr->name);
        } else {
            static const int ORDER[3] = { GR_KNOBS, GR_PICTURE, GR_TRICKS };
            int at = clampi((row == GR_KNOBS ? 0 : row == GR_PICTURE ? 1 : 2) + d, 0, 2);
            if (ORDER[at] != row) { g_ui.gen_row = ORDER[at]; g_ui.gen_col = 0; }
        }
        break;
    }
    case ACT_OK:
        if (row == GR_ENGINE) {
            gen_set(t, tr->gen ? 0 : g_gen_last + 1, tr->gen_part);
            ui_toast(tr->gen ? "%s plays %s" : "%s: GEN off", tr->name, tr->gen ? gen_mode_name(tr->gen - 1) : "");
        } else if (row == GR_TRICKS) {
            int r = gen_trick(m, col);
            ui_toast("%s %s", gen_trick_name(m, col), r == 2 ? "ONE SHOT" : r ? "ON" : "OFF");
        } else if (row == GR_PICTURE) gen_picture_enter(m);
        else ui_toast("The sticks turn all four knobs (as tagged)  \xC2\xB7  hold A + left/right or L2/R2: this one");
        break;
    case ACT_BACK:
        if (row == GR_ENGINE && tr->gen) { gen_set(t, 0, tr->gen_part); ui_toast("%s: GEN off", tr->name); }
        break;
    case ACT_ZOOM_OUT: case ACT_ZOOM_IN:
        if (m >= 0) {
            if (row != GR_KNOBS) { g_ui.gen_row = GR_KNOBS; g_ui.gen_col = col = 0; }
            gen_turn(m, col, a == ACT_ZOOM_IN ? 1 : -1);
        }
        break;
    }
}
static void gen_action(int a) { gen_sync(); gen_do(a); gen_sync(); }
/* the sticks turn the four GEN knobs at once (L sideways, L up/down, R sideways, R up/down) */
static void gen_sticks(double t) {
    static double last, acc[4];
    double dt = last > 0 ? t - last : 0;
    last = t;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    gen_sync();
    int m = gen_mode_of(g_ui.track);
    if (g_ui.tab != TAB_GEN || g_ui.overlay || m < 0) { memset(acc, 0, sizeof acc); if (g_ui.tab == TAB_GEN) g_ui.quad_on = 0; return; }
    g_ui.quad_on = 1;
    atomic_store(&g_play.stick_edit, 1);
    float ax[4] = { atomic_load(&g_play.stick[0]) / 1000.f, -atomic_load(&g_play.stick[1]) / 1000.f,
                    atomic_load(&g_play.stick[2]) / 1000.f, -atomic_load(&g_play.stick[3]) / 1000.f };
    for (int i = 0; i < 4; i++) {
        float x = ax[i];
        if (fabsf(x) < 0.12f) { acc[i] = 0; continue; }
        acc[i] += (x < 0 ? -1 : 1) * (0.3 + 0.7 * x * x) * 16.0 * dt;   /* up to 16 detents a second */
        int turned = 0;
        while (acc[i] >= 1) { gen_turn(m, i, 1); acc[i] -= 1; turned = 1; }
        while (acc[i] <= -1) { gen_turn(m, i, -1); acc[i] += 1; turned = 1; }
        if (!turned) continue;
        g_ui.dirty = 1;
        if (m == GM_STEPS && gen_inside()) {
            memset(g_pad.pending_ok, 0, sizeof g_pad.pending_ok);   /* A held for the stick: letting go is not a tap */
            if (i == 0) gen_hear_step();
        }
    }
}

/* ---- WAVE4ALL instances follow the channels ----------------------------------------------
 * Every frame: a channel set to WAVE4ALL gets an instance, up to WAVE4ALL CHANNELS of them; one
 * whose sound or place changed is reloaded. Loading pauses the audio for a few ms, so this only
 * acts on a change. A channel over the limit keeps its setting, plays LITE and says so. */
static SDL_Thread *g_spare_th; static _Atomic int g_spare_done;
static int spare_thread(void *u) { (void)u; SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW); wave_spare_build(); atomic_store(&g_spare_done, 1); return 0; }
void wave_spare_wait(void) { if (g_spare_th) { SDL_WaitThread(g_spare_th, NULL); g_spare_th = NULL; atomic_store(&g_spare_done, 0); } }
/* the next WAVE4ALL channel should not wait for its engine: build it while nobody presses anything */
static void wave_spare_tick(void) {
    static int on = -1; if (on < 0) on = !getenv("D4A_TEST") || getenv("D4A_WAVESPARE");
    if (g_spare_th) { if (atomic_load(&g_spare_done)) wave_spare_wait(); return; }
    if (!on || !wave_preset_count() || wave_spare_ready() || wave_count() >= wave_max()) return;
    if (g_act_at > 0 && (now_seconds() - g_act_at < 2.5 || g_ui.overlay == OV_PLUGINS)) return;      /* a press now would have to wait for it */
    atomic_store(&g_spare_done, 0); g_spare_th = SDL_CreateThread(spare_thread, "wave spare", NULL);
}
void wave_sync(void) {
    static int was_short;
    if (g_wave_legacy) {                  /* a song from before 1.3: the setting decided, first channels first */
        g_wave_legacy = 0;
        wave_first_channels(g_wave_mode);
    }
    int have = wave_preset_count(), over = 0;
    for (int t = 0; t < MAX_TRACKS; t++) {
        const Track *tr = &g_song.tr[t];
        if (wave_has(t) && !(have && t < g_song.track_count && tr->wave && tr->engine <= ENG_PLUCK)) wave_detach(t);
    }
    for (int t = 0; t < g_song.track_count; t++) {
        const Track *tr = &g_song.tr[t];
        if (!have || !tr->wave || tr->engine > ENG_PLUCK) continue;
        if (!wave_has(t)) {
            if (wave_count() >= wave_max()) { over++; continue; }
            /* the preset menu may put its channel back: nobody else takes the place meanwhile */
            if (g_ui.overlay == OV_PLUGINS && t != g_pb_track) continue;
        } else if (wave_loaded(t) == wave_sound(tr) && wave_bank(t) == tr->bank) continue;
        if (wave_attach(t, wave_sound(tr), tr->bank, NULL) && tr->wmiss[0]) ui_toast("Sound not found: %s. %s plays INIT.", tr->wmiss, tr->name);
    }
    for (int t = 0; t < g_song.track_count; t++) wave_wakes(t, g_song.tr[t].voice);
    if (over > was_short) ui_toast("WAVE4ALL: %d of %d in use. %d channel%s play%s LITE.", wave_count(), wave_max(), over, over == 1 ? "" : "s", over == 1 ? "s" : "");
    was_short = over;
    wave_spare_tick();
}