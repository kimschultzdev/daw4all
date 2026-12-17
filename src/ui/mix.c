/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- MIX ------------------------------------------------------------------------------------ */
static int mix_vis_count(void) {
    int n = g_song.track_count - g_ui.mix_bank;
    if (n > 8) n = 8;
    if (n < 1) n = 1;
    return n;
}
static int mix_vis_ch(int strip, int nv) {
    if (strip < nv) return g_ui.mix_bank + strip;
    if (strip == nv) return MIX_FX_A;
    if (strip == nv + 1) return MIX_FX_B;
    return MIX_MASTER;
}
static void draw_mix(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad;
    if (g_ui.mix_bank < 0) g_ui.mix_bank = 0;
    if (g_ui.mix_ch >= 0) {
        if (g_ui.mix_ch < g_ui.mix_bank) g_ui.mix_bank = (g_ui.mix_ch / 8) * 8;
        else if (g_ui.mix_ch >= g_ui.mix_bank + 8) g_ui.mix_bank = (g_ui.mix_ch / 8) * 8;
    }
    if (g_ui.mix_bank > g_song.track_count - 1) g_ui.mix_bank = (g_song.track_count - 1) / 8 * 8;
    int nv = mix_vis_count();
    int n = nv + 3, sw = (b.w - p) / n;
    /* 1.25: 7 knobs on a channel. Screen order -> row: COMP 0, DUCK 12, SEND A 1, SEND B 2, EQ LO 3, EQ MID 11, EQ HI 4 */
    static const char *TR[7] = { "COMP", "DUCK", "SEND A", "SEND B", "EQ LO", "EQ MID", "EQ HI" };
    static const int KROW[7] = { 0, 12, 1, 2, 3, 11, 4 };
    static const int KPAR[7] = { P_COMP, P_DUCK, P_SENDA, P_SENDB, P_EQLO, P_EQMID, P_EQHI };
    static const char *FA[3] = { "DLY TIME", "DLY FB", "RETURN" };
    static const char *FB[3] = { "REV SIZE", "REV DAMP", "RETURN" };
    int th = text_h(S_SM);
    int kr = sw * 3 / 10; if (kr > u * 4 / 5) kr = u * 4 / 5;
    int y_knob0 = b.y + u * 3 / 2, kstep = kr * 2 + th + 1;
    int y_pan = y_knob0 + 7 * kstep, y_fad = y_pan + u + p, y_ms = b.y + b.h - u * 3 / 2 - p;
    int fh = y_ms - y_fad - p - th;
    for (int strip = 0; strip < n; strip++) {
        int ch = mix_vis_ch(strip, nv);
        int x = b.x + p + strip * sw, w = sw - p, sel = g_ui.mix_ch == ch;
        int is_tr = ch >= 0, is_a = ch == MIX_FX_A, is_b = ch == MIX_FX_B, is_m = ch == MIX_MASTER;
        Col tc = is_tr ? TRACKC[ch] : is_a ? GREEN : is_b ? PURPLE : WARN;
        rbox(x, b.y + p, w, b.h - 2 * p, u / 4, sel ? PANEL2 : PANEL);
        fill(x, b.y + p, w, 3, tc);
        const char *name = is_tr ? g_song.tr[ch].name : is_a ? "FX A" : is_b ? "FX B" : "MASTER";
        text_fit(F_BOLD, S_SM, x + 3, b.y + p + 4, w - 6, TEXT, name);
        int qa[13]; for (int i = 0; i < 13; i++) qa[i] = -1;    /* stick axis on each row of this strip */
        if (sel) { int q[4]; mix_quad_rows(ch, g_ui.mix_row, q); for (int i = 0; i < 4; i++) if (q[i] >= 0 && q[i] < 13) qa[q[i]] = i; }
        for (int k = 0; k < 7; k++) {
            int r = is_tr ? KROW[k] : k;                        /* FX and MASTER keep rows 0..2 in the top places */
            int cy = y_knob0 + k * kstep + kr, cx = x + w / 2;
            int v = -1; const char *lab = TR[k];
            if (is_tr) v = g_song.tr[ch].p[KPAR[k]];
            else if (is_a && k < 3) { const uint8_t V[3] = { g_song.dly_time, g_song.dly_fb, g_song.ret_a }; v = V[k]; lab = FA[k]; }
            else if (is_b && k < 3) { const uint8_t V[3] = { g_song.rev_size, g_song.rev_damp, g_song.ret_b }; v = V[k]; lab = FB[k]; }
            else if (is_m && k == 0) { v = g_song.comp; lab = "COMP"; }
            if (v < 0) continue;
            int s2 = sel && g_ui.mix_row == r;
            arc(cx, cy, kr, kr * 0.3f, -2.35f, 2.35f, LINE2);
            Col kc = is_tr ? (r == 0 || r == 12 ? WARN : r == 1 ? GREEN : r == 2 ? PURPLE : tc) : tc;
            if (is_tr && (r == 3 || r == 4 || r == 11)) {     /* EQ knobs: centred, the arc grows from 12 o'clock */
                float m0 = 0, m1 = 4.7f * (v - 64) / 127;
                arc(cx, cy, kr, kr * 0.3f, m1 < 0 ? m1 : m0, m1 < 0 ? m0 : m1, kc);
            } else arc(cx, cy, kr, kr * 0.3f, -2.35f, -2.35f + 4.7f * v / 127, kc);
            if (is_tr && r == 12 && duck_source(&g_song) == ch) text_c(F_BOLD, S_SM, cx, cy - th / 2, WARN, "SRC");
            if (s2) frame(cx - kr - 3, cy - kr - 3, 2 * kr + 6, 2 * kr + 6 + th, 2, ACCENT);
            text_c(F_SEMI, S_SM, cx, cy + kr, s2 ? TEXT : FAINT, lab);
            if (qa[r] >= 0) axis_tag(cx, cy - th / 2, qa[r], s2 ? ACCENT : TEXT);
        }
        if (is_tr) {                                           /* pan bar */
            int pv = g_song.tr[ch].p[P_PAN], s2 = sel && g_ui.mix_row == 5;
            fill(x + 4, y_pan + u / 3, w - 8, u / 3, LINE);
            fill(x + 4 + (w - 12) * pv / 127, y_pan + u / 6, 4, u * 2 / 3, s2 ? ACCENT : TEXT);
            if (s2) frame(x + 2, y_pan, w - 4, u, 1, ACCENT);
            if (qa[5] >= 0) { rbox(x + 3, y_pan, th * 2, u, 2, PANEL2); axis_tag(x + 3 + th, y_pan + (u - th) / 2, qa[5], s2 ? ACCENT : TEXT); }
        }
        if (is_tr || is_m) {
            int vol = is_tr ? g_song.tr[ch].p[P_VOL] : g_song.master_vol;
            float m = is_tr ? g_meter[ch] : g_meter[MAX_TRACKS];
            int s2 = sel && g_ui.mix_row == 6;
            int fx = x + w / 4, mx = x + w * 5 / 8;
            fill(fx, y_fad, 4, fh, LINE);
            int ky = y_fad + fh - fh * vol / 127;
            rbox(fx - w / 8, ky - 4, w / 4 + 4, 9, 2, s2 ? ACCENT : TEXT);
            fill(mx, y_fad, w / 6, fh, BG);
            int mh = (int)(fh * (m > 1 ? 1 : m));
            if (mh > 0) fill(mx, y_fad + fh - mh, w / 6, mh, m > 0.94f ? RECC : PLAYC);
            if (s2) frame(x + 2, y_fad - 4, w - 4, fh + 8, 1, ACCENT);
            if (qa[6] >= 0) axis_tag(x + 3 + th, y_fad + 2, qa[6], s2 ? ACCENT : TEXT);
            char db[12];
            float g = vol * 1.27f / 127; g *= g;
            if (g < 0.0001f) snprintf(db, sizeof db, "-inf"); else snprintf(db, sizeof db, "%+.1f", 20 * log10f(g));
            text_c(F_SEMI, S_SM, x + w / 2.f, y_fad + fh + 1, DIM, db);
        }
        if (is_tr) {
            const Track *tr = &g_song.tr[ch];
            static const char *BL[4] = { "R", "M", "S", "A" };
            int bw = (w - 10) / 4;
            for (int k = 0; k < 4; k++) {
                int bx = x + 3 + k * (bw + 2), row = 7 + k;
                int on = k == 0 ? tr->armed : k == 1 ? tr->mute : k == 2 ? tr->solo : tr->auto_write;
                Col c = k == 0 ? RECC : k == 1 ? MUTEC : k == 2 ? INFO : ACCENT;
                rbox(bx, y_ms, bw, u * 5 / 4, 3, on ? c : LINE);
                text_c(F_BOLD, S_SM, bx + bw / 2.f, vcen(S_SM, y_ms, u * 5 / 4), on ? BG : DIM, BL[k]);
                if (sel && g_ui.mix_row == row) frame(bx - 1, y_ms - 1, bw + 2, u * 5 / 4 + 2, 2, ACCENT);
            }
        }
    }
    if (g_song.track_count > 8) {                         /* which bank is showing */
        char s[24]; snprintf(s, sizeof s, "%d-%d", g_ui.mix_bank + 1, g_ui.mix_bank + nv);
        text_r(F_SEMI, S_SM, b.x + b.w - p, b.y + 2, FAINT, s);
    }
}
