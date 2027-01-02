/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- SYNTH ---------------------------------------------------------------------------- */
static void knob(int cx, int cy, int r, float v, Col c, const char *name, const char *val, int sel, int outline) {
    float a0 = -2.35f, a1 = 2.35f, av = a0 + (a1 - a0) * v;
    arc(cx, cy, r, r * 0.22f, a0, a1, LINE2);
    arc(cx, cy, r, r * 0.22f, a0, av, c);
    disc(cx, cy, r * 0.62f, sel ? PANEL2 : PANEL2);
    float s = sinf(av), k = -cosf(av), w = r * 0.07f + 0.6f;
    float ax = cx + s * r * 0.18f, ay = cy + k * r * 0.18f, bx = cx + s * r * 0.6f, by = cy + k * r * 0.6f;
    tri(ax - k * w, ay + s * w, bx - k * w, by + s * w, ax + k * w, ay - s * w, TEXT);
    tri(bx - k * w, by + s * w, bx + k * w, by - s * w, ax + k * w, ay - s * w, TEXT);
    if (outline) frame(cx - r - 4, cy - r - 4, 2 * r + 8, 2 * r + 8 + g_lay.u + text_h(S_SM), 1, ACCENT);
    text_c(F_BOLD, S_SM, cx, cy + r + g_lay.u / 5, sel ? TEXT : DIM, name);
    text_c(F_SEMI, S_SM, cx, cy + r + g_lay.u / 5 + text_h(S_SM), sel ? ACCENT : FAINT, val);
}

/* ---- SYNTH: the plugin rack ---------------------------------------------------------------
 * Top: the plugin's faceplate (category, name, what it is, the preset). Then its 8
 * knobs, the amp envelope, what the left stick moves, and a plugin-specific strip at
 * the bottom: the operator grid for FM6, playable pads for the drum plugins.
 * Rows (g_ui.syn_row): 0 plugin, 1 preset, 2-3 knobs, 4 envelope (drums: pads),
 * 5 sticks, 6-8 FM6 operators (ratio, level, decay). */
/* text over up to two lines, word-wrapped at maxw */
static void text_wrap2(int f, int sz, int x, int y, int maxw, Col c, const char *t) {
    char a[160]; snprintf(a, sizeof a, "%s", t);
    if (text_w(f, sz, a) <= maxw) { text(f, sz, x, y, c, a); return; }
    int cut = 0;
    for (int i = 0; a[i]; i++) if (a[i] == ' ') { a[i] = 0; int ok = text_w(f, sz, a) <= maxw; a[i] = ' '; if (ok) cut = i; else break; }
    if (!cut) { text_fit(f, sz, x, y, maxw, c, a); return; }
    a[cut] = 0;
    text(f, sz, x, y, c, a);
    text_fit(f, sz, x, y + text_h(sz) + 1, maxw, c, a + cut + 1);
}
int synth_rows(int engine) { (void)engine; return 6; }

/* ---- SYNTH displays: wavetable shape and filter response ----------------------------- */
static void wave_plot(int x, int y, int w, int h, const float *wav, int n, Col c, int thick) {
    int cy = y + h / 2, amp = h * 42 / 100;
    for (int i = 0; i < w; i++) {
        int at = n > 1 ? i * (n - 1) / (w > 1 ? w - 1 : 1) : 0;
        int yy = cy - (int)(wav[at] * amp);
        if (yy < y) yy = y;
        if (yy > y + h - thick) yy = y + h - thick;
        fill(x + i, yy, 1, thick, c);
    }
}
static void draw_synth_panels(int x, int y, int w, int h, const Track *tr, int e, Col cc) {
    int u = g_lay.u, p = g_lay.pad;
    int gap = p;
    int w1 = (w - gap) * 58 / 100, w2 = w - gap - w1;
    int th = text_h(S_SM);
    char s[120];
    int is_sampler = e == ENG_SAMPLER, is_midi = e == ENG_MIDI;
    /* ---- left panel: wavetable, sample or MIDI ---- */
    rbox(x, y, w1, h, u / 5, PANEL);
    fill(x, y, w1, 2, cc);
    int px = x + p, py = y + th + p, pw = w1 - 2 * p, ph = h - th - 2 * p;
    if (is_midi) {
        text(F_BOLD, S_SM, x + u / 2, y + p / 2, cc, "MIDI OUT");
        char v[24];
        snprintf(s, sizeof s, "CH %s", plugin_knob_text(e, 0, tr->p[P_M1], v, sizeof v));
        text(F_BOLD, S_MD, px, py + 2, TEXT, s);
        snprintf(s, sizeof s, "TRANSPOSE %s  \xC2\xB7  OCTAVE %s", plugin_knob_text(e, 2, tr->p[P_M3], v, sizeof v), plugin_knob_text(e, 5, tr->p[P_M6], v, sizeof v));
        text_fit(F_SEMI, S_SM, px, py + 2 + text_h(S_MD) + p, pw, DIM, s);
        snprintf(s, sizeof s, "VELOCITY %s  \xC2\xB7  PROGRAM %d", plugin_knob_text(e, 3, tr->p[P_M4], v, sizeof v), tr->p[P_M2]);
        text_fit(F_SEMI, S_SM, px, py + 2 + text_h(S_MD) + p + th + 1, pw, FAINT, s);
        (void)ph;
    } else if (is_sampler) {
        int want = (int)(tr->p[P_M1] / 127.f * (OLD_SAMPLES - 1)), at = -1, seen = 0;
        for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { if (seen++ == want) { at = i; break; } }
        if (at < 0) for (int i = 0; i < MAX_SAMPLES; i++) if (g_samples[i].data) { at = i; break; }
        text(F_BOLD, S_SM, x + u / 2, y + p / 2, cc, "SAMPLE");
        snprintf(s, sizeof s, "START %d%%", tr->p[P_M2] * 100 / 127);
        text_r(F_SEMI, S_SM, x + w1 - u / 2, y + p / 2 + 1, FAINT, s);
        if (at < 0) {
            text_c(F_BOLD, S_SM, px + pw / 2.f, py + ph / 2 - th / 2, FAINT, "NO SAMPLE - LOAD WITH X");
        } else {
            const Sample *sm = &g_samples[at];
            snprintf(s, sizeof s, "%s  \xC2\xB7  %.2f s", sm->name, sm->frames / (float)g_rate);
            text_r(F_SEMI, S_SM, x + w1 - u / 2, y + p / 2 + 1 + th, FAINT, s);
            int mid = py + ph / 2;
            fill(px, mid, pw, 1, LINE);
            if (sm->peaks && sm->npeaks > 0) {
                for (int i = 0; i < pw; i++) {
                    int a = i * sm->npeaks / (pw > 0 ? pw : 1);
                    if (a >= sm->npeaks) a = sm->npeaks - 1;
                    int m = sm->peaks[a];
                    int hh = m * (ph / 2) / 255;
                    if (hh > 0) fill(px + i, mid - hh, 1, 2 * hh, mixc(cc, TEXT, 0.25f));
                }
            }
            int stx = px + (int)((long)pw * tr->p[P_M2] / 127);
            vline(stx, py, ph, ACCENT);
            if (tr->p[P_M6] > 63) text(F_BOLD, S_SM, px + 2, py + 2, GREEN, "LOOP");
            if (tr->p[P_M8] > 63) text_r(F_BOLD, S_SM, px + pw - 2, py + 2, ACCENT, "REVERSE");
        }
    } else {
        int wt = (int)(tr->p[P_M1] / 127.f * (synth_table_count() - 1) + 0.5f);
        int wt2 = (int)(tr->p[P_M3] / 127.f * (synth_table_count() - 1) + 0.5f);
        text(F_BOLD, S_SM, x + u / 2, y + p / 2, cc, "WAVETABLE");
        snprintf(s, sizeof s, "OSC 1  %s  \xC2\xB7  POS %d%%", synth_table_name(wt), tr->p[P_M2] * 100 / 127);
        text_r(F_SEMI, S_SM, x + w1 - u / 2, y + p / 2 + 1, FAINT, s);
        if (pw > 4 && ph > 4) {
            fill(px, py + ph / 2, pw, 1, LINE);
            for (int i = 1; i < 4; i++) vline(px + pw * i / 4, py, ph, alpha(LINE, 120));
            if (wt > 0) {
                float wav[160];
                for (int f = 0; f < 3; f++) {            /* ghost frames: the morph range */
                    synth_wave_shape(wt, f / 2.f, wav, 160);
                    wave_plot(px, py, pw, ph, wav, 160, alpha(cc, 40), 1);
                }
                synth_wave_shape(wt, tr->p[P_M2] / 127.f, wav, 160);
                wave_plot(px, py, pw, ph, wav, 160, cc, 2);
            } else {
                text_c(F_BOLD, S_SM, px + pw / 2.f, py + ph / 2 - th / 2, FAINT, "OSC 1 OFF");
            }
            if (wt2 > 0) {
                float wav[160];
                synth_wave_shape(wt2, tr->p[P_M4] / 127.f, wav, 160);
                wave_plot(px, py, pw, ph, wav, 160, alpha(GREEN, 190), 1);
                snprintf(s, sizeof s, "OSC 2 %s", synth_table_name(wt2));
                text(F_SEMI, S_SM, px + 2, py + ph - th, GREEN, s);
            }
        }
    }
    /* ---- right panel: filter (synth and sampler) or MIDI ports ---- */
    int fx2 = x + w1 + gap;
    rbox(fx2, y, w2, h, u / 5, PANEL);
    fill(fx2, y, w2, 2, cc);
    if (is_midi) {
        text(F_BOLD, S_SM, fx2 + u / 2, y + p / 2, cc, "PORTS");
        text_wrap2(F_SEMI, S_SM, fx2 + u / 2, y + th + p, w2 - u, mixc(TEXT, DIM, 0.3f), midi_status());
        snprintf(s, sizeof s, "TRACK %s", tr->name);
        text(F_SEMI, S_SM, fx2 + u / 2, y + h - th - p / 2, FAINT, s);
        return;
    }
    int cut_id = is_sampler ? P_M4 : P_M5;
    int res_id = is_sampler ? P_M5 : P_M6;
    float cut = 30.f * powf(600.f, tr->p[cut_id] / 127.f);
    float res = tr->p[res_id] / 127.f;
    text(F_BOLD, S_SM, fx2 + u / 2, y + p / 2, cc, "FILTER");
    snprintf(s, sizeof s, "%.0f Hz", cut);
    text_r(F_SEMI, S_SM, fx2 + w2 - u / 2, y + p / 2 + 1, FAINT, s);
    int qx = fx2 + p, qy = y + th + p, qw = w2 - 2 * p, qh = h - th - 2 * p;
    if (qw > 4 && qh > 4) {
        fill(qx, qy + qh / 2, qw, 1, LINE);
        for (int i = 0; i < 64; i++) {
            float hz = 20.f * powf(1000.f, (float)i / 63.f);        /* 20 Hz .. 20 kHz */
            float g = synth_filter_gain(cut, res, hz);
            float db = 20.f * log10f(g > 1e-5f ? g : 1e-5f);
            float v = (db + 36.f) / 48.f;                          /* -36 .. +12 dB */
            if (v < 0) v = 0;
            if (v > 1) v = 1;
            int yy = qy + qh - (int)(v * qh);
            int xx = qx + i * qw / 64;
            fill(xx, yy + 1, qw / 64 + 1, qh - (yy - qy), alpha(cc, 34));
            fill(xx, yy, qw / 64 + 1, 2, cc);
        }
        {   /* cutoff line */
            float xf = logf(cut / 20.f) / logf(1000.f);
            if (xf < 0) xf = 0;
            if (xf > 1) xf = 1;
            vline(qx + (int)(xf * qw), qy, qh, alpha(cc, 150));
        }
        snprintf(s, sizeof s, "RES %d%%", tr->p[res_id] * 100 / 127);
        text(F_SEMI, S_SM, qx + 2, qy + qh - th, FAINT, s);
        text_r(F_SEMI, S_SM, qx + qw - 2, qy + qh - th, FAINT, "20 Hz - 20 kHz");
    }
}

/* ---- SYNTH: the envelope drawing --------------------------------------------------------------
 * The four stages are a picture, not four knobs. d-pad left/right picks A/D/S/R,
 * the analog sticks turn the value (the same stick editor as the other knobs). */
static float env_time(int v) { return 0.001f * powf(4000.f, v / 127.f); }
static void draw_adsr_graph(int x, int y, int w, int h, const Track *tr, int stage, Col cc) {
    int p = g_lay.pad, th = text_h(S_SM), px = x + p, py = y + th + p;
    int pw = w - 2 * p, ph = h - th - 2 * p - 2 * th;
    if (pw < 12 || ph < 12) return;
    float a = env_time(tr->p[P_ATK]), d = env_time(tr->p[P_DEC]), r = env_time(tr->p[P_REL]);
    float sus = tr->p[P_SUS] / 127.f, hold = 0.35f * (a + d + r + 0.35f), total = a + d + r + hold;
    int wa = (int)(pw * a / total), wd = (int)(pw * d / total), wr = (int)(pw * r / total);
    if (wa < 2) wa = 2; if (wd < 2) wd = 2; if (wr < 2) wr = 2;
    int wh = pw - wa - wd - wr; if (wh < 2) wh = 2;
    int xa = px + wa, xd = xa + wd, xs = xd + wh, xr = xs + wr, top = py, bot = py + ph;
    int sy = bot - (int)(sus * ph);
    int points[5][2] = { { px, bot }, { xa, top }, { xd, sy }, { xs, sy }, { xr, bot } };
    /* graph paper is functional: the stage boundaries and sustain level stay visible */
    for (int g = 1; g < 4; g++) hline(px, top + ph * g / 4, pw, alpha(LINE2, 150));
    for (int g = 1; g < 4; g++) vline(px + pw * g / 4, top, ph, alpha(LINE2, 110));
    hline(px, bot, pw, LINE2);
    for (int i = 0; i < 4; i++) {
        int x0 = points[i][0], y0 = points[i][1], x1 = points[i + 1][0], y1 = points[i + 1][1];
        Col sc = i == stage ? ACCENT : cc;
        for (int k = 0; k <= x1 - x0; k++) {
            int xx = x0 + k, yy = y0 + (y1 - y0) * k / (x1 - x0 ? x1 - x0 : 1);
            fill(xx, yy + 1, 1, bot - yy, alpha(sc, i == stage ? 42 : 24));
            fill(xx, yy, 1, 2, sc);
        }
    }
    for (int i = 0; i < 5; i++) {
        int active = stage >= 0 && i == stage + 1;
        disc(points[i][0], points[i][1], active ? p / 2 + 2 : p / 3 + 1, active ? ACCENT : cc);
        if (active) disc(points[i][0], points[i][1], p / 4, TEXT);
    }
    static const char *names[4] = { "A", "D", "S", "R" };
    for (int i = 0; i < 4; i++) {
        int cx = px + (2 * i + 1) * pw / 8;
        Col c = i == stage ? ACCENT : DIM;
        text_c(F_BOLD, S_SM, cx, y + h - 2 * th, c, names[i]);
    }
}

static void draw_filter_env_graph(int x, int y, int w, int h, const Track *tr, int stage, Col cc) {
    int p = g_lay.pad, th = text_h(S_SM), px = x + p, py = y + th + p;
    int pw = w - 2 * p, ph = h - th - 2 * p - 2 * th;
    if (pw < 12 || ph < 12) return;
    /* if the new filter ADSR is active, draw a proper ADSR graph */
    int fenv_on = tr->p[P_FATK] || tr->p[P_FDCY] || tr->p[P_FSUS] || tr->p[P_FREL];
    if (fenv_on) {
        /* draw filter ADSR using its own params */
        float a = env_time(tr->p[P_FATK]), d = env_time(tr->p[P_FDCY]), r = env_time(tr->p[P_FREL]);
        float sus = tr->p[P_FSUS] / 127.f, hold = 0.35f * (a + d + r + 0.35f), total = a + d + r + hold;
        int wa = (int)(pw * a / total), wd = (int)(pw * d / total), wr = (int)(pw * r / total);
        if (wa < 2) wa = 2; if (wd < 2) wd = 2; if (wr < 2) wr = 2;
        int wh = pw - wa - wd - wr; if (wh < 2) wh = 2;
        int xa = px + wa, xd = xa + wd, xs = xd + wh, xr = xs + wr, top = py, bot = py + ph;
        int sy = bot - (int)(sus * ph);
        int points[5][2] = { { px, bot }, { xa, top }, { xd, sy }, { xs, sy }, { xr, bot } };
        for (int g = 1; g < 4; g++) hline(px, top + ph * g / 4, pw, alpha(LINE2, 150));
        for (int g = 1; g < 4; g++) vline(px + pw * g / 4, top, ph, alpha(LINE2, 110));
        hline(px, bot, pw, LINE2);
        for (int i = 0; i < 4; i++) {
            int x0 = points[i][0], y0 = points[i][1], x1 = points[i + 1][0], y1 = points[i + 1][1];
            Col sc = i == stage ? ACCENT : cc;
            for (int k = 0; k <= x1 - x0; k++) {
                int xx = x0 + k, yy = y0 + (y1 - y0) * k / (x1 - x0 ? x1 - x0 : 1);
                fill(xx, yy + 1, 1, bot - yy, alpha(sc, i == stage ? 42 : 24));
                fill(xx, yy, 1, 2, sc);
            }
        }
        static const char *names[4] = { "A", "D", "S", "R" };
        for (int i = 0; i < 4; i++) {
            int cx = px + (2 * i + 1) * pw / 8;
            Col c = i == stage ? ACCENT : DIM;
            text_c(F_BOLD, S_SM, cx, y + h - 2 * th, c, names[i]);
        }
        return;
    }
    int decay = tr->p[P_FDEC];
    if (!decay) {
        /* no filter envelope at all: show "FOLLOWS AMP" */
        for (int g = 1; g < 4; g++) hline(px, py + ph * g / 4, pw, alpha(LINE2, 150));
        hline(px, py + ph, pw, LINE2);
        text_c(F_SEMI, S_SM, px + pw / 2.f, py + ph / 2 - th / 2, FAINT, "FOLLOWS AMP ENVELOPE");
        return;
    }
    for (int g = 1; g < 4; g++) hline(px, py + ph * g / 4, pw, alpha(LINE2, 150));
    for (int g = 1; g < 4; g++) vline(px + pw * g / 4, py, ph, alpha(LINE2, 110));
    int ytop = py + 2, ybottom = py + ph - 2, prev = ytop;
    for (int i = 0; i < pw; i++) {
        float t = (float)i / (float)(pw > 1 ? pw - 1 : 1);
        float v = expf(-5.f * t);
        int yy = ybottom - (int)(v * (ybottom - ytop));
        int lo = yy < prev ? yy : prev, hi = yy > prev ? yy : prev;
        fill(px + i, lo, 1, hi - lo + 2, GREEN);
        if (i < pw - 1) fill(px + i, yy + 1, 1, ybottom - yy, alpha(GREEN, 34));
        prev = yy;
    }
    hline(px, ybottom, pw, LINE2);
}

/* a small panel's four knobs at its foot; focused = the sticks turn them */
static void draw_four(int qx, int by, int qw, int h, int panel, const Track *tr, Col c, int focused) {
    int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), par[6], row_w = qw / 4, kr = row_w / 5;
    synth_panel(panel, 0, par, NULL);
    if (kr > u * 2 / 3) kr = u * 2 / 3;
    if (kr < 3) kr = 3;
    int cy = by + h - 3 * th - p - kr - u / 5;
    if (focused) {
        int gx = qx + 2, gy = cy - kr - p / 2, gw = qw - 4, gh = 2 * kr + 2 * th + p + 2;
        rbox(gx, gy, gw, gh, u / 6, alpha(ACCENT, 24));
        frame(gx, gy, gw, gh, 1, ACCENT);
    }
    for (int k = 0; k < 4; k++) {
        int cx = qx + row_w * k + row_w / 2;
        char vb[16];
        knob(cx, cy, kr, tr->p[par[k]] / 127.f, c, synth_param_label(par[k]), synth_param_text(tr, par[k], vb, sizeof vb), focused, 0);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { cx - kr, cy - kr, kr * 2, kr * 2 + 2 * th + p }, .id = UI_CTL_SYNTH_KNOB_BASE + par[k] });
    }
}

/* ---- R36-first synth instrument surface. The same graph/control layout is
 * used by the lightweight synth and Wave engine; only engine status differs. */
static void draw_instrument_surface(int x, int y, int w, int h, const Track *tr, Col cc, int wave_engine) {
    int u = g_lay.u, p = g_lay.pad, gap = p, th = text_h(S_SM);
    int top_h = h * (w < 680 ? 34 : 37) / 100;
    int bottom_h = h - top_h * 2 - gap * 3;
    int knob_h = u + 3 * th + p;
    if (bottom_h < u * 4) bottom_h = u * 4;
    { int need = text_h(S_MD) + 2 * p + u * 4 / 3 + 3 * th + u / 5;      /* a big UI SIZE: title and knobs come first, the pictures shrink */
      if (bottom_h < need) { bottom_h = need; top_h = (h - need - gap * 3) / 2; } }
    const int bottom_top = text_h(S_MD) + p + p / 2, bottom_kr = (w - gap * 2) / 3 / 20 < u * 2 / 3 ? (w - gap * 2) / 3 / 20 : u * 2 / 3;
    int bottom_gh = bottom_h * 27 / 100, room = bottom_h - 3 * th - p - 2 * bottom_kr - u / 5 - p - bottom_top;
    if (room < bottom_gh && room < u) bottom_gh = room < u / 3 ? 0 : room;
    int col_w = (w - gap) / 2;
    int wt1 = (int)(tr->p[P_M1] / 127.f * (synth_table_count() - 1) + 0.5f);
    float cut = 30.f * powf(600.f, tr->p[P_M5] / 127.f);
    float res = tr->p[P_M6] / 127.f;
    char s[96];
    int env_stage = -1;
    int panel_focus = g_ui.syn_row >= 2 ? g_ui.syn_panel : -1;

    for (int i = 0; i < 4; i++) {
        int row = i / 2, col = i % 2;
        int tx = x + col * (col_w + gap), ty = y + row * (top_h + gap);
        rbox(tx, ty, col_w, top_h, u / 5, PANEL);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { tx, ty, col_w, top_h }, .id = UI_CTL_SYNTH_PANEL_BASE + i });
        text(F_BOLD, S_MD, tx + p, ty + p, i == 3 ? GREEN : cc,
             i == 0 ? "OSCILLATORS" : i == 1 ? "FILTER" : i == 2 ? "AMP ENVELOPE" : "FILTER ENVELOPE");
        if (panel_focus == i) {
            char hint[12];
            int pp[6], first, steps = synth_panel(i, g_ui.syn_knob_bank, pp, &first);
            snprintf(hint, sizeof hint, "A: %d/%d", g_ui.syn_knob_bank % steps + 1, steps);
            text_r(F_SEMI, S_SM, tx + col_w - p, ty + p + 1, ACCENT, hint);
        }
        if (panel_focus == i) frame(tx - 1, ty - 1, col_w + 2, top_h + 2, 2, ACCENT);
        int graph_h = top_h - knob_h;
        const int hd = text_h(S_MD) - th + p / 2;       /* the title is taller than the small type the graphs count with */
        int qx = tx + p, qy = ty + th + p + hd, qw = col_w - 2 * p, qh = graph_h - th - 2 * p - hd;
        hline(tx + p, ty + p + text_h(S_MD) + 1, col_w - 2 * p, LINE2);
        if (i == 0 && qw > 8 && qh > 8) {
            float wav1[160], wav2[160];
            int tab2 = (int)(tr->p[P_M3] / 127.f * (synth_table_count() - 1) + 0.5f);
            synth_wave_shape(wt1, tr->p[P_M2] / 127.f, wav1, 160);
            synth_wave_shape(tab2, tr->p[P_M4] / 127.f, wav2, 160);
            int gx = qx, gy = qy + th, gw = qw, gh = qh - th - th;
            for (int k = 1; k < 4; k++) vline(gx + gw * k / 4, gy, gh, alpha(LINE2, 150));
            for (int k = 1; k < 4; k++) hline(gx, gy + gh * k / 4, gw, alpha(LINE2, 150));
            hline(gx, gy + gh / 2, gw, LINE2);
            wave_plot(gx, gy, gw, gh, wav1, 160, cc, 2);
            if (tr->p[P_M3] > 0) wave_plot(gx, gy, gw, gh, wav2, 160, GREEN, 1);
            /* POS is wavetable frame selection, not oscillator phase: show it as a frame rail. */
            int rail_y = gy + gh + 3, rail_w = gw - 2;
            hline(gx + 1, rail_y, rail_w, LINE2);
            int marker = gx + 1 + rail_w * tr->p[P_M2] / 127;
            fill(marker - 1, rail_y - 2, 3, 5, cc);
            snprintf(s, sizeof s, "1  %s", synth_table_name(wt1));
            text_fit(F_SEMI, S_SM, qx, qy, qw / 2, TEXT, s);
            if (tr->p[P_M3] > 0) snprintf(s, sizeof s, "2  %s", synth_table_name(tab2));
            else snprintf(s, sizeof s, "2  OFF");
            text_fit(F_SEMI, S_SM, qx + qw / 2, qy, qw / 2, GREEN, s);
        } else if (i == 1 && qw > 8 && qh > 8) {
            int gy = qy + th, gh = qh - th;
            int prev_y = gy + gh;
            for (int k = 0; k < qw; k++) {
                float hz = 20.f * powf(1000.f, (float)k / (float)(qw > 1 ? qw - 1 : 1));
                float g = synth_filter_gain(cut, res, hz);
                float norm = (20.f * log10f(g > 1e-5f ? g : 1e-5f) + 36.f) / 48.f;
                int yy = gy + gh - (int)(fminf(1.f, fmaxf(0.f, norm)) * gh);
                int lo = yy < prev_y ? yy : prev_y, hi = yy > prev_y ? yy : prev_y;
                fill(qx + k, lo, 1, hi - lo + 2, cc);
                fill(qx + k, yy + 2, 1, gy + gh - yy, alpha(cc, 32));
                prev_y = yy;
            }
            for (int k = 1; k < 4; k++) vline(qx + qw * k / 4, gy, gh, alpha(LINE2, 150));
            for (int k = 1; k < 4; k++) hline(qx, gy + gh * k / 4, qw, alpha(LINE2, 150));
            float xf = logf(cut / 20.f) / logf(1000.f);
            int cx = qx + (int)(fminf(1.f, fmaxf(0.f, xf)) * qw);
            vline(cx, gy, gh, alpha(cc, 170));
            hline(qx, gy + gh, qw, LINE2);
        } else if (i == 2) {
            draw_adsr_graph(tx, ty + hd, col_w, graph_h - hd, tr, env_stage, cc);
        } else {
            draw_filter_env_graph(tx, ty + hd, col_w, graph_h - hd, tr, env_stage, GREEN);
        }
        int params[6], bank;
        synth_panel(i, panel_focus == i ? g_ui.syn_knob_bank : 0, params, &bank);
        int kr = (col_w - 2 * p) / 14;
        if (kr > u / 2) kr = u / 2;
        if (kr < 3) kr = 3;
        int cy = ty + top_h - 3 * th - p - kr - u / 5;
        if (panel_focus == i) {
            int x0 = tx + p + (col_w - 2 * p) * bank / 6, x1 = tx + p + (col_w - 2 * p) * (bank + 4) / 6;   /* whole cells: never through a label */
            rbox(x0, cy - kr - p / 2, x1 - x0, 2 * kr + 2 * th + 2 * p, u / 5, alpha(ACCENT, 38));
            frame(x0, cy - kr - p / 2, x1 - x0, 2 * kr + 2 * th + 2 * p, 2, ACCENT);
        }
        for (int k = 0; k < 6; k++) {
            int cx = tx + p + (col_w - 2 * p) * (2 * k + 1) / 12;
            int param = params[k];
            if (param < 0) continue;
            char vb[16];
            knob(cx, cy, kr, tr->p[param] / 127.f, i == 3 ? GREEN : cc, synth_param_label(param), synth_param_text(tr, param, vb, sizeof vb), 0, 0);
            ui_input_add(&g_ui_input, (UiControl){ .rect = { cx - kr, cy - kr, kr * 2, kr * 2 + 2 * th + p }, .id = UI_CTL_SYNTH_KNOB_BASE + param });
        }
    }

    int by = y + top_h * 2 + gap * 2, bw = (w - gap * 2) / 3;
    for (int i = 0; i < 3; i++) {
        int bx = x + i * (bw + gap);
        rbox(bx, by, bw, bottom_h, u / 5, PANEL);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { bx, by, bw, bottom_h }, .id = UI_CTL_SYNTH_PANEL_BASE + 4 + i });
        if (panel_focus == 4 + i) frame(bx - 1, by - 1, bw + 2, bottom_h + 2, 2, ACCENT);
        text(F_BOLD, S_MD, bx + p, by + p, i == 2 ? TEXT : cc, i == 0 ? "LFO 1" : i == 1 ? "LFO 2" : ui_lite() ? "VOICE" : "ENGINE");
        hline(bx + p, by + p + text_h(S_MD) + 1, bw - 2 * p, LINE2);
        if (i < 2) {
            int qx = bx + p, qy = by + p + text_h(S_MD) + p / 2, qw = bw - 2 * p;
            int par[6];
            synth_panel(4 + i, 0, par, NULL);
            int gh = bottom_gh;
            float wav[128], amount = tr->p[par[1]] / 127.f;
            int sh = ui_lite() ? lite_shape(tr->p[par[3]] / 127.f) : tr->p[par[3]] * 4 / 128;
            for (int n = 0; n < 128; n++) {
                float phase = n / 128.f;
                static const float RND[8] = { .3f, -.7f, .9f, .1f, -.4f, .65f, -.95f, .3f };
                float z = sh == 4 ? RND[n / 16] : sh == 1 ? 1.f - 4.f * fabsf(phase - 0.5f) : sh == 2 ? (phase < 0.5f ? 1.f : -1.f) : sh == 3 ? 2.f * phase - 1.f : sinf(phase * 6.2831853f);
                wav[n] = z * amount;
            }
            if (gh) hline(qx, qy + gh / 2, qw, LINE2);
            for (int g = 1; g < 4 && gh; g++) vline(qx + qw * g / 4, qy, gh, alpha(LINE2, 130));
            if (gh) wave_plot(qx, qy, qw, gh, wav, 128, amount > 0.01f ? (i ? GREEN : cc) : DIM, 2);
            draw_four(qx, by, qw, bottom_h, 4 + i, tr, i ? GREEN : cc, panel_focus == 4 + i);
        } else if (ui_lite()) {                       /* VOICE: what one note does, and the chorus after all of them */
            int qx = bx + p, qy = by + p + text_h(S_MD) + p / 2, qw = bw - 2 * p, gh = bottom_gh, n = lite_unison(tr->p[P_M8] / 127.f);
            if (gh) hline(qx, qy + gh, qw, LINE2);
            for (int k = 0; k < n && gh; k++) {             /* the unison copies: across = pan, height = level */
                float s0 = n > 1 ? 2.f * k / (n - 1) - 1 : 0, pan = (n & 1 ? s0 : k & 1 ? -s0 : s0) * tr->p[P_WIDTH] / 127.f;
                int x0 = qx + qw / 2 + (int)(pan * (qw / 2 - 6)), bh = gh * (60 + 34 * (1 - (int)(fabsf(s0) * 1.f))) / 100;
                fill(x0 - 2, qy + gh - bh, 4, bh, mixc(cc, GREEN, .5f + .5f * s0));
            }
            snprintf(s, sizeof s, "%d VOICE%s", n, n == 1 ? "" : "S"); text_r(F_SEMI, S_SM, bx + bw - p, by + p + 1, DIM, s);
            draw_four(qx, by, qw, bottom_h, 6, tr, cc, panel_focus == 6);
        } else {
            if (wave_engine) {
                snprintf(s, sizeof s, "WAVE4ALL  %d/%d CH", wave_count(), wave_max()); text(F_SEMI, S_SM, bx + p, by + th * 3, TEXT, s);
                snprintf(s, sizeof s, "CPU  %.1f%%", atomic_load(&g_play.cpu_x10) / 10.0); text(F_SEMI, S_SM, bx + p, by + th * 5, DIM, s);
            } else {
                text(F_SEMI, S_SM, bx + p, by + th * 3, TEXT, "LITE, AS BEFORE 1.3.4");
                text_fit(F_SEMI, S_SM, bx + p, by + th * 7, bw - 2 * p, FAINT, "Pick a LITE preset for the new voice");
                snprintf(s, sizeof s, "CPU  %.1f%%", atomic_load(&g_play.cpu_x10) / 10.0); text(F_SEMI, S_SM, bx + p, by + th * 5, DIM, s);
            }
        }
    }
}

/* ---- SAMPLE4ALL: pads, sample, envelope, tone and level --------------------------------------
 * The same panels as the synthesizer page: the d-pad moves the frame, the sticks turn the marked four
 * settings, and every curve is the engine's own. tr is the kit, or one pad's settings (sa_scope). */
static const float *sa_overview(const Track *tr, int pad, int *n) {     /* peaks of a pad's sample, 0..1 */
    static struct { const void *of; float v[256]; } C[SA_PADS + 1];
    int slot = tr->sa_slot[tr->preset][pad] - 1;
    const Sample *sm = slot >= 0 && slot < MAX_SAMPLES ? &g_samples[slot] : NULL;
    SaSource src = kits_source(tr, pad);
    const void *of = sm && sm->peaks ? (const void *)sm->peaks : src.pcm ? (const void *)src.pcm : (const void *)src.pcm16;
    *n = 256;
    if (C[pad].of == of) return C[pad].v;
    C[pad].of = of;
    float most = 0;
    for (int i = 0; i < 256; i++) {
        float pk = 0;
        if (sm && sm->peaks) { for (int j = (int)((int64_t)i * sm->npeaks / 256), e = (int)((int64_t)(i + 1) * sm->npeaks / 256); j < e || j == (int)((int64_t)i * sm->npeaks / 256); j++) if (j < sm->npeaks && sm->peaks[j] / 255.f > pk) pk = sm->peaks[j] / 255.f; pk *= pk; }
        else if (src.pcm) for (int j = (int)((int64_t)i * src.frames / 256), e = (int)((int64_t)(i + 1) * src.frames / 256); j < e; j++) { float a = fabsf(src.pcm[j * src.channels]); if (a > pk) pk = a; }
        else if (src.pcm16) for (int j = (int)((int64_t)i * src.frames / 256), e = (int)((int64_t)(i + 1) * src.frames / 256); j < e; j++) { float a = abs(src.pcm16[2 * j]) / 32768.f; if (a > pk) pk = a; }
        C[pad].v[i] = pk; if (pk > most) most = pk;
    }
    if (!sm && src.pcm16 && most > 0) for (int i = 0; i < 256; i++) C[pad].v[i] *= .95f / most;      /* a hat is quiet in a kit: its shape is what the picture is for */
    return C[pad].v;
}
static void sa_panel(int i, int x, int y, int w, int h, const char *title, const char *right, Col c) {
    int p = g_lay.pad, focus = g_ui.syn_row >= 2 && g_ui.syn_panel == i;
    rbox(x, y, w, h, g_lay.u / 5, PANEL);
    float tw = text(F_BOLD, S_MD, x + p, y + p, c, title);
    if (right) { float room = w - tw - 4 * p, rw = text_w(F_SEMI, S_SM, right); text_fit(F_SEMI, S_SM, x + w - p - (rw < room ? rw : room), y + p + 2, room, DIM, right); }
    hline(x + p, y + p + text_h(S_MD) + 1, w - 2 * p, LINE2);
    if (focus) frame(x - 1, y - 1, w + 2, h + 2, 2, ACCENT);
    ui_input_add(&g_ui_input, (UiControl){ .rect = { x, y, w, h }, .id = UI_CTL_SYNTH_PANEL_BASE + i });
}
/* a panel's knobs at its foot, all of them; the four under the sticks carry their stick mark */
static void sa_knobs(int i, int x, int y, int w, int h, const Track *tr, Col c) {
    int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), par[6], hot[6], bank = 0, hb = 0, n = 0;
    int focus = g_ui.syn_row >= 2 ? g_ui.syn_panel : -1;
    synth_panel(i, focus == i ? g_ui.syn_knob_bank : 0, par, &bank);
    if (focus >= 0) synth_panel(focus, g_ui.syn_knob_bank, hot, &hb); else hot[0] = hot[1] = hot[2] = hot[3] = hot[4] = hot[5] = -1;
    while (n < 6 && par[n] >= 0) n++;
    if (!n) return;
    int cell = (w - 2 * p) / n, kr = (w - 2 * p) / 14, cy = y + h - 2 * th - p - u / 4; if (kr > u * 2 / 3) kr = u * 2 / 3; cy -= kr;
    if (focus == i) { rbox(x + p + bank * cell, cy - kr - p, 4 * cell, 2 * kr + 2 * th + 2 * p, u / 5, alpha(ACCENT, 30)); frame(x + p + bank * cell, cy - kr - p, 4 * cell, 2 * kr + 2 * th + 2 * p, 1, ACCENT); }
    const Track *ch = &g_song.tr[g_ui.track]; const int own = track_kit(ch) && g_ui.sa_scope;
    for (int k = 0; k < n; k++) {
        int cx = x + p + cell * k + cell / 2, q = par[k] == P_PAN ? SAP_PAN : sa_pp_index(par[k]), set = par[k] >= SMP_PP ? ch->sa_pp[g_ui.sa_pad][par[k] - SMP_PP] : own && q >= 0 && ch->sa_pp[g_ui.sa_pad][q], ax = -1;
        for (int j = 0; j < 4; j++) if (hb + j < 6 && hot[hb + j] == par[k]) ax = j;
        const int val = par[k] >= SMP_PP ? smp_slice_get(tr, g_ui.sa_pad, par[k] - SMP_PP) : tr->p[par[k]];
        char vb[24], nm[24]; snprintf(nm, sizeof nm, "%s%s", synth_param_label(par[k]), set ? " *" : "");
        knob(cx, cy, kr, val / 127.f, set ? ACCENT : c, nm, synth_param_text(tr, par[k], vb, sizeof vb), ax >= 0, 0);
        if (ax >= 0) axis_tag(cx + kr + th / 2 + 2, cy - kr, ax, ACCENT);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { cx - cell / 2, cy - kr, cell, kr * 2 + 2 * th + p }, .id = UI_CTL_SYNTH_KNOB_BASE + par[k] });
    }
}
static void draw_sample_surface(int x, int y, int w, int h, const Track *tr, Col c) {
    int u = g_lay.u, p = g_lay.pad, gap = p, th = text_h(S_SM), hd = p + text_h(S_MD) + p;
    const Track *ch = &g_song.tr[g_ui.track];
    int kit = track_kit(ch), pad = kit ? g_ui.sa_pad : 0, slot = ch->sa_slot[ch->preset][pad] - 1, n;
    const Sample *sm = slot >= 0 && slot < MAX_SAMPLES ? &g_samples[slot] : NULL;
    int h3 = th * 3 + 3 * p, h1 = (h - h3 - 2 * gap) * 53 / 100, h2 = h - h3 - 2 * gap - h1, w0 = w * 46 / 100, w1 = w - w0 - gap, foot = th * 2 + u * 4 / 3 + 3 * p;
    char s[96];
    /* 0: the pads, or for a pitched sound where its keys are */
    if (kit) {
        snprintf(s, sizeof s, "%d / 16  \xC2\xB7  GM %d", pad + 1, sa_notes[pad]);
        sa_panel(0, x, y, w0, h1, "PADS", s, c);
        int gx = x + p, gy = y + hd, cw = (w0 - 2 * p + p) / 4, rh = (h1 - hd - p + p) / 4;
        for (int i = 0; i < SA_PADS; i++) {
            int xx = gx + i % 4 * cw, yy = gy + i / 4 * rh, bw = cw - p, bh = rh - p, on = i == pad, own = 0;
            const float *v = sa_overview(ch, i, &n);
            for (int q = 0; q < SA_PP; q++) own |= ch->sa_pp[i][q];
            rbox(xx, yy, bw, bh, u / 5, on ? c : PANEL2);
            int wy = yy + th + (bh - th) / 2, wh = (bh - th) * 2 / 5;
            for (int q = 0; q < bw - 6; q++) { int a = (int)(v[q * 256 / (bw - 6)] * wh); if (a > wh) a = wh; if (a > 0) fill(xx + 3 + q, wy - a, 1, 2 * a, on ? alpha(BG, 170) : alpha(c, 150)); }
            text_fit(F_BOLD, S_SM, xx + 4, yy + 2, bw - 8, on ? BG : TEXT, sa_pad_names[i]);
            if (ch->sa_slot[ch->preset][i]) fill(xx + 4, yy + bh - 3, bw - 8, 2, on ? BG : ACCENT);          /* your own file */
            if (own) disc(xx + bw - u / 4 - 1, yy + u / 4 + 1, u / 6 + 1, on ? BG : ACCENT);                 /* own settings */
            ui_input_add(&g_ui_input, (UiControl){ .rect = { xx, yy, bw, bh }, .id = UI_CTL_SA_PAD_BASE + i });
        }
    } else {
        sa_panel(0, x, y, w0, h1, "KEYS", "ROOT C4", c);
        int gx = x + p, gy = y + hd + th, gw = w0 - 2 * p, kh = h1 - hd - 2 * th - 2 * p, kw = gw / 15;       /* two octaves, C3 .. C5 */
        static const int WH[7] = { 0, 2, 4, 5, 7, 9, 11 };
        for (int k = 0; k < 15; k++) {
            int note = 48 + k / 7 * 12 + WH[k % 7], root = note == 60;
            rbox(gx + k * kw, gy, kw - 1, kh, 2, root ? c : in_scale(note) ? TEXT : DIM);
            if (root) text_c(F_BOLD, S_SM, gx + k * kw + kw / 2.f, gy + kh + 2, c, "C4");
        }
        for (int k = 0; k < 14; k++) if (k % 7 != 2 && k % 7 != 6) rbox(gx + (k + 1) * kw - kw / 3 - 1, gy, kw * 2 / 3, kh * 3 / 5, 2, BG);
    }
    /* 1: the sample, with the part that plays */
    {
        int sx = x + w0 + gap, first = tr->p[SA_START], len = tr->p[SA_LENGTH], rev = tr->p[SA_REVERSE] > 63;
        SaSource src = kits_source(ch, pad);
        double secs = sm ? sm->frames / (double)g_rate : src.rate ? src.frames / (double)src.rate : 0;
        snprintf(s, sizeof s, "%s%s", kit ? sa_pad_names[pad] : "", sm ? kit ? "  \xC2\xB7  " : "" : ""); if (sm) snprintf(s + strlen(s), sizeof s - strlen(s), "%s", sm->name); else snprintf(s + strlen(s), sizeof s - strlen(s), "%sfactory", kit ? "  \xC2\xB7  " : "");
        sa_panel(1, sx, y, w1, h1, "SAMPLE", s, c);
        const float *v = sa_overview(ch, pad, &n);
        int gx = sx + p, gy = y + hd, gw = w1 - 2 * p, gh = h1 - hd - foot, cy = gy + gh / 2, a0 = first * (gw - 1) / 127, a1 = a0 + (gw - a0) * len / 127;
        rbox(gx, gy, gw, gh, 3, BG);
        for (int g = 1; g < 4; g++) vline(gx + gw * g / 4, gy, gh, alpha(LINE2, 90));
        for (int i = 0; i < gw; i++) {
            int in = i >= a0 && i < a1, at = in && rev ? a0 + a1 - 1 - i : i, a = (int)(v[at * 256 / gw] * gh * .47f);   /* REVERSE turns the playing part round */
            if (a > gh / 2 - 1) a = gh / 2 - 1;
            fill(gx + i, cy - a, 1, 2 * a + 1, in ? c : alpha(DIM, 90));
        }
        fill(gx, gy, a0, gh, alpha(PANEL, 120)); if (a1 < gw) fill(gx + a1, gy, gw - a1, gh, alpha(PANEL, 120));
        vline(gx + a0, gy, gh, ACCENT); vline(gx + (a1 < gw ? a1 : gw - 1), gy, gh, TEXT);
        tri(gx + a0, gy, gx + a0 + u / 2, gy, gx + a0, gy + u / 2, ACCENT);
        snprintf(s, sizeof s, "%.2f s", secs * (127 - first) / 127 * len / 127); text_r(F_SEMI, S_SM, gx + gw - 3, gy + gh - th, DIM, s);
        if (rev) text(F_BOLD, S_SM, gx + 4, gy + gh - th, ACCENT, "REVERSED");
        sa_knobs(1, sx, y, w1, h1, tr, c);
    }
    /* 2: envelope   3: tone and level, as the engine's one-pole filter and gain work it out */
    int y2 = y + h1 + gap, wl = (w - gap) / 2;
    sa_panel(2, x, y2, wl, h2, "ENVELOPE", NULL, c);
    { int gh = h2 - hd - foot, gx = x + p, gy = y2 + hd, gw = wl - 2 * p;
      float a = env_time(tr->p[P_ATK]), d = env_time(tr->p[P_DEC]), r = env_time(tr->p[P_REL]), sus = tr->p[P_SUS] / 127.f, tot = a + d + r + .35f * (a + d + r + .1f);
      int xa = (int)(gw * a / tot), xd = xa + (int)(gw * d / tot), xr = gw - (int)(gw * r / tot);
      for (int g = 1; g < 4; g++) hline(gx, gy + gh * g / 4, gw, alpha(LINE2, 120));
      for (int i = 0, was = gy + gh; i < gw; i++) {
          float v = i < xa ? (float)i / (xa ? xa : 1) : i < xd ? 1 - (1 - sus) * (i - xa) / (xd > xa ? xd - xa : 1) : i < xr ? sus : sus * (gw - i) / (gw - xr ? gw - xr : 1);
          int yy = gy + gh - (int)(v * (gh - 2)); fill(gx + i, yy < was ? yy : was, 1, 2 + abs(yy - was), c); was = yy; fill(gx + i, yy + 2, 1, gy + gh - yy - 2 > 0 ? gy + gh - yy - 2 : 0, alpha(c, 36));
      }
      hline(gx, gy + gh, gw, LINE2);
      sa_knobs(2, x, y2, wl, h2, tr, c); }
    { int sx = x + wl + gap, sw = w - wl - gap, gh = h2 - hd - foot, gx = sx + p, gy = y2 + hd, gw = sw - 2 * p;
      sa_panel(3, sx, y2, sw, h2, "TONE / LEVEL", "hard and soft hit", GREEN);
      const float m = tr->p[SA_TONE] / 127.f, t = .012f + .988f * m * m, lev = tr->p[SA_GAIN] / 127.f * 1.5f, soft = kit && ch->voice ? sa_velocity(tr->p[SA_VELOCITY] / 127.f, 40) : 1 + tr->p[SA_VELOCITY] / 127.f * (40 / 127.f - 1);
      for (int g = 1; g < 4; g++) { hline(gx, gy + gh * g / 4, gw, alpha(LINE2, 120)); vline(gx + gw * g / 4, gy, gh, alpha(LINE2, 90)); }
      for (int i = 0; i < gw; i++) {
          float f = 20 * powf(1000, (float)i / gw), cw = cosf(6.2832f * f / g_rate), g = t / sqrtf(1 - 2 * (1 - t) * cw + (1 - t) * (1 - t)) * lev;
          for (int k = 1; k >= 0; k--) {
              float v = (20 * log10f(g * (k ? soft : 1) + 1e-5f) + 36) / 48; v = v < 0 ? 0 : v > 1 ? 1 : v; int yy = gy + gh - (int)(v * (gh - 2));
              fill(gx + i, yy, 1, 2, k ? alpha(GREEN, 110) : GREEN); if (!k) fill(gx + i, yy + 2, 1, gy + gh - yy - 2 > 0 ? gy + gh - yy - 2 : 0, alpha(GREEN, 30));
          }
      }
      hline(gx, gy + gh, gw, LINE2);
      sa_knobs(3, sx, y2, sw, h2, tr, GREEN); }
    /* 4, 5, 6: buttons */
    int own = 0, y3 = y2 + h2 + gap, bw = (w - 2 * gap) / 3;
    for (int q = 0; q < SA_PP; q++) own |= ch->sa_pp[pad][q];
    for (int i = 0; i < 3; i++) {
        int bx = x + i * (bw + gap), focus = g_ui.syn_row >= 2 && g_ui.syn_panel == 4 + i, lit = i == 0 && kit && g_ui.sa_scope;
        const char *head, *big, *tip;
        if (i == 0) { head = kit ? "KNOBS EDIT" : "PLAY"; snprintf(s, sizeof s, "%s ONLY", sa_pad_names[pad]); big = !kit ? "PADS IN KEY" : lit ? s : "WHOLE KIT"; tip = kit ? "A switches" : "A opens PERFORM"; }
        else if (i == 1) { head = kit ? "PAD SETTINGS" : "SOUND"; big = kit ? own ? "RESET PAD" : "FOLLOWS KIT" : "FACTORY"; tip = kit ? own ? "A clears them" : "nothing of its own" : "A goes back to it"; }
        else { head = "SAMPLE FILE"; big = sm ? sm->name : "LOAD FILE"; tip = sm ? "A another  \xC2\xB7  B factory" : "A opens the browser"; }
        rbox(bx, y3, bw, h3, u / 5, lit ? mixc(ACCENT, PANEL, .72f) : PANEL);
        if (focus) frame(bx - 1, y3 - 1, bw + 2, h3 + 2, 2, ACCENT);
        text(F_SEMI, S_SM, bx + p, y3 + p, DIM, head);
        text_fit(F_BOLD, S_MD, bx + p, y3 + p + th, bw - 2 * p, i == 1 && kit && !own ? FAINT : lit || focus ? ACCENT : TEXT, big);
        text_r(F_SEMI, S_SM, bx + bw - p, y3 + p, focus ? TEXT : FAINT, tip);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { bx, y3, bw, h3 }, .id = UI_CTL_SYNTH_PANEL_BASE + 4 + i });
    }
}

/* One continuous WAVE4ALL rack. The graphs show the patch before modulation;
 * the OUTPUT scope above them is the actual signal. */
static void wave_module(int m, int x, int y, int w, int h, const Track *tr) {
    static const char *const title[WAVE_MODULES] = {
        "OSCILLATOR 1", "OSCILLATOR 2", "FILTER 1", "FILTER 2", "AMP ENV", "ENV 2",
        "LFO 1", "LFO 2", "DISTORTION", "CHORUS", "DELAY", "REVERB"
    };
    const int t = g_ui.track, p = g_lay.pad, u = g_lay.u, th = text_h(S_SM);
    const int panel = WAVE_FIRST + m, focus = g_ui.syn_row >= 2 && g_ui.syn_panel == panel;
    const int bank = focus ? g_ui.syn_knob_bank % 3 : 0;
    const int gx = x + p, gw = w - 2*p, gy = y + 2*p + text_h(S_MD), cell = gw / 6;
    const int kr = SDL_clamp(cell / 5, 4, u * 2 / 3), cy = y + h - 2*th - p - u/4 - kr;
    const int gh = cy - kr - 2*p - gy;
    const Col col = m % 2 ? GREEN : INFO;
    char info[64] = "";
    float plot[256] = {0};
    wave_graph(t, m, &tr->wed, tr->p, plot, 256, info, sizeof info);
    sa_panel(panel, x,y,w,h, title[m], info, col);
    if (gh > 4) {
        fill(gx, gy, gw, gh, alpha(BG, 120));
        for (int j = 1; j < 4; j++) {
            hline(gx, gy + gh*j/4, gw, alpha(LINE2, 130));
            vline(gx + gw*j/4, gy, gh, alpha(LINE2, 110));
        }
        if (m == 2 || m == 3) {
            int dx = SDL_clamp((int)(plot[0]*gw), 2, gw-3), dy = SDL_clamp((int)((1-plot[1])*gh), 2, gh-3);
            fill(gx, gy+dy, dx, gh-dy, alpha(col, 40));
            hline(gx, gy+dy, gw, col); vline(gx+dx, gy, gh, col);
            disc(gx+dx, gy+dy, 3, col);
        } else if (m >= 8) {
            int wet = SDL_clamp((int)(plot[0]*gw), 0, gw);
            fill(gx, gy + gh/3, gw, gh/3, LINE2);
            fill(gx, gy + gh/3, wet, gh/3, col);
            vline(gx + wet, gy+1, gh-2, TEXT);
        } else {
            int prev = 0;
            for (int i = 0; i < gw; ++i) {
                int yy = SDL_clamp((int)((1-plot[i*255/(gw-1)])*(gh-2)*.5f), 0, gh-2);
                if (!i) prev = yy;
                int lo = yy < prev ? yy : prev;
                fill(gx+i, gy+yy, 1, gh-yy, alpha(col, 25));
                fill(gx+i, gy+lo, 1, abs(prev-yy)+2, col); prev = yy;
            }
        }
    }
    if (focus) {
        fill(gx + bank*cell, cy-kr-p, 4*cell, 2*kr+2*th+2*p, alpha(ACCENT, 22));
        frame(gx + bank*cell, cy-kr-p, 4*cell, 2*kr+2*th+2*p, 1, ACCENT);
    }
    for (int j = 0; j < 6; j++) {
        int slot = m*6 + j, cx = gx + cell*j + cell/2, active = focus && j >= bank && j < bank+4;
        if (!wave_label(t,slot)) continue;
        int v = wave_setting(t, slot, &tr->wed, tr->p);
        char value[24]; wave_value_text(t, slot, &tr->wed, tr->p, value, sizeof value);
        knob(cx, cy, kr, v/127.f, active ? ACCENT : col, wave_label(t,slot), "", active, 0);
        float width = text_w(F_SEMI, S_SM, value);
        text_fit(F_SEMI, S_SM, cx - (width < cell-2 ? width : cell-2)/2, cy+kr+u/5+th, cell-2, active ? ACCENT : DIM, value);
        if (active) axis_tag(cx + kr + th/2 + 2, cy-kr, j-bank, ACCENT);
        ui_input_add(&g_ui_input, (UiControl){ .rect = {gx + j*cell, cy-kr-p, cell, 2*kr+2*th+2*p},
                                                .id = UI_CTL_SYNTH_KNOB_BASE + WAVE_PARAM + slot });
    }
}
static void draw_wave_surface(int x, int y, int w, int h, const Track *tr, Col c) {
    const int u = g_lay.u, p = g_lay.pad, gap = p, th = text_h(S_SM), hd = p + text_h(S_MD) + p, t = g_ui.track;
    const int focus = g_ui.syn_row >= 2 ? g_ui.syn_panel : -1;
    const int row = focus < 0 ? 0 : focus < 4 ? focus/2 : focus < WAVE_FIRST ? 2 : 3+(focus-WAVE_FIRST)/2;
    const int rows = 3 + WAVE_MODULES/2, h3 = th + text_h(S_MD) + 2*p;
    const int foot = th * 2 + u * 4 / 3 + 3 * p;
    // Snap by one row, never register off-screen hit targets. The shortcut row
    // is shorter, so keep it in addition to the full-height modules where possible.
    int count = SDL_clamp((h - h3) / (hd + foot + th + gap), 1, rows-1);
    if (count > 3 && h < 4 * (hd + foot + 3*th + gap)) count = 3;
    int top = SDL_clamp(g_ui.wave_top, 0, rows-count);
    if (row < top) top = row;
    while (row >= top + count + (top <= 2 && top + count >= 2)) ++top;
    g_ui.wave_top = top;
    int buttons = top <= 2 && top + count >= 2;
    int end = top + count + buttons;
    int rh = (h + gap - buttons*(h3+gap)) / count - gap;
    fill(x+w-3, y, 3, h, LINE2);
    fill(x+w-3, y+h*top/rows, 3, h*end/rows-h*top/rows, ACCENT);
    w -= p + 3;
    const int wl = (w - gap) / 2, h1 = rh, h2 = rh;
    char s[96], a[48];
    if (!top) for (int i = 0; i < 2; i++) {
        const int px = x + i * (wl + gap), pw = i ? w - wl - gap : wl, cell = (pw - 2 * p) / 4, room = h1 - hd - 3 * th - 2 * p;
        int r = cell * 2 / 5; if (r > room / 2) r = room / 2; if (r > u * 5 / 2) r = u * 5 / 2;
        const int cy = y + hd + p + (room - 2 * r) / 2 + r;
        sa_panel(i, px, y, pw, h1, i ? "SOUND 5-8" : "SOUND 1-4", i ? "" : plg_track_name(tr), c);
        for (int k = 0; k < 4; k++) {
            const int q = 4 * i + k, cx = px + p + cell * k + cell / 2, on = focus == i; char v[24];
            knob(cx, cy, r, tr->p[P_M1 + q] / 127.f, on ? ACCENT : c, "", "", on, 0);
            if (on) axis_tag(cx + r + th / 3, cy - r, k, ACCENT);
            /* the name on two lines when it needs them */
            snprintf(a, sizeof a, "%s", wave_knob_name(t, q)); char *b = NULL;
            if (text_w(F_BOLD, S_SM, a) > cell - 2) { char *cut = NULL; for (char *z = a; *z; z++) if (*z == ' ' && (!cut || z - a <= (long)strlen(a) / 2 + 1)) cut = z; if (cut) { *cut = 0; b = cut + 1; } }
            const int ny = cy + r + p; const float w1 = text_w(F_BOLD, S_SM, a), w2 = b ? text_w(F_BOLD, S_SM, b) : 0;
            text_fit(F_BOLD, S_SM, cx - (w1 < cell ? w1 : cell) / 2, ny, cell, on ? TEXT : DIM, a);
            if (b) text_fit(F_BOLD, S_SM, cx - (w2 < cell ? w2 : cell) / 2, ny + th, cell, on ? TEXT : DIM, b);
            /* A performance knob can be a second view of a module control.
             * Then use the same units and precision in both locations. */
            const char *value = synth_param_text(tr, P_M1 + q, v, sizeof v);
            for (int slot = 0; slot < WAVE_SLOTS; slot++) if (wave_alias(t, slot) == q) {
                wave_value_text(t, slot, &tr->wed, tr->p, v, sizeof v); value = v; break;
            }
            text_c(F_SEMI, S_SM, cx, ny + (b ? 2 : 1) * th, on ? ACCENT : DIM, value);
            ui_input_add(&g_ui_input, (UiControl){ .rect = { cx - cell / 2, cy - r, cell, 2 * r + 3 * th + p }, .id = UI_CTL_SYNTH_KNOB_BASE + P_M1 + q });
        }
    }
    if (top <= 1 && end > 1) {
    const int y2 = y + (1-top)*(h1+gap), gh = h2 - hd - foot;
    {   /* what the channel plays now, from a rising zero crossing so that it stands still */
        const int gx = x + p, gw = wl - 2 * p, gy = y2 + hd; short v[SCOPE_N];
        const unsigned at = atomic_load_explicit(&g_play.scope_at, memory_order_acquire); const int live = atomic_load(&g_play.scope_live); int from = 0, top = 1;
        for (int i = 0; i < SCOPE_N; i++) v[i] = atomic_load_explicit(&g_play.scope[(at + (unsigned)i) % SCOPE_N], memory_order_relaxed);
        for (int i = 1; i < SCOPE_N / 2; i++) if (v[i - 1] < 0 && v[i] >= 0) { from = i; break; }
        for (int i = from; i < from + SCOPE_N / 2; i++) if (abs(v[i]) > top) top = abs(v[i]);
        snprintf(s, sizeof s, "%.1f dB", 20 * log10f(top / 32000.f));
        sa_panel(2, x, y2, wl, h2, "OUTPUT", live && top > 30 ? s : "Y plays it", c);
        for (int g = 1; g < 4; g++) { hline(gx, gy + gh * g / 4, gw, alpha(LINE2, 120)); vline(gx + gw * g / 4, gy, gh, alpha(LINE2, 90)); }
        int last = gy + gh / 2; const float gain = (gh / 2 - 2) / (float)(top > 6000 ? top : 6000);
        for (int i = 0; i < gw; i++) {
            const int yy = live ? gy + gh / 2 - (int)(v[from + i * (SCOPE_N / 2 - 1) / gw] * gain) : gy + gh / 2, lo = yy < last ? yy : last, hi = yy < last ? last : yy;
            fill(gx + i, lo, 1, hi - lo + 2, live ? c : LINE2); last = yy;
        }
        sa_knobs(2, x, y2, wl, h2, tr, c);
    }
    {   /* the strip's equaliser: the same three filters as audio.c */
        const int sx = x + wl + gap, sw = w - wl - gap, gx = sx + p, gw = sw - 2 * p, gy = y2 + hd;
        const float gl = exp2f((tr->p[P_EQLO] / 127.f - .5f) * 4) - 1, gt = exp2f((tr->p[P_EQHI] / 127.f - .5f) * 4) - 1, gm = exp2f((tr->p[P_EQMID] / 127.f - .5f) * 4) - 1;
        sa_panel(3, sx, y2, sw, h2, "TONE", "20 Hz - 20 kHz", GREEN);
        for (int g = 1; g < 4; g++) { hline(gx, gy + gh * g / 4, gw, alpha(LINE2, g == 2 ? 255 : 120)); vline(gx + gw * g / 4, gy, gh, alpha(LINE2, 90)); }
        for (int i = 0; i < gw; i++) {
            const float f = 20 * powf(1000, (float)i / gw), l = f / 250, hh = f / 4000, m = f / 1000, q = .8f * (m - 1 / m);
            /* low: 1 + gl / (1 + jl), high: 1 + gt * jhh / (1 + jhh), mid: 1 + gm / (1 + jq) */
            const float re = 1 + gl / (1 + l * l) + gt * hh * hh / (1 + hh * hh), im = -gl * l / (1 + l * l) + gt * hh / (1 + hh * hh), mr = 1 + gm / (1 + q * q), mi = -gm * q / (1 + q * q);
            float d = 10 * log10f((re * re + im * im) * (mr * mr + mi * mi) + 1e-6f) / 18; d = d > 1 ? 1 : d < -1 ? -1 : d;
            const int mid = gy + gh / 2, yy = mid - (int)(d * (gh / 2 - 2)); fill(gx + i, yy, 1, 2, GREEN); fill(gx + i, yy < mid ? yy + 2 : mid, 1, abs(mid - yy), alpha(GREEN, 30));
        }
        sa_knobs(3, sx, y2, sw, h2, tr, GREEN);
    }
    }
    if (buttons) {
    const int y3 = y + (2-top)*(rh+gap), bw = (w - 2 * gap) / 3;
    for (int i = 0; i < 3; i++) {
        const int bx = x + i * (bw + gap), on = focus == 4 + i; const char *head = i == 0 ? "PRESETS" : i == 1 ? "MATRIX" : "ENGINE", *tip = i == 0 ? "A opens them" : i == 1 ? "A opens it" : "A sets how many";
        if (i == 0) snprintf(s, sizeof s, "%d SOUNDS", plg_count(PLG_WAVE, 0)); else if (i == 1) snprintf(s, sizeof s, tr->nmod == 1 ? "%d ROUTE" : tr->nmod ? "%d ROUTES" : "NO ROUTES", tr->nmod); else snprintf(s, sizeof s, "%d OF %d CHANNELS", wave_count(), wave_max());
        rbox(bx, y3, bw, h3, u / 5, PANEL); if (on) frame(bx - 1, y3 - 1, bw + 2, h3 + 2, 2, ACCENT);
        text(F_SEMI, S_SM, bx + p, y3 + p, DIM, head); text_r(F_SEMI, S_SM, bx + bw - p, y3 + p, on ? TEXT : FAINT, tip);
        text_fit(F_BOLD, S_MD, bx + p, y3 + p + th, bw - 2 * p, on ? ACCENT : TEXT, s);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { bx, y3, bw, h3 }, .id = UI_CTL_SYNTH_PANEL_BASE + 4 + i });
    }
    }
    for (int i = top < 3 ? 3 : top; i < end; ++i) {
        int by = y + (i-top-buttons)*(rh+gap) + buttons*(h3+gap);
        wave_module((i-3)*2, x, by, wl, rh, tr);
        wave_module((i-3)*2+1, x+wl+gap, by, w-wl-gap, rh, tr);
    }
}

static void draw_adsr(int x, int y, int w, int h, const Track *tr, int stage, int selected, Col cc) {
    int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM);
    rbox(x, y, w, h, u / 5, PANEL);
    fill(x, y, w, 2, GREEN);
    text(F_BOLD, S_SM, x + u / 2, y + p / 2, GREEN, "ENVELOPE");
    text_r(F_SEMI, S_SM, x + w - u / 2, y + p / 2 + 1, FAINT, "A / D / S / R  \xC2\xB7  the two sticks turn all four");
    int px = x + p, py = y + th + p, pw = w - 2 * p, ph = h - 3 * th - 2 * p;
    if (pw < 8 || ph < 8) return;
    float a = env_time(tr->p[P_ATK]), d = env_time(tr->p[P_DEC]), r = env_time(tr->p[P_REL]);
    float sus = tr->p[P_SUS] / 127.f;
    float hold = 0.35f * (a + d + r + 0.35f);
    float total = a + d + r + hold;
    int wa = (int)(pw * a / total), wd = (int)(pw * d / total), wr = (int)(pw * r / total);
    if (wa < 2) wa = 2; if (wd < 2) wd = 2; if (wr < 2) wr = 2;
    int wh = pw - wa - wd - wr;
    if (wh < 2) { wh = 2; if (wa + wd + wr + wh > pw) wa = pw - wd - wr - wh; }
    int xa = px + wa, xd = xa + wd, xs = xd + wh, xr = xs + wr;
    int top = py, bot = py + ph;
    int sy = bot - (int)(sus * ph);
    if (selected) frame(x - 1, y - 1, w + 2, h + 2, 2, ACCENT);
    if (selected) {
        int sx0 = stage == 0 ? px : stage == 1 ? xa : stage == 2 ? xd : xs;
        int sx1 = stage == 0 ? xa : stage == 1 ? xd : stage == 2 ? xs : xr;
        if (sx1 <= sx0) sx1 = sx0 + 1;
        fill(sx0, py, sx1 - sx0, ph, alpha(ACCENT, 28));
    }
    for (int i = 0; i < pw; i++) {
        int yy;
        if (px + i < xa) yy = bot - (bot - top) * (px + i - px) / (wa > 0 ? wa : 1);
        else if (px + i < xd) { int t = (px + i) - xa; yy = top + (bot - top) * (1.f - sus) * t / (wd > 0 ? wd : 1); }
        else if (px + i < xs) yy = sy;
        else { int t = (px + i) - xs; yy = sy + (bot - sy) * t / (wr > 0 ? wr : 1); }
        if (yy < py) yy = py;
        if (yy > bot) yy = bot;
        fill(px + i, yy + 1, 1, bot - yy, alpha(GREEN, 26));
        fill(px + i, yy, 1, 2, GREEN);
    }
    static const char *ST[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
    /* Short attacks and decays can be one pixel apart. Keep labels on a
     * stable four-column grid while the graph shows the real timing. */
    for (int k = 0; k < 4; k++) {
        Col c = selected && stage == k ? ACCENT : TEXT;
        int cx = px + (2*k+1)*pw/8;
        text_c(F_BOLD, S_SM, cx, bot + 2, c, ST[k]);
        if (selected) axis_tag(cx + (int)text_w(F_BOLD, S_SM, ST[k]) / 2 + th, bot + 2, k, c);
        char v[16];
        if (k == 2) snprintf(v, sizeof v, "%d%%", tr->p[P_SUS] * 100 / 127);
        else snprintf(v, sizeof v, "%.0f ms", env_time(tr->p[P_ATK + k]) * 1000.f);
        text_c(F_SEMI, S_SM, cx, bot + 2 + th, c, v);
    }
}

/* ---- SYNTH: the wavetable engine -------------------------------------------------------------
 * Faceplate, wavetable/filter display, eight macro knobs, the envelope and the
 * stick assignment. No effects: the mixer's two sends handle that.
 * Rows (g_ui.syn_row): 0 instrument, 1 preset, 2-3 knobs, 4 envelope, 5 sticks. */
#include "sampler.c"
static void draw_synth(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, t = g_ui.track;
    const Track *tr = &g_song.tr[t];
    synth_focus();
    /* 1.25: THIS PAD mode on a kit: draw the pad's values (its own, else the channel's) */
    static Track view;
    int padm = track_kit(tr) && g_ui.sa_scope, pd = g_ui.sa_pad;
    if (padm) {
        view = *tr;
        for (int k = 0; k < NPARAMS; k++) { int q = sa_pp_index(k); if (q >= 0 && tr->sa_pp[pd][q]) view.p[k] = (uint8_t)(tr->sa_pp[pd][q] - 1); }
        view.p[P_PAN] = tr->sa_pp[pd][SAP_PAN] ? (uint8_t)(tr->sa_pp[pd][SAP_PAN] - 1) : 64;
        tr = &view;
    }
    int e = tr->engine, cat = plugin_cat(e);
    Col cc = CATC[cat], tc = TRACKC[t];
    char s[200];
    /* faceplate */
    int fx = b.x + p, fy = b.y + p, fw = b.w - 2 * p;
    int fh = text_h(S_LG) + text_h(S_SM) * 2 + p * 4;
    if (is_wave_track(t) && !tr->wmiss[0] && b.w >= 600) fh -= text_h(S_SM);
    rbox(fx, fy, fw, fh, u / 3, PANEL);
    fill(fx, fy, u / 4, fh, cc);
    for (int i = 0; i < 8; i++) fill(fx + fw * (60 + i * 5) / 100, fy, fw * 5 / 100, fh, alpha(cc, 6 + i * 3));
    ui_input_add(&g_ui_input, (UiControl){ .rect = { fx, fy, fw / 2, fh }, .id = UI_CTL_SYN_PLUGIN });
    ui_input_add(&g_ui_input, (UiControl){ .rect = { fx + fw / 2, fy, fw - fw / 2, fh }, .id = UI_CTL_SYN_PRESET });
    int plug = plg_of(tr), pcat = plg_track_cat(tr);
    snprintf(s, sizeof s, "%s", e == ENG_SA ? (track_kit(tr) ? "DRUMS" : "KEYS") : (plug == PLG_WAVE || smp_track(tr)) && pcat ? plg_cat_name(plug, pcat) : CAT_NAME[cat]);
    int cw = (int)text_w(F_BOLD, S_SM, s) + u / 2;
    rbox(fx + u / 2, fy + p + 2, cw, text_h(S_SM) + 2, 3, cc);
    text(F_BOLD, S_SM, fx + u / 2 + u / 4, fy + p + 2, BG, s);
    float nx = fx + u / 2 + cw + u / 2;
    int wv = is_wave_track(t);
    snprintf(s, sizeof s, g_ui.syn_row == 0 ? "<  %s  >" : "%s", PLG_NAME[plug]);
    float nw = text(F_BOLD, S_LG, nx, fy + p - 2, g_ui.syn_row == 0 ? ACCENT : TEXT, s);
    snprintf(s, sizeof s, "%s", tr->name);
    float tw = text(F_SEMI, S_SM, nx + nw + u / 2, fy + p + 3, tc, s);
    if (track_kit(tr)) {                                    /* what the knobs edit: the channel or one pad */
        snprintf(s, sizeof s, padm ? "EDITING  %s  ONLY" : "EDITING ALL PADS", sa_pad_names[pd]);
        int bw2 = (int)text_w(F_BOLD, S_SM, s) + u / 2, bx2 = (int)(nx + nw + u + tw);
        rbox(bx2, fy + p + 2, bw2, text_h(S_SM) + 2, 3, padm ? ACCENT : PANEL2);
        text(F_BOLD, S_SM, bx2 + u / 4, fy + p + 2, padm ? BG : DIM, s);
    }
    { int id = plg_track_id(tr); snprintf(s, sizeof s, "<  %s  %d/%d  >", plg_track_name(tr), plg_row(plug, pcat, id) + 1, plg_count(plug, pcat)); }
    text_r(F_BOLD, S_MD, fx + fw - u / 2, fy + p, g_ui.syn_row == 1 ? ACCENT : DIM, s);
    char full[160]; snprintf(full, sizeof full, "%d of %d in use: this channel plays LITE. Free one, or raise WAVE4ALL CHANNELS in SETTINGS > SONG.", wave_count(), wave_max());
    if (wv && tr->wmiss[0]) snprintf(full, sizeof full, "Sound not found: %s. Playing INIT until its file is back in the wave folder or you pick another.", tr->wmiss);
    text_wrap2(F_SEMI, S_SM, fx + u / 2, fy + p * 2 + text_h(S_LG), fw - u, mixc(TEXT, DIM, 0.4f),
               wv && tr->wmiss[0] ? full : wv ? "D-pad scrolls through sound, mixer, oscillators, filters, envelopes, LFOs and effects."
                  : plug == PLG_WAVE ? full : smp_track(tr) ? smp_about(tr) : plugin_blurb(e));
    if (g_ui.syn_row == 0) frame(fx, fy, fw, fh, 2, ACCENT);
    if (g_ui.syn_row == 1) hline(fx + fw - u / 2 - (int)text_w(F_BOLD, S_MD, s), fy + p + text_h(S_MD) + 1, (int)text_w(F_BOLD, S_MD, s), ACCENT);
    /* wavetable + filter display */
    int vis_h = b.h * 18 / 100;
    if (vis_h < u * 3) vis_h = u * 3;
    if (vis_h > u * 5) vis_h = u * 5;
    int vy = fy + fh + p;
    if (smp_track(tr)) { draw_sampler_surface(b.x + p, vy, b.w - 2 * p, b.y + b.h - vy - p, tr, cc); return; }
    if (e == ENG_SA) { draw_sample_surface(b.x + p, vy, b.w - 2 * p, b.y + b.h - vy - p, tr, cc); return; }
    if (e <= ENG_PLUCK) {
        int wave_h = b.y + b.h - vy - p;
        if (wave_h > 0 && wv) draw_wave_surface(b.x + p, vy, b.w - 2 * p, wave_h, tr, cc);
        else if (wave_h > 0) draw_instrument_surface(b.x + p, vy, b.w - 2 * p, wave_h, tr, cc, wv);
        return;
    }
    draw_synth_panels(b.x + p, vy, b.w - 2 * p, vis_h, tr, e, cc);
    /* eight macro knobs, two rows of four, then the envelope picture */
    int ky = vy + vis_h + p, th = text_h(S_SM);
    /* Density mockup: keep the instrument readable while recovering vertical space. */
    int stick_h = u + p;
    int hint_h = th + p;
    int env_h = u * 4; if (env_h < u * 3) env_h = u * 3; if (env_h > u * 4) env_h = u * 4;
    int avail = b.y + b.h - ky - env_h - stick_h - hint_h;
    int kr = (int)((avail - 2 * (u + th * 2)) / 5.2f);
    if (kr > u * 2) kr = u * 2;
    if (kr < u * 2 / 3) kr = u * 2 / 3;
    int cell = kr * 2 + u + th * 2;
    for (int k = 0; k < 8; k++) {
        int row = k / 4, col = k % 4;
        int cx = b.x + b.w * (2 * col + 1) / 8, cy = ky + kr + row * cell;
        char vb[24]; const char *v = plugin_knob_text(e, k, tr->p[P_M1 + k], vb, sizeof vb);
        char nm[32]; snprintf(nm, sizeof nm, padm && g_song.tr[t].sa_pp[pd][k] ? "%s *" : "%s", macro_name(e, k));
        knob(cx, cy, kr, tr->p[P_M1 + k] / 127.f, padm && g_song.tr[t].sa_pp[pd][k] ? ACCENT : cc, nm, v, g_ui.syn_row == 2 + row && g_ui.syn_col == col, g_ui.syn_row == 2 + row && g_ui.syn_col == col);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { cx - kr, cy - kr, kr * 2, kr * 2 },
                                               .id = UI_CTL_SYNTH_KNOB_BASE + k });
        if (g_ui.syn_row == 2 + row) axis_tag(cx + kr + text_h(S_SM) / 2, cy - kr - text_h(S_SM) / 2, col, g_ui.syn_col == col ? ACCENT : DIM);
    }
    int ey = ky + 2 * cell;
    draw_adsr(b.x + p, ey, b.w - 2 * p, env_h, tr, g_ui.syn_col, g_ui.syn_row == 4, cc);
    int sy = ey + env_h + p;
    for (int a = 0; a < 2; a++) {
        int x = b.x + p + a * (b.w / 2), w = b.w / 2 - 2 * p, sel = g_ui.syn_row == 5 && g_ui.syn_col == a;
        rbox(x, sy, w, u * 3 / 2, u / 4, sel ? PANEL2 : PANEL);
        if (sel) frame(x, sy, w, u * 3 / 2, 2, ACCENT);
        int k = tr->stick_p[a];
        if (padm) {
            int pv = g_song.tr[t].sa_pp[pd][SAP_PAN] ? g_song.tr[t].sa_pp[pd][SAP_PAN] - 1 : 64;
            if (a == 0) { if (pv == 64) snprintf(s, sizeof s, "%s PAN:  CENTRE   (hold A + left / right)", sa_pad_names[pd]);
                          else snprintf(s, sizeof s, "%s PAN:  %s %d", sa_pad_names[pd], pv < 64 ? "LEFT" : "RIGHT", abs(pv - 64) * 100 / 63); }
            else snprintf(s, sizeof s, "A: RESET %s (follow the channel)", sa_pad_names[pd]);
        } else
        snprintf(s, sizeof s, "L STICK %s:  %s", a ? "UP/DOWN" : "LEFT/RIGHT", k < 8 ? macro_name(e,k) : k < NPARAMS ? PARAM_NAME[k] : "?");
        text_fit(F_BOLD, S_SM, x + u / 2, vcen(S_SM, sy, u * 3 / 2), w - u, sel ? TEXT : DIM, s);
    }
    int hy = sy + stick_h + p;
    if (hy + th < b.y + b.h)
        text_c(F_SEMI, S_SM, b.x + b.w / 2.f, hy, FAINT, "THE STICKS TURN THE WHOLE ROW (SEE THE L / R TAGS)  \xC2\xB7  hold A + d-pad: one knob");
}

/* the preset menu: PLUGIN | CATEGORY | PRESET, loaded on the channel as you move. The lists come
 * from plg_* in synth.c, the same functions the buttons use. */
static void draw_plugins(void) {
    int u = g_lay.u, W = g_lay.W, p = g_lay.pad, t = g_ui.track;
    const Track *tr = &g_song.tr[t];
    int plug = g_ui.pb_plug, cat = g_ui.pb_cat, full = plug == PLG_WAVE && !wave_free_for(t);
    SDL_Rect b = g_lay.body;
    int x = u / 2, y = b.y + u / 3, w = W - u, h = b.h - u * 2 / 3;
    fill(0, b.y, W, b.h, alpha(BG, 215));
    rbox(x, y, w, h, u / 3, PANEL);
    frame(x, y, w, h, 1, LINE2);
    float tw = text(F_BOLD, S_MD, x + u / 2, y + p, ACCENT, "PRESETS");
    char s[160]; snprintf(s, sizeof s, "%s  \xC2\xB7  %s", tr->name, plg_track_name(tr));
    float sw = text_w(F_SEMI, S_SM, s), room = w - u * 2 - tw;
    text_fit(F_SEMI, S_SM, x + w - u / 2 - (sw < room ? sw : room), y + p + 2, room, TRACKC[t], s);
    int blurb_h = text_h(S_SM) + p * 3, gap = u / 4;
    int cy = y + text_h(S_MD) + p * 3, ch = y + h - cy - blurb_h - p;
    int cw[3] = { w * 25 / 100, w * 28 / 100, 0 }, cx[3];
    cw[2] = w - cw[0] - cw[1] - 4 * gap;
    cx[0] = x + gap; cx[1] = cx[0] + cw[0] + gap; cx[2] = cx[1] + cw[1] + gap;
    int rh = text_h(S_MD) + p * 2, head = text_h(S_SM) + p * 2, rows = (ch - head) / rh;
    static const char *HEAD[3] = { "PLUGIN", "CATEGORY", "PRESET" };
    for (int c = 0; c < (full ? 1 : 3); c++) {
        int foc = g_ui.pb_col == c, sel = c == 0 ? plug : c == 1 ? cat : g_ui.pb_pre;
        int cnt = c == 0 ? NPLG : c == 1 ? plg_cats(plug) : plg_count(plug, cat), right = cx[c] + cw[c] - u / 3;
        rbox(cx[c], cy, cw[c], ch, u / 5, foc ? PANEL2 : alpha(PANEL2, 120));
        text(F_BOLD, S_SM, cx[c] + u / 3, cy + p, foc ? ACCENT : FAINT, HEAD[c]);
        if (c == 2) { snprintf(s, sizeof s, "%d / %d", cnt ? sel + 1 : 0, cnt); text_r(F_SEMI, S_SM, right, cy + p, FAINT, s); }
        int top = sel - rows / 2;
        if (top > cnt - rows) top = cnt - rows;
        if (top < 0) top = 0;
        for (int i = top; i < cnt && i - top < rows; i++) {
            int yy = cy + head + (i - top) * rh, on = i == sel, tx = cx[c] + u / 3;
            Col cc = CATC[c == 0 ? plg_cat_engine(i, 0) : plg_cat_engine(plug, c == 1 ? i : cat)];
            if (on) rbox(cx[c] + 2, yy, cw[c] - 4, rh - 2, 4, foc ? mixc(cc, PANEL2, 0.55f) : LINE);
            if (i < 1000) ui_input_add(&g_ui_input, (UiControl){ .rect = { cx[c], yy, cw[c], rh }, .id = UI_CTL_PRESET_BASE + c * 1000 + i });
            if (c == 2 && library_fav(plug, plg_id(plug, cat, i))) { rbox(right - u / 3, yy + rh / 2 - u / 6 - 1, u / 3, u / 3, u / 6, ACCENT); }
            if (c < 2) { fill(tx - p / 2, yy + rh / 4, 4, rh / 2, cc); tx += u / 3; }
            int width = right - tx - (c == 2 ? u / 2 : 0);
            s[0] = 0;
            if (c == 0 && i == PLG_WAVE) snprintf(s, sizeof s, "%d/%d", wave_count(), wave_max());
            if (c == 1) snprintf(s, sizeof s, "%d", plg_count(plug, i));
            if (s[0]) {
                text_r(F_SEMI, S_SM, right, vcen(S_SM, yy, rh - 2), on ? TEXT : FAINT, s);
                width -= (int)text_w(F_SEMI, S_SM, s) + p;
            }
            text_fit(on ? F_BOLD : F_SEMI, S_MD, tx, vcen(S_MD, yy, rh - 2), width, on ? TEXT : c == 1 && !plg_count(plug, i) ? FAINT : DIM,
                     c == 0 ? PLG_NAME[i] : c == 1 ? plg_cat_name(plug, i) : plg_name(plug, plg_id(plug, cat, i)));
        }
        if (cnt > rows) {
            int bh = ch - head - p, th = bh * rows / cnt;
            fill(cx[c] + cw[c] - 4, cy + head, 2, bh, LINE);
            fill(cx[c] + cw[c] - 4, cy + head + (bh - th) * top / (cnt - rows), 2, th, foc ? ACCENT : DIM);
        }
    }
    if (full) {                               /* who has the instances, and what to do about it */
        int fx = cx[1], fw = x + w - gap - fx, ty = cy + p, lh = text_h(S_MD) + p * 2, tx = fx + u / 2;
        rbox(fx, cy, fw, ch, u / 5, alpha(PANEL2, 120));
        snprintf(s, sizeof s, "%d OF %d IN USE", wave_count(), wave_max());
        text(F_BOLD, S_LG, tx, ty, ACCENT, s); ty += text_h(S_LG) + p * 2;
        for (int k = 0; k < g_song.track_count; k++) if (wave_has(k)) {
            fill(tx, ty + p / 2, 4, text_h(S_MD) - p, TRACKC[k]);
            float nw = text(F_BOLD, S_MD, tx + u / 2, ty, TEXT, g_song.tr[k].name);
            text_fit(F_SEMI, S_MD, tx + u + nw, ty, fw - u * 2 - nw, DIM, plg_track_name(&g_song.tr[k]));
            ty += lh;
        }
        ty += p;
        snprintf(s, sizeof s, "%s keeps its sound.", tr->name);
        text_fit(F_SEMI, S_SM, tx, ty, fw - u, TEXT, s); ty += text_h(S_SM) + p * 2;
        text_wrap2(F_SEMI, S_SM, tx, ty, fw - u, DIM, "Change one of these to another plugin, or raise WAVE4ALL CHANNELS in SETTINGS > SONG.");
    }
    static const char *ABOUT[NPLG] = { "wave4all wavetable engine. Heavier on the CPU.", "Light wavetable engine. Works on every channel.",
        "Drum kits and pitched samples.", "Recorded and made instruments, loops, and your own files.", "Sends this channel's notes to MIDI OUT." };
    if (plug == PLG_WAVE && tr->wave && tr->wmiss[0]) snprintf(s, sizeof s, "Sound not found: %s. Playing INIT until you pick another.", tr->wmiss);
    else snprintf(s, sizeof s, "%s", plug == PLG_SAMPLER && smp_track(tr) ? smp_about(tr) : ABOUT[plug]);
    text_fit(F_SEMI, S_SM, x + u / 2, y + h - blurb_h + p, w - u, mixc(TEXT, DIM, 0.3f), s);
}
