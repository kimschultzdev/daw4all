/* daw4all -- Copyright (C) 2026 Kim Schultz
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Included by arrange.c. Marking leaves the cursor free to visit more clips.
 * Tap A on a mark to move the set with the D-pad; tap again to release it. */
extern int arrange_snap_ticks(void);

typedef struct {
    int ids[MAX_CLIPS], count, anchor;
    int32_t start, end;
} ArrGroup;

static void group_clear(void) {
    memset(g_ui.arr_group, 0, sizeof g_ui.arr_group);
    g_ui.arr_sel_clip = -1;
}

static void group_focus(int id) {
    const Clip *c = &g_song.clip[id];
    g_ui.clip = g_ui.arr_sel_clip = id;
    g_ui.track = c->track;
    arr_seek(c->start);
    if (g_ui.bar < g_ui.scroll_bar) g_ui.scroll_bar = g_ui.bar;
}

/* Validate the entire translation before touching the song. Moving clips
 * vacate their old positions together; copies must avoid the originals. */
static int group_fits(const ArrGroup *set, int dt, int dr, int copy) {
    for (int k = 0; k < set->count; k++) {
        const Clip *c = &g_song.clip[set->ids[k]];
        int track = c->track + dr;
        int64_t at = (int64_t)c->start + dt;
        if (track < 0 || track >= g_song.track_count || at < 0 || at >= 999 * BAR_TICKS || at + c->len > INT32_MAX) return 0;
        for (int j = 0; j < g_song.clip_top; j++) {
            const Clip *other = &g_song.clip[j];
            if (!other->used || other->track != track || (!copy && g_ui.arr_group[j])) continue;
            if (other->start < at + c->len && other->start + other->len > at) return 0;
        }
    }
    return 1;
}

static void group_move(const ArrGroup *set, int a) {
    int dt = (a == ACT_RIGHT) - (a == ACT_LEFT);
    int dr = (a == ACT_DOWN) - (a == ACT_UP);
    dt *= arrange_snap_ticks();
    if (!group_fits(set, dt, dr, 0)) { ui_toast("No room to move group"); return; }
    undo_named(0, "Move group");
    song_lock();
    for (int k = 0; k < set->count; k++) {
        Clip *c = &g_song.clip[set->ids[k]];
        c->start += dt;
        c->track = (uint8_t)(c->track + dr);
    }
    song_unlock();
    group_focus(set->anchor);
}

static void group_duplicate(const ArrGroup *set) {
    int slots[MAX_CLIPS], n = 0;
    int dt = set->end - set->start;
    if (!group_fits(set, dt, 0, 1)) { ui_toast("No room after group"); return; }
    for (int i = 0; i < MAX_CLIPS && n < set->count; i++)
        if (i >= g_song.clip_top || !g_song.clip[i].used) slots[n++] = i;
    if (n < set->count) { ui_toast("Not enough free clips"); return; }
    undo_named(0, "Duplicate group");
    song_lock();
    group_clear();
    int focus = slots[0];
    for (int k = 0; k < n; k++) {
        int id = slots[k];
        Clip *copy = &g_song.clip[id];
        *copy = g_song.clip[set->ids[k]];
        if (id >= g_song.clip_top) g_song.clip_top = (uint16_t)(id + 1);
        copy->start += dt;
        copy->link = 0;
        g_ui.arr_group[id] = 1;
        if (set->ids[k] == set->anchor) focus = id;
    }
    song_unlock();
    for (int k = 0; k < n; k++) audio_clip_render(slots[k]);
    group_focus(focus);
    ui_toast("Duplicated %d clips", n);
}

static void group_delete(const ArrGroup *set) {
    undo_named(0, "Delete group");
    song_lock();
    for (int k = 0; k < set->count; k++) g_song.clip[set->ids[k]].used = 0;
    song_unlock();
    for (int k = 0; k < set->count; k++) audio_clip_render(set->ids[k]);
    group_clear();
    arr_follow();
    ui_toast("Deleted %d clips", set->count);
}

static void group_transpose(const ArrGroup *set, int delta) {
    for (int k = 0; k < set->count; k++) if (clip_ice(set->ids[k])) return;
    undo_named(0, "Transpose group");
    song_lock();
    for (int k = 0; k < set->count; k++) {
        Clip *c = &g_song.clip[set->ids[k]];
        if (c->kind == CLIP_AUDIO) c->ed.semis = (int8_t)clampi(c->ed.semis + delta, -24, 24);
        else for (int j = 0; j < c->nnotes; j++)
            c->notes[j].pitch = (uint8_t)clampi(c->notes[j].pitch + delta, 0, 127);
    }
    song_unlock();
    for (int k = 0; k < set->count; k++)
        if (g_song.clip[set->ids[k]].kind == CLIP_AUDIO) audio_clip_render(set->ids[k]);
    ui_toast("%d clips: %+d semitone", set->count, delta);
}

/* Build the new MIDI source off-song. Only audible onsets and lane points
 * belong to the new window. Never silently lose an incompatible lane. */
static void group_join(const ArrGroup *set) {
    if (set->count < 2) { ui_toast("Mark at least two MIDI clips"); return; }
    int id = set->ids[0];
    Clip out = g_song.clip[id];
    out.start = set->start;
    out.len = out.source_len = set->end - set->start;
    if (out.len > MAX_CLIP_BARS * BAR_TICKS) { ui_toast("Join limit: %d bars", MAX_CLIP_BARS); return; }
    out.region_start = out.nnotes = out.link = 0;
    memset(out.lane, LANE_EMPTY, sizeof out.lane);
    int lanes[NLANES] = {0};
    for (int i = 0; i < g_song.clip_top; i++) {
        const Clip *c = &g_song.clip[i];
        if (!c->used) continue;
        if (!g_ui.arr_group[i]) {
            if (c->track == out.track && c->start < set->end && c->start + c->len > set->start) {
                ui_toast("Another clip is in the gap"); return;
            }
            continue;
        }
        if (c->kind != CLIP_MIDI || c->track != out.track) { ui_toast("Join MIDI clips on one channel"); return; }
        if (c->muted != out.muted) { ui_toast("Match clip mutes before joining"); return; }
        int offset = c->start - set->start - c->region_start;
        for (int j = 0; j < c->nnotes; j++) {
            Note note = c->notes[j];
            if (!clip_in_window(c, note.t)) continue;
            if (out.nnotes >= MAX_NOTES) { ui_toast("Join limit: %d notes", MAX_NOTES); return; }
            if (note.t + note.len > clip_win_end(c)) note.len = (uint16_t)(clip_win_end(c) - note.t);
            note.t = (uint16_t)(note.t + offset);
            out.notes[out.nnotes++] = note;
        }
        for (int l = 0; l < NLANES; l++) for (int j = 0; j < MAX_STEPS; j++) {
            int t = j * STEP_TICKS;
            if (c->lane[l][j] == LANE_EMPTY || !clip_in_window(c, t)) continue;
            if (offset % STEP_TICKS || (lanes[l] && out.lane_param[l] != c->lane_param[l])) {
                ui_toast("Incompatible automation lanes"); return;
            }
            lanes[l] = 1;
            out.lane_param[l] = c->lane_param[l];
            out.lane[l][(t + offset) / STEP_TICKS] = c->lane[l][j];
        }
    }
    song_sort_notes(&out);
    undo_named(0, "Consolidate clips");
    song_lock();
    g_song.clip[id] = out;
    for (int k = 1; k < set->count; k++) g_song.clip[set->ids[k]].used = 0;
    song_unlock();
    group_clear();
    group_focus(id);
    ui_toast("Joined %d MIDI clips", set->count);
}

static int group_action(int a, int ci, int held) {
    if (a == ACT_GROUP) {
        if (ci < 0) { ui_toast("Mark a clip under the cursor"); return 1; }
        g_ui.arr_group[ci] ^= 1;
        g_ui.arr_sel_clip = -1;
    }
    ArrGroup set = { .anchor = -1, .start = INT32_MAX };
    for (int i = 0; i < g_song.clip_top; i++) if (g_ui.arr_group[i]) {
        const Clip *c = &g_song.clip[i];
        if (!c->used) { g_ui.arr_group[i] = 0; continue; }
        set.ids[set.count++] = i;
        if (c->start < set.start) set.start = c->start;
        if (c->start + c->len > set.end) set.end = c->start + c->len;
        if (i == g_ui.arr_sel_clip) set.anchor = i;
    }
    if (a == ACT_GROUP) {
        if (set.count) ui_toast("%d marked  ·  A on mark: move", set.count);
        else ui_toast("Group cleared");
        return 1;
    }
    if (a == ACT_JOIN) { group_join(&set); return 1; }
    if (!set.count) return 0;
    /* Single-clip copy hands the cursor back to the paste workflow. */
    if (a == ACT_COPY && ci >= 0) { group_clear(); return 0; }
    if (a == ACT_DUPLICATE || (!held && a == ACT_MENU)) { group_duplicate(&set); return 1; }
    if (a == ACT_DELETE || (!held && a == ACT_BACK)) { group_delete(&set); return 1; }
    if (a == ACT_NUDGE_UP || a == ACT_NUDGE_DOWN) {
        group_transpose(&set, a == ACT_NUDGE_UP ? 1 : -1);
        return 1;
    }
    if (a == ACT_OK) {
        if (set.anchor >= 0) { group_clear(); ui_toast("Group released"); return 1; }
        if (ci >= 0 && g_ui.arr_group[ci]) {
            group_focus(ci); ui_toast("D-pad moves %d clips  ·  A releases", set.count); return 1;
        }
        group_clear();
        return 0;
    }
    if ((set.anchor >= 0 || held) && (a == ACT_LEFT || a == ACT_RIGHT || a == ACT_UP || a == ACT_DOWN)) {
        if (set.anchor < 0) set.anchor = ci >= 0 && g_ui.arr_group[ci] ? ci : set.ids[0];
        group_move(&set, a);
        return 1;
    }
    return 0;
}
