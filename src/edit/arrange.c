/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- ARRANGE ---------------------------------------------------------------------- */
static Clip g_clipboard; static int g_have_clip;
static Note g_note_clip[MAX_NOTES]; static int g_note_clip_n;

static void arr_follow(void) {        /* the clip under the cursor is the one ROLL/CUT opens */
    int c = clip_at(g_ui.track, g_ui.bar * BAR_TICKS);
    g_ui.clip = c;
}
static int warp_clip(int ci, char *msg, int n);
static int clip_fits(int track, int32_t start, int32_t len, int except) {
    if (start < 0 || len < STEP_TICKS || len > MAX_CLIP_BARS * BAR_TICKS) return 0;
    for (int i = 0; i < MAX_CLIPS; i++) {
        const Clip *c = &g_song.clip[i];
        if (i != except && c->used && c->track == track && c->start < start + len && c->start + c->len > start) return 0;
    }
    return 1;
}
void track_clamp_ui(void) {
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
static int clip_split_one(int ci, int32_t off, int new_link) {
    Clip *c = &g_song.clip[ci];
    if (off <= 0 || off >= c->len) return -1;
    int ni = clip_alloc(c->track, c->start + off, c->len - off, c->kind);
    if (ni < 0) return -1;
    Clip *d = &g_song.clip[ni];
    d->link = (uint8_t)new_link;
    d->sample = c->sample; d->ed = c->ed;
    memcpy(d->lane_param, c->lane_param, sizeof d->lane_param);
    int cut_t = c->region_start + off;                    /* the cut in source time (region_start is 0 for audio) */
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
 * SELECT + L2 on a MIDI clip (ARRANGE or ROLL). Pressed again within 2 s it starts over from the
 * notes as they were and tries the next setting, so tapping steps through them; one undo step. */
static const char *QMODE[] = { "1/16", "1/16 at 50 %", "1/8", "1/32", "1/16 TRIPLET", "HUMANISE  (timing +-10 ms, velocity +-12)" };
enum { NQMODE = sizeof QMODE / sizeof QMODE[0] };
static void clip_quantise(int ci) {
    static Note snap[MAX_NOTES]; static int snap_n = -1, snap_ci = -1, mode; static double snap_t;
    Clip *c = &g_song.clip[ci];
    double now = now_seconds();
    song_lock();                                          /* the restore too: the audio thread reads these notes */
    if (ci == snap_ci && snap_n == c->nnotes && now - snap_t < 2.0) { mode = (mode + 1) % NQMODE; memcpy(c->notes, snap, sizeof(Note) * snap_n); }
    else { undo_push(0); mode = 0; snap_ci = ci; snap_n = c->nnotes; memcpy(snap, c->notes, sizeof(Note) * snap_n); }
    snap_t = now;
    static const int GRID[] = { STEP_TICKS, STEP_TICKS, STEP_TICKS * 2, STEP_TICKS / 2, TPB / 6, 0 };
    int g = GRID[mode], strength = mode == 1 ? 50 : 100;
    double spt_ms = 60000.0 / ((g_song.bpm > 1 ? g_song.bpm : 120) * TPB);   /* ms per tick */
    int jit = (int)(10 / spt_ms + 0.5); if (jit < 1) jit = 1;
    uint32_t rng = 0x9E3779B9u ^ (uint32_t)ci * 2654435761u;
    for (int i = 0; i < c->nnotes; i++) {
        Note *n = &c->notes[i];
        if (!clip_in_window(c, n->t)) continue;           /* retained notes stay as they are */
        int t = n->t - c->region_start;
        if (g) { int q = (t + g / 2) / g * g; t += (q - t) * strength / 100; if (n->len < g / 2) n->len = (uint16_t)(g / 2 > 1 ? g / 2 : 1); }
        else {
            rng = rng * 1664525u + 1013904223u; t += (int)(rng >> 24) % (2 * jit + 1) - jit;
            rng = rng * 1664525u + 1013904223u; n->vel = (uint8_t)clampi(n->vel + (int)(rng >> 24) % 25 - 12, 1, 127);
        }
        n->t = (uint16_t)(clampi(t, 0, c->len - 1) + c->region_start);
    }
    song_sort_notes(c);
    song_unlock();
    g_ui.dirty = 1;
    ui_toast("%s %s  \xC2\xB7  SELECT + L2 again: next", mode == NQMODE - 1 ? "" : "Quantised to", QMODE[mode]);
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
    for (int i = 0; i < MAX_CLIPS; i++) if (s->clip[i].used) { used++; if (s->clip[i].start < b && s->clip[i].start + s->clip[i].len > a) in++; }
    if (used + in * 2 + 8 > MAX_CLIPS) { ui_toast("Not enough room for more clips"); return 0; }
    undo_push(0);
    song_lock();
    for (int pass = 0; pass < 2; pass++)                 /* cut at the band's edges (a new right half may sit lower) */
    for (int i = 0; i < MAX_CLIPS; i++) {
        Clip *c = &s->clip[i];
        if (!c->used) continue;
        for (int k = 0; k < 2; k++) {
            int32_t e = k ? b : a;
            if (c->start < e && c->start + c->len > e) { int ni = clip_split_one(i, e - c->start, 0); if (ni >= 0) { c->link = 0; } }
        }
    }
    int src[MAX_CLIPS], ns = 0;
    for (int i = 0; i < MAX_CLIPS; i++) {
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
    for (int i = 0; i < MAX_CLIPS; i++) if (s->clip[i].used && s->clip[i].kind != CLIP_MIDI) audio_clip_render(i);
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
static void clip_split_playhead(void) {
    int t = g_ui.track;
    int32_t ph = (int32_t)(atomic_load(&g_play.tick_x1000) / 1000);
    int ci = clip_at(t, ph);
    if (ci < 0) { ui_toast("Split: no clip under the playhead on %s", g_song.tr[t].name); return; }
    Clip *c = &g_song.clip[ci];
    int32_t off = (ph - c->start + STEP_TICKS / 2) / STEP_TICKS * STEP_TICKS;
    if (off <= 0 || off >= c->len) { ui_toast("Split: the playhead is at the clip's edge"); return; }
    int g = c->link, ng = 0, cnt = 0;
    /* copies that play another window of the shared notes cannot take the same cut: this one leaves the group */
    if (g) for (int i = 0; i < MAX_CLIPS; i++) {
        const Clip *o = &g_song.clip[i];
        if (o->used && o->link == g && (o->region_start != c->region_start || o->len != c->len)) { g = 0; break; }
    }
    int leave = c->link && !g;
    if (g) { for (int i = 0; i < MAX_CLIPS; i++) cnt += g_song.clip[i].used && g_song.clip[i].link == g; if (cnt > 1) ng = link_new_id(); }
    undo_push(0);
    if (c->kind == CLIP_AUDIO) audio_clip_render(ci);
    song_lock();
    if (leave) c->link = 0;
    int ni = -1, n = 0;
    if (g && cnt > 1) {
        int list[MAX_CLIPS], m = 0;
        for (int i = 0; i < MAX_CLIPS; i++) if (g_song.clip[i].used && g_song.clip[i].link == g) list[m++] = i;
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

static void arrange_action(int a) {
    if (g_ui.arr_env) { env_action(a); return; }
    int t = g_ui.track, n = g_song.track_count;
    int ci = clip_at(t, g_ui.bar * BAR_TICKS);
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
    if (!held && g_ui.arr_sel_clip >= 0) {
        int si = g_ui.arr_sel_clip;
        Clip *sc = si < MAX_CLIPS && g_song.clip[si].used ? &g_song.clip[si] : NULL;
        if (!sc) { g_ui.arr_sel_clip = -1; }
        else if (a == ACT_LEFT || a == ACT_RIGHT || a == ACT_UP || a == ACT_DOWN) {
            int32_t ns = sc->start;
            int nt = sc->track;
            if (a == ACT_LEFT || a == ACT_RIGHT) ns += a == ACT_RIGHT ? BAR_TICKS : -BAR_TICKS;
            else nt = clampi((int)sc->track + (a == ACT_DOWN ? 1 : -1), 0, n - 1);
            if (clip_fits(nt, ns, sc->len, si)) {
                undo_push(120 + a);
                song_lock(); sc->start = ns; sc->track = (uint8_t)nt; song_unlock();
                g_ui.track = nt; g_ui.bar = ns / BAR_TICKS;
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
            if (a == ACT_LEFT && g_ui.bar == 0) { g_ui.arr_chan = 1; return; }
            g_ui.bar = clampi(g_ui.bar + d, 0, 998);
        }
        arr_follow(); break;
    }
    case ACT_OK:
        if (!c) {
            undo_push(0);
            song_lock();
            int n = clip_alloc(t, g_ui.bar * BAR_TICKS, BAR_TICKS, CLIP_MIDI);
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
            g_ui.bar = at / BAR_TICKS; g_ui.clip = n;
            if (linked) ui_toast("Linked copy (L%d): edit one and every copy changes  Â·  hold A + B unlinks", g);
        }
        break;
    case ACT_ALT:
        if (held) { env_open(t); break; }                 /* hold A + X: this channel's automation lane */
        g_ui.overlay = OV_BROWSER; g_ui.browse_for = 0; g_ui.ov_sel = 0; g_ui.ov_scroll = 0;   /* import a sample here */
        break;
    case ACT_COPY: if (c) { g_clipboard = *c; g_have_clip = 1; ui_toast("Clip copied"); } break;
    case ACT_PASTE:
        if (g_have_clip) {
            if (!clip_fits(t, g_ui.bar * BAR_TICKS, g_clipboard.len, -1)) { ui_toast("No room here"); break; }
            undo_push(0);
            song_lock();
            int n = clip_alloc(t, g_ui.bar * BAR_TICKS, g_clipboard.len, g_clipboard.kind);
            if (n < 0) { song_unlock(); break; }
            g_song.clip[n] = g_clipboard; g_song.clip[n].start = g_ui.bar * BAR_TICKS; g_song.clip[n].track = (uint8_t)t; g_song.clip[n].link = 0; song_unlock();
            audio_clip_render(n); g_ui.clip = n;
        }
        break;
    case ACT_NUDGE_LEFT: case ACT_NUDGE_RIGHT: {
        Clip *target = g_ui.arr_sel_clip >= 0 ? &g_song.clip[g_ui.arr_sel_clip] : c;
        int ti = g_ui.arr_sel_clip >= 0 ? g_ui.arr_sel_clip : ci;
        if (target && target->used) {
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
                g_ui.track = nt; g_ui.bar = sc->start / BAR_TICKS; arr_follow();
            }
        } else arrange_action(a == ACT_NUDGE_UP ? ACT_UP : ACT_DOWN);
        break;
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
