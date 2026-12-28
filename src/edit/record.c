/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- live notes (pads, MIDI keyboard) + note recording ------------------------------------ */
static double g_live_start[MAX_TRACKS][128]; static int g_live_on[MAX_TRACKS][128];
static int rec_clip_here(int t, double tick) {           /* the clip to record into; makes one if needed */
    int ci = clip_at(t, (int32_t)tick);
    if (ci >= 0) return g_song.clip[ci].kind == CLIP_MIDI ? ci : -1;
    int32_t b = (int32_t)tick / BAR_TICKS * BAR_TICKS;
    int32_t len = 4 * BAR_TICKS;
    while (len > BAR_TICKS && !clip_fits(t, b, len, -1)) len -= BAR_TICKS;
    if (!clip_fits(t, b, len, -1)) return -1;
    undo_push(0);
    song_lock(); ci = clip_alloc(t, b, len, CLIP_MIDI); song_unlock();
    return ci;
}
void note_live(int on, int note, int vel) { note_track(g_ui.track, on, note, vel); }
void rec_prefs(int countin, int replace, int quant) {
    if (countin >= 0) g_countin = countin < 2 ? countin : 2;
    if (replace >= 0) g_rec_replace = replace ? 1 : 0;
    if (quant >= 0) g_rec_quant = quant < 2 ? quant : 2;
}
static void note_track(int t, int on, int note, int vel) {
    if (t < 0 || t >= g_song.track_count) return;
    if (note < 0 || note > 127) return;
    cmd_send((Cmd){ on ? CMD_NOTE_ON : CMD_NOTE_OFF, t, note, vel, 0 });
    if (!g_ui.rec || !playing() || g_song.rec_src != REC_NOTES || !g_song.tr[t].armed) {
        g_live_on[t][note] = 0;
        return;
    }                       /* arm the channel on the mixer strip */
    if (on) {
        if (countin_left() > STEP_TICKS / 2.0) { g_live_on[t][note] = 0; return; }   /* too early in the count-in */
        g_live_start[t][note] = rec_tick(); g_live_on[t][note] = vel; return;
    }
    if (!g_live_on[t][note]) return;
    double t0 = g_live_start[t][note], t1 = rec_tick();
    int rv = g_live_on[t][note];
    int ci = rec_clip_here(t, t0);
    g_live_on[t][note] = 0;
    if (ci < 0) return;
    Clip *c = &g_song.clip[ci];
    int sw = swing_pct(&g_song, t);                                  /* back to the straight grid */
    if (t1 >= t0) t1 = swing_unwarp(t1, sw);
    t0 = swing_unwarp(t0, sw);
    if (t1 < t0) t1 = t0;
    const int q = g_rec_quant == 0 ? STEP_TICKS : g_rec_quant == 1 ? STEP_TICKS / 2 : 1;
    int lt = (int)floor((t0 - c->start) / q + 0.5) * q;                 /* the start, on the record grid */
    int len = (int)floor((t1 - t0) / q + 0.5) * q;
    if (len < STEP_TICKS / 2) len = q < STEP_TICKS ? STEP_TICKS / 2 : STEP_TICKS;   /* a tap is at least a 1/32 */
    if (lt < 0) lt = 0;
    if (lt >= c->len) return;
    if (lt + len > c->len) len = c->len - lt;
    lt += c->region_start;                                           /* stored in source time */
    if (lt > UINT16_MAX) return;
    if (c->nnotes >= MAX_NOTES) { ui_toast("Recording: clip full (%d notes)", MAX_NOTES); return; }
    undo_push(600);
    song_lock();
    int dup = 0;                                                     /* the same note at the same tick */
    for (int i = 0; i < c->nnotes; i++) if (c->notes[i].pitch == note && abs((int)c->notes[i].t - lt) < q) { dup = 1; break; }
    if (c->nnotes < MAX_NOTES && !dup) { c->notes[c->nnotes++] = (Note){ (uint16_t)lt, (uint16_t)len, (uint8_t)note, (uint8_t)rv }; song_sort_notes(c); }
    song_unlock();
}

/* ---- recording: arm / stop ------------------------------------------------------------ */
static int g_rec_was_playing;
static void rec_finish_audio(void) {
    int frames = atomic_load(&g_rec_frames);
    atomic_store(&g_rec_on, 0);
    if (frames < g_rate / 10) { atomic_store(&g_rec_frames, 0); return; }
    float *st = malloc(sizeof(float) * 2 * frames);
    if (!st) { ui_toast("Out of memory for the recording"); atomic_store(&g_rec_frames, 0); return; }
    for (int i = 0; i < 2 * frames; i++) st[i] = g_rec_buf[i] * (1.f / 32767);
    char name[64], path[1200];
    time_t now = time(NULL); struct tm *tm = localtime(&now);
    strftime(name, sizeof name, "rec-%Y%m%d-%H%M%S", tm);
    snprintf(path, sizeof path, "%s/%s.wav", g_rec_dir, name);
    int si = sample_from_buffer(name, st, frames, path);
    free(st);
    atomic_store(&g_rec_frames, 0);
    if (si < 0) return;
    double spt = 60.0 * g_rate / (g_song.bpm * TPB);
    int32_t start = (int32_t)(g_rec_start_tick / STEP_TICKS + 0.5) * STEP_TICKS;
    int32_t len = (int32_t)ceil(frames / spt / STEP_TICKS) * STEP_TICKS;
    if (len > MAX_CLIP_BARS * BAR_TICKS) len = MAX_CLIP_BARS * BAR_TICKS;
    int t = g_ui.track;
    while (len > STEP_TICKS && !clip_fits(t, start, len, -1)) len -= STEP_TICKS;
    if (!clip_fits(t, start, len, -1)) { ui_toast("Recorded %s (no room on the track; in the pool)", name); return; }
    undo_push(0);
    song_lock();
    int ci = clip_alloc(t, start, len, CLIP_AUDIO);
    if (ci >= 0) g_song.clip[ci].sample = (int16_t)si;
    song_unlock();
    if (ci >= 0) { audio_clip_render(ci); g_ui.clip = ci; g_ui.bar = start / BAR_TICKS; }
    ui_toast("Recorded %.1f s -> %s", (double)frames / g_rate, g_song.tr[t].name);
}
static void rec_toggle(void) {
    g_ui.rec = !g_ui.rec;
    if (g_ui.rec) {
        int any = 0;
        for (int i = 0; i < g_song.track_count; i++) if (g_song.tr[i].armed) any = 1;
        if (!any && g_ui.track >= 0 && g_ui.track < g_song.track_count) { song_lock(); g_song.tr[g_ui.track].armed = 1; song_unlock(); }
    }
    if (g_ui.rec && g_song.rec_src != REC_NOTES) {
        if (!g_rec_buf) {                                     /* 3 minutes, 16-bit stereo (~32 MB), made once */
            g_rec_cap = g_rate * 180;
            g_rec_buf = malloc(sizeof(int16_t) * 2 * g_rec_cap);
            if (!g_rec_buf) { g_rec_cap = 0; ui_toast("Not enough memory to record audio"); g_ui.rec = 0; return; }
        }
        if (g_song.rec_src == REC_INPUT && audio_input_open() != 0) { ui_toast("No audio input on this device"); g_ui.rec = 0; return; }
        atomic_store(&g_rec_frames, 0);
        atomic_store(&g_rec_on, 1);
    }
    if (!g_ui.rec && atomic_load(&g_rec_on)) rec_finish_audio();
    char sum[200];
    if (rec_summary(sum, sizeof sum)) ui_toast("%s", sum); else ui_toast("REC off");
}

/* stick automation: while armed and playing, the left stick writes the
 * lanes of the clip under the playhead on the current track (touch mode:
 * only while the stick is pushed) */
static void rec_sticks(void) {
    if (atomic_load(&g_play.stick_edit) || atomic_load(&g_play.fx_layer) == 1 || atomic_load(&g_play.zoom_layer)) return;  /* the sticks are zooming/performing, not writing automation */
    if (!g_ui.rec || !playing() || g_song.rec_src != REC_NOTES) return;
    int t = g_ui.track;
    double tick = play_tick();
    int ci = clip_at(t, (int32_t)tick);
    if (ci < 0) {                                          /* no clip here: the channel's own lane */
        if (g_song.tr[t].armed && g_song.tr[t].auto_write) rec_env_sticks(t, tick);
        return;
    }
    g_env_rec_last = -1;
    Clip *c = &g_song.clip[ci];
    int step = (int)((tick - c->start + c->region_start) / STEP_TICKS);
    if (step < 0 || step >= MAX_STEPS) return;
    const Track *tr = &g_song.tr[t];
    if (!tr->armed || !tr->auto_write) return;             /* arm + ADD AUTOMATION on the strip */
    int wrote = 0;
    /* First choice: matrix slots whose source is a stick. The lane stores the
     * destination value the performance reaches, so it plays back without the
     * stick being held. */
    for (int m = 0; m < MAX_MODS && wrote < NLANES; m++) {
        const ModSlot *ms = &tr->mod[m];
        if (!ms->amount || ms->src < MOD_LX || ms->src > MOD_RY || ms->dst >= NPARAMS) continue;
        int axis = ms->src - MOD_LX;
        int v = atomic_load(&g_play.stick[axis]);
        if (axis == 1 || axis == 3) v = -v;
        if (v > -60 && v < 60) continue;
        int k = ms->dst;
        int val = clampi(tr->p[k] + v * ms->amount / 1000, 0, 127);
        undo_push(700 + wrote);
        song_lock();
        c->lane_param[wrote] = (uint8_t)k;
        c->lane[wrote][step] = (uint8_t)val;
        song_unlock();
        wrote++;
    }
    /* No stick matrix? Keep the two assignable left-stick parameters working. */
    if (wrote == 0) {
        for (int a = 0; a < NLANES; a++) {
            int v = atomic_load(&g_play.stick[a]);
            if (a == 1) v = -v;
            if (v > -60 && v < 60) continue;
            int k = tr->stick_p[a];
            if (k >= NPARAMS) continue;
            undo_push(700 + a);
            song_lock();
            c->lane_param[a] = (uint8_t)k;
            c->lane[a][step] = (uint8_t)clampi(tr->p[k] + v * 64 / 1000, 0, 127);
            song_unlock();
            wrote++;
        }
    }
    if (wrote) g_ui.dirty = 1;
}
