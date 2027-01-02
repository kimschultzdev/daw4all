/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- channel / master automation lanes (Envelope) --------------------------------------- */
static const char *MENV_NAME[NMENV] = { "VOLUME", "FX A RETURN", "FX B RETURN" };
static Envelope *env_of(int t) { return t < 0 ? &g_song.menv : &g_song.tr[t].env; }
static const char *env_param_name(int t) {
    const Envelope *e = env_of(t);
    return t < 0 ? MENV_NAME[e->param < NMENV ? e->param : 0] : track_param(t, e->param);
}
static int env_find(const Envelope *e, int32_t t) { for (int i = 0; i < e->n; i++) if (e->pt[i].t == t) return i; return -1; }
static int env_put(Envelope *e, int32_t t, int v) {          /* set or insert; -1 = full. Song lock held. */
    v = clampi(v, 0, 127);
    int i = env_find(e, t);
    if (i >= 0) { e->pt[i].v = (uint8_t)v; return i; }
    if (e->n >= ENV_POINTS) return -1;
    for (i = e->n; i > 0 && e->pt[i - 1].t > t; i--) e->pt[i] = e->pt[i - 1];
    e->pt[i] = (EnvPoint){ t, (uint8_t)v }; e->n++;
    return i;
}
static void env_del(Envelope *e, int i) { if (i < 0 || i >= e->n) return; memmove(&e->pt[i], &e->pt[i + 1], sizeof(EnvPoint) * (e->n - i - 1)); e->n--; }
static void env_erase(Envelope *e, int32_t t0, int32_t t1) {   /* t0 <= t < t1 */
    int w = 0;
    for (int i = 0; i < e->n; i++) if (e->pt[i].t < t0 || e->pt[i].t >= t1) e->pt[w++] = e->pt[i];
    e->n = (uint8_t)w;
}
static int env_base(int t) {                                  /* the value with no automation */
    const Envelope *e = env_of(t);
    if (t >= 0) return g_song.tr[t].p[e->param < NPARAMS ? e->param : 0];
    return e->param == MENV_RET_A ? g_song.ret_a : e->param == MENV_RET_B ? g_song.ret_b : g_song.master_vol;
}
static int env_at(int t, int32_t tick) { float v = env_value(env_of(t), tick); return v < 0 ? env_base(t) : (int)(v + 0.5f); }

static void env_open(int t) {
    g_ui.arr_env = 1; g_ui.arr_chan = 0; g_ui.env_track = t;
    g_ui.env_pos = g_ui.bar * BAR_TICKS;
    Envelope *e = env_of(t);
    if (!e->n && t >= 0 && e->param == 0) { song_lock(); e->param = P_VOL; song_unlock(); }   /* a useful first target */
    ui_toast("AUTOMATION  %s: %s  \xC2\xB7  A point \xC2\xB7 hold A + up/down value \xC2\xB7 X parameter \xC2\xB7 Y done",
             t < 0 ? "MASTER" : g_song.tr[t].name, env_param_name(t));
}
static void env_action(int a) {
    int t = g_ui.env_track, held = ok_held();
    Envelope *e = env_of(t);
    int32_t pos = g_ui.env_pos;
    int at = env_find(e, pos);
    switch (a) {
    case ACT_MENU: g_ui.arr_env = 0; if (t >= 0) g_ui.track = t; ui_toast("Automation done"); return;
    case ACT_UP: case ACT_DOWN: {
        int d = a == ACT_UP ? 1 : -1;
        if (held) {                                          /* the point's value; a new point if none */
            undo_push(980);
            song_lock();
            int v = at >= 0 ? e->pt[at].v : env_at(t, pos);
            if (env_put(e, pos, v + d * 4) < 0) { song_unlock(); ui_toast("A lane holds %d points", ENV_POINTS); return; }
            song_unlock();
            return;
        }
        int nt = clampi(t + (a == ACT_DOWN ? 1 : -1), -1, g_song.track_count - 1);   /* up from the first: MASTER */
        if (nt != t) { g_ui.env_track = nt; if (nt >= 0) g_ui.track = nt; ui_toast("%s: %s", nt < 0 ? "MASTER" : g_song.tr[nt].name, env_param_name(nt)); }
        return;
    }
    case ACT_LEFT: case ACT_RIGHT: {
        int d = a == ACT_RIGHT ? 1 : -1;
        if (held && at >= 0) {                               /* move the point by a 1/16, not past its neighbours */
            int32_t np = pos + d * STEP_TICKS;
            if (np < 0 || (at > 0 && np <= e->pt[at - 1].t) || (at < e->n - 1 && np >= e->pt[at + 1].t)) return;
            undo_push(981); song_lock(); e->pt[at].t = np; song_unlock();
            g_ui.env_pos = np;
        } else {
            int32_t np = (int32_t)(floor((double)pos / TPB) + d) * TPB;   /* beat by beat */
            g_ui.env_pos = np < 0 ? 0 : np;
            g_ui.bar = g_ui.env_pos / BAR_TICKS;
        }
        return;
    }
    case ACT_OK:
        if (at >= 0) { ui_toast("%s %d at %d.%d", env_param_name(t), e->pt[at].v, pos / BAR_TICKS + 1, pos % BAR_TICKS / TPB + 1); return; }
        undo_push(0); song_lock(); int r = env_put(e, pos, env_at(t, pos)); song_unlock();
        if (r < 0) ui_toast("A lane holds %d points", ENV_POINTS);
        return;
    case ACT_BACK:
        if (at >= 0) { undo_push(0); song_lock(); env_del(e, at); song_unlock(); }
        else ui_toast("No point here  \xC2\xB7  Y closes AUTOMATION");
        return;
    case ACT_DELETE:
        if (e->n) { undo_push(0); song_lock(); e->n = 0; song_unlock(); ui_toast("%s lane cleared", t < 0 ? "MASTER" : g_song.tr[t].name); }
        return;
    case ACT_ALT: {                                          /* X: next parameter (hold A: previous) */
        int d = held ? -1 : 1, np = e->param;
        if (t < 0) np = (np + d + NMENV) % NMENV;
        else np = (np + d + NPARAMS) % NPARAMS;
        undo_push(982); song_lock(); e->param = (uint8_t)np; song_unlock();
        ui_toast("%s lane: %s%s", t < 0 ? "MASTER" : g_song.tr[t].name, env_param_name(t), e->n ? "  (points kept)" : "");
        return;
    }
    default: return;
    }
}

/* ---- linked clips ------------------------------------------------------------------------
 * Copies in one link group share their notes and automation lanes. Whatever changed one of
 * them (editor, recording, REPLACE, undo) is copied to the others once a frame: the member
 * whose content no longer matches what was last seen is the source. */
static uint32_t g_link_seen[MAX_CLIPS];
static uint32_t clip_content_hash(const Clip *c) {
    uint64_t h = 1469598103934665603ull, w;                    /* eight bytes at a time: this runs every frame */
    const uint8_t *p = (const uint8_t *)c->notes; size_t n = sizeof(Note) * c->nnotes, i = 0;
    for (; i + 8 <= n; i += 8) { memcpy(&w, p + i, 8); h = (h ^ w) * 1099511628211ull; h ^= h >> 32; }
    for (; i < n; i++) h = (h ^ p[i]) * 1099511628211ull;
    h = (h ^ c->nnotes) * 1099511628211ull;
    p = (const uint8_t *)c->lane_param;
    n = sizeof c->lane_param + sizeof c->lane;                 /* lane follows lane_param */
    for (i = 0; i + 8 <= n; i += 8) { memcpy(&w, p + i, 8); h = (h ^ w) * 1099511628211ull; h ^= h >> 32; }
    for (; i < n; i++) h = (h ^ p[i]) * 1099511628211ull;
    h ^= h >> 32;
    return (uint32_t)h ? (uint32_t)h : 1;
}
static int link_new_id(void) {
    uint8_t used[256] = { 0 };
    for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used) used[g_song.clip[i].link] = 1;
    for (int g = 1; g < 256; g++) if (!used[g]) return g;
    return 0;
}
static void links_sync(void) {
    uint8_t done[256] = { 0 };
    for (int i = 0; i < g_song.clip_top; i++) {
        Clip *c = &g_song.clip[i];
        if (!c->used || !c->link || done[c->link]) continue;
        int g = c->link, mem[MAX_CLIPS], nm = 0, ice = 0, src = -1, same = 1;
        uint32_t h[MAX_CLIPS];
        done[g] = 1;
        for (int j = i; j < g_song.clip_top; j++) {
            const Clip *d = &g_song.clip[j];
            if (!d->used || d->link != g) continue;
            if (d->frozen) { ice++; continue; }           /* keeps its place in the group; catches up when it is unfrozen */
            if (d->kind != CLIP_MIDI) { song_lock(); g_song.clip[j].link = 0; song_unlock(); continue; }
            h[nm] = clip_content_hash(d);
            if (nm && h[nm] != h[0]) same = 0;
            mem[nm++] = j;
        }
        if (nm < 2) { if (nm == 1 && !ice) { song_lock(); g_song.clip[mem[0]].link = 0; song_unlock(); } continue; }   /* the last of its group */
        if (same) { for (int k = 0; k < nm; k++) g_link_seen[mem[k]] = h[k]; continue; }
        for (int k = 0; k < nm; k++) if (h[k] != g_link_seen[mem[k]] && (src < 0 || mem[k] == g_ui.clip)) src = k;
        if (src < 0) src = 0;
        const Clip *s = &g_song.clip[mem[src]];
        song_lock();
        for (int k = 0; k < nm; k++) {
            if (k == src) continue;
            Clip *d = &g_song.clip[mem[k]];
            d->nnotes = s->nnotes;
            memcpy(d->notes, s->notes, sizeof(Note) * s->nnotes);
            d->source_len = s->source_len;                 /* each copy keeps its own PLAY WINDOW */
            d->source_len = clip_source_end(d);
            memcpy(d->lane_param, s->lane_param, sizeof d->lane_param);
            memcpy(d->lane, s->lane, sizeof d->lane);
        }
        song_unlock();
        for (int k = 0; k < nm; k++) g_link_seen[mem[k]] = h[src];
        g_ui.dirty = 1;
    }
}

/* stick moves recorded where the channel has no clip go into its automation lane */
static double g_env_rec_last = -1, g_env_rec_first = -1;
static void rec_env_sticks(int t, double tick) {
    Track *tr = &g_song.tr[t];
    int k = -1, val = 0;
    for (int m = 0; m < tr->nmod && k < 0; m++) {
        const ModSlot *ms = &tr->mod[m];
        if (!ms->amount || ms->src < MOD_LX || ms->src > MOD_RY || ms->dst >= NPARAMS) continue;
        int axis = ms->src - MOD_LX, v = atomic_load(&g_play.stick[axis]);
        if (axis == 1 || axis == 3) v = -v;
        if (v > -60 && v < 60) continue;
        k = ms->dst; val = clampi(tr->p[k] + v * ms->amount / 1000, 0, 127);
    }
    for (int a = 0; a < NLANES && k < 0; a++) {
        int v = stick_channel(a);
        if ((v > -60 && v < 60) || tr->stick_p[a] >= NPARAMS) continue;
        k = tr->stick_p[a]; val = clampi(tr->p[k] + v * 64 / 1000, 0, 127);
    }
    if (k < 0) { g_env_rec_last = g_env_rec_first = -1; return; }
    Envelope *e = &tr->env;
    if (e->n && e->param != k) return;                       /* the lane drives something else */
    int32_t tk = (int32_t)tick;
    int li = g_env_rec_last >= 0 ? env_find(e, (int32_t)g_env_rec_last) : -1;
    if (g_env_rec_last >= 0 && tk >= g_env_rec_last && li >= 0 &&
        tk - g_env_rec_last < STEP_TICKS && abs(val - e->pt[li].v) <= 8) return;   /* at most one point per 1/16 unless it jumps */
    undo_push(710);
    song_lock();
    e->param = (uint8_t)k;
    if (g_env_rec_last < 0 || g_env_rec_last > tk) { g_env_rec_first = tk; li = -1; }   /* a new pass (start, loop wrap) */
    if (li >= 0 && g_env_rec_last < tk) env_erase(e, (int32_t)g_env_rec_last + 1, tk + 1);   /* this pass replaces */
    /* on the line through this pass's last two points: slide the last one instead of adding */
    int i = li >= 0 ? env_find(e, (int32_t)g_env_rec_last) : -1, slid = 0;
    if (i >= 1 && e->pt[i - 1].t >= g_env_rec_first && e->pt[i].t < tk && (i == e->n - 1 || e->pt[i + 1].t > tk)) {
        const EnvPoint *p0 = &e->pt[i - 1], *p1 = &e->pt[i];
        double pred = p0->v + (p1->v - p0->v) * (double)(tk - p0->t) / (p1->t - p0->t);
        if (fabs(pred - val) <= 1.0) { e->pt[i].t = tk; e->pt[i].v = (uint8_t)val; slid = 1; }
    }
    if (!slid && env_put(e, tk, val) < 0) { song_unlock(); return; }   /* full: stop adding */
    song_unlock();
    g_env_rec_last = tk;
}
