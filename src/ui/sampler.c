/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included by ui/synth.c: not compiled on its own). */
/* ---- SAMPLER ------------------------------------------------------------------------------------
 * KEYBOARD and ONE SHOT: the recording over the whole width, below it the keys with a box for every recording
 * (key range across, velocity up). SLICES: sixteen pads, and beside them the one slice. The curves are the
 * engine's own (sampler.h), the line that runs is the newest note. Panel numbers: synth_panel() in synth.c. */
SmpGeo g_smp_geo;

/* what is on the screen: one recording of the instrument, or the user's file */
typedef struct { const int16_t *s16; const float *f32; int ch, rate; uint32_t at, n; const SmpCuts *cuts; SmpZone z; } SmpView;
static const char *smp_about(const Track *tr) {
    static char s[160]; const SmpInst *in = smp_track_inst(tr);
    if (tr->wmiss[0]) { snprintf(s, sizeof s, "Instrument not found: %s. It is silent until its file is back or you pick another.", tr->wmiss); return s; }
    return in ? in->info : smp_track_file(tr) ? "A file of your own. PLAY AS cuts it into slices or plays it over the keys." : "Nothing loaded. A on the preset line opens the library, X the file browser.";
}
static int smp_view(const Track *tr, int zone, SmpView *v) {
    memset(v, 0, sizeof *v); v->ch = 1; v->rate = g_rate;
    const SmpInst *in = smp_track_inst(tr); const Sample *f = smp_track_file(tr);
    if (in) { if (in->nz < 1) return 0; v->z = in->z[zone >= 0 && zone < in->nz ? zone : 0]; v->s16 = atomic_load(&in->pcm); v->ch = in->ch ? in->ch : 1; v->rate = in->rate ? in->rate : g_rate; v->at = v->z.at; v->n = v->z.frames; v->cuts = smp_track_cuts(tr); return v->s16 != NULL; }
    if (!f || !f->data) return 0;
    v->z = (SmpZone){ 0, 127, 60, 1, 127, 0, 0, 0, (uint32_t)f->frames, 0, 0 }; v->f32 = f->data; v->ch = 2; v->n = (uint32_t)f->frames; v->cuts = smp_track_cuts(tr);
    return 1;
}
/* its highs and lows, worked out once: 2048 columns over the whole recording */
enum { WCOLS = 2048 };
static const int8_t *smp_columns(const SmpView *v) {
    static struct { const void *of; uint32_t at, n; int8_t c[2 * WCOLS]; } W[2]; static int turn;
    const void *of = v->s16 ? (const void *)v->s16 : (const void *)v->f32;
    for (int i = 0; i < 2; i++) if (W[i].of == of && W[i].at == v->at && W[i].n == v->n) return W[i].c;
    turn ^= 1; W[turn].of = of; W[turn].at = v->at; W[turn].n = v->n;
    float top = 1e-4f, lo[WCOLS], hi[WCOLS];
    for (int i = 0; i < WCOLS; i++) {
        const uint32_t a = (uint32_t)((uint64_t)i * v->n / WCOLS), b = (uint32_t)((uint64_t)(i + 1) * v->n / WCOLS), st = (b - a) / 48 + 1; lo[i] = hi[i] = 0;
        for (uint32_t k = a; k < b || k == a; k += st) { const size_t q = ((size_t)v->at + k) * (size_t)v->ch; const float x = v->s16 ? v->s16[q] / 32768.f : v->f32[q]; if (x < lo[i]) lo[i] = x; if (x > hi[i]) hi[i] = x; }
        if (hi[i] > top) top = hi[i]; if (-lo[i] > top) top = -lo[i];
    }
    for (int i = 0; i < WCOLS; i++) { W[turn].c[2 * i] = (int8_t)(lo[i] / top * 127); W[turn].c[2 * i + 1] = (int8_t)(hi[i] / top * 127); }
    return W[turn].c;
}
/* the part from..to (0..1 of the recording); what lies outside a0..a1 is gray */
static void smp_wave(int x, int y, int w, int h, const int8_t *c, float from, float to, int a0, int a1, Col on) {
    const int cy = y + h / 2; const float amp = h * .46f / 127;
    for (int i = 0; i < w; i++) {
        int a = (int)((from + (to - from) * i / w) * WCOLS), b = (int)((from + (to - from) * (i + 1) / w) * WCOLS), lo = 0, hi = 0; if (b <= a) b = a + 1;
        for (int k = a; k < b && k < WCOLS; k++) if (k >= 0) { if (c[2 * k] < lo) lo = c[2 * k]; if (c[2 * k + 1] > hi) hi = c[2 * k + 1]; }
        fill(x + i, cy - (int)(hi * amp), 1, (int)((hi - lo) * amp) + 1, i >= a0 && i < a1 ? on : alpha(DIM, 90));
    }
}
static const char *smp_note_name(int n, char *b) { static const char *N[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; sprintf(b, "%s%d", N[n % 12], n / 12 - 1); return b; }
static void smp_flag(int x, int y, int h, Col c, const char *t, int left) { const int th = text_h(S_SM), tw = (int)text_w(F_BOLD, S_SM, t) + 6; vline(x, y, h, c); rbox(left ? x - tw : x, y, tw, th, 2, c); text(F_BOLD, S_SM, (left ? x - tw : x) + 3, y, BG, t); }

static void smp_draw_sample(int x, int y, int w, int h, const Track *tr, const SmpView *v, int have, float pos, Col c) {
    const int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), hd = p + text_h(S_MD) + p, foot = th * 2 + u * 4 / 3 + 3 * p, gx = x + p, gy = y + hd, gw = w - 2 * p, gh = h - hd - foot, sl = smp_slices(tr), n = v->cuts ? v->cuts->n : 0, sel = n ? g_ui.sa_pad % n : 0;
    const double secs = v->n / (double)v->rate; char s[160], b[12]; const SmpInst *in = smp_track_inst(tr); const Sample *f = smp_track_file(tr);
    if (!have) snprintf(s, sizeof s, "%s", tr->wmiss[0] ? "missing" : in ? "loading" : "no file"); else if (sl) snprintf(s, sizeof s, "slice %d of %d  \xC2\xB7  %s", sel + 1, n, smp_note_name(SMP_ROOT_SLICE + sel, b));
    else if (in) snprintf(s, sizeof s, in->nz > 1 ? "recorded at %s  \xC2\xB7  velocity %d-%d  \xC2\xB7  %.2f s" : "%.0s%.0d%.0d%.2f s", smp_note_name(v->z.root, b), v->z.vlo, v->z.vhi, secs); else snprintf(s, sizeof s, "%s  \xC2\xB7  %.2f s", f ? f->name : "", secs);
    sa_panel(1, x, y, w, h, "SAMPLE", s, c); rbox(gx, gy, gw, gh, 3, BG); g_smp_geo.x = gx; g_smp_geo.w = gw; g_smp_geo.y = gy; g_smp_geo.h = gh; g_smp_geo.n = 0;
    if (!have) { text_c(F_SEMI, S_SM, gx + gw / 2.f, gy + gh / 2.f - th / 2.f, FAINT, tr->wmiss[0] ? "This instrument is not in the sounds folder" : in ? "Reading the instrument" : "X opens the file browser, PRESETS has the library"); sa_knobs(1, x, y, w, h, tr, c); return; }
    const int8_t *col = smp_columns(v); const int rev = sl ? smp_slice_get(tr, sel, SA_REVERSE) > 63 : tr->p[SMP_REVERSE] > 63;
    if (sl) {
        const double a = n ? v->cuts->at[sel] / (double)v->n : 0, e = n ? v->cuts->at[sel + 1] / (double)v->n : 1; const float st = smp_slice_get(tr, sel, SA_START) / 128.f, ln = smp_slice_get(tr, sel, SA_LENGTH) / 127.f; const int a0 = (int)(gw * st), a1 = a0 + (int)((gw - a0) * ln);
        for (int g = 1; g < 4; g++) vline(gx + gw * g / 4, gy, gh, alpha(LINE2, 80));
        smp_wave(gx, gy, gw, gh, col, (float)a, (float)e, a0, a1, c); smp_flag(gx + a0, gy, gh, ACCENT, "START", 0); smp_flag(gx + (a1 < gw ? a1 : gw - 1), gy, gh, TEXT, "END", 1);
        snprintf(s, sizeof s, "%.0f ms", secs * (e - a) * (a1 - a0) / gw * 1000); text_r(F_SEMI, S_SM, gx + gw - 4, gy + gh - th, DIM, s);
        if (pos >= a && pos < e) fill(gx + (int)(gw * (pos - a) / (e - a)), gy, 2, gh, TEXT);
        g_smp_geo.k[0] = SMP_PP + SA_START; g_smp_geo.k[1] = SMP_PP + SA_LENGTH; g_smp_geo.at[0] = gx + a0; g_smp_geo.at[1] = gx + a1; g_smp_geo.n = 2;
    } else {
        const int a0 = gw * tr->p[SMP_START] / 127, a1 = gw * tr->p[SMP_END] / 127 > a0 + 2 ? gw * tr->p[SMP_END] / 127 : a0 + 2, loop = smp_mode(tr) == SMP_KEYS ? smp_pick(tr->p[SMP_LOOP] / 127.f, SMP_LOOPS) : SMP_OFF;
        for (int g = 1; g < 8; g++) vline(gx + gw * g / 8, gy, gh, alpha(LINE2, 80));
        int la = 0, lb = 0, own = 0;
        if (loop) {
            own = v->z.loopb > v->z.loopa && !tr->p[SMP_LOOPA] && tr->p[SMP_LOOPB] == 127;           /* the loop the recording came with */
            if (own) { la = (int)((double)gw * v->z.loopa / v->n); lb = (int)((double)gw * v->z.loopb / v->n); } else { la = a0 + (a1 - a0) * tr->p[SMP_LOOPA] / 127; lb = a0 + (a1 - a0) * tr->p[SMP_LOOPB] / 127; }
            fill(gx + la, gy, lb - la > 1 ? lb - la : 1, gh, alpha(GREEN, 28));
            if (loop == SMP_FORWARD && !own) { const float q = tr->p[SMP_XFADE] / 127.f; int xf = (int)(gw * (q * q * .5 / secs)); if (xf > la - a0) xf = la - a0; if (xf > lb - la) xf = lb - la; for (int k = 0; k < xf; k++) { const int hh = k * (gh / 4) / xf; fill(gx + lb - xf + k, gy + gh - hh, 1, hh, alpha(GREEN, 130)); } }
        }
        smp_wave(gx, gy, gw, gh, col, 0, 1, a0, a1, c);
        if (loop) { vline(gx + la, gy, gh, GREEN); vline(gx + (lb < gw ? lb : gw - 1), gy, gh, GREEN); snprintf(s, sizeof s, loop == SMP_PINGPONG ? "PING-PONG" : own ? "LOOP, AS RECORDED" : "LOOP"); const int tw = (int)text_w(F_BOLD, S_SM, s); text(F_BOLD, S_SM, gx + (la + tw + 8 < gw ? la + 4 : gw - tw - 4), gy + gh - th - 1, GREEN, s); }
        smp_flag(gx + a0, gy, gh, ACCENT, "START", 0); smp_flag(gx + (a1 < gw ? a1 : gw - 1), gy, gh, TEXT, "END", 1);
        if (pos >= 0) fill(gx + (int)(gw * pos), gy, 2, gh, TEXT);
        g_smp_geo.k[0] = SMP_START; g_smp_geo.k[1] = SMP_END; g_smp_geo.at[0] = gx + a0; g_smp_geo.at[1] = gx + a1; g_smp_geo.n = 2;
        if (loop) { g_smp_geo.k[2] = SMP_LOOPA; g_smp_geo.k[3] = SMP_LOOPB; g_smp_geo.at[2] = gx + la; g_smp_geo.at[3] = gx + lb; g_smp_geo.n = 4; }
        g_smp_geo.a0 = gx + a0; g_smp_geo.a1 = gx + a1;
    }
    if (rev) text(F_BOLD, S_SM, gx + 4, gy + gh / 2, ACCENT, "REVERSED");
    ui_input_add(&g_ui_input, (UiControl){ .rect = { gx, gy, gw, gh }, .id = UI_CTL_SMP_WAVE });
    sa_knobs(1, x, y, w, h, tr, c);
}

/* settings in the title of a panel instead of knobs under it: the sticks turn them while the frame is there. Returns the free space's end */
static int smp_head(int x, int y, int w, int hd, int panel, const Track *tr) {
    const int p = g_lay.pad, th = text_h(S_SM), on = g_ui.syn_row >= 2 && g_ui.syn_panel == panel; int par[6], xx = x + w - p, n = 0; synth_panel(panel, 0, par, NULL); while (n < 4 && par[n] >= 0) n++;
    for (int k = n - 1; k >= 0; k--) {
        char vb[24], q[64]; snprintf(q, sizeof q, "%s %s", synth_param_label(par[k]), synth_param_text(tr, par[k], vb, sizeof vb)); const int tw = (int)text_w(F_BOLD, S_SM, q); xx -= tw;
        text(F_BOLD, S_SM, xx, y + p + 2, on ? TEXT : DIM, q); ui_input_add(&g_ui_input, (UiControl){ .rect = { xx - p, y, tw + 2 * p, hd }, .id = UI_CTL_SYNTH_KNOB_BASE + par[k] });
        if (on) { xx -= th * 2; axis_tag(xx + th / 2, y + p + 2, k, ACCENT); } xx -= p * 2;
    }
    return xx;
}
static int smp_white(int n) { return !((1 << (n % 12)) & 0x54A); }
static void smp_draw_keys(int x, int y, int w, int h, const Track *tr, int zone, int note, Col c) {
    const int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), hd = p + text_h(S_MD) + p, gx = x + p, gw = w - 2 * p, lo = 21, hi = 108; const SmpInst *in = smp_track_inst(tr); char s[96], b[12];
    snprintf(s, sizeof s, in && in->nz > 1 ? "%d recordings" : "one recording", in ? in->nz : 1); sa_panel(0, x, y, w, h, "KEYS", NULL, c);
    const int xx = smp_head(x, y, w, hd, 0, tr), tx = x + p + (int)text_w(F_BOLD, S_MD, "KEYS") + p * 2;
    const float nw = text(F_BOLD, S_SM, tx, y + p + 2, g_ui.syn_row >= 2 && g_ui.syn_panel == 0 ? ACCENT : TEXT, smp_note_name(note, b));
    if (xx - tx - nw - p * 2 > text_w(F_SEMI, S_SM, s)) text(F_SEMI, S_SM, tx + nw + p * 2, y + p + 2, FAINT, s);
    int kh = u * 5 / 4, gy = y + hd, zh = h - hd - kh - th - 2 * p; if (zh < 0) { zh = 0; kh = h - hd - th - 2 * p; }
    int whites = 0, at[129], k = 0; for (int n = lo; n <= hi; n++) whites += smp_white(n);
    const float kw = gw / (float)whites; for (int n = lo; n <= hi + 1; n++) { at[n] = gx + (int)(k * kw - (n <= hi && !smp_white(n) ? kw * .31f : 0)); if (n <= hi && smp_white(n)) k++; }
    if (zh > 4) {
        rbox(gx, gy, gw, zh, 3, BG);
        for (int i = 0; in && i < in->nz; i++) {
            const SmpZone *z = &in->z[i]; if (z->take) continue;
            const int l = z->lo < lo ? lo : z->lo, r = z->hi > hi ? hi : z->hi; if (l > r) continue;
            const int xa = at[l], xb = at[r + 1], ya = gy + zh - zh * z->vhi / 127, yb = gy + zh - zh * (z->vlo - 1) / 127;
            rbox(xa, ya, xb - xa > 2 ? xb - xa - 1 : 1, yb - ya > 2 ? yb - ya - 1 : 1, 2, i == zone ? c : mixc(c, BG, (z->root / 3 & 1) ? .62f : .74f));
        }
        if (!in && smp_track_file(tr)) rbox(gx, gy, gw, zh - 1, 2, mixc(c, BG, .5f));
    }
    const int ky = gy + zh + 2, lo_on = in && zone >= 0 && zone < in->nz ? in->z[zone].lo : 0, hi_on = in && zone >= 0 && zone < in->nz ? in->z[zone].hi : 127;
    for (int n = lo; n <= hi; n++) if (smp_white(n)) { rbox(at[n], ky, (int)kw - (kw > 5), kh, 1, n == note ? ACCENT : n >= lo_on && n <= hi_on ? mixc(c, TEXT, .35f) : mixc(TEXT, DIM, .35f)); if (n % 12 == 0 && kw * 7 > 22) text(F_BOLD, S_SM, at[n] + 1, ky + kh + 1, DIM, smp_note_name(n, b)); }
    for (int n = lo; n <= hi; n++) if (!smp_white(n)) rbox(at[n], ky, kw * .62f < 2 ? 2 : (int)(kw * .62f), kh * 3 / 5, 1, n == note ? ACCENT : BG);
    g_smp_geo.kx = gx; g_smp_geo.kw = gw; g_smp_geo.ky = ky; g_smp_geo.kh = kh; for (int n = lo; n <= hi + 1; n++) g_smp_geo.key[n] = (int16_t)at[n];
    ui_input_add(&g_ui_input, (UiControl){ .rect = { gx, gy, gw, ky + kh - gy }, .id = UI_CTL_SMP_KEYS });
}
static void smp_draw_pads(int x, int y, int w, int h, const Track *tr, const SmpView *v, int have, int playing, Col c) {
    const int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), hd = p + text_h(S_MD) + p, n = v->cuts ? v->cuts->n : 0; char s[96], b[12];
    if (n > SMP_NSLICE) snprintf(s, sizeof s, "%d-%d", g_ui.sa_pad / 16 * 16 + 1, g_ui.sa_pad / 16 * 16 + 16 < n ? g_ui.sa_pad / 16 * 16 + 16 : n); sa_panel(0, x, y, w, h, n > SMP_NSLICE ? s : "SLICES", NULL, c); smp_head(x, y, w, hd, 0, tr);
    const int gx = x + p, gy = y + hd, cw = (w - p) / 4, rh = (h - hd) / 4; const int8_t *col = have ? smp_columns(v) : NULL;
    const int from = g_ui.sa_pad / SMP_NSLICE * SMP_NSLICE;                       /* sixteen at a time; L2 / R2 and the d-pad go on into the next ones */
    for (int q = 0; q < SMP_NSLICE; q++) {
        const int i = from + q;
        const int xx = gx + q % 4 * cw, yy = gy + q / 4 * rh, bw = cw - p, bh = rh - p, on = i == g_ui.sa_pad, there = i < n, lit = playing == i; int own = 0;
        for (int z = 0; z < SA_PP; z++) own |= tr->sa_pp[i][z];
        rbox(xx, yy, bw, bh, u / 5, !there ? alpha(PANEL2, 90) : on ? c : lit ? mixc(c, PANEL2, .5f) : PANEL2); if (!there) continue;
        if (col) smp_wave(xx + 3, yy + th, bw - 6, bh - th - 2, col, v->cuts->at[i] / (float)v->n, v->cuts->at[i + 1] / (float)v->n, 0, bw, on ? alpha(BG, 190) : alpha(c, 170));
        snprintf(s, sizeof s, "%d", i + 1); text(F_BOLD, S_SM, xx + 4, yy + 2, on ? BG : TEXT, s); text_r(F_SEMI, S_SM, xx + bw - 4, yy + 2, on ? BG : FAINT, smp_note_name(SMP_ROOT_SLICE + i, b));
        if (own) disc(xx + bw - u / 4 - 1, yy + bh - u / 4 - 1, u / 6 + 1, on ? BG : ACCENT);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { xx, yy, bw, bh }, .id = UI_CTL_SA_PAD_BASE + q });
    }
}
static void smp_draw_env(int x, int y, int w, int h, const Track *tr, Col c) {
    const int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), hd = p + text_h(S_MD) + p, foot = th * 2 + u * 4 / 3 + 3 * p, gx = x + p, gy = y + hd, gw = w - 2 * p, gh = h - hd - foot, on = g_ui.syn_row >= 2 && g_ui.syn_panel == 2, two = on && g_ui.syn_knob_bank % 2;
    const uint8_t *q = tr->p; const Col g = two ? GREEN : c; const float a = q[two ? P_FATK : P_ATK] ? smp_time(q[two ? P_FATK : P_ATK] / 127.f) : 0, d = smp_time(q[two ? P_FDCY : P_DEC] / 127.f), sus = q[two ? P_FSUS : P_SUS] / 127.f, r = smp_time(q[two ? P_FREL : P_REL] / 127.f);
    sa_panel(2, x, y, w, h, two ? "FILTER ENVELOPE" : "ENVELOPE", on ? two ? "A: loudness" : "A: filter" : "", g);
    if (gh > 8) {
        const float span = a + d * 1.2f + r * 1.2f + .05f, hold = span * .25f, tot = span + hold; float was = 0; int py = gy + gh;
        for (int k = 1; k < 4; k++) hline(gx, gy + gh * k / 4, gw, alpha(LINE2, 120));
        for (int i = 0; i < gw; i++) {
            const float t = tot * i / gw, off = a + d * 1.2f + hold; float v = t < a ? t / a : t < off ? sus + (1 - sus) * expf(-3 * (t - a) / d) : was * expf(-5 * (t - off) / r); if (t < off) was = v; if (!two) v *= v;            /* loudness is the envelope squared */
            const int yy = gy + gh - (int)(v * (gh - 2)); fill(gx + i, yy < py ? yy : py, 1, 2 + abs(yy - py), g); py = yy; if (gy + gh - yy - 2 > 0) fill(gx + i, yy + 2, 1, gy + gh - yy - 2, alpha(g, 36));
        }
        hline(gx, gy + gh, gw, LINE2);
    }
    sa_knobs(2, x, y, w, h, tr, g);
}
static void smp_draw_filter(int x, int y, int w, int h, const Track *tr) {
    const int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), hd = p + text_h(S_MD) + p, foot = th * 2 + u * 4 / 3 + 3 * p, gx = x + p, gy = y + hd, gw = w - 2 * p, gh = h - hd - foot, type = smp_pick(tr->p[P_FTYPE] / 127.f, SMP_FILTERS);
    const float hz = smp_hz(tr->p[SMP_CUTOFF] / 127.f), res = tr->p[SMP_RES] / 127.f, oct = (tr->p[SMP_FENV] - 64) / 64.f * 8;
    sa_panel(3, x, y, w, h, "FILTER", smp_filter_name[type], GREEN);
    if (gh > 8) {
        for (int g = 1; g < 4; g++) { hline(gx, gy + gh * g / 4, gw, alpha(LINE2, 120)); vline(gx + gw * g / 4, gy, gh, alpha(LINE2, 90)); }
        for (int e = fabsf(oct) > .1f; e >= 0; e--) {               /* pale: where the envelope takes it at its peak */
            float f = hz * exp2f(e ? oct : 0); f = f < 20 ? 20 : f > 20000 ? 20000 : f; int py = -1;
            for (int i = 0; i < gw; i++) { float v = (20 * log10f(smp_filter_gain(type, f, res, 20 * powf(1000, (float)i / gw)) + 1e-5f) + 36) / 54; v = v < 0 ? 0 : v > 1 ? 1 : v; const int yy = gy + gh - (int)(v * (gh - 2)); if (py < 0) py = yy; fill(gx + i, yy < py ? yy : py, 1, 2 + abs(yy - py), e ? alpha(GREEN, 90) : GREEN); py = yy; if (!e && gy + gh - yy - 2 > 0) fill(gx + i, yy + 2, 1, gy + gh - yy - 2, alpha(GREEN, 30)); }
        }
        hline(gx, gy + gh, gw, LINE2);
    }
    sa_knobs(3, x, y, w, h, tr, GREEN);
}
static void smp_draw_lfo(int x, int y, int w, int h, const Track *tr) {
    const int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), hd = p + text_h(S_MD) + p, foot = th * 2 + u * 4 / 3 + 3 * p, gx = x + p, gy = y + hd, gw = w - 2 * p, gh = h - hd - foot; char s[32];
    snprintf(s, sizeof s, tr->p[P_LFO_AMT] ? "to %s" : "off", smp_dest_name[smp_pick(tr->p[P_LFO_DEST] / 127.f, SMP_DESTS)]); sa_panel(4, x, y, w, h, "LFO", s, INFO);
    if (gh > 8) {                                                    /* the first second */
        const float hz = smp_lfo_hz(tr->p[P_LFO_RATE] / 127.f), amt = tr->p[P_LFO_AMT] / 127.f, in = tr->p[SMP_FADE] ? smp_time(tr->p[SMP_FADE] / 127.f) : 0; int py = gy + gh / 2; hline(gx, py, gw, alpha(LINE2, 160));
        for (int i = 0; i < gw; i++) { const float t = (float)i / gw; const int yy = gy + gh / 2 - (int)(sinf(6.2832f * hz * t) * gh * .45f * amt * (in > 0 && t < in ? t / in : 1)); fill(gx + i, yy < py ? yy : py, 1, 2 + abs(yy - py), INFO); py = yy; }
    }
    sa_knobs(4, x, y, w, h, tr, INFO);
}
static void draw_sampler_surface(int x, int y, int w, int h, const Track *tr, Col c) {
    const int p = g_lay.pad, th = text_h(S_SM), u = g_lay.u, hd = p + text_h(S_MD) + p, h3 = th * 3 + 3 * p, sl = smp_slices(tr), foot = th * 2 + u * 4 / 3 + 3 * p;
    const SmpInst *in = smp_track_inst(tr); int note = track_pad_note(tr), zone = in ? smp_zone(in, note, 100, 0) : 0; float pos = -1; int pn, pz; float pp;
    if (smp_playing(g_ui.track, &pn, &pz, &pp)) { note = pn; if (in && pz < in->nz) zone = pz; pos = pp; }
    SmpView v; const int have = smp_view(tr, sl ? 0 : zone, &v);
    if (!sl) {
        int hk = hd + th + u * 3, least = hd + foot + u * 2, room = h - h3 - hk - 3 * p, hw = room * 54 / 100, hb; if (room < 2 * least) { hk = hd + th + u * 5 / 4 + 2 * p; room = h - h3 - hk - 3 * p; hw = room / 2; } hb = room - hw;
        const int wc = (w - 2 * p) / 3, y2 = y + hw + p, y3 = y2 + hk + p;
        smp_draw_sample(x, y, w, hw, tr, &v, have, pos, c); smp_draw_keys(x, y2, w, hk, tr, zone, note, c);
        smp_draw_env(x, y3, wc, hb, tr, c); smp_draw_filter(x + wc + p, y3, wc, hb, tr); smp_draw_lfo(x + 2 * (wc + p), y3, w - 2 * (wc + p), hb, tr);
    } else {
        const int h1 = (h - h3 - 2 * p) * 53 / 100, h2 = h - h3 - 2 * p - h1, w0 = w * 46 / 100, wl = (w - 2 * p) / 3, n = v.cuts ? v.cuts->n : 0;
        smp_draw_pads(x, y, w0, h1, tr, &v, have, pos >= 0 && n ? ((note - SMP_ROOT_SLICE) % n + n) % n : -1, c); smp_draw_sample(x + w0 + p, y, w - w0 - p, h1, tr, &v, have, pos, c);
        smp_draw_env(x, y + h1 + p, wl, h2, tr, c); smp_draw_filter(x + wl + p, y + h1 + p, wl, h2, tr); smp_draw_lfo(x + 2 * (wl + p), y + h1 + p, w - 2 * (wl + p), h2, tr);
    }
    const int by = y + h - h3, bw = (w - 2 * p) / 3; const Sample *f = smp_track_file(tr);
    for (int i = 0; i < 3; i++) {
        const int bx = x + i * (bw + p), on = g_ui.syn_row >= 2 && g_ui.syn_panel == 5 + i; const char *head = i == 0 ? "PLAY AS" : i == 1 ? "VOICES" : "SAMPLE FILE", *big = i == 0 ? smp_mode_name[smp_mode(tr)] : i == 1 ? smp_poly_name[smp_pick(tr->p[SMP_VOICES] / 127.f, SMP_POLYS)] : f && f->path[0] ? f->name : "LOAD YOUR OWN", *tip = i < 2 ? "A switches" : "A opens the browser";
        rbox(bx, by, bw, h3, u / 5, PANEL); if (on) frame(bx - 1, by - 1, bw + 2, h3 + 2, 2, ACCENT);
        text(F_SEMI, S_SM, bx + p, by + p, DIM, head); text_fit(F_BOLD, S_MD, bx + p, by + p + th, bw - 2 * p, on ? ACCENT : TEXT, big);
        if (text_w(F_SEMI, S_SM, head) + text_w(F_SEMI, S_SM, tip) + 4 * p < bw) text_r(F_SEMI, S_SM, bx + bw - p, by + p, on ? TEXT : FAINT, tip);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { bx, by, bw, h3 }, .id = UI_CTL_SYNTH_PANEL_BASE + 5 + i });
    }
}
