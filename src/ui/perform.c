/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- PERFORM ------------------------------------------------------------------------------ */
int perform_slots(int t, int out[NSCENES]);
int perform_cols(void);
/* One stick: where it is in the middle, the effect of each direction around it. Lit = heard now. */
static void live_stick(int side, int x, int y, int w, int h) {
    int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), held = g_ui.hold[side], focus = g_ui.perf_zone == 2 && !g_ui.pads ? g_ui.perf_fx : -1;
    const Track *tr = &g_song.tr[g_ui.track];
    rbox(x, y, w, h, u / 4, PANEL);
    text(F_BOLD, S_SM, x + p * 2, y + p, held ? ACCENT : DIM, side ? "RIGHT STICK" : "LEFT STICK");
    text_r(F_SEMI, S_SM, x + w - p * 2, y + p, held ? ACCENT : FAINT, held ? "HELD" : side ? "R3 holds" : "L3 holds");
    float v[2] = { atomic_load(&g_play.live[2 * side]) / 1000.f, -atomic_load(&g_play.live[2 * side + 1]) / 1000.f };
    int top = y + p * 2 + th, bh = h - th - 3 * p, ch = th * 2 + p, sw = (w - 2 * p) * 31 / 100, cx = x + w / 2, cy = top + bh / 2;
    SDL_Rect c[4] = { { x + p, cy - ch * 3 / 4, sw, ch * 3 / 2 }, { x + w - p - sw, cy - ch * 3 / 4, sw, ch * 3 / 2 }, { x + p, top, w - 2 * p, ch }, { x + p, top + bh - ch, w - 2 * p, ch } };
    ui_input_add(&g_ui_input, (UiControl){ .rect = { x, y, w, h }, .id = UI_CTL_STICK_BASE + side });
    if (!side || g_song.live_lane.n) {
        const char *label = side ? "CLEAR FX" : g_ui.live_writing ? "FX REC" : g_ui.live_arm ? "FX ARMED" : "REC FX";
        Col ink = !side && g_ui.live_arm ? RECC : g_song.live_lane.n ? ACCENT : TEXT;
        int left = x + 2*p + text_w(F_BOLD, S_SM, side ? "RIGHT STICK" : "LEFT STICK") + p;
        int right = x + w - 3*p - text_w(F_SEMI, S_SM, "R3 holds");
        if (right > left) {
            if (text_w(F_BOLD, S_SM, label) <= right - left) text_c(F_BOLD, S_SM, (left + right)/2, y + p, ink, label);
            else text_fit(F_BOLD, S_SM, left, y + p, right - left, ink, label);
            ui_input_add(&g_ui_input, (UiControl){ .rect = { left, y, right-left, top-y }, .id = UI_CTL_LIVE_BASE + LIVE_SLOTS + side });
        }
    }
    int r = (bh - 2 * ch) / 2 - p, rx = (w - 2 * p - 2 * sw) / 2 - p; if (r > rx) r = rx; if (r < 6) r = 6;
    disc(cx, cy, r, BG); hline(cx - r, cy, 2 * r, LINE2); vline(cx, cy - r, 2 * r, LINE2);
    { float dx = v[0], dy = -v[1], l = sqrtf(dx * dx + dy * dy); if (l > 1) { dx /= l; dy /= l; } disc(cx + dx * (r - 3), cy + dy * (r - 3), r / 4 + 2, held ? ACCENT : side ? TEXT : TRACKC[g_ui.track % 16]); }
    for (int k = 0; k < 4; k++) {
        int s = side * 4 + k, ty = g_song.live_fx[s], on = focus == s; float a = v[k >= 2] * (k == 0 || k == 3 ? -1 : 1); if (a < 0.05f) a = 0;
        const char *nm = LIVE_NAME[ty], *sub = ""; char b[24], l1[24];
        if (ty == LIVE_CHANNEL) { int q = tr->stick_p[k / 2]; nm = q < 8 ? macro_name(tr->engine, q) : PARAM_NAME[q % NPARAMS]; sub = tr->name; }
        else if (ty != LIVE_OFF) sub = live_setting_text(ty, g_song.live_set[s], b, sizeof b);
        rbox(c[k].x, c[k].y, c[k].w, c[k].h, u / 5, on ? PANEL2 : BG);
        if (a > 0 && ty != LIVE_OFF) {                       /* how much of it is on */
            Col lit = alpha(ty == LIVE_CHANNEL ? TRACKC[g_ui.track % 16] : ACCENT, 120);
            if (k == 0) fill(c[k].x + c[k].w - (int)(a * c[k].w), c[k].y, (int)(a * c[k].w), c[k].h, lit);
            else if (k == 1) fill(c[k].x, c[k].y, (int)(a * c[k].w), c[k].h, lit);
            else { int q = (int)(a * c[k].w); fill(cx - q / 2, c[k].y, q, c[k].h, lit); }
        }
        if (on) frame(c[k].x, c[k].y, c[k].w, c[k].h, 2, ACCENT);
        Col tc = ty == LIVE_OFF ? FAINT : TEXT; const char *sp = strchr(nm, ' ');
        if (k < 2) {                                         /* narrow: the name over two lines */
            int two = sp && text_w(F_BOLD, S_SM, nm) > c[k].w - 4, ly = c[k].y + (c[k].h - (two + 2) * th) / 2;
            if (two) { snprintf(l1, sizeof l1, "%.*s", (int)(sp - nm), nm); text_c(F_BOLD, S_SM, c[k].x + c[k].w / 2.f, ly, tc, l1); ly += th; nm = sp + 1; }
            if (text_w(F_BOLD, S_SM, nm) > c[k].w - 4) text_fit(F_BOLD, S_SM, c[k].x + 3, ly, c[k].w - 6, tc, nm); else text_c(F_BOLD, S_SM, c[k].x + c[k].w / 2.f, ly, tc, nm);
            if (text_w(F_SEMI, S_SM, sub) > c[k].w - 4) text_fit(F_SEMI, S_SM, c[k].x + 3, ly + th, c[k].w - 6, on ? ACCENT : DIM, sub); else text_c(F_SEMI, S_SM, c[k].x + c[k].w / 2.f, ly + th, on ? ACCENT : DIM, sub);
        } else { text_c(F_BOLD, S_SM, cx, c[k].y + p / 2, tc, nm); text_c(F_SEMI, S_SM, cx, c[k].y + p / 2 + th, on ? ACCENT : DIM, sub); }
        ui_input_add(&g_ui_input, (UiControl){ .rect = c[k], .id = UI_CTL_LIVE_BASE + s });
    }
}
static void draw_perform(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), kit = track_pads(&g_song.tr[g_ui.track]);
    int side = b.w * 24 / 100, gw = b.w - side - p, nw = u * 9 / 2, nt = g_song.track_count > 0 ? g_song.track_count : 1, all = perform_cols();
    if (side < u * 8) { side = u * 8; gw = b.w - side - p; }
    int bh = b.h * 43 / 100, gh = b.h - bh - p, rows = gh / (u * 2); if (rows > nt) rows = nt; if (rows < 1) rows = 1;
    int rh = gh / rows; if (rh > u * 3) rh = u * 3;
    int cols = (gw - nw) / (u * 5 / 2); if (cols > all) cols = all; if (cols < 1) cols = 1; int cw = (gw - nw) / cols;
    /* the clips: scrolls when there are more channels or columns than fit */
    if (g_ui.track < g_ui.perf_top) g_ui.perf_top = g_ui.track;
    if (g_ui.track >= g_ui.perf_top + rows) g_ui.perf_top = g_ui.track - rows + 1;
    if (g_ui.perf_top > nt - rows) g_ui.perf_top = nt - rows;
    if (g_ui.perf_top < 0) g_ui.perf_top = 0;
    if (g_ui.perf_col < g_ui.perf_left) g_ui.perf_left = g_ui.perf_col;
    if (g_ui.perf_col >= g_ui.perf_left + cols) g_ui.perf_left = g_ui.perf_col - cols + 1;
    if (g_ui.perf_left > all - cols) g_ui.perf_left = all - cols;
    if (g_ui.perf_left < 0) g_ui.perf_left = 0;
    double pt = play_tick(); int blink = (int)((int64_t)(now_seconds() * 4) & 1), run = atomic_load(&g_play.playing);
    for (int r = 0; r < rows; r++) {
        int t = g_ui.perf_top + r, y = b.y + r * rh, sl[NSCENES], n = perform_slots(t, sl);
        int mode = atomic_load(&g_play.ln_mode[t]), pend = atomic_load(&g_play.ln_pend[t]);
        const Track *tr = &g_song.tr[t]; Col tc = TRACKC[t % 16];
        rbox(b.x + 1, y + 1, nw - 3, rh - 3, 3, g_ui.track == t ? PANEL2 : PANEL);
        fill(b.x + 1, y + 1, u / 5, rh - 3, tc);
        text_fit(F_BOLD, S_SM, b.x + u / 3 + 1, y + (rh - 2 * th) / 2 + (rh < 2 * th ? th / 2 : 0), nw - u, tr->mute || mode == LAUNCH_STOP ? FAINT : TEXT, tr->name);
        if (rh >= 2 * th) text(F_SEMI, S_SM, b.x + u / 3 + 1, y + rh / 2, tr->mute ? MUTEC : mode == LAUNCH_STOP ? FAINT : mode == LAUNCH_FOLLOW ? DIM : tc, tr->mute ? "muted" : mode == LAUNCH_STOP ? "stopped" : mode == LAUNCH_FOLLOW ? "song" : "clip");
        { int mh = rh - 7, m = (int)(mh * (g_meter[t] > 1 ? 1 : g_meter[t])); fill(b.x + nw - u / 3 - 2, y + 3, 4, mh, BG); fill(b.x + nw - u / 3 - 2, y + 3 + mh - m, 4, m, g_meter[t] > .93f ? RECC : tc); }
        for (int q = 0; q < cols; q++) {
            int k = g_ui.perf_left + q, x = b.x + nw + q * cw;
            if (k >= n) { rbox(x + 1, y + 1, cw - 3, rh - 3, 3, alpha(PANEL, 130)); continue; }
            int ci = sl[k]; const Clip *c = &g_song.clip[ci];
            int on = !c->muted && (mode == ci || (mode == LAUNCH_FOLLOW && run && pt >= c->start && pt < c->start + c->len)), next = pend == ci;
            rbox(x + 1, y + 1, cw - 3, rh - 3, 3, on ? tc : mixc(BG, tc, next && blink ? 0.7f : 0.3f));
            char s[8]; if (c->muted) snprintf(s, sizeof s, "M"); else snprintf(s, sizeof s, "%d", c->start / BAR_TICKS + 1);
            text(F_BOLD, S_SM, x + 4, y + 3, on ? BG : mixc(TEXT, tc, 0.4f), s);
            if (on) tri(x + cw - u * 3 / 4, y + rh / 2 - u / 4, x + cw - u * 3 / 4, y + rh / 2 + u / 4, x + cw - u / 4, y + rh / 2, BG);
            if (on && run && mode == LAUNCH_FOLLOW && c->len > 0) fill(x + 3, y + rh - 6, (int)((cw - 7) * (pt - c->start) / c->len), 3, BG);
            if (!on && c->kind == CLIP_MIDI) for (int i = 0; i < c->nnotes && i < 48; i++) if (clip_in_window(c, c->notes[i].t)) {     /* what is in it */
                int nx = x + 4 + (int)((int64_t)(cw - 10) * (c->notes[i].t - c->region_start) / (c->len ? c->len : 1)), ny = y + rh - 6 - (c->notes[i].pitch % 24) * (rh - th - 10) / 24;
                fill(nx, ny, 2, 2, alpha(mixc(tc, TEXT, .3f), 190)); }
            ui_input_add(&g_ui_input, (UiControl){ .rect = { x, y, cw, rh }, .id = UI_CTL_CLIP_BASE + t * NSCENES + k });
        }
        if (g_ui.track == t && g_ui.perf_zone == 0) cursor_box(b.x + nw + (g_ui.perf_col - g_ui.perf_left) * cw, y, cw - 1, rh - 1);
    }
    if (nt > rows) { fill(b.x + gw - 2, b.y, 2, gh, LINE); fill(b.x + gw - 2, b.y + gh * g_ui.perf_top / nt, 2, gh * rows / nt, ACCENT); }
    if (all > cols) { int w = gw - nw; fill(b.x + nw, b.y + gh + 1, w, 2, LINE); fill(b.x + nw + w * g_ui.perf_left / all, b.y + gh + 1, w * cols / all, 2, ACCENT); }
    /* the cells beside them */
    static const char *HEADS[4] = { "LOOP", "RECORD", "LAUNCH", "PADS" };
    int sx = b.x + b.w - side, ch = gh / 4; char s[64];
    for (int k = 0; k < 4; k++) {
        int y = b.y + k * ch, on = g_ui.perf_zone == 1 && g_ui.perf_side == k && !g_ui.pads; Col c = TEXT; const char *tip = "";
        if (k == 0) { snprintf(s, sizeof s, "%d-%d", g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len) / BAR_TICKS); c = g_song.loop_on ? WARN : FAINT; tip = g_song.loop_on ? "on" : "off"; }
        else if (k == 1) { snprintf(s, sizeof s, "%s", g_ui.rec ? g_song.rec_src == REC_NOTES ? "NOTES" : "AUDIO" : "OFF"); c = g_ui.rec ? RECC : FAINT; tip = g_ui.rec ? "armed" : ""; }
        else if (k == 2) { snprintf(s, sizeof s, "%s", LAUNCH_NAME[g_song.launch_q]); tip = "clips start"; }
        else { if (kit) snprintf(s, sizeof s, "BANK %d", g_ui.sa_bank + 1); else snprintf(s, sizeof s, "OCT %d", g_ui.pad_oct); c = g_ui.pads ? ACCENT : FAINT; tip = g_ui.pads ? "on" : "off"; }
        rbox(sx, y + 1, side, ch - 3, u / 5, on ? PANEL2 : PANEL);
        if (on) frame(sx, y + 1, side, ch - 3, 2, ACCENT);
        text(F_SEMI, S_SM, sx + p * 2, y + p, DIM, HEADS[k]); text_r(F_SEMI, S_SM, sx + side - p * 2, y + p, c, tip);
        text_fit(F_BOLD, ch > th + text_h(S_LG) + p * 2 ? S_LG : S_MD, sx + p * 2, y + p + th, side - p * 4, c, s);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { sx, y, side, ch }, .id = UI_CTL_PERF_SIDE_BASE + k });
    }
    /* the sticks, then the pads */
    int by = b.y + b.h - bh, pw = b.w * 37 / 100;
    live_stick(0, b.x, by, pw - p, bh); live_stick(1, b.x + pw, by, pw - p, bh);
    int px = b.x + 2 * pw, pwid = b.w - 2 * pw;
    rbox(px, by, pwid, bh, u / 4, PANEL);
    text(F_BOLD, S_SM, px + p * 2, by + p, g_ui.pads ? ACCENT : DIM, "PADS"); text_r(F_SEMI, S_SM, px + pwid - p * 2, by + p, g_ui.pads ? ACCENT : FAINT, g_ui.pads ? "L2 off" : "L2 on");
    static const char *PL[8] = { "LEFT", "DOWN", "RIGHT", "UP", "Y", "B", "A", "X" };
    static const int PB[8] = { B_LEFT, B_DOWN, B_RIGHT, B_UP, B_Y, B_B, B_A, B_X };
    int pcw = (pwid - 2 * p) / 2, pch = (bh - th - 3 * p) / 4;
    for (int k = 0; k < 8; k++) {
        int x = px + p + k / 4 * pcw, y = by + th + 2 * p + k % 4 * pch, down = g_ui.pads && g_pad.down[PB[k]] && g_pad.layer_at_press[PB[k]] < 0;
        rbox(x + 1, y + 1, pcw - 3, pch - 3, u / 5, down ? ACCENT : g_ui.pads ? PANEL2 : BG);
        text(F_SEMI, S_SM, x + 5, y + 3, down ? BG : FAINT, PL[k]);
        if (kit) text_fit(F_BOLD, S_SM, x + 5, y + 3 + th, pcw - 10, down ? BG : g_ui.pads ? TEXT : DIM, smp_slices(&g_song.tr[g_ui.track]) ? (snprintf(s, sizeof s, "SLICE %d", k + 8 * g_ui.sa_bank + 1), s) : sa_pad_names[k + 8 * g_ui.sa_bank]);
        else { static const char *NN[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; int n = perform_note(k); snprintf(s, sizeof s, "%s%d", NN[n % 12], n / 12 - 1); text(F_BOLD, S_SM, x + 5, y + 3 + th, down ? BG : g_ui.pads ? TEXT : DIM, s); }
        ui_input_add(&g_ui_input, (UiControl){ .rect = { x, y, pcw, pch }, .id = UI_CTL_PERF_PAD_BASE + k });
    }
}
