/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Pad layers and the button -> action table.
 *
 *   plain            the button's own action
 *   hold SELECT      layer 2: editing (undo, redo, copy, paste, quantise ...)
 *   hold START       layer 3: transport / project (record, loop, save, tempo ...)
 *   hold FN         channel / instrument (keep the system D-pad shortcuts)
 *   tap START        play / stop (START let go without another button)
 *   SELECT + START   held together for one second: quit
 *
 * The layer is taken when a button goes down, so letting go of SELECT
 * while still holding a button never turns its auto-repeat into another
 * action. Every slot is mappable (mapping.conf in the data folder);
 * SELECT, START and FN stay the layer keys.
 */
#include "daw.h"
#include <stdio.h>
#include <string.h>

const char *BNAME[B_COUNT] = { "A", "B", "X", "Y", "L1", "R1", "L2", "R2", "L3", "R3",
                               "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "FN" };
const char *LAYER_NAME[NLAYERS] = { "plain", "select", "start", "fn" };

#define X_KEY(id, name, rep) #id,
#define X_NAME(id, name, rep) name,
#define X_REP(id, name, rep) rep,
const char *ACT_KEY[NACT]  = { ACTIONS(X_KEY) };
const char *ACT_NAME[NACT] = { ACTIONS(X_NAME) };
const uint8_t ACT_REPEAT[NACT] = { ACTIONS(X_REP) };

int g_pad_map[NLAYERS][B_COUNT];
PadState g_pad;

#define QUIT_HOLD   1.0     /* seconds SELECT + START must be held */
#define REP_DELAY   0.35
#define REP_RATE    0.07

void mapping_defaults(void) {
    static const int D[NLAYERS][B_COUNT] = {
        [LAYER_PLAIN] = {
            [B_A] = ACT_OK, [B_B] = ACT_BACK, [B_X] = ACT_ALT, [B_Y] = ACT_MENU,
            [B_L1] = ACT_TAB_PREV, [B_R1] = ACT_TAB_NEXT, [B_L2] = ACT_ZOOM_OUT, [B_R2] = ACT_ZOOM_IN,
            [B_L3] = ACT_TRACK_PREV, [B_R3] = ACT_TRACK_NEXT,
            [B_UP] = ACT_UP, [B_DOWN] = ACT_DOWN, [B_LEFT] = ACT_LEFT, [B_RIGHT] = ACT_RIGHT },
        [LAYER_EDIT] = {
            [B_A] = ACT_DUPLICATE, [B_B] = ACT_DELETE, [B_X] = ACT_REDO, [B_Y] = ACT_UNDO,
            [B_L1] = ACT_COPY, [B_R1] = ACT_PASTE, [B_L2] = ACT_QUANTIZE, [B_R2] = ACT_SELECT_MODE,
            [B_L3] = ACT_RESET_ZOOM, [B_R3] = ACT_LOOP,
            [B_UP] = ACT_NUDGE_UP, [B_DOWN] = ACT_NUDGE_DOWN, [B_LEFT] = ACT_NUDGE_LEFT, [B_RIGHT] = ACT_NUDGE_RIGHT },
        [LAYER_PROJECT] = {
            [B_A] = ACT_RECORD, [B_B] = ACT_METRONOME, [B_X] = ACT_SETTINGS, [B_Y] = ACT_SAVE,
            [B_L1] = ACT_TRACK_PREV, [B_R1] = ACT_TRACK_NEXT, [B_L2] = ACT_TO_START, [B_R2] = ACT_LOOP,
            [B_L3] = ACT_TAP_TEMPO, [B_R3] = ACT_PANIC,
            [B_UP] = ACT_TEMPO_UP, [B_DOWN] = ACT_TEMPO_DOWN, [B_LEFT] = ACT_REWIND, [B_RIGHT] = ACT_FORWARD },
        [LAYER_FN] = {
            [B_A] = ACT_ARM, [B_B] = ACT_MUTE, [B_X] = ACT_SOLO, [B_Y] = ACT_AUDITION,
            [B_L1] = ACT_TRACK_PREV, [B_R1] = ACT_TRACK_NEXT,
            [B_L2] = ACT_PRESET_PREV, [B_R2] = ACT_PRESET_NEXT,
            [B_L3] = ACT_INSTRUMENT, [B_R3] = ACT_PADS },
    };
    memcpy(g_pad_map, D, sizeof D);
}

static void map_path(char *out, size_t n, const char *dir) { snprintf(out, n, "%s/mapping.conf", dir); }

static int find_button(const char *s) {
    for (int b = 0; b < B_COUNT; b++) if (!strcmp(BNAME[b], s)) return b;
    return -1;
}
static int find_action(const char *s) {
    for (int a = 0; a < NACT; a++) if (!strcmp(ACT_KEY[a], s)) return a;
    return -1;
}

/* lines "layer.BUTTON = ACTION", e.g. "select.Y = UNDO"; unknown lines are skipped */
int mapping_load(const char *dir) {
    mapping_defaults();
    char p[1100]; map_path(p, sizeof p, dir);
    if (D4A_NO_OVERWRITE) console_recover(p);
    FILE *f = fopen(p, "r");
    if (!f) return -1;
    int old[NLAYERS][B_COUNT];
    memcpy(old, g_pad_map, sizeof old);
    old[LAYER_PROJECT][B_X] = ACT_LOOP;
    old[LAYER_PROJECT][B_R2] = ACT_SETTINGS;
    old[LAYER_PROJECT][B_R3] = ACT_NONE;
    int has_fn = 0;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char lay[32], btn[32], act[64];
        if (line[0] == '#' || sscanf(line, " %31[a-z].%31[A-Z0-9] = %63[A-Z0-9_]", lay, btn, act) != 3) continue;
        int l = -1;
        for (int i = 0; i < NLAYERS; i++) if (!strcmp(LAYER_NAME[i], lay)) l = i;
        int b = find_button(btn), a = find_action(act);
        if (l < 0 || b < 0 || a < 0 || b == B_SELECT || b == B_START || b == B_FN) continue;
        if (l == LAYER_FN) has_fn = 1;
        g_pad_map[l][b] = a;
    }
    fclose(f);
    /* 1.15 wrote out the whole map on first boot. Migrate only an exact
     * factory map. Edited maps inherit FN and keep all existing bindings. */
    if (!has_fn && !memcmp(old, g_pad_map, sizeof old)) mapping_defaults();
    return 0;
}

int mapping_save(const char *dir) {
    char p[1100], tmp[1110]; map_path(p, sizeof p, dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "# daw4all pad mapping: layer.BUTTON = ACTION (layers: plain, select, start, fn)\n");
    for (int l = 0; l < NLAYERS; l++)
        for (int b = 0; b < B_COUNT; b++)
            if (b != B_SELECT && b != B_START && b != B_FN)
                fprintf(f, "%s.%s = %s\n", LAYER_NAME[l], BNAME[b], ACT_KEY[g_pad_map[l][b]]);
    int ok = fclose(f) == 0;
    if (D4A_NO_OVERWRITE) return ok ? console_replace(tmp, p) : -1;
    return ok && rename(tmp, p) == 0 ? 0 : -1;
}

int pad_layer(void) {
    if (g_pad.down[B_FN]) return LAYER_FN;
    if (g_pad.down[B_SELECT] && !g_pad.down[B_START]) return LAYER_EDIT;
    if (g_pad.down[B_START] && !g_pad.down[B_SELECT]) return LAYER_PROJECT;
    return LAYER_PLAIN;
}

/* SELECT is a context layer: keep the clip-edit map on ARRANGE and ROLL, but use
 * actions that make sense on each other tab. The cheat sheet reads this same resolver. */
int pad_action_for(int layer, int b) {
    if (layer < 0 || layer >= NLAYERS || b < 0 || b >= B_COUNT) return ACT_NONE;
    int base = g_pad_map[layer][b];
    if (layer == LAYER_PLAIN && !g_ui.overlay && g_ui.tab == TAB_ARRANGE && !g_ui.arr_env && !g_ui.arr_chan && !g_ui.arr_loop) {
        if (b == B_L2 && base == ACT_ZOOM_OUT) return ACT_COPY;
        if (b == B_R2 && base == ACT_ZOOM_IN) return ACT_PASTE;
    }
    if (layer == LAYER_PLAIN && !g_ui.overlay && g_ui.tab == TAB_PERFORM) {      /* up / down already change the channel there */
        if (b == B_L3 && base == ACT_TRACK_PREV) return ACT_HOLD_LEFT;
        if (b == B_R3 && base == ACT_TRACK_NEXT) return ACT_HOLD_RIGHT;
    }
    if (layer != LAYER_EDIT || g_ui.overlay) return base;
    static const int select_factory[B_COUNT] = {
        [B_A]=ACT_DUPLICATE, [B_B]=ACT_DELETE, [B_X]=ACT_REDO, [B_Y]=ACT_UNDO,
        [B_L1]=ACT_COPY, [B_R1]=ACT_PASTE, [B_L2]=ACT_QUANTIZE, [B_R2]=ACT_SELECT_MODE,
        [B_L3]=ACT_RESET_ZOOM, [B_R3]=ACT_LOOP,
        [B_UP]=ACT_NUDGE_UP, [B_DOWN]=ACT_NUDGE_DOWN, [B_LEFT]=ACT_NUDGE_LEFT, [B_RIGHT]=ACT_NUDGE_RIGHT
    };
    if (base != select_factory[b]) return base;   /* explicit SETTINGS > PAD override wins */
    if (g_ui.tab == TAB_ARRANGE) {
        if (b == B_L1) return ACT_SPLIT;
        if (b == B_R1) return ACT_CROP_LOOP;
        if (b == B_R2) return ACT_NONE;
    }
    static const int context[NTABS][B_COUNT] = {
        [TAB_SYNTH] = {
            [B_A]=ACT_MENU, [B_B]=ACT_BACK, [B_X]=ACT_ALT, [B_Y]=ACT_UNDO,
            [B_L1]=ACT_PRESET_PREV, [B_R1]=ACT_PRESET_NEXT,
            [B_L2]=ACT_ZOOM_OUT, [B_R2]=ACT_ZOOM_IN, [B_L3]=ACT_RESET_ZOOM, [B_R3]=ACT_PADS,
            [B_UP]=ACT_UP, [B_DOWN]=ACT_DOWN, [B_LEFT]=ACT_LEFT, [B_RIGHT]=ACT_RIGHT
        },
        [TAB_GEN] = {
            [B_A]=ACT_OK, [B_B]=ACT_BACK, [B_X]=ACT_ALT, [B_Y]=ACT_MENU,
            [B_L2]=ACT_ZOOM_OUT, [B_R2]=ACT_ZOOM_IN,
            [B_UP]=ACT_NUDGE_UP, [B_DOWN]=ACT_NUDGE_DOWN, [B_LEFT]=ACT_LEFT, [B_RIGHT]=ACT_RIGHT
        },
        [TAB_MATRIX] = {
            [B_A]=ACT_OK, [B_B]=ACT_BACK, [B_X]=ACT_ALT, [B_Y]=ACT_MENU,
            [B_L2]=ACT_ZOOM_OUT, [B_R2]=ACT_ZOOM_IN,
            [B_UP]=ACT_UP, [B_DOWN]=ACT_DOWN, [B_LEFT]=ACT_LEFT, [B_RIGHT]=ACT_RIGHT
        },
        [TAB_MIX] = {
            [B_A]=ACT_ARM, [B_B]=ACT_MUTE, [B_X]=ACT_SOLO, [B_Y]=ACT_AUDITION,
            [B_L1]=ACT_TRACK_PREV, [B_R1]=ACT_TRACK_NEXT,
            [B_L2]=ACT_ZOOM_OUT, [B_R2]=ACT_ZOOM_IN,
            [B_UP]=ACT_UP, [B_DOWN]=ACT_DOWN, [B_LEFT]=ACT_LEFT, [B_RIGHT]=ACT_RIGHT
        },
        [TAB_PERFORM] = {
            [B_L3]=ACT_LIVE_ARM, [B_R3]=ACT_LIVE_CLEAR,
            [B_A]=ACT_OK, [B_B]=ACT_BACK, [B_X]=ACT_ALT, [B_Y]=ACT_MENU,
            [B_L2]=ACT_ZOOM_OUT, [B_R2]=ACT_ZOOM_IN,
            [B_L1]=ACT_TRACK_PREV, [B_R1]=ACT_TRACK_NEXT,
            [B_UP]=ACT_NUDGE_UP, [B_DOWN]=ACT_NUDGE_DOWN, [B_LEFT]=ACT_LEFT, [B_RIGHT]=ACT_RIGHT
        }
    };

    if (g_ui.tab >= TAB_SYNTH && g_ui.tab < NTABS) return context[g_ui.tab][b];
    return base;
}

static int fn_bits;
void fn_source(int source, int on, double t) {
    fn_bits = on ? fn_bits | source : fn_bits & ~source;
    if (fn_bits) pad_press(B_FN, t); else pad_release(B_FN, t);
}

void pad_cancel(void) {
    for (int b = 0; b < B_COUNT; b++) if (g_pad.down[b]) perform_pad(b, 0);
    memset(&g_pad, 0, sizeof g_pad);
    fn_bits = 0;
    for (int i = 0; i < 4; i++) atomic_store(&g_play.stick[i], 0);
    g_ui.dirty = 1;
}

int pad_grid(void) {
    return g_pad.grid_active && g_pad.down[B_R2] && g_ui.tab == TAB_ARRANGE &&
           !g_ui.overlay && pad_layer() == LAYER_PLAIN && !g_ui.arr_edge;
}

int pad_fx(void) {
    return g_ui.tab == TAB_ARRANGE && !g_ui.overlay && pad_layer() == LAYER_PLAIN &&
           g_pad.down[B_L2] && g_pad.rep_next[B_L2] == 0 && !ok_held() &&
           (g_pad.action[B_L2] == ACT_ZOOM_OUT || g_pad.action[B_L2] == ACT_COPY);
}

void pad_press(int b, double t) {
    if (b < 0 || b >= B_COUNT || g_pad.down[b]) return;
    g_pad.down[b] = 1; g_pad.t_down[b] = t;
    g_pad.layer_at_press[b] = -1;
    g_pad.action[b] = ACT_NONE;
    g_ui.dirty = 1;
    /* An edit chord must not also run the tap action on release. */
    memset(g_pad.pending_ok, 0, sizeof g_pad.pending_ok);
    memset(g_pad.trigger_tap, 0, sizeof g_pad.trigger_tap);
    g_pad.grid_active = 0;
    if (b == B_FN) {
        if (g_pad.down[B_START]) g_pad.start_used = 1;
        return;
    }
    if (b == B_SELECT || b == B_START) {
        if (g_pad.down[B_SELECT] && g_pad.down[B_START]) {
            g_pad.quit_t = t > 0 ? t : 1e-9; g_pad.start_used = g_pad.select_used = 1;
        } else if (b == B_START) g_pad.start_used = g_pad.down[B_FN];
        else g_pad.select_used = 0;
        return;
    }
    if (g_pad.down[B_SELECT] && g_pad.down[B_START]) return;
    if (g_pad.down[B_START]) g_pad.start_used = 1;
    if (g_pad.down[B_SELECT]) g_pad.select_used = 1;
    int l = pad_layer();
    if (l == LAYER_PLAIN && perform_pad(b, 1)) return;
    g_pad.layer_at_press[b] = l;
    int a = pad_action_for(l, b);
    /* Always leave a route to the editor even if someone unmaps navigation. */
    if (l == LAYER_PROJECT && b == B_X && g_pad_map[l][b] != ACT_SETTINGS) {
        int found = 0;
        for (int j = 0; j < LAYER_FN; j++)
            for (int i = 0; i < B_COUNT; i++) found |= g_pad_map[j][i] == ACT_SETTINGS;
        if (!found) a = ACT_SETTINGS;
    }
    if (l == LAYER_PLAIN && g_ui.overlay == OV_SETTINGS) {
        static const int nav[B_COUNT] = {
            [B_UP]=ACT_UP, [B_DOWN]=ACT_DOWN, [B_LEFT]=ACT_LEFT, [B_RIGHT]=ACT_RIGHT,
            [B_A]=ACT_OK, [B_B]=ACT_BACK, [B_L1]=ACT_TAB_PREV, [B_R1]=ACT_TAB_NEXT };
        if (nav[b]) a = nav[b];
    }
    if (g_ui.tab == TAB_ARRANGE && !g_ui.overlay && !g_ui.arr_env && !g_ui.arr_chan && !g_ui.arr_loop) {
        if (l == LAYER_PLAIN && ok_held()) {
            if (b == B_L1 && a == ACT_TAB_PREV) a = ACT_JOIN;
            if (b == B_R1 && a == ACT_TAB_NEXT) a = ACT_GROUP;
            if (b == B_L2 && a == ACT_COPY) a = ACT_TRIM_LEFT;
            if (b == B_R2 && a == ACT_PASTE) a = ACT_TRIM_RIGHT;
        } else if (l == LAYER_PLAIN && ((b == B_L2 && a == ACT_COPY) || (b == B_R2 && a == ACT_PASTE))) {
            /* Clipboard taps commit on release only. Holds never edit the song. */
            g_pad.trigger_tap[b] = 1;
            g_pad.action[b] = a;
            g_pad.rep_next[b] = 0;
            return;
        }
        if (g_pad.down[B_A] && g_pad.action[B_A] == ACT_OK && l == LAYER_EDIT) {
            if (b == B_L2 && a == ACT_QUANTIZE) a = ACT_FADE_IN;
            if (b == B_R2 && g_pad_map[l][b] == ACT_SELECT_MODE) a = ACT_FADE_OUT;
            if (b == B_X && a == ACT_REDO) a = ACT_SNAP;
            if (b == B_Y && a == ACT_UNDO) a = ACT_FOLLOW;
            if (b == B_L3 && a == ACT_RESET_ZOOM) a = ACT_CLIP_MUTE;
        }
    }
    g_pad.action[b] = a;
    g_pad.rep_next[b] = t + REP_DELAY;
    if (a == ACT_OK && l == LAYER_PLAIN && !g_ui.overlay && !g_ui.mat_pick &&
        ((g_ui.tab == TAB_PERFORM && g_ui.perf_zone) || g_ui.tab == TAB_MIX || g_ui.tab == TAB_MATRIX || g_ui.tab == TAB_ARRANGE ||
         g_ui.tab == TAB_ROLL || g_ui.tab == TAB_SYNTH || g_ui.tab == TAB_GEN)) {
        g_pad.pending_ok[b] = 1;
        return;
    }
    if (a == ACT_ZOOM_OUT && b == B_L2 && l == LAYER_PLAIN && g_ui.tab == TAB_ARRANGE &&
        !g_ui.overlay && !ok_held()) {
        g_pad.rep_next[b] = 0; /* short tap reduces height, hold routes sticks to FX */
        return;
    }
    if ((a == ACT_ZOOM_IN || a == ACT_ZOOM_OUT) && g_ui.tab == TAB_PERFORM)
        g_pad.rep_next[b] = 0;
    if (!a) return;
    do_action(a); test_slow();
    const double slow = now_seconds() - t;               /* a slow action (a synth that has to be built) is no held button: the wait starts after it */
    if (slow > 0 && g_pad.rep_next[b] > 0) g_pad.rep_next[b] += slow;
}

void pad_release(int b, double t) {
    if (b < 0 || b >= B_COUNT || !g_pad.down[b]) return;
    if (b == B_R2) g_pad.grid_active = 0;
    int tap = g_pad.pending_ok[b];
    g_pad.pending_ok[b] = g_pad.down[b] = 0;
    g_ui.dirty = 1;
    if (b == B_SELECT || b == B_START) g_pad.quit_t = 0;
    else perform_pad(b, 0);
    if (g_pad.trigger_tap[b]) {
        g_pad.trigger_tap[b] = 0;
        if (t - g_pad.t_down[b] < .20 && !g_ui.overlay && g_ui.tab == TAB_ARRANGE &&
            !g_ui.arr_env && !g_ui.arr_chan && !g_ui.arr_loop) do_action(g_pad.action[b]);
    }
    if (tap) do_action(ACT_OK);
    if (b == B_START && !g_pad.start_used && !g_pad.down[B_SELECT]) do_action(ACT_PLAY_STOP);
    if (b == B_L2 && g_pad.action[b] == ACT_ZOOM_OUT && g_pad.layer_at_press[b] == LAYER_PLAIN &&
        g_ui.tab == TAB_ARRANGE && !g_ui.overlay && t - g_pad.t_down[b] < .20 && !ok_held() &&
        g_pad.rep_next[b] == 0) do_action(ACT_ZOOM_OUT);
}

void pad_tick(double t) {
    if (g_pad.trigger_tap[B_R2] && t - g_pad.t_down[B_R2] >= .20) {
        g_pad.trigger_tap[B_R2] = 0;
        if (g_ui.tab == TAB_ARRANGE && !g_ui.overlay && !g_ui.arr_edge && pad_layer() == LAYER_PLAIN) {
            g_pad.grid_active = 1;
            g_ui.dirty = 1;
        }
    }
    if (g_pad.quit_t > 0 && t - g_pad.quit_t >= QUIT_HOLD) { g_pad.quit_t = 0; g_ui.quit = 1; }
    for (int b = 0; b < B_COUNT; b++) {
        if (!g_pad.down[b] || g_pad.layer_at_press[b] < 0) continue;
        int a = g_pad.action[b];
        if (!a || !ACT_REPEAT[a]) continue;
        if (a == ACT_ZOOM_IN || a == ACT_ZOOM_OUT) {
            if (g_ui.tab == TAB_PERFORM || g_pad.rep_next[b] == 0) continue;
        }
        if (t >= g_pad.rep_next[b]) { do_action(a); test_slow(); const double now = now_seconds(); g_pad.rep_next[b] = (now > t ? now : t) + REP_RATE; }
    }
}
