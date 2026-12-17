/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- ROLL/CUT ---------------------------------------------------------------------------- */
static int is_black(int n) { int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
static int in_scale(int n) {
    static const int MIN[12] = { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 }, MAJ[12] = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 };
    int k = ((n - g_song.key) % 12 + 12) % 12;
    return g_song.scale ? MAJ[k] : MIN[k];
}
static const char *NOTE_N[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static void roll_header(const Clip *c, const char *mode) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, h = u * 6 / 5;
    fill(b.x, b.y, b.w, h, PANEL);
    char s[160];
    snprintf(s, sizeof s, "%s  \xC2\xB7  BAR %d  \xC2\xB7  %s", g_song.tr[c->track].name, c->start / BAR_TICKS + 1, mode);
    text(F_BOLD, S_SM, b.x + u / 2, vcen(S_SM, b.y, h), TRACKC[c->track], s);
}

static void draw_roll_notes(const Clip *c) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, hh = u * 6 / 5, kw = u * 2 + u / 2, lane_h = u * 4;
    int kit = track_kit(&g_song.tr[c->track]);
    if (kit) kw = u*5;
    static const int CW[6] = { 6, 8, 10, 14, 18, 26 };     /* step width in tenths of u */
    int cw = u * CW[g_ui.roll_zoom < 0 ? 0 : g_ui.roll_zoom > 5 ? 5 : g_ui.roll_zoom] / 10;
    int rh = u * 3 / 4 < 10 ? 10 : u * 3 / 4;
    int gx = b.x + kw, gy = b.y + hh, gw = b.w - kw, gh = b.h - hh - lane_h;
    int rows = gh / rh, cols = gw / cw, steps = c->len / STEP_TICKS;
    static const char *LANE_LABEL[NLANEMODES] = { "NOTES", "VELOCITY", "LANE A", "LANE B" };
    char mode[80];
    snprintf(mode, sizeof mode, "%d NOTES  \xC2\xB7  %s  \xC2\xB7  %s%d", c->nnotes, LANE_LABEL[g_ui.lane], NOTE_N[g_ui.pitch % 12], g_ui.pitch / 12 - 1);
    if (kit) {
        int k = sa_pad(g_ui.pitch);
        snprintf(mode, sizeof mode, "SAMPLE4ALL   /   %s   /   %s   %d", LANE_LABEL[g_ui.lane],
                 k < 0 ? "UNASSIGNED" : sa_pad_names[k], g_ui.pitch);
    }
    roll_header(c, mode);
    int pitch[128], row[128], cursor = g_ui.pitch;
    if (kit) {
        int count = kit_rows(c, pitch, row);
        cursor = row[g_ui.pitch];
        if (count < rows) { rows = count; rh = gh / rows; }
        if (g_ui.pitch_top >= count) g_ui.pitch_top = count-1;
        if (g_ui.pitch_top < rows-1) g_ui.pitch_top = rows-1;
    }
    if (cursor > g_ui.pitch_top) g_ui.pitch_top = cursor;
    if (cursor <= g_ui.pitch_top - rows) g_ui.pitch_top = cursor + rows - 1;
    if (g_ui.step < g_ui.roll_scroll) g_ui.roll_scroll = g_ui.step;
    if (g_ui.step >= g_ui.roll_scroll + cols) g_ui.roll_scroll = g_ui.step - cols + 1;
    int top = g_ui.pitch_top, s0 = g_ui.roll_scroll;
    for (int r = 0; r < rows; r++) {
        int p = kit ? pitch[top - r] : top - r, y = gy + r * rh;
        if (p < 0) break;
        Col kc = is_black(p) ? LINE : TEXT;
        fill(b.x, y, kw - 1, rh - 1, kc);
        if (kit) {
            int k = sa_pad(p);
            fill(b.x,y,kw-1,rh-1,k < 0 ? BG : p == g_ui.pitch ? ACCENT : PANEL2);
            char label[24];
            snprintf(label,sizeof label,"%d  %s",p,k < 0 ? "-" : sa_pad_names[k]);
            text_fit(F_BOLD,S_SM,b.x+3,vcen(S_SM,y,rh),kw-5,p == g_ui.pitch && k >= 0 ? BG : TEXT,label);
        } else if (p % 12 == 0) { char s[8]; snprintf(s, sizeof s, "C%d", p / 12 - 1); text_r(F_BOLD, S_SM, b.x + kw - 4, vcen(S_SM, y, rh), BG, s); }
        fill(gx, y, gw, rh - 1, (kit ? sa_pad(p) >= 0 : in_scale(p)) ? PANEL : BG);
        if (p == g_ui.pitch) fill(gx, y, gw, rh - 1, PANEL2);
    }
    for (int k = 0; k <= cols && s0 + k <= steps; k++) vline(gx + k * cw, gy, rows * rh, (s0 + k) % 16 == 0 ? LINE2 : (s0 + k) % 4 == 0 ? LINE : LINE);
    if (steps - s0 < cols) fill(gx + (steps - s0) * cw + 1, gy, gw - (steps - s0) * cw, rows * rh, BG);
    Col tc = TRACKC[c->track];
    for (int i = 0; i < c->nnotes; i++) {
        const Note *n = &c->notes[i];
        int r = top - (kit ? row[n->pitch & 127] : n->pitch);
        if (r < 0 || r >= rows) continue;
        int x = gx + (int)((n->t / (double)STEP_TICKS - s0) * cw), w = (int)(n->len / (double)STEP_TICKS * cw);
        if (x + w < gx || x > b.x + b.w) continue;
        if (x < gx) { w -= gx - x; x = gx; }
        rbox(x + 1, gy + r * rh + 1, w - 2 > 2 ? w - 2 : 2, rh - 3, 2, mixc(mixc(BG, tc, 0.5f), tc, n->vel / 127.f));
    }
    /* cursor + playhead */
    if (g_ui.lane == LANE_NOTES) cursor_box(gx + (g_ui.step - s0) * cw, gy + (top - cursor) * rh, cw, rh - 1);
    double pt = play_tick() - c->start;
    int ln = atomic_load(&g_play.ln_mode[c->track]);
    if (ln >= 0 && c->len > 0 && pt > 0) pt = fmod(pt, c->len);
    if (pt >= 0 && pt < c->len) { int px = gx + (int)((pt / STEP_TICKS - s0) * cw); if (px >= gx && px < b.x + b.w) fill(px, gy, 2, rows * rh, alpha(TEXT, 200)); }
    /* lane strip: velocity or an automation lane */
    int ly = b.y + b.h - lane_h;
    fill(b.x, ly, b.w, lane_h, PANEL);
    hline(b.x, ly, b.w, LINE2);
    const char *lname = g_ui.lane == LANE_VEL ? "VEL" : g_ui.lane >= LANE_A ? track_param(c->track, c->lane_param[g_ui.lane - LANE_A]) : "VEL";
    char ls[48];
    if (g_ui.lane >= LANE_A) { int pk = c->lane_param[g_ui.lane - LANE_A]; snprintf(ls, sizeof ls, "%s", pk < 8 ? macro_name(g_song.tr[c->track].engine, pk) : lname); lname = ls; }
    text_fit(F_BOLD, S_SM, b.x + 4, ly + 4, kw - 6, g_ui.lane != LANE_NOTES ? ACCENT : DIM, lname);
    int lh = lane_h - 8;
    for (int k = 0; k < cols && s0 + k < steps; k++) {
        int st = s0 + k, x = gx + k * cw;
        if (g_ui.lane >= LANE_A) {
            int v = c->lane[g_ui.lane - LANE_A][st];
            if (v != LANE_EMPTY) fill(x + 1, ly + 4 + lh - v * lh / 127, cw - 2 > 1 ? cw - 2 : 1, v * lh / 127 + 1, WARN);
        } else
            for (int i = 0; i < c->nnotes; i++)
                if (c->notes[i].t / STEP_TICKS == st) { int v = c->notes[i].vel; fill(x + 1, ly + 4 + lh - v * lh / 127, cw / 2 > 2 ? cw / 2 : 2, v * lh / 127, tc); break; }
    }
    if (g_ui.lane != LANE_NOTES) frame(gx + (g_ui.step - s0) * cw, ly + 2, cw, lane_h - 4, 2, ACCENT);
}

static void fmt_cut(const Clip *c, int f, char *s, size_t n) {
    const AudioEdit *e = &c->ed;
    float len_s = c->sample >= 0 && g_samples[c->sample].data ? (float)g_samples[c->sample].frames / g_rate : 0;
    switch (f) {
    case CUT_START: snprintf(s, n, "%.2f s", e->start * len_s); break;
    case CUT_END: snprintf(s, n, "%.2f s", e->end * len_s); break;
    case CUT_GAIN: snprintf(s, n, "%+.1f dB", e->gain_db); break;
    case CUT_FADEIN: snprintf(s, n, "%.0f ms", e->fade_in * 1000); break;
    case CUT_FADEOUT: snprintf(s, n, "%.0f ms", e->fade_out * 1000); break;
    case CUT_PITCH: snprintf(s, n, "%+d st", e->semis); break;
    case CUT_FINE: snprintf(s, n, "%+d ct", e->cents); break;
    case CUT_MODE: snprintf(s, n, e->keylock ? "KEY LOCK" : "REPITCH"); break;
    case CUT_STRETCH: snprintf(s, n, "x %.2f", e->stretch); break;
    case CUT_REVERSE: snprintf(s, n, e->reverse ? "ON" : "off"); break;
    case CUT_NORMALISE: snprintf(s, n, "press A"); break;
    case CUT_FIT: snprintf(s, n, "press A"); break;
    }
}

static void draw_cut(const Clip *c) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad;
    const Sample *sm = c->sample >= 0 ? &g_samples[c->sample] : NULL;
    char mode[120];
    snprintf(mode, sizeof mode, "AUDIO  \xC2\xB7  %s  \xC2\xB7  %.1f s", sm && sm->data ? sm->name : "missing", sm && sm->data ? (double)sm->frames / g_rate : 0.0);
    roll_header(c, mode);
    int wy = b.y + u * 6 / 5 + p, wh = (b.h - u * 6 / 5) * 45 / 100, wx = b.x + p, ww = b.w - 2 * p;
    fill(wx, wy, ww, wh, PANEL);
    if (sm && sm->peaks) {
        int mid = wy + wh / 2;
        int x0 = wx + (int)(c->ed.start * ww), x1 = wx + (int)(c->ed.end * ww);
        Col wc = TRACKC[c->track];
        for (int px = 0; px < ww; px++) {
            int k0 = (int)((long)px * sm->npeaks / ww), k1 = (int)((long)(px + 1) * sm->npeaks / ww);
            int m = 0;
            for (int k = k0; k <= k1 && k < sm->npeaks; k++) if (sm->peaks[k] > m) m = sm->peaks[k];
            if (c->ed.reverse) { int kk = sm->npeaks - 1 - k0; m = kk >= 0 && kk < sm->npeaks ? sm->peaks[kk] : m; }
            int a = m * (wh / 2 - 4) / 255;
            int inside = wx + px >= x0 && wx + px < x1;
            if (a) vline(wx + px, mid - a, 2 * a, inside ? wc : mixc(PANEL, wc, 0.25f));
        }
        fill(x0, wy, 2, wh, WARN); fill(x1 - 2, wy, 2, wh, WARN);
        text(F_BOLD, S_SM, x0 + 4, wy + 2, WARN, "START");
        text_r(F_BOLD, S_SM, x1 - 4, wy + 2, WARN, "END");
        /* fade ramps, drawn over the trimmed part */
        float len_s = (float)sm->frames / g_rate * (c->ed.end - c->ed.start);
        if (len_s > 0) {
            int fi = (int)(c->ed.fade_in / len_s * (x1 - x0)), fo = (int)(c->ed.fade_out / len_s * (x1 - x0));
            for (int k = 0; k < fi && k < x1 - x0; k += 2) fill(x0 + k, wy + wh - 2 - (wh - 4) * k / (fi ? fi : 1), 2, 2, TEXT);
            for (int k = 0; k < fo && k < x1 - x0; k += 2) fill(x1 - k, wy + wh - 2 - (wh - 4) * k / (fo ? fo : 1), 2, 2, TEXT);
        }
    } else text_c(F_BOLD, S_MD, wx + ww / 2.f, wy + wh / 2.f - u / 2, DIM, "The sample file is missing");
    /* the 12 edit boxes */
    int gy = wy + wh + p, gh = b.y + b.h - gy - p, bw = (ww - 3 * p) / 4, bh = (gh - 2 * p) / 3;
    for (int f = 0; f < NCUT; f++) {
        int x = wx + (f % 4) * (bw + p), y = gy + (f / 4) * (bh + p), sel = f == g_ui.cut_field;
        rbox(x, y, bw, bh, u / 4, sel ? PANEL2 : PANEL);
        if (sel) frame(x, y, bw, bh, 2, ACCENT);
        text(F_SEMI, S_SM, x + u / 2, y + u / 4, DIM, CUT_NAME[f]);
        char v[32]; fmt_cut(c, f, v, sizeof v);
        text_fit(F_BOLD, bh > u * 2 + u / 2 ? S_LG : S_MD, x + u / 2, y + bh - text_h(S_LG) - u / 3, bw - u, sel ? TEXT : mixc(TEXT, DIM, 0.2f), v);
    }
}

static void draw_roll(void) {
    SDL_Rect b = g_lay.body;
    if (g_ui.clip < 0 || !g_song.clip[g_ui.clip].used) {
        text_c(F_BOLD, S_LG, b.x + b.w / 2.f, b.y + b.h / 2.f - g_lay.u * 2, TEXT, "No clip selected");
        text_c(F_SEMI, S_MD, b.x + b.w / 2.f, b.y + b.h / 2.f, DIM, "Pick a clip in ARRANGE (A on it), then R1.");
        text_c(F_SEMI, S_MD, b.x + b.w / 2.f, b.y + b.h / 2.f + g_lay.u * 3 / 2, DIM, "Or press A here to make one at the ARRANGE cursor.");
        return;
    }
    const Clip *c = &g_song.clip[g_ui.clip];
    if (c->kind == CLIP_AUDIO) draw_cut(c); else draw_roll_notes(c);
}
