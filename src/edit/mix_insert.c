/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Included from mix.c. Browsing a recipe does not touch the song. */
int ins_preset, ins_listen = -1;
const char *const ins_names[] = { "Flat", "Drum punch", "Bass edge", "Presence", "Soft parallel", "User A", "User B" };
static const InsertPreset ins_recipes[INS_FACTORY] = {
    { {{0,127,0,0,32,64,42,72,64,42,107,64,42}}, 0 },
    { {{1,89,1,37,26,78,48,52,49,61,103,73,36}}, 91 },
    { {{2,108,1,56,29,73,58,49,54,49,76,75,37}}, 46 },
    { {{4,127,1,0,36,50,42,64,58,58,92,78,41}}, 28 },
    { {{3,52,1,68,35,70,49,70,64,42,99,53,30}}, 102 }
};
static const InsertPreset *ins_get(int p) {
    return p < INS_FACTORY ? &ins_recipes[p] : &g_song.ipreset[p-INS_FACTORY];
}
static int ins_find(const Track *tr) {
    for (int p = 0; p < INS_FACTORY+INS_USER; p++) {
        const InsertPreset *a = ins_get(p);
        if ((p < INS_FACTORY || a->used) && !memcmp(&tr->insert, &a->chain, sizeof(Insert)) && tr->p[P_COMP] == a->comp) return p;
    }
    return 0;
}
static void insert_point(Track *tr, int k) {
    if (k < INS_WET || k == INS_MATCH || k >= INS_COUNT) return;
    int tick = (int)(play_tick() / STEP_TICKS + .5) * STEP_TICKS;
    Envelope *e = NULL;
    for (int j = 0; j < INS_LANES; j++) {
        Envelope *lane = &tr->iauto[j];
        if (lane->n && lane->param == k) { e = lane; break; }
        if (!lane->n && !e) e = lane;
    }
    if (!e) { ui_toast("All four insert lanes in use"); return; }
    int i = env_find(e, tick);
    if (i < 0 && e->n >= ENV_POINTS) { ui_toast("Lane full"); return; }
    undo_named(0, i < 0 ? "Add insert point" : "Delete insert point");
    song_lock();
    if (i >= 0) env_del(e, i);
    else {
        e->param = (uint8_t)k;
        env_put(e, tick, k == INS_COMP ? tr->p[P_COMP] : tr->insert.v[k]);
    }
    song_unlock();
}
static void insert_action(int a) {
    if (a == ACT_BACK || (unsigned)g_ui.mix_ch >= g_song.track_count) {
        ins_listen = -1; insert_monitor(-1, -1); g_ui.overlay = OV_NONE; return;
    }
    Track *tr = &g_song.tr[g_ui.mix_ch];
    int k = g_ui.ov_sel - 1, d = (a == ACT_RIGHT) - (a == ACT_LEFT);
    if (a == ACT_MENU && insert_band(k) >= 0) {
        ins_listen = ins_listen < 0 ? insert_band(k) : -1;
        insert_monitor(g_ui.mix_ch, ins_listen); return;
    }
    if (a == ACT_ALT) { insert_point(tr, k); return; }
    if ((a == ACT_ZOOM_OUT || a == ACT_ZOOM_IN) && !playing()) {
        int step = (int)(play_tick() / STEP_TICKS + .5) + (a == ACT_ZOOM_OUT ? -1 : 1);
        double tick = step < 0 ? 0 : (double)step * STEP_TICKS;
        cmd_send((Cmd){ CMD_LOCATE, 0, 0, 0, tick }); atomic_store(&g_play.tick_x1000, (int64_t)(tick * 1000));
        return;
    }
    if (a == ACT_UP || a == ACT_DOWN || a == ACT_NONE) {
        if (a != ACT_NONE) g_ui.ov_sel = (g_ui.ov_sel + (a == ACT_UP ? INS_COUNT : 1)) % (INS_COUNT + 1);
        if (ins_listen >= 0) {
            ins_listen = insert_band(g_ui.ov_sel - 1);
            insert_monitor(g_ui.mix_ch, ins_listen);
        }
    } else if (k < 0) {
        int n = sizeof ins_names / sizeof *ins_names;
        ins_preset = (ins_preset + d + n) % n;
        const InsertPreset *p = ins_get(ins_preset);
        if (a == ACT_MENU && ins_preset >= INS_FACTORY) {
            InsertPreset current = { tr->insert, tr->p[P_COMP], 1 };
            if (!memcmp(p, &current, sizeof current)) return;
            undo_named(0, "Store insert preset"); song_lock();
            g_song.ipreset[ins_preset-INS_FACTORY] = current;
            song_unlock(); ui_toast("Stored %s in this song", ins_names[ins_preset]);
        } else if (a == ACT_OK) {
            if (ins_preset >= INS_FACTORY && !p->used) { ui_toast("Empty slot: Y stores the current chain"); return; }
            if (!memcmp(&tr->insert, &p->chain, sizeof(Insert)) && tr->p[P_COMP] == p->comp) return;
            undo_named(0, "Insert preset"); song_lock();
            tr->insert = p->chain; tr->p[P_COMP] = p->comp;
            song_unlock();
        }
    } else if (k < INS_COUNT && (d || a == ACT_OK)) {
        uint8_t *ref = k == INS_COMP ? &tr->p[P_COMP] : &tr->insert.v[k];
        int max = k == INS_ORDER ? INS_ORDERS - 1 : k == INS_MATCH ? 1 : 127;
        int v = d ? clampi(*ref + d, 0, max) : k == INS_COMP ? 0 : INS_DEFAULT.v[k];
        if (v == *ref) return;
        undo_named(31000 + g_ui.mix_ch * 32 + k, "Insert control");
        song_lock(); *ref = (uint8_t)v; song_unlock();
    }
}
