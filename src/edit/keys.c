/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- computer keyboard ----------------------------------------------------------------------
 * Desktop only. SETTINGS > THEME > KEYBOARD chooses between the shortcuts most DAWs share (this
 * table, which the list on the screen is drawn from too: H) and 1.3's layout, where keys are the
 * buttons of the pad. Every pad button also has a key here, so nothing is out of reach.
 * With MUSICAL TYPING on, the letters play the selected channel instead. */
enum { K_CTL = 1, K_SH = 2, K_ALT = 4 };
enum { KX_ACT, KX_PAD, KX_PAGE, KX_CUT, KX_ALL, KX_ESC, KX_TYPING, KX_LIST, KX_SONG, KX_SIZE, KX_CHANNEL, KX_QUIT, KX_HOLD_A, KX_LAYER };
typedef struct { SDL_Keycode key; uint8_t mod, kind; int16_t arg; const char *group, *keys, *what; } Shortcut;     /* no text = not listed */
#ifdef __APPLE__
#define CTL "CMD"
#else
#define CTL "CTRL"
#endif
static const Shortcut SHORTCUT[] = {
    { SDLK_SPACE, 0, KX_ACT, ACT_PLAY_STOP, "TRANSPORT", "SPACE", "play / stop" },
    { SDLK_HOME, 0, KX_ACT, ACT_TO_START, "TRANSPORT", "HOME", "to the start" }, { SDLK_SPACE, K_SH, KX_ACT, ACT_TO_START, 0, 0, 0 },
    { SDLK_COMMA, 0, KX_ACT, ACT_REWIND, "TRANSPORT", ",  .", "a bar back / on" }, { SDLK_PERIOD, 0, KX_ACT, ACT_FORWARD, 0, 0, 0 },
    { SDLK_r, 0, KX_ACT, ACT_RECORD, "TRANSPORT", "R", "record" },
    { SDLK_l, 0, KX_ACT, ACT_LOOP, "TRANSPORT", "L", "loop" },
    { SDLK_c, 0, KX_ACT, ACT_METRONOME, "TRANSPORT", "C", "metronome" },
    { SDLK_t, 0, KX_ACT, ACT_TAP_TEMPO, "TRANSPORT", "T", "tap the tempo" },
    { SDLK_z, K_CTL, KX_ACT, ACT_UNDO, "EDIT", CTL " Z", "undo" },
    { SDLK_z, K_CTL | K_SH, KX_ACT, ACT_REDO, "EDIT", CTL " SHIFT Z", "redo" }, { SDLK_y, K_CTL, KX_ACT, ACT_REDO, 0, 0, 0 },
    { SDLK_c, K_CTL, KX_ACT, ACT_COPY, "EDIT", CTL " C  V  X", "copy, paste, cut" }, { SDLK_v, K_CTL, KX_ACT, ACT_PASTE, 0, 0, 0 }, { SDLK_x, K_CTL, KX_CUT, 0, 0, 0, 0 },
    { SDLK_d, K_CTL, KX_ACT, ACT_DUPLICATE, "EDIT", CTL " D", "duplicate" },
    { SDLK_a, K_CTL, KX_ALL, 0, "EDIT", CTL " A", "select every clip" },
    { SDLK_e, K_CTL, KX_ACT, ACT_SPLIT, "EDIT", CTL " E", "split at the playhead" },
    { SDLK_j, K_CTL, KX_ACT, ACT_JOIN, "EDIT", CTL " J", "join the selected clips" },
    { SDLK_q, 0, KX_ACT, ACT_QUANTIZE, "EDIT", "Q", "quantise" },
    { SDLK_DELETE, 0, KX_PAD, B_B, "EDIT", "DELETE", "delete" }, { SDLK_BACKSPACE, 0, KX_PAD, B_B, 0, 0, 0 },
    { SDLK_m, 0, KX_ACT, ACT_MUTE, "CHANNEL", "M  S  A", "mute, solo, arm" }, { SDLK_s, 0, KX_ACT, ACT_SOLO, 0, 0, 0 }, { SDLK_a, 0, KX_ACT, ACT_ARM, 0, 0, 0 },
    { SDLK_PAGEUP, 0, KX_ACT, ACT_TRACK_PREV, "CHANNEL", "PAGE UP  DOWN", "previous / next" }, { SDLK_PAGEDOWN, 0, KX_ACT, ACT_TRACK_NEXT, 0, 0, 0 },
    { SDLK_1, 0, KX_CHANNEL, 0, "CHANNEL", "1 .. 9", "go to channel" }, { SDLK_2, 0, KX_CHANNEL, 1, 0, 0, 0 }, { SDLK_3, 0, KX_CHANNEL, 2, 0, 0, 0 }, { SDLK_4, 0, KX_CHANNEL, 3, 0, 0, 0 },
    { SDLK_5, 0, KX_CHANNEL, 4, 0, 0, 0 }, { SDLK_6, 0, KX_CHANNEL, 5, 0, 0, 0 }, { SDLK_7, 0, KX_CHANNEL, 6, 0, 0, 0 }, { SDLK_8, 0, KX_CHANNEL, 7, 0, 0, 0 }, { SDLK_9, 0, KX_CHANNEL, 8, 0, 0, 0 },
    { SDLK_k, K_CTL, KX_TYPING, 0, "CHANNEL", CTL " K", "musical typing: letters play notes" },
    { SDLK_TAB, 0, KX_PAD, B_R1, "PAGES", "TAB", "next page, SHIFT: previous" }, { SDLK_TAB, K_SH, KX_PAD, B_L1, 0, 0, 0 },
    { SDLK_F1, 0, KX_PAGE, 0, "PAGES", "F1 .. F7", "ARRANGE .. PERFORM" }, { SDLK_F2, 0, KX_PAGE, 1, 0, 0, 0 }, { SDLK_F3, 0, KX_PAGE, 2, 0, 0, 0 }, { SDLK_F4, 0, KX_PAGE, 3, 0, 0, 0 },
    { SDLK_F5, 0, KX_PAGE, 4, 0, 0, 0 }, { SDLK_F6, 0, KX_PAGE, 5, 0, 0, 0 }, { SDLK_F7, 0, KX_PAGE, 6, 0, 0, 0 },
    { SDLK_MINUS, 0, KX_ACT, ACT_ZOOM_OUT, "PAGES", "-  =", "zoom, or a smaller / bigger value" }, { SDLK_EQUALS, 0, KX_ACT, ACT_ZOOM_IN, 0, 0, 0 },
    { SDLK_MINUS, K_CTL, KX_SIZE, -1, "PAGES", CTL " -  =  0", "UI size" }, { SDLK_EQUALS, K_CTL, KX_SIZE, 1, 0, 0, 0 }, { SDLK_0, K_CTL, KX_SIZE, 0, 0, 0, 0 },
    { SDLK_F11, 0, KX_ACT, ACT_NONE, "PAGES", "F11", "full screen" },                                    /* main.c has the window */
    { SDLK_s, K_CTL, KX_ACT, ACT_SAVE, "SONG", CTL " S", "save" },
    { SDLK_o, K_CTL, KX_SONG, SR_NAMED_LOAD, "SONG", CTL " O  N", "open, new" }, { SDLK_n, K_CTL, KX_SONG, SR_NEW, 0, 0, 0 },
    { SDLK_COMMA, K_CTL, KX_ACT, ACT_SETTINGS, "SONG", CTL " ,", "settings" },
    { SDLK_q, K_CTL, KX_QUIT, 0, "SONG", CTL " Q", "quit" },
    { SDLK_UP, 0, KX_PAD, B_UP, "MOVE", "ARROWS", "move" }, { SDLK_DOWN, 0, KX_PAD, B_DOWN, 0, 0, 0 }, { SDLK_LEFT, 0, KX_PAD, B_LEFT, 0, 0, 0 }, { SDLK_RIGHT, 0, KX_PAD, B_RIGHT, 0, 0, 0 },
    { SDLK_UP, K_ALT, KX_HOLD_A, ACT_UP, "MOVE", "ALT ARROWS", "change the value (pad: hold A)" }, { SDLK_DOWN, K_ALT, KX_HOLD_A, ACT_DOWN, 0, 0, 0 }, { SDLK_LEFT, K_ALT, KX_HOLD_A, ACT_LEFT, 0, 0, 0 }, { SDLK_RIGHT, K_ALT, KX_HOLD_A, ACT_RIGHT, 0, 0, 0 },
    { SDLK_UP, K_SH, KX_LAYER, B_UP, "MOVE", "SHIFT ARROWS", "nudge, resize (pad: SELECT)" }, { SDLK_DOWN, K_SH, KX_LAYER, B_DOWN, 0, 0, 0 }, { SDLK_LEFT, K_SH, KX_LAYER, B_LEFT, 0, 0, 0 }, { SDLK_RIGHT, K_SH, KX_LAYER, B_RIGHT, 0, 0, 0 },
    { SDLK_RETURN, 0, KX_PAD, B_A, "MOVE", "ENTER", "pad A" }, { SDLK_KP_ENTER, 0, KX_PAD, B_A, 0, 0, 0 },
    { SDLK_x, 0, KX_PAD, B_X, "MOVE", "X  Y  [  ]", "pad X, Y, L3, R3" }, { SDLK_y, 0, KX_PAD, B_Y, 0, 0, 0 }, { SDLK_LEFTBRACKET, 0, KX_PAD, B_L3, 0, 0, 0 }, { SDLK_RIGHTBRACKET, 0, KX_PAD, B_R3, 0, 0, 0 },
    { SDLK_BACKQUOTE, 0, KX_PAD, B_SELECT, "MOVE", "`", "hold: the SELECT layer" },
    { SDLK_ESCAPE, 0, KX_ESC, 0, "MOVE", "ESC", "close, let go of the selection" },
    { SDLK_h, 0, KX_LIST, 0, "MOVE", "H", "this list" },
};
enum { NSHORTCUT = sizeof SHORTCUT / sizeof *SHORTCUT };
int g_ok_key;                                 /* an arrow with ALT: ok_held() for as long as the action runs */
static int8_t g_key_pad[SDL_NUM_SCANCODES];   /* the pad button a key went down as, + 1 */
static uint8_t g_key_note[SDL_NUM_SCANCODES]; /* the note it plays, + 1; and on which channel */
static uint8_t g_key_track[SDL_NUM_SCANCODES];
int keys_shortcuts(void) { return NSHORTCUT; }
int keys_shortcut(int i, const char **group, const char **keys, const char **what) { *group = SHORTCUT[i].group; *keys = SHORTCUT[i].keys; *what = SHORTCUT[i].what; return SHORTCUT[i].keys != NULL; }

/* the piano of musical typing: A row white, the row above black, as in Live and Logic */
static int typing_note(int k) {
    static const SDL_Keycode P[17] = { SDLK_a, SDLK_w, SDLK_s, SDLK_e, SDLK_d, SDLK_f, SDLK_t, SDLK_g, SDLK_y, SDLK_h, SDLK_u, SDLK_j, SDLK_k, SDLK_o, SDLK_l, SDLK_p, SDLK_SEMICOLON };
    for (int i = 0; i < 17; i++) if (P[i] == k) return i;
    return -1;
}
static int typing_key(int k, int sc, int repeat) {
    int n = typing_note(k);
    if (n >= 0) {
        const Track *tr = &g_song.tr[g_ui.track];
        int note = track_pads(tr) ? n < SA_PADS ? pad_note(tr, n) : -1 : clampi(12 * (g_ui.type_oct + 1) + n, 0, 127);
        if (repeat || note < 0 || g_key_note[sc]) return 1;
        g_key_note[sc] = (uint8_t)(note + 1); g_key_track[sc] = (uint8_t)g_ui.track; note_track(g_ui.track, 1, note, g_ui.type_vel);
        return 1;
    }
    if (k == SDLK_z || k == SDLK_x) { g_ui.type_oct = clampi(g_ui.type_oct + (k == SDLK_x ? 1 : -1), 0, 8); ui_toast("Typing: octave %d", g_ui.type_oct); return 1; }
    if (k == SDLK_c || k == SDLK_v) { g_ui.type_vel = clampi(g_ui.type_vel + (k == SDLK_v ? 12 : -12), 4, 127); ui_toast("Typing: velocity %d", g_ui.type_vel); return 1; }
    return 0;
}
static void key_escape(void) {
    if (g_ui.overlay || g_ui.mat_pick) { do_action(ACT_BACK); return; }
    if (g_ui.keys_list) { g_ui.keys_list = 0; return; }
    if (g_ui.gen_in) { g_ui.gen_in = 0; return; }
    if (g_ui.tab == TAB_ARRANGE) { group_clear(); g_ui.arr_sel_clip = -1; g_ui.arr_env = g_ui.arr_loop = g_ui.arr_chan = 0; g_ui.arr_edge = ACT_NONE; }
}
/* NAME AND SAVE: typed instead of picked letter by letter */
int keys_text(const char *text) {
    if (g_ui.overlay != OV_SETTINGS || name_cursor < 0) return 0;
    for (; *text; text++) {
        int c = strchr(alphabet, *text) ? *text : strchr(alphabet, toupper((unsigned char)*text)) ? toupper((unsigned char)*text) : 0;
        if (!c || name_cursor > (int)sizeof draft - 2) continue;
        draft[name_cursor] = (char)c; if (name_cursor < (int)sizeof draft - 2 && !draft[++name_cursor]) draft[name_cursor] = ' ';
    }
    g_ui.dirty = 1; return 1;
}
void keys_release_all(void) {                 /* the window lost the keyboard */
    for (int i = 0; i < SDL_NUM_SCANCODES; i++) if (g_key_note[i]) { note_track(g_key_track[i], 0, g_key_note[i] - 1, 0); g_key_note[i] = 0; }
    memset(g_key_pad, 0, sizeof g_key_pad);
}
int keys_held(int *notes, int max) { int n = 0; for (int i = 0; i < SDL_NUM_SCANCODES && n < max; i++) if (g_key_note[i]) notes[n++] = g_key_note[i] - 1; return n; }
void keys_up(int sc, double t) {
    if (sc < 0 || sc >= SDL_NUM_SCANCODES) return;
    if (g_key_note[sc]) { note_track(g_key_track[sc], 0, g_key_note[sc] - 1, 0); g_key_note[sc] = 0; }
    if (g_key_pad[sc]) { pad_release(g_key_pad[sc] - 1, t); g_key_pad[sc] = 0; }
}
/* 1 = done with it */
int g_keyboard = 1;
int keys_down(int k, int sc, int sdl_mod, int repeat, double t) {
    if (sc < 0 || sc >= SDL_NUM_SCANCODES) return 0;
    int mod = (sdl_mod & (KMOD_CTRL | KMOD_GUI) ? K_CTL : 0) | (sdl_mod & KMOD_SHIFT ? K_SH : 0) | (sdl_mod & KMOD_ALT ? K_ALT : 0);
    if (k == SDLK_PLUS || k == SDLK_KP_PLUS) { k = SDLK_EQUALS; mod &= ~K_SH; }
    if (k == SDLK_KP_MINUS) k = SDLK_MINUS;
    g_ui.dirty = 1;
    const int letters = (k >= SDLK_SPACE && k < 127) && !(mod & (K_CTL | K_ALT));
    const int naming = g_ui.overlay == OV_SETTINGS && name_cursor >= 0;
    if (naming && k == SDLK_BACKSPACE) { if (name_cursor > 0) { memmove(draft + name_cursor - 1, draft + name_cursor, sizeof draft - (size_t)name_cursor); name_cursor--; } return 1; }
    if (letters && naming) return 1;
    if (letters && g_ui.overlay == OV_BROWSER) return 1;                              /* they are typed into the search */
    if (g_ui.typing && !mod && !g_ui.overlay && !g_ui.mat_pick && typing_key(k, sc, repeat)) return 1;
    const Shortcut *s = NULL;
    for (int i = 0; i < NSHORTCUT && !s; i++) if (SHORTCUT[i].key == k && SHORTCUT[i].mod == mod) s = &SHORTCUT[i];
    if (!s) return 0;
    if (g_ui.keys_list && s->kind != KX_LIST && s->kind != KX_ESC) g_ui.keys_list = 0;
    if (repeat && !(s->kind == KX_HOLD_A || s->kind == KX_LAYER || s->kind == KX_SIZE || s->arg == ACT_ZOOM_IN || s->arg == ACT_ZOOM_OUT || s->arg == ACT_UNDO || s->arg == ACT_REDO || s->arg == ACT_REWIND || s->arg == ACT_FORWARD)) return 1;
    const int menu = g_ui.overlay || g_ui.mat_pick;
    if (menu && letters && s->kind != KX_PAD && s->arg != ACT_PLAY_STOP && s->arg != ACT_ZOOM_IN && s->arg != ACT_ZOOM_OUT) return 1;
    switch (s->kind) {
    case KX_ACT: if (s->arg != ACT_NONE) do_action(s->arg); break;
    case KX_PAD: if (!g_key_pad[sc] && !repeat) { g_key_pad[sc] = (int8_t)(s->arg + 1); pad_press(s->arg, t); } break;
    case KX_PAGE: g_ui.overlay = OV_NONE; g_ui.mat_pick = 0; page_open(s->arg); break;
    case KX_CUT: if (!menu) { do_action(ACT_COPY); do_action(ACT_DELETE); } break;
    case KX_ALL:
        if (menu) break;
        page_open(TAB_ARRANGE); group_clear();
        { int n = 0; for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used) { g_ui.arr_group[i] = 1; n++; } ui_toast("%d clips selected  \xC2\xB7  ESC lets go", n); }
        break;
    case KX_ESC: key_escape(); break;
    case KX_TYPING:
        g_ui.typing = !g_ui.typing; if (!g_ui.type_vel) { g_ui.type_vel = 100; g_ui.type_oct = 3; }
        ui_toast(g_ui.typing ? "Musical typing ON: A to ; play, Z X octave, C V velocity" : "Musical typing OFF: letters are shortcuts again"); break;
    case KX_LIST: g_ui.keys_list = !g_ui.keys_list; break;
    case KX_SONG: g_ui.overlay = OV_SETTINGS; g_ui.set_page = SET_SONG; g_ui.ov_sel = s->arg; g_ui.ov_scroll = 0; break;
    case KX_SIZE: ui_size_set(s->arg ? ui_size_step(s->arg) : 100); break;
    case KX_CHANNEL: if (s->arg < g_song.track_count) { g_ui.track = s->arg; arr_follow(); if (g_ui.tab == TAB_MIX) mix_select(g_ui.track); } break;
    case KX_QUIT: g_ui.quit = 1; break;
    case KX_HOLD_A: g_ok_key = 1; do_action(s->arg); g_ok_key = 0; break;
    case KX_LAYER: if (!menu) do_action(pad_action_for(LAYER_EDIT, s->arg)); break;
    }
    return 1;
}
