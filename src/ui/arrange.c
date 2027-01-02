/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- ARRANGE ------------------------------------------------------------------------
 * Track headers on the left, bars across. Clips show their notes (scaled to
 * the clip's own pitch range) or their waveform (from the peak overview).
 * The yellow band on the ruler is the loop; the white line the playhead. */
static float g_meter[NMETERS];
static double play_tick(void) { return atomic_load(&g_play.tick_x1000) / 1000.0; }

static void clip_body(const Clip *c, int ci, int x, int y, int w, int h, Col tc) {
    if (w < 3) return;
    if (c->kind == CLIP_MIDI) {
        if (!c->nnotes) return;
        int lo = 127, hi = 0;
        for (int i = 0; i < c->nnotes; i++) { if (c->notes[i].pitch < lo) lo = c->notes[i].pitch; if (c->notes[i].pitch > hi) hi = c->notes[i].pitch; }
        int span = hi - lo + 1, nh = h / (span < 6 ? 6 : span); if (nh < 2) nh = 2; if (nh > 5) nh = 5;
        Col nc = mixc(tc, TEXT, 0.3f);
        for (int i = 0; i < c->nnotes; i++) {
            const Note *n = &c->notes[i];
            if (!clip_in_window(c, n->t)) continue;       /* what sounds; the clip rect cuts a long last note */
            int local_t = n->t - c->region_start;
            int nx = x + (int)((long)local_t * w / c->len), nw = (int)((long)n->len * w / c->len);
            int ny = y + h - nh - (span > 1 ? (n->pitch - lo) * (h - nh) / (span - 1) : (h - nh) / 2);
            fill(nx, ny, nw > 1 ? nw - 1 : 1, nh, nc);
        }
    } else {
        const ClipCache *cc = &g_cache[ci];
        if (!cc->peaks) { text(F_SEMI, S_SM, x + 3, y, DIM, "no audio"); return; }
        double spt = 60.0 * g_rate / (g_song.bpm * TPB);
        double frames_w = c->len * spt;                       /* frames across the clip's width */
        int mid = y + h / 2;
        Col wc = mixc(tc, TEXT, 0.2f);
        for (int px = 0; px < w; px++) {
            long f0 = (long)(frames_w * px / w), f1 = (long)(frames_w * (px + 1) / w);
            int p0 = (int)(f0 / PEAK_FRAMES), p1 = (int)(f1 / PEAK_FRAMES);
            if (p0 >= cc->npeaks) break;
            int m = 0;
            for (int k = p0; k <= p1 && k < cc->npeaks; k++) if (cc->peaks[k] > m) m = cc->peaks[k];
            int a = m * (h / 2) / 255;
            if (a) vline(x + px, mid - a, 2 * a, wc);
        }
    }
}

static int arrange_rh(const SDL_Rect *b, int u, int n) {
    int avail = b->h - u * 6 / 5;
    int rh;
    if (g_ui.track_zoom < 0) rh = n > 0 ? avail / n : avail;
    else rh = u * (2 + g_ui.track_zoom);
    if (rh < u * 2) rh = u * 2;
    if (rh > u * 6) rh = u * 6;
    return rh;
}

/* transient layer panel: SELECT controls and L2 FX */
static void step_bar(int x, int y, int w, int h, int n, int on, Col c) {
    int gap = 3, bw = (w - gap * (n - 1)) / n;
    for (int i = 0; i < n; i++) {
        rbox(x + i * (bw + gap), y, bw, h, 2, i < on ? c : LINE);
        if (i < on) fill(x + i * (bw + gap), y, bw, h, c);
    }
}
static void draw_layer_hud(SDL_Rect b) {
    int u = g_lay.u, p = g_lay.pad;
    int roll = g_ui.tab == TAB_ROLL && g_ui.clip >= 0 && g_ui.clip < MAX_CLIPS &&
               g_song.clip[g_ui.clip].used && g_song.clip[g_ui.clip].kind == CLIP_MIDI;
    int kind = 0;   /* 1 SELECT, 2 L2 FX, 3 R2 GRID */
    if (pad_layer() == LAYER_EDIT && !g_ui.overlay) kind = 1;
    else if (pad_grid()) kind = 3;
    else if (pad_fx()) kind = 2;
    if (!kind) return;

    int w = b.w - p * 6;
    if (w > u * 34) w = u * 34;
    if (w < u * 24) w = u * 24;
    int h = kind == 2 ? u * 6 : u * 8;
    int x = b.x + (b.w - w) / 2, y = b.y + b.h - h - p;
    fill(b.x, b.y, b.w, b.h, alpha(BG, 45));
    fill(x + u / 3, y + u / 3, w, h, alpha(BG, 150));
    rbox(x, y, w, h, u / 3, PANEL);
    frame(x, y, w, h, 1, LINE2);
    fill(x, y, w, 3, ACCENT);

    int lh = text_h(S_SM), mh = text_h(S_MD), pad = u / 2;
    const char *title = kind == 1 ? "SELECT LAYER" : kind == 3 ? "GRID LAYER" : "L2 FX LAYER";
    const char *right = kind == 1 ? "HOLD SELECT" : kind == 3 ? "HOLD R2" :
                        g_ui.live_writing ? "FX REC" : g_ui.live_arm ? "FX ARMED" : "HOLD L2";
    text(F_BOLD, S_MD, x + pad, y + u / 2, ACCENT, title);
    text_r(F_SEMI, S_SM, x + w - pad, y + u / 2 + (mh - lh) / 2, DIM, right);
    int hy = y + u / 2 + mh + u / 3;
    hline(x + pad, hy, w - 2 * pad, LINE);
    int cy = hy + u / 2;

    if (kind == 1) {
        int colw = (w - 3 * pad) / 2, lx = x + pad, rx = x + pad + colw + pad;
        vline(x + pad + colw + pad / 2, cy, h - (cy - y) - u * 2, LINE);
        text_fit(F_BOLD, S_SM, lx, cy, colw, TEXT, "LEFT STICK  \xC2\xB7  ZOOM");
        text_fit(F_BOLD, S_SM, rx, cy, colw, TEXT, roll ? "RIGHT STICK  \xC2\xB7  WINDOW" : "RIGHT STICK  \xC2\xB7  LOOP");
        int yy = cy + lh + u / 2;
        text(F_SEMI, S_SM, lx, yy, DIM, roll ? "TIME" : "HORIZONTAL");
        int hz = roll ? g_ui.roll_zoom : g_ui.zoom;
        step_bar(lx + u * 5, yy + 1, colw - u * 5, lh - 2, 6, hz + 1, ACCENT);
        char hs[16]; snprintf(hs, sizeof hs, "%d/6", hz + 1);
        text_r(F_BOLD, S_SM, lx + colw, yy, TEXT, hs);
        yy += lh + u / 3;
        text(F_SEMI, S_SM, lx, yy, DIM, roll ? "PITCH" : "VERTICAL");
        int vz = roll ? g_ui.roll_pitch_zoom + 1 : g_ui.track_zoom < 0 ? 0 : g_ui.track_zoom + 1;
        step_bar(lx + u * 5, yy + 1, colw - u * 5, lh - 2, 5, vz, ACCENT);
        char vs_roll[16];
        const char *vs = roll ? (snprintf(vs_roll, sizeof vs_roll, "%d/5", vz), vs_roll) :
                         g_ui.track_zoom < 0 ? "FIT" : g_ui.track_zoom == 0 ? "2u" : g_ui.track_zoom == 1 ? "3u" : g_ui.track_zoom == 2 ? "4u" : "5u";
        text_r(F_BOLD, S_SM, lx + colw, yy, TEXT, vs);

        int ry = cy + lh + u / 2;
        int a, l, on;
        char ls[48], bs[32];
        if (roll) {
            const Clip *c = &g_song.clip[g_ui.clip];
            int region_start = c->region_start, region_len = c->len, source_len = clip_source_end(c);
            a = source_len > 0 ? region_start * 16 / source_len : 0;
            l = source_len > 0 ? (region_len * 16 + source_len - 1) / source_len : 16;
            if (l < 1) l = 1; if (a + l > 16) l = 16 - a;
            on = 1;
            snprintf(ls, sizeof ls, "%d-%d", region_start / STEP_TICKS + 1, (region_start + region_len + STEP_TICKS - 1) / STEP_TICKS);
            snprintf(bs, sizeof bs, "%d STEPS", (region_len + STEP_TICKS - 1) / STEP_TICKS);
        } else {
            int start = g_song.loop_start / BAR_TICKS;
            int end = (g_song.loop_start + g_song.loop_len + BAR_TICKS - 1) / BAR_TICKS;
            int span = end > start ? end - start : 1;
            int scale = (span + 15) / 16;
            l = (span + scale - 1) / scale;
            a = (start / scale) % 16;
            if (a + l > 16) a = 16 - l;
            on = g_song.loop_on;
            snprintf(ls, sizeof ls, "%d-%d", start + 1, end);
            snprintf(bs, sizeof bs, "%d BARS", (g_song.loop_len + BAR_TICKS - 1) / BAR_TICKS);
        }
        text(F_BOLD, S_MD, rx, ry, TEXT, ls);
        text_r(F_SEMI, S_SM, rx + colw, ry, DIM, bs);
        int tx = rx, tw = colw, ty = ry + lh + u / 3, th2 = u * 3 / 4;
        fill(tx, ty, tw, th2, BG);
        for (int i = 0; i < 16; i++) {
            int bx = tx + tw * i / 16, bw = tw / 16 - 1;
            fill(bx, ty, bw < 1 ? 1 : bw, th2, i >= a && i < a + l ? (roll ? ACCENT : on ? WARN : LINE2) : LINE);
        }
        const char *state = roll ? "ACTIVE" : on ? "ON" : "OFF";
        rbox(rx + colw - u * 3, ty + th2 + u / 3, u * 3, lh + 2, u / 4, roll ? ACCENT : on ? WARN : LINE2);
        text_c(F_BOLD, S_SM, rx + colw - u * 3 / 2.f, ty + th2 + u / 3, roll || on ? BG : DIM, state);
        text(F_SEMI, S_SM, rx, ty + th2 + u / 3, DIM, roll ? "PLAY WINDOW" : "LOOP");
        hline(x + pad, y + h - u * 3 / 2, w - 2 * pad, LINE);
        text(F_SEMI, S_SM, x + pad, y + h - u * 5 / 4, DIM, "L3 reset zoom");
        text_r(F_SEMI, S_SM, x + w - pad, y + h - u * 5 / 4, DIM, roll ? "R3 song loop" : "R3 loop on/off");
    } else if (kind == 3) {
        int colw = (w - 3 * pad) / 2, left = x + pad, right_x = left + colw + pad;
        int row = cy + lh + u / 2, next = row + lh + u / 3;
        vline(right_x - pad / 2, cy, next + lh - cy, LINE);
        text_fit(F_BOLD, S_SM, left, cy, colw, TEXT, "LEFT STICK  ·  GRID");
        text_fit(F_BOLD, S_SM, right_x, cy, colw, TEXT, "RIGHT STICK  ·  SNAP");
        text(F_SEMI, S_SM, left, row, DIM, "X   DIVISION");
        text_r(F_BOLD, S_SM, left + colw, row, ACCENT, arrange_grid_name());
        text(F_SEMI, S_SM, left, next, DIM, "Y   MODE");
        text_r(F_BOLD, S_SM, left + colw, next, TEXT, g_ui.grid_auto ? "ADAPTIVE" : "FIXED");
        text(F_SEMI, S_SM, right_x, row, DIM, "X   TRIPLETS");
        text_r(F_BOLD, S_SM, right_x + colw, row, g_ui.grid_triplet ? ACCENT : DIM, g_ui.grid_triplet ? "ON" : "OFF");
        text(F_SEMI, S_SM, right_x, next, DIM, "Y   SNAP");
        text_r(F_BOLD, S_SM, right_x + colw, next, g_ui.grid_free ? DIM : ACCENT, g_ui.grid_free ? "OFF" : "ON");
        /* Two bars fit even the coarsest triplet exactly. */
        int foot = y + h - u * 5 / 4;
        int strip = next + lh + u / 3, width = w - 2 * pad;
        int height = foot - strip - u / 3;
        if (height > 2) {
            fill(left, strip, width, height, BG);
            if (!g_ui.grid_free) {
                int count = 2 * BAR_TICKS / arrange_snap_ticks();
                for (int i = 0; i < count; ++i) {
                    int a = width * i / count, b = width * (i+1) / count;
                    fill(left + a, strip, b-a-1, height, i % 2 ? LINE2 : ACCENT);
                }
            }
            vline(left + width / 2, strip - 1, height + 2, TEXT);
        }
        char info[64];
        snprintf(info, sizeof info, "STEP   %d %s", arrange_snap_ticks(), g_ui.grid_free ? "TICK" : "TICKS");
        text(F_BOLD, S_SM, left, foot, ACCENT, info);
        if (g_ui.grid_auto) {
            const char *density[] = {"WIDEST", "WIDE", "MEDIUM", "NARROW", "NARROWEST"};
            text_r(F_SEMI, S_SM, right_x + colw, foot, DIM, density[g_ui.grid_bias + 2]);
        } else text_r(F_SEMI, S_SM, right_x + colw, foot, DIM, "RELEASE R2 TO CLOSE");
    } else if (kind == 2) {
        int colw = (w - 3 * pad) / 2;
        text_fit(F_BOLD, S_SM, x + pad, cy, colw, TEXT, "LEFT STICK  \xC2\xB7  SENDS");
        text_fit(F_BOLD, S_SM, x + pad + colw + pad, cy, colw, TEXT, "RIGHT STICK  \xC2\xB7  LIVE EFFECTS");
        int yy = cy + lh + u / 2;
        char v[64];
        snprintf(v, sizeof v, "right  =  %s", FX_NAME[g_song.fx_type[0]]); text(F_SEMI, S_SM, x + pad, yy, DIM, v);
        snprintf(v, sizeof v, "up  =  %s", FX_NAME[g_song.fx_type[1]]); text(F_SEMI, S_SM, x + pad, yy + lh, DIM, v);
        snprintf(v, sizeof v, "up / down  =  %s / %s", LIVE_NAME[g_song.live_fx[6]], LIVE_NAME[g_song.live_fx[7]]); text_fit(F_SEMI, S_SM, x + pad + colw + pad, yy, colw, DIM, v);
        snprintf(v, sizeof v, "left / right  =  %s / %s", LIVE_NAME[g_song.live_fx[4]], LIVE_NAME[g_song.live_fx[5]]); text_fit(F_SEMI, S_SM, x + pad + colw + pad, yy + lh, colw, DIM, v);
    }
}

/* a line as a thin quad (two triangles) */
static void seg(float x0, float y0, float x1, float y1, float w, Col c) {
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.01f) return;
    float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    tri(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, c);
    tri(x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}
/* an automation lane drawn over a row: line, points, and (editing) the cursor */
static void env_draw(const Envelope *e, int lx, int x1, int y, int h, int sb, int bar_w, Col c, int edit, int cur) {
    if (e->n) {
        float px = -1, py = 0;
        double t0 = (double)sb * BAR_TICKS, tpp = (double)BAR_TICKS / bar_w;
        for (int x = lx; x <= x1; x += 3) {                 /* sample the line every 3 pixels */
            float v = env_value(e, t0 + (x - lx) * tpp);
            float yy = y + h - 2 - v / 127.f * (h - 4);
            if (px >= 0) seg(px, py, (float)x, yy, edit ? 2.5f : 1.5f, c);
            px = (float)x; py = yy;
        }
        for (int i = 0; i < e->n; i++) {
            int x = lx + (int)((e->pt[i].t - t0) / tpp);
            if (x < lx - 3 || x > x1 + 3) continue;
            int yy = y + h - 2 - e->pt[i].v * (h - 4) / 127;
            int r = edit ? (e->pt[i].t == cur ? 5 : 3) : 2;
            fill(x - r, yy - r, r * 2 + 1, r * 2 + 1, edit && e->pt[i].t == cur ? TEXT : c);
        }
    }
    if (edit) {
        int x = lx + (int)((cur - (double)sb * BAR_TICKS) * bar_w / BAR_TICKS);
        if (x >= lx && x <= x1) fill(x, y, 2, h, alpha(ACCENT, 230));
    }
}

ArrGeo g_arr_geo;
static void draw_arrange(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, hw = u * 7, rul = u * 6 / 5;
    int n = g_song.track_count > 0 ? g_song.track_count : 1;
    if (g_ui.track >= n) g_ui.track = n - 1;
    if (g_ui.track < 0) g_ui.track = 0;
    int lx = b.x + hw, lw = b.w - hw;
    static const int ZOOMS[] = { 1, 2, 3, 4, 6, 8 };
    int bar_w = u * ZOOMS[g_ui.zoom < 0 ? 0 : g_ui.zoom > 5 ? 5 : g_ui.zoom] / 2 + u / 2;
    int rh = arrange_rh(&b, u, n);
    int vis = (b.h - rul) / rh;
    if (vis < 1) vis = 1;
    if (g_ui.track < g_ui.track_scroll) g_ui.track_scroll = g_ui.track;
    if (g_ui.track >= g_ui.track_scroll + vis) g_ui.track_scroll = g_ui.track - vis + 1;
    int max_first = n > vis ? n - vis : 0;
    if (g_ui.track_scroll > max_first) g_ui.track_scroll = max_first;
    if (g_ui.track_scroll < 0) g_ui.track_scroll = 0;
    int first = g_ui.track_scroll;
    int visible = lw / bar_w;
    if (visible < 1) visible = 1;
    int focus = g_ui.arr_follow_play && atomic_load(&g_play.playing) ? (int)(play_tick() / BAR_TICKS) : g_ui.bar;
    if (focus < 0) focus = 0;
    if (focus < g_ui.scroll_bar) g_ui.scroll_bar = focus;
    if (focus >= g_ui.scroll_bar + visible) g_ui.scroll_bar = focus - visible + 1;
    int sb = g_ui.scroll_bar;
    fill(b.x, b.y, hw, rul, PANEL);
    char ts[32];
    if (g_ui.arr_snap || g_ui.arr_follow_play || g_ui.grid_auto || g_ui.grid_triplet || g_ui.grid_free || pad_grid()) {
        snprintf(ts, sizeof ts, "%s%s%s", g_ui.arr_follow_play ? "F " : "", g_ui.grid_auto ? "A " : "",
                 g_ui.grid_free ? "FREE" : arrange_grid_name());
    } else snprintf(ts, sizeof ts, "TRACKS %d", n);
    text_fit(F_BOLD, S_SM, b.x + g_lay.pad * 2, vcen(S_SM, b.y, rul), hw - 2*u - 3*g_lay.pad, DIM, ts);
    { char zs[16]; if (g_ui.track_zoom < 0) snprintf(zs, sizeof zs, "FIT"); else snprintf(zs, sizeof zs, "%du", 2 + g_ui.track_zoom);
      text_r(F_SEMI, S_SM, b.x + hw - g_lay.pad * 2, vcen(S_SM, b.y, rul), FAINT, zs); }
    ruler(lx, b.y, lw, rul, bar_w, sb);
    if (g_song.loop_len > 0) {
        int x0 = lx + (int)((double)(g_song.loop_start - sb * BAR_TICKS) * bar_w / BAR_TICKS);
        int x1 = x0 + (int)((double)g_song.loop_len * bar_w / BAR_TICKS);
        if (x0 < lx) x0 = lx;
        if (x1 > b.x + b.w) x1 = b.x + b.w;
        if (x1 > x0) {
            Col lc = g_song.loop_on ? WARN : LINE2;
            fill(x0, b.y + 1, x1 - x0, u / 3, lc);
            fill(x0, b.y, 3, u * 3 / 4, lc);
            fill(x1 - 3, b.y, 3, u * 3 / 4, lc);
            fill(x0, b.y, 2, b.h, alpha(lc, 55));
            fill(x1 - 2, b.y, 2, b.h, alpha(lc, 55));
            if (x1 - x0 > u * 3) {
                char lb[32];
                snprintf(lb, sizeof lb, "LOOP %d-%d", g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len + BAR_TICKS - 1) / BAR_TICKS);
                const char *tag = x1 - x0 > text_w(F_BOLD, S_SM, lb) + 8 ? lb : "LOOP";
                int width = (int)text_w(F_BOLD, S_SM, tag) + 8;
                if (width <= x1 - x0) {
                    geo_flush(); text_flush(); /* cover ruler numbers beneath the label */
                    fill(x0, b.y + 1, width, rul - 2, lc);
                    text(F_BOLD, S_SM, x0 + 4, vcen(S_SM, b.y, rul), g_song.loop_on ? BG : TEXT, tag);
                }
            }
            if (g_ui.arr_loop) frame(x0, b.y, x1 - x0, b.h, 2, ACCENT);
        }
    }
    for (int m = 0; m < g_song.mark_n; m++) {            /* 1.25 song markers: a flag on the ruler and a faint line */
        int x = lx + (int)((double)(g_song.mark_t[m] - sb * BAR_TICKS) * bar_w / BAR_TICKS);
        if (x < lx || x >= b.x + b.w) continue;
        int nx = m + 1 < g_song.mark_n ? lx + (int)((double)(g_song.mark_t[m + 1] - sb * BAR_TICKS) * bar_w / BAR_TICKS) : b.x + b.w;
        const char *nm = MARK_NAME[g_song.mark_name[m]];
        int tw = text_w(F_BOLD, S_SM, nm) + 8;
        fill(x, b.y, 2, b.h, alpha(ACCENT, 70));
        if (nx - x > tw) { rbox(x, b.y + rul - text_h(S_SM) - 2, tw, text_h(S_SM) + 2, u / 4, ACCENT); text(F_BOLD, S_SM, x + 4, b.y + rul - text_h(S_SM) - 1, BG, nm); }
        else fill(x, b.y + rul - u / 2, u / 2, u / 2, ACCENT);
    }
    int ty0 = b.y + rul;
    fill(lx, ty0, lw, b.h - rul, BG);
    g_arr_geo = (ArrGeo){ lx, ty0, bar_w, rh, sb, first, vis };
    ui_input_add(&g_ui_input, (UiControl){ .rect = { lx, b.y, lw, rul }, .id = UI_CTL_ARR_RULER });
    ui_input_add(&g_ui_input, (UiControl){ .rect = { lx, ty0, lw, b.h - rul }, .id = UI_CTL_ARR_CANVAS });
    /* Anchor to absolute ticks: whole-note triplets cross bar boundaries. */
    int step = arrange_snap_ticks();
    if (!g_ui.grid_free && step < BAR_TICKS) {
        int stride = step;
        while (stride * bar_w < 3 * BAR_TICKS) stride *= 2;
        int start = sb * BAR_TICKS;
        for (int tick = (start / stride + 1) * stride; tick < start + (visible + 1) * BAR_TICKS; tick += stride) {
            int x = lx + (tick - start) * bar_w / BAR_TICKS;
            if (x >= b.x + b.w) break;
            if (tick % BAR_TICKS) vline(x, ty0, b.h - rul, alpha(LINE, 145));
        }
    }
    for (int k = 0; lx + k * bar_w < b.x + b.w; k++)
        vline(lx + k * bar_w, ty0, b.h - rul, (sb + k) % 4 == 0 ? LINE2 : LINE);
    for (int t = first; t < n && t < first + vis; t++) {
        const Track *tr = &g_song.tr[t];
        int y = ty0 + (t - first) * rh;
        Col tc = TRACKC[t];
        int sel = g_ui.track == t;
        fill(b.x, y, hw, rh, sel ? PANEL2 : PANEL);
        fill(b.x, y, u / 4, rh, tc);
        int big = rh >= u * 2;
        text_fit(F_BOLD, big ? S_MD : S_SM, b.x + u / 2, y + (big ? rh * 0.1f : 1), hw - u * 3, sel ? TEXT : mixc(TEXT, DIM, 0.3f), tr->name);
        if (big) text_fit(F_SEMI, S_SM, b.x + u / 2, y + rh * 0.5f, hw - u * 3, DIM, PLG_NAME[plg_of(tr)]);
        int dx = b.x + hw - u * 2, bh = big ? u * 4 / 5 : rh / 2 - 1;
        int rx = dx - u - 2;
        rbox(rx, y + 2, u, bh, 3, tr->armed ? RECC : LINE);
        text_c(F_BOLD, S_SM, rx + u / 2.f, vcen(S_SM, y + 2, bh), tr->armed ? BG : DIM, "R");
        rbox(dx, y + 2, u, bh, 3, tr->mute ? MUTEC : LINE);
        text_c(F_BOLD, S_SM, dx + u / 2.f, vcen(S_SM, y + 2, bh), tr->mute ? BG : DIM, "M");
        rbox(dx, y + rh - bh - 3, u, bh, 3, tr->solo ? INFO : LINE);
        text_c(F_BOLD, S_SM, dx + u / 2.f, vcen(S_SM, y + rh - bh - 3, bh), tr->solo ? BG : DIM, "S");
        ui_input_add(&g_ui_input, (UiControl){ .rect = { b.x, y, hw, rh }, .id = UI_CTL_ARR_HEAD_BASE + t * 4 });
        ui_input_add(&g_ui_input, (UiControl){ .rect = { rx - 1, y, u + 2, bh + 4 }, .id = UI_CTL_ARR_HEAD_BASE + t * 4 + 1 });
        ui_input_add(&g_ui_input, (UiControl){ .rect = { dx - 1, y, u + 2, bh + 4 }, .id = UI_CTL_ARR_HEAD_BASE + t * 4 + 2 });
        ui_input_add(&g_ui_input, (UiControl){ .rect = { dx - 1, y + rh - bh - 5, u + 2, bh + 4 }, .id = UI_CTL_ARR_HEAD_BASE + t * 4 + 3 });
        int mh = (int)(g_meter[t] * (rh - 4));
        fill(b.x + hw - u * 3 / 5, y + 2, u / 4, rh - 4, LINE);
        if (mh > 0) fill(b.x + hw - u * 3 / 5, y + rh - 2 - (mh > rh - 4 ? rh - 4 : mh), u / 4, mh > rh - 4 ? rh - 4 : mh, g_meter[t] > 0.94f ? RECC : PLAYC);
        if (atomic_load(&g_play.ln_mode[t]) != LAUNCH_FOLLOW) fill(b.x + u / 4, y + rh - 3, hw - u, 2, ACCENT);
        hline(b.x, y + rh - 1, b.w, LINE);
    }
    if (first + vis < n || first > 0) {          /* there is more above / below */
        if (first > 0) text_r(F_SEMI, S_SM, b.x + hw - u / 2, ty0 + 1, FAINT, "\xE2\x86\x91");
        if (first + vis < n) text_r(F_SEMI, S_SM, b.x + hw - u / 2, b.y + b.h - text_h(S_SM) - 1, FAINT, "\xE2\x86\x93");
    }
    for (int ci = 0; ci < g_song.clip_top; ci++) {
        const Clip *c = &g_song.clip[ci];
        if (!c->used || c->track < first || c->track >= first + vis) continue;
        int x = lx + (int)((double)(c->start - sb * BAR_TICKS) * bar_w / BAR_TICKS), w = (int)((double)c->len * bar_w / BAR_TICKS);
        if (x >= b.x + b.w || x + w <= lx) continue;
        int clipl = x < lx ? lx - x : 0;
        int y = ty0 + (c->track - first) * rh + 2, h = rh - 5;
        Col tc = c->muted ? DIM : TRACKC[c->track];
        int vx = x + clipl, vw = w - clipl; if (vx + vw > b.x + b.w) vw = b.x + b.w - vx;
        if (vw < 2) continue;
        rbox(vx + 1, y, vw - 2, h, u / 5, mixc(BG, tc, 0.25f));
        int top = h > u * 2 ? u * 3 / 5 : 3;
        fill(vx + 1, y, vw - 2, top, mixc(BG, tc, 0.6f));
        if (top > 6 && w > u * 2) {
            char cn[64], fz[48];
            const char *nm = c->kind == CLIP_AUDIO && c->sample >= 0 ? g_samples[c->sample].name : g_song.tr[c->track].name;
            if (c->frozen) { snprintf(fz, sizeof fz, "FROZEN %s", g_song.tr[c->track].name); nm = fz; }
            else if (c->ndub) { snprintf(fz, sizeof fz, "+%d %.36s", c->ndub, nm); nm = fz; }
            if (c->link) snprintf(cn, sizeof cn, "%sL%d  %s", c->muted ? "M " : "", c->link, nm);
            else snprintf(cn, sizeof cn, "%s%s", c->muted ? "MUTE  " : "", nm);
            text_fit(F_BOLD, S_SM, x + 4 > lx ? x + 4 : lx + 2, y - 1, vw - 8, BG, cn);
        }
        if (c->link) fill(vx + 1, y + h - 3, vw - 2, 3, mixc(BG, tc, 0.9f));   /* linked: a solid foot */
        SDL_Rect body = { x + 2, y + top + 1, w - 4, h - top - 3 };
        SDL_Rect viewport = { lx, ty0, lw, b.h - rul }, body_clip;
        if (SDL_IntersectRect(&body, &viewport, &body_clip)) {
            clip_to(&body_clip);
            clip_body(c, ci, body.x, body.y, body.w, body.h, tc);
            clip_to(NULL);
        }
        if (g_ui.arr_group[ci]) {
            frame(vx, y - 1, vw, h + 2, 2, ACCENT);
            fill(vx, y, vw < 8 ? vw : 8, h < 6 ? h : 6, ACCENT);
        } else if (ci == g_ui.arr_sel_clip) frame(vx, y - 1, vw, h + 2, 2, ACCENT);
        else if (ci == g_ui.clip) frame(vx, y - 1, vw, h + 2, 1, TEXT);
    }
    for (int t = first; t < n && t < first + vis; t++) {   /* channel automation lanes, over the clips */
        int ed = g_ui.arr_env && g_ui.env_track == t;
        if (!g_song.tr[t].env.n && !ed) continue;
        SDL_Rect clipr = { lx, ty0, lw, b.h - rul }; clip_to(&clipr);
        env_draw(&g_song.tr[t].env, lx, b.x + b.w, ty0 + (t - first) * rh + 2, rh - 5, sb, bar_w, ed ? WARN : alpha(WARN, 150), ed, g_ui.env_pos);
        clip_to(NULL);
    }
    if (g_ui.arr_env && g_ui.env_track < 0) {             /* MASTER lane: across the whole timeline */
        fill(lx, ty0, lw, b.h - rul, alpha(BG, 150));
        env_draw(&g_song.menv, lx, b.x + b.w, ty0 + u, b.h - rul - u * 2, sb, bar_w, INFO, 1, g_ui.env_pos);
    }
    if (g_ui.arr_env) {                                    /* what is being edited, on the ruler */
        char es[64];
        const Envelope *e = g_ui.env_track < 0 ? &g_song.menv : &g_song.tr[g_ui.env_track].env;
        static const char *MN[3] = { "VOLUME", "FX A RETURN", "FX B RETURN" };
        float v = env_value(e, g_ui.env_pos);
        snprintf(es, sizeof es, "AUTO  %s  %s%s", g_ui.env_track < 0 ? "MASTER" : g_song.tr[g_ui.env_track].name,
                 g_ui.env_track < 0 ? MN[e->param < 3 ? e->param : 0] : track_param(g_ui.env_track, e->param), "");
        int tw = text_w(F_BOLD, S_SM, es) + u;
        rbox(b.x + b.w - tw - u / 2, b.y + 1, tw, rul - 2, 3, WARN);
        text(F_BOLD, S_SM, b.x + b.w - tw, vcen(S_SM, b.y + 1, rul - 2), BG, es);
        if (v >= 0) { char vs[16]; snprintf(vs, sizeof vs, "%d", (int)(v + 0.5f)); text(F_BOLD, S_SM, b.x + g_lay.pad * 2 + text_w(F_BOLD, S_SM, "TRACKS 16") + u, vcen(S_SM, b.y, rul), WARN, vs); }
    }
    int sel_y = ty0 + (g_ui.track - first) * rh;
    if (g_ui.arr_env) {
        if (g_ui.env_track >= first && g_ui.env_track < first + vis) frame(b.x + 1, ty0 + (g_ui.env_track - first) * rh + 1, hw - 2, rh - 2, 2, WARN);
    } else if (g_ui.arr_chan) {
        if (g_ui.track >= first && g_ui.track < first + vis) frame(b.x + 1, sel_y + 1, hw - 2, rh - 2, 2, ACCENT);
    } else {
        int x = lx + (g_ui.bar - sb) * bar_w + g_ui.arr_sub * bar_w / BAR_TICKS;
        if (g_ui.track >= first && g_ui.track < first + vis && x >= lx && x < b.x + b.w) {
            int ticks = 0, preview = arrange_preview(&ticks);
            int w = (int)((double)(preview ? ticks : arrange_snap_ticks()) * bar_w / BAR_TICKS);
            if (w < 4) w = 4;
            if (w > b.x + b.w - x) w = b.x + b.w - x;
            if (preview) {
                Col tint = preview > 0 ? ACCENT : WARN;
                fill(x, sel_y, w, rh - 1, alpha(tint, 80));
                frame(x, sel_y, w, rh - 1, 2, tint);
                const char *label = preview > 0 ? "PASTE" : "BLOCKED";
                if (w > text_w(F_BOLD, S_SM, label) + 8 && rh > text_h(S_SM) + 2)
                    text(F_BOLD, S_SM, x + 4, vcen(S_SM, sel_y, rh), TEXT, label);
            } else cursor_box(x, sel_y, w, rh - 1);
        }
    }
    int px = lx + (int)((play_tick() - sb * BAR_TICKS) * bar_w / BAR_TICKS);
    if (px >= lx && px < b.x + b.w) { fill(px, b.y, 2, b.h, alpha(TEXT, 220)); tri(px - u / 3, b.y, px + u / 3 + 2, b.y, px + 1, b.y + u / 2, TEXT); }
    draw_layer_hud(b);      /* on top of the arrangement, never behind clips */
}
