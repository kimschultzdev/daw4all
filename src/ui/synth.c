/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- SYNTH ---------------------------------------------------------------------------- */
static void knob(int cx, int cy, int r, float v, Col c, const char *name, const char *val, int sel) {
    float a0 = -2.35f, a1 = 2.35f, av = a0 + (a1 - a0) * v;
    arc(cx, cy, r, r * 0.22f, a0, a1, LINE2);
    arc(cx, cy, r, r * 0.22f, a0, av, c);
    disc(cx, cy, r * 0.62f, sel ? PANEL2 : PANEL2);
    float s = sinf(av), k = -cosf(av), w = r * 0.07f + 0.6f;
    float ax = cx + s * r * 0.18f, ay = cy + k * r * 0.18f, bx = cx + s * r * 0.6f, by = cy + k * r * 0.6f;
    tri(ax - k * w, ay + s * w, bx - k * w, by + s * w, ax + k * w, ay - s * w, TEXT);
    tri(bx - k * w, by + s * w, bx + k * w, by - s * w, ax + k * w, ay - s * w, TEXT);
    if (sel) frame(cx - r - 4, cy - r - 4, 2 * r + 8, 2 * r + 8 + g_lay.u + text_h(S_SM), 2, ACCENT);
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
static void draw_sample4all(int x, int y, int w, int h, const Track *tr, Col c) {
    int p = g_lay.pad, u = g_lay.u, th = text_h(S_SM);
    int kit = track_kit(tr), k = kit ? g_ui.sa_pad : 0, slot = tr->sa_slot[tr->preset][k]-1;
    const Sample *sm = slot >= 0 ? &g_samples[slot] : NULL;
    SaSource src = sa_factory(tr->preset, k);
    int left = w * 53 / 100, rw = w-left-p, rx = x+left+p;
    rbox(x,y,left,h,u/4,PANEL);
    rbox(rx,y,rw,h,u/4,PANEL);
    char label[128];
    snprintf(label,sizeof label,"%s   /   %s", kit ? sa_pad_names[k] : "C4",
             sm ? sm->name : sa_presets[tr->preset].name);
    text_fit(F_BOLD,S_SM,x+p,y+p,left-2*p,c,label);
    int pw = left-2*p, ph = h-th-3*p, cy = y+th+2*p+ph/2;
    /* Factory PCM is immutable. Rebuild this overview only on a pad
     * change or resize. Imported files already have peaks in the pool. */
    static const float *cached;
    static int cached_w;
    static float overview[1024];
    int bins = pw < 1024 ? pw : 1024;
    if (!sm && src.pcm && (cached != src.pcm || cached_w != bins)) {
        for (int i = 0; i < bins; i++) {
            float peak = 0;
            int last = (i+1)*src.frames/bins;
            for (int j = i*src.frames/bins; j < last; j++) if (fabsf(src.pcm[j]) > peak) peak = fabsf(src.pcm[j]);
            overview[i] = peak;
        }
        cached = src.pcm; cached_w = bins;
    }
    int first = tr->p[SA_START] * (pw-1)/127, end = first + (pw-first)*tr->p[SA_LENGTH]/127;
    hline(x+p,cy,pw,LINE2);
    for (int i = 0; i < pw; i++) {
        float peak = 0;
        if (sm && sm->peaks && sm->npeaks) peak = sm->peaks[i*sm->npeaks/pw]/255.f;
        else if (!sm && src.pcm) peak = overview[i*bins/pw];
        int hh = (int)(peak * ph/2);
        if (hh > ph/2) hh = ph/2;
        if (hh) vline(x+p+i,cy-hh,2*hh,i >= first && i < end ? c : LINE2);
    }
    vline(x+p+first,cy-ph/2,ph,ACCENT);
    vline(x+p+(end < pw ? end : pw-1),cy-ph/2,ph,TEXT);
    if (!kit) {
        text(F_BOLD,S_SM,rx+2*p,y+p,c,"PITCHED   /   ROOT C4");
        text(F_SEMI,S_SM,rx+2*p,y+2*p+th,TEXT,"L2 / R2   Change preset");
        text(F_SEMI,S_SM,rx+2*p,y+3*p+2*th,DIM,"PERFORM   Play in key");
        return;
    }
    snprintf(label,sizeof label,"L2 / R2   DRUM %02d / 16", k+1);
    text(F_BOLD,S_SM,rx+p,y+p,c,label);
    snprintf(label,sizeof label,"GM %d",sa_notes[k]);
    text_r(F_SEMI,S_SM,rx+rw-p,y+p,DIM,label);
    int cw = (rw-p)/4, rh = (h-th-2*p)/2;
    for (int i = 0; i < 8; i++) {
        int pad = k/8*8+i, xx = rx+p+i%4*cw, yy = y+th+2*p+i/4*rh;
        rbox(xx,yy,cw-p,rh-p,u/6,pad == k ? c : PANEL2);
        text_c(F_BOLD,S_SM,xx+(cw-p)/2.f,vcen(S_SM,yy,rh-p),pad == k ? BG : TEXT,sa_pad_names[pad]);
        if (tr->sa_slot[tr->preset][pad]) hline(xx+p,yy+rh-p-2,cw-3*p,ACCENT);
        int own = 0; for (int q = 0; q < SA_PP; q++) own |= g_song.tr[g_ui.track].sa_pp[pad][q];
        if (own) disc(xx+cw-p-u/3, yy+u/3, u/6+1, pad == k ? BG : ACCENT);   /* the pad has its own settings */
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
        int want = (int)(tr->p[P_M1] / 127.f * (MAX_SAMPLES - 1)), at = -1, seen = 0;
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
static void draw_choppah_interface(int x, int y, int w, int h, const Track *tr, Col cc) {
    int u = g_lay.u, p = g_lay.pad, th = text_h(S_SM), page = g_ui.choppah_page;
    static const char *pages[] = { "HOME", "FX", "ARP", "SEQ", "EDIT", "MIXER", "GLOBAL" };
    rbox(x, y, w, h, u / 4, PANEL);
    text(F_BOLD, S_SM, x + p, y + p / 2, cc, "CHOPPAH");
    text_r(F_SEMI, S_SM, x + w - p, y + p / 2, FAINT, "CLEAN-ROOM DEVICE  ·  GENERATED DEMO BREAK");
    int tabw = w / 7, ty = y + th + p;
    for (int i = 0; i < 7; i++) {
        int tx = x + i * tabw, on = i == page;
        rbox(tx + 2, ty, tabw - 4, th + p, u / 8, on ? cc : PANEL2);
        text_c(F_BOLD, S_SM, tx + tabw / 2, vcen(S_SM, ty, th + p), on ? BG : DIM, pages[i]);
    }
    int py = ty + th + p * 2, ph = h - (py - y) - p;
    if (ph < u * 2) return;
    if (page == 0 || page == 3) {
        int cols = page == 0 ? 4 : 8, rows = page == 0 ? 4 : 2, gap = p / 2;
        int bw = (w - 2 * p - (cols - 1) * gap) / cols, bh = (ph - p - (rows - 1) * gap) / rows;
        for (int i = 0; i < cols * rows; i++) {
            int bx = x + p + (i % cols) * (bw + gap), by = py + (i / cols) * (bh + gap), on = i == tr->p[P_M1] % (cols * rows);
            rbox(bx, by, bw, bh, u / 8, on ? ACCENT : PANEL2);
            char lab[24]; snprintf(lab, sizeof lab, page == 0 ? "SLICE %02d" : "PATTERN %02d", i + 1);
            text_c(F_BOLD, S_SM, bx + bw / 2.f, vcen(S_SM, by, bh), on ? BG : TEXT, lab);
            if (bh > text_h(S_SM) * 2 + p) text_c(F_SEMI, S_SM, bx + bw / 2.f, by + bh - th - 2, on ? BG : FAINT, page == 0 ? "PLAY" : "LOAD");
        }
    } else if (page == 1) {
        static const char *fx[] = { "ROLL", "REVERSE", "HALF", "TAPE STOP", "GATE", "RANDOM", "FILTER", "DUB", "PUNCH", "CHOKE" };
        int cols = 5, gap = p / 2, bw = (w - 2*p - 4*gap)/5, bh = (ph - p - gap)/2;
        for (int i = 0; i < 10; i++) { int bx=x+p+(i%cols)*(bw+gap), by=py+(i/cols)*(bh+gap), on=(tr->p[P_M7]/13)%10==i;
            rbox(bx,by,bw,bh,u/8,on?cc:PANEL2); text_c(F_BOLD,S_SM,bx+bw/2.f,vcen(S_SM,by,bh),on?BG:TEXT,fx[i]); }
    } else {
        const char *title = pages[page];
        text(F_BOLD, S_LG, x + p, py + p, TEXT, title);
        text_wrap2(F_SEMI, S_MD, x + p, py + p + text_h(S_LG) + p, w - 2*p, DIM,
                   page == 2 ? "ARP: the slice grid follows the current note. Hold a pad and move the d-pad to change the repeat." :
                   page == 4 ? "EDIT: slice, start, length and pitch are the eight performance macros below." :
                   page == 5 ? "MIXER: CHOPPAH returns one instrument bus; use the main MIX tab for sends and master gain." :
                               "GLOBAL: the bundled demo is redistribution-safe. Load your own break through the sample browser when supported.");
        rbox(x + p, py + ph - u * 2, w - 2*p, u, u/8, PANEL2);
        text(F_SEMI,S_SM,x+2*p,py+ph-u*2+u/3,DIM,"A / B: audition   ·   L2/R2: page   ·   all controls share gamepad, pointer and touch");
    }
}

static int th(int size) { return text_h(size); }

static void draw_adaptive_rack(int x, int y, int w, int h, const Track *tr, Col cc) {
    int u = g_lay.u, p = g_lay.pad, gap = p / 2, left = w * 24 / 100;
    rbox(x, y, w, h, u / 4, PANEL);
    rbox(x + p, y + p, left - p, h - 2*p, u/8, PANEL2);
    text(F_BOLD, S_SM, x + 2*p, y + p*2, cc, "DEVICE CHAIN");
    const char *items[] = { synth_plugin_name(synth_plugin_for_engine(tr->engine)), "MACROS", "MIX BUS" };
    for (int i=0; i<3; i++) { int yy=y+p*3+th(S_SM)+i*(text_h(S_MD)+p); if (i==0) rbox(x+p+4,yy,left-2*p-8,text_h(S_MD)+p,u/8,cc); text(F_SEMI,S_MD,x+2*p,vcen(S_MD,yy,text_h(S_MD)+p),i==0?BG:TEXT,items[i]); }
    int dx=x+left+gap, dw=w-left-gap-p;
    rbox(dx, y+p, dw, h-2*p, u/8, PANEL2);
    text(F_BOLD,S_SM,dx+p,y+p*2,cc,"SELECTED DEVICE");
    text(F_BOLD,S_LG,dx+p,y+p*2+text_h(S_SM)+p, TEXT, ENGINE_NAME[tr->engine]);
    text(F_SEMI,S_SM,dx+p,y+p*2+text_h(S_SM)+text_h(S_LG)+p*2,DIM,"The rack is context. MACRO view remains the fast control surface.");
    int cols=4, bw=(dw-2*p-(cols-1)*gap)/cols, bh=u*2, by=y+h-p-(2*bh+gap);
    for(int i=0;i<8;i++){int bx=dx+p+(i%cols)*(bw+gap), yy=by+(i/cols)*(bh+gap); rbox(bx,yy,bw,bh,u/8,PANEL); text_c(F_SEMI,S_SM,bx+bw/2.f,yy+p,FAINT,macro_name(tr->engine,i)); knob(bx+bw/2,yy+bh/2+p,bh/3,tr->p[P_M1+i]/127.f,cc, "", "", 0);}
}
static void draw_adaptive_performance(int x, int y, int w, int h, const Track *tr, Col cc) {
    int u=g_lay.u,p=g_lay.pad,gap=p/2, cols=4, rows=4, bw=(w-2*p-(cols-1)*gap)/cols, bh=(h-2*p-(rows-1)*gap)/rows;
    rbox(x,y,w,h,u/4,PANEL); text(F_BOLD,S_SM,x+p,y+p,cc,"PERFORMANCE");
    for(int i=0;i<16;i++){int bx=x+p+(i%cols)*(bw+gap),by=y+p+(i/cols)*(bh+gap),on=i==tr->p[P_M1]%16; rbox(bx,by,bw,bh,u/8,on?cc:PANEL2); char lab[20]; snprintf(lab,sizeof lab,"%02d",i+1); text_c(F_BOLD,S_LG,bx+bw/2.f,vcen(S_LG,by,bh),on?BG:TEXT,lab); text_c(F_SEMI,S_SM,bx+bw/2.f,by+bh-text_h(S_SM)-p/2,on?BG:FAINT,i<8?"SLICE":"SCENE");}
}

static void draw_synth(void) {
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, t = g_ui.track;
    const Track *tr = &g_song.tr[t];
    /* 1.25: THIS PAD mode on a kit: draw the pad's values (its own, else the channel's) */
    static Track pad_view;
    int padm = track_kit(tr) && g_ui.sa_scope, pd = g_ui.sa_pad;
    if (padm) {
        pad_view = *tr;
        for (int k = 0; k < NPARAMS; k++) { int q = sa_pp_index(k); if (q >= 0 && tr->sa_pp[pd][q]) pad_view.p[k] = (uint8_t)(tr->sa_pp[pd][q] - 1); }
        tr = &pad_view;
    }
    int e = tr->engine, cat = plugin_cat(e);
    Col cc = CATC[cat], tc = TRACKC[t];
    char s[200];
    /* faceplate */
    int fx = b.x + p, fy = b.y + p, fw = b.w - 2 * p;
    int fh = text_h(S_LG) + text_h(S_SM) * 2 + p * 4;
    rbox(fx, fy, fw, fh, u / 3, PANEL);
    fill(fx, fy, u / 4, fh, cc);
    for (int i = 0; i < 8; i++) fill(fx + fw * (60 + i * 5) / 100, fy, fw * 5 / 100, fh, alpha(cc, 6 + i * 3));
    snprintf(s, sizeof s, "%s", e == ENG_SA ? (track_kit(tr) ? "DRUMS" : "KEYS") : CAT_NAME[cat]);
    int cw = (int)text_w(F_BOLD, S_SM, s) + u / 2;
    rbox(fx + u / 2, fy + p + 2, cw, text_h(S_SM) + 2, 3, cc);
    text(F_BOLD, S_SM, fx + u / 2 + u / 4, fy + p + 2, BG, s);
    float nx = fx + u / 2 + cw + u / 2;
    int wv = is_wave_track(t);
    float nw = text(F_BOLD, S_LG, nx, fy + p - 2, g_ui.syn_row == 0 ? ACCENT : TEXT, wv ? "WAVE" : ENGINE_NAME[e]);
    snprintf(s, sizeof s, "%s", tr->name);
    float tw = text(F_SEMI, S_SM, nx + nw + u / 2, fy + p + 3, tc, s);
    if (track_kit(tr)) {                                    /* what the knobs edit: the channel or one pad */
        snprintf(s, sizeof s, padm ? "EDITING  %s  ONLY" : "EDITING ALL PADS", sa_pad_names[pd]);
        int bw2 = (int)text_w(F_BOLD, S_SM, s) + u / 2, bx2 = (int)(nx + nw + u + tw);
        rbox(bx2, fy + p + 2, bw2, text_h(S_SM) + 2, 3, padm ? ACCENT : PANEL2);
        text(F_BOLD, S_SM, bx2 + u / 4, fy + p + 2, padm ? BG : DIM, s);
    }
    { int pi = wv ? tr->wpre : tr->preset; if (!wv && g_wave_mode && e <= ENG_PLUCK) pi = tr->preset; snprintf(s, sizeof s, "<  %s  %d/%d  >", preset_name(e, pi), pi + 1, preset_count(e)); }
    text_r(F_BOLD, S_MD, fx + fw - u / 2, fy + p, g_ui.syn_row == 1 ? ACCENT : DIM, s);
    text_wrap2(F_SEMI, S_SM, fx + u / 2, fy + p * 2 + text_h(S_LG), fw - u, mixc(TEXT, DIM, 0.4f),
               wv ? "wave4all's engine (Vital's synthesis): the full sound, heavier on the CPU. The 8 knobs are the preset's PLAY knobs."
                  : (g_wave_mode && e <= ENG_PLUCK) ? "LITE on this channel: every WAVE CHANNEL is in use (SETTINGS > SONG)." : plugin_blurb(e));
    if (g_ui.syn_row == 0) frame(fx, fy, fw, fh, 2, ACCENT);
    if (g_ui.syn_row == 1) hline(fx + fw - u / 2 - (int)text_w(F_BOLD, S_MD, s), fy + p + text_h(S_MD) + 1, (int)text_w(F_BOLD, S_MD, s), ACCENT);
    int sview = g_ui.synth_view % 3;
    int view_x = fx + fw - u * 6, view_y = fy + fh - p - text_h(S_SM) - 2;
    for (int vi = 0; vi < 3; vi++) {
        int vx = view_x + vi * u * 2, on = vi == sview;
        rbox(vx, view_y, u * 2 - 2, text_h(S_SM) + 2, 3, on ? cc : PANEL2);
        text_c(F_BOLD, S_SM, vx + u, view_y + 1, on ? BG : FAINT, vi == 0 ? "MACRO" : vi == 1 ? "PLAY" : "RACK");
        ui_input_add(&g_ui_input, (UiControl){ .rect = { vx, view_y, u * 2 - 2, text_h(S_SM) + 2 }, .id = UI_CTL_SYNTH_VIEW_BASE + vi });
    }
    /* wavetable + filter display */
    int vis_h = sview == 1 ? (e == ENG_CHOPPAH ? b.h * 40 / 100 : b.h * 24 / 100) : sview == 2 ? b.h * 58 / 100 : b.h * 18 / 100;
    if (vis_h < u * 3) vis_h = u * 3;
    if (sview != 2 && vis_h > u * 5) vis_h = u * 5;
    int vy = fy + fh + p;
    if (sview == 1 && e == ENG_CHOPPAH) draw_choppah_interface(b.x + p, vy, b.w - 2 * p, vis_h, tr, cc);
    else if (sview == 1) draw_adaptive_performance(b.x + p, vy, b.w - 2 * p, vis_h, tr, cc);
    else if (sview == 2) draw_adaptive_rack(b.x + p, vy, b.w - 2 * p, vis_h, tr, cc);
    else if (e == ENG_SA) draw_sample4all(b.x+p, vy, b.w-2*p, vis_h, tr, cc);
    else if (!wv) draw_synth_panels(b.x + p, vy, b.w - 2 * p, vis_h, tr, e, cc);
    else {
        rbox(b.x + p, vy, b.w - 2 * p, vis_h, u / 4, PANEL);
        text_c(F_BOLD, S_MD, b.x + b.w / 2.f, vy + vis_h / 2.f - text_h(S_MD), cc, "WAVE  ·  wave4all");
        snprintf(s, sizeof s, "%d of %d WAVE channels in use  ·  CPU %.1f %%", wave_count(), wave_max(), atomic_load(&g_play.cpu_x10) / 10.0);
        text_c(F_SEMI, S_SM, b.x + b.w / 2.f, vy + vis_h / 2.f + 2, DIM, s);
    }
    if (sview == 2) return;
    /* eight macro knobs, two rows of four, then the envelope picture */
    int ky = vy + vis_h + p, th = text_h(S_SM);
    int stick_h = u * 3 / 2 + p;
    int hint_h = th + p;
    int env_h = u * 5; if (env_h < u * 3) env_h = u * 3; if (env_h > u * 5) env_h = u * 5;
    int avail = b.y + b.h - ky - env_h - stick_h - hint_h;
    int kr = (int)((avail - 2 * (u + th * 2)) / 4.6f);
    if (kr > u * 2 + u / 2) kr = u * 2 + u / 2;
    if (kr < u * 3 / 4) kr = u * 3 / 4;
    int cell = kr * 2 + u + th * 2;
    for (int k = 0; k < 8; k++) {
        int row = k / 4, col = k % 4;
        int cx = b.x + b.w * (2 * col + 1) / 8, cy = ky + kr + row * cell;
        char vb[24]; const char *v = plugin_knob_text(e, k, tr->p[P_M1 + k], vb, sizeof vb);
        char nm[32]; snprintf(nm, sizeof nm, padm && g_song.tr[t].sa_pp[pd][k] ? "%s *" : "%s", macro_name(e, k));
        knob(cx, cy, kr, tr->p[P_M1 + k] / 127.f, padm && g_song.tr[t].sa_pp[pd][k] ? ACCENT : cc, nm, v, g_ui.syn_row == 2 + row && g_ui.syn_col == col);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { cx - kr, cy - kr, kr * 2, kr * 2 },
                                               .id = UI_CTL_SYNTH_KNOB_BASE + k });
        if (g_ui.syn_row == 2 + row) axis_tag(cx + kr + text_h(S_SM) / 2, cy - kr - text_h(S_SM) / 2, col, g_ui.syn_col == col ? ACCENT : DIM);
    }
    int ey = ky + 2 * cell;
    if (!wv) draw_adsr(b.x + p, ey, b.w - 2 * p, env_h, tr, g_ui.syn_col, g_ui.syn_row == 4, cc);
    else {
        rbox(b.x + p, ey, b.w - 2 * p, env_h, u / 4, PANEL);
        text_c(F_SEMI, S_SM, b.x + b.w / 2.f, ey + env_h / 2.f - text_h(S_SM) / 2.f, FAINT, "The envelopes live inside the WAVE preset: pick another preset to change them");
    }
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

/* Browser order is deliberately PLUGIN -> PRESET -> CATEGORY. The top
 * faceplate remains stable while the selected device owns the rest of SYNTH. */
static void draw_plugins(void) {
    int u = g_lay.u, W = g_lay.W, p = g_lay.pad;
    SDL_Rect b = g_lay.body;
    int x = u / 2, y = b.y + u / 3, w = W - u, h = b.h - u * 2 / 3;
    fill(0, b.y, W, b.h, alpha(BG, 215));
    rbox(x, y, w, h, u / 3, PANEL); frame(x, y, w, h, 1, LINE2);
    text(F_BOLD, S_MD, x + u / 2, y + p, ACCENT, "PLUGIN BROWSER");
    char s[128]; snprintf(s, sizeof s, "track %s  ·  %s", g_song.tr[g_ui.track].name, ENGINE_NAME[g_song.tr[g_ui.track].engine]);
    text_r(F_SEMI, S_SM, x + w - u / 2, y + p + 2, TRACKC[g_ui.track], s);
    int e = synth_plugin_engine(g_ui.pb_plug, g_ui.pb_cat);
    int blurb_h = text_h(S_SM) * 2 + p * 3;
    int cy = y + text_h(S_MD) + p * 3, ch = y + h - cy - blurb_h - p;
    int cw0 = w * 28 / 100, cw1 = w * 34 / 100, cw2 = w - cw0 - cw1 - u * 2;
    int cx[3] = { x + u / 4, x + u / 4 + cw0 + u / 4, x + u / 4 + cw0 + cw1 + u / 2 };
    int cw[3] = { cw0, cw1, cw2 }, rh = text_h(S_MD) + p * 2, rows = ch / rh;
    const char *head[3] = { "PLUGIN", "PRESET", "CATEGORY" };
    int cnt[3] = { synth_plugin_count(), preset_count(e), synth_plugin_category_count(g_ui.pb_plug) };
    int sel[3] = { g_ui.pb_plug, g_ui.pb_pre, g_ui.pb_cat };
    for (int c = 0; c < 3; c++) {
        int foc = g_ui.pb_col == c;
        rbox(cx[c], cy, cw[c], ch, u / 5, foc ? PANEL2 : alpha(PANEL2, 120));
        text(F_BOLD, S_SM, cx[c] + u / 3, cy + p, foc ? ACCENT : FAINT, head[c]);
        int top = sel[c] - (rows - 2) + 1; if (top < 0) top = 0;
        for (int i = top; i < cnt[c] && i - top < rows - 1; i++) {
            int yy = cy + text_h(S_SM) + p * 2 + (i - top) * rh, on = i == sel[c];
            const char *nm = c == 0 ? synth_plugin_name(i) : c == 1 ? preset_name(e, i) : synth_plugin_category_name(g_ui.pb_plug, i);
            if (on) rbox(cx[c] + 2, yy, cw[c] - 4, rh - 2, 4, foc ? ACCENT : LINE);
            if (on) fill(cx[c] + 2, yy, 3, rh - 2, foc ? TEXT : DIM);
            text_fit(on ? F_BOLD : F_SEMI, S_MD, cx[c] + u / 2 + (c == 0 ? u / 4 : 0), vcen(S_MD, yy, rh - 2), cw[c] - u, on ? (foc ? BG : TEXT) : DIM, nm);
        }
    }
    text_wrap2(F_SEMI, S_SM, x + u / 2, y + h - blurb_h + p, w - u, mixc(TEXT, DIM, 0.3f), plugin_blurb(e));
    text_r(F_SEMI, S_SM, x + w - u / 2, y + h - p, FAINT, "PLUGIN  →  PRESET  →  CATEGORY   ·   D-PAD / STICKS / POINTER");
}
