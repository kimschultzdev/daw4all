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
/* an audio take on the song. Over an audio clip that covers it: an overdub, a layer of its own. Anywhere else
 * without room: a new channel. What was there is never changed. */
static int take_channel(const char *name) {
    int t = song_add_track();
    if (t < 0) return -1;
    song_lock();
    Track *tr = &g_song.tr[t];
    track_set_engine(t, ENG_SAMPLER, 0);
    snprintf(tr->name, sizeof tr->name, "%.11s", name);
    tr->p[P_VOL] = 100; tr->p[P_PAN] = 64; tr->p[P_SENDA] = tr->p[P_SENDB] = 0; tr->trim = 0;      /* unity: as loud as it was recorded */
    song_unlock();
    return t;
}
static void take_place(int si, int32_t start, int32_t len, double secs) {
    int t = g_ui.track, over = clip_at(t, start);
    if (len > MAX_CLIP_BARS * BAR_TICKS) len = MAX_CLIP_BARS * BAR_TICKS;
    undo_named(0, "Record audio");
    if (over >= 0) {
        Clip *c = &g_song.clip[over];
        if (c->kind == CLIP_AUDIO && !c->frozen && c->start + c->len >= start + len && c->ndub < MAX_DUB) {
            song_lock(); c->dub[c->ndub++] = (Dub){ start - c->start, (int16_t)si }; song_unlock();
            audio_clip_render(over);
            g_ui.clip = over;
            ui_toast("Overdub %d on %s  ·  undo, or RENDER > REMOVE LAST", c->ndub, g_song.tr[t].name);
            return;
        }
    }
    if (!clip_fits(t, start, len, -1) && (t = take_channel("TAKE")) < 0) { ui_toast("No room and no free channel: %s is in the pool", g_samples[si].name); return; }
    song_lock();
    int ci = clip_alloc(t, start, len, CLIP_AUDIO);
    if (ci >= 0) g_song.clip[ci].sample = (int16_t)si;
    song_unlock();
    if (ci >= 0) { audio_clip_render(ci); g_ui.clip = ci; g_ui.track = t; g_ui.bar = start / BAR_TICKS; }
    ui_toast("Recorded %.1f s -> %s", secs, g_song.tr[t].name);
}
/* ARMED CHANNELS: one file, one channel and one clip each. They arrive muted, or everything would play twice. */
static void rec_finish_channels(int frames, int32_t start, int32_t len) {
    int made = 0, lost = 0; const int cap = g_rec_cap / g_rec_nch;
    if (len > MAX_CLIP_BARS * BAR_TICKS) len = MAX_CLIP_BARS * BAR_TICKS;
    float *st = malloc(sizeof(float) * 2 * frames);
    if (!st) { ui_toast("Out of memory for the recording"); return; }
    undo_named(0, "Record channels");
    for (int k = 0; k < g_rec_nch; k++) {
        const int16_t *in = g_rec_buf + 2 * (size_t)cap * k; int top = 0;
        for (int i = 0; i < 2 * frames; i++) { st[i] = in[i] * (2.f / 32767); if (abs(in[i]) > top) top = abs(in[i]); }
        if (top < 3) continue;                                  /* silent */
        char p[1300], nm[16]; rn_path(p, sizeof p, g_rec_dir, "channel");
        snprintf(nm, sizeof nm, "%.7s REC", g_song.tr[g_rec_ch[k]].name);
        int si = sample_from_render(p, st, frames), t = si < 0 ? -1 : take_channel(nm);
        if (t < 0) { lost++; continue; }
        song_lock();
        int ci = clip_alloc(t, start, len, CLIP_AUDIO);
        if (ci >= 0) g_song.clip[ci].sample = (int16_t)si;
        g_song.tr[t].mute = 1;
        song_unlock();
        if (ci >= 0) { audio_clip_render(ci); made++; }
    }
    free(st);
    if (lost) ui_toast("%d of %d channels recorded: no free channel, pool or card space", made, made + lost);
    else if (!made) ui_toast("The armed channels were silent");
    else ui_toast("%d channel%s recorded, muted so nothing plays twice", made, made > 1 ? "s" : "");
}
static void rec_finish_audio(void) {
    int frames = atomic_load(&g_rec_frames);
    atomic_store(&g_rec_on, 0);
    atomic_store(&g_rec_frames, 0);
    if (frames < g_rate / 10) return;
    double spt = 60.0 * g_rate / (g_song.bpm * TPB), secs = (double)frames / g_rate;
    int32_t start = (int32_t)(g_rec_start_tick / STEP_TICKS + 0.5) * STEP_TICKS;
    int32_t len = (int32_t)ceil(frames / spt / STEP_TICKS - 0.01) * STEP_TICKS;
    if (g_song.rec_src == REC_CHANNELS) { rec_finish_channels(frames, start, len); return; }
    float *st = malloc(sizeof(float) * 2 * frames);
    if (!st) { ui_toast("Out of memory for the recording"); return; }
    for (int i = 0; i < 2 * frames; i++) st[i] = g_rec_buf[i] * (1.f / 32767);
    /* a live input around the loop: the passes lie on top of each other (OVERDUB), or the newest wins (REPLACE) */
    const double ls = g_song.loop_start, lend = ls + g_song.loop_len;
    if (g_song.rec_src == REC_INPUT && g_song.loop_on && g_song.loop_len > 0 && g_rec_start_tick < lend && g_rec_start_tick + frames / spt > lend + STEP_TICKS) {
        int32_t base = start < g_song.loop_start ? start : g_song.loop_start;
        int m = (int)((lend - base) * spt);
        float *o = calloc((size_t)m * 2, sizeof(float));
        if (o) {
            const double first = (g_rec_start_tick - base) * spt, turn = (ls - base) * spt, pass = g_song.loop_len * spt;
            for (int i = 0; i < frames; i++) {
                double at = first + i;
                if (at >= turn + pass) at = turn + fmod(at - turn, pass);
                int k = (int)at; if (k >= m) continue;
                for (int c = 0; c < 2; c++) o[2 * k + c] = g_rec_replace ? st[2 * i + c] : o[2 * k + c] + st[2 * i + c];
            }
            free(st); st = o; frames = m; start = base; len = (int32_t)lend - base;
        }
    }
    char path[1300]; rn_path(path, sizeof path, g_rec_dir, "rec");
    int si = sample_from_render(path, st, frames);
    free(st);
    if (si >= 0) take_place(si, start, len, secs);
}
static void rec_toggle(void) {
    g_ui.rec = !g_ui.rec;
    if (g_ui.rec) {
        cmd_send((Cmd){ CMD_REC_SRC, g_song.rec_src, 0, 0, 0 });      /* a loaded song or an undo may have changed it */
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
        if (g_song.rec_src == REC_CHANNELS) {                 /* the 3 minutes are shared: 4 channels get 45 s each */
            audio_lock(); g_rec_nch = 0;
            for (int i = 0; i < g_song.track_count; i++) if (g_song.tr[i].armed) g_rec_ch[g_rec_nch++] = i;
            audio_unlock();
        }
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
    for (int m = 0; m < tr->nmod && wrote < NLANES; m++) {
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
            int v = stick_channel(a);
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
