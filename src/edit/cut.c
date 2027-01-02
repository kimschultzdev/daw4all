/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- CUT (audio clips) ---------------------------------------------------------------- */
static double g_render_at;            /* deferred re-render of the clip being edited */
/* ---- CHOP TO PADS (1.25) -------------------------------------------------------------------
 * X in CUT: the clip's audio (between START and END) is cut at its hits into up to 16 slices.
 * Each slice is saved as a WAV next to the recordings and goes on a pad of a new sample4all
 * channel, in order (KICK pad = slice 1 ...), and a MIDI clip on that channel plays the slices
 * at their original places, so the loop sounds the same and can be rearranged note by note. */
static int chop_points(const float *st, int f0, int f1, int *cut, int maxn) {
    int hop = g_rate / 100, nf = (f1 - f0) / hop;            /* 10 ms frames */
    if (nf < 4) { cut[0] = f0; return 1; }
    float *e = malloc(sizeof(float) * nf);
    if (!e) { cut[0] = f0; return 1; }
    for (int i = 0; i < nf; i++) {
        double s = 0;
        for (int k = 0; k < hop; k++) { const float *x = st + 2 * (size_t)(f0 + i * hop + k); s += x[0] * x[0] + x[1] * x[1]; }
        e[i] = (float)(10 * log10(s / hop + 1e-10));
    }
    int n = 1; cut[0] = f0;
    int gap = nf / (maxn * 2); if (gap < 5) gap = 5;          /* at least 50 ms between slices */
    float score[64]; int at[64], ns = 0;
    for (int i = 2; i < nf - 1; i++) {                         /* a hit: the level jumps against the 30 ms before */
        float prev = (e[i - 1] + e[i - 2]) * 0.5f, rise = e[i] - prev;
        if (rise < 6 || e[i] < -50 || e[i] < e[i + 1] - 3) continue;
        int ok = 1;
        for (int k = 0; k < ns; k++) if (abs(at[k] - i) < gap) { if (score[k] < rise) { score[k] = rise; at[k] = i; } ok = 0; break; }
        if (ok && ns < 64) { score[ns] = rise; at[ns++] = i; }
    }
    for (int k = 0; k < ns && n < maxn; k++) {                 /* the strongest hits first */
        int best = k; for (int j = k + 1; j < ns; j++) if (score[j] > score[best]) best = j;
        float ts = score[k]; score[k] = score[best]; score[best] = ts; int ta = at[k]; at[k] = at[best]; at[best] = ta;
        if (at[k] > 3) cut[n++] = f0 + at[k] * hop;
    }
    free(e);
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && cut[j - 1] > cut[j]; j--) { int t = cut[j]; cut[j] = cut[j - 1]; cut[j - 1] = t; }
    if (n < 4) {                                               /* no clear hits (a pad, a drone): equal slices */
        n = maxn;
        for (int i = 0; i < n; i++) cut[i] = f0 + (int)((double)(f1 - f0) * i / n);
    }
    return n;
}
static void chop_to_pads(int ci) {
    Clip *c = &g_song.clip[ci];
    if (c->kind != CLIP_AUDIO || c->sample < 0 || !g_samples[c->sample].data) { ui_toast("No audio in this clip"); return; }
    const Sample *sm = &g_samples[c->sample];
    int F = sm->frames, f0 = (int)(c->ed.start * F), f1 = (int)(c->ed.end * F);
    if (f1 - f0 < g_rate / 10) { ui_toast("Too short to chop"); return; }
    int cut[SA_PADS + 1], n = chop_points(sm->data, f0, f1, cut, SA_PADS);
    cut[n] = f1;
    if (g_song.track_count >= MAX_TRACKS) { ui_toast("No free channel (%d max)", MAX_TRACKS); return; }
    undo_push(0);                                              /* before the new channel: one undo removes it all */
    int t = song_add_track();
    if (t < 0) return;
    char base[40]; snprintf(base, sizeof base, "%.20s", sm->name[0] ? sm->name : "CHOP");
    for (char *q = base; *q; q++) if (*q == '/' || *q == '\\' || *q == '.') *q = '_';
    int slots[SA_PADS], made = 0;
    for (int k = 0; k < n; k++) {
        int a = cut[k], b = cut[k + 1], fr = b - a;
        if (fr < 64) { slots[k] = -1; continue; }
        float *buf = malloc(sizeof(float) * 2 * (size_t)fr);
        if (!buf) { slots[k] = -1; continue; }
        memcpy(buf, sm->data + 2 * (size_t)a, sizeof(float) * 2 * (size_t)fr);
        int fade = fr < 256 ? fr / 4 : 64;                     /* no click at either end */
        for (int i = 0; i < fade; i++) { float g = (float)i / fade; buf[2 * i] *= g; buf[2 * i + 1] *= g; buf[2 * (fr - 1 - i)] *= g; buf[2 * (fr - 1 - i) + 1] *= g; }
        char name[64], path[1200];
        snprintf(name, sizeof name, "%s chop %02d", base, k + 1);
        snprintf(path, sizeof path, "%s/%s.wav", g_rec_dir, name);
        slots[k] = sample_from_buffer(name, buf, fr, path);
        free(buf);
        if (slots[k] >= 0) made++;
    }
    double fpt = 60.0 * g_rate / ((g_song.bpm > 1 ? g_song.bpm : 120) * TPB) * (c->ed.stretch > 0 ? 1 / c->ed.stretch : 1);   /* source frames per tick */
    song_lock();
    Track *tr = &g_song.tr[t];
    track_set_engine(t, ENG_SA, 0);
    snprintf(tr->name, sizeof tr->name, "CHOP");
    memset(tr->sa_slot[tr->preset], 0, SA_PADS);
    for (int k = 0; k < n; k++) if (slots[k] >= 0) tr->sa_slot[tr->preset][k] = (uint8_t)(slots[k] + 1);
    int nc = clip_alloc(t, c->start, c->len, CLIP_MIDI);
    if (nc >= 0) {
        Clip *m = &g_song.clip[nc];
        for (int k = 0; k < n && m->nnotes < MAX_NOTES; k++) {
            if (slots[k] < 0) continue;
            int t0 = (int)lround((cut[k] - f0) / fpt), t1 = (int)lround((cut[k + 1] - f0) / fpt);
            if (t0 >= m->len) break;
            if (t1 > m->len) t1 = m->len;
            m->notes[m->nnotes++] = (Note){ (uint16_t)t0, (uint16_t)(t1 - t0 > 1 ? t1 - t0 : 1), sa_notes[k], 110 };
        }
        song_sort_notes(m);
    }
    song_unlock();
    g_ui.track = t;
    ui_toast("Chopped into %d pads on channel %d (CHOP)  \xC2\xB7  a clip plays them in order", made, t + 1);
}
static void cut_action(int a) {
    Clip *c = &g_song.clip[g_ui.clip];
    if (a == ACT_ALT) { chop_to_pads(g_ui.clip); return; }
    if (c->frozen && (a == ACT_BACK || a == ACT_OK || ok_held()) && clip_ice(g_ui.clip)) return;
    AudioEdit *e = &c->ed;
    int held = ok_held(), f = g_ui.cut_field;
    if (!held && (a == ACT_UP || a == ACT_DOWN || a == ACT_LEFT || a == ACT_RIGHT)) {
        int col = f % 4, row = f / 4;
        if (a == ACT_LEFT) col = (col + 3) % 4; if (a == ACT_RIGHT) col = (col + 1) % 4;
        if (a == ACT_UP) row = (row + 2) % 3; if (a == ACT_DOWN) row = (row + 1) % 3;
        g_ui.cut_field = row * 4 + col;
        return;
    }
    int d = 0;
    if (a == ACT_RIGHT) d = 1; if (a == ACT_LEFT) d = -1; if (a == ACT_UP) d = 10; if (a == ACT_DOWN) d = -10;
    if (a == ACT_MENU) {                                   /* listen: play from the clip's start */
        cmd_send((Cmd){ CMD_LOCATE, 0, 0, 0, c->start }); cmd_send((Cmd){ CMD_PLAY, 0, 0, 0, 0 }); return;
    }
    if (a == ACT_BACK) {                                   /* back to the default of this field */
        undo_push(0); song_lock();
        switch (f) { case CUT_START: e->start = 0; break; case CUT_END: e->end = 1; break; case CUT_GAIN: e->gain_db = 0; break;
        case CUT_FADEIN: e->fade_in = 0; break; case CUT_FADEOUT: e->fade_out = 0; break; case CUT_PITCH: e->semis = 0; break;
        case CUT_FINE: e->cents = 0; break; case CUT_STRETCH: e->stretch = 1; break; }
        song_unlock(); g_render_at = now_seconds() + 0.05; return;
    }
    if (a != ACT_OK && !d) return;
    undo_push(300 + f);
    song_lock();
    float len_s = c->sample >= 0 && g_samples[c->sample].data ? (float)g_samples[c->sample].frames / g_rate : 1;
    float fine = 0.01f / (len_s > 1 ? len_s : 1);            /* START / END step: 10 ms */
    switch (f) {
    case CUT_START: e->start += d * fine; if (e->start < 0) e->start = 0; if (e->start > e->end - fine) e->start = e->end - fine; break;
    case CUT_END: e->end += d * fine; if (e->end > 1) e->end = 1; if (e->end < e->start + fine) e->end = e->start + fine; break;
    case CUT_GAIN: e->gain_db += d * 0.5f; e->gain_db = e->gain_db < -48 ? -48 : e->gain_db > 24 ? 24 : e->gain_db; break;
    case CUT_FADEIN: e->fade_in += d * 0.01f; if (e->fade_in < 0) e->fade_in = 0; if (e->fade_in > 10) e->fade_in = 10; break;
    case CUT_FADEOUT: e->fade_out += d * 0.01f; if (e->fade_out < 0) e->fade_out = 0; if (e->fade_out > 10) e->fade_out = 10; break;
    case CUT_PITCH: e->semis = (int8_t)clampi(e->semis + (d > 1 ? 12 : d < -1 ? -12 : d), -24, 24); break;
    case CUT_FINE: e->cents = (int8_t)clampi(e->cents + d, -50, 50); break;
    case CUT_MODE: if (a == ACT_OK || d) e->keylock = !e->keylock; break;
    case CUT_STRETCH: e->stretch += d * 0.01f; e->stretch = e->stretch < 0.25f ? 0.25f : e->stretch > 4 ? 4 : e->stretch; break;
    case CUT_REVERSE: if (a == ACT_OK || d) e->reverse = !e->reverse; break;
    case CUT_NORMALISE: if (a == ACT_OK) { song_unlock(); audio_clip_normalise(g_ui.clip); song_lock(); ui_toast("Normalised: gain %+.1f dB", e->gain_db); } break;
    case CUT_FIT: if (a == ACT_OK) { song_unlock(); audio_clip_fit(g_ui.clip); song_lock(); ui_toast("Stretched to fit: x%.3f", e->stretch); } break;
    }
    song_unlock();
    g_render_at = now_seconds() + 0.25;        /* render once the buttons rest: holding a button stays smooth */
}


/* ROLL/CUT analog helpers ---------------------------------------------------------------- */
static float stick_mag(float x, float y, float *v) {
    float ax = fabsf(x), ay = fabsf(y);
    *v = ax >= ay ? x : y;
    return ax >= ay ? ax : ay;
}
static float stick_acc(float v, float maxv, double dt) {
    float a = fabsf(v);
    if (a < 0.07f) return 0;
    return (v < 0 ? -1.f : 1.f) * (0.30f + 0.70f * a * a) * maxv * (float)dt;
}

/* Left stick moves the roll cursor (X = steps, Y = pitch). Right stick changes
 * the note under the cursor (X = length, Y = velocity). With no note under the
 * cursor, right X/Y set the length/velocity used by the next note. */
static void roll_sticks(double t) {
    static double last;
    static float sx, sy, sl, sv;
    double dt = last > 0 ? t - last : 0;
    last = t;
    if (dt < 0) dt = 0; if (dt > 0.05) dt = 0.05;
    if (g_ui.tab != TAB_ROLL || g_ui.overlay || pad_layer() == LAYER_EDIT || g_ui.clip < 0 || !g_song.clip[g_ui.clip].used) {
        sx = sy = sl = sv = 0; return;
    }
    Clip *c = &g_song.clip[g_ui.clip];
    if (c->kind != CLIP_MIDI) { sx = sy = sl = sv = 0; return; }
    int steps = roll_extent_steps(c);
    atomic_store(&g_play.stick_edit, 1);
    float lx = atomic_load(&g_play.stick[0]) / 1000.f;
    float ly = -atomic_load(&g_play.stick[1]) / 1000.f;
    float rx = atomic_load(&g_play.stick[2]) / 1000.f;
    float ry = -atomic_load(&g_play.stick[3]) / 1000.f;

    sx += stick_acc(lx, 18.f, dt);
    sy += stick_acc(ly, 12.f, dt);
    int dstep = (int)sx;
    if (dstep) { sx -= dstep; g_ui.step = clampi(g_ui.step + dstep, 0, steps - 1); g_ui.dirty = 1; }
    int dpitch = (int)sy;
    if (dpitch) { sy -= dpitch; g_ui.pitch = roll_move(c, dpitch); g_ui.dirty = 1; }

    int ni = note_at(c, g_ui.step, g_ui.pitch);
    Note *n = ni >= 0 ? &c->notes[ni] : NULL;
    sl += stick_acc(rx, 8.f, dt);
    int ds = (int)sl;
    if (ds) {
        sl -= ds;
        int nl = (n ? n->len : g_ui.note_len) + ds * STEP_TICKS;
        if (nl < STEP_TICKS) nl = STEP_TICKS;
        if (n) {
            if (n->t + nl <= clip_source_end(c)) { undo_push(230); song_lock(); n->len = (uint16_t)nl; song_unlock(); g_ui.note_len = nl; g_ui.dirty = 1; }
        } else { g_ui.note_len = nl; g_ui.dirty = 1; }
    }
    sv += stick_acc(ry, 70.f, dt);
    ds = (int)sv;
    if (ds) {
        sv -= ds;
        if (n) {
            int nv = clampi(n->vel + ds, 1, 127);
            if (nv != n->vel) { undo_push(231); song_lock(); n->vel = (uint8_t)nv; song_unlock(); g_ui.note_vel = nv; g_ui.dirty = 1; }
        } else { g_ui.note_vel = clampi(g_ui.note_vel + ds, 1, 127); g_ui.dirty = 1; }
    }
}

/* CUT: left stick is the fast/coarse edit, right stick is the fine/precise edit
 * of the selected audio field. Field selection stays on the d-pad. */
static void cut_nudge(Clip *c, AudioEdit *e, int f, int steps, int coarse, double len_s) {
    if (!steps) return;
    float d = (float)steps;
    switch (f) {
    case CUT_START: case CUT_END: {
        float sec = d * (coarse ? 0.05f : 0.005f);
        float dd = sec / (len_s > 0.001f ? len_s : 1);
        if (f == CUT_START) { e->start += dd; if (e->start < 0) e->start = 0; if (e->start > e->end - 0.001f) e->start = e->end - 0.001f; }
        else { e->end += dd; if (e->end > 1) e->end = 1; if (e->end < e->start + 0.001f) e->end = e->start + 0.001f; }
        break;
    }
    case CUT_GAIN: e->gain_db += d * (coarse ? 0.5f : 0.1f); e->gain_db = e->gain_db < -48 ? -48 : e->gain_db > 24 ? 24 : e->gain_db; break;
    case CUT_FADEIN: e->fade_in += d * (coarse ? 0.05f : 0.005f); if (e->fade_in < 0) e->fade_in = 0; if (e->fade_in > 10) e->fade_in = 10; break;
    case CUT_FADEOUT: e->fade_out += d * (coarse ? 0.05f : 0.005f); if (e->fade_out < 0) e->fade_out = 0; if (e->fade_out > 10) e->fade_out = 10; break;
    case CUT_PITCH: e->semis = (int8_t)clampi(e->semis + steps, -24, 24); break;
    case CUT_FINE: e->cents = (int8_t)clampi(e->cents + steps * (coarse ? 5 : 1), -50, 50); break;
    case CUT_STRETCH: e->stretch += d * (coarse ? 0.05f : 0.005f); e->stretch = e->stretch < 0.25f ? 0.25f : e->stretch > 4 ? 4 : e->stretch; break;
    }
    (void)c;
}

static void cut_sticks(double t) {
    static double last;
    static float la, ra;
    double dt = last > 0 ? t - last : 0;
    last = t;
    if (dt < 0) dt = 0; if (dt > 0.05) dt = 0.05;
    if (g_ui.tab != TAB_ROLL || g_ui.overlay || g_ui.clip < 0 || !g_song.clip[g_ui.clip].used) { la = ra = 0; return; }
    Clip *c = &g_song.clip[g_ui.clip];
    if (c->kind != CLIP_AUDIO) { la = ra = 0; return; }
    int f = g_ui.cut_field;
    if (f < 0 || f >= CUT_MODE) return;               /* toggles are A-only */
    atomic_store(&g_play.stick_edit, 1);
    float lx = atomic_load(&g_play.stick[0]) / 1000.f;
    float ly = -atomic_load(&g_play.stick[1]) / 1000.f;
    float rx = atomic_load(&g_play.stick[2]) / 1000.f;
    float ry = -atomic_load(&g_play.stick[3]) / 1000.f;
    float lv, rv;
    stick_mag(lx, ly, &lv);
    stick_mag(rx, ry, &rv);
    float len_s = c->sample >= 0 && g_samples[c->sample].data ? (float)g_samples[c->sample].frames / g_rate : 1;
    int coarse = 0, fine = 0;
    if (fabsf(lv) >= 0.07f) { la += stick_acc(lv, 20.f, dt); coarse = (int)la; if (coarse) la -= coarse; }
    else la = 0;
    if (fabsf(rv) >= 0.07f) { ra += stick_acc(rv, 5.f, dt); fine = (int)ra; if (fine) ra -= fine; }
    else ra = 0;
    if (!coarse && !fine) return;
    if (clip_ice(g_ui.clip)) return;
    undo_push(300 + f);
    song_lock();
    cut_nudge(c, &c->ed, f, coarse, 1, len_s);
    cut_nudge(c, &c->ed, f, fine, 0, len_s);
    song_unlock();
    g_ui.dirty = 1;
    g_render_at = now_seconds() + 0.2;
}
