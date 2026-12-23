/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- PERFORM ------------------------------------------------------------------------------ */
int perform_slots(int t, int out[NSCENES]);
static void stick_pad(int x, int y, int w, int h, int sx, int sy, const char *title, const char *lx, const char *ly, Col c) {
    int u = g_lay.u;
    rbox(x, y, w, h, u / 4, PANEL);
    text(F_BOLD, S_SM, x + u / 2, y + u / 4, DIM, title);
    int r = (h - u * 2) / 2 < w / 2 - u ? (h - u * 2) / 2 : w / 2 - u;
    int cx = x + w / 2, cy = y + u + (h - u) / 2;
    /* Density mockup: keep the FX pad visible without dominating the panel. */
    r = r * 3 / 4;
    disc(cx, cy, r, BG);
    hline(cx - r, cy, 2 * r, LINE); vline(cx, cy - r, 2 * r, LINE);
    disc(cx + sx * r / 1000, cy + sy * r / 1000, u / 2, c);
    text_c(F_SEMI, S_SM, cx, cy - r - text_h(S_SM) + 2, FAINT, ly);
    text(F_SEMI, S_SM, x + u / 3, cy - text_h(S_SM) / 2, FAINT, lx);
}

static void draw_perform(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad;
    int side = b.w / 4, gw = b.w - side - p, nw = u * 4;
    int nt = g_song.track_count > 0 ? g_song.track_count : 1;
    int gh = b.h * 58 / 100, rh = gh / nt, cw = (gw - nw) / NSCENES;
    double pt = play_tick();
    int blink = (int)((int64_t)(now_seconds() * 4) & 1);
    for (int t = 0; t < nt; t++) {
        int y = b.y + t * rh, sl[NSCENES], n = perform_slots(t, sl);
        int mode = atomic_load(&g_play.ln_mode[t]), pend = atomic_load(&g_play.ln_pend[t]);
        Col tc = TRACKC[t];
        fill(b.x, y, nw, rh - 1, g_ui.track == t ? PANEL2 : PANEL);
        fill(b.x, y, u / 5, rh - 1, tc);
        text_fit(F_BOLD, S_SM, b.x + u / 3, vcen(S_SM, y, rh), nw - u / 2, mode == LAUNCH_STOP ? FAINT : TEXT, g_song.tr[t].name);
        for (int k = 0; k < NSCENES; k++) {
            int x = b.x + nw + k * cw;
            if (k >= n) { rbox(x + 2, y + 2, cw - 4, rh - 5, 3, PANEL); continue; }
            int ci = sl[k];
            const Clip *c = &g_song.clip[ci];
            int playing_now = mode == ci || (mode == LAUNCH_FOLLOW && atomic_load(&g_play.playing) && pt >= c->start && pt < c->start + c->len);
            int pending = pend == ci;
            rbox(x + 2, y + 2, cw - 4, rh - 5, 3, playing_now ? tc : mixc(BG, tc, pending && blink ? 0.7f : 0.3f));
            if (playing_now) tri(x + cw / 2 - u / 4, y + rh / 2 - u / 4, x + cw / 2 - u / 4, y + rh / 2 + u / 4, x + cw / 2 + u / 4, y + rh / 2, BG);
            else { char s[8]; snprintf(s, sizeof s, "%d", c->start / BAR_TICKS + 1); text_c(F_SEMI, S_SM, x + cw / 2.f, vcen(S_SM, y, rh), mixc(TEXT, tc, 0.4f), s); }
        }
        if (g_ui.track == t) cursor_box(b.x + nw + g_ui.perf_col * cw + 1, y + 1, cw - 2, rh - 3);
    }
    /* side panel: loop, record, tempo */
    int sx = b.x + b.w - side, sy = b.y;
    rbox(sx, sy, side, gh - p, u / 4, PANEL);
    char s[64]; int ly = sy + u / 3;
    text(F_SEMI, S_SM, sx + u / 2, ly, DIM, "LOOP"); ly += text_h(S_SM);
    snprintf(s, sizeof s, "%s %d-%d", g_song.loop_on ? "ON" : "off", g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len) / BAR_TICKS);
    text(F_BOLD, S_LG, sx + u / 2, ly, g_song.loop_on ? WARN : TEXT, s); ly += text_h(S_LG) + u / 2;
    text(F_SEMI, S_SM, sx + u / 2, ly, DIM, "RECORD"); ly += text_h(S_SM);
    text(F_BOLD, S_LG, sx + u / 2, ly, g_ui.rec ? RECC : TEXT, g_ui.rec ? (g_song.rec_src == REC_NOTES ? "ARMED" : "ARMED AUDIO") : "off"); ly += text_h(S_LG) + u / 2;
    text(F_SEMI, S_SM, sx + u / 2, ly, DIM, "LAUNCH"); ly += text_h(S_SM);
    text(F_BOLD, S_MD, sx + u / 2, ly, TEXT, "next bar"); ly += text_h(S_MD) + u / 2;
    text(F_SEMI, S_SM, sx + u / 2, ly, DIM, "PADS"); ly += text_h(S_SM);
    int kit = track_kit(&g_song.tr[g_ui.track]);
    if (kit) snprintf(s,sizeof s,"%s   BANK %d",g_ui.pads ? "DRUMS" : "off",g_ui.sa_bank+1);
    else snprintf(s, sizeof s, "%s  oct %d", g_ui.pads ? "ON" : "off", g_ui.pad_oct);
    text(F_BOLD, S_MD, sx + u / 2, ly, g_ui.pads ? ACCENT : TEXT, s);
    /* bottom: sticks + pads */
    int by = b.y + gh, bh = b.h - gh;
    int pw = b.w / 3 - p;
    const Track *tr = &g_song.tr[g_ui.track];
    char t1[40], t2[40];
    snprintf(t1, sizeof t1, "L STICK \xC2\xB7 %s", tr->name);
    stick_pad(b.x, by, pw, bh, atomic_load(&g_play.stick[0]), atomic_load(&g_play.stick[1]), t1,
              tr->stick_p[0] < 8 ? macro_name(tr->engine, tr->stick_p[0]) : PARAM_NAME[tr->stick_p[0] % NPARAMS],
              tr->stick_p[1] < 8 ? macro_name(tr->engine, tr->stick_p[1]) : PARAM_NAME[tr->stick_p[1] % NPARAMS], TRACKC[g_ui.track]);
    snprintf(t2, sizeof t2, "R STICK \xC2\xB7 MASTER FX");
    stick_pad(b.x + pw + p, by, pw, bh, atomic_load(&g_play.stick[2]), atomic_load(&g_play.stick[3]), t2, "ROLL  ECHO", "HPF / LPF", ACCENT);
    int px = b.x + 2 * (pw + p), pwid = b.w - 2 * (pw + p);
    rbox(px, by, pwid, bh, u / 4, PANEL);
    text(F_BOLD, S_SM, px + u / 2, by + u / 4, g_ui.pads ? ACCENT : DIM, g_ui.pads ? "PADS (L2 off)" : "PADS (L2 on)");
    static const char *PL[8] = { "LEFT", "DOWN", "RIGHT", "UP", "Y", "B", "A", "X" };
    static const int PB[8] = { B_LEFT, B_DOWN, B_RIGHT, B_UP, B_Y, B_B, B_A, B_X };
    int cols = 4, pcw = (pwid - u) / cols, pch = (bh - u * 2) / 2;
    for (int k = 0; k < 8; k++) {
        int x = px + u / 2 + (k % cols) * pcw, y = by + u * 3 / 2 + (k / cols) * pch;
        int down = g_ui.pads && g_pad.down[PB[k]] && g_pad.layer_at_press[PB[k]] < 0;
        rbox(x + 2, y + 2, pcw - 4, pch - 4, u / 4, down ? ACCENT : g_ui.pads ? PANEL2 : PANEL);
        text_c(F_BOLD, S_SM, x + pcw / 2.f, vcen(S_SM, y, pch) - (kit ? text_h(S_SM)/2 : 0), down ? BG : g_ui.pads ? TEXT : FAINT, PL[k]);
        if (kit) text_c(F_BOLD,S_SM,x+pcw/2.f,vcen(S_SM,y,pch)+text_h(S_SM)/2,down ? BG : TRACKC[3],sa_pad_names[k+8*g_ui.sa_bank]);
    }
}
