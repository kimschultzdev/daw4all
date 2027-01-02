/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- settings > RENDER (1.4.1): clips or the loop range become audio ------------------------
 * FREEZE and BOUNCE IN PLACE take a channel's sound before its EQ, compressor, fader and sends, because
 * the result plays through that same strip again. The others take the mix, as you hear it. */
enum { RN_SOURCE, RN_WAV, RN_SAMPLER, RN_PAD, RN_BOUNCE, RN_FREEZE, RN_UNDUB, RN_ABOUT1, RN_ABOUT2, RN_ABOUT3, NRENDER };
static int g_rn_loop, g_rn_pad;             /* source: 0 = clips, 1 = the loop range; the pad TO DRUM PAD fills */
static uint8_t g_rn_mask[MAX_CLIPS];

/* the marked clips, else the one under the cursor; the time they cover */
static int rn_clips(int32_t *t0, int32_t *t1) {
    int n = 0;
    memset(g_rn_mask, 0, sizeof g_rn_mask);
    for (int i = 0; i < g_song.clip_top; i++) if (g_ui.arr_group[i] && g_song.clip[i].used) { g_rn_mask[i] = 1; n++; }
    if (!n) {
        int ci = g_ui.tab == TAB_ARRANGE ? g_ui.arr_sel_clip >= 0 ? g_ui.arr_sel_clip : clip_at(g_ui.track, arr_tick()) : g_ui.clip;
        if (ci >= 0 && ci < MAX_CLIPS && g_song.clip[ci].used) { g_rn_mask[ci] = 1; n = 1; }
    }
    *t0 = INT32_MAX; *t1 = 0;
    for (int i = 0; i < g_song.clip_top; i++) if (g_rn_mask[i]) {
        const Clip *c = &g_song.clip[i];
        if (c->start < *t0) *t0 = c->start;
        if (c->start + c->len > *t1) *t1 = c->start + c->len;
    }
    return n;
}
static int rn_kit(void) {                    /* the channel TO DRUM PAD fills: this one, else the first kit, else none */
    if (track_kit(&g_song.tr[g_ui.track])) return g_ui.track;
    for (int t = 0; t < g_song.track_count; t++) if (track_kit(&g_song.tr[t])) return t;
    return -1;
}
static const char *render_row(int i, int *hdr) {
    static char b[200];
    int32_t t0, t1; int n = rn_clips(&t0, &t1), frozen = 0, dubs = 0, one = -1;
    for (int k = 0; k < g_song.clip_top; k++) if (g_rn_mask[k]) { frozen += g_song.clip[k].frozen != 0; dubs += g_song.clip[k].ndub; one = k; }
    switch (i) {
    case RN_SOURCE:
        if (g_rn_loop) snprintf(b, sizeof b, "SOURCE  < LOOP RANGE >   bars %d-%d, all channels", g_song.loop_start / BAR_TICKS + 1, (g_song.loop_start + g_song.loop_len + BAR_TICKS - 1) / BAR_TICKS);
        else if (!n) snprintf(b, sizeof b, "SOURCE  < CLIPS >   none: put the cursor on one, or mark some (A + R1)");
        else if (n > 1) snprintf(b, sizeof b, "SOURCE  < CLIPS >   %d marked", n);
        else snprintf(b, sizeof b, "SOURCE  < CLIPS >   %s, bar %d", g_song.tr[g_song.clip[one].track].name, t0 / BAR_TICKS + 1);
        break;
    case RN_WAV: snprintf(b, sizeof b, "EXPORT AS WAV   (renders/)"); break;
    case RN_SAMPLER: snprintf(b, sizeof b, "TO SAMPLER   on a new channel, original pitch at C4"); break;
    case RN_PAD: { int k = rn_kit(); snprintf(b, sizeof b, "TO DRUM PAD  < %s >   of %s", sa_pad_names[g_rn_pad], k >= 0 ? g_song.tr[k].name : "a new kit channel"); break; }
    case RN_BOUNCE: snprintf(b, sizeof b, "BOUNCE IN PLACE   the clip becomes audio"); break;
    case RN_FREEZE: snprintf(b, sizeof b, n && frozen == n ? "UNFREEZE   play the notes again" : "FREEZE   play audio, keep the notes"); break;
    case RN_UNDUB: if (dubs) snprintf(b, sizeof b, "REMOVE LAST OVERDUB   %d on this clip", dubs); else snprintf(b, sizeof b, "REMOVE LAST OVERDUB   none here"); break;
    case RN_ABOUT1: snprintf(b, sizeof b, "FREEZE saves CPU. The channel strip stays live."); *hdr = 1; break;
    case RN_ABOUT2: snprintf(b, sizeof b, "BOUNCE, FREEZE and OVERDUB always work on clips."); *hdr = 1; break;
    case RN_ABOUT3: snprintf(b, sizeof b, "Everything here can be undone: hold SELECT + Y"); *hdr = 1; break;
    }
    return b;
}

static int rn_failed(int err) {
    if (err == -2) ui_toast("Nothing to render: it makes no sound");
    else ui_toast("Cannot render: longer than 3 minutes, or not enough memory");
    return -1;
}
/* rendered audio as an entry of the sample pool */
static int rn_sample(const uint8_t *mask, int32_t t0, int32_t t1, int dry_track, int tail, const char *what) {
    float *st; int frames, err = song_render(mask, t0, t1, dry_track, tail, &st, &frames);
    if (err) return rn_failed(err);
    char p[1300]; rn_path(p, sizeof p, g_rec_dir, what);
    int si = sample_from_render(p, st, frames);
    free(st);
    return si;
}
/* each clip for itself: frozen (keep = 1: the notes stay with it) or turned into an audio clip */
static void rn_clips_to_audio(int keep) {
    int done = 0, vary = 0, todo[MAX_CLIPS], n = 0, same = 0;
    for (int i = 0; i < g_song.clip_top; i++) if (g_rn_mask[i]) {
        const Clip *c = &g_song.clip[i];
        if (keep && c->kind != CLIP_MIDI) same++; else todo[n++] = i;
    }
    if (!n) { ui_toast(same ? "Already audio: nothing to freeze" : "No clip: put the cursor on one"); return; }
    for (int k = 0; k < n; k++) {
        Clip *c = &g_song.clip[todo[k]];
        uint8_t only[MAX_CLIPS] = { 0 }; only[todo[k]] = 1;
        int si = rn_sample(only, c->start, c->start + c->len, c->track, g_rate * 8, keep ? "freeze" : "bounce");
        if (si < 0) { if (n > 1) continue; return; }
        for (int j = 0; j < c->nnotes; j++) if (clip_in_window(c, c->notes[j].t) && (c->notes[j].miss || c->notes[j].condition)) vary = 1;
        if (!done++) undo_named(0, keep ? "Freeze" : "Bounce in place");
        song_lock();
        c->kind = CLIP_AUDIO; c->sample = (int16_t)si; c->ring = c->len; c->ndub = 0;
        c->ed = (AudioEdit){ .end = 1, .stretch = 1 };
        c->frozen = keep ? (int32_t)lround(g_song.bpm * 100) : 0;
        if (!keep) { c->nnotes = 0; c->link = 0; c->source_len = clip_win_end(c); }
        song_unlock();
        audio_clip_render(todo[k]);
    }
    if (done) ui_toast("%d clip%s %s%s", done, done > 1 ? "s" : "", keep ? "frozen" : "bounced", vary ? "  ·  CHANCE and WHEN are fixed as in the first pass" : "");
}
static void rn_thaw(void) {
    int n = 0;
    undo_named(0, "Unfreeze");
    for (int i = 0; i < g_song.clip_top; i++) if (g_rn_mask[i]) n += clip_thaw(i);
    ui_toast("%d clip%s unfrozen", n, n > 1 ? "s" : "");
}
static void render_action(int a, int r, int d) {
    if (a == ACT_BACK || a == ACT_ALT || a == ACT_MENU) { g_ui.overlay = OV_NONE; return; }
    if (r == RN_SOURCE && (d || a == ACT_OK)) { g_rn_loop ^= 1; return; }
    if (r == RN_PAD && d) { g_rn_pad = (g_rn_pad + d + SA_PADS) % SA_PADS; return; }
    if (a != ACT_OK || r > RN_UNDUB) return;
    int32_t t0, t1; int n = rn_clips(&t0, &t1);
    if (r == RN_UNDUB) {
        int k = -1;
        for (int i = 0; i < g_song.clip_top; i++) if (g_rn_mask[i] && g_song.clip[i].ndub) k = i;
        if (k < 0) { ui_toast("No overdub on this clip"); return; }
        undo_named(0, "Remove overdub");
        song_lock(); g_song.clip[k].ndub--; song_unlock();
        audio_clip_render(k);
        ui_toast("Last overdub removed, %d left", g_song.clip[k].ndub);
        return;
    }
    const int loop = g_rn_loop && r < RN_BOUNCE;
    if (loop) { t0 = g_song.loop_start; t1 = t0 + g_song.loop_len; }
    if (!loop && !n) { ui_toast("No clip: put the cursor on one, or mark some (A + R1)"); return; }
    if ((r == RN_SAMPLER || (r == RN_PAD && rn_kit() < 0)) && g_song.track_count >= MAX_TRACKS) { ui_toast("No free channel (%d max)", MAX_TRACKS); return; }
    if (r == RN_FREEZE) {
        int all = 1;
        for (int i = 0; i < g_song.clip_top; i++) if (g_rn_mask[i] && !g_song.clip[i].frozen) all = 0;
        if (all) { rn_thaw(); return; }
    }
    const double at = play_tick();
    cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 });
    const uint8_t *mask = loop ? NULL : g_rn_mask;
    const int tail = loop ? 0 : g_rate * 8;                 /* a loop has to go round: exactly its length */
    if (r == RN_BOUNCE || r == RN_FREEZE) rn_clips_to_audio(r == RN_FREEZE);
    else if (r == RN_WAV) {
        char p[1300]; mkdir(g_renders_dir, 0755); rn_path(p, sizeof p, g_renders_dir, loop ? "range" : "clips");
        int ok = export_region(p, mask, t0, t1, loop ? 0 : g_rate * 2) == 0;
        if (!ok) remove(p);
        ui_toast(ok ? "Exported renders/%s" : "Export failed (card full?)", strrchr(p, '/') + 1);
    } else {
        int si = rn_sample(mask, t0, t1, -1, tail, "resample"), t = r == RN_PAD ? rn_kit() : -1;
        if (si >= 0) {
            undo_named(0, r == RN_PAD ? "Bounce to pad" : "Bounce to SAMPLER");      /* before the new channel: one undo takes both back */
            if (t < 0) {
                t = song_add_track();
                Track nt = g_song.tr[t];
                if (r == RN_SAMPLER) { smp_apply(&nt, SMP_FILES + si); snprintf(nt.name, sizeof nt.name, "RESAMPLE"); }
                song_lock();
                if (r == RN_SAMPLER) g_song.tr[t] = nt; else { track_set_engine(t, ENG_SA, 0); snprintf(g_song.tr[t].name, sizeof nt.name, "KIT"); }
                song_unlock();
            }
            if (r == RN_PAD) {
                Track *tr = &g_song.tr[t];
                song_lock(); tr->sa_slot[tr->preset][g_rn_pad] = (uint8_t)(si + 1); song_unlock();
                g_ui.sa_pad = g_rn_pad; g_ui.sa_bank = g_rn_pad / 8;
            }
            kits_sync(); sounds_sync(0);
            g_ui.track = t;
            ui_toast(r == RN_PAD ? "On pad %s of %s" : "%sOn %s: C4 plays it at its own pitch", r == RN_PAD ? sa_pad_names[g_rn_pad] : "", g_song.tr[t].name);
        }
    }
    cmd_send((Cmd){ CMD_LOCATE, 0, 0, 0, at });
    g_ui.dirty = 1;
}
/* A frozen clip is as long as it was at its tempo. At another tempo it plays its notes. */
static void freeze_tick(void) {
    const int32_t bpm = (int32_t)lround(g_song.bpm * 100);
    int n = 0;
    for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].frozen && g_song.clip[i].frozen != bpm) n += clip_thaw(i);
    if (n) ui_toast("Tempo changed: %d clip%s unfrozen", n, n > 1 ? "s" : "");
}
