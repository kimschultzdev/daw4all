/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- GEN ------------------------------------------------------------------------------
 * The channel follows one of seq4all's engines. Rows: ENGINE, KNOBS (four engine parameters),
 * TRICKS (eight switches). Y prints what the channel played into a clip. Nothing is a submenu. */
enum { GR_ENGINE, GR_KNOBS, GR_TRICKS, NGROWS };
#define GEN_NKNOBS 4
static int g_gen_last = 2;   /* the engine A brings back (MOODS) */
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
static void gen_action(int a) {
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
    if (held && row == GR_KNOBS && m >= 0 && (a == ACT_LEFT || a == ACT_RIGHT || a == ACT_UP || a == ACT_DOWN)) {
        gen_turn(m, col, a == ACT_RIGHT || a == ACT_UP ? 1 : -1);    /* hold A + d-pad turns the knob */
        return;
    }
    if (a == ACT_NUDGE_UP || a == ACT_NUDGE_DOWN) {
        undo_push(0);
        song_lock();
        tr->gen_octave = (int8_t)clampi(tr->gen_octave + (a == ACT_NUDGE_UP ? 1 : -1), -4, 4);
        int octave = tr->gen_octave;
        song_unlock();
        ui_toast("GEN octave %s: %+d", a == ACT_NUDGE_UP ? "up" : "down", octave);
        return;
    }
    switch (a) {
    case ACT_UP: g_ui.gen_row = clampi(row - 1, 0, NGROWS - 1); g_ui.gen_col = 0; break;
    case ACT_DOWN: g_ui.gen_row = clampi(row + 1, 0, NGROWS - 1); g_ui.gen_col = 0; break;
    case ACT_LEFT: case ACT_RIGHT: {
        int d = a == ACT_RIGHT ? 1 : -1;
        if (row == GR_ENGINE) {
            int g = gen_next_choice(tr->gen, d);
            gen_set(t, g, tr->gen_part);
            if (g) {
                if (gen_mode_selectable(g - 1)) g_gen_last = g - 1;
                ui_toast("%s plays %s%s", tr->name, gen_mode_name(g - 1), playing() ? "" : "  --  START to hear it");
            } else ui_toast("%s: GEN off", tr->name);
        } else g_ui.gen_col = clampi(col + d, 0, ncol - 1);
        break;
    }
    case ACT_OK:
        if (row == GR_ENGINE) {
            gen_set(t, tr->gen ? 0 : g_gen_last + 1, tr->gen_part);
            ui_toast(tr->gen ? "%s plays %s" : "%s: GEN off", tr->name, tr->gen ? gen_mode_name(tr->gen - 1) : "");
        } else if (row == GR_TRICKS && m >= 0) {
            int r = gen_trick(m, col);
            ui_toast("%s %s", gen_trick_name(m, col), r == 2 ? "ONE SHOT" : r ? "ON" : "OFF");
        } else if (row == GR_KNOBS) ui_toast("The sticks turn all four knobs (as tagged)  \xC2\xB7  hold A + left/right or L2/R2: this one");
        break;
    case ACT_BACK:
        if (row == GR_KNOBS || row == GR_TRICKS) { if (m >= 0) gen_page(m, -1); }
        else if (tr->gen) { gen_set(t, 0, tr->gen_part); ui_toast("%s: GEN off", tr->name); }
        break;
    case ACT_ALT: if (m >= 0) gen_page(m, +1); break;               /* X / B: the engine's pages */
    case ACT_ZOOM_OUT: case ACT_ZOOM_IN:
        if (m >= 0) { g_ui.gen_row = GR_KNOBS; gen_turn(m, row == GR_KNOBS ? col : 0, a == ACT_ZOOM_IN ? 1 : -1); }
        break;
    }
}
/* the sticks turn the four GEN knobs at once (L sideways, L up/down, R sideways, R up/down) */
static void gen_sticks(double t) {
    static double last, acc[4];
    double dt = last > 0 ? t - last : 0;
    last = t;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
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
        while (acc[i] >= 1) { gen_turn(m, i, 1); acc[i] -= 1; g_ui.dirty = 1; }
        while (acc[i] <= -1) { gen_turn(m, i, -1); acc[i] += 1; g_ui.dirty = 1; }
    }
}

/* ---- WAVE instances follow the channels -------------------------------------------------
 * Every frame: a synth channel (SYNTH..PLUCK) gets a wave4all instance while WAVE is the engine,
 * up to WAVE CHANNELS of them; a channel that changes engine / preset / place is reloaded.
 * Loading a preset pauses the audio for a few ms, so this only acts on a change. */
static int g_wkey[MAX_TRACKS];            /* what each instance holds: cat * 256 + preset + 1, 0 = none */
static int g_wfail_count = -1;            /* instances in use when the last attach failed */
void wave_sync(void) {
    for (int t = 0; t < MAX_TRACKS; t++) {
        const Track *tr = &g_song.tr[t];
        int want = g_wave_mode && t < g_song.track_count && tr->engine <= ENG_PLUCK && wave_preset_count(tr->engine);
        if (!want) { if (wave_has(t)) { wave_detach(t); g_wkey[t] = 0; } continue; }
        int key = tr->engine * 256 + tr->wpre + 1;
        if (wave_has(t) && g_wkey[t] == key) continue;
        if (!wave_has(t) && wave_count() >= wave_max()) { if (g_wfail_count != wave_count()) g_wfail_count = wave_count(); continue; }
        if (wave_attach(t, tr->engine, tr->wpre, NULL)) g_wkey[t] = key;
    }
}
