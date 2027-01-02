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

/* Arrangement edits can shorten a clip without deleting its MIDI tail. Keep the
 * roll navigable through every retained note, even beyond the playable boundary. */
static int roll_extent_steps(const Clip *c) {
    return (clip_source_end(c) + STEP_TICKS - 1) / STEP_TICKS;
}

static void roll_slide_all(Clip *c, int direction) {
    if (!c->nnotes) return;
    int earliest = UINT16_MAX, latest_start = 0;
    for (int i = 0; i < c->nnotes; i++) {
        const Note *n = &c->notes[i];
        if (n->t < earliest) earliest = n->t;
        if (n->t > latest_start) latest_start = n->t;
    }
    int delta = direction * STEP_TICKS;
    if ((delta < 0 && earliest < -delta) || (delta > 0 && latest_start + delta > UINT16_MAX)) {
        ui_toast("Notes reached the clip data limit");
        return;
    }
    undo_push(222);
    song_lock();
    for (int i = 0; i < c->nnotes; i++) c->notes[i].t = (uint16_t)(c->notes[i].t + delta);
    song_sort_notes((Clip *)c);
    song_unlock();
    g_ui.step = clampi(g_ui.step + direction, 0, roll_extent_steps(c) - 1);
    ui_toast("All notes slid %s  \xC2\xB7  Arrangement bounds unchanged", direction < 0 ? "left" : "right");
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
        if (!clip_in_window(c, n->t)) continue;
        int next = clip_win_end(c);
        for (int k = i + 1; k < c->nnotes; k++) if (c->notes[k].t > n->t) { if (c->notes[k].t < next) next = c->notes[k].t; break; }
        n->len = (uint16_t)(next - n->t > 0 ? next - n->t : n->len);
    }
    song_unlock();
    ui_toast("Legato: every note lasts until the next");
}
/* CROP: keep exactly what the PLAY WINDOW plays and delete the retained notes and automation
 * outside it. The only edit that deletes them; one undo step. */
static void roll_crop(int ci) {
    Clip *c = &g_song.clip[ci];
    int w0 = c->region_start, w1 = clip_win_end(c), keep = 0, linked = c->link != 0;
    if (w0 == 0 && clip_source_end(c) <= w1) { ui_toast("Nothing to crop: the PLAY WINDOW holds the whole clip"); return; }
    undo_push(0);
    song_lock();
    int had = c->nnotes;
    for (int i = 0; i < had; i++) {
        Note n = c->notes[i];
        if (!clip_in_window(c, n.t)) continue;
        if (n.t + n.len > w1) n.len = (uint16_t)(w1 - n.t);
        n.t = (uint16_t)(n.t - w0);
        c->notes[keep++] = n;
    }
    c->nnotes = (uint16_t)keep;
    int s0 = w0 / STEP_TICKS, ns = (c->len + STEP_TICKS - 1) / STEP_TICKS;
    for (int l = 0; l < NLANES; l++)
        for (int k = 0; k < MAX_STEPS; k++) c->lane[l][k] = k < ns && k + s0 < MAX_STEPS ? c->lane[l][k + s0] : LANE_EMPTY;
    c->region_start = 0; c->source_len = c->len;
    c->link = 0;                                          /* the other copies may play what goes away here */
    song_unlock();
    g_ui.step = clampi(g_ui.step - s0, 0, ns - 1);
    g_ui.roll_scroll = 0;
    ui_toast("Cropped: %d notes removed%s  \xC2\xB7  undo: hold SELECT + Y", had - keep, linked ? ", clip unlinked" : "");
}

/* A is deferred until release, so a chord cannot also insert a note. */
static void roll_expression(Note *n, int a) {
    static int field = 5;
    static const char *const name[] = { "MICRO", "CHANCE", "RATCHET", "WHEN", "ACCENT", "SLIDE" };
    static const char *const when[] = { "ALWAYS", "FIRST", "AFTER FIRST", "ODD", "EVEN", "EVERY 4TH" };
    if (!n) { ui_toast("Place the cursor on a note"); return; }
    if (a == ACT_MENU) field = (field + 1) % 6;
    else {
        int d = a == ACT_ALT ? 1 : -1;
        undo_push(0);
        song_lock();
        switch (field) {
        case 0: n->micro = clampi(n->micro + d, -MICRO_LIMIT, MICRO_LIMIT); break;
        case 1: n->miss = clampi(n->miss - 5*d, 0, 100); break;
        case 2: n->repeats = clampi(n->repeats + d, 0, NOTE_HITS - 1); break;
        case 3: n->condition = clampi(n->condition + d, 0, NOTE_CONDITIONS - 1); break;
        case 4: n->accent = d > 0; break;
        case 5: n->slide = d > 0; break;
        }
        song_unlock();
    }
    char value[24];
    if (field == 0) snprintf(value, sizeof value, "%+d ticks", n->micro);
    else if (field == 1) snprintf(value, sizeof value, "%d%%", 100 - n->miss);
    else if (field == 2) snprintf(value, sizeof value, "x%d", 1 + n->repeats);
    else if (field == 3) snprintf(value, sizeof value, "%s", when[n->condition]);
    else snprintf(value, sizeof value, "%s", (field == 4 ? n->accent : n->slide) ? "ON" : "OFF");
    ui_toast("%s %s   A+Y next  B- X+", name[field], value);
}

static void roll_action(int a) {
    Clip *c = &g_song.clip[g_ui.clip];
    int steps = roll_extent_steps(c);
    if (g_ui.lane >= LANE_A && steps > MAX_STEPS) steps = MAX_STEPS;   /* lanes hold 16 bars of the source */
    if (a == ACT_SELECT_MODE) { roll_crop(g_ui.clip); return; }        /* SELECT + R2 */
    if (g_ui.lane >= LANE_A && g_ui.step >= steps && a != ACT_ALT) {
        g_ui.step = steps - 1;
        ui_toast("Automation lanes end at bar %d of the source", MAX_CLIP_BARS);
        return;
    }
    int held = ok_held();
    int ni = note_at(c, g_ui.step, g_ui.pitch);
    Note *n = ni >= 0 ? &c->notes[ni] : NULL;
    if (held && g_ui.lane == LANE_NOTES && (a == ACT_MENU || a == ACT_BACK || a == ACT_ALT)) {
        roll_expression(n, a); return;
    }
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
            if (nl >= STEP_TICKS && nl <= UINT16_MAX) { undo_push(211); song_lock(); n->len = (uint16_t)nl; song_unlock(); g_ui.note_len = nl; }
            g_ui.step = clampi((n->t + n->len) / STEP_TICKS - 1, 0, steps - 1);
        } else g_ui.step = clampi(g_ui.step + d, 0, steps - 1);
        break;
    }
    case ACT_OK:
        if (!n) {
            if (c->nnotes >= MAX_NOTES) { ui_toast("Clip is full (%d notes)", MAX_NOTES); break; }
            int start = g_ui.step * STEP_TICKS, len = g_ui.note_len;
            if (start > UINT16_MAX) break;
            if (len < STEP_TICKS) len = STEP_TICKS;
            undo_push(0);
            song_lock();
            c->notes[c->nnotes++] = (Note){ (uint16_t)start, (uint16_t)clampi(len, STEP_TICKS, UINT16_MAX), (uint8_t)g_ui.pitch, (uint8_t)clampi(g_ui.note_vel, 1, 127) };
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
        roll_slide_all(c, a == ACT_NUDGE_RIGHT ? 1 : -1);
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
        int room = clip_source_end(c) < UINT16_MAX ? clip_source_end(c) : UINT16_MAX;
        undo_push(0); song_lock();
        for (int i = 0; i < g_note_clip_n && c->nnotes < MAX_NOTES; i++) {
            Note x = g_note_clip[i];
            if (x.t + b0 + x.len > room) continue;
            x.t = (uint16_t)(x.t + b0);
            if (note_at(c, x.t / STEP_TICKS, x.pitch) < 0) c->notes[c->nnotes++] = x;
        }
        song_sort_notes(c); song_unlock();
        break;
    }
    case ACT_DUPLICATE:                                    /* double the clip: length x2, notes repeated */
        if (c->len * 2 > MAX_CLIP_BARS * BAR_TICKS || !clip_fits(c->track, c->start, c->len * 2, g_ui.clip)) { ui_toast("No room to double the clip"); break; }
        if (clip_source_end(c) + c->len > UINT16_MAX) { ui_toast("Notes reached the clip data limit"); break; }
        undo_push(0); song_lock();
        {
            int w1 = clip_win_end(c), L = c->len, src_end = clip_source_end(c), k = c->nnotes;
            for (int i = 0; i < k; i++) {
                Note *x = &c->notes[i];
                if (x->t >= w1) { x->t = (uint16_t)(x->t + L); continue; }   /* retained notes after the window make room */
                if (x->t < c->region_start) continue;
                if (x->t + x->len > w1) x->len = (uint16_t)(w1 - x->t);      /* as it sounded */
                if (c->nnotes < MAX_NOTES) { Note y = *x; y.t = (uint16_t)(y.t + L); c->notes[c->nnotes++] = y; }
            }
            int s1 = w1 / STEP_TICKS, ns = L / STEP_TICKS;
            for (int l = 0; l < NLANES; l++)
                for (int q = MAX_STEPS - 1; q >= s1; q--)                    /* from the end: opens the gap, then repeats the window */
                    c->lane[l][q] = c->lane[l][q - ns];
            c->source_len = src_end + L;
            c->len *= 2; song_sort_notes(c);
        }
        song_unlock();
        ui_toast("Clip doubled");
        break;
    case ACT_QUANTIZE: clip_quantise(g_ui.clip); break;   /* the open clip, wherever the ARRANGE cursor is */
    }
}
