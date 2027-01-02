/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- ARRANGE ---------------------------------------------------------------------- */
static Clip g_clipboard; static int g_have_clip;
static Note g_note_clip[MAX_NOTES]; static int g_note_clip_n;

/* Fixed width and adaptive density are independent, so returning to fixed
 * restores exactly the division selected before entering adaptive mode. */
static int grid_index(void) {
    static const int by_zoom[] = {1, 1, 2, 2, 3, 4};
    return g_ui.grid_auto ? clampi(by_zoom[clampi(g_ui.zoom, 0, 5)] + g_ui.grid_bias, 0, 6) : g_ui.arr_snap;
}
const char *arrange_grid_name(void) {
    static const char *labels[][7] = {
        {"BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64"},
        {"1/1T", "1/2T", "1/4T", "1/8T", "1/16T", "1/32T", "1/64T"}
    };
    return labels[g_ui.grid_triplet][grid_index()];
}
int arrange_snap_ticks(void) {
    if (g_ui.grid_free) return 1;
    int ticks = BAR_TICKS >> grid_index();
    return g_ui.grid_triplet ? ticks * 2 / 3 : ticks;
}
static int arr_tick(void) { return g_ui.bar * BAR_TICKS + g_ui.arr_sub; }
static void arr_seek(int tick) {
    tick = clampi(tick, 0, 999 * BAR_TICKS - STEP_TICKS);
    g_ui.bar = tick / BAR_TICKS; g_ui.arr_sub = tick % BAR_TICKS;
}
static void arr_follow(void) {        /* the clip under the cursor is the one ROLL/CUT opens */
    int c = clip_at(g_ui.track, arr_tick());
    g_ui.clip = c;
}
static int warp_clip(int ci, char *msg, int n);
static int clip_fits(int track, int32_t start, int32_t len, int except) {
    if (start < 0 || len < STEP_TICKS || len > MAX_CLIP_BARS * BAR_TICKS) return 0;
    for (int i = 0; i < g_song.clip_top; i++) {
        const Clip *c = &g_song.clip[i];
        if (i != except && c->used && c->track == track && c->start < start + len && c->start + c->len > start) return 0;
    }
    return 1;
}
void track_clamp_ui(void) {
    /* A replacement song or undo can reuse the same clip slots. */
    memset(g_ui.arr_group, 0, sizeof g_ui.arr_group);
    if (g_song.track_count < 1) g_song.track_count = 1;
    if (g_song.track_count > MAX_TRACKS) g_song.track_count = MAX_TRACKS;
    if (g_ui.track < 0) g_ui.track = 0;
    if (g_ui.track >= g_song.track_count) g_ui.track = g_song.track_count - 1;
    if (g_ui.clip >= 0 && (!g_song.clip[g_ui.clip].used || g_song.clip[g_ui.clip].track >= g_song.track_count)) g_ui.clip = -1;
    if (g_ui.arr_sel_clip >= 0 && (g_ui.arr_sel_clip >= MAX_CLIPS || !g_song.clip[g_ui.arr_sel_clip].used || g_song.clip[g_ui.arr_sel_clip].track >= g_song.track_count)) g_ui.arr_sel_clip = -1;
    if (g_ui.mix_ch >= g_song.track_count && g_ui.mix_ch >= 0) g_ui.mix_ch = g_song.track_count - 1;
    int max_first = g_song.track_count > 1 ? g_song.track_count - 1 : 0;
    if (g_ui.track_scroll > max_first) g_ui.track_scroll = max_first;
    if (g_ui.track_scroll < 0) g_ui.track_scroll = 0;
    if (g_ui.mix_bank > g_song.track_count - 1) g_ui.mix_bank = (g_song.track_count - 1) / 8 * 8;
    if (g_ui.mix_bank < 0) g_ui.mix_bank = 0;
}

int arrange_preview(int *length) {
    if (!g_have_clip || !g_ui.arr_preview || g_ui.arr_env || g_ui.arr_chan) return 0;
    *length = g_clipboard.len;
    return clip_fits(g_ui.track, arr_tick(), *length, -1) ? 1 : -1;
}
void arrange_reset_cursor(void) {
    memset(g_ui.arr_group, 0, sizeof g_ui.arr_group);
    g_ui.arr_edge = g_ui.arr_preview = g_ui.arr_sub = g_have_clip = 0;
    g_ui.arr_sel_clip = -1;
}
static void arrange_zoom(int a, int held) {
    if (held) {
        int *z = &g_ui.zoom;
        *z = clampi(*z + (a == ACT_ZOOM_IN ? 1 : -1), 0, 5);
        return;
    }
    g_ui.track_zoom = clampi(g_ui.track_zoom + (a == ACT_ZOOM_IN ? 1 : -1), -1, 3);
    ui_toast("Channel height: %s", g_ui.track_zoom < 0 ? "fit" : g_ui.track_zoom == 0 ? "2 units" : g_ui.track_zoom == 1 ? "3 units" : g_ui.track_zoom == 2 ? "4 units" : "5 units");
}

/* ---- split at the playhead (1.25) ---------------------------------------------------------
 * hold A + L3 in ARRANGE: the selected channel's clip under the PLAYHEAD becomes two clips,
 * cut on the nearest 1/16. MIDI: notes after the cut move to the right half; a note across it
 * is shortened. Lanes follow their steps. Audio: the source is cut where the playhead hears it
 * (trim, pitch and stretch kept), with 3 ms fades at the cut so it does not click. A linked clip
 * is cut in every copy; the right halves become a linked group of their own. */
static void clip_dubs_move(Clip *c, int32_t by) { for (int k = 0; k < c->ndub; k++) c->dub[k].at -= by; }      /* the clip starts later: so much earlier do its takes */
static int clip_split_one(int ci, int32_t off, int new_link) {
    Clip *c = &g_song.clip[ci];
    if (off <= 0 || off >= c->len) return -1;
    int ni = clip_alloc(c->track, c->start + off, c->len - off, c->kind);
    if (ni < 0) return -1;
    Clip *d = &g_song.clip[ni];
    d->link = (uint8_t)new_link; d->muted = c->muted;
    d->sample = c->sample; d->ed = c->ed;
    d->ndub = c->ndub; for (int k = 0; k < c->ndub; k++) d->dub[k] = (Dub){ c->dub[k].at - off, c->dub[k].sample };
    memcpy(d->lane_param, c->lane_param, sizeof d->lane_param);
    int cut_t = c->region_start + off;                    /* cut in note and automation source time */
    int so = cut_t / STEP_TICKS;
    for (int k = 0; k < NLANES; k++)
        for (int i = 0; i < MAX_STEPS; i++) {
            d->lane[k][i] = i + so < MAX_STEPS ? c->lane[k][i + so] : LANE_EMPTY;
            if (i >= so) c->lane[k][i] = LANE_EMPTY;
        }
    if (c->kind == CLIP_MIDI) {
        int keep = 0;
        for (int i = 0; i < c->nnotes; i++) {
            Note n = c->notes[i];
            if (n.t >= cut_t) { n.t = (uint16_t)(n.t - cut_t); d->notes[d->nnotes++] = n; }
            else { if (n.t + n.len > cut_t) n.len = (uint16_t)(cut_t - n.t); c->notes[keep++] = n; }
        }
        c->nnotes = (uint16_t)keep;
        /* retained notes before the window stay with the left half, those after it go right */
        d->source_len = c->source_len - cut_t; d->source_len = clip_source_end(d);
        c->source_len = cut_t;
    } else {
        ClipCache *cc = &g_cache[ci];
        double spt = 60.0 * g_rate / ((g_song.bpm > 1 ? g_song.bpm : 120) * TPB);
        double f = cc->frames > 0 ? off * spt / cc->frames : 1;
        if (f >= 1) { d->used = 0; c->len = off; return -1; }   /* past the end of its audio: nothing to the right */
        float a0 = c->ed.start, a1 = c->ed.end, cut = c->ed.reverse ? a1 - (a1 - a0) * (float)f : a0 + (a1 - a0) * (float)f;
        int sf = c->sample >= 0 ? g_samples[c->sample].frames : 0;
        if (sf > 0 && !c->ed.semis && !c->ed.cents && fabsf(c->ed.stretch - 1) < 1e-3f)   /* plain audio: on a whole frame (+ half, so the trim's truncation finds it) */
            cut = (float)((floor(cut * (double)sf + 0.5) + 0.5) / sf);
        if (c->ed.reverse) { c->ed.start = cut; d->ed.end = cut; } else { c->ed.end = cut; d->ed.start = cut; }
        /* the stretch / pitch apply to each half the same way; the fades only at the outer ends */
        c->ed.fade_out = 0.003f; d->ed.fade_in = 0.003f;
    }
    c->len = off;
    return ni;
}
/* ---- quantise / humanise (1.25) ------------------------------------------------------------
 * SELECT + L2 advances the saved preset. Only undo grouping expires after two seconds. */
static const char *QMODE[] = { "1/16", "1/16 at 50 %", "1/8", "1/32", "1/16 TRIPLET", "HUMANISE  (timing +-10 ms, velocity +-12)", "OFF" };
enum { NQMODE = sizeof QMODE / sizeof QMODE[0] };
static void clip_quantise(int ci) {
    Clip *c = &g_song.clip[ci];
    double now = now_seconds();
    song_lock();
    int mode = 0, count = 0;
    for (int i = 0; i < c->nnotes; i++) {
        const Note *n = &c->notes[i];
        if (!clip_in_window(c, n->t)) continue;
        count++;
        if (n->q.mode && n->q.mode < NQMODE) mode = n->q.mode;
    }
    if (!count) { song_unlock(); ui_toast("No notes in play window"); return; }

    /* Compare the last result only for undo grouping. Never replay it into a song. */
    static Clip last;
    static int last_ci = -1, steps;
    static double last_t;
    if (ci != last_ci || now - last_t >= 2.0 || steps != undo_steps(0) ||
        undo_steps(1) || memcmp(c, &last, sizeof last)) undo_push(0);
    static const int GRID[] = { STEP_TICKS, STEP_TICKS, STEP_TICKS * 2, STEP_TICKS / 2, TPB / 6, 0, 0 };
    int g = GRID[mode], strength = mode == 1 ? 50 : 100;
    double spt_ms = 60000.0 / ((g_song.bpm > 1 ? g_song.bpm : 120) * TPB);   /* ms per tick */
    int jit = (int)(10 / spt_ms + 0.5); if (jit < 1) jit = 1;
    uint32_t rng = 0x9E3779B9u ^ (uint32_t)ci * 2654435761u;
    for (int i = 0; i < c->nnotes; i++) {
        Note *n = &c->notes[i];
        if (!clip_in_window(c, n->t)) continue;           /* retained notes stay as they are */
        /* An edit since the last pass replaces just that field's baseline. Pitch is never owned. */
        if (n->q.mode) {
            if (n->t == n->q.applied_t && clip_in_window(c, n->q.t)) n->t = n->q.t;
            if (n->len == n->q.applied_len) n->len = n->q.len;
            if (n->vel == n->q.applied_vel) n->vel = n->q.vel;
        }
        if (mode == NQMODE - 1) { memset(&n->q, 0, sizeof n->q); continue; }
        n->q.mode = (uint8_t)(mode + 1);
        n->q.t = n->t; n->q.len = n->len; n->q.vel = n->vel;
        int t = n->t - c->region_start;
        if (g) { int q = (t + g / 2) / g * g; t += (q - t) * strength / 100; if (n->len < g / 2) n->len = (uint16_t)(g / 2 > 1 ? g / 2 : 1); }
        else {
            rng = rng * 1664525u + 1013904223u; t += (int)(rng >> 24) % (2 * jit + 1) - jit;
            rng = rng * 1664525u + 1013904223u; n->vel = (uint8_t)clampi(n->vel + (int)(rng >> 24) % 25 - 12, 1, 127);
        }
        n->t = (uint16_t)(clampi(t, 0, c->len - 1) + c->region_start);
        n->q.applied_t = n->t; n->q.applied_len = n->len; n->q.applied_vel = n->vel;
    }
    song_sort_notes(c);
    last = *c; last_ci = ci; last_t = now; steps = undo_steps(0);
    song_unlock();
    g_ui.dirty = 1;
    if (mode == NQMODE - 1) ui_toast("Quantise OFF  ·  original notes restored");
    else ui_toast("%s %s  ·  SELECT + L2 again: next", mode == NQMODE - 2 ? "" : "Quantised to", QMODE[mode]);
}
/* ---- duplicate a bar range (1.25) --------------------------------------------------------
 * In LOOP EDIT, Y (or SELECT + A) copies every channel's bars inside the loop band and inserts the
 * copy right after it: what came later moves right by the band's length, with its automation and
 * markers. A clip across an edge of the band is cut there first. Copies of linked clips stay in
 * their group. The loop band moves onto the copy, ready to duplicate again. */
static void env_insert(Envelope *e, int32_t a, int32_t b) {       /* copy [a,b) to b, the rest moves right */
    int32_t L = b - a;
    EnvPoint out[ENV_POINTS]; int n = 0;
    for (int i = 0; i < e->n && n < ENV_POINTS; i++) if (e->pt[i].t < b) out[n++] = e->pt[i];
    for (int i = 0; i < e->n && n < ENV_POINTS; i++) if (e->pt[i].t >= a && e->pt[i].t < b) { out[n] = e->pt[i]; out[n++].t += L; }
    for (int i = 0; i < e->n && n < ENV_POINTS; i++) if (e->pt[i].t >= b) { out[n] = e->pt[i]; out[n++].t += L; }
    memcpy(e->pt, out, sizeof(EnvPoint) * n); e->n = (uint8_t)n;
}
static int range_duplicate(void) {
    Song *s = &g_song;
    int32_t a = s->loop_start, L = s->loop_len, b = a + L;
    if (L <= 0) return 0;
    int used = 0, in = 0;
    for (int i = 0; i < g_song.clip_top; i++) if (s->clip[i].used) { used++; if (s->clip[i].start < b && s->clip[i].start + s->clip[i].len > a) in++; }
    for (int i = 0; i < g_song.clip_top; i++) {          /* a frozen clip cannot be cut at the band's edge */
        const Clip *c = &s->clip[i];
        if (c->used && c->frozen && ((c->start < a && c->start + c->len > a) || (c->start < b && c->start + c->len > b)) && clip_ice(i)) return 0;
    }
    if (used + in * 2 + 8 > MAX_CLIPS) { ui_toast("Not enough room for more clips"); return 0; }
    undo_push(0);
    song_lock();
    for (int pass = 0; pass < 2; pass++)                 /* cut at the band's edges (a new right half may sit lower) */
    for (int i = 0; i < g_song.clip_top; i++) {
        Clip *c = &s->clip[i];
        if (!c->used) continue;
        for (int k = 0; k < 2; k++) {
            int32_t e = k ? b : a;
            if (c->start < e && c->start + c->len > e) { int ni = clip_split_one(i, e - c->start, 0); if (ni >= 0) { c->link = 0; } }
        }
    }
    int src[MAX_CLIPS], ns = 0;
    for (int i = 0; i < g_song.clip_top; i++) {
        Clip *c = &s->clip[i];
        if (!c->used) continue;
        if (c->start >= b) c->start += L;                 /* later material moves right */
        else if (c->start >= a) src[ns++] = i;
    }
    int made[MAX_CLIPS], nm = 0;
    for (int k = 0; k < ns; k++) {
        Clip *c = &s->clip[src[k]];
        int n = clip_alloc(c->track, c->start + L, c->len, c->kind);
        if (n < 0) break;
        s->clip[n] = *c; s->clip[n].start = c->start + L; made[nm++] = n;
    }
    for (int t = 0; t < MAX_TRACKS; t++) env_insert(&s->tr[t].env, a, b);
    env_insert(&s->menv, a, b);
    int m0 = s->mark_n;                                   /* markers: later ones move, inside ones are copied */
    for (int m = 0; m < m0; m++) if (s->mark_t[m] >= b) s->mark_t[m] += L;
    for (int m = 0; m < m0 && s->mark_n < MAX_MARKS; m++)
        if (s->mark_t[m] >= a && s->mark_t[m] < b) { s->mark_t[s->mark_n] = s->mark_t[m] + L; s->mark_name[s->mark_n++] = s->mark_name[m]; }
    for (int i = 1; i < s->mark_n; i++)                   /* keep them sorted */
        for (int j = i; j > 0 && s->mark_t[j - 1] > s->mark_t[j]; j--) {
            int32_t tt = s->mark_t[j]; s->mark_t[j] = s->mark_t[j - 1]; s->mark_t[j - 1] = tt;
            uint8_t nn = s->mark_name[j]; s->mark_name[j] = s->mark_name[j - 1]; s->mark_name[j - 1] = nn;
        }
    s->loop_start = b;
    song_unlock();
    for (int k = 0; k < nm; k++) audio_clip_render(made[k]);
    for (int i = 0; i < g_song.clip_top; i++) if (s->clip[i].used && s->clip[i].kind != CLIP_MIDI) audio_clip_render(i);
    g_ui.dirty = 1;
    ui_toast("Bars %d-%d copied to %d-%d (%d clips)", a / BAR_TICKS + 1, b / BAR_TICKS, b / BAR_TICKS + 1, (b + L) / BAR_TICKS, nm);
    return 1;
}
/* 1.25 song markers. Hold A + R3 in ARRANGE: on a bar with no marker, add one (named after the
 * marker before it: INTRO, VERSE, PRE, CHORUS ...); on a marker, the next name; after END it goes. */
static void marker_at_playhead(void) {
    int32_t t = (int32_t)floor(play_tick() / BAR_TICKS + 1e-6) * BAR_TICKS;
    undo_push(0);
    song_lock();
    Song *s = &g_song;
    int at = -1, before = -1;
    for (int m = 0; m < s->mark_n; m++) { if (s->mark_t[m] == t) at = m; else if (s->mark_t[m] < t) before = m; }
    if (at >= 0 && s->mark_name[at] + 1 >= NMARKNAME) {                /* past END: remove */
        for (int m = at; m + 1 < s->mark_n; m++) { s->mark_t[m] = s->mark_t[m + 1]; s->mark_name[m] = s->mark_name[m + 1]; }
        s->mark_n--;
        song_unlock();
        ui_toast("Marker removed (bar %d)", t / BAR_TICKS + 1);
        return;
    }
    if (at >= 0) s->mark_name[at]++;
    else if (s->mark_n >= MAX_MARKS) { song_unlock(); ui_toast("%d markers is the most", MAX_MARKS); return; }
    else {
        int name = before < 0 ? 0 : (s->mark_name[before] + 1) % (NMARKNAME - 1);
        at = s->mark_n++;
        while (at > 0 && s->mark_t[at - 1] > t) { s->mark_t[at] = s->mark_t[at - 1]; s->mark_name[at] = s->mark_name[at - 1]; at--; }
        s->mark_t[at] = t; s->mark_name[at] = (uint8_t)name;
    }
    int nm = s->mark_name[at];
    song_unlock();
    g_ui.dirty = 1;
    ui_toast("Marker %s at bar %d  \xC2\xB7  hold A + R3 again renames", MARK_NAME[nm], t / BAR_TICKS + 1);
}
/* START + LEFT / RIGHT: with markers, the previous / next marker (and bar 1 / the song end) */
int marker_jump(int dir, double *to) {
    const Song *s = &g_song;
    if (!s->mark_n) return 0;
    double now = play_tick(), best = dir > 0 ? -1 : 0;
    for (int m = 0; m < s->mark_n; m++) {
        double t = s->mark_t[m];
        if (dir > 0 && t > now + 1 && (best < 0 || t < best)) best = t;
        if (dir < 0 && t < now - BAR_TICKS / 8.0 && t > best) best = t;   /* a short grace: twice goes back one more */
    }
    if (best < 0) return 0;
    *to = best;
    return 1;
}
static void clip_split_playhead(int selected_only) {
    int t = g_ui.track;
    int32_t ph = (int32_t)(atomic_load(&g_play.tick_x1000) / 1000);
    int ci = selected_only ? g_ui.arr_sel_clip : clip_at(t, ph);
    if (ci < 0 || ci >= MAX_CLIPS || !g_song.clip[ci].used) {
        ui_toast(selected_only ? "Split: select a clip first" : "Split: no clip under the playhead on %s", g_song.tr[t].name); return;
    }
    if (clip_ice(ci)) return;
    Clip *c = &g_song.clip[ci];
    t = c->track;
    if (ph < c->start || ph >= c->start + c->len) { ui_toast("Split: playhead is outside the selected clip"); return; }
    int32_t off = (ph - c->start + STEP_TICKS / 2) / STEP_TICKS * STEP_TICKS;
    if (off <= 0 || off >= c->len) { ui_toast("Split: the playhead is at the clip's edge"); return; }
    int g = c->link, ng = 0, cnt = 0;
    /* copies that play another window of the shared notes cannot take the same cut: this one leaves the group */
    if (g) for (int i = 0; i < g_song.clip_top; i++) {
        const Clip *o = &g_song.clip[i];
        if (o->used && o->link == g && (o->region_start != c->region_start || o->len != c->len)) { g = 0; break; }
    }
    int leave = c->link && !g;
    if (g) { for (int i = 0; i < g_song.clip_top; i++) cnt += g_song.clip[i].used && g_song.clip[i].link == g; if (cnt > 1) ng = link_new_id(); }
    undo_named(0, "Split clip");
    if (c->kind == CLIP_AUDIO) audio_clip_render(ci);
    song_lock();
    if (leave) c->link = 0;
    int ni = -1, n = 0;
    if (g && cnt > 1) {
        int list[MAX_CLIPS], m = 0;
        for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].link == g) list[m++] = i;
        for (int k = 0; k < m; k++) { int r = clip_split_one(list[k], off, ng); if (r >= 0) n++; if (list[k] == ci) ni = r; }
    } else { ni = clip_split_one(ci, off, 0); n = ni >= 0; if (g && ni >= 0) g_song.clip[ni].link = 0; }
    song_unlock();
    if (c->kind == CLIP_AUDIO) { audio_clip_render(ci); if (ni >= 0) audio_clip_render(ni); }
    if (ni < 0 && !n) { ui_toast(c->kind == CLIP_AUDIO ? "Split: the audio ends before the playhead (clip shortened)" : "Split: no more clips (%d)", MAX_CLIPS); return; }
    g_ui.clip = ni >= 0 ? ni : ci;
    int bar = (c->start + off) / BAR_TICKS + 1, beat = (c->start + off) % BAR_TICKS / TPB + 1;
    if (n > 1) ui_toast("Split at %d.%d: %d linked copies cut (the right halves are linked together)", bar, beat, n);
    else ui_toast("Split at %d.%d  \xC2\xB7  undo: hold SELECT + Y", bar, beat);
}

/* Map timeline ticks back through CUT, including repitch, key lock and
 * stretch. Use the actual rendered duration, not the (possibly padded or
 * shortened) Arrange rectangle. Negative offsets reveal earlier audio. */
static int audio_window(int ci, int left, int right, AudioEdit *out) {
    const Clip *c = &g_song.clip[ci];
    int frames = g_cache[ci].frames;
    if (c->sample < 0 || c->sample >= MAX_SAMPLES || frames <= 0) return 0;
    int total = g_samples[c->sample].frames;
    int lo = (int)(c->ed.start * total), hi = (int)(c->ed.end * total);
    double per_tick = (hi - lo) * (60.0 * g_rate / (g_song.bpm * TPB)) / frames;
    double start_frame = round(left * per_tick);
    if (start_frame >= hi - lo || start_frame < -total) return 0;
    int first = (int)start_frame;
    int last = right < 0 ? hi - lo : (int)fmin(hi - lo, round(right * per_tick));
    int a = c->ed.reverse ? hi - last : lo + first;
    int b = c->ed.reverse ? hi - first : lo + last;
    if (a < 0 || b > total || b - a < 16) return 0;
    /* The renderer truncates normalized positions; aim inside the frame. */
    if (a != lo) out->start = a ? (float)((a + 0.5) / total) : 0;
    if (b != hi) out->end = b == total ? 1 : (float)((b + 0.5) / total);
    return 1;
}

static void clip_crop_to_loop(int ci) {
    if (ci < 0 || ci >= MAX_CLIPS || !g_song.clip[ci].used) { ui_toast("Crop: select a clip first"); return; }
    if (clip_ice(ci)) return;
    Clip *c = &g_song.clip[ci];
    int32_t loop0 = g_song.loop_start, loop1 = loop0 + g_song.loop_len;
    int32_t start = c->start > loop0 ? c->start : loop0;
    int32_t end = c->start + c->len < loop1 ? c->start + c->len : loop1;
    if (start >= end) { ui_toast("Crop: selected clip does not overlap the loop"); return; }
    if (start == c->start && end == c->start + c->len) { ui_toast("Nothing to crop: clip is inside the loop"); return; }

    int32_t source0 = c->region_start + start - c->start;
    int32_t source1 = source0 + end - start;
    AudioEdit ed = c->ed;
    if (c->kind == CLIP_AUDIO && !audio_window(ci, start - c->start, end - c->start, &ed)) {
        ui_toast("Crop: no audio in loop"); return;
    }
    undo_named(0, "Crop to loop");
    song_lock();
    if (c->kind == CLIP_MIDI) {
        int keep = 0;
        for (int i = 0; i < c->nnotes; i++) {
            Note n = c->notes[i];
            int32_t ne = (int32_t)n.t + n.len;
            if (ne <= source0 || n.t >= source1) continue;
            if (n.t < source0) { n.len = (uint16_t)(ne - source0); n.t = (uint16_t)source0; }
            if ((int32_t)n.t + n.len > source1) n.len = (uint16_t)(source1 - n.t);
            n.t = (uint16_t)(n.t - source0);
            c->notes[keep++] = n;
        }
        c->nnotes = (uint16_t)keep;
    } else {
        c->ed = ed; clip_dubs_move(c, start - c->start);
    }
    int shift = source0 / STEP_TICKS, steps = (end - start + STEP_TICKS - 1) / STEP_TICKS;
    for (int lane = 0; lane < NLANES; lane++) {
        for (int i = 0; i < MAX_STEPS; i++)
            c->lane[lane][i] = i < steps && i + shift < MAX_STEPS ? c->lane[lane][i + shift] : LANE_EMPTY;
    }
    c->region_start = 0;
    c->source_len = end - start;
    c->start = start;
    c->len = end - start;
    c->link = 0;
    song_unlock();
    if (c->kind == CLIP_AUDIO) audio_clip_render(ci);
    g_ui.clip = ci; g_ui.track = c->track; arr_seek(start);
    ui_toast("Cropped to loop  ·  undo: hold SELECT + Y");
}

/* Edge mode takes priority over moving the selection. Keep notes and lanes
 * in source time; only the explicit crop operation discards hidden data. */
static void arrange_edge(int a, int cursor) {
    int ci = g_ui.arr_sel_clip >= 0 ? g_ui.arr_sel_clip : cursor;
    if (ci < 0 || ci >= MAX_CLIPS || !g_song.clip[ci].used) {
        g_ui.arr_edge = ACT_NONE; ui_toast("Select a clip first"); return;
    }
    if (clip_ice(ci)) { g_ui.arr_edge = ACT_NONE; return; }
    Clip *c = &g_song.clip[ci];
    if (a == ACT_TRIM_LEFT || a == ACT_TRIM_RIGHT || a == ACT_FADE_IN || a == ACT_FADE_OUT) {
        if ((a == ACT_FADE_IN || a == ACT_FADE_OUT) && c->kind != CLIP_AUDIO) {
            ui_toast("Fades require an audio clip"); return;
        }
        g_ui.arr_edge = a; g_ui.arr_sel_clip = g_ui.clip = ci;
        g_ui.track = c->track; arr_seek(c->start);
    } else if (a == ACT_OK || a == ACT_BACK) {
        g_ui.arr_edge = ACT_NONE; ui_toast("Clip edit done"); return;
    } else if (a != ACT_LEFT && a != ACT_RIGHT) return;

    int mode = g_ui.arr_edge, d = a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : 0;
    if (mode == ACT_FADE_IN || mode == ACT_FADE_OUT) {
        if (c->kind != CLIP_AUDIO) { g_ui.arr_edge = ACT_NONE; return; }
        int in = mode == ACT_FADE_IN;
        float *fade = in ? &c->ed.fade_in : &c->ed.fade_out;
        int ms = (int)roundf(*fade * 1000);
        int next = clampi(ms + d * 10, 0, 10000);
        if (d && next != ms) {
            undo_named(21000 + ci * 2 + in, in ? "Fade in" : "Fade out");
            song_lock(); *fade = next / 1000.f; song_unlock();
            audio_clip_render(ci);
        }
        ui_toast("Fade %s: %d ms  LEFT/RIGHT  A/B done", in ? "in" : "out", next);
        return;
    }
    int left = mode == ACT_TRIM_LEFT;
    if (d) {
        int delta = d * STEP_TICKS;
        int start = c->start + (left ? delta : 0);
        int len = c->len + (left ? -delta : delta);
        int offset = c->region_start + (left ? delta : 0);
        int extent = clip_source_end(c);
        if (offset < 0 || offset + len > extent || !clip_fits(c->track, start, len, ci)) {
            ui_toast("Trim limit"); return;
        }
        /* The audio engine already stops at len. Keep the full right tail
         * for re-extension, and move only the heard start through CUT. */
        AudioEdit ed = c->ed;
        if (left && c->kind == CLIP_AUDIO && !audio_window(ci, delta, -1, &ed)) {
            ui_toast("Audio trim limit"); return;
        }
        undo_named(20000 + ci * 2 + left, left ? "Trim left" : "Trim right");
        song_lock();
        c->source_len = extent; c->start = start; c->len = len; c->region_start = offset;
        c->ed = ed; if (left) clip_dubs_move(c, delta);
        song_unlock();
        if (c->kind == CLIP_AUDIO) audio_clip_render(ci);
        arr_seek(start);
    }
    ui_toast("Trim %s: %d steps  LEFT/RIGHT  A/B done", left ? "left" : "right", c->len / STEP_TICKS);
}

#include "group.c"

static void arrange_action(int a) {
    if (g_ui.arr_env) { env_action(a); return; }
    int t = g_ui.track, n = g_song.track_count;
    if (a == ACT_SNAP) {
        g_ui.arr_snap = g_ui.arr_snap < 2 ? 2 : g_ui.arr_snap < 4 ? g_ui.arr_snap + 1 : 0;
        g_ui.grid_auto = g_ui.grid_triplet = g_ui.grid_free = 0;
        ui_toast("Snap: %s", arrange_grid_name()); return;
    }
    if (a == ACT_FOLLOW) {
        g_ui.arr_follow_play ^= 1;
        ui_toast("Follow playhead: %s", g_ui.arr_follow_play ? "ON" : "OFF"); return;
    }
    if (g_ui.arr_preview && a == ACT_BACK) { g_ui.arr_preview = 0; ui_toast("Paste cancelled"); return; }
    if (a != ACT_LEFT && a != ACT_RIGHT && a != ACT_UP && a != ACT_DOWN && a != ACT_PASTE) g_ui.arr_preview = 0;
    int ci = clip_at(t, arr_tick());
    Clip *c = ci >= 0 ? &g_song.clip[ci] : NULL;
    int held = ok_held();
    if (g_ui.arr_loop) {                               /* LOOP EDIT: visible band, direct nudges */
        if (a == ACT_BACK || a == ACT_SELECT_MODE) { g_ui.arr_loop = 0; ui_toast("Loop edit done"); return; }
        if (a == ACT_OK) { song_lock(); g_song.loop_on ^= 1; song_unlock(); ui_toast("Loop %s", g_song.loop_on ? "on" : "off"); return; }
        if (a == ACT_MENU || a == ACT_DUPLICATE) { range_duplicate(); return; }
        int d = a == ACT_RIGHT ? BAR_TICKS : a == ACT_LEFT ? -BAR_TICKS : 0;
        int dl = a == ACT_UP ? BAR_TICKS : a == ACT_DOWN ? -BAR_TICKS : 0;
        if (!d && !dl) return;
        undo_push(950 + (d ? 1 : 2));
        song_lock();
        if (d) { g_song.loop_start += d; if (g_song.loop_start < 0) g_song.loop_start = 0; }
        if (dl) { g_song.loop_len += dl; if (g_song.loop_len < BAR_TICKS) g_song.loop_len = BAR_TICKS; if (g_song.loop_len > 256 * BAR_TICKS) g_song.loop_len = 256 * BAR_TICKS; }
        g_song.loop_on = 1;
        song_unlock();
        ui_toast("Loop %d-%d  (%d bars)", g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len) / BAR_TICKS, g_song.loop_len / BAR_TICKS);
        return;
    }
    if (g_ui.arr_chan) {
        switch (a) {
        case ACT_UP: case ACT_DOWN:
            g_ui.track = clampi(t + (a == ACT_DOWN ? 1 : -1), 0, n - 1);
            return;
        case ACT_LEFT: return;
        case ACT_RIGHT: g_ui.arr_chan = 0; return;
        case ACT_OK:
            arm_toggle(t);                         /* A on the channel header arms it */
            return;
        case ACT_BACK: case ACT_DELETE:
            if (n <= 1) { ui_toast("Keep at least one channel"); return; }
            undo_push(0);
            if (song_delete_track(t) == 0) {
                track_clamp_ui();
                ui_toast("Channel deleted (%s, undo: hold SELECT + Y)", g_song.tr[t < n - 1 ? t : n - 2].name);
            }
            return;
        case ACT_ALT:
            if (held) { automation_add(t); return; }
            undo_push(0);
            {
                int nt = song_add_track();
                if (nt >= 0) { g_ui.track = nt; g_ui.arr_chan = 1; ui_toast("Channel %s added", g_song.tr[nt].name); }
                else ui_toast("Channel limit is %d", MAX_TRACKS);
            }
            return;
        case ACT_MENU: case ACT_DUPLICATE:
            undo_push(0);
            {
                int nt = song_duplicate_track(t);
                if (nt >= 0) { g_ui.track = nt; g_ui.arr_chan = 1; ui_toast("Channel duplicated: %s", g_song.tr[nt].name); }
                else ui_toast("Channel limit is %d", MAX_TRACKS);
            }
            return;
        case ACT_NUDGE_UP: case ACT_NUDGE_DOWN: {
            int nt = song_move_track(t, a == ACT_NUDGE_UP ? -1 : 1);
            if (nt != t) { g_ui.track = nt; g_ui.dirty = 1; }
            return;
        }
        default: return;
        }
    }
    if (g_ui.arr_edge || a == ACT_TRIM_LEFT || a == ACT_TRIM_RIGHT || a == ACT_FADE_IN || a == ACT_FADE_OUT) {
        arrange_edge(a, ci); return;
    }
    if (a == ACT_CLIP_MUTE) {
        if (!c) { ui_toast("No clip here"); return; }
        undo_push(0);
        song_lock(); c->muted ^= 1; song_unlock();
        ui_toast(c->muted ? "Clip muted" : "Clip unmuted");
        return;
    }
    if (group_action(a, ci, held)) return;
    if (!held && g_ui.arr_sel_clip >= 0) {
        int si = g_ui.arr_sel_clip;
        Clip *sc = si < MAX_CLIPS && g_song.clip[si].used ? &g_song.clip[si] : NULL;
        if (!sc) { g_ui.arr_sel_clip = -1; }
        else if (a == ACT_LEFT || a == ACT_RIGHT || a == ACT_UP || a == ACT_DOWN) {
            int32_t ns = sc->start;
            int nt = sc->track;
            if (a == ACT_LEFT || a == ACT_RIGHT) ns += (a == ACT_RIGHT ? 1 : -1) * arrange_snap_ticks();
            else nt = clampi((int)sc->track + (a == ACT_DOWN ? 1 : -1), 0, n - 1);
            if (clip_fits(nt, ns, sc->len, si)) {
                undo_push(120 + a);
                song_lock(); sc->start = ns; sc->track = (uint8_t)nt; song_unlock();
                g_ui.track = nt; arr_seek(ns);
            }
            arr_follow();
            return;
        }
    }
    switch (a) {
    case ACT_UP: case ACT_DOWN:
        if (held && c) {                                  /* move the clip to another track */
            int nt = clampi(t + (a == ACT_DOWN ? 1 : -1), 0, n - 1);
            if (nt != t && clip_fits(nt, c->start, c->len, ci)) { undo_push(100 + a); song_lock(); c->track = (uint8_t)nt; song_unlock(); g_ui.track = nt; }
        } else g_ui.track = clampi(t + (a == ACT_DOWN ? 1 : -1), 0, n - 1);
        arr_follow(); break;
    case ACT_LEFT: case ACT_RIGHT: {
        int d = a == ACT_RIGHT ? 1 : -1;
        if (held && c && clip_ice(ci)) return;
        if (held && c) {                                  /* resize the clip by a bar */
            int32_t nl = c->len + d * BAR_TICKS;
            if (nl >= BAR_TICKS && clip_fits(t, c->start, nl, ci)) {
                undo_push(110); song_lock();
                c->len = nl;
                c->source_len = clip_source_end(c);
                song_unlock();
            }
            g_ui.bar = clampi((c->start + c->len) / BAR_TICKS - 1, 0, 998);
        } else {
            if (a == ACT_LEFT && arr_tick() == 0) { g_ui.arr_chan = 1; return; }
            int tick = arr_tick(), step = arrange_snap_ticks();
            arr_seek(d > 0 ? (tick / step + 1) * step : (tick - 1) / step * step);
        }
        arr_follow(); break;
    }
    case ACT_OK:
        if (!c) {
            if (!clip_fits(t, arr_tick(), BAR_TICKS, -1)) { ui_toast("Not enough room for a bar"); break; }
            undo_push(0);
            song_lock();
            int n = clip_alloc(t, arr_tick(), BAR_TICKS, CLIP_MIDI);
            song_unlock();
            if (n < 0) { ui_toast("No more clips (%d)", MAX_CLIPS); break; }
            g_ui.clip = n;
        } else {
            g_ui.clip = ci;
            g_ui.arr_sel_clip = g_ui.arr_sel_clip == ci ? -1 : ci;
            ui_toast(g_ui.arr_sel_clip == ci ? "Clip selected -- D-pad moves it" : "Clip unselected");
        }
        break;
    case ACT_BACK: case ACT_DELETE:
        if (c && held && a == ACT_BACK) {                 /* hold A + B: unlink (the clip keeps its notes) */
            if (c->link) { undo_push(0); song_lock(); c->link = 0; song_unlock(); ui_toast("Clip unlinked: its own notes from now on"); }
            else ui_toast("Not a linked clip (hold A + Y makes a linked copy)");
            break;
        }
        if (c) { undo_push(0); song_lock(); c->used = 0; song_unlock(); audio_clip_render(ci); if (g_ui.clip == ci) g_ui.clip = -1; if (g_ui.arr_sel_clip == ci) g_ui.arr_sel_clip = -1; }
        break;
    case ACT_MENU: case ACT_DUPLICATE:                    /* copy right after itself; hold A + Y: a linked copy */
        if (c) {
            int linked = held && a == ACT_MENU;
            if (linked && c->kind != CLIP_MIDI) { ui_toast("Only MIDI clips can be linked"); break; }
            int32_t at = c->start + c->len;
            if (!clip_fits(t, at, c->len, -1)) { ui_toast("No room after the clip"); break; }
            int g = linked ? (c->link ? c->link : link_new_id()) : 0;
            if (linked && !g) { ui_toast("Too many link groups"); break; }
            undo_push(0);
            song_lock();
            int n = clip_alloc(t, at, c->len, c->kind);
            if (n < 0) { song_unlock(); break; }
            if (linked) c->link = (uint8_t)g;
            g_song.clip[n] = *c; g_song.clip[n].start = at; g_song.clip[n].link = (uint8_t)g; song_unlock();
            audio_clip_render(n);
            arr_seek(at); g_ui.clip = n;
            if (linked) ui_toast("Linked copy (L%d): edit one and every copy changes  Â·  hold A + B unlinks", g);
        }
        break;
    case ACT_ALT:
        if (held) { env_open(t); break; }                 /* hold A + X: this channel's automation lane */
        g_ui.overlay = OV_BROWSER; g_ui.browse_for = 0; g_ui.ov_sel = 0; g_ui.ov_scroll = 0;   /* import a sample here */
        break;
    case ACT_COPY:
        if (!c) { ui_toast("Copy: no clip here"); break; }
        g_clipboard = *c; g_have_clip = g_ui.arr_preview = 1;
        g_ui.arr_sel_clip = -1;
        ui_toast("Copied  ·  move to destination"); break;
    case ACT_PASTE:
        if (g_have_clip) {
            if (!clip_fits(t, arr_tick(), g_clipboard.len, -1)) { ui_toast("No room here"); break; }
            undo_named(0, "Paste clip");
            song_lock();
            int n = clip_alloc(t, arr_tick(), g_clipboard.len, g_clipboard.kind);
            if (n < 0) { song_unlock(); break; }
            g_song.clip[n] = g_clipboard; g_song.clip[n].start = arr_tick(); g_song.clip[n].track = (uint8_t)t; g_song.clip[n].link = 0; song_unlock();
            audio_clip_render(n); g_ui.clip = n; g_ui.arr_preview = 0;
            ui_toast("Clip pasted");
        } else ui_toast("Clipboard empty");
        break;
    case ACT_NUDGE_LEFT: case ACT_NUDGE_RIGHT: {
        Clip *target = g_ui.arr_sel_clip >= 0 ? &g_song.clip[g_ui.arr_sel_clip] : c;
        int ti = g_ui.arr_sel_clip >= 0 ? g_ui.arr_sel_clip : ci;
        if (target && target->used && !clip_ice(ti)) {
            int32_t nl = target->len + (a == ACT_NUDGE_RIGHT ? BAR_TICKS : -BAR_TICKS);
            if (nl >= BAR_TICKS && clip_fits(target->track, target->start, nl, ti)) {
                undo_push(110); song_lock();
                target->len = nl;
                target->source_len = clip_source_end(target);
                song_unlock();
            }
        }
        break;
    }
    case ACT_NUDGE_UP: case ACT_NUDGE_DOWN:
        if (g_ui.arr_sel_clip >= 0 && g_ui.arr_sel_clip < MAX_CLIPS && g_song.clip[g_ui.arr_sel_clip].used) {
            int si = g_ui.arr_sel_clip; Clip *sc = &g_song.clip[si];
            int nt = clampi((int)sc->track + (a == ACT_NUDGE_DOWN ? 1 : -1), 0, n - 1);
            if (nt != sc->track && clip_fits(nt, sc->start, sc->len, si)) {
                undo_push(120 + a); song_lock(); sc->track = (uint8_t)nt; song_unlock();
                g_ui.track = nt; arr_seek(sc->start); arr_follow();
            }
        } else arrange_action(a == ACT_NUDGE_UP ? ACT_UP : ACT_DOWN);
        break;
    case ACT_SPLIT: clip_split_playhead(1); break;
    case ACT_CROP_LOOP: clip_crop_to_loop(g_ui.arr_sel_clip); break;
    case ACT_SELECT_MODE:                                  /* enter LOOP EDIT, seeded from the clip / current band */
        undo_push(0); song_lock();
        if (c) { g_song.loop_start = c->start; g_song.loop_len = c->len; }
        else if (g_song.loop_len <= 0) { g_song.loop_start = g_ui.bar * BAR_TICKS; g_song.loop_len = 4 * BAR_TICKS; }
        g_song.loop_on = 1; song_unlock();
        g_ui.arr_loop = 1;
        ui_toast("LOOP EDIT: %d-%d  \xC2\xB7  <> move  up/down length  A on/off  Y duplicate  B done", g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len) / BAR_TICKS);
        break;
    case ACT_QUANTIZE: if (c && c->kind == CLIP_MIDI) clip_quantise(ci); break;
    }
    if (g_ui.bar < g_ui.scroll_bar) g_ui.scroll_bar = g_ui.bar;
}
