/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- per frame ---------------------------------------------------------------------------- */
/* ---- analog sticks edit the selected SYNTH knob -------------------------------------
 * Both sticks do the same thing: the axis pushed furthest turns the knob under the
 * cursor (rows 2-4), with a cubic response so small pushes are precise and a full
 * push covers the range in about half a second. The audio thread stops moving the
 * two stick_p parameters while this is active, so the two jobs never fight. */
/* ARRANGE + hold SELECT: left stick = horizontal (X) and vertical (Y) zoom,
 * right stick = loop start (X) and loop length (Y). ROLL uses the same left-stick
 * zoom convention; its right-stick bounds are handled separately. */
static float stick_rate(float v, float max) {
    float a = fabsf(v);
    if (a < 0.12f) return 0;
    float s = v < 0 ? -1.f : 1.f;
    return s * (0.30f + 0.70f * a * a) * max;
}

/* ROLL PLAY WINDOW: a flick is one 1/16; held, it repeats and after a second goes by whole bars. */
typedef struct { int dir; double held, next; } StickHold;
static int stick_hold(StickHold *h, float v, double dt, int *bars) {
    int dir = v > 0.30f ? 1 : v < -0.30f ? -1 : 0;
    *bars = 0;
    if (!dir || dir != h->dir) { *h = (StickHold){ dir, 0, 0.35 }; return dir; }
    h->held += dt;
    if (h->held < h->next) return 0;
    *bars = h->held >= 1.0;
    h->next = h->held + (*bars ? 0.30 - 0.18 * fabsf(v) : 0.12);
    return dir;
}
static int step_or_bar(int v, int dir, int bars) {
    if (!bars) return v + dir * STEP_TICKS;
    return dir > 0 ? (v / BAR_TICKS + 1) * BAR_TICKS : (v - 1) / BAR_TICKS * BAR_TICKS;
}
static void roll_window(int ci, int pos, int len, int bars) {
    Clip *c = &g_song.clip[ci];
    int end = (clip_source_end(c) + STEP_TICKS - 1) / STEP_TICKS * STEP_TICKS, w0 = c->region_start, nl = c->len;
    if (len) {                                             /* the start stays, the end moves */
        nl = step_or_bar(nl, len, bars && (len > 0 || nl > BAR_TICKS));
        if (nl > end - w0) nl = end - w0;
        if (nl > MAX_CLIP_BARS * BAR_TICKS) nl = MAX_CLIP_BARS * BAR_TICKS;
        if (nl < STEP_TICKS) nl = STEP_TICKS;
        while (nl > c->len && !clip_fits(c->track, c->start, nl, ci)) nl -= STEP_TICKS;   /* up to the next clip */
        if (len > 0 && nl < c->len) nl = c->len;
    }
    if (pos) {
        w0 = step_or_bar(w0, pos, bars);
        if (w0 > end - nl) w0 = end - nl;
        if (w0 < 0) w0 = 0;
    }
    if (w0 == c->region_start && nl == c->len) return;
    undo_push(961);
    song_lock();
    c->source_len = clip_source_end(c);
    c->region_start = w0; c->len = nl;
    song_unlock();
    if (pos) { g_ui.step = w0 / STEP_TICKS; g_ui.roll_scroll = g_ui.step > 4 ? g_ui.step - 4 : 0; }   /* the view goes along, one beat of lead-in */
    g_ui.dirty = 1;
}
/* Each stick latches its dominant axis until recentered. Only width repeats. */
static void stick_grid(double t) {
    static int latch[2];
    static double repeat;
    if (!pad_grid()) { latch[0] = latch[1] = 0; return; }
    for (int j = 0; j < 2; ++j) {
        int x = atomic_load(&g_play.stick[2*j]), y = -atomic_load(&g_play.stick[2*j+1]);
        if (abs(x) < 300 && abs(y) < 300) { latch[j] = 0; continue; }
        if (abs(x) < 550 && abs(y) < 550) continue;
        int horizontal = abs(x) > abs(y);
        int dir = (horizontal ? x : y) > 0 ? 1 : -1;
        if (latch[j]) {
            if (j || !horizontal || latch[j] != dir || t < repeat) continue;
            repeat = t + .18;
        } else {
            latch[j] = horizontal ? dir : 2 * dir;
            if (!j) repeat = t + .40;
        }
        if (j == 0 && horizontal) {
            if (g_ui.grid_auto) g_ui.grid_bias = clampi(g_ui.grid_bias + dir, -2, 2);
            else g_ui.arr_snap = clampi(g_ui.arr_snap + dir, 0, 6);
        } else if (!j) g_ui.grid_auto = dir > 0;
        else if (horizontal) g_ui.grid_triplet = dir > 0;
        else g_ui.grid_free = dir < 0;
        g_ui.dirty = 1;
    }
}

static void stick_zoom_loop(double t) {
    static double last;
    static float zx, zy, lx, ly;
    static StickHold hx, hy;
    double dt = last > 0 ? t - last : 0;
    last = t;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    int roll = g_ui.tab == TAB_ROLL && !g_ui.overlay && g_ui.clip >= 0 && g_ui.clip < MAX_CLIPS &&
               g_song.clip[g_ui.clip].used && g_song.clip[g_ui.clip].kind == CLIP_MIDI && g_song.clip[g_ui.clip].len > 0;
    int active = !g_ui.overlay && pad_layer() == LAYER_EDIT && (g_ui.tab == TAB_ARRANGE || roll);
    atomic_store(&g_play.zoom_layer, (pad_grid() || g_pad.trigger_tap[B_R2]) ? 2 : active);
    if (!active) { zx = zy = lx = ly = 0; hx = hy = (StickHold){ 0 }; return; }
    float x = atomic_load(&g_play.stick[0]) / 1000.f;
    float y = -atomic_load(&g_play.stick[1]) / 1000.f;
    float rx = atomic_load(&g_play.stick[2]) / 1000.f;
    float ry = -atomic_load(&g_play.stick[3]) / 1000.f;
    float s;
    if ((s = stick_rate(x, 7.f)) != 0) {
        zx += s * (float)dt;
        int st = (int)zx;
        if (st) {
            zx -= st;
            if (roll) g_ui.roll_zoom = clampi(g_ui.roll_zoom + st, 0, 5);
            else g_ui.zoom = clampi(g_ui.zoom + st, 0, 5);
            g_ui.dirty = 1;
        }
    } else zx = 0;
    if ((s = stick_rate(y, 7.f)) != 0) {
        zy += s * (float)dt;
        int st = (int)zy;
        if (st) {
            zy -= st;
            if (roll) g_ui.roll_pitch_zoom = clampi(g_ui.roll_pitch_zoom + st, 0, 4);
            else g_ui.track_zoom = clampi(g_ui.track_zoom + st, -1, 3);
            g_ui.dirty = 1;
        }
    } else zy = 0;
    int pos = 0, len = 0;
    if (roll) {                                            /* one axis at a time, so a move never resizes */
        int bx, by, along = fabsf(rx) >= fabsf(ry);
        pos = stick_hold(&hx, along ? rx : 0, dt, &bx);
        len = stick_hold(&hy, along ? 0 : ry, dt, &by);
        if (pos || len) roll_window(g_ui.clip, pos, len, pos ? bx : by);
        return;
    }
    if ((s = stick_rate(rx, 5.f)) != 0) {
        lx += s * (float)dt;
        int st = (int)lx;
        if (st) { lx -= st; pos = st; }
    } else lx = 0;
    if ((s = stick_rate(ry, 5.f)) != 0) {
        ly += s * (float)dt;
        int st = (int)ly;
        if (st) { ly -= st; len = st; }
    } else ly = 0;
    if (!pos && !len) return;
    g_ui.dirty = 1;
    undo_push(960);
    song_lock();
    if (g_song.loop_len <= 0) { g_song.loop_start = g_ui.bar * BAR_TICKS; g_song.loop_len = 4 * BAR_TICKS; }
    if (pos) { g_song.loop_start += pos * BAR_TICKS; if (g_song.loop_start < 0) g_song.loop_start = 0; }
    if (len) {
        g_song.loop_len += len * BAR_TICKS;
        if (g_song.loop_len < BAR_TICKS) g_song.loop_len = BAR_TICKS;
        if (g_song.loop_len > 256 * BAR_TICKS) g_song.loop_len = 256 * BAR_TICKS;
    }
    g_song.loop_on = 1;
    song_unlock();
}

/* ---- two sticks, four knobs (1.25) ----------------------------------------------------------
 * Where a screen shows a group of related knobs, each stick axis turns one of them at the same
 * time: axis 0 = left stick sideways, 1 = left up/down, 2 = right sideways, 3 = right up/down.
 * SYNTH macros / envelope: the cursor's row of four (envelope: A D S R). GEN: the four knobs.
 * MIX: a channel strip's VOL / PAN / SEND A / SEND B (cursor on COMP or EQ: EQ LO / COMP / EQ HI),
 * an FX or master strip's own knobs. g_ui.quad[] says what each axis drives (for the drawing). */
typedef struct { float acc[4]; int key[4]; } Quad;
static void quad_axes(float ax[4]) {
    ax[0] = atomic_load(&g_play.stick[0]) / 1000.f; ax[1] = -atomic_load(&g_play.stick[1]) / 1000.f;
    ax[2] = atomic_load(&g_play.stick[2]) / 1000.f; ax[3] = -atomic_load(&g_play.stick[3]) / 1000.f;
}
/* detents for axis i this frame (cubic: small pushes are fine steps, full push ~210 a second) */
static int quad_step(Quad *q, int i, int key, float v, double dt, float rate) {
    if (key != q->key[i]) { q->key[i] = key; q->acc[i] = 0; }
    if (fabsf(v) < 0.10f) { q->acc[i] = 0; return 0; }
    q->acc[i] += v * v * v * rate * (float)dt;
    int st = (int)q->acc[i];
    q->acc[i] -= st;
    return st;
}
static double quad_dt(double *last, double t) {
    double dt = *last > 0 ? t - *last : 0;
    *last = t;
    return dt < 0 ? 0 : dt > 0.05 ? 0.05 : dt;
}

static void stick_knobs(double t) {
    static double last; static Quad q;
    double dt = quad_dt(&last, t);
    int active = g_ui.tab == TAB_SYNTH && !g_ui.overlay && g_ui.syn_row >= 2 && g_ui.syn_row <= 4;
    /* also active on the instrument surface panel view (e <= ENG_PLUCK) */
    int tr_idx = g_ui.track;
    int inst_surf = active && tr_idx >= 0 && tr_idx < MAX_TRACKS && synth_surface(&g_song.tr[tr_idx]);
    if (!active) { atomic_store(&g_play.stick_edit, 0); memset(&q, 0, sizeof q); if (g_ui.tab == TAB_SYNTH) g_ui.quad_on = 0; return; }
    atomic_store(&g_play.stick_edit, 1);
    g_ui.quad_on = 1;
    int tr = tr_idx;
    if (tr < 0 || tr >= MAX_TRACKS) return;
    float ax[4]; quad_axes(ax);
    if (inst_surf) {
        synth_focus();
        int params[6], bank;                          /* four of the panel's settings: synth_panel */
        synth_panel(g_ui.syn_panel, g_ui.syn_knob_bank, params, &bank);
        for (int i = 0; i < 4; i++) {
            int k = params[i + bank];
            if (k < 0) continue;
            int choices = k >= WAVE_PARAM ? wave_steps(tr, k - WAVE_PARAM) : 0;
            int st = quad_step(&q, i, tr * 1000 + k, ax[i], dt, choices ? (choices > 20 ? 60.f : 12.f) : 210.f);
            if (!st) continue;
            if (k >= WAVE_PARAM) {
                undo_push(800 + k);
                syn_turn(tr, k, st > 0 ? 1 : -1, abs(st));
                continue;
            }
            undo_push(800 + k + (k >= SMP_PP || syn_pad_mode(&g_song.tr[tr]) ? 100 * (g_ui.sa_pad + 1) : 0));
            smp_loop_own(tr, k);
            int cur = syn_get(tr, k), nv = clampi(cur + st, 0, 127);
            if (nv == cur) continue;
            syn_set(tr, k, nv);
            g_ui.dirty = 1;
        }
    } else {
        for (int i = 0; i < 4; i++) {
            int k = g_ui.syn_row == 4 ? P_ATK + i : P_M1 + (g_ui.syn_row - 2) * 4 + i;
            int st = quad_step(&q, i, tr * 1000 + k, ax[i], dt, 210.f);
            if (!st) continue;
            int cur = syn_get(tr, k), nv = clampi(cur + st, 0, 127);
            if (nv == cur) continue;
            undo_push(800 + k + (k >= SMP_PP || syn_pad_mode(&g_song.tr[tr]) ? 100 * (g_ui.sa_pad + 1) : 0));
            syn_set(tr, k, nv);
            g_ui.dirty = 1;
        }
    }
}

/* MIX: the strip under the cursor follows the sticks, no modifier needed (the track's own
 * stick assignments pause meanwhile). */
/* the four rows each axis drives on this strip (-1 = none); MIX_ROW_PARAM order:
 * 0 COMP, 1 SEND A, 2 SEND B, 3 EQ LO, 4 EQ HI, 5 PAN, 6 VOL */
void mix_quad_rows(int ch, int row, int out[4]) {
    out[0] = out[1] = out[2] = out[3] = -1;
    if (ch >= 0 && ch < g_song.track_count) {
        if (row == 0 || row == 3 || row == 4 || row == 11 || row == 12) { out[0] = 0; out[1] = 3; out[2] = 11; out[3] = 4; }
        else if (row >= 0 && row <= 6) { out[0] = 5; out[1] = 6; out[2] = 2; out[3] = 1; }
    } else if (ch == MIX_FX_A || ch == MIX_FX_B) { out[0] = 0; out[1] = 1; out[2] = 3; out[3] = 2; }
    else if (ch == MIX_MASTER) { out[0] = 0; out[1] = 6; }
}
static void mix_stick_knobs(double t) {
    static double last; static Quad q;
    double dt = quad_dt(&last, t);
    static int latched, wait_center;
    if (g_ui.tab != TAB_MIX || g_ui.overlay) {
        memset(&q, 0, sizeof q); latched = wait_center = 0;
        if (g_ui.tab == TAB_MIX) g_ui.quad_on = 0;
        return;
    }
    int ch = g_ui.mix_ch, rows[4];
    int button = mix_duck_button();
    float axes[4]; quad_axes(axes);
    if (fabsf(axes[0]) < .3f) latched = 0;
    if (fabsf(axes[0]) < .1f && fabsf(axes[1]) < .1f && fabsf(axes[2]) < .1f && fabsf(axes[3]) < .1f) wait_center = 0;
    if (button >= 0 || wait_center) {
        atomic_store(&g_play.stick_edit, 1);
        g_ui.quad_on = 0;
        if (button < 0) return; /* releasing A first must not spill into COMP/EQ */
        for (int i = 0; i < 4; i++) if (fabsf(axes[i]) > .3f) {
            g_pad.pending_ok[button] = 0; /* even a short flick isn't a source tap */
            wait_center = 1;
        }
        for (int i = 0; i < 4; i++) {
            int step = i ? quad_step(&q, i, -1, axes[i], dt, i == 1 ? 240.f : 700.f) :
                       latched ? 0 : axes[0] > .55f ? 1 : axes[0] < -.55f ? -1 : 0;
            if (!step) continue;
            if (!i) latched = 1;
            wait_center = 1;
            g_pad.pending_ok[button] = 0;
            mix_duck_turn(i, step);
        }
        return;
    }
    mix_quad_rows(ch, g_ui.mix_row, rows);
    if (rows[0] < 0 && rows[1] < 0) { memset(&q, 0, sizeof q); g_ui.quad_on = 0; return; }
    atomic_store(&g_play.stick_edit, 1);
    g_ui.quad_on = 1;
    for (int i = 0; i < 4; i++) {
        int row = rows[i];
        if (row < 0) continue;
        int st = quad_step(&q, i, (ch + 4) * 100 + row, axes[i], dt, 210.f);
        if (!st) continue;
        uint8_t *ref = mix_ref(ch, row);
        if (ref && clampi(*ref + st, 0, 127) != *ref) mix_turn(ch, row, st);
    }
}

/* REPLACE loop recording: while REC runs, old notes on armed channels are
 * erased a little ahead of the playhead (at least a 1/16 or 80 ms, more than
 * the UI and audio lag), so they neither play nor survive. Each loop pass
 * replaces the one before. The sweep runs in unwrapped time: every loop wrap
 * adds the loop length, so the erase front never jumps back over a take. */
static double rp_prev = -1, rp_off, rp_front = -1;
static int erase_hits(const Clip *c, const Note *n, double x0, double x1) {   /* only what the PLAY WINDOW plays */
    double st = c->start + n->t - c->region_start;
    return clip_in_window(c, n->t) && st >= x0 && st < x1;
}
static void erase_notes(double x0, double x1) {
    for (int t = 0; t < g_song.track_count; t++) {
        if (!g_song.tr[t].armed) continue;
        for (int ci = 0; ci < g_song.clip_top; ci++) {
            Clip *c = &g_song.clip[ci];
            if (!c->used || c->track != t || c->kind != CLIP_MIDI) continue;
            if (c->start >= x1 || c->start + c->len <= x0) continue;
            int hit = 0;
            for (int k = 0; k < c->nnotes; k++) if (erase_hits(c, &c->notes[k], x0, x1)) { hit = 1; break; }
            if (!hit) continue;
            undo_push(600);
            song_lock();
            int w = 0;
            for (int k = 0; k < c->nnotes; k++) if (!erase_hits(c, &c->notes[k], x0, x1)) c->notes[w++] = c->notes[k];
            c->nnotes = (uint16_t)w;
            song_unlock();
            g_ui.dirty = 1;
        }
    }
}
static void rec_replace_tick(void) {
    if (!g_rec_replace || !g_ui.rec || g_song.rec_src != REC_NOTES || !playing() || countin_left() > 0) { rp_prev = rp_front = -1; rp_off = 0; return; }
    double now = play_tick(), ls = g_song.loop_start, ll = g_song.loop_len, lend = ls + ll;
    int loop = g_song.loop_on && ll > 0;
    if (rp_prev >= 0 && now + 0.5 < rp_prev) {                     /* the playhead went back */
        if (loop && rp_prev > lend - TPB && now < ls + TPB) rp_off += ll;
        else { rp_off = 0; rp_front = -1; }                            /* a locate: start again here */
    }
    rp_prev = now;
    double ahead = 0.08 * g_song.bpm * TPB / 60.0;
    if (ahead < STEP_TICKS) ahead = STEP_TICKS;
    double u_now = now + rp_off, u_to = u_now + ahead;
    if (rp_front < 0) rp_front = floor(u_now / STEP_TICKS) * STEP_TICKS;   /* from the 1/16 where the take starts */
    if (loop && u_to - rp_front > ll) rp_front = u_to - ll;            /* never more than one pass at once */
    while (rp_front < u_to - 1e-9) {
        double x = rp_front, seg = u_to - rp_front;
        if (loop && x >= lend) x = ls + fmod(x - lend, ll);
        if (loop && x < lend && x + seg > lend) seg = lend - x;
        erase_notes(x, x + seg);
        rp_front += seg;
    }
}
static void countin_tick(void) {
    static int last;
    double left = countin_left();
    int beats = left > 0 ? (int)ceil(left / TPB - 1e-6) : 0;
    if (beats && beats != last) ui_toast("Count-in  %d", beats);
    last = beats;
}

/* Idle autosave: a crash or a flat battery costs at most a minute of work.
 * Hashing the song is cheap, so edits that skip undo_push are caught too.
 * The file is written once edits pause, never while a button is held or a
 * take is recording, so the UI thread can't stall in the middle of a hit. */
#define AUTOSAVE_EVERY 2.0
#define AUTOSAVE_QUIET 6.0
#define AUTOSAVE_MAX   60.0
static uint64_t song_hash(void) {
    const unsigned char *b = (const unsigned char *)&g_song;
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0, n = song_size(&g_song); i + 8 <= n; i += 8) {
        uint64_t w; memcpy(&w, b + i, 8);
        h = (h ^ w) * 1099511628211ull;
    }
    for (int i = 0; i < MAX_SAMPLES; i++)
        for (const unsigned char *p = (const unsigned char *)g_samples[i].path; *p; p++)
            h = (h ^ *p) * 1099511628211ull;
    return (h ^ gen_hash()) * 1099511628211ull;   /* GEN patterns live outside g_song */
}
static void autosave_tick(double t) {
    static int init; static uint64_t saved, seen; static double next, changed, first;
    if (t < next) return;
    next = t + AUTOSAVE_EVERY;
    uint64_t h = song_hash();
    if (!init) { init = 1; saved = seen = h; return; }
    if (h != seen) { seen = h; changed = t; if (first == 0) first = t; }
    if (h == saved) { first = 0; return; }
    if (t - changed < AUTOSAVE_QUIET && t - first < AUTOSAVE_MAX) return;
    if (playing() && atomic_load(&g_rec_on)) return;
    for (int b = 0; b < B_COUNT; b++) if (g_pad.down[b]) return;
    char p[1200]; snprintf(p, sizeof p, "%s/autosave.d4a", g_proj_dir);
    if (song_save(p) != 0) { d4a_log("autosave failed: %s", p); return; }
    saved = h; first = 0;
    d4a_log("autosave: %s", p);
}

void edit_tick(double t) {
    if (ins_listen >= 0 && g_ui.overlay != OV_INSERT) { ins_listen = -1; insert_monitor(-1, -1); }
    { int see = g_ui.tab == TAB_SYNTH && is_wave_track(g_ui.track) ? g_ui.track : -1;      /* the scope */
      if (atomic_exchange(&g_play.scope_track, see) != see) atomic_store(&g_play.scope_live, 0); }
    if (g_aud.track >= 0 && t >= g_aud.off_at) { cmd_send((Cmd){ CMD_NOTE_OFF, g_aud.track, g_aud.note, 0, 0 }); g_aud.track = -1; }
    if (g_render_at > 0 && t >= g_render_at) { g_render_at = 0; if (g_ui.clip >= 0) audio_clip_render(g_ui.clip); g_ui.dirty = 1; }
    atomic_store(&g_play.cur_track, g_ui.track);
    atomic_store(&g_play.fx_layer, pad_fx() ? 1 : g_ui.tab == TAB_PERFORM && !g_ui.overlay ? 2 : 0);
    live_sticks();
    if (g_ui.live_arm) live_record_tick();
    stick_grid(t);
    stick_zoom_loop(t);
    int bits = 0;
    for (int b = B_A; b <= B_R2; b++)
        if (g_pad.down[b] && g_pad.layer_at_press[b] <= LAYER_PLAIN) bits |= 1 << b;
    atomic_store(&g_play.mod_buttons, bits);
    stick_knobs(t);
    roll_sticks(t);
    cut_sticks(t);
    mix_stick_knobs(t);
    gen_sticks(t);
    gen_frame();
    wave_sync();
    pads_clamp(); slice_tick(t); kits_sync(); sounds_sync(0); audition_late();
    rec_sticks();
    int pl = playing();
    if (g_rec_was_playing && !pl && atomic_load(&g_rec_on) && atomic_load(&g_rec_frames) > 0) {
        rec_finish_audio();                                    /* stopping ends an audio take; the next play records a new one */
        atomic_store(&g_rec_on, 1);
    }
    g_rec_was_playing = pl;
    countin_tick();
    rec_replace_tick();
    links_sync();
    freeze_tick();
    tour_tick(t);
    autosave_tick(t);
}

static void mkdirs(const char *p) { mkdir(p, 0755); }
/* Small app settings that belong to the device, not the song: for now the
 * Ableton Link switch. Kept in data/settings.conf. */
static void app_settings_save(void) {
    char p[1200]; snprintf(p, sizeof p, "%s/settings.conf", g_data);
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "link %d\ntheme %d\nengine %d\nwavemax %d\ncountin %d\nrecmode %d\nrecq %d\ntour %d\naudioblock %d\nmidiclock %d\ndesktop_layout %d\nui_scale %d\nui_size %d\nsplit %d\nkeys %d\nwin_w %d\nwin_h %d\nfull %d\n", link_enabled(), theme_current(), g_wave_mode, wave_max(), g_countin, g_rec_replace, g_rec_quant, g_tour >= 0 ? 0 : 1, g_audio_block_pref, atomic_load(&g_midi_clock), g_ui_config.desktop_layout, ui_config_old_scale(g_ui_config.size), g_ui_config.size, g_ui_config.split, g_ui_config.keys, g_ui_config.win_w, g_ui_config.win_h, g_ui_config.full);
    fclose(f);
}
void ui_size_set(int size) {
    if (size == g_ui_config.size) { ui_toast("UI size %d %%: this screen allows no more", size); return; }
    g_ui_config.size = size;
    ui_relayout(); app_settings_save();
    ui_toast("UI size %d %%", size);
}
static void app_settings_load(void) {
    char p[1200]; snprintf(p, sizeof p, "%s/settings.conf", g_data);
    FILE *f = fopen(p, "r");
    if (!f) { if (!getenv("D4A_TEST")) tour_start(); return; }   /* first start */
    char k[32]; int v;
    while (fscanf(f, "%31s %d", k, &v) == 2) {
        if (!strcmp(k, "link") && v) { link_enable(1); link_set_tempo(g_song.bpm); }
        else if (!strcmp(k, "theme")) theme_set(v);
        else if (!strcmp(k, "engine")) g_wave_mode = v ? 1 : 0;   /* no line = LITE (first start) */
        else if (!strcmp(k, "wavemax")) wave_set_max(clampi(v, 1, WAVE_MAX_TRACKS));
        else if (!strcmp(k, "countin")) g_countin = clampi(v, 0, 2);
        else if (!strcmp(k, "recmode")) g_rec_replace = v ? 1 : 0;
        else if (!strcmp(k, "recq")) g_rec_quant = clampi(v, 0, 2);
        else if (!strcmp(k, "audioblock")) g_audio_block_pref = v == 256 || v == 512 || v == 1024 ? v : 0;
        else if (!strcmp(k, "midiclock")) atomic_store(&g_midi_clock, clampi(v, MCLK_OFF, MCLK_FOLLOW));
        else if (!strcmp(k, "tour")) { /* seen or turned off: no walkthrough at start */ }
    }
    fclose(f);
}
static int load_sample_from(const char *name) {
    char p[1200];
    const char *dirs[3] = { g_samples_dir, "samples", "port/daw4all/samples" };
    for (int i = 0; i < 3; i++) {
        snprintf(p, sizeof p, "%s/%s", dirs[i], name);
        struct stat st;
        if (stat(p, &st) == 0) return sample_load(p);
    }
    return -1;
}

/* The launch demo gets one audio example. DEMO_LOOP.wav is a CC0 placeholder
 * two-bar percussion loop in samples/; PLUCK.wav is the sampler's test sound. */
void demo_load_audio(void) {
    int have = 0;
    for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) have = 1;
    if (!have) load_sample_from("PLUCK.wav");
    int si = load_sample_from("DEMO_LOOP.wav");
    if (si < 0) return;
    int t = -1;
    for (int i = 0; i < g_song.track_count; i++) if (!strcmp(g_song.tr[i].name, "AUDIO")) { t = i; break; }
    if (t < 0) { t = song_add_track(); if (t < 0) return; song_lock(); snprintf(g_song.tr[t].name, sizeof g_song.tr[t].name, "AUDIO"); g_song.tr[t].engine = ENG_SAMPLER; song_unlock(); }
    song_lock();
    for (int b = 0; b < 16; b += 2) {
        int ci = clip_alloc(t, b * BAR_TICKS, 2 * BAR_TICKS, CLIP_AUDIO);
        if (ci >= 0) g_song.clip[ci].sample = (int16_t)si;
    }
    song_unlock();
    for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].track == t && g_song.clip[i].kind == CLIP_AUDIO) audio_clip_render(i);
    d4a_log("demo audio: DEMO_LOOP.wav (CC0 placeholder) on %s", g_song.tr[t].name);
}

void edit_init(const char *data_dir) {
    snprintf(g_data, sizeof g_data, "%s", data_dir);
    gen_init();
    {   /* WAVE presets: wave4all's sounds (.w4p) bundled in the port's wave/ folder */
        char wp[1200]; const char *we = getenv("D4A_WAVE");
        const char *cand[4] = { we, NULL, "wave", "port/daw4all/wave" };
        snprintf(wp, sizeof wp, "%s/../wave", data_dir); cand[1] = wp;
        for (int i = 0; i < 4; i++) {
            struct stat st;
            if (cand[i] && *cand[i] && stat(cand[i], &st) == 0 && wave_init(g_rate, 3, cand[i]) > 0) break;
        }
    }
    library_open(data_dir); sounds_open(data_dir);                        /* the SAMPLER's library, before a song asks for its instruments */
    snprintf(g_proj_dir, sizeof g_proj_dir, "%s/projects", data_dir); mkdirs(g_proj_dir);
    snprintf(g_rec_dir, sizeof g_rec_dir, "%s/recordings", data_dir); mkdirs(g_rec_dir);
    const char *sd = getenv("D4A_SAMPLES"), *md = getenv("D4A_MUSIC");
    snprintf(g_samples_dir, sizeof g_samples_dir, "%s", sd && *sd ? sd : data_dir); if (!sd || !*sd) { size_t l = strlen(g_samples_dir); snprintf(g_samples_dir + l, sizeof g_samples_dir - l, "/samples"); }
    mkdirs(g_samples_dir);
    snprintf(g_music_dir, sizeof g_music_dir, "%s", md && *md ? md : g_samples_dir);
    snprintf(g_renders_dir, sizeof g_renders_dir, "%s/../renders", data_dir);
    snprintf(g_midi_dir, sizeof g_midi_dir, "%s/../midi", data_dir);
    if (D4A_APP) {                        /* folders people can find, without ".." */
        snprintf(g_renders_dir, sizeof g_renders_dir, "%s/renders", console_home());
        snprintf(g_midi_dir, sizeof g_midi_dir, "%s/midi", console_home());
    }
    mkdirs(g_midi_dir);
    g_ui.clip = -1; g_ui.arr_sel_clip = -1; g_ui.pitch = 57; g_ui.pitch_top = 66; g_ui.note_len = STEP_TICKS; g_ui.note_vel = 100; g_ui.zoom = 2; g_ui.roll_zoom = 2; g_ui.roll_pitch_zoom = 2; g_ui.pad_oct = 4;
    g_ui.track_zoom = -1;
    g_ui.sa_pad = g_rn_pad = sa_pad(36);
    undo_init();
    char p[1200]; snprintf(p, sizeof p, "%s/autosave.d4a", g_proj_dir);
    if (song_load(p) != 0) {
        char recovery[1210];
        snprintf(recovery, sizeof recovery, "%s.tmp", p);
        int recovered = song_load(recovery) == 0;
        if (!recovered) {
            snprintf(recovery, sizeof recovery, "%s.bak", p);
            recovered = song_load(recovery) == 0;
        }
        if (recovered) { d4a_log("autosave recovered: %s", recovery); ui_toast("Recovered autosave: %s", g_song.name); }
        else { song_demo(); demo_load_audio(); }
    }
    track_clamp_ui();
    cmd_send((Cmd){ CMD_REC_SRC, g_song.rec_src, 0, 0, 0 });
    midi_load(g_data);
    app_settings_load();
    /* A fresh song has no samples, so the SAMPLER presets would be silent.
     * Load the small bundled PLUCK.wav (the port installs it in samples/);
     * any song that already has samples is left alone. */
    int have_sample = 0;
    for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].path[0]) have_sample = 1;
    int missing = offline_count();
    if (missing) ui_toast("%d offline - Settings > Song > Relink", missing);
    if (!have_sample) {
        char sp[1200];
        snprintf(sp, sizeof sp, "%s/PLUCK.wav", g_samples_dir);
        struct stat st;
        if (stat(sp, &st) == 0 && sample_load(sp) >= 0) d4a_log("sample: loaded %s", sp);
    }
}
void edit_quit(void) {
    app_settings_save();
    char p[1200]; snprintf(p, sizeof p, "%s/autosave.d4a", g_proj_dir);
    if (song_save(p) != 0) d4a_log("autosave failed: %s", p);
}

/* ---- 1.25: what the bottom bar says while SELECT or START is held ------------------------------
 * The buttons are on the sheet above; the bar keeps what you would otherwise have to look up. */
void layer_status(int layer, char *b, int n) {
    int o = 0;
    #define ADD(...) do { if (o < n) o += snprintf(b + o, (size_t)(n - o), __VA_ARGS__); } while (0)
    const char *SEP = "   \xC2\xB7   ";
    b[0] = 0;
    if (layer == LAYER_EDIT && g_ui.tab != TAB_ARRANGE) {
        switch (g_ui.tab) {
        case TAB_ROLL: ADD("D-PAD slide / transpose  ·  L STICK zoom  ·  R STICK window  ·  R2 crop  ·  L2 quantise  ·  X / Y redo / undo"); break;
        case TAB_SYNTH: ADD("SYNTH  ·  A listen  ·  B reset  ·  X browser  ·  L/R preset  ·  D-PAD panel/value"); break;
        case TAB_GEN:
            if (gen_inside() && g_ui.gen_in == GM_STEPS + 1) ADD("GEN  ·  UP/DOWN octave  ·  A step  ·  X mute  ·  B done  ·  Y PRINT  ·  L2/R2 16 steps");
            else if (gen_inside()) ADD("GEN  ·  UP/DOWN octave  ·  LEFT/RIGHT setting  ·  B done  ·  Y PRINT");
            else {
                ADD("GEN  ·  UP/DOWN octave");
                if (gen_shortcut(B_A)) ADD("  ·  A %s", gen_shortcut(B_A));
                ADD("  ·  Y PRINT");
                if (gen_shortcut(B_L2)) ADD("  ·  L2/R2 knob");
            }
            break;
        case TAB_MATRIX: ADD("MATRIX  ·  A add/choose  ·  B clear/back  ·  X source  ·  Y destination  ·  L2/R2 amount"); break;
        case TAB_MIX: ADD("MIX  ·  A arm  ·  B mute  ·  X solo  ·  Y listen  ·  L2/R2 turn value"); break;
        case TAB_PERFORM: ADD(track_kit(&g_song.tr[g_ui.track]) ?
                              "PERFORM  ·  A launch  ·  B stop  ·  X scene  ·  UP/DOWN drum bank  ·  R2 bank" :
                              "PERFORM  ·  A launch  ·  B stop  ·  X scene  ·  UP/DOWN octave  ·  R2 octave+"); break;
        default: break;
        }
        if (*b) return;
    }
    if (layer == LAYER_EDIT) {
        ADD("UNDO %d  /  REDO %d", undo_steps(0), undo_steps(1));
        int ci = g_ui.clip;
        if (ci >= 0 && g_song.clip[ci].used) {
            const Clip *c = &g_song.clip[ci];
            if (c->kind == CLIP_MIDI) ADD("%sCLIP %s  %d.%d  %d bar%s  %d notes%s", SEP, g_song.tr[c->track].name, c->start / BAR_TICKS + 1, c->start % BAR_TICKS / TPB + 1,
                                          c->len / BAR_TICKS, c->len / BAR_TICKS == 1 ? "" : "s", c->nnotes, c->link ? "  linked" : "");
            else ADD("%sAUDIO CLIP %s  %d.%d  %d bar%s", SEP, g_song.tr[c->track].name, c->start / BAR_TICKS + 1, c->start % BAR_TICKS / TPB + 1, c->len / BAR_TICKS, c->len / BAR_TICKS == 1 ? "" : "s");
        } else ADD("%sNO CLIP SELECTED", SEP);
        if (g_have_clip) ADD("%sCOPIED: %s, %d bar%s", SEP, g_clipboard.kind == CLIP_MIDI ? "MIDI" : "AUDIO", g_clipboard.len / BAR_TICKS, g_clipboard.len / BAR_TICKS == 1 ? "" : "s");
        static const char *Q[3] = { "1/16", "1/32", "OFF" };
        ADD("%sREC QUANTISE %s", SEP, Q[clampi(g_rec_quant, 0, 2)]);
    } else {
        ADD("%.1f BPM", g_song.bpm);
        if (g_song.swing > 50) ADD("  SWING %d%%", g_song.swing);
        if (g_song.loop_on && g_song.loop_len > 0) ADD("%sLOOP %d-%d", SEP, g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len) / BAR_TICKS);
        else ADD("%sLOOP OFF", SEP);
        ADD("%sCLICK %s", SEP, atomic_load(&g_play.metronome) ? "ON" : "OFF");
        ADD("%sREC %s %s", SEP, g_song.rec_src == REC_NOTES ? "NOTES" : g_song.rec_src == REC_MIX ? "MIX" : g_song.rec_src == REC_CHANNELS ? "CHANNELS" : "INPUT", g_rec_replace ? "REPLACE" : "OVERDUB");
        if (g_countin) ADD("  COUNT-IN %d", g_countin);
        int mc = atomic_load(&g_midi_clock);
        if (mc) ADD("%sMIDI CLOCK %s", SEP, mc == MCLK_SEND ? "SEND" : "FOLLOW");
        if (link_enabled()) ADD("%sLINK %d", SEP, link_peers());
        int late = atomic_load(&g_play.late);
        if (late) ADD("%sLATE %d", SEP, late);
    }
    #undef ADD
}
