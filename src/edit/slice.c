/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- settings > SLICE (1.4.2): cut a sound, use its parts, fill pads, keep the result ------------------
 * The cuts belong to the SAMPLER channel (Track.slice). Until something here changes them, its CUT setting decides. */
enum { SL_SOURCE, SL_FIND, SL_SENS, SL_MOST, SL_PICK, SL_START, SL_SPLIT, SL_MERGE, SL_PATTERN, SL_GROOVE, SL_APPLY, SL_REC, SL_HIT, SL_KIT, SL_SAVE, NSLICE };
static int g_sl_grid, g_sl_sens = 50, g_sl_most = 1, g_sl_tight, g_sl_amount = 100, g_sl_style, g_sl_mix;
static uint32_t g_sl_seed; static double g_sl_find_at;
static const int SL_COUNTS[4] = { 8, 16, 32, 64 };

/* a name, letter by letter: NAME AND SAVE of a project, SAVE SOUND and SAVE KIT here */
static char draft[32];
static int name_cursor = -1, confirm_replace;
static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
static void name_step(int a) {
    if (a == ACT_BACK || a == ACT_MENU || a == ACT_ALT) { name_cursor = -1; return; }
    if (a == ACT_LEFT || a == ACT_RIGHT) {
        name_cursor = clampi(name_cursor + (a == ACT_LEFT ? -1 : 1), 0, (int)sizeof draft - 2);
        if (!draft[name_cursor]) draft[name_cursor] = ' ';
    } else if (a == ACT_UP || a == ACT_DOWN) {
        int n = (int)strlen(alphabet), at = (int)(strchr(alphabet, draft[name_cursor]) - alphabet);
        draft[name_cursor] = alphabet[(at + (a == ACT_UP ? 1 : n - 1)) % n];
    }
}

static int sl_clip(void) {                                /* an audio clip under the cursor */
    const int ci = g_ui.tab == TAB_ARRANGE ? g_ui.arr_sel_clip >= 0 ? g_ui.arr_sel_clip : clip_at(g_ui.track, arr_tick()) : g_ui.clip;
    return ci >= 0 && ci < MAX_CLIPS && g_song.clip[ci].used && g_song.clip[ci].kind == CLIP_AUDIO && g_song.clip[ci].sample >= 0 && g_samples[g_song.clip[ci].sample].data ? ci : -1;
}
/* the sound of the channel: samples, channels, rate, frames */
static int sl_sound(const Track *tr, const int16_t **s16, const float **f32, int *ch, int *rate, uint32_t *n) {
    const SmpInst *in = smp_track_inst(tr); const Sample *f = smp_track_file(tr); *s16 = NULL; *f32 = NULL;
    if (in) { const int16_t *p = atomic_load(&in->pcm); if (!p || in->nz < 1) return 0; *ch = in->ch; *rate = in->rate; *n = in->z[0].frames; *s16 = p + (size_t)in->z[0].at * (size_t)in->ch; return 1; }
    if (!f || !f->data) return 0;
    *f32 = f->data; *ch = 2; *rate = g_rate; *n = (uint32_t)f->frames; return 1;
}
static float sl_peak(const int16_t *s, const float *f, int ch, uint32_t a, uint32_t b) {
    float top = 0; for (size_t i = (size_t)a * (size_t)ch; i < (size_t)b * (size_t)ch; i++) { const float x = s ? fabsf(s[i] / 32768.f) : fabsf(f[i]); if (x > top) top = x; }
    return top;
}
static void sl_store(int t, const uint32_t *at, int n, uint32_t all) {
    Track *tr = &g_song.tr[t]; song_lock(); memset(tr->slice, 0, sizeof tr->slice); int k = 0;
    for (int i = 0; i < n && k < SLICE_MOST; i++) { const uint32_t v = (uint32_t)((((uint64_t)at[i] << 24) + all / 2) / all); if (!k) { k = 1; continue; } if (v > tr->slice[k - 1]) tr->slice[k++] = v; }
    tr->nslice = (uint8_t)k; tr->p[SMP_MODE] = 127 * 5 / 6; song_unlock();       /* SLICES */
    if (g_ui.sa_pad >= k) { g_ui.sa_pad = 0; g_ui.sa_bank = 0; }
    g_ui.dirty = 1;
}
/* the cuts as they are, as the channel's own */
static int sl_own(int t, SmpCuts *c, uint32_t *all) {
    const int16_t *s; const float *f; int ch, rate; const SmpCuts *k = smp_track_cuts(&g_song.tr[t]);
    if (!smp_slices(&g_song.tr[t]) || !k || k->n < 1 || !sl_sound(&g_song.tr[t], &s, &f, &ch, &rate, all)) { ui_toast("Nothing is cut yet: FIND SLICES first"); return 0; }
    *c = *k; return 1;
}
static int sl_ready(void) {                               /* this channel has a sound to cut */
    const int16_t *s; const float *f; int ch, rate; uint32_t n; const Track *tr = &g_song.tr[g_ui.track];
    return smp_track(tr) && sl_sound(tr, &s, &f, &ch, &rate, &n);
}
static int sl_channel(void) {                             /* ... or a clip has one: it goes on a new channel */
    const int ci = sl_clip();
    if (sl_ready()) return 1;
    if (ci < 0) { ui_toast(smp_track(&g_song.tr[g_ui.track]) && smp_track_inst(&g_song.tr[g_ui.track]) ? "The sound is still loading" : "Pick a SAMPLER channel, or an audio clip in ARRANGE"); return 0; }
    if (g_song.track_count >= MAX_TRACKS) { ui_toast("No free channel (%d max)", MAX_TRACKS); return 0; }
    const int si = g_song.clip[ci].sample; undo_named(0, "Slice a clip"); const int t = song_add_track(); if (t < 0) return 0;
    Track n = g_song.tr[t]; smp_apply(&n, SMP_FILES + si); snprintf(n.name, sizeof n.name, "SLICES"); song_lock(); g_song.tr[t] = n; song_unlock();
    g_ui.track = t; sounds_sync(0); return 1;
}
static void sl_find(int quiet) {
    const int16_t *s; const float *f; int ch, rate; uint32_t all, at[SLICE_MOST + 1]; const int t = g_ui.track, most = SL_COUNTS[g_sl_most];
    if (!sl_sound(&g_song.tr[t], &s, &f, &ch, &rate, &all)) return;
    int n = most; if (g_sl_grid) for (int i = 0; i < n; i++) at[i] = (uint32_t)((uint64_t)all * (unsigned)i / (unsigned)n); else n = smp_detect(s, f, ch, rate, all, g_sl_sens / 100.f, most, at);
    undo_named(quiet ? 880 : 0, "Find slices"); sl_store(t, at, n, all);
    if (!quiet || n == 1) ui_toast(n == 1 ? "No attacks found: raise SENSITIVITY or use the GRID" : "%d slices, from C2 up", n);
}
static void sl_split(int t) {
    SmpCuts c; uint32_t all; const int16_t *s; const float *f; int ch, rate; if (!sl_own(t, &c, &all) || !sl_sound(&g_song.tr[t], &s, &f, &ch, &rate, &all)) return;
    const int i = clampi(g_ui.sa_pad, 0, c.n - 1); const uint32_t a = c.at[i], n = c.at[i + 1] - a;
    if (c.n >= SLICE_MOST) { ui_toast("%d slices are the most", SLICE_MOST); return; }
    if (n < (uint32_t)rate / 50) { ui_toast("This slice is too short to split"); return; }
    uint32_t in[SLICE_MOST + 1], mid = a + n / 2; const int hit = smp_detect(s ? s + (size_t)a * (size_t)ch : NULL, f ? f + (size_t)a * (size_t)ch : NULL, ch, rate, n, .8f, 2, in) > 1 && in[1] > (uint32_t)rate / 100 && in[1] < n - (uint32_t)rate / 100;
    if (hit) mid = a + in[1];
    undo_named(0, "Split slice"); memmove(&c.at[i + 2], &c.at[i + 1], sizeof c.at[0] * (size_t)(c.n - i - 1)); c.at[i + 1] = mid; c.n++;
    Track *tr = &g_song.tr[t]; song_lock(); memmove(tr->sa_pp[i + 1], tr->sa_pp[i], SA_PP * (size_t)(SLICE_MOST - 1 - i)); song_unlock();      /* both halves keep its settings */
    sl_store(t, c.at, c.n, all); audition_sound(t, 104); ui_toast(hit ? "Split at its next attack" : "Split in the middle");
}
static void sl_merge(int t) {
    SmpCuts c; uint32_t all; if (!sl_own(t, &c, &all)) return;
    const int i = clampi(g_ui.sa_pad, 0, c.n - 1); if (i + 1 >= c.n) { ui_toast("The last slice has no next one"); return; }
    undo_named(0, "Merge slices"); memmove(&c.at[i + 1], &c.at[i + 2], sizeof c.at[0] * (size_t)(c.n - i - 1)); c.n--;
    Track *tr = &g_song.tr[t]; song_lock(); memmove(tr->sa_pp[i + 1], tr->sa_pp[i + 2], SA_PP * (size_t)(SLICE_MOST - 2 - i)); memset(tr->sa_pp[SLICE_MOST - 1], 0, SA_PP); song_unlock();
    sl_store(t, c.at, c.n, all); audition_sound(t, 104);
}
static void sl_move(int t, int d) {                       /* 2 ms a step, faster while it is held */
    SmpCuts c; uint32_t all; const int16_t *s; const float *f; int ch, rate; if (!sl_own(t, &c, &all) || !sl_sound(&g_song.tr[t], &s, &f, &ch, &rate, &all)) return;
    static double last; static int run; const double now = now_seconds(); run = now - last < .12 ? run + 1 : 0; last = now;
    const int i = clampi(g_ui.sa_pad, 0, c.n - 1); const int64_t least = rate / 100, to = (int64_t)c.at[i] + (int64_t)d * (run < 6 ? 1 : run < 16 ? 5 : 20) * rate / 500;
    if (!i) { ui_toast("The first slice starts with the sound"); return; }
    if (to < (int64_t)c.at[i - 1] + least || to > (int64_t)c.at[i + 1] - least) return;
    undo_named(881 + i, "Move slice"); c.at[i] = (uint32_t)to; sl_store(t, c.at, c.n, all); if (!run) audition_sound(t, 104);
}
/* how many bars a loop is: the count that puts its tempo nearest to the song's */
static int sl_bars(double secs) {
    int best = 1; double d = 1e9; for (int b = 1; b <= 16; b *= 2) { const double e = fabs(log(b * 240.0 / secs / g_song.bpm)); if (e < d) { d = e; best = b; } }
    return best;
}
static void sl_pattern(int t) {
    SmpCuts c; uint32_t all; const int16_t *s; const float *f; int ch, rate; if (!sl_own(t, &c, &all) || !sl_sound(&g_song.tr[t], &s, &f, &ch, &rate, &all)) return;
    const int bars = sl_bars((double)all / rate), len = bars * BAR_TICKS; int32_t at = arr_tick() / BAR_TICKS * BAR_TICKS; int tries = 0;
    while (!clip_fits(t, at, len, -1) && tries++ < 256) at += BAR_TICKS;       /* the first free place from the cursor on */
    if (!clip_fits(t, at, len, -1)) { ui_toast("No room for %d bars on this channel", bars); return; }
    undo_named(0, "Slices to pattern"); song_lock(); const int ci = clip_alloc(t, at, len, CLIP_MIDI);
    if (ci >= 0) {
        Clip *m = &g_song.clip[ci]; int was = -1;
        for (int i = 0; i < c.n; i++) {
            int a = (int)lround((double)c.at[i] / all * len), b = (int)lround((double)c.at[i + 1] / all * len); if (g_sl_tight) a = (a + STEP_TICKS / 2) / STEP_TICKS * STEP_TICKS;
            if (g_sl_tight && a == was) a += STEP_TICKS / 2;                     /* two in one step: the second stays a 1/32 later */
            if (a >= len || SMP_ROOT_SLICE + i > 127) continue;
            if (b > len) b = len;
            m->notes[m->nnotes++] = (Note){ (uint16_t)a, (uint16_t)(b - a > 2 ? b - a : 2), (uint8_t)(SMP_ROOT_SLICE + i), 110 }; was = a;
        }
        song_sort_notes(m);
    }
    song_unlock(); if (ci < 0) { ui_toast("No free clip"); return; }
    g_ui.clip = ci; g_ui.pitch = SMP_ROOT_SLICE; g_ui.pitch_top = SMP_ROOT_SLICE + 14;
    ui_toast("%d notes at bar %d, %d bar%s", g_song.clip[ci].nnotes, at / BAR_TICKS + 1, bars, bars > 1 ? "s" : "");
}
/* The groove of a recording: how far each 1/16 lies off the grid and how loud it is, averaged over its bars. Found in the
 * attacks of the sound itself, so it does not depend on how the channel is cut. */
static void sl_groove(int t) {
    const int16_t *s; const float *f; int ch, rate; uint32_t all, at[SLICE_MOST + 1]; if (!sl_sound(&g_song.tr[t], &s, &f, &ch, &rate, &all)) return;
    const int n = smp_detect(s, f, ch, rate, all, g_sl_sens / 100.f < .5f ? .5f : g_sl_sens / 100.f, SLICE_MOST, at), bars = sl_bars((double)all / rate); if (n < 4) { ui_toast("Too few attacks for a groove"); return; }
    double off[16] = { 0 }, vel[16] = { 0 }; int k[16] = { 0 }; float top = 1e-6f; at[n] = all;
    for (int i = 0; i < n; i++) {
        const double tick = (at[i] + (i ? rate / 700.0 : 0)) / all * bars * BAR_TICKS; const int st = (int)lround(tick / STEP_TICKS), q = st & 15; const uint32_t e = at[i] + (uint32_t)rate / 12; const float v = sl_peak(s, f, ch, at[i], e < at[i + 1] ? e : at[i + 1]);
        off[q] += tick - st * STEP_TICKS; vel[q] += v; k[q]++; if (v > top) top = v;
    }
    double mo[2] = { 0 }; int mk[2] = { 0 }; for (int q = 0; q < 16; q++) if (k[q]) { off[q] /= k[q]; vel[q] /= k[q]; mo[q & 1] += off[q]; mk[q & 1]++; }
    for (int q = 0; q < 16; q++) { g_groove.at[q] = (float)(k[q] ? off[q] : mk[q & 1] ? mo[q & 1] / mk[q & 1] : 0); g_groove.vel[q] = k[q] ? (uint8_t)clampi((int)(127 * sqrt(vel[q] / top) + .5), 20, 127) : 0; }
    g_groove.on = 1; library_save(); ui_toast("Groove taken from %d attacks over %d bar%s", n, bars, bars > 1 ? "s" : "");
}
static void sl_apply(void) {
    int32_t t0, t1; int done = 0, notes = 0; if (!g_groove.on) { ui_toast("No groove yet: TAKE GROOVE first"); return; }
    if (!rn_clips(&t0, &t1)) { ui_toast("No clip: put the cursor on one, or mark some (A + R1)"); return; }
    float mean = 0; int k = 0; for (int q = 0; q < 16; q++) if (g_groove.vel[q]) { mean += g_groove.vel[q]; k++; } mean = k ? mean / k : 1;
    for (int i = 0; i < g_song.clip_top; i++) if (g_rn_mask[i] && g_song.clip[i].kind == CLIP_MIDI && g_song.clip[i].nnotes) {
        Clip *c = &g_song.clip[i]; if (!done++) undo_named(0, "Apply groove"); song_lock();
        for (int j = 0; j < c->nnotes; j++) {
            Note *n = &c->notes[j]; const int st = (n->t + STEP_TICKS / 2) / STEP_TICKS, song = (st * STEP_TICKS - c->region_start + c->start) / STEP_TICKS, q = (song % 16 + 16) % 16;
            n->micro = (int8_t)clampi((int)lround(g_sl_amount / 100.0 * (st * STEP_TICKS + g_groove.at[q] - n->t)), -MICRO_LIMIT, MICRO_LIMIT);
            if (g_groove.vel[q]) n->vel = (uint8_t)clampi((int)lround(n->vel * (1 + g_sl_amount / 100.0 * (g_groove.vel[q] / mean - 1))), 1, 127);
            notes++;
        }
        song_unlock();
    }
    if (done) ui_toast("Groove on %d notes in %d clip%s", notes, done, done > 1 ? "s" : ""); else ui_toast("No notes in there: a groove moves MIDI notes");
}

/* ---- pads ---- */
static int sl_kit(const char *label) {                    /* the kit channel to fill, a new one if there is none. Opens the undo step */
    int t = rn_kit(); if (t < 0 && g_song.track_count >= MAX_TRACKS) { ui_toast("No free channel (%d max)", MAX_TRACKS); return -1; }
    undo_named(0, label); if (t >= 0) return t;
    if ((t = song_add_track()) < 0) return -1;
    song_lock(); track_set_engine(t, ENG_SA, 0); snprintf(g_song.tr[t].name, sizeof g_song.tr[t].name, "KIT"); song_unlock(); return t;
}
static void sl_pad(int t, int pad, int si) { Track *tr = &g_song.tr[t]; song_lock(); tr->sa_slot[tr->preset][pad] = (uint8_t)(si + 1); memset(tr->sa_pp[pad], 0, SA_PP); tr->kitname[0] = 0; song_unlock(); }
static void sl_generate(int all) {
    if (!g_sl_seed) g_sl_seed = (uint32_t)(now_seconds() * 1000) * 2u + 1u;
    g_sl_seed = g_sl_seed * 1664525u + 1013904223u; const int p0 = all ? 0 : g_rn_pad, p1 = all ? SA_PADS : g_rn_pad + 1; int si[SA_PADS], n = 0; sample_hold(-1);
    for (int p = p0; p < p1; p++) {
        float *st = NULL; const int fr = drumgen(g_sl_style, p, g_sl_seed, &st); si[p] = -1; if (!fr) continue;
        char path[1300], what[16]; snprintf(what, sizeof what, "gen-%02d", p + 1); rn_path(path, sizeof path, g_rec_dir, what);
        si[p] = sample_from_render(path, st, fr); free(st); if (si[p] < 0) break; sample_hold(si[p]); n++;
    }
    const int t = n == p1 - p0 ? sl_kit(all ? "Generate kit" : "Generate hit") : -1;
    if (t >= 0) { for (int p = p0; p < p1; p++) sl_pad(t, p, si[p]); g_ui.track = t; g_ui.sa_pad = all ? sa_pad(36) : g_rn_pad; g_ui.sa_bank = g_ui.sa_pad / 8; kits_sync(); audition_sound(t, 110);
                  ui_toast(all ? "%s kit on %s%s  ·  A again: another one" : "%s %s%s  ·  A again: another one", drumgen_style[g_sl_style], all ? g_song.tr[t].name : sa_pad_names[g_rn_pad], ""); }
    sample_hold(-1);
}
/* RECORD TO PADS: everything that comes in, with the song stopped or playing. At the end each hit goes on a pad of its own. */
static void sl_record_end(void) {
    audio_rec_free(0); const int frames = atomic_load(&g_rec_frames); atomic_store(&g_rec_frames, 0); uint32_t at[SLICE_MOST + 1]; int si[SA_PADS], n = 0, got = 0;
    if (frames < g_rate / 20) { ui_toast("Nothing recorded"); return; }
    const float top = sl_peak(g_rec_buf, NULL, 2, 0, (uint32_t)frames); if (top < .004f) { ui_toast("Only silence came in"); return; }
    n = smp_detect(g_rec_buf, NULL, 2, g_rate, (uint32_t)frames, .35f, 48, at); at[n] = (uint32_t)frames; sample_hold(-1);
    for (int i = 0; i < n && got < SA_PADS; i++) {
        uint32_t a = at[i], b = at[i + 1]; if (sl_peak(g_rec_buf, NULL, 2, a, b) < top * .06f) continue;      /* 24 dB under the loudest: noise between the hits */
        while (a < b && abs(g_rec_buf[2 * a]) + abs(g_rec_buf[2 * a + 1]) < top * 650) a++;                   /* to where it starts, less 2 ms */
        a = a > at[i] + (uint32_t)g_rate / 500 ? a - (uint32_t)g_rate / 500 : at[i]; while (b > a + 64 && abs(g_rec_buf[2 * (b - 1)]) + abs(g_rec_buf[2 * (b - 1) + 1]) < top * 130) b--;
        const int fr = (int)(b - a), fade = fr < 400 ? fr / 4 : 100; if (fr < g_rate / 100) continue;
        float *st = malloc(sizeof(float) * 2 * (size_t)fr); if (!st) break;
        for (int k = 0; k < fr; k++) { const float g = .9f / top / 32767 * (fr - k < fade ? (fr - k) / (float)fade : k < 32 ? k / 32.f : 1); st[2 * k] = g_rec_buf[2 * (a + (uint32_t)k)] * g; st[2 * k + 1] = g_rec_buf[2 * (a + (uint32_t)k) + 1] * g; }
        char path[1300], what[16]; snprintf(what, sizeof what, "pad-%02d", got + 1); rn_path(path, sizeof path, g_rec_dir, what); const int s = sample_from_render(path, st, fr); free(st);
        if (s < 0) break;
        sample_hold(s); si[got++] = s;
    }
    const int t = got ? sl_kit("Record to pads") : -1;
    if (t >= 0) { for (int i = 0; i < got; i++) sl_pad(t, (g_rn_pad + i) % SA_PADS, si[i]); g_ui.track = t; g_ui.sa_pad = g_rn_pad; g_ui.sa_bank = g_rn_pad / 8; kits_sync(); ui_toast("%d hit%s on the pads of %s, from %s on", got, got > 1 ? "s" : "", g_song.tr[t].name, sa_pad_names[g_rn_pad]); }
    else if (!got) ui_toast("No hit in the recording");
    sample_hold(-1);
}
static void sl_record(void) {
    if (audio_rec_free(-1)) { sl_record_end(); return; }
    if (g_ui.rec) { ui_toast("Turn REC off first"); return; }
    if (!g_rec_buf) { g_rec_cap = g_rate * 180; g_rec_buf = malloc(sizeof(int16_t) * 2 * (size_t)g_rec_cap); if (!g_rec_buf) { g_rec_cap = 0; ui_toast("Not enough memory to record audio"); return; } }
    if (!g_sl_mix && audio_input_open()) { ui_toast("No audio input on this device: choose THE MIX"); return; }
    atomic_store(&g_rec_frames, 0); audio_rec_free(g_sl_mix ? 2 : 1); ui_toast("Recording: play up to 16 hits, then A to end");
}
static void slice_tick(double t) {
    if (audio_rec_free(-1) && (atomic_load(&g_rec_frames) > g_rate * 60 || g_ui.overlay != OV_SETTINGS || g_ui.set_page != SET_SLICE)) sl_record_end();        /* a minute, or the page is gone */
    if (g_sl_find_at && t >= g_sl_find_at) { g_sl_find_at = 0; if (sl_ready()) sl_find(1); }
}

/* ---- the page ---- */
static void sl_name_start(void) {
    const Track *tr = &g_song.tr[g_ui.track]; const int kit = track_kit(tr); char b[32]; int at = 0;
    if (!kit && !sl_ready()) { ui_toast("Pick a SAMPLER channel or a drum kit"); return; }
    const char *s = kit ? tr->kitname[0] ? tr->kitname : tr->name : plg_track_name(tr); for (; *s && *s != '/' && at < 23; s++) { const int c = toupper((unsigned char)*s); if (strchr(alphabet, c)) b[at++] = (char)c; }
    while (at && b[at - 1] == ' ') at--; b[at] = 0;
    if (!kit) { const int i = sounds_find(b); if (i >= 0 && !sounds_get(i)->mine) snprintf(b + at, sizeof b - (size_t)at, " MINE"); }
    memset(draft, 0, sizeof draft); snprintf(draft, sizeof draft, "%s", b[0] ? b : kit ? "MY KIT" : "MY SOUND"); name_cursor = 0; confirm_replace = 0;
}
static void sl_name(int a) {
    if (a != ACT_OK) { confirm_replace = 0; name_step(a); return; }
    const Track *tr = &g_song.tr[g_ui.track]; const int kit = track_kit(tr); char n[32]; snprintf(n, sizeof n, "%s", draft + strspn(draft, " ")); size_t l = strlen(n); while (l && n[l - 1] == ' ') n[--l] = 0;
    if (!l) { ui_toast("Choose a name"); return; }
    const int is = kit ? library_kit_find(n) >= 0 : sounds_find(n) >= 0; if (is && !kit && !sounds_get(sounds_find(n))->mine) { ui_toast("%s is a sound of the library: choose another name", n); return; }
    if (is && !confirm_replace) { confirm_replace = 1; ui_toast("Press A again to replace %s", n); return; }
    const int ok = kit ? library_kit_save(n, tr) : sounds_save(n, tr); name_cursor = -1; confirm_replace = 0;
    if (ok != 1) { ui_toast("Could not save %s (card full?)", n); return; }
    ui_toast("%s is in PRESETS > %s", n, kit ? "SAMPLE4ALL > MY KITS" : "SAMPLER > MY SOUNDS");
}
int slice_naming(void) { return name_cursor >= 0 && g_ui.set_page == SET_SLICE; }
static const char *slice_row(int i, int *hdr) {
    static char b[200]; const int t = g_ui.track, ready = sl_ready(), ci = ready ? -1 : sl_clip(); const Track *tr = &g_song.tr[t]; const SmpCuts *k = ready && smp_slices(tr) ? smp_track_cuts(tr) : NULL; char nn[24]; (void)hdr;
    const int n = k ? k->n : 0, sel = n ? clampi(g_ui.sa_pad, 0, n - 1) : 0, kit = rn_kit(); static const char *NN[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    switch (i) {
    case SL_SOURCE: if (ready) snprintf(b, sizeof b, "SOUND   %s on %s%s", plg_track_name(tr), tr->name, tr->nslice ? "" : n ? "  (cut by its CUT setting)" : ""); else if (ci >= 0) snprintf(b, sizeof b, "SOUND   the audio clip %s: A slices it on a new channel", g_samples[g_song.clip[ci].sample].name); else snprintf(b, sizeof b, "SOUND   none: pick a SAMPLER channel or an audio clip"); break;
    case SL_FIND: snprintf(b, sizeof b, "FIND SLICES  < %s >   %s", g_sl_grid ? "GRID" : "ATTACKS", n ? (snprintf(nn, sizeof nn, "%d now", n), nn) : "A cuts"); break;
    case SL_SENS: if (g_sl_grid) snprintf(b, sizeof b, "SENSITIVITY   only for ATTACKS"); else snprintf(b, sizeof b, "SENSITIVITY  < %d%% >", g_sl_sens); break;
    case SL_MOST: snprintf(b, sizeof b, g_sl_grid ? "SLICES  < %d >" : "SLICES  < up to %d >", SL_COUNTS[g_sl_most]); break;
    case SL_PICK: if (n) { const int q = SMP_ROOT_SLICE + sel; snprintf(b, sizeof b, "SLICE  < %d of %d >   note %s%d   A plays it", sel + 1, n, NN[q % 12], q / 12 - 1); } else snprintf(b, sizeof b, "SLICE   none yet"); break;
    case SL_START: snprintf(b, sizeof b, "MOVE ITS START  < >"); break;
    case SL_SPLIT: snprintf(b, sizeof b, "SPLIT IT   at its next attack, else in the middle"); break;
    case SL_MERGE: snprintf(b, sizeof b, "MERGE WITH THE NEXT"); break;
    case SL_PATTERN: snprintf(b, sizeof b, "TO PATTERN  < %s >   a clip that plays them", g_sl_tight ? "ON THE GRID" : "AS PLAYED"); break;
    case SL_GROOVE: snprintf(b, sizeof b, "TAKE GROOVE   timing and loudness%s", g_groove.on ? "  (one is kept)" : ""); break;
    case SL_APPLY: snprintf(b, sizeof b, "APPLY GROOVE  < %d%% >   to the clips marked", g_sl_amount); break;
    case SL_REC: if (audio_rec_free(-1)) snprintf(b, sizeof b, "RECORDING  %.1f s   A ends it", (double)atomic_load(&g_rec_frames) / g_rate); else snprintf(b, sizeof b, "RECORD TO PADS  < %s >   one hit a pad, from %s", g_sl_mix ? "THE MIX" : "AUDIO INPUT", sa_pad_names[g_rn_pad]); break;
    case SL_HIT: snprintf(b, sizeof b, "GENERATE HIT  < %s >   of %s", sa_pad_names[g_rn_pad], kit >= 0 ? g_song.tr[kit].name : "a new kit"); break;
    case SL_KIT: snprintf(b, sizeof b, "GENERATE KIT  < %s >   all 16 pads", drumgen_style[g_sl_style]); break;
    case SL_SAVE:
        if (name_cursor >= 0) snprintf(b, sizeof b, "%.*s[%c]%s   UP/DOWN letter   <> move   A save   B cancel", name_cursor, draft, draft[name_cursor], draft + name_cursor + 1);
        else if (track_kit(tr)) snprintf(b, sizeof b, "SAVE KIT   %s, into MY KITS", tr->name); else if (ready) snprintf(b, sizeof b, "SAVE SOUND   %s, into MY SOUNDS", tr->name); else snprintf(b, sizeof b, "SAVE   a SAMPLER sound or a drum kit");
        break;
    }
    return b;
}
static void slice_action(int a, int r, int d) {
    const int t = g_ui.track;
    if (a == ACT_BACK && audio_rec_free(-1)) { audio_rec_free(0); atomic_store(&g_rec_frames, 0); ui_toast("Recording thrown away"); return; }
    if (a == ACT_BACK || a == ACT_ALT) { g_ui.overlay = OV_NONE; return; }
    if (a == ACT_MENU) { audition_sound(t, 104); return; }
    if (d) switch (r) {
    case SL_FIND: g_sl_grid ^= 1; if (smp_slices(&g_song.tr[t])) g_sl_find_at = now_seconds() + .2; return;
    case SL_SENS: if (g_sl_grid) return; g_sl_sens = clampi(g_sl_sens + 5 * d, 0, 100); if (smp_slices(&g_song.tr[t])) g_sl_find_at = now_seconds() + .2; return;      /* when the button rests */
    case SL_MOST: g_sl_most = clampi(g_sl_most + d, 0, 3); if (smp_slices(&g_song.tr[t])) g_sl_find_at = now_seconds() + .2; return;
    case SL_PICK: if (sl_ready() && smp_slices(&g_song.tr[t])) smp_pick_slice(t, g_ui.sa_pad + d); return;
    case SL_START: if (sl_ready()) sl_move(t, d); return;
    case SL_PATTERN: g_sl_tight ^= 1; return;
    case SL_APPLY: g_sl_amount = clampi(g_sl_amount + 10 * d, 0, 100); return;
    case SL_REC: if (!audio_rec_free(-1)) g_sl_mix ^= 1; return;
    case SL_HIT: g_rn_pad = (g_rn_pad + d + SA_PADS) % SA_PADS; return;
    case SL_KIT: g_sl_style = (g_sl_style + d + GEN_STYLES) % GEN_STYLES; return;
    default: return;
    }
    if (a != ACT_OK) return;
    switch (r) {
    case SL_SOURCE: if (sl_ready()) audition_sound(t, 104); else if (sl_channel()) sl_find(0); break;
    case SL_FIND: case SL_SENS: case SL_MOST: if (sl_channel()) sl_find(0); break;
    case SL_PICK: if (sl_ready()) audition_sound(t, 104); break;
    case SL_SPLIT: if (sl_channel()) sl_split(g_ui.track); break;
    case SL_MERGE: if (sl_channel()) sl_merge(g_ui.track); break;
    case SL_PATTERN: if (sl_channel()) { if (!smp_slices(&g_song.tr[g_ui.track])) sl_find(1); sl_pattern(g_ui.track); } break;
    case SL_GROOVE: if (sl_channel()) sl_groove(g_ui.track); break;
    case SL_APPLY: sl_apply(); break;
    case SL_REC: sl_record(); break;
    case SL_HIT: sl_generate(0); break;
    case SL_KIT: sl_generate(1); break;
    case SL_SAVE: sl_name_start(); break;
    }
}
