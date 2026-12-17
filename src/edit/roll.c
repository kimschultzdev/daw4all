/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- ROLL (MIDI clips) ---------------------------------------------------------------- */
static int note_at(const Clip *c, int step, int pitch) {   /* note starting at or covering the cell */
    int t0 = step * STEP_TICKS, best = -1;
    for (int i = 0; i < c->nnotes; i++) {
        const Note *n = &c->notes[i];
        if (n->pitch != pitch) continue;
        if (n->t >= t0 && n->t < t0 + STEP_TICKS) return i;   /* starts in the cell (on or off the grid) */
        if (n->t < t0 && n->t + n->len > t0) best = i;
    }
    return best;
}
static int lane_param_of(const Clip *c, int lane) { return c->lane_param[lane - LANE_A]; }

/* Fold unused MIDI keys for drums, retaining aliases and notes imported
 * from other instruments. The editor and renderer use exactly the same rows. */
int kit_rows(const Clip *c, int pitch[128], int row[128]) {
    uint8_t used[128] = {0};
    for (int i = 0; i < SA_PADS; i++) used[sa_notes[i]] = 1;
    for (int i = 0; i < c->nnotes; i++) used[c->notes[i].pitch & 127] = 1;
    used[g_ui.pitch & 127] = 1;
    int count = 0;
    for (int i = 0; i < 128; i++) if (used[i]) {
        pitch[count] = i;
        row[i] = count++;
    }
    return count;
}
static int roll_move(const Clip *c, int delta) {
    if (!track_kit(&g_song.tr[c->track])) return clampi(g_ui.pitch + delta, 0, 127);
    int pitch[128], row[128], count = kit_rows(c, pitch, row);
    return pitch[clampi(row[g_ui.pitch] + delta, 0, count-1)];
}

/* 1.25 ROLL tools on the whole clip. hold A + L2 / R2: every velocity x0.9 / x1.1 (the loudest
 * stays at most 127, the softest at least 1, so the shape is kept). hold A + L3: LEGATO, each note
 * lasts until the next note starts (notes of a chord end together); the last runs to the clip end. */
void roll_tool(int a) {
    if (g_ui.clip < 0 || !g_song.clip[g_ui.clip].used || g_song.clip[g_ui.clip].kind != CLIP_MIDI) return;
    Clip *c = &g_song.clip[g_ui.clip];
    if (!c->nnotes) { ui_toast("No notes in this clip"); return; }
    if (a == ACT_ZOOM_OUT || a == ACT_ZOOM_IN) {
        undo_push(230);                                   /* taps in a row = one undo step */
        song_lock();
        int lo = 127, hi = 0;
        for (int i = 0; i < c->nnotes; i++) {
            Note *n = &c->notes[i];
            int v = (int)lroundf(n->vel * (a == ACT_ZOOM_IN ? 1.1f : 0.9f));
            if (v == n->vel) v += a == ACT_ZOOM_IN ? 1 : -1;
            n->vel = (uint8_t)clampi(v, 1, 127);
            if (n->vel < lo) lo = n->vel;
            if (n->vel > hi) hi = n->vel;
        }
        song_unlock();
        ui_toast("Velocity %s  \xC2\xB7  %d-%d", a == ACT_ZOOM_IN ? "up 10 %" : "down 10 %", lo, hi);
        return;
    }
    undo_push(0);
    song_lock();
    for (int i = 0; i < c->nnotes; i++) {                 /* notes are sorted by t */
        Note *n = &c->notes[i];
        int next = c->len;
        for (int k = i + 1; k < c->nnotes; k++) if (c->notes[k].t > n->t) { next = c->notes[k].t; break; }
        n->len = (uint16_t)(next - n->t > 0 ? next - n->t : n->len);
    }
    song_unlock();
    ui_toast("Legato: every note lasts until the next");
}
static void roll_action(int a) {
    Clip *c = &g_song.clip[g_ui.clip];
    int steps = c->len / STEP_TICKS, held = ok_held();
    int ni = note_at(c, g_ui.step, g_ui.pitch);
    Note *n = ni >= 0 ? &c->notes[ni] : NULL;
    if (g_ui.lane != LANE_NOTES) {                        /* velocity / automation lane under the grid */
        int st = g_ui.step;
        switch (a) {
        case ACT_LEFT: case ACT_RIGHT: {
            int d = a == ACT_RIGHT ? 1 : -1;
            int prev = g_ui.lane >= LANE_A ? c->lane[g_ui.lane - LANE_A][st] : LANE_EMPTY;
            g_ui.step = clampi(st + d, 0, steps - 1);
            if (held && g_ui.lane >= LANE_A && prev != LANE_EMPTY) {   /* hold A: draw the value along */
                undo_push(200); song_lock(); c->lane[g_ui.lane - LANE_A][g_ui.step] = (uint8_t)prev; song_unlock();
            }
            return;
        }
        case ACT_UP: case ACT_DOWN: {
            int d = (a == ACT_UP ? 1 : -1) * (held ? 1 : 8);
            undo_push(201);
            song_lock();
            if (g_ui.lane == LANE_VEL) {
                for (int i = 0; i < c->nnotes; i++) if (c->notes[i].t / STEP_TICKS == st) c->notes[i].vel = (uint8_t)clampi(c->notes[i].vel + d, 1, 127);
            } else {
                uint8_t *v = &c->lane[g_ui.lane - LANE_A][st];
                int base = *v == LANE_EMPTY ? g_song.tr[c->track].p[lane_param_of(c, g_ui.lane)] : *v;
                *v = (uint8_t)clampi(base + d, 0, 127);
            }
            song_unlock();
            return;
        }
        case ACT_BACK:
            if (g_ui.lane >= LANE_A) { undo_push(0); song_lock(); c->lane[g_ui.lane - LANE_A][st] = LANE_EMPTY; song_unlock(); }
            return;
        case ACT_OK:
            if (g_ui.lane >= LANE_A) {                    /* choose which setting the lane drives */
                undo_push(0); song_lock();
                int l = g_ui.lane - LANE_A; c->lane_param[l] = (uint8_t)((c->lane_param[l] + 1) % NPARAMS);
                song_unlock();
            }
            return;
        case ACT_DELETE:
            if (g_ui.lane >= LANE_A) { undo_push(0); song_lock(); memset(c->lane[g_ui.lane - LANE_A], LANE_EMPTY, MAX_STEPS); song_unlock(); ui_toast("Lane cleared"); }
            return;
        }
    }
    switch (a) {
    case ACT_UP: case ACT_DOWN: {
        int d = a == ACT_UP ? 1 : -1;
        g_ui.pitch = roll_move(c, d);
        if (held && n) { undo_push(210); song_lock(); n->pitch = (uint8_t)g_ui.pitch; song_unlock(); audition(c->track, n->pitch, n->vel); }
        break;
    }
    case ACT_LEFT: case ACT_RIGHT: {
        int d = a == ACT_RIGHT ? 1 : -1;
        if (held && n) {
            int nl = n->len + d * STEP_TICKS;
            if (nl >= STEP_TICKS && n->t + nl <= c->len) { undo_push(211); song_lock(); n->len = (uint16_t)nl; song_unlock(); g_ui.note_len = nl; }
            g_ui.step = clampi((n->t + n->len) / STEP_TICKS - 1, 0, steps - 1);
        } else g_ui.step = clampi(g_ui.step + d, 0, steps - 1);
        break;
    }
    case ACT_OK:
        if (!n) {
            if (c->nnotes >= MAX_NOTES) { ui_toast("Clip is full (%d notes)", MAX_NOTES); break; }
            int len = g_ui.note_len;
            if (len < STEP_TICKS) len = STEP_TICKS;
            if (g_ui.step * STEP_TICKS + len > c->len) len = c->len - g_ui.step * STEP_TICKS;
            if (len < STEP_TICKS) break;
            undo_push(0);
            song_lock();
            c->notes[c->nnotes++] = (Note){ (uint16_t)(g_ui.step * STEP_TICKS), (uint16_t)len, (uint8_t)g_ui.pitch, (uint8_t)clampi(g_ui.note_vel, 1, 127) };
            song_sort_notes(c);
            song_unlock();
            g_ui.note_len = len;                    /* next note repeats this length */
        } else { g_ui.note_len = n->len; g_ui.note_vel = n->vel; }
        audition(c->track, g_ui.pitch, 100);
        break;
    case ACT_BACK: case ACT_DELETE:
        if (n) { undo_push(0); song_lock(); c->notes[ni] = c->notes[--c->nnotes]; song_sort_notes(c); song_unlock(); }
        break;
    case ACT_MENU: audition(c->track, g_ui.pitch, 100); break;
    case ACT_ALT: g_ui.lane = (g_ui.lane + 1) % NLANEMODES; break;
    case ACT_NUDGE_LEFT: case ACT_NUDGE_RIGHT:
        if (n) {
            int nt = n->t + (a == ACT_NUDGE_RIGHT ? STEP_TICKS : -STEP_TICKS);
            if (nt >= 0 && nt + n->len <= c->len) { undo_push(220); song_lock(); n->t = (uint16_t)nt; song_sort_notes(c); song_unlock(); g_ui.step = nt / STEP_TICKS; }
        }
        break;
    case ACT_NUDGE_UP: case ACT_NUDGE_DOWN:               /* transpose the whole clip */
        undo_push(221); song_lock();
        for (int i = 0; i < c->nnotes; i++) c->notes[i].pitch = (uint8_t)clampi(c->notes[i].pitch + (a == ACT_NUDGE_UP ? 1 : -1), 0, 127);
        song_unlock();
        g_ui.pitch = clampi(g_ui.pitch + (a == ACT_NUDGE_UP ? 1 : -1), 0, 127);
        break;
    case ACT_COPY: {                                      /* copy the bar under the cursor */
        int b0 = g_ui.step / 16 * 16 * STEP_TICKS;
        g_note_clip_n = 0;
        for (int i = 0; i < c->nnotes; i++) if (c->notes[i].t >= b0 && c->notes[i].t < b0 + BAR_TICKS) { g_note_clip[g_note_clip_n] = c->notes[i]; g_note_clip[g_note_clip_n++].t -= b0; }
        ui_toast("Bar copied (%d notes)", g_note_clip_n);
        break;
    }
    case ACT_PASTE: {
        int b0 = g_ui.step / 16 * 16 * STEP_TICKS;
        undo_push(0); song_lock();
        for (int i = 0; i < g_note_clip_n && c->nnotes < MAX_NOTES; i++) {
            Note x = g_note_clip[i]; x.t += b0;
            if (x.t + x.len <= c->len && note_at(c, x.t / STEP_TICKS, x.pitch) < 0) c->notes[c->nnotes++] = x;
        }
        song_sort_notes(c); song_unlock();
        break;
    }
    case ACT_DUPLICATE:                                    /* double the clip: length x2, notes repeated */
        if (c->len * 2 > MAX_CLIP_BARS * BAR_TICKS || !clip_fits(c->track, c->start, c->len * 2, g_ui.clip)) { ui_toast("No room to double the clip"); break; }
        undo_push(0); song_lock();
        for (int i = 0, k = c->nnotes; i < k && c->nnotes < MAX_NOTES; i++) { Note x = c->notes[i]; x.t += c->len; c->notes[c->nnotes++] = x; }
        for (int l = 0; l < NLANES; l++) memcpy(c->lane[l] + c->len / STEP_TICKS, c->lane[l], c->len / STEP_TICKS);
        c->len *= 2; song_sort_notes(c); song_unlock();
        ui_toast("Clip doubled");
        break;
    case ACT_QUANTIZE: arrange_action(ACT_QUANTIZE); break;
    }
}
