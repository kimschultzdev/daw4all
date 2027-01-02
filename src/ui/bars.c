/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
/* ---- top bar: tabs + transport -------------------------------------------------- */
static void draw_top(void) {
    int u = g_lay.u, h = g_lay.top_h, W = g_lay.W;
    fill(0, 0, W, h, PANEL);
    hline(0, h - 1, W, LINE);
    /* transport block on the right: play state, position, tempo */
    char pos[32], bpm[32];
    double b = atomic_load(&g_play.tick_x1000) / 1000.0 / TPB;
    int bar = (int)(b / 4) + 1, beat = (int)fmod(b, 4) + 1, six = (int)(fmod(b, 1) * 4) + 1;
    snprintf(pos, sizeof pos, "%03d.%d.%d", bar, beat, six);
    int bx100 = atomic_load(&g_play.bpm_x100);
    snprintf(bpm, sizeof bpm, bx100 % 100 ? "%.2f" : "%.0f", bx100 / 100.0);
    float wpos = text_w(F_BOLD, S_LG, "000.0.0"), wbpm = text_w(F_BOLD, S_LG, "000.00") * 0.8f;
    int right = W - g_lay.pad * 2;
    int bpm_x = right - (int)wbpm - (int)text_w(F_SEMI, S_SM, "BPM") - u / 4;
    text_r(F_SEMI, S_SM, right, vcen(S_SM, 0, h) + u * 0.12f, DIM, "BPM");
    text_r(F_BOLD, S_LG, right - text_w(F_SEMI, S_SM, "BPM") - u / 4, vcen(S_LG, 0, h), TEXT, bpm);
    int pos_x = bpm_x - u / 2 - (int)wpos;
    text(F_BOLD, S_LG, pos_x, vcen(S_LG, 0, h), TEXT, pos);
    /* play / stop icon */
    int ix = pos_x - u - u / 2, iy = h / 2, ir = u * 2 / 5;
    ui_input_add(&g_ui_input, (UiControl){ .rect = { ix - u, 0, u * 2, h }, .id = UI_CTL_PLAY });
    if (atomic_load(&g_play.playing)) tri(ix - ir * 0.8f, iy - ir, ix - ir * 0.8f, iy + ir, ix + ir, iy, PLAYC);
    else fill(ix - ir + 1, iy - ir + 1, ir * 2 - 2, ir * 2 - 2, DIM);
    if (atomic_load(&g_play.metronome)) {
        int mx = ix - u - u / 3;
        tri(mx, iy - ir, mx - ir * 0.7f, iy + ir, mx + ir * 0.7f, iy + ir, alpha(TEXT, 150));
        vline(mx, iy - ir + 2, ir, PANEL);
    }
    if (g_ui.rec) disc(ix - u * 2 - u / 2, iy, ir * 0.8f, RECC);
    {   /* audio CPU load, small, under the tempo: the number to watch on the R36 */
        char cpu[32];
        if (link_enabled()) snprintf(cpu, sizeof cpu, "LINK %d  %d%%", link_peers(), (atomic_load(&g_play.cpu_x10) + 5) / 10);
        else snprintf(cpu, sizeof cpu, "%d%%", (atomic_load(&g_play.cpu_x10) + 5) / 10);
        text_r(F_SEMI, S_SM, right, h - text_h(S_SM), link_enabled() ? PLAYC : FAINT, cpu);
    }
    int tabs_right = ix - u * 3 - u / 2;
    /* tabs on the left: as wide as fits; numbers only when squeezed */
    int x = g_lay.pad;
    int full = 0;
    for (int t = 0; t < NTABS; t++) full += (int)text_w(F_BOLD, S_MD, TAB_NAME[t]) + u;
    int squeeze = x + full + (NTABS - 1) * g_lay.pad > tabs_right;
    for (int t = 0; t < NTABS; t++) {
        char lab[24];
        if (squeeze) snprintf(lab, sizeof lab, t == g_ui.tab ? "%s" : "%.3s", TAB_NAME[t]);
        else snprintf(lab, sizeof lab, "%s", TAB_NAME[t]);
        int w = (int)text_w(F_BOLD, S_MD, lab) + u;
        int on = t == g_ui.tab;
        int ty = g_lay.pad + 1, th = h - 2 * g_lay.pad - 2;
        if (on) rbox(x, ty, w, th, u / 4, PANEL2);
        if (ui_input_hover(&g_ui_input) == UI_CTL_TAB_BASE + t) frame(x, ty, w, th, 1, ACCENT);
        if (on) fill(x + u / 4, ty + th - 2, w - u / 2, 2, ACCENT);
        text_c(F_BOLD, S_MD, x + w / 2.f, vcen(S_MD, ty, th), on ? TEXT : DIM, lab);
        ui_input_add(&g_ui_input, (UiControl){ .rect = { x, ty, w, th }, .id = UI_CTL_TAB_BASE + t });
        x += w + g_lay.pad;
    }
}

/* ---- bottom bar: button hints for the layer held now ---------------------------- */
static const char *SHORT[NACT] = {
    [ACT_UP] = "up", [ACT_DOWN] = "down", [ACT_LEFT] = "left", [ACT_RIGHT] = "right",
    [ACT_OK] = "place", [ACT_BACK] = "erase", [ACT_ALT] = "alt", [ACT_MENU] = "options",
    [ACT_TAB_PREV] = "tab", [ACT_TAB_NEXT] = "tab", [ACT_ZOOM_OUT] = "zoom-", [ACT_ZOOM_IN] = "zoom+",
    [ACT_PLAY_STOP] = "play", [ACT_UNDO] = "undo", [ACT_REDO] = "redo", [ACT_COPY] = "copy",
    [ACT_PASTE] = "paste", [ACT_DUPLICATE] = "duplicate", [ACT_DELETE] = "delete", [ACT_QUANTIZE] = "quantise",
    [ACT_SELECT_MODE] = "loop edit", [ACT_SPLIT] = "split", [ACT_CROP_LOOP] = "crop", [ACT_NUDGE_UP] = "nudge", [ACT_NUDGE_DOWN] = "nudge",
    [ACT_NUDGE_LEFT] = "nudge", [ACT_NUDGE_RIGHT] = "nudge", [ACT_RECORD] = "rec arm", [ACT_LOOP] = "loop",
    [ACT_METRONOME] = "click", [ACT_SAVE] = "save", [ACT_TEMPO_UP] = "tempo", [ACT_TEMPO_DOWN] = "tempo",
    [ACT_REWIND] = "bar", [ACT_FORWARD] = "bar", [ACT_TO_START] = "to start", [ACT_TRACK_PREV] = "track",
    [ACT_TRACK_NEXT] = "track", [ACT_SETTINGS] = "settings", [ACT_TAP_TEMPO] = "tap",
    [ACT_RESET_ZOOM] = "reset", [ACT_ARM] = "arm", [ACT_MUTE] = "mute", [ACT_SOLO] = "solo",
    [ACT_AUDITION] = "listen", [ACT_INSTRUMENT] = "synth", [ACT_PADS] = "pads",
    [ACT_PRESET_PREV] = "prev", [ACT_PRESET_NEXT] = "next", [ACT_PANIC] = "panic",
};
static const char *DAWKEY[B_COUNT] = { "ENTER", "DEL", "X", "Y", "SHIFT TAB", "TAB", "-", "=", "[", "]",
                                       "`", "SPACE", "\xE2\x86\x91", "\xE2\x86\x93", "\xE2\x86\x90", "\xE2\x86\x92", "" };
#ifdef __APPLE__
#define CTLN "CMD"
#else
#define CTLN "CTRL"
#endif
/* the name of a control on what was used last: the pad, the keys as DAW shortcuts, or as pad buttons */
static const char *kbd(const char *pad, const char *daw, const char *old) { return !g_ui.kb_hints ? pad : g_ui_config.keys ? old : daw; }
static const char *KEYNAME[B_COUNT] = { "Z", "X", "S", "A", "Q", "W", "1", "2", "3", "4",
                                        "SHIFT", "ENTER", "\xE2\x86\x91", "\xE2\x86\x93", "\xE2\x86\x90", "\xE2\x86\x92", "TAB" };

static int hint_chip(int x, int y, int h, const char *btn, const char *what, Col c) {
    int u = g_lay.u;
    int bw = (int)text_w(F_BOLD, S_SM, btn) + u / 2;
    if (bw < h) bw = h;
    rbox(x, y, bw, h, u / 5, LINE2);
    text_c(F_BOLD, S_SM, x + bw / 2.f, vcen(S_SM, y, h), TEXT, btn);
    x += bw + u / 5;
    x += (int)text(F_SEMI, S_SM, x, vcen(S_SM, y, h), c, what);
    return x + u / 2 + u / 6;
}

/* d-pad chip with two drawn arrows (the font has no arrow glyphs): axis 0 = up/down, 1 = left/right */

/* SELECT + button on GEN: its name at the cursor's place, NULL where it does nothing */
const char *gen_shortcut(int b) {
    int on = g_song.tr[g_ui.track].gen > 0, in = gen_inside(), steps = in && g_ui.gen_in == GM_STEPS + 1, row = on ? g_ui.gen_row : 0;
    if (!pad_action_for(LAYER_EDIT, b)) return NULL;
    switch (b) {
    case B_A: return steps ? "step on / off" : in ? NULL : row == 0 ? "toggle GEN" : row == 2 ? "toggle trick" : row == 3 ? "edit picture" : NULL;
    case B_B: return in ? "leave picture" : row == 0 && on ? "GEN off" : NULL;
    case B_X: return steps ? "mute track" : NULL;
    case B_Y: return "PRINT";
    case B_L2: return steps ? "16 steps back" : in || !on ? NULL : "turn knob -";
    case B_R2: return steps ? "16 steps on" : in || !on ? NULL : "turn knob +";
    case B_LEFT: case B_RIGHT:
        if (!in && ((row == 1 && b == B_LEFT) || (row == 2 && b == B_RIGHT))) return NULL;   /* the outer columns */
        return steps ? "step" : in ? "setting" : row == 0 ? "engine" : "select";
    case B_UP: return "octave up";
    case B_DOWN: return "octave down";
    }
    return NULL;
}

/* Show actual assignments, including stick clicks which rarely fit in the footer. */
static void draw_shortcuts(void) {
    int l = pad_layer(), u = g_lay.u, p = g_lay.pad;
    /* ARRANGE and ROLL use dedicated SELECT LAYER panels; the footer carries contextual mappings. */
    if (l == LAYER_EDIT && (g_ui.tab == TAB_ARRANGE || g_ui.tab == TAB_ROLL)) return;
    if (!l || g_ui.overlay || g_ui.mat_pick) return;
    int above_hud = l == LAYER_EDIT && g_ui.tab == TAB_ARRANGE;
    const Track *tr = &g_song.tr[g_ui.track];
    const char **bn = !g_ui.kb_hints ? BNAME : g_ui_config.keys ? KEYNAME : DAWKEY;
    int order[] = { B_A,B_B, B_X,B_Y, B_L1,B_R1, B_L2,B_R2, B_L3,B_R3, B_LEFT,B_RIGHT, B_UP,B_DOWN };
    int rows = 7;
    if (l == LAYER_FN && !(g_pad_map[l][B_UP] || g_pad_map[l][B_DOWN] ||
        g_pad_map[l][B_LEFT] || g_pad_map[l][B_RIGHT])) rows = 5;
    if (D4A_CONSOLE && l == LAYER_FN) order[8] = -1;   /* L3 is the key being held */
    if (l == LAYER_EDIT && g_ui.tab == TAB_GEN) {     /* only what works here; the face buttons close up, pairs stay pairs */
        int n = 0;
        for (int i = 0; i < 14; i++) {
            if (i >= 4 && i % 2 == 0 && n % 2) order[n++] = -1;
            if (gen_shortcut(order[i])) order[n++] = order[i];
        }
        if (n % 2) order[n++] = -1;
        rows = n / 2;
    }
    int rh = u * 3 / 2, w = g_lay.W - 6*p, x = 3*p;
    if (w > 32*u) { w = 32*u; x = (g_lay.W - w)/2; }
    int hist = l == LAYER_EDIT && (g_ui.tab == TAB_ARRANGE || g_ui.tab == TAB_ROLL) ? 3 : 0;
    int h = rh*(rows+1+hist) + 4*p + (hist ? p : 0), y = g_lay.H - g_lay.hint_h - h - p;
    if (above_hud) y -= u * 8 + p;
    if (y < g_lay.top_h + p) y = g_lay.top_h + p;
    Col c = l == LAYER_FN ? TRACKC[3] : l == LAYER_EDIT ? g_theme.edit_fg : g_theme.proj_fg;
    rbox(x, y, w, h, u/3, PANEL);
    frame(x, y, w, h, 1, LINE2);
    fill(x, y, w, 3, c);
    text(F_BOLD, S_MD, x+u/2, y+p, c,
         l == LAYER_FN ? "CHANNEL" : l == LAYER_EDIT ? (g_ui.tab == TAB_ARRANGE ? "ARRANGE EDIT" :
         g_ui.tab == TAB_ROLL ? "ROLL / CUT EDIT" : g_ui.tab == TAB_SYNTH ? "SYNTH EDIT" :
         g_ui.tab == TAB_GEN ? "GEN EDIT" : g_ui.tab == TAB_MATRIX ? "MATRIX EDIT" :
         g_ui.tab == TAB_MIX ? "MIX EDIT" : "PERFORM EDIT") : "TRANSPORT");
    char info[96];
    snprintf(info, sizeof info, "%02d   %s   /   %s",g_ui.track+1,tr->name,plg_track_name(tr));
    text_r(F_SEMI, S_SM, x+w-u/2, vcen(S_SM,y+p,rh), TEXT, info);
    hline(x+u/2,y+rh+2*p,w-u,LINE);
    for (int i = 0; i < rows*2; i++) {
        if (order[i] < 0) continue;
        int b = order[i], a = pad_action_for(l, b), xx = x + w/2*(i%2) + u/2, yy = y+3*p+rh*(1+i/2);
        int on = (a == ACT_ARM && tr->armed) || (a == ACT_SOLO && tr->solo) || (a == ACT_MUTE && tr->mute) ||
                 (a == ACT_LOOP && g_song.loop_on) || (a == ACT_RECORD && g_ui.rec) || (a == ACT_LIVE_ARM && g_ui.live_arm) ||
                 (a == ACT_METRONOME && atomic_load(&g_play.metronome));
        int lit = on || g_pad.down[b];
        rbox(xx,yy,3*u,rh-p,u/5,lit ? c : LINE);
        text_c(F_BOLD,S_SM,xx+1.5f*u,vcen(S_SM,yy,rh-p),lit ? BG : TEXT, b>=B_UP ? BNAME[b] : bn[b]);
        const char *name = ACT_NAME[a];
        if (l == LAYER_EDIT) {
            if (g_ui.tab == TAB_GEN) {
                name = gen_shortcut(b);
            } else if (g_ui.tab == TAB_SYNTH) {
                if (b == B_A) name = "audition";
                else if (b == B_B) name = "reset value";
                else if (b == B_X) name = "preset browser";
                else if (b == B_L1) name = "preset -";
                else if (b == B_R1) name = "preset +";
                else if (b == B_L2) name = "preset -";
                else if (b == B_R2) name = "preset +";
                else if (b == B_R3) name = "pads";
                else if (b >= B_UP && b <= B_RIGHT) name = "panel / value";
            } else if (g_ui.tab == TAB_MATRIX) {
                if (b == B_A) name = "add / choose";
                else if (b == B_B) name = "clear / back";
                else if (b == B_X) name = "source";
                else if (b == B_Y) name = "destination";
                else if (b == B_L2) name = "amount -";
                else if (b == B_R2) name = "amount +";
                else if (b >= B_UP && b <= B_RIGHT) name = "slot / field";
            } else if (g_ui.tab == TAB_MIX) {
                if (b == B_A) name = "arm strip";
                else if (b == B_B) name = "mute strip";
                else if (b == B_X) name = "solo strip";
                else if (b == B_Y) name = "listen";
                else if (b == B_L1) name = "track -";
                else if (b == B_R1) name = "track +";
                else if (b == B_L2) name = "turn value -";
                else if (b == B_R2) name = "turn value +";
                else if (b >= B_UP && b <= B_RIGHT) name = "select strip / knob";
            } else if (g_ui.tab == TAB_PERFORM) {
                if (b == B_A) name = "launch slot";
                else if (b == B_B) name = "stop track";
                else if (b == B_X) name = "launch scene";
                else if (b == B_Y) name = "follow arrange";
                else if (b == B_L2) name = track_pads(tr) ? "toggle pads" : "pads";
                else if (b == B_R2) name = track_pads(tr) ? "drum bank" : "octave +";
                else if (b == B_UP) name = track_pads(tr) ? "drum bank 2" : "octave +";
                else if (b == B_DOWN) name = track_pads(tr) ? "drum bank 1" : "octave -";
                else if (b == B_LEFT || b == B_RIGHT) name = "slot";
                else if (b == B_L1) name = "track -";
                else if (b == B_R1) name = "track +";
            } else if (g_ui.tab == TAB_ROLL && a >= ACT_NUDGE_UP && a <= ACT_NUDGE_RIGHT) {
                if (a == ACT_NUDGE_UP) name = "all notes up";
                else if (a == ACT_NUDGE_DOWN) name = "all notes down";
                else if (a == ACT_NUDGE_LEFT) name = "slide all left";
                else name = "slide all right";
            }
        }
        if (g_ui.tab == TAB_PERFORM && (a == ACT_NUDGE_UP || a == ACT_NUDGE_DOWN))
            name = track_pads(tr) ? (a == ACT_NUDGE_UP ? "Drum bank 2" : "Drum bank 1") :
                                   (a == ACT_NUDGE_UP ? "Octave up" : "Octave down");
        text_fit(F_SEMI,S_SM,xx+3*u+p,vcen(S_SM,yy,rh-p),w/2-5*u,on ? c : TEXT,name);
    }
    if (hist) {                                                /* newest first: what Y undoes, then older; X redoes */
        int yy = y + 3*p + rh*(1+rows) + p;
        hline(x+u/2, yy - p/2, w-u, LINE);
        text(F_BOLD, S_SM, x+u/2, vcen(S_SM, yy, rh), DIM, "HISTORY");
        static char hd[4][64]; static int hok[4]; static double ht;   /* compared 4 times a second, not every frame */
        if (now_seconds() - ht > 0.25) { ht = now_seconds(); hok[0] = undo_describe(1, 0, hd[0], 64); for (int k = 0; k < 3; k++) hok[k+1] = undo_describe(0, k, hd[k+1], 64); }
        char d[64], line[160];
        if (hok[0] && snprintf(d, sizeof d, "%s", hd[0]) >= 0) { snprintf(line, sizeof line, "X redoes: %s%s", d, undo_steps(1) > 1 ? "  (+ more)" : ""); text_fit(F_SEMI, S_SM, x+6*u, vcen(S_SM, yy, rh), w-12*u, FAINT, line); }
        for (int k = 0; k < 3; k++) {
            int ry = yy + rh*(k+1);
            if (!hok[k+1] || snprintf(d, sizeof d, "%s", hd[k+1]) < 0) { if (!k) text(F_SEMI, S_SM, x+u/2, vcen(S_SM, ry - rh/3, rh), FAINT, "nothing to undo"); break; }
            snprintf(line, sizeof line, "%s%s", k ? "then  " : "Y undoes:  ", d);
            text_fit(F_SEMI, S_SM, x+u/2, vcen(S_SM, ry - rh/3, rh), w-u, k ? DIM : TEXT, line);
        }
        if (undo_steps(0) > 3) { char m[24]; snprintf(m, sizeof m, "%d steps", undo_steps(0)); text_r(F_SEMI, S_SM, x+w-u/2, vcen(S_SM, yy, rh), FAINT, m); }
    }
}
static void draw_hints(void) {
    int u = g_lay.u, y0 = g_lay.H - g_lay.hint_h, h = g_lay.hint_h, W = g_lay.W;
    int layer = pad_layer();
    fill(0, y0, W, h, layer == LAYER_PLAIN || layer == LAYER_FN ? PANEL : layer == LAYER_EDIT ? g_theme.edit_bg : g_theme.proj_bg);
    hline(0, y0, W, LINE);
    int ch = h - g_lay.pad * 2 - 2, cy = y0 + (h - ch) / 2;
    int x = g_lay.pad * 2;
    const char **BN = !g_ui.kb_hints ? BNAME : g_ui_config.keys ? KEYNAME : DAWKEY;
    if (g_ui.tab == TAB_ARRANGE && !g_ui.overlay && !g_ui.arr_env && !g_ui.arr_chan && !g_ui.arr_loop && !g_ui.kb_hints) {
        int held = g_pad.down[B_A] && g_pad.action[B_A] == ACT_OK;
        const char *tip = NULL;
        if (pad_grid()) tip = "LX wider / finer   LY up adaptive · down fixed   RX straight / triplet   RY up on · down off";
        else if (g_ui.arr_edge && layer == LAYER_PLAIN)
            tip = "LEFT / RIGHT adjust   A or B finish";
        else if (held && layer == LAYER_EDIT) tip = "X snap   Y follow   L2 fade in   R2 fade out   L3 mute clip";
        else if (held && layer == LAYER_PLAIN) tip = "L1 join   R1 mark   L2/R2 trim   L3 split   SELECT tools";
        else if (layer == LAYER_PLAIN && g_pad_map[layer][B_L1] == ACT_TAB_PREV && g_pad_map[layer][B_R1] == ACT_TAB_NEXT &&
                 pad_action_for(layer, B_L2) == ACT_COPY && pad_action_for(layer, B_R2) == ACT_PASTE)
            tip = g_ui.arr_preview ? "D-pad destination   R2 paste   B cancel" : "A clip   B delete   X import   Y dup   L2 copy   R2 paste   hold R2 grid";
        if (tip) { text_fit(F_SEMI, S_SM, x, vcen(S_SM, cy, ch), W - 2*x, TEXT, tip); return; }
    }
    if (mix_duck_button() >= 0) {
        const Duck *d = &g_song.duck;
        char tip[128], key[24];
        if (!d->pad) snprintf(key, sizeof key, "CHANNEL");
        else if (smp_slices(&g_song.tr[duck_source(&g_song)])) snprintf(key, sizeof key, "SLICE %d", d->pad);
        else snprintf(key, sizeof key, "%s %d", sa_pad_names[d->pad - 1], sa_notes[d->pad - 1]);
        snprintf(tip, sizeof tip, "D-pad depth   LX %s   LY attack %d   RX hold %d   RY release %d ms", key, d->attack, d->hold, d->release);
        text_fit(F_SEMI, S_SM, x, vcen(S_SM, cy, ch), W - 2*x, TEXT, tip);
        return;
    }
    if (layer == LAYER_PLAIN) {
        /* what A B X Y mean on this tab; "hold A" = change values with the d-pad */
        const char *a = "", *bb = "", *xx = "", *yy = "", *ha = NULL;
        int audio = g_ui.clip >= 0 && g_song.clip[g_ui.clip].used && g_song.clip[g_ui.clip].kind == CLIP_AUDIO;
        if (g_ui.overlay == OV_BROWSER) { a = "open"; bb = "back"; xx = "close"; }
        else if (g_ui.overlay == OV_SETTINGS) { a = g_ui.set_page == SET_PAD ? "reset button" : "choose"; bb = "back"; ha = NULL; }
        else if (g_ui.overlay == OV_INSERT) {
            int k = g_ui.ov_sel - 1;
            a = k < 0 ? "apply" : "reset"; bb = "close";
            if (k >= INS_WET && k != INS_MATCH) xx = "point";
            if (k < 0 && ins_preset >= INS_FACTORY) yy = "store";
            if (insert_band(k) >= 0) yy = ins_listen < 0 ? "audition" : "end solo";
            x = hint_chip(x, cy, ch, "D-PAD", "select / change", DIM);
        }
        else if (g_ui.overlay == OV_PLUGINS) { a = "keep"; bb = "cancel"; yy = "listen"; if (g_ui.pb_col == 2) xx = "favorite"; if (g_ui.pb_col) x = hint_chip(x, cy, ch, kbd("L2 / R2", "-  =", "1 / 2"), "jump 8", DIM); }
        else switch (g_ui.tab) {
        case TAB_ARRANGE:
            if (g_ui.arr_env) { a = "point"; bb = "delete point"; xx = "parameter"; yy = "done"; ha = "value/move"; }
            else if (g_ui.arr_loop) { a = "on/off"; bb = "done"; xx = ""; yy = ""; ha = "move/length"; }
            else if (g_ui.arr_chan) { a = "arm"; bb = "delete"; xx = "add"; yy = "copy"; ha = NULL; }
            else { a = "clip"; bb = "delete"; xx = "import"; yy = "duplicate"; ha = "size/move \xC2\xB7 +X auto \xC2\xB7 +Y link"; }
            break;
        case TAB_ROLL:
            if (audio) { a = "apply"; bb = "reset"; xx = "chop to pads"; yy = "play"; ha = "change"; }
            else if (g_ui.lane != LANE_NOTES) { a = "lane param"; bb = "clear"; xx = "lane"; ha = "draw"; }
            else { a = "note"; bb = "delete"; xx = "lane"; yy = "listen"; ha = "len/pitch   A+Y groove"; }
            break;
        case TAB_SYNTH: {
            int surface = g_ui.syn_row >= 2 && synth_surface(&g_song.tr[g_ui.track]), sa = surface && g_song.tr[g_ui.track].engine == ENG_SA, pn = g_ui.syn_panel, kit = track_kit(&g_song.tr[g_ui.track]);
            int pp[6];
            a = surface && synth_panel(g_ui.syn_panel, 0, pp, NULL) > 1 ? "next knobs" : g_ui.syn_row <= 1 ? "presets" : track_kit(&g_song.tr[g_ui.track]) && g_ui.syn_row <= 4 ? (g_ui.sa_scope ? "all pads" : "this pad") : "listen";
            if (sa && pn != 1 && pn < 4) a = "listen";
            if (sa && pn >= 4) a = pn == 4 ? kit ? "pad / kit" : "pads" : pn == 5 ? kit ? "reset pad" : "factory" : "load file";
            const int smp = surface && smp_track(&g_song.tr[g_ui.track]), sl = smp && smp_slices(&g_song.tr[g_ui.track]);
            if (smp && pn >= 5) a = pn == 7 ? "load file" : "switch"; else if (smp && pn == 2) a = g_ui.syn_knob_bank % 2 ? "loudness" : "filter env";
            const int cells = surface && pn >= 4 && pn < WAVE_FIRST && is_wave_track(g_ui.track); if (cells) a = "open";
            bb = cells ? "" : sa && pn >= 4 ? pn == 6 ? "factory" : "" : surface ? "reset 4" : "reset";
            xx = g_song.tr[g_ui.track].engine >= ENG_SAMPLER && g_song.tr[g_ui.track].engine != ENG_MIDI ? "sample" : "presets";
            yy = "listen"; ha = sa && pn == 0 && kit ? "pick pad" : surface && !(sa && pn >= 4) ? "2 knobs" : surface ? NULL : "change";
            if (cells) ha = NULL;
            if (surface && pn >= WAVE_FIRST && is_wave_track(g_ui.track)) {
                static const char *windows[] = { "next: 2-5", "next: 3-6", "next: 1-4" };
                a = windows[g_ui.syn_knob_bank % 3];
            }
            if (smp) { bb = pn == 7 ? "" : pn >= 5 ? "reset" : "reset 4"; ha = pn == 0 ? sl ? "pick slice" : "pick key" : pn < 5 ? "2 knobs" : NULL; }
            break;
        }
        case TAB_MATRIX:
            if (g_ui.mat_row >= g_song.tr[g_ui.track].nmod) { a = "add route"; xx = "by source"; yy = "by destination"; break; }
            a = g_ui.mat_col == 2 ? "listen" : "pick"; bb = "remove"; xx = "source"; yy = "destination"; ha = "change"; x = hint_chip(x, cy, ch, "L2 R2", "amount", DIM); break;
        case TAB_GEN:
            yy = "PRINT";
            if (gen_inside() && g_ui.gen_in == GM_STEPS + 1) {
                a = "step"; bb = "done"; xx = "mute"; ha = "note / velocity";
                x = hint_chip(x, cy, ch, "L2 R2", "16 steps", DIM);
            } else if (gen_inside()) {
                bb = "done";
                x = hint_chip(x, cy, ch, "< >", "setting", DIM);
                x = hint_chip(x, cy, ch, "UP DOWN", "change", DIM);
            } else if (g_ui.gen_row == 0) { a = "on / off"; bb = g_song.tr[g_ui.track].gen ? "off" : ""; }
            else if (g_ui.gen_row == 1) ha = "turn knob";
            else a = g_ui.gen_row == 2 ? "trick" : "edit";
            break;
        case TAB_MIX: {
            int r = g_ui.mix_row, ch = g_ui.mix_ch;
            int knob = r < 7 || r >= 11;
            a = ch == MIX_ADD ? "add channel" : ch < 0 ? (r == MIX_FX_TYPE && ch != MIX_MASTER ? "next effect" : "") : r == 7 ? "arm" : r == 8 ? "mute" : r == 9 ? "solo" : r == 10 ? "automation" : r == 12 ? "duck source" : (r == 3 || r == 4 || r == 11) ? "inserts" : "";
            bb = ch == MIX_ADD ? "" : knob ? "reset" : ""; xx = ch >= 0 ? "automation" : ch == MIX_FX_A || ch == MIX_FX_B ? "next effect" : ""; yy = ch >= 0 ? "listen" : ""; ha = ch == MIX_ADD ? NULL : ch >= 0 && r == 12 ? "depth / sticks key" : knob || ch < 0 ? "change" : NULL;
            break;
        }
        case TAB_PERFORM:
            if (!g_ui.pads && g_ui.perf_zone == 2) {
                int ty = g_song.live_fx[g_ui.perf_fx]; a = "next effect"; bb = "default"; xx = "off"; yy = "hold stick"; ha = ty == LIVE_OFF ? "effect" : "effect / setting";
                break;
            }
            if (!g_ui.pads && g_ui.perf_zone == 1) { a = g_ui.perf_side == 2 ? "next" : "on / off"; ha = g_ui.perf_side == 1 ? NULL : g_ui.perf_side == 0 ? "move / length" : "change"; break; }
            if (!g_ui.pads) { a = "launch"; bb = "stop"; xx = "scene"; yy = "arrange"; }
            else x = hint_chip(x,cy,ch,"D-PAD + ABXY",track_pads(&g_song.tr[g_ui.track]) ? "drums" : "notes",DIM);
            x = hint_chip(x,cy,ch,BN[B_R2],track_pads(&g_song.tr[g_ui.track]) ? "bank" : "octave",DIM);
            break;
        }
        if (g_ui.tab == TAB_SYNTH && !g_ui.overlay && g_ui.syn_row < 2)
            bb = g_ui.syn_row == 1 && g_song.tr[g_ui.track].engine == ENG_SA ? "restore" : "";
        if (*a) x = hint_chip(x, cy, ch, BN[B_A], a, DIM);
        if (*bb) x = hint_chip(x, cy, ch, BN[B_B], bb, DIM);
        if (*xx) x = hint_chip(x, cy, ch, BN[B_X], xx, DIM);
        if (*yy) x = hint_chip(x, cy, ch, BN[B_Y], yy, DIM);
        if (pad_action_for(layer, B_L2) == ACT_COPY && pad_action_for(layer, B_R2) == ACT_PASTE && x + u * 9 < W)
            x = hint_chip(x, cy, ch, kbd("L2 / R2", CTLN " C  V", "1 / 2"), "copy / paste", DIM);
        if (ha && x + text_w(F_BOLD, S_SM, "hold A") + text_w(F_SEMI, S_SM, ha) + u * 2 < W) x = hint_chip(x, cy, ch, kbd("hold A", "ALT ARROWS", "hold Z"), ha, DIM);
        if (g_ui.tab == TAB_PERFORM && !g_ui.overlay && x + u * 5 < W) x = hint_chip(x, cy, ch, BN[B_L2], "pads", DIM);
        else if (g_ui.tab == TAB_ARRANGE && !g_ui.overlay && x + u * 5 < W) x = hint_chip(x, cy, ch, BN[B_L2], "hold FX", DIM);
        else if (g_ui.tab == TAB_MIX && !g_ui.overlay && x + u * 8 < W) x = hint_chip(x, cy, ch, "STICKS", "edit strip", DIM);
        if (g_ui.kb_hints && !g_ui_config.keys) x = hint_chip(x, cy, ch, "H", "all keys", DIM);
        else if (!g_ui.overlay && x + u * 5 < W) x = hint_chip(x, cy, ch, D4A_CONSOLE ? "hold " FN_KEY : BN[B_FN], "channel", DIM);
        if (x + text_w(F_BOLD, S_SM, "hold SELECT") + u * 3 < W)
            x = hint_chip(x, cy, ch, kbd("SELECT", "SHIFT ARROWS", "SHIFT"), g_ui.tab == TAB_GEN ? "octave + / -" : "edit", DIM);
        if (x + text_w(F_BOLD, S_SM, "ENTER") + text_w(F_SEMI, S_SM, "play / project") + u * 2 < W) x = hint_chip(x, cy, ch, kbd("START", "SPACE", "ENTER"), g_ui.kb_hints && !g_ui_config.keys ? "play" : "play / project", DIM);
    } else {
        if (layer == LAYER_FN) {
            text(F_BOLD,S_SM,x,vcen(S_SM,cy,ch),TRACKC[3], g_ui.kb_hints ? "TAB   /   CHANNEL" : FN_KEY "   /   CHANNEL");
            if (!D4A_CONSOLE && !g_ui.overlay && !g_ui.mat_pick && !g_pad_map[layer][B_UP] && !g_pad_map[layer][B_DOWN] &&
                !g_pad_map[layer][B_LEFT] && !g_pad_map[layer][B_RIGHT])
                text_r(F_SEMI,S_SM,W-u/2,vcen(S_SM,cy,ch),DIM,"D-PAD   /   SYSTEM VOLUME + BRIGHTNESS");
            return;
        }
        if (layer == LAYER_EDIT && g_ui.tab == TAB_ARRANGE) {
            const int keys[] = {B_L1,B_R1,B_L2,B_R2,B_Y,B_X,B_A,B_B};
            char s[512] = "";
            for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
                int key = keys[i], act = pad_action_for(layer,key);
                if (!act) continue;
                const char *name = act == ACT_DUPLICATE ? "dup" : SHORT[act] ? SHORT[act] : ACT_NAME[act];
                if (name) snprintf(s + strlen(s), sizeof s - strlen(s), "%s %s  ", BN[key], name);
            }
            if (pad_action_for(layer,B_LEFT) == ACT_NUDGE_LEFT && pad_action_for(layer,B_RIGHT) == ACT_NUDGE_RIGHT)
                snprintf(s + strlen(s), sizeof s - strlen(s), "L/R resize");
            text_fit(F_SEMI, S_SM, x, vcen(S_SM, cy, ch), W - x - u / 2, TEXT, s);
            return;
        }
        Col lc = layer == LAYER_EDIT ? g_theme.edit_fg : g_theme.proj_fg;
        x += (int)text(F_BOLD, S_SM, x, vcen(S_SM, cy, ch), lc, layer == LAYER_EDIT ? "EDIT" : "PROJECT") + u / 2;
        /* 1.25: the buttons are on the sheet above (as with FN); the bar shows the state instead */
        char st[256];
        layer_status(layer, st, sizeof st);
        text_fit(F_SEMI, S_SM, x, vcen(S_SM, cy, ch), W - x - u / 2, TEXT, st);
    }
}

/* ---- shared bits ------------------------------------------------------------------ */
/* bar ruler: numbers every bar (or every 2 / 4 when bars are narrow) */
static void ruler(int x, int y, int w, int h, int bar_w, int first_bar) {
    fill(x, y, w, h, PANEL);
    int step = bar_w >= g_lay.u * 2 ? 1 : bar_w >= g_lay.u ? 2 : 4;
    for (int b = 0; x + b * bar_w < x + w; b++) {
        int bx = x + b * bar_w, n = first_bar + b;
        vline(bx, y + h / 2, h / 2, n % 4 == 0 ? LINE2 : LINE);
        if (n % step == 0) {
            char s[8]; snprintf(s, sizeof s, "%d", n + 1);
            text(F_SEMI, S_SM, bx + 3, vcen(S_SM, y, h), n % 4 == 0 ? TEXT : DIM, s);
        }
    }
    hline(x, y + h - 1, w, LINE);
}

static void cursor_box(int x, int y, int w, int h) {
    frame(x - 1, y - 1, w + 2, h + 2, 2, ACCENT);
}
