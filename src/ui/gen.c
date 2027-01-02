/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- GEN: seq4all's engines on this channel ---------------------------------------------------
 * ENGINE on top; under it the four knobs, the engine's picture and its eight tricks side by side.
 * Every picture is drawn from one snapshot of the running engine (GenView): nothing is made up. */
static Col gen_col(int m) {
    switch (m) {
    case GM_STEPS: return INFO;
    case GM_PARTICLES: return TRACKC[3];
    case GM_HARMONY: return PURPLE;
    case GM_MELODY: return PINK;
    case GM_ALEATORIC: return WARN;
    case GM_BREAKBEAT: return RECC;
    default: return GREEN;
    }
}
static void ring(float x, float y, float r, float th, Col c) { arc(x, y, r, th, 0, 6.2831853f, c); }
static void thick(float x0, float y0, float x1, float y1, float w, Col c) {
    float dx = x1 - x0, dy = y1 - y0, d = sqrtf(dx * dx + dy * dy);
    if (d < 0.5f) return;
    float nx = -dy / d * w / 2, ny = dx / d * w / 2;
    tri(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x0 - nx, y0 - ny, c);
    tri(x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}
/* centred if it fits, else cut from the left edge */
static void text_mid(int size, SDL_Rect a, Col c, const char *s) {
    float w = text_w(F_BOLD, size, s);
    if (w <= a.w - 8) text_c(F_BOLD, size, a.x + a.w / 2.f, vcen(size, a.y, a.h), c, s);
    else if (size > S_SM) text_mid(S_SM, a, c, s);
    else text_fit(F_BOLD, size, a.x + 4, vcen(size, a.y, a.h), a.w - 8, c, s);
}
/* two words side by side, centred as one, each in its own colour; smaller type if they are too wide */
static void text_pair(SDL_Rect r, Col ca, const char *a, Col cb, const char *b) {
    int size = S_MD;
    float gap = g_lay.u * 0.4f, wa = text_w(F_BOLD, size, a), wb = text_w(F_BOLD, size, b);
    if (wa + gap + wb > r.w - 6) {
        size = S_SM; gap = g_lay.u * 0.25f;
        wa = text_w(F_BOLD, size, a); wb = text_w(F_BOLD, size, b);
    }
    float x = r.x + (r.w - wa - gap - wb) / 2, y = vcen(size, r.y, r.h);
    if (x < r.x + 3) x = r.x + 3;
    text(F_BOLD, size, x, y, ca, a);
    text_fit(F_BOLD, size, x + wa + gap, y, r.x + r.w - 2 - (x + wa + gap), cb, b);
}
static void stage_title(SDL_Rect a, Col c, const char *l, const char *r) {
    int u = g_lay.u, y = a.y + u / 3;
    float lw = text_w(F_BOLD, S_MD, l), room = a.w - u;
    if (lw > room) lw = room;
    text_fit(F_BOLD, S_MD, a.x + u / 2, y, room, c, l);
    room -= lw + u;
    if (room < 2 * u) return;
    float w = text_w(F_SEMI, S_SM, r);
    if (w <= room) text_r(F_SEMI, S_SM, a.x + a.w - u / 2, y + 2, DIM, r);
    else text_fit(F_SEMI, S_SM, a.x + a.w - u / 2 - room, y + 2, room, DIM, r);
}
/* the settings that have no knob: boxes at the foot of the picture. Returns what is left above. */
static SDL_Rect stage_settings(const GenView *v, SDL_Rect a, Col c, int inside) {
    if (!v->nset) return a;
    const int u = g_lay.u, h = u * 5 / 2, two = v->nset > 4, first = two ? 3 : v->nset;      /* five do not fit side by side: 3 + 2 */
    const int all = two ? 2 * h + u / 4 : h, y0 = a.y + a.h - all - u / 3;
    for (int i = 0; i < v->nset; i++) {
        const int lower = i >= first, n = lower ? v->nset - first : first, cw = (a.w - u) / n;
        int y = y0 + lower * (h + u / 4), x = a.x + u / 2 + (lower ? i - first : i) * cw, foc = inside && g_ui.gen_box == i;
        rbox(x + 2, y, cw - 4, h, 5, foc ? PANEL2 : mixc(BG, LINE, 0.6f));
        if (foc) frame(x + 2, y, cw - 4, h, 2, ACCENT);
        text_fit(F_SEMI, S_SM, x + u / 2, y + 4, cw - u, DIM, v->set_label[i]);
        int size = text_w(F_BOLD, S_MD, v->set_value[i]) <= cw - u ? S_MD : S_SM;
        text_fit(F_BOLD, size, x + u / 2, y + h - text_h(size) - (v->set_pct[i] >= 0 ? 11 : 6), cw - u, foc ? TEXT : c, v->set_value[i]);
        if (v->set_pct[i] >= 0) {                                   /* a length: the bar of a note, the mark is as written */
            const int bx = x + u / 2, bw = cw - u, by = y + h - 7;
            fill(bx, by, bw, 3, LINE); fill(bx, by, bw * v->set_pct[i] / 100, 3, foc ? ACCENT : c); fill(bx + bw * 90 / 190, by - 2, 1, 7, DIM);
        }
        ui_input_add(&g_ui_input, (UiControl){ .rect = { x + 2, y, cw - 4, h }, .id = UI_CTL_GEN_SET_BASE + i });
    }
    a.h -= all + u / 3;
    return a;
}

/* STEP SEQUENCER: eight tracks of steps. Outside, each row follows its own playhead; inside, all
 * rows show the 16 steps around the cursor. */
static void stage_steps(const GenView *g, SDL_Rect a, Col c, int inside) {
    const S4ASeqView *v = &g->e.seq;
    int u = g_lay.u, lw = u * 7 / 2, gx = a.x + lw, gw = a.w - lw - u / 2, top = a.y + u * 2, rh = (a.h - u * 5 / 2) / 8, cw = gw / 16;
    char s[32];
    int from = inside ? g_ui.gen_step / 16 * 16 : 0;
    if (inside) snprintf(s, sizeof s, "STEPS %d-%d", from + 1, from + 16);
    else snprintf(s, sizeof s, "%d TRACKS", S4AV_TRACKS);
    const char *hint = g->info;
    if (!inside && g_ui.gen_row == 1) hint = v->kpage == 1 ? "X: LENGTH" : "X: EUCLID";
    stage_title(a, c, s, hint);
    for (int i = 0; i < S4AV_TRACKS; i++) {
        int y = top + i * rh, bh = rh - 8, sel = i == (inside ? g_ui.gen_trk : v->sel), mute = v->tr[i].mute;
        int len = v->tr[i].len ? v->tr[i].len : 16, pos = v->play_live[i] ? v->play_pos[i] : -1;
        int first = inside ? from : pos >= 16 ? pos / 16 * 16 : 0;
        if (sel) rbox(a.x + 3, y, a.w - 6, rh - 2, 4, alpha(c, 45));
        text_fit(F_BOLD, S_SM, a.x + u / 2, vcen(S_SM, y, rh - 2), lw - u / 2 - 2, mute ? FAINT : sel ? TEXT : DIM, g->name[i]);
        if (mute) fill(a.x + u / 2, y + rh / 2 - 1, lw - u, 1, FAINT);
        Col on = v->tr[i].type ? c : TRACKC[(i + 1) % 8];
        if (mute) on = mixc(BG, on, 0.35f);
        for (int k = 0; k < 16; k++) {
            int st = first + k, x = gx + k * cw, now = pos == st;
            if (st >= len || st >= S4AV_STEPS) { fill(x + cw / 2 - 1, y + rh / 2 - 2, 2, 2, LINE); continue; }
            rbox(x + 1, y + 3, cw - 3, bh, 3, now ? alpha(TEXT, 90) : k / 4 % 2 ? LINE : mixc(BG, LINE, 0.65f));
            if (v->st[i][st].on) {
                int h = bh * (30 + v->st[i][st].vel * 70 / 127) / 100;
                rbox(x + 1, y + 3 + bh - h, cw - 3, h, 3, now && !mute ? TEXT : on);
            }
            if (inside && sel && st == g_ui.gen_step) frame(x - 1, y + 1, cw + 1, bh + 4, 2, ACCENT);
        }
    }
}

/* PARTICLES: the physics box itself; its floor is the scale, one key per note */
static void stage_particles(const GenView *g, SDL_Rect a, Col c) {
    static const int RADIUS[] = { 9, 6, 3, 7, 5, 5 };
    const S4APartView *v = &g->e.part;
    int u = g_lay.u, top = a.y + u * 2, kh = u;
    stage_title(a, c, g->title, g->info);
    SDL_Rect b = { a.x + u / 2, top, a.w - u, a.y + a.h - top - kh - u / 2 };
    for (int i = 0; i < 12; i++) fill(b.x, b.y + b.h * i / 12, b.w, b.h * (i + 1) / 12 - b.h * i / 12, mixc(BG, c, 0.03f + 0.012f * i));
    float sx = b.w / (g->box[2] - g->box[0]), sy = b.h / (g->box[3] - g->box[1]), sr = sx < sy ? sx : sy;
    if (sr > 2.6f) sr = 2.6f;
    if (v->world == 1 || gen_trick_on(GM_PARTICLES, 4))
        for (int i = 0; i < v->pegs_n; i++) disc(b.x + (v->pegs[i][0] - g->box[0]) * sx, b.y + (v->pegs[i][1] - g->box[1]) * sy, 4, mixc(c, TEXT, 0.4f));
    int nk = g->scale_n * (v->octaves ? v->octaves : 1);
    for (int k = 0; k < nk; k++) {
        int x = b.x + b.w * k / nk, w = b.w * (k + 1) / nk - b.w * k / nk - 2, hit = 0;
        for (int i = 0; i < v->n; i++) {
            float px = b.x + (v->pt[i].x - g->box[0]) * sx, py = b.y + (v->pt[i].y - g->box[1]) * sy;
            if (v->pt[i].alive && v->pt[i].flash && py > b.y + b.h * 0.8f && px >= x && px < x + w + 2) hit = 1;
        }
        rbox(x, b.y + b.h + 3, w, kh, 3, hit ? TEXT : k % g->scale_n == 0 ? c : mixc(BG, c, 0.35f));
    }
    for (int i = 0; i < v->n; i++) {
        const S4APtView *p = &v->pt[i];
        if (!p->alive) continue;
        float x = b.x + (p->x - g->box[0]) * sx, y = b.y + (p->y - g->box[1]) * sy, r = RADIUS[p->type % 6] * sr;
        Col pc = TRACKC[i % 8];
        for (int k = 5; k > 0; k--) {              /* where it came from */
            float tx = x - p->vx * sx * 0.022f * k, ty = y - p->vy * sy * 0.022f * k;
            if (tx > b.x && tx < b.x + b.w && ty > b.y && ty < b.y + b.h) disc(tx, ty, r * (1 - k * 0.13f), alpha(pc, 75 - k * 11));
        }
        if (p->flash) { ring(x, y, r + 12, 3, alpha(TEXT, 170)); disc(x, y, r + 6, alpha(TEXT, 80)); }
        disc(x, y, r, pc);
        disc(x - r * 0.3f, y - r * 0.35f, r * 0.28f, alpha(TEXT, 190));
    }
    geo_flush();
}

/* HARMONY: the sounding chord as a shape on the circle of fifths, and the progression under it */
static void stage_harmony(const GenView *g, SDL_Rect a, Col c) {
    const S4AMoodsView *v = &g->e.moods;
    int u = g_lay.u, np = v->nprog > 16 ? 16 : v->nprog, cols = np > 5 ? (np + 1) / 2 : np ? np : 1, rows = np > 5 ? 2 : 1;
    int card = rows == 2 ? u * 9 / 5 : u * 9 / 4, cards_y = a.y + a.h - card * rows - u / 2;
    stage_title(a, c, g->title, g->info);
    SDL_Rect w = { a.x, a.y + u * 2, a.w, cards_y - a.y - u * 5 / 2 };
    int side = w.w > w.h * 3 / 2;                  /* wide: the names go beside the circle */
    float r = (side || w.h < w.w ? w.h : w.w) * 0.5f - u;
    float cx = side ? w.x + u * 2 + r : w.x + w.w / 2.f, cy = w.y + w.h / 2.f, px[12], py[12];
    int n = 0, on[12] = { 0 };
    for (int i = 0; i < v->ntones && v->has_chord; i++) on[v->tones[i] % 12] = 1;
    ring(cx, cy, r, 2, LINE2);
    for (int f = 0; f < 12; f++)
        if (on[f * 7 % 12]) { px[n] = cx + sinf(f * 6.2831853f / 12) * r; py[n++] = cy - cosf(f * 6.2831853f / 12) * r; }
    for (int i = 1; i + 1 < n; i++) tri(px[0], py[0], px[i], py[i], px[i + 1], py[i + 1], alpha(c, 70));
    for (int i = 0; i < n; i++) thick(px[i], py[i], px[(i + 1) % n], py[(i + 1) % n], 3, c);
    for (int f = 0; f < 12; f++) {
        int pc = f * 7 % 12;
        float x = cx + sinf(f * 6.2831853f / 12) * r, y = cy - cosf(f * 6.2831853f / 12) * r, d = u * (on[pc] ? 0.85f : 0.62f);
        if (v->has_chord && pc == v->root) disc(x, y, d + 4, TEXT);
        disc(x, y, d, on[pc] ? c : PANEL2);
        geo_flush();
        text_c(F_BOLD, S_SM, x, y - text_h(S_SM) / 2.f - 1, on[pc] ? BG : DIM, g->name[16 + pc]);
    }
    const char *sym = v->has_chord ? v->symbol : "--";
    if (side) {
        int tx = (int)(cx + r + u * 2), tw = w.x + w.w - tx - u / 2;
        text_fit(F_BOLD, S_XL, tx, cy - text_h(S_XL), tw, TEXT, sym);
        text_fit(F_BOLD, S_MD, tx, cy + u * 0.4f, tw, c, v->roman);
    } else {
        int in = (int)((r - u) * 1.7f), size = text_w(F_BOLD, S_XL, sym) <= in ? S_XL : S_MD;
        text_c(F_BOLD, size, cx, cy - text_h(size) * 0.8f, TEXT, sym);
        text_c(F_BOLD, S_MD, cx, cy + u * 0.6f, c, v->roman);
    }
    int cw = (a.w - u) / cols;
    for (int i = 0; i < np; i++) {
        int now = i == v->ci;
        SDL_Rect k = { a.x + u / 2 + i % cols * cw + 2, cards_y + i / cols * card, cw - 4, card - 3 };
        rbox(k.x, k.y, k.w, k.h, 5, now ? c : LINE);
        text_pair(k, now ? BG : c, g->degree[i], TEXT, g->name[i]);
    }
}

/* MELODY: the phrase as one line, time to the right and scale degree up; ringed notes are cadences */
static void stage_melody(const GenView *g, SDL_Rect a, Col c) {
    const S4ATunesView *v = &g->e.tunes;
    int u = g_lay.u, x0 = a.x + u, w = a.w - u * 2, y0 = a.y + u * 5 / 2, h = a.y + a.h - y0 - u * 3 / 2, bar = 4 * 96, lo = 99, hi = -99;
    stage_title(a, c, g->title, g->info);
    if (!v->len || !v->n) { text_c(F_SEMI, S_SM, a.x + a.w / 2.f, a.y + a.h / 2.f, DIM, "START writes a phrase"); return; }
    for (int i = 0; i < v->n; i++) { if (v->phr[i].deg < lo) lo = v->phr[i].deg; if (v->phr[i].deg > hi) hi = v->phr[i].deg; }
    if (hi - lo < 4) { hi += 2; lo -= 2; }
    float kx = (float)w / v->len, ky = (float)h / (hi - lo);
    int now = atomic_load(&g_play.playing) ? v->play % v->len : -1;
    for (int d = lo; d <= hi; d++) hline(x0, (int)(y0 + (hi - d) * ky), w, d == 0 ? LINE2 : mixc(BG, LINE, 0.7f));
    for (int b = 0; b * bar <= v->len; b++) {
        vline((int)(x0 + b * bar * kx), y0 - u / 2, h + u, LINE2);
        if (b * bar == v->len) break;
        char s[8];
        snprintf(s, sizeof s, "%d", b + 1);
        text(F_SEMI, S_SM, x0 + b * bar * kx + 4, a.y + a.h - text_h(S_SM) - 6, DIM, s);
    }
    for (int i = 1; i < v->n; i++) {
        const S4ANoteView *p = &v->phr[i - 1], *q = &v->phr[i];
        float ax = x0 + p->at * kx, ay = y0 + (hi - p->deg) * ky, bx = x0 + q->at * kx, by = y0 + (hi - q->deg) * ky, ox = ax, oy = ay;
        for (int k = 1; k <= 8; k++) {
            float t = k / 8.f, nx = ax + (bx - ax) * t, ny = ay + (by - ay) * t * t * (3 - 2 * t);
            thick(ox, oy, nx, ny, 3, q->at <= now ? c : mixc(BG, c, 0.4f));
            ox = nx; oy = ny;
        }
    }
    if (now >= 0) fill((int)(x0 + now * kx) - 1, y0 - u / 2, 2, h + u, TEXT);
    for (int i = 0; i < v->n; i++) {
        const S4ANoteView *p = &v->phr[i];
        float x = x0 + p->at * kx, y = y0 + (hi - p->deg) * ky, r = 4 + p->vel * 5 / 127.f;
        int on = now >= p->at && now < p->at + p->len;
        if (on) disc(x, y, r + 8, alpha(TEXT, 110));
        disc(x, y, r, on ? TEXT : p->at <= now ? c : mixc(BG, c, 0.55f));
        if (p->flags & 6) ring(x, y, r + 5, 2, WARN);
    }
    geo_flush();
}

/* ALEATORIC: one die per step: dots = velocity, its note under it, an empty face = a rest */
static void die_dots(float x, float y, float d, int dots) {
    float q = d * 0.26f, r = d * 0.085f, mx = x + d / 2, my = y + d / 2;
    if (dots & 1) disc(mx, my, r, BG);
    if (dots > 1) { disc(mx - q, my - q, r, BG); disc(mx + q, my + q, r, BG); }
    if (dots > 3) { disc(mx + q, my - q, r, BG); disc(mx - q, my + q, r, BG); }
    if (dots == 6) { disc(mx - q, my, r, BG); disc(mx + q, my, r, BG); }
}
static void stage_aleatoric(const GenView *g, SDL_Rect a, Col c) {
    const S4ADiceView *v = &g->e.dice;
    int u = g_lay.u, n = v->n > 32 ? 32 : v->n, th = text_h(S_SM), top = a.y + u * 2, bh = u * 3 / 2, gh = a.y + a.h - top - bh - u / 2;
    int cols = 4, best = 0, playing = atomic_load(&g_play.playing);
    for (int k = 4; k <= 16; k += 2) {             /* the grid with the largest dice */
        int rows = (n + k - 1) / k, cw = (a.w - u) / k - 8, ch = gh / (rows ? rows : 1) - th - 8, d = cw < ch ? cw : ch;
        if (d > best) { best = d; cols = k; }
    }
    int rows = (n + cols - 1) / cols, cw = (a.w - u) / cols, ch = gh / (rows ? rows : 1), d = best < u * 4 ? best : u * 4;
    stage_title(a, c, g->title, g->info);
    for (int i = 0; i < n; i++) {
        int cx = a.x + u / 2 + i % cols * cw + cw / 2, x = cx - d / 2, y = top + i / cols * ch + (ch - d - th - 2) / 2, now = playing && i == v->pos;
        if (now) rbox(x - 4, y - 4, d + 8, d + 8, 8, TEXT);
        if (!v->on[i]) { rbox(x, y, d, d, 6, now ? PANEL2 : mixc(BG, LINE, 0.6f)); continue; }
        rbox(x, y, d, d, 6, now ? c : mixc(BG, c, 0.30f + 0.5f * v->vel[i] / 127.f));
        die_dots(x, y, d, 1 + v->vel[i] * 5 / 127);
        geo_flush();
        text_c(F_BOLD, S_SM, cx, y + d + 3, now ? TEXT : DIM, g->name[i]);
    }
    int by = a.y + a.h - bh, bx = a.x + u / 2 + (int)text_w(F_BOLD, S_SM, "RANDOM") + u / 2;
    int bw = a.x + a.w - u - (int)text_w(F_BOLD, S_SM, "LOCKED") - bx;
    text(F_BOLD, S_SM, a.x + u / 2, by, DIM, "RANDOM");
    text_r(F_BOLD, S_SM, a.x + a.w - u / 2, by, DIM, "LOCKED");
    fill(bx, by + th / 2, bw, 4, LINE);
    fill(bx, by + th / 2, bw * v->lock / 100, 4, c);
    disc(bx + bw * v->lock / 100.f, by + th / 2.f + 2, 7, c);
    geo_flush();
}

/* BREAKBEAT: one turn is one bar of 16 steps, each ring one drum of the break, kick outside */
static void stage_breakbeat(const GenView *g, SDL_Rect a, Col c) {
    static const char *DRUM[] = { "KICK", "SNARE", "GHOST", "HATS", "RIDE", "PERC" };
    const S4ABreaksView *v = &g->e.brk;
    const Col dc[6] = { c, TRACKC[2], alpha(TRACKC[2], 130), TRACKC[7], TRACKC[1], TRACKC[3] };
    int u = g_lay.u, use[6], nu = 0, cur = atomic_load(&g_play.playing) ? v->cur16 : -1, bar = cur >= 0 ? cur / 16 : 0;
    stage_title(a, c, g->title, g->info);
    for (int l = 0; l < 6; l++) {
        int any = 0;
        for (int i = 0; i < v->n16 && i < 64; i++) any |= v->hits[l][i];
        if (any) use[nu++] = l;
    }
    if (!nu) return;
    int side = a.w > a.h * 5 / 4, lrows = side ? 0 : (nu + 2) / 3, lh = u * 3 / 2, area = a.h - u * 5 / 2 - lrows * lh;
    float r0 = (!side && a.w - u < area ? a.w - u : area) * 0.5f, cx = side ? a.x + u + r0 : a.x + a.w / 2.f;
    float cy = a.y + u * 2 + area / 2.f, hub = r0 * 0.27f, band = (r0 - hub - 6) / nu, da = 6.2831853f / 16;
    disc(cx, cy, r0, mixc(BG, LINE, 0.45f));
    if (cur >= 0) arc(cx, cy, r0, r0 - hub, cur % 16 * da - da / 2, cur % 16 * da + da / 2, alpha(TEXT, 60));
    for (int q = 0; q < 4; q++) {
        float an = q * 1.5707963f - da / 2;
        thick(cx + sinf(an) * hub, cy - cosf(an) * hub, cx + sinf(an) * r0, cy - cosf(an) * r0, 2, LINE2);
    }
    for (int j = 0; j < nu; j++)
        for (int i = 0; i < 16; i++) {
            if (!v->hits[use[j]][(bar * 16 + i) % 64]) continue;
            arc(cx, cy, r0 - 4 - j * band, band - 5, i * da - da * 0.41f, i * da + da * 0.41f, cur >= 0 && i == cur % 16 ? TEXT : dc[use[j]]);
        }
    disc(cx, cy, hub, c);
    geo_flush();
    char s[16];
    snprintf(s, sizeof s, "BAR %d/%d", bar + 1, v->n16 / 16);
    text_mid(S_SM, (SDL_Rect){ (int)(cx - hub), (int)(cy - u / 2), (int)(hub * 2), u }, BG, s);
    int lx = side ? (int)(cx + r0 + u) : a.x + u / 2, ly = side ? a.y + u * 5 / 2 : a.y + a.h - lrows * lh - u / 4, lw = side ? a.x + a.w - lx : (a.w - u) / 3;
    for (int j = 0; j < nu; j++) {
        int x = side ? lx : lx + j % 3 * lw, y = side ? ly + j * lh : ly + j / 3 * lh, hit = cur >= 0 && v->hits[use[j]][cur % 64];
        rbox(x, y, u, u, 4, hit ? TEXT : dc[use[j]]);
        text_fit(F_BOLD, S_SM, x + u * 3 / 2, vcen(S_SM, y, u), lw - u * 3 / 2, hit ? TEXT : DIM, DRUM[use[j]]);
    }
}

/* `name`: a second, everyday name under the value, or "" */
static void gen_knob(int m, int k, SDL_Rect a, const char *lab, const char *val, const char *name, int pct, int foc) {
    int u = g_lay.u;
    Col c = gen_col(m);
    rbox(a.x, a.y, a.w, a.h, 5, foc ? PANEL2 : PANEL);
    if (foc) frame(a.x, a.y, a.w, a.h, 2, ACCENT);
    text_fit(F_BOLD, S_SM, a.x + 6, a.y + 5, a.w - u * 3 / 2, foc ? TEXT : DIM, lab);
    axis_tag(a.x + a.w - u * 3 / 4, a.y + 5, k, DIM);
    int top = a.y + 5 + text_h(S_SM) + 4, bot = a.y + a.h - text_h(S_MD) - 8;
    float r = (a.w - u < bot - top ? a.w - u : bot - top) * 0.5f, cx = a.x + a.w / 2.f, cy = top + (bot - top) / 2.f + (name[0] ? 0 : r * 0.12f);
    arc(cx, cy, r, 6, -2.3f, 2.3f, LINE2);
    arc(cx, cy, r, 6, -2.3f, -2.3f + 4.6f * pct / 100, c);
    geo_flush();
    if (!name[0]) { text_mid(S_MD, (SDL_Rect){ a.x, bot, a.w, a.y + a.h - bot }, TEXT, val); return; }
    int low = a.y + a.h - text_h(S_SM) - 4, val_y = low - text_h(S_MD) + 1;      /* two lines, the upper one in the dial's open foot */
    text_mid(S_MD, (SDL_Rect){ a.x, val_y, a.w, text_h(S_MD) }, TEXT, val);
    float w = text_w(F_SEMI, S_SM, name);
    if (w <= a.w - 8) text_c(F_SEMI, S_SM, cx, low, DIM, name);
    else text_fit(F_SEMI, S_SM, a.x + 4, low, a.w - 8, DIM, name);
}
static void draw_gen_off(int x0, int y, int w) {
    static const char *L[] = {
        "Pick an engine with left / right (or A):",
        "STEP SEQUENCER  eight tracks   \xC2\xB7   PARTICLES  notes from physics   \xC2\xB7   HARMONY  chord progressions",
        "MELODY  phrases   \xC2\xB7   ALEATORIC  random patterns   \xC2\xB7   BREAKBEAT  classic drum breaks",
        "The channel's instrument plays it (LITE, WAVE, SAMPLER or MIDI OUT). BREAKBEAT sends GM drum notes:",
        "choose a SAMPLE4ALL kit in SYNTH or use MIDI OUT.",
    };
    for (int i = 0; i < 5; i++) {
        float lw = text_w(F_SEMI, S_SM, L[i]), ly = y + i * (text_h(S_SM) + 6);
        if (lw <= w) text_c(F_SEMI, S_SM, x0 + w / 2.f, ly, i ? DIM : TEXT, L[i]);
        else text_fit(F_SEMI, S_SM, x0, ly, w, i ? DIM : TEXT, L[i]);
    }
}
static void draw_gen(void) {
    static GenView v;
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, t = g_ui.track, m = g_song.tr[t].gen - 1, x0 = b.x + p, w = b.w - 2 * p, y = b.y + p, hh = u * 5 / 2;
    if (m < 0) { g_ui.gen_row = 0; g_ui.gen_col = 0; }
    int sel = g_ui.gen_row == 0, inside = gen_inside();
    char s[96];
    rbox(x0, y, w, hh, 5, sel ? PANEL2 : PANEL);
    if (sel) frame(x0, y, w, hh, 2, ACCENT);
    fill(x0, y + 4, 5, hh - 8, TRACKC[t]);
    snprintf(s, sizeof s, "%s   \xC2\xB7   %s   \xC2\xB7   OCT %+d", g_song.tr[t].name,
             m < 0 ? "OFF" : atomic_load(&g_play.playing) ? "PLAYING" : "READY", g_song.tr[t].gen_octave);
    text_r(F_BOLD, S_SM, x0 + w - u / 2, vcen(S_SM, y, hh), DIM, s);
    float x = x0 + u;
    x += text(F_BOLD, S_SM, x, vcen(S_SM, y, hh), sel ? ACCENT : FAINT, "<") + u / 2;
    x += text(F_BOLD, S_XL, x, vcen(S_XL, y, hh), m < 0 ? DIM : gen_col(m), m < 0 ? "GEN OFF" : gen_mode_name(m)) + u / 2;
    text(F_BOLD, S_SM, x, vcen(S_SM, y, hh), sel ? ACCENT : FAINT, ">");
    ui_input_add(&g_ui_input, (UiControl){ .rect = { x0, y, w / 4, hh }, .id = UI_CTL_GEN_PREV });
    ui_input_add(&g_ui_input, (UiControl){ .rect = { x0 + w / 4, y, w * 3 / 4, hh }, .id = UI_CTL_GEN_NEXT });
    y += hh + p;
    if (m < 0) { draw_gen_off(x0, y + u, w); return; }

    gen_view(m, &v);
    char lab[4][16], val[4][16];
    int pct[4], cw = u * 6, h = b.y + b.h - p - y, kh = (h - 3 * p) / 4, th = (h - 7 * p) / 8;
    gen_knobs(m, lab, val, pct);
    for (int k = 0; k < 4; k++) ui_input_add(&g_ui_input, (UiControl){ .rect = { x0, y + k * (kh + p), cw, kh }, .id = UI_CTL_GEN_KNOB_BASE + k });
    for (int k = 0; k < 4; k++)
        gen_knob(m, k, (SDL_Rect){ x0, y + k * (kh + p), cw, kh }, lab[k], k == 0 && v.nickname[0] ? v.info : val[k], k == 0 ? v.nickname : "", pct[k], g_ui.gen_row == 1 && g_ui.gen_col == k);
    for (int k = 0; k < 8; k++) {
        SDL_Rect a = { x0 + w - cw, y + k * (th + p), cw, th };
        int on = gen_trick_on(m, k), foc = g_ui.gen_row == 2 && g_ui.gen_col == k;
        ui_input_add(&g_ui_input, (UiControl){ .rect = { a.x, a.y, a.w, a.h }, .id = UI_CTL_GEN_TRICK_BASE + k });
        rbox(a.x, a.y, a.w, a.h, 5, on ? gen_col(m) : foc ? PANEL2 : PANEL);
        if (foc) frame(a.x, a.y, a.w, a.h, 2, ACCENT);
        text_mid(S_SM, a, on ? BG : foc ? TEXT : DIM, gen_trick_name(m, k));
    }
    SDL_Rect a = { x0 + cw + p, y, w - 2 * (cw + p), h };
    Col c = gen_col(m);
    rbox(a.x, a.y, a.w, a.h, 6, PANEL);
    if (g_ui.gen_row == 3) frame(a.x, a.y, a.w, a.h, 2, inside ? mixc(PANEL, ACCENT, 0.5f) : ACCENT);
    ui_input_add(&g_ui_input, (UiControl){ .rect = { a.x, a.y, a.w, a.h }, .id = UI_CTL_GEN_PICTURE });
    a = stage_settings(&v, a, c, inside);
    switch (m) {
    case GM_STEPS: stage_steps(&v, a, c, inside); break;
    case GM_PARTICLES: stage_particles(&v, a, c); break;
    case GM_HARMONY: stage_harmony(&v, a, c); break;
    case GM_MELODY: stage_melody(&v, a, c); break;
    case GM_ALEATORIC: stage_aleatoric(&v, a, c); break;
    case GM_BREAKBEAT: stage_breakbeat(&v, a, c); break;
    default: text_c(F_SEMI, S_SM, a.x + a.w / 2.f, a.y + a.h / 2.f, DIM, "An older engine: HARMONY and MELODY together"); break;
    }
}
