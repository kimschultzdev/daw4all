/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- MIX ------------------------------------------------------------------------------------
 * Every strip is mix_strip_w() wide, however many channels the song has. The channels scroll; FX A,
 * FX B and MASTER stay at the right. What a row is and does: edit/mix.c. */
static int mix_strips(void) { int n = g_lay.body.w / (g_lay.u * 7 / 2); return n < 5 ? 5 : n; }     /* that fit on this screen */
static int mix_strip_w(void) { return (g_lay.body.w - g_lay.pad) / mix_strips(); }
int mix_fit(void) { return mix_strips() - 3; }
static void mix_hit(int ch, int row, int x, int y, int w, int h) { ui_input_add(&g_ui_input, (UiControl){ .rect = { x, y, w, h }, .id = UI_CTL_MIX_BASE + (ch + 4) * 16 + row }); }
static void draw_fader(int ch, int row, int x, int w, int y, int h, int v, float db, float level, int sel, int axis) {
    int u = g_lay.u, th = text_h(S_SM), fx = x + w * 3 / 10, mx = x + w * 5 / 8, mw = w / 5, kw = w * 3 / 8;
    fill(fx, y, 4, h, LINE);
    for (int k = 0; k < 4; k++) {                              /* 0, -6, -12, -24 dB beside the meter */
        static const int DB[4] = { 0, 6, 12, 24 };
        fill(mx - 4, y + h * DB[k] / 42, 3, 1, DB[k] == 6 ? DIM : FAINT);
    }
    fill(mx, y, mw, h, BG);
    if (level > 1) level = 1;
    const int a = (int)(h * (level < .72f ? level : .72f)), b = (int)(h * (level < .93f ? level : .93f)), c = (int)(h * level);   /* -12 and -3 dB */
    if (a > 0) fill(mx, y + h - a, mw, a, PLAYC);
    if (b > a) fill(mx, y + h - b, mw, b - a, WARN);
    if (c > b) fill(mx, y + h - c, mw, c - b, RECC);
    int ky = y + h - h * v / 127;
    rbox(fx + 2 - kw / 2, ky - u / 4, kw, u / 2, 2, sel ? ACCENT : TEXT);
    fill(fx + 2 - kw / 2, ky, kw, 1, BG);
    if (sel) frame(x + 2, y - 5, w - 4, h + 10, 1, ACCENT);
    if (axis >= 0) axis_tag(x + 3 + th, y + 2, axis, sel ? ACCENT : TEXT);
    char s[12]; if (db < -60) snprintf(s, sizeof s, "-inf"); else snprintf(s, sizeof s, "%+.1f", db);
    text_c(F_SEMI, S_SM, x + w / 2.f, y + h + 4, sel ? TEXT : DIM, s);
    mix_hit(ch, row, x, y - 5, w, h + 10);
}
static struct { int ch, x, w; } g_strip[64]; static int g_nstrip;      /* what is on screen, for the tests */
void mix_log(void) { d4a_log("test: strips begin"); for (int i = 0; i < g_nstrip; i++) d4a_log("test: strip ch=%d x=%d w=%d", g_strip[i].ch, g_strip[i].x, g_strip[i].w); }
static void draw_strip(int ch, int x, int w) {
    static const char *KN[13] = { "COMP", "SEND A", "SEND B", "EQ LO", "EQ HI", 0, 0, 0, 0, 0, 0, "EQ MID", "DUCK" };
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), sel = g_ui.mix_ch == ch, is_tr = ch >= 0, k_fx = ch == MIX_FX_B, is_fx = ch == MIX_FX_A || ch == MIX_FX_B;
    int top = b.y + p, h = b.h - 2 * p - u / 3;
    if (g_nstrip < 64) { g_strip[g_nstrip].ch = ch; g_strip[g_nstrip].x = x; g_strip[g_nstrip++].w = w; }
    Col tc = is_tr ? TRACKC[ch % 16] : ch == MIX_FX_A ? GREEN : is_fx ? PURPLE : WARN;
    if (ch == MIX_ADD) {
        rbox(x, top, w, h, u / 4, sel ? PANEL2 : alpha(PANEL, 110));
        if (sel) frame(x, top, w, h, 2, ACCENT);
        text_c(F_BOLD, S_LG, x + w / 2.f, top + h / 2 - text_h(S_LG), sel ? ACCENT : FAINT, "+");
        text_c(F_SEMI, S_SM, x + w / 2.f, top + h / 2 + p, sel ? TEXT : FAINT, "CHANNEL");
        mix_hit(ch, 0, x, top, w, h);
        return;
    }
    rbox(x, top, w, h, u / 4, sel ? PANEL2 : PANEL);
    fill(x, top, w, 3, tc);
    mix_hit(ch, 15, x, top, w, h);                             /* anywhere on the strip selects it */
    text_fit(F_BOLD, S_SM, x + 4, top + 4, w - 8, TEXT, is_tr ? g_song.tr[ch].name : ch == MIX_FX_A ? "FX A" : is_fx ? "FX B" : "MASTER");
    int kr = w * 3 / 10; if (kr > u * 4 / 5) kr = u * 4 / 5;
    int y0 = b.y + u * 3 / 2, y_ms = top + h - u * 5 / 4 - p, under = u + p + 4 + th + p + 4;
    { int most = ((y_ms - y0 - under - h / 5) / 7 - th - 1) / 2; if (kr > most) kr = most < u / 3 ? u / 3 : most; }       /* a fader keeps a fifth of the strip */
    int step = kr * 2 + th + 1, y_pan = y0 + 7 * step, y_fad = y_pan + u + p + 4, fh = y_ms - y_fad - th - p - 4;
    if (ch == MIX_MASTER) {
        int level = master_lufs10(), yy = y0 + 2 * step;
        char db[24];
        if (level == -990) snprintf(db, sizeof db, "--");
        else snprintf(db, sizeof db, "%.1f", level / 10.f);
        text_c(F_SEMI, S_SM, x+w/2, yy, DIM, "LUFS-M");
        text_c(F_BOLD, S_MD, x+w/2, yy+th+2, WARN, db);
    }
    int rows[13], n = mix_rows(ch, rows), q[4], slot = 0;
    mix_quad_rows(ch, g_ui.mix_row, q);
    char s[48];
    for (int i = 0; i < n; i++) {
        int r = rows[i], on = sel && g_ui.mix_row == r, axis = -1;
        if (sel && mix_duck_button() < 0) for (int k = 0; k < 4; k++) if (q[k] == r) axis = k;
        const uint8_t *ref = mix_ref(ch, r);
        if (is_fx && r == MIX_FX_TYPE) {                       /* which effect: its name, over two lines if it has two words */
            int ty = g_song.fx_type[k_fx], bh = th * 2 + p * 2; const char *nm = FX_NAME[ty], *sp = strchr(nm, ' ');
            rbox(x + 3, y0, w - 6, bh, u / 5, on ? mixc(tc, PANEL2, .55f) : BG);
            if (on) frame(x + 3, y0, w - 6, bh, 2, ACCENT);
            if (sp) { snprintf(s, sizeof s, "%.*s", (int)(sp - nm), nm); text_c(F_BOLD, S_SM, x + w / 2.f, y0 + p, on ? TEXT : tc, s); text_c(F_BOLD, S_SM, x + w / 2.f, y0 + p + th, on ? TEXT : tc, sp + 1); }
            else text_c(F_BOLD, S_SM, x + w / 2.f, y0 + p + th / 2, on ? TEXT : tc, nm);
            snprintf(s, sizeof s, "%d / %d", ty + 1, NFX); text_c(F_SEMI, S_SM, x + w / 2.f, y0 + bh + 1, FAINT, s);
            mix_hit(ch, r, x, y0, w, bh);
        } else if ((is_tr && r == 6) || (is_fx && r == 2) || (ch == MIX_MASTER && r == 6)) {
            float g = is_fx ? *ref / 127.f * 1.25f : *ref * .01f * *ref * .01f;
            draw_fader(ch, r, x, w, y_fad, fh, *ref, 20 * log10f(g + 1e-6f), g_meter[is_tr ? ch : is_fx ? MAX_TRACKS + 1 + k_fx : MAX_TRACKS], on, axis);
        } else if (is_tr && r == 5) {                          /* pan */
            fill(x + 4, y_pan + u / 3, w - 8, u / 3, LINE);
            fill(x + w / 2, y_pan + u / 4, 1, u / 2, DIM);
            fill(x + 4 + (w - 12) * *ref / 127, y_pan + u / 6, 4, u * 2 / 3, on ? ACCENT : TEXT);
            if (on) frame(x + 2, y_pan, w - 4, u, 1, ACCENT);
            if (axis >= 0) { rbox(x + 3, y_pan, th * 2, u, 2, PANEL2); axis_tag(x + 3 + th, y_pan + (u - th) / 2, axis, on ? ACCENT : TEXT); }
            mix_hit(ch, r, x, y_pan, w, u);
        } else if (is_tr && r >= 7 && r <= 10) {               /* record arm, mute, solo, automation */
            static const char *BL[4] = { "R", "M", "S", "A" };
            const Track *tr = &g_song.tr[ch]; int k = r - 7, bw = (w - 10) / 4, bx = x + 3 + k * (bw + 1), lit = k == 0 ? tr->armed : k == 1 ? tr->mute : k == 2 ? tr->solo : tr->auto_write;
            rbox(bx, y_ms, bw, u * 5 / 4, 3, lit ? k == 0 ? RECC : k == 1 ? MUTEC : k == 2 ? INFO : ACCENT : LINE);
            text_c(F_BOLD, S_SM, bx + bw / 2.f, vcen(S_SM, y_ms, u * 5 / 4), lit ? BG : DIM, BL[k]);
            if (on) frame(bx - 1, y_ms - 1, bw + 2, u * 5 / 4 + 2, 2, ACCENT);
            mix_hit(ch, r, bx, y_ms, bw, u * 5 / 4);
        } else {                                               /* a knob; an effect's also says its value, because it is not always the same thing */
            int cx = x + w / 2, cy = is_fx ? y0 + th * 4 + p * 2 + kr + slot * (step + th + p) : y0 + slot * step + kr, v = *ref, eq = is_tr && (r == 3 || r == 4 || r == 11);
            Col kc = is_tr ? (r == 0 || r == 12 ? WARN : r == 1 ? GREEN : r == 2 ? PURPLE : tc) : tc;
            const float a0 = eq ? 0 : -2.35f, a1 = eq ? 4.7f * (v - 64) / 127 : -2.35f + 4.7f * v / 127;
            slot++;
            arc(cx, cy, kr, kr * 0.3f, -2.35f, 2.35f, LINE2);
            arc(cx, cy, kr, kr * 0.3f, a1 < a0 ? a1 : a0, a1 < a0 ? a0 : a1, kc);
            if (is_tr && r == 12 && duck_source(&g_song) == ch) text_c(F_BOLD, S_SM, cx, cy - th / 2, WARN, "SRC");
            if (on) frame(x + 2, cy - kr - 2, w - 4, 2 * kr + 4 + (is_fx ? 2 * th : th), 2, ACCENT);
            text_c(F_SEMI, S_SM, cx, cy + kr, on ? TEXT : is_fx ? DIM : FAINT, is_fx ? fx_param_name(g_song.fx_type[k_fx], r == 3 ? 2 : r) : KN[r]);
            if (is_fx) text_c(F_SEMI, S_SM, cx, cy + kr + th, on ? ACCENT : TEXT, fx_param_text(g_song.fx_type[k_fx], r == 3 ? 2 : r, v, g_song.key, s, sizeof s));
            if (axis >= 0) axis_tag(cx, cy - th / 2, axis, on ? ACCENT : TEXT);
            mix_hit(ch, r, x, cy - kr, w, 2 * kr + th);
        }
    }
    if (!is_tr) text_c(F_SEMI, S_SM, x + w / 2.f, vcen(S_SM, y_ms, u * 5 / 4), FAINT, is_fx ? "RETURN" : "OUT");
}
#include "mix_insert.c"
static void draw_mix(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, sw = mix_strip_w(), all = mix_strips(), fit = mix_fit(), cn = mix_count();
    g_nstrip = 0;
    if (g_ui.mix_bank > cn - fit) g_ui.mix_bank = cn - fit;
    if (g_ui.mix_bank < 0) g_ui.mix_bank = 0;
    for (int i = 0; i < fit && g_ui.mix_bank + i < cn; i++) {
        int ch = g_ui.mix_bank + i;
        draw_strip(ch < g_song.track_count ? ch : MIX_ADD, b.x + p + i * sw, sw - p);
    }
    static const int END[3] = { MIX_FX_A, MIX_FX_B, MIX_MASTER };
    for (int k = 0; k < 3; k++) draw_strip(END[k], b.x + p + (all - 3 + k) * sw, sw - p);
    vline(b.x + p + (all - 3) * sw - p / 2 - 1, b.y + p, b.h - 2 * p, LINE2);
    if (cn > fit) {                                            /* more than fits: where this is */
        int y = b.y + b.h - u / 3, w = fit * sw - p;
        fill(b.x + p, y, w, 3, LINE);
        fill(b.x + p + w * g_ui.mix_bank / cn, y, w * fit / cn, 3, ACCENT);
    }
}
