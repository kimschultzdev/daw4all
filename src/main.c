/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* main.c -- startup, input, the frame loop, and the offline test mode.
 *
 * Test mode (no window, no audio device, virtual time at 60 frames/s):
 *   D4A_TEST=1 D4A_RES=720x720 D4A_SECONDS=4 D4A_WAV=out.wav \
 *   D4A_SCRIPT="0:tab=2,0.5:tap=START,3:shot=a.png" ./build/daw4all.host
 * D4A_CLOCK0=<seconds> starts the test clock there: some handhelds' SDL clock counts from 1970.
 * Script commands (see run_cmd): tap=BTN, down=BTN, up=BTN, tab=n,
 * cursor=x.y, zoom=n, tempo=bpm, play, stop, click=0|1, shot=path, quit.
 * Everything the audio engine renders goes into the WAV, so a script can
 * check timing and sound without a device.
 */
#include "daw.h"
#include "sampler.h"
#include "wave.h"
#include "midiclock.h"
#include "../third_party/stb_image_write.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir_p(p) _mkdir(p)
#else
#define mkdir_p(p) mkdir(p, 0755)
#endif

static int    g_test;
static double g_vt;                 /* virtual time in test mode */
static char   g_data[1024];
static double g_t0;

void d4a_log(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "[%7.2f] ", now_seconds() - g_t0);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}
int envi(const char *k, int def) { const char *v = getenv(k); return v && *v ? atoi(v) : def; }
double g_event_wall;
static double g_slow, g_lost;
void test_slow(void) { if (g_test && g_slow > 0) { g_vt += g_slow; g_lost += g_slow; } }         /* test: "slow=1" = every action takes a second */
double now_seconds(void) {
    if (g_test) return g_vt;
    return (double)SDL_GetPerformanceCounter() / SDL_GetPerformanceFrequency();
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- analog sticks: -1000..1000 per axis, with a dead zone ------------------------ */
static void stick_set(int axis, int raw) {
    if (axis < 0 || axis > 3) return;
    int v = raw / 32;                                  /* -1024..1023 */
    const int dz = 120;                                /* centre dead zone (worn sticks drift) */
    v = v > dz ? (v - dz) * 1000 / (1024 - dz) : v < -dz ? (v + dz) * 1000 / (1024 - dz) : 0;
    v = clampi(v, -1000, 1000);
    if (atomic_load(&g_play.stick[axis]) != v) { atomic_store(&g_play.stick[axis], v); if (g_ui.tab == TAB_PERFORM || g_ui.tab == TAB_SYNTH || g_ui.tab == TAB_MATRIX || g_ui.rec) g_ui.dirty = 1; }
}
static int g_axis_map[4] = { 0, 1, 2, 3 };             /* native joystick axes: LX LY RX RY (D4A_AXES overrides) */

/* ---- pad --------------------------------------------------------------------------- */
static SDL_Joystick *g_joy;
static SDL_GameController *g_gc;
static int g_map[64];               /* native joystick index -> button */

static int pad_native(void) {
    const char *p = getenv("D4A_PAD");
    if (p && !strcmp(p, "native")) return 1;
    if (p && !strcmp(p, "gc")) return 0;
    return getenv("D4A_BTN_EAST") || getenv("D4A_BTN_START");
}
static void pad_config(void) {
    for (int i = 0; i < 64; i++) g_map[i] = -1;
    struct { const char *env; int def, btn; } m[] = {
        { "D4A_BTN_EAST", 1, B_A }, { "D4A_BTN_SOUTH", 0, B_B }, { "D4A_BTN_NORTH", 2, B_X }, { "D4A_BTN_WEST", 3, B_Y },
        { "D4A_BTN_L1", 4, B_L1 }, { "D4A_BTN_R1", 5, B_R1 }, { "D4A_BTN_L2", 6, B_L2 }, { "D4A_BTN_R2", 7, B_R2 },
        { "D4A_BTN_SELECT", 8, B_SELECT }, { "D4A_BTN_START", 9, B_START },
        { "D4A_BTN_L3", 11, B_L3 }, { "D4A_BTN_R3", 12, B_R3 },
        { "D4A_BTN_UP", 13, B_UP }, { "D4A_BTN_DOWN", 14, B_DOWN }, { "D4A_BTN_LEFT", 15, B_LEFT }, { "D4A_BTN_RIGHT", 16, B_RIGHT },
        { "D4A_BTN_FN", -1, B_FN },
    };
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) {
        int idx = envi(m[i].env, m[i].def);
        if (idx >= 0 && idx < 64) g_map[idx] = m[i].btn;
    }
}

/* As in decks4all, shared Guide/Back means SELECT. */
static int guide_button(void) {
    if (!g_gc) return -1;
    SDL_GameControllerButtonBind guide = SDL_GameControllerGetBindForButton(g_gc, SDL_CONTROLLER_BUTTON_GUIDE);
    SDL_GameControllerButtonBind back = SDL_GameControllerGetBindForButton(g_gc, SDL_CONTROLLER_BUTTON_BACK);
    return guide.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON && back.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON &&
           guide.value.button == back.value.button ? B_SELECT : B_FN;
}
/* A console pad has no FN: the left stick's click is FN while it is held, and L3 when only
 * tapped. With A, SELECT or START already down it is L3 at once, for their own shortcuts. */
static int console_fn(int b, int down, double t) {
    static int held;                    /* 1 = held as FN, 2 = and another button was used with it */
    static double since;
    if (b != B_L3) { if (down && held) held = 2; return 0; }
    if (down) {
        if (g_pad.down[B_A] || g_pad.down[B_SELECT] || g_pad.down[B_START]) return 0;
        held = 1; since = t;
        fn_source(FN_CONTROLLER, 1, t);
        return 1;
    }
    if (!held) return 0;
    int tap = held == 1 && t - since < 0.35;
    held = 0;
    fn_source(FN_CONTROLLER, 0, t);
    if (tap) { pad_press(B_L3, t); pad_release(B_L3, t); }
    return 1;
}
static void controller_edge(int b, int down, double t) {
    g_ui.kb_hints = 0;
    if (D4A_CONSOLE && console_fn(b, down, t)) return;
    if (b == B_FN) fn_source(FN_CONTROLLER, down, t);
    else if (down) pad_press(b, t);
    else pad_release(b, t);
}

static int key_button(SDL_Keycode k) {
    switch (k) {
    case SDLK_z: return B_A;   case SDLK_x: return B_B;   case SDLK_s: return B_X;   case SDLK_a: return B_Y;
    case SDLK_q: return B_L1;  case SDLK_w: return B_R1;  case SDLK_1: return B_L2;  case SDLK_2: return B_R2;
    case SDLK_3: return B_L3;  case SDLK_4: return B_R3;
    case SDLK_LSHIFT: case SDLK_RSHIFT: return B_SELECT;
    case SDLK_RETURN: case SDLK_SPACE: return B_START;
    case SDLK_UP: return B_UP; case SDLK_DOWN: return B_DOWN; case SDLK_LEFT: return B_LEFT; case SDLK_RIGHT: return B_RIGHT;
    }
    return -1;
}

/* ---- screen size ------------------------------------------------------------------- */
static void pick_logical(int pw, int ph, int *lw, int *lh) {
    *lw = pw; *lh = ph;
    if (ph < 400) { *lw = pw * 3 / 2; *lh = ph * 3 / 2; }    /* 480x320 -> 720x480 */
}
static int parse_res(const char *s, int *w, int *h) { return s && sscanf(s, "%dx%d", w, h) == 2 && *w > 0 && *h > 0; }

/* ---- test mode ---------------------------------------------------------------------- */
static SDL_Surface *g_shot_s;
static SDL_Renderer *g_shot_r;
static FILE *g_wav; static long g_wav_frames;

static void wav_header(FILE *f, long frames) {
    uint32_t data = (uint32_t)(frames * 4), rate = (uint32_t)g_rate;
    unsigned char h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data";
    uint32_t riff = 36 + data, br = rate * 4;
    memcpy(h + 4, &riff, 4); memcpy(h + 24, &rate, 4); memcpy(h + 28, &br, 4); memcpy(h + 40, &data, 4);
    fseek(f, 0, SEEK_SET); fwrite(h, 1, 44, f);
}
static void wav_write(const float *buf, int frames) {
    int16_t s[2048];
    for (int i = 0; i < frames * 2; i += 1024) {
        int n = frames * 2 - i < 1024 ? frames * 2 - i : 1024;
        for (int k = 0; k < n; k++) {
            float v = buf[i + k];
            v = v > 1 ? 1 : v < -1 ? -1 : v;
            s[k] = (int16_t)lrintf(v * 32767);
        }
        fwrite(s, 2, n, g_wav);
    }
    g_wav_frames += frames;
}

/* 1.24 test helpers: a simulated MIDI clock master (extclock=bpm, extstart, extcont,
 * extstop, extspp=sixteenths) and D4A_MIDILOG, a log of everything MIDI OUT would send */
static double g_xbpm, g_xnext, g_xjit;   /* extjitter=ms: each pulse's timestamp moves +-ms (USB / WiFi) */
static FILE *g_midilog;
static void ext_clock_feed(void) {
    static unsigned seed = 12345;
    while (g_xbpm > 0 && g_xnext <= g_vt + 1e-9) {
        seed = seed * 1103515245u + 12345u;
        double j = g_xjit * ((seed >> 8) % 2001 / 1000.0 - 1);
        mclk_byte(0xF8, g_xnext + j); g_xnext += 60.0 / (g_xbpm * 24);
    }
}

static void screenshot(const char *path) {
    ui_draw(g_shot_r, now_seconds());
    SDL_RenderPresent(g_shot_r);
    if (stbi_write_png(path, g_lay.W, g_lay.H, 4, g_shot_s->pixels, g_shot_s->pitch)) d4a_log("test: screenshot %s", path);
    else d4a_log("test: could not write %s", path);
}

static int name_button(const char *s) {
    for (int b = 0; b < B_COUNT; b++) if (!strcmp(BNAME[b], s)) return b;
    return -1;
}

static int name_action(const char *s) {
    for (int a = 0; a < NACT; a++) if (!strcmp(ACT_KEY[a], s)) return a;
    return -1;
}

static void run_cmd(char *c) {
    char *eq = strchr(c, '=');
    const char *v = eq ? eq + 1 : "";
    if (eq) *eq = 0;
    int x = 0, y = 0;
#define IS(k) (!strcmp(c, k))
    if (IS("slow"))       { g_slow = atof(v); return; }
    if (IS("tap"))        { int b = name_button(v); pad_press(b, g_vt); pad_release(b, g_vt); }
    else if (IS("down"))  pad_press(name_button(v), g_vt);
    /* mouse: mdown=x.y.button.clicks.mods, mmove=x.y.mods, mup, wheel=x.y.dx.dy.mods; ctl=id says where a control is */
    else if ((IS("mdown") || IS("mmove") || IS("wheel") || IS("ctl") || IS("arrgeo") || IS("rollgeo")) && (ui_draw(g_shot_r, now_seconds()), 0)) {}   /* where things are now */
    else if (IS("mdown")) { int q[5] = { 0, 0, 0, 1, 0 }; sscanf(v, "%d.%d.%d.%d.%d", q, q + 1, q + 2, q + 3, q + 4); pointer_down(q[0], q[1], q[2], q[3], q[4]); }
    else if (IS("mmove")) { int q[3] = { 0 }; sscanf(v, "%d.%d.%d", q, q + 1, q + 2); pointer_move(q[0], q[1], q[2]); }
    else if (IS("mup"))   pointer_up();
    else if (IS("wheel")) { int q[5] = { 0 }; sscanf(v, "%d.%d.%d.%d.%d", q, q + 1, q + 2, q + 3, q + 4); pointer_wheel(q[0], q[1], q[2], q[3], q[4]); }
    else if (IS("ctl"))   { const UiControl *c = ui_input_find(&g_ui_input, atoi(v)); if (c) d4a_log("test: control %s at %d %d %d %d", v, c->rect.x, c->rect.y, c->rect.w, c->rect.h); else d4a_log("test: control %s is not there", v); }
    else if (IS("arrgeo")) d4a_log("test: arrange %d %d %d %d %d %d", g_arr_geo.x, g_arr_geo.y, g_arr_geo.bar_w, g_arr_geo.rh, g_arr_geo.bar, g_arr_geo.first);
    else if (IS("rollgeo")) d4a_log("test: roll %d %d %d %d %d %d %d %d", g_roll_geo.x, g_roll_geo.y, g_roll_geo.cw, g_roll_geo.rh, g_roll_geo.step, g_roll_geo.top, g_roll_geo.lane_y, g_roll_geo.lane_h);
    /* keys: key=ctrl+shift+z taps, keydown= / keyup= hold */
    else if (IS("key") || IS("keydown") || IS("keyup")) {
        int mod = 0; const char *n = v;
        for (;;) { if (!strncmp(n, "ctrl+", 5)) { mod |= KMOD_LCTRL; n += 5; } else if (!strncmp(n, "shift+", 6)) { mod |= KMOD_LSHIFT; n += 6; } else if (!strncmp(n, "alt+", 4)) { mod |= KMOD_LALT; n += 4; } else break; }
        SDL_Keycode k = !strcmp(n, "comma") ? SDLK_COMMA : SDL_GetKeyFromName(n); int sc = SDL_GetScancodeFromKey(k);
        g_ui.kb_hints = 1;
        if (!IS("keyup") && !keys_down(k, sc, mod, 0, g_vt)) d4a_log("test: key %s does nothing", v);
        if (!IS("keydown")) keys_up(sc, g_vt);
    }
    else if (IS("text")) keys_text(v);
    else if (IS("route")) { int q[3] = { 0 }; sscanf(v, "%d.%d.%d", q, q + 1, q + 2); g_ui.mat_row = q[0]; g_ui.mat_col = q[1]; g_ok_key = 1; do_action(q[2] > 0 ? ACT_RIGHT : ACT_LEFT); g_ok_key = 0; }
    else if (IS("dst"))   d4a_log("test: dst %d", g_song.tr[g_ui.track].mod[g_ui.mat_row].dst);
    else if (IS("page"))  d4a_log("test: page %d", g_ui.tab);
    else if (IS("sel"))   g_ui.ov_sel = atoi(v);
    else if (IS("notes")) { int n[16], c = keys_held(n, 16); char b[80] = ""; for (int i = 0; i < c; i++) snprintf(b + strlen(b), sizeof b - strlen(b), " %d", n[i]); d4a_log("test: held%s", b); }
    else if (D4A_CONSOLE && IS("cdown")) controller_edge(name_button(v), 1, g_vt);   /* as the pad driver sends it */
    else if (D4A_CONSOLE && IS("cup"))   controller_edge(name_button(v), 0, g_vt);
    else if (D4A_CONSOLE && IS("padstate"))
        fprintf(stderr, "padstate layer=%d tab=%d track=%d armed=%d pads=%d page=%d\n", g_pad.down[B_FN] ? LAYER_FN : 0, g_ui.tab, g_ui.track,
                g_song.tr[g_ui.track].armed, g_ui.pads, g_ui.set_page);
    else if (IS("up"))    pad_release(name_button(v), g_vt);
    else if (IS("act"))   { int a = name_action(v); if (a > 0) do_action(a); }
    else if (IS("tab"))   g_ui.tab = clampi(atoi(v), 0, NTABS - 1);
    else if (IS("track")) g_ui.track = clampi(atoi(v), 0, g_song.track_count - 1);
    else if (IS("bar"))   { g_ui.bar = atoi(v); g_ui.arr_sub = 0; }
    else if (IS("clip"))  g_ui.clip = clip_at(g_ui.track, atoi(v) * BAR_TICKS);
    else if (IS("cell"))  { sscanf(v, "%d.%d", &x, &y); g_ui.step = x; g_ui.pitch = y; }
    else if (IS("lane"))  g_ui.lane = atoi(v);
    else if (IS("cut"))   g_ui.cut_field = atoi(v);
    else if (IS("syn"))   { sscanf(v, "%d.%d", &x, &y); g_ui.syn_row = x; g_ui.syn_col = y; }
    else if (IS("mix"))   { sscanf(v, "%d.%d", &x, &y); g_ui.mix_ch = x; g_ui.mix_row = y; }
    else if (IS("perf"))  g_ui.perf_col = atoi(v);
    else if (IS("pads"))  g_ui.pads = atoi(v);
    else if (IS("zoom"))  g_ui.zoom = clampi(atoi(v), 0, 5);
    else if (IS("overlay")) {
        if (!strcmp(v, "plugins")) { g_ui.tab = TAB_SYNTH; g_ui.syn_row = 0; do_action(ACT_OK); }   /* opens the browser like a player would */
        else { g_ui.overlay = !strcmp(v, "browser") ? OV_BROWSER : !strcmp(v, "settings") ? OV_SETTINGS : OV_NONE; g_ui.ov_sel = 0; }
    }
    /* plug=engine/preset: put a plugin on the current track */
    else if (IS("plug")) { int e = 0, pr = 0; sscanf(v, "%d/%d", &e, &pr); song_lock(); track_set_engine(g_ui.track, clampi(e, 0, NENGINES - 1), pr); song_unlock(); }
    /* 1.15: engine=0|1 (LITE / WAVE), wpre=preset (WAVE, current track), gen=track/mode/part
     * (mode 1.. = GM_* + 1 in gen_view.h, 0 = off), genrow=row.col,
     * genturn=knob/delta, print=track, warp (the selected audio clip, as ARRANGE does) */
    else if (IS("engine")) { g_wave_mode = atoi(v) ? 1 : 0; g_wave_legacy = 0; wave_first_channels(g_wave_mode); wave_sync(); d4a_log("test: engine %s, %d WAVE channel(s)", g_wave_mode ? "WAVE" : "LITE", wave_count()); }
    else if (IS("wpre") && g_song.tr[g_ui.track].engine <= ENG_PLUCK) {      /* the nth WAVE4ALL sound of the channel's category */
        Track *tr = &g_song.tr[g_ui.track], n = *tr;
        if (wave_apply(&n, g_ui.track, plg_id(PLG_WAVE, tr->engine, atoi(v)))) { song_lock(); *tr = n; song_unlock(); }
        d4a_log("test: track %d WAVE preset %s", g_ui.track, plg_track_name(tr)); }
    else if (IS("waves")) {     /* what each channel is set to and what it plays */
        for (int t = 0; t < g_song.track_count; t++)
            d4a_log("test: ch %d | %s | %s | plays %s", t, PLG_NAME[plg_of(&g_song.tr[t])], plg_track_name(&g_song.tr[t]),
                    wave_has(t) ? wave_preset_name(wave_loaded(t)) : "-"); }
    else if (IS("gen"))   { int t = 0, m = 0, pp = 0; sscanf(v, "%d/%d/%d", &t, &m, &pp); t = clampi(t, 0, g_song.track_count - 1);
                            song_lock(); g_song.tr[t].gen = (uint8_t)clampi(m, 0, 7); g_song.tr[t].gen_part = (uint8_t)clampi(pp, 0, 8); song_unlock();
                            d4a_log("test: track %d GEN %s", t, m ? gen_mode_name(m - 1) : "off"); }
    else if (IS("genrow")) { sscanf(v, "%d.%d", &x, &y); g_ui.gen_row = x; g_ui.gen_col = y; }
    else if (IS("genturn")) { sscanf(v, "%d/%d", &x, &y); int t = g_ui.track; if (g_song.tr[t].gen) gen_turn(g_song.tr[t].gen - 1, x, y); }
    else if (IS("genstate")) {               /* what the GEN tab shows: cursor, focused step, knobs, settings */
        static GenView gv;
        int m = g_song.tr[g_ui.track].gen - 1, st = 0;
        char help[80] = "";
        for (int b = 0; b < B_COUNT; b++) if (gen_shortcut(b)) snprintf(help + strlen(help), sizeof help - strlen(help), "%s ", BNAME[b]);
        if (m < 0) d4a_log("genstate mode=OFF|in=0|help=%s|knobs=|sets=", help);
        else {
            char lb[4][16], vl[4][16], ks[160] = "", ss[160] = "", extra[420] = ""; int pc[4];
            gen_view(m, &gv); gen_knobs(m, lb, vl, pc);
            for (int i = 0; i < 4; i++) snprintf(ks + strlen(ks), sizeof ks - strlen(ks), "%s:%s;", lb[i], vl[i]);
            for (int i = 0; i < gv.nset; i++) snprintf(ss + strlen(ss), sizeof ss - strlen(ss), "%s:%s;", gv.set_label[i], gv.set_value[i]);
            if (m == GM_HARMONY) {
                const S4AMoodsView *h = &gv.e.moods;
                char dg[160] = "", ch[160] = "";
                for (int i = 0; i < h->nprog; i++) {
                    snprintf(dg + strlen(dg), sizeof dg - strlen(dg), "%s%s", i ? " " : "", gv.degree[i]);
                    snprintf(ch + strlen(ch), sizeof ch - strlen(ch), "%s%s", i ? " " : "", gv.name[i]);
                }
                snprintf(extra, sizeof extra, "|now=%d|roman=%s|symbol=%s|degrees=%s|chords=%s", h->ci, h->roman, h->symbol, dg, ch);
            }
            const S4AStepView *sv = &gv.e.seq.st[g_ui.gen_trk][g_ui.gen_step]; st = m == GM_STEPS;
            d4a_log("genstate mode=%s|in=%d|row=%d|col=%d|box=%d|track=%d|step=%d|on=%d|note=%d|vel=%d|mute=%d|hash=%08x|help=%s|nick=%s%s|knobs=%s|sets=%s",
                    gen_mode_name(m), gen_inside(), g_ui.gen_row, g_ui.gen_col, g_ui.gen_box, g_ui.gen_trk, g_ui.gen_step,
                    st && sv->on, st ? sv->note : 0, st ? sv->vel : 0, st && gv.e.seq.tr[g_ui.gen_trk].mute, gen_hash(), help, gv.nickname, extra, ks, ss);
        }
    }
    else if (IS("print")) { int t = clampi(atoi(v), 0, g_song.track_count - 1); int ci = gen_print(t, 4);
                            d4a_log("test: PRINT track %d -> clip %d, %d notes", t, ci, ci >= 0 ? g_song.clip[ci].nnotes : 0); }
    else if (IS("warp") && g_ui.clip >= 0) { char m[96] = ""; int w = edit_warp(g_ui.clip, m, sizeof m); audio_clip_render(g_ui.clip);
                            d4a_log("test: warp %s (len %d bars, stretch %.3f)", w ? m : "not a loop", g_song.clip[g_ui.clip].len / BAR_TICKS, g_song.clip[g_ui.clip].ed.stretch); }
    else if (IS("sound")) { int pl = 0, cat = 0, row = 0; sscanf(v, "%d/%d/%d", &pl, &cat, &row);      /* plugin/category/row of the preset menu */
                            int ok = sound_put(g_ui.track, pl, plg_id(pl, cat, row)); d4a_log("test: sound %s | %s%s", PLG_NAME[clampi(pl, 0, NPLG - 1)], plg_track_name(&g_song.tr[g_ui.track]), ok ? "" : " (not changed)"); }
    else if (IS("trim"))  { song_lock(); g_song.tr[g_ui.track].trim = (int8_t)clampi(atoi(v), -48, 24); song_unlock(); }
    else if (IS("sounds")) {    /* the whole preset menu: plugin/category/row, engine, name */
        for (int pl = 0; pl < NPLG; pl++) for (int c = plg_cats(pl) > 1; c < plg_cats(pl); c++) for (int i = 0; i < plg_count(pl, c); i++)
            d4a_log("test: menu %d/%d/%d | %d | %d | %s", pl, c, i, plg_cat_engine(pl, c), plg_id(pl, c, i) % 256, plg_name(pl, plg_id(pl, c, i))); }
    else if (IS("lufs")) d4a_log("test: LUFS-M x10 %d", master_lufs10());
    else if (IS("peaks")) {     /* the loudest sample of every channel and the master since the last time, in dB */
        char s[240] = ""; for (int t = 0; t < NMETERS; t++) { if (t >= g_song.track_count && t < MAX_TRACKS) continue;
            float pk = atomic_exchange(&g_play.peak[t], 0) / 1000.f; snprintf(s + strlen(s), sizeof s - strlen(s), " %.1f", pk > 0 ? 20 * log10f(pk) : -99.f); }
        d4a_log("test: peaks%s", s); }
    else if (IS("pstate")) { const Track *tr = &g_song.tr[g_ui.track]; const int id = plg_id(g_ui.pb_plug, g_ui.pb_cat, g_ui.pb_pre);      /* the preset menu: what it shows, what the channel has */
        d4a_log("test: pstate shown[%s %s] has[%s %s]", PLG_NAME[clampi(g_ui.pb_plug, 0, NPLG - 1)], plg_name(g_ui.pb_plug, id), PLG_NAME[plg_of(tr)], plg_track_name(tr)); }
    else if (IS("setpage")) { g_ui.set_page = atoi(v); g_ui.ov_sel = 0; }
    else if (IS("stick")) { sscanf(v, "%d.%d", &x, &y); if (x >= 0 && x < 4) atomic_store(&g_play.stick[x], y); }
    else if (IS("demo"))  { song_demo(); demo_load_audio(); track_clamp_ui(); }
    else if (IS("addtrack")) { int nt = song_add_track(); if (nt >= 0) { g_ui.track = nt; g_ui.mix_ch = nt; track_clamp_ui(); } }
    else if (IS("deltrack")) { song_delete_track(g_ui.track); track_clamp_ui(); }
    else if (IS("movetrack")) { g_ui.track = song_move_track(g_ui.track, atoi(v)); track_clamp_ui(); }
    else if (IS("strips")) mix_log();
    else if (IS("launched")) d4a_log("test: launched %d pending %d at %.0f", atomic_load(&g_play.ln_mode[g_ui.track]), atomic_load(&g_play.ln_pend[g_ui.track]), atomic_load(&g_play.tick_x1000) / 1000.0);
    else if (IS("tracks")) d4a_log("tracks: %d", g_song.track_count);
    else if (IS("undopush")) undo_push(0);
    else if (IS("new"))   { song_new(); track_clamp_ui(); g_ui.clip = -1; g_ui.arr_sel_clip = -1; }
    else if (IS("sample")) { int si = sample_load(v); if (si >= 0) { song_lock(); int ci = clip_alloc(g_ui.track, g_ui.bar * BAR_TICKS, 2 * BAR_TICKS, CLIP_AUDIO); if (ci >= 0) g_song.clip[ci].sample = (int16_t)si; song_unlock(); if (ci >= 0) { audio_clip_render(ci); g_ui.clip = ci; } } }
    else if (IS("sampler")) { if (sample_load(v) >= 0) { song_lock(); track_set_engine(g_ui.track, ENG_SAMPLER, 0); song_unlock(); g_ui.dirty = 1; } }
    /* aedit=semis/keylock/stretch/reverse: set the selected audio clip's edits directly */
    else if (IS("aedit") && g_ui.clip >= 0) { int se = 0, kl = 0, rv = 0; float st = 1; sscanf(v, "%d/%d/%f/%d", &se, &kl, &st, &rv);
        song_lock(); AudioEdit *e = &g_song.clip[g_ui.clip].ed; e->semis = (int8_t)se; e->keylock = (uint8_t)kl; e->stretch = st; e->reverse = (uint8_t)rv; song_unlock();
        audio_clip_render(g_ui.clip); }
    /* param=track/param/value (0..127), solo=track */
    else if (IS("param")) { int t = 0, k = 0, pv = 0; sscanf(v, "%d/%d/%d", &t, &k, &pv); song_lock(); g_song.tr[clampi(t, 0, g_song.track_count - 1)].p[clampi(k, 0, NPARAMS - 1)] = (uint8_t)clampi(pv, 0, 127); song_unlock(); }
    /* master=volume/comp (0..127): the master strip, for the stem test */
    else if (IS("master")) { sscanf(v, "%d/%d", &x, &y); song_lock(); g_song.master_vol = (uint8_t)clampi(x, 0, 127); g_song.comp = (uint8_t)clampi(y, 0, 127); song_unlock(); }
    else if (IS("solo"))  { song_lock(); g_song.tr[clampi(atoi(v), 0, g_song.track_count - 1)].solo = 1; song_unlock(); }
    else if (IS("save"))  { song_save(v); }
    else if (IS("load"))  { cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 }); if (song_load(v) == 0) { track_clamp_ui(); g_ui.clip = -1; g_ui.arr_sel_clip = -1; ui_toast("Loaded"); } else ui_toast("Load failed"); }
    else if (IS("link"))  { link_enable(atoi(v)); if (atoi(v)) link_set_tempo(g_song.bpm); }
    else if (IS("export")) export_wav(v, 0, 16 * BAR_TICKS);
    else if (IS("stems")) { mkdir_p(v); char m[1200]; snprintf(m, sizeof m, "%s/MIX.wav", v); int ns = 0;
                            int ok = export_render(m, v, 0, song_end(), &ns) == 0; d4a_log("test: stems %s, %d stems, end %d ticks", ok ? "OK" : "FAILED", ns, song_end()); }
    else if (IS("midiexport")) { char m[240]; int k = midi_file_export(v, m, sizeof m); d4a_log("test: midiexport %d: %s", k, m); }
    else if (IS("midiimport")) { char m[240]; int k = midi_file_import(v, 0, m, sizeof m); track_clamp_ui(); d4a_log("test: midiimport %d: %s", k, m); }
    else if (IS("uisize")) { if (atoi(v)) ui_size_set(atoi(v)); else ui_size_set(ui_size_step(*v == '+' ? 1 : -1)); d4a_log("test: ui size %d unit %d", g_ui_config.size, g_lay.u); }
    else if (IS("theme")) { extern void theme_set(int); theme_set(atoi(v)); }
    else if (IS("pad"))   { g_ui.sa_pad = clampi(atoi(v), 0, SLICE_MOST - 1); g_ui.sa_bank = g_ui.sa_pad / 8; }
    else if (IS("held"))  { extern int synth_held(void); d4a_log("test: held %d", synth_held()); }
    else if (IS("notes")) { int nn = 0, nc = 0; for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].kind == CLIP_MIDI) { nc++; nn += g_song.clip[i].nnotes; }
                            d4a_log("test: notes %d in %d clips, %d channels, %.2f BPM", nn, nc, g_song.track_count, g_song.bpm); }
    else if (IS("midiclock")) atomic_store(&g_midi_clock, clampi(atoi(v), MCLK_OFF, MCLK_FOLLOW));
    else if (IS("extclock")) { g_xbpm = atof(v); g_xnext = g_vt; }
    else if (IS("extjitter")) g_xjit = atof(v) / 1000.0;
    else if (IS("extstart") && (ext_clock_feed(), 1)) mclk_byte(0xFA, g_vt);
    else if (IS("extcont") && (ext_clock_feed(), 1))  mclk_byte(0xFB, g_vt);
    else if (IS("extstop") && (ext_clock_feed(), 1))  mclk_byte(0xFC, g_vt);
    else if (IS("extspp") && (ext_clock_feed(), 1))   mclk_spp(atoi(v), g_vt);
    else if (IS("mstate")) d4a_log("test: mstate t=%.4f tick=%.3f bpm=%.3f playing=%d", g_vt, atomic_load(&g_play.tick_x1000) / 1000.0,
                                   atomic_load(&g_play.bpm_x100) / 100.0, atomic_load(&g_play.playing));
    else if (IS("tempo")) { song_lock(); g_song.bpm = (float)atof(v); song_unlock(); cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, atof(v) }); }
    else if (IS("play"))  cmd_send((Cmd){ CMD_PLAY, 0, 0, 0, 0 });
    else if (IS("stop"))  cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 });
    else if (IS("locate")) cmd_send((Cmd){ CMD_LOCATE, 0, 0, 0, atof(v) * BAR_TICKS });
    else if (IS("clicksnd")) atomic_store(&g_click_snd, clampi(atoi(v), 0, NCLICK - 1));
    else if (IS("clickvol")) atomic_store(&g_click_vol, clampi(atoi(v), 0, 10));
    else if (IS("click")) { cmd_send((Cmd){ CMD_METRONOME, atoi(v), 0, 0, 0 }); atomic_store(&g_play.metronome, atoi(v)); }
    else if (IS("kb"))    g_ui.kb_hints = atoi(v);
    else if (IS("swing")) { song_lock(); g_song.swing = (uint8_t)clampi(atoi(v), 50, 75); song_unlock(); }
    else if (IS("chswing")) { sscanf(v, "%d/%d", &x, &y); if (x >= 0 && x < MAX_TRACKS) { song_lock(); g_song.tr[x].swing = (uint8_t)(y ? clampi(y, 50, 75) : 0); song_unlock(); } }
    else if (IS("countin")) rec_prefs(atoi(v), -1, -1);
    else if (IS("recmode")) rec_prefs(-1, atoi(v), -1);
    else if (IS("recq"))    rec_prefs(-1, -1, atoi(v));
    else if (IS("tour"))    tour_start();
    else if (IS("mapsave")) mapping_save(v);
    else if (IS("noteon"))  { sscanf(v, "%d/%d", &x, &y); note_live(1, x, y ? y : 100); }
    else if (IS("noteoff")) note_live(0, atoi(v), 0);
    else if (IS("toast")) ui_toast("%s", v);
    else if (IS("shot"))  screenshot(v);
    else if (IS("docs"))  { if (docs_write(v)) d4a_log("test: cannot write %s", v); }
    else if (IS("drawbench")) {              /* milliseconds a frame of this page takes to draw */
        Uint64 t0 = SDL_GetPerformanceCounter(); int n = atoi(v) > 0 ? atoi(v) : 50;
        for (int i = 0; i < n; i++) { ui_draw(g_shot_r, now_seconds()); SDL_RenderFlush(g_shot_r); }
        d4a_log("test: page %d draws in %.2f ms", g_ui.tab, 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / (double)SDL_GetPerformanceFrequency() / n);
    }
    else if (IS("quit"))  g_ui.quit = 1;
    else d4a_log("test: unknown command '%s'", c);
#undef IS
}

static int test_main(int lw, int lh) {
    g_shot_s = SDL_CreateRGBSurfaceWithFormat(0, lw, lh, 32, SDL_PIXELFORMAT_ABGR8888);
    g_shot_r = g_shot_s ? SDL_CreateSoftwareRenderer(g_shot_s) : NULL;
    if (!g_shot_r || ui_init(g_shot_r) != 0) { d4a_log("test: renderer failed: %s", SDL_GetError()); return 1; }
    const char *wav = getenv("D4A_WAV");
    if (wav && !(g_wav = fopen(wav, "wb"))) d4a_log("test: cannot write %s", wav);
    if (g_wav) wav_header(g_wav, 0);
    const char *ml = getenv("D4A_MIDILOG");
    if (ml && *ml && !(g_midilog = fopen(ml, "w"))) d4a_log("test: cannot write %s", ml);
    char *script = strdup(getenv("D4A_SCRIPT") ? getenv("D4A_SCRIPT") : "");
    double end = envi("D4A_SECONDS", 2);
    if (getenv("D4A_CLOCK0")) g_t0 = atof(getenv("D4A_CLOCK0"));
    const int fps = 60, per = g_rate / fps;
    float *buf = malloc(sizeof(float) * 2 * per);
    char *next = script;
    for (int frame = 0; !g_ui.quit; frame++) {
        double at = (double)frame / fps;              /* script time; the clock may start elsewhere */
        g_vt = g_t0 + at + g_lost;
        if (at > end) break;
        /* run every command whose time has come ("t:cmd,t:cmd") */
        while (next && *next) {
            char *colon = strchr(next, ':');
            if (!colon || atof(next) > at + 1e-9) break;
            char *comma = strchr(colon + 1, ',');
            if (comma) *comma = 0;
            run_cmd(colon + 1);
            next = comma ? comma + 1 : NULL;
        }
        pad_tick(g_vt);
        edit_tick(g_vt);
        ext_clock_feed();
        audio_render(buf, per);
        audio_test_input(per);
        midi_out_drain_log(g_midilog);
        if (g_wav) wav_write(buf, per);
    }
    if (g_midilog) fclose(g_midilog);
    if (g_wav) { wav_header(g_wav, g_wav_frames); fclose(g_wav); d4a_log("test: wrote %s (%.2f s)", wav, (double)g_wav_frames / g_rate); }
    free(buf); free(script);
    return 0;
}

/* long exports (stems) draw a frame now and then so the screen shows they are working */
static SDL_Renderer *g_main_r;
static void logical_pointer(SDL_Renderer *r, int wx, int wy, int *x, int *y) {
    float lx = 0, ly = 0;
    SDL_RenderWindowToLogical(r, wx, wy, &lx, &ly);
    *x = (int)lx; *y = (int)ly;
}
static int pointer_mods(void) { int m = SDL_GetModState(); return (m & KMOD_SHIFT ? 1 : 0) | (m & (KMOD_CTRL | KMOD_GUI) ? 2 : 0) | (m & KMOD_ALT ? 4 : 0); }
static void export_progress(double f) {
    if (!g_main_r) return;
    ui_toast("Exporting... %d %%", (int)(f * 100));
    ui_draw(g_main_r, now_seconds());
    SDL_RenderPresent(g_main_r);
    SDL_PumpEvents();
}

#ifdef __ANDROID__
/* Android may end an app in the background without telling it: save on the way there. SDL
 * sends this from SDL_PumpEvents(), so it runs on the main thread. */
static int background_save(void *ud, SDL_Event *e) {
    (void)ud;
    if (e->type == SDL_APP_WILLENTERBACKGROUND) { edit_quit(); d4a_log("in the background: saved"); }
    return 1;
}
#endif

/* ---- main ---------------------------------------------------------------------------- */
int g_notelog;
int main(int argc, char **argv) {
    { extern int synth_selftest(void); if (getenv("D4A_PLUGTEST")) return synth_selftest() ? 0 : 1; }
    g_notelog = getenv("D4A_NOTELOG") != NULL;
    { extern int synth_preset_stats(void); if (getenv("D4A_PRESETSTAT")) return synth_preset_stats() ? 0 : 1; }
    (void)argc; (void)argv;
    if (D4A_APP) console_init();
    g_test = envi("D4A_TEST", 0);
    if (!g_test) g_t0 = now_seconds();
    d4a_log("daw4all %s -- %s", D4A_VERSION, D4A_CREDIT);
    device_registry_init(&g_device_registry);
    device_registry_register_builtins(&g_device_registry);
    mapping_defaults();

    int pw = 720, ph = 720, lw, lh;
#ifdef __ANDROID__
    g_keyboard = 1;                       /* pads arrive as pads there, so keys are a real keyboard */
#else
    g_keyboard = !envi("D4A_HANDHELD", 0);
#endif
    if (g_test) {
        if (SDL_Init(SDL_INIT_EVENTS) != 0) { d4a_log("SDL_Init: %s", SDL_GetError()); return 1; }
        parse_res(getenv("D4A_RES"), &pw, &ph);
        pick_logical(pw, ph, &lw, &lh);
        audio_init(envi("D4A_RATE", 44100), 512, 0);
        const char *dd = getenv("D4A_DATA");
        snprintf(g_data, sizeof g_data, "%s", dd && *dd ? dd : "build/test-data");
        mkdir_p(g_data);
        ui_config_defaults(&g_ui_config);
        { char cp[1200]; snprintf(cp, sizeof cp, "%s/settings.conf", g_data); ui_config_load(&g_ui_config, cp); }
        layout_compute(lw, lh);
        mapping_load(g_data);
        edit_init(g_data);
        if (envi("D4A_DEMO", 1)) { song_demo(); demo_load_audio(); }   /* tests start from the demo, not an autosave */
        if (getenv("D4A_ENGINE")) {                /* 1.15 bench: D4A_ENGINE=1 = WAVE, D4A_WAVEMAX = channels */
            g_wave_mode = envi("D4A_ENGINE", 0) ? 1 : 0;
            wave_set_max(envi("D4A_WAVEMAX", wave_max()));
            wave_first_channels(g_wave_mode);
            for (int t = 0; t < g_song.track_count; t++) if (g_song.tr[t].wave) wave_apply(&g_song.tr[t], t, wave_sound(&g_song.tr[t]));
            wave_sync();
            d4a_log("bench: engine %s, %d WAVE channel(s)", g_wave_mode ? "WAVE" : "LITE", wave_count());
        }
        if (envi("D4A_GEN", 0)) {                  /* 1.15 bench: GEN on the PAD channel (MOODS) */
            g_song.tr[3].gen = 3;
            d4a_log("bench: GEN MOODS on channel 4");
        }
        if (envi("D4A_KIT", 0)) {
            track_set_engine(0, ENG_SA, 0);
            g_song.tr[0].gen = 7;
            d4a_log("bench: sample4all CLUB KIT + DRUMMER");
        }
        if (envi("D4A_BENCH", 0)) {                /* engine benchmark: no window, no audio device */
            int secs = envi("D4A_BENCH", 10);
            int frames = secs * g_rate;
            float *buf = malloc(sizeof(float) * 2 * 512);
            const char *sp = getenv("D4A_SONG");     /* any song file; D4A_LOOP=1 goes round it, D4A_LOOP=n round its last n bars */
            if (sp && song_load(sp) != 0) { d4a_log("bench: cannot load %s", sp); return 1; }
            for (int t = 0; t < MAX_TRACKS; t++) wave_sync();
            kits_sync(); sounds_sync(1);
            int lp = envi("D4A_LOOP", 0), end = 0;
            for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].start + g_song.clip[i].len > end) end = g_song.clip[i].start + g_song.clip[i].len;
            if (lp && end > 0) { g_song.loop_on = 1; g_song.loop_start = lp > 1 && lp * BAR_TICKS < end ? end - lp * BAR_TICKS : 0; g_song.loop_len = end - g_song.loop_start; } else g_song.loop_on = 0;
            audio_offline_start(lp ? g_song.loop_start : 0);
            g_parts_on = envi("D4A_PARTS", 0);
            Uint64 t0 = SDL_GetPerformanceCounter();
            int maxv = 0;
            double worst = 0;                    /* the dearest block: one above 100 % is a crackle, whatever the average says */
            for (int done = 0; done < frames; done += 512) {
                Uint64 b0 = SDL_GetPerformanceCounter();
                audio_render(buf, 512);
                double b = (double)(SDL_GetPerformanceCounter() - b0);
                if (b > worst) worst = b;
                int v = synth_active();
                if (v > maxv) maxv = v;
            }
            double wall = (double)(SDL_GetPerformanceCounter() - t0) / SDL_GetPerformanceFrequency();
            d4a_log("bench: %.1f s audio in %.2f s (%.1fx realtime), max %d voices", (double)frames / g_rate, wall, (double)frames / g_rate / wall, maxv);
            d4a_log("bench: load %.1f %%, worst block %.1f %%", 100 * wall * g_rate / frames, 100 * worst / SDL_GetPerformanceFrequency() * g_rate / 512);
            if (g_parts_on) {                        /* % of real time on the thread that waits for the others */
                static const char *const N[NPARTS_T] = { "parameters", "notes", "voices", "strips", "returns", "master" };
                for (int k = 0; k < NPARTS_T; k++) d4a_log("bench: %-10s %6.3f %%", N[k], 100 * g_parts[k] / SDL_GetPerformanceFrequency() / secs);
            }
            free(buf);
            audio_close(); kits_close(); sounds_close(); wave_spare_wait();
            SDL_Quit();
            return 0;
        }
        int rc = test_main(lw, lh);
        audio_close(); kits_close(); sounds_close(); wave_spare_wait();
        SDL_Quit();
        return rc;
    }

    int handheld = envi("D4A_HANDHELD", 0);
    int native = pad_native();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");               /* the first finger is the mouse: pointer.c serves both */
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");      /* Back closes menus, see SDLK_AC_BACK */
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");     /* tilting the device must not move the sticks */
    SDL_AddEventWatch(background_save, NULL);
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS
                 | (native ? 0 : SDL_INIT_GAMECONTROLLER)) != 0) {
        d4a_log("SDL_Init: %s", SDL_GetError()); return 1;
    }
    /* data folder: D4A_DATA (the launcher sets it) or the per-user folder */
    const char *dd = getenv("D4A_DATA");
    if (dd && *dd) { snprintf(g_data, sizeof g_data, "%s", dd); mkdir_p(g_data); }
    else { char *p = SDL_GetPrefPath("kimschultz", "daw4all"); snprintf(g_data, sizeof g_data, "%s", p ? p : "."); SDL_free(p); }
    size_t dl = strlen(g_data);
    if (dl > 1 && (g_data[dl - 1] == '/' || g_data[dl - 1] == '\\')) g_data[dl - 1] = 0;
#ifdef _WIN32
    for (char *c = g_data; *c; c++) if (*c == '\\') *c = '/';      /* the browser splits paths at '/' */
#endif
    ui_config_defaults(&g_ui_config);
    { char cp[1200]; snprintf(cp, sizeof cp, "%s/settings.conf", g_data); ui_config_load(&g_ui_config, cp); }
    if (mapping_load(g_data) != 0) mapping_save(g_data);
    d4a_log("data: %s", g_data);
    pad_config();

    /* audio block: SETTINGS > SONG > AUDIO BUFFER (settings.conf "audioblock"), else the launcher's D4A_BLOCK */
    int block = 0;
    {
        char p[1200]; snprintf(p, sizeof p, "%s/settings.conf", g_data);
        FILE *f = fopen(p, "r"); char k[32]; int v;
        if (f) { while (fscanf(f, "%31s %d", k, &v) == 2) if (!strcmp(k, "audioblock")) block = v; fclose(f); }
    }
    if (block != 256 && block != 512 && block != 1024) block = envi("D4A_BLOCK", 512);
    int audio_ok = audio_init(envi("D4A_RATE", 44100), block, 1) == 0;

    SDL_DisplayMode dm;
    int have_dm = SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.w > 0;
    int full = envi("D4A_FULLSCREEN", handheld || (!D4A_CONSOLE && g_ui_config.full));
    if (parse_res(getenv("D4A_RES"), &pw, &ph)) {}
    else if (full && have_dm) { pw = dm.w; ph = dm.h; }
    else if (!D4A_CONSOLE && g_ui_config.win_w && g_ui_config.win_h && have_dm && g_ui_config.win_w <= dm.w && g_ui_config.win_h <= dm.h) { pw = g_ui_config.win_w; ph = g_ui_config.win_h; }
    else if (!D4A_CONSOLE && have_dm && dm.w >= 1600 && dm.h >= 960) { pw = 1280; ph = 800; }
    else if (have_dm && dm.h < 820) pw = ph = dm.h * 85 / 100;
    pick_logical(pw, ph, &lw, &lh);
    layout_compute(lw, lh);
    Uint32 wf = SDL_WINDOW_SHOWN | (full ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_Window *win = SDL_CreateWindow("daw4all", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, pw, ph, wf);
    if (!win) { d4a_log("window: %s", SDL_GetError()); audio_close(); kits_close(); sounds_close(); wave_spare_wait(); return 1; }
#ifdef __ANDROID__
    /* the window starts smaller than the display, until Android hides its bars */
    SDL_GetWindowSize(win, &pw, &ph);
    pick_logical(pw, ph, &lw, &lh);
    layout_compute(lw, lh);
#endif
    SDL_Renderer *r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!r) r = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    g_main_r = r;
    g_export_progress = export_progress;
    if (!r) { d4a_log("renderer: %s", SDL_GetError()); audio_close(); kits_close(); sounds_close(); wave_spare_wait(); return 1; }
    SDL_RendererInfo ri; SDL_GetRendererInfo(r, &ri);
    d4a_log("video: %s, renderer %s, screen %dx%d, layout %dx%d (unit %d)", SDL_GetCurrentVideoDriver(), ri.name, pw, ph, lw, lh, g_lay.u);
    SDL_RenderSetLogicalSize(r, lw, lh);
    SDL_ShowWindow(win);
    SDL_RaiseWindow(win);
    SDL_ShowCursor(full ? SDL_DISABLE : SDL_ENABLE);
    if (ui_init(r) != 0) { d4a_log("ui init failed"); audio_close(); kits_close(); sounds_close(); wave_spare_wait(); return 1; }
    if (!D4A_CONSOLE) SDL_StartTextInput();   /* there it opens the on-screen keyboard */

    if (!native)
        for (int i = 0; i < SDL_NumJoysticks() && !g_gc; i++)
            if (SDL_IsGameController(i)) g_gc = SDL_GameControllerOpen(i);
    if (!g_gc && SDL_NumJoysticks() > 0) g_joy = SDL_JoystickOpen(0);
    if (g_gc) d4a_log("pad: %s (game controller)", SDL_GameControllerName(g_gc));
    else if (g_joy) d4a_log("pad: %s (native, %d buttons)", SDL_JoystickName(g_joy), SDL_JoystickNumButtons(g_joy));
    g_ui.kb_hints = 0; /* controller first, until the first mapped desktop key */
#ifdef __ANDROID__
    if (!g_gc && !g_joy) ui_toast("daw4all is played with a gamepad: connect one");
#endif
    if (!audio_ok) ui_toast("NO AUDIO DEVICE -- see log.txt");
    edit_init(g_data);
    midi_init();
    const char *ax = getenv("D4A_AXES");
    if (ax) sscanf(ax, "%d,%d,%d,%d", &g_axis_map[0], &g_axis_map[1], &g_axis_map[2], &g_axis_map[3]);
    g_ui.dirty = 1;

    /* Present one frame before waiting for input: some handheld renderers stay
     * black until the first event otherwise. */
    SDL_PumpEvents();
    ui_draw(r, now_seconds());
    SDL_RenderPresent(r);
    g_ui.dirty = 0;

    int have_fn = fn_open();
    int tr[2] = {0}, prev_hat = 0;
    double last_draw = 0;
#ifdef __ANDROID__
    double settle = 0;                    /* frames drawn before the new surface is up land in the wrong place */
#endif
    while (!g_ui.quit) {
        /* sleep until something happens when nothing moves on screen */
        int playing = atomic_load(&g_play.playing);
        double t = now_seconds();
        int wait_ms = 0;
        if (!g_ui.dirty) {
            /* Wake on SDL input between frames. A pad hit shouldn't have
             * to wait for the next 30 Hz playhead redraw. */
            int animated = playing || t <= g_ui.toast_until + .1 || (g_ui.tab == TAB_MATRIX && g_song.tr[g_ui.track].nmod) || atomic_load(&g_play.scope_live);   /* its LFO bars move */
            wait_ms = animated ? clampi((int)ceil(1000 * (last_draw + 1./30 - t)), 0, 34) : 250;
            for (int b = 0; b < B_COUNT; b++)
                if (g_pad.down[b] && g_pad.rep_next[b] > 0 && ACT_REPEAT[g_pad.action[b]]) { double w = (g_pad.rep_next[b] - t) * 1000; if (w < wait_ms) wait_ms = w < 1 ? 1 : (int)w; }
            if ((have_fn || g_pad.trigger_tap[B_R2]) && wait_ms > 12) wait_ms = 12;
            for (int k = 0; k < 4; k++) if (atomic_load(&g_play.stick[k]) && wait_ms > 12) wait_ms = 12;
            if (g_pad.quit_t > 0 && wait_ms > 20) wait_ms = 20;
            if (midi_count() && wait_ms > 4) wait_ms = 4;        /* MIDI in is polled: keep latency low */
            if (midi_switch_busy() && wait_ms > 50) wait_ms = 50;  /* show the switch result soon */
        }
        SDL_Event e;
        int got = wait_ms ? SDL_WaitEventTimeout(&e, wait_ms) : SDL_PollEvent(&e);
        g_event_wall = 0;
        if (have_fn) fn_poll(now_seconds());
        while (got) {
            t = now_seconds();
            {   /* when SDL queued it: recorded notes use it, not the frame time */
                double age = (double)(Uint32)(SDL_GetTicks() - e.common.timestamp) / 1000.0;
                g_event_wall = t - (age < 0.1 ? age : 0.1);
            }
            switch (e.type) {
            case SDL_QUIT: g_ui.quit = 1; break;
#if defined(__ANDROID__) || defined(_WIN32)
            case SDL_RENDER_DEVICE_RESET: {          /* the graphics driver dropped every texture */
                int th = theme_current();
                ui_init(r); theme_set(th);
                g_ui.dirty = 1;
                break;
            }
#endif
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    pad_cancel(); tr[0] = tr[1] = prev_hat = 0;
                    keys_release_all(); pointer_up();
                }
                if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    int nw, nh; SDL_GetWindowSize(win, &nw, &nh);
                    if (!handheld && !D4A_CONSOLE && !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP)) { g_ui_config.win_w = nw; g_ui_config.win_h = nh; }
                    int nlw, nlh; pick_logical(nw, nh, &nlw, &nlh);
#ifdef __ANDROID__
                    settle = t + 0.5;
                    SDL_RenderSetLogicalSize(r, 0, 0);       /* drop the old viewport and scale */
                    SDL_RenderSetViewport(r, NULL);
                    SDL_RenderSetLogicalSize(r, nlw, nlh);
#endif
                    if (nlw != g_lay.W || nlh != g_lay.H) {
                        layout_compute(nlw, nlh);
                        SDL_RenderSetLogicalSize(r, nlw, nlh);
                        ui_init(r);          /* re-bake the font atlas at the new unit size */
                    }
                }
                g_ui.dirty = 1;
                break;
            case SDL_KEYDOWN: {
                const SDL_Keycode k = e.key.keysym.sym;
                const int daw_keys = g_keyboard && !g_ui_config.keys;
                if (g_ui.overlay == OV_BROWSER && k == SDLK_BACKSPACE) { browser_query_backspace(); break; }
                if (!handheld && !e.key.repeat && (k == SDLK_F11 || (k == SDLK_RETURN && e.key.keysym.mod & KMOD_ALT))) {
                    g_ui_config.full = !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP);
                    SDL_SetWindowFullscreen(win, g_ui_config.full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); break;       /* saved with the rest on the way out */
                }
                if (daw_keys) { g_ui.kb_hints = 1; if (keys_down(k, e.key.keysym.scancode, e.key.keysym.mod, e.key.repeat, t)) break; }
                if (e.key.repeat) break;
#ifdef __ANDROID__
                if (e.key.keysym.sym == SDLK_AC_BACK) {   /* closes a menu; elsewhere B would delete the clip */
                    if (g_ui.overlay) { pad_press(B_B, t); pad_release(B_B, t); }
                    else ui_toast("The song is saved when you leave with HOME");
                    g_ui.dirty = 1;
                    break;
                }
#endif
                if (daw_keys) break;
                if (k == SDLK_ESCAPE && !handheld) { g_ui.quit = 1; break; }
                if (key_button(k) < 0 && k != SDLK_TAB) break;
                g_ui.kb_hints = g_keyboard;
                if (k == SDLK_TAB) { fn_source(FN_KEYBOARD, 1, t); break; }
                pad_press(key_button(k), t);
                break;
            }
            case SDL_TEXTINPUT:
                if (g_ui.overlay == OV_BROWSER) browser_query_append(e.text.text);
                else keys_text(e.text.text);
                break;
            case SDL_KEYUP:
                keys_up(e.key.keysym.scancode, t);                    /* also right after switching the layout */
                if (g_keyboard && !g_ui_config.keys) break;
                if (e.key.keysym.sym == SDLK_TAB) fn_source(FN_KEYBOARD, 0, t);
                else pad_release(key_button(e.key.keysym.sym), t);
                break;
            /* SDL turns the first finger on a touch screen into the mouse, so this is touch too */
            case SDL_MOUSEBUTTONDOWN: {
                int px, py; logical_pointer(r, e.button.x, e.button.y, &px, &py);
                SDL_CaptureMouse(SDL_TRUE);
                pointer_down(px, py, e.button.button == SDL_BUTTON_LEFT ? 0 : e.button.button == SDL_BUTTON_RIGHT ? 1 : 2, e.button.clicks, pointer_mods());
                break;
            }
            case SDL_MOUSEBUTTONUP:
                SDL_CaptureMouse(SDL_FALSE); pointer_up();
                if (e.button.which == SDL_TOUCH_MOUSEID) { ui_input_set_hover(&g_ui_input, -1, -1); g_ui.dirty = 1; }      /* the finger is gone */
                break;
            case SDL_MOUSEMOTION: {
                int px, py; logical_pointer(r, e.motion.x, e.motion.y, &px, &py);
                int was = ui_input_hover(&g_ui_input);
                ui_input_set_hover(&g_ui_input, px, py);
                if (e.motion.state) pointer_move(px, py, pointer_mods());
                else if (ui_input_hover(&g_ui_input) != was) g_ui.dirty = 1;
                break;
            }
            case SDL_MOUSEWHEEL: {
                int wx, wy, px, py; SDL_GetMouseState(&wx, &wy); logical_pointer(r, wx, wy, &px, &py);
                if (e.wheel.x || e.wheel.y) pointer_wheel(px, py, e.wheel.x, e.wheel.y, pointer_mods());
                break;
            }
            case SDL_JOYBUTTONDOWN: case SDL_JOYBUTTONUP: {
                if (g_gc) break;
                int b = e.jbutton.button < 64 ? g_map[e.jbutton.button] : -1;
                controller_edge(b, e.type == SDL_JOYBUTTONDOWN, t);
                break;
            }
            case SDL_JOYAXISMOTION:
                if (g_gc) break;
                for (int k = 0; k < 4; k++) if (g_axis_map[k] == e.jaxis.axis) stick_set(k, e.jaxis.value);
                break;
            case SDL_JOYHATMOTION: {          /* d-pad as a hat on some firmwares */
                if (g_gc) break;
                int v = e.jhat.value;
                static const int HB[4] = { B_UP, B_RIGHT, B_DOWN, B_LEFT };
                for (int k = 0; k < 4; k++) {
                    int m = 1 << k;
                    if ((v & m) && !(prev_hat & m)) pad_press(HB[k], t);
                    if (!(v & m) && (prev_hat & m)) pad_release(HB[k], t);
                }
                prev_hat = v;
                break;
            }
            case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERBUTTONUP: {
                /* by position: right = A, bottom = B, top = X, left = Y (handheld labels) */
                static const int8_t cb[SDL_CONTROLLER_BUTTON_MAX] = {
                    [SDL_CONTROLLER_BUTTON_A] = B_B + 1, [SDL_CONTROLLER_BUTTON_B] = B_A + 1,
                    [SDL_CONTROLLER_BUTTON_X] = B_Y + 1, [SDL_CONTROLLER_BUTTON_Y] = B_X + 1,
                    [SDL_CONTROLLER_BUTTON_BACK] = B_SELECT + 1, [SDL_CONTROLLER_BUTTON_START] = B_START + 1,
                    [SDL_CONTROLLER_BUTTON_LEFTSTICK] = B_L3 + 1, [SDL_CONTROLLER_BUTTON_RIGHTSTICK] = B_R3 + 1,
                    [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = B_L1 + 1, [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = B_R1 + 1,
                    [SDL_CONTROLLER_BUTTON_DPAD_UP] = B_UP + 1, [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = B_DOWN + 1,
                    [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = B_LEFT + 1, [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = B_RIGHT + 1 };
                int b = e.cbutton.button < SDL_CONTROLLER_BUTTON_MAX ? cb[e.cbutton.button] - 1 : -1;
                if (e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) b = guide_button();
                controller_edge(b, e.type == SDL_CONTROLLERBUTTONDOWN, t);
                break;
            }
            case SDL_CONTROLLERAXISMOTION: {   /* sticks; analog triggers act as L2 / R2 */
                if (e.caxis.axis <= SDL_CONTROLLER_AXIS_RIGHTY) { stick_set(e.caxis.axis, e.caxis.value); break; }
                int k = e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? 0 : e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT ? 1 : -1;
                if (k < 0) break;
                int on = tr[k] ? e.caxis.value > 8000 : e.caxis.value > 16000;
                if (on != tr[k]) { tr[k] = on; if (on) pad_press(k ? B_R2 : B_L2, t); else pad_release(k ? B_R2 : B_L2, t); }
                break;
            }
            case SDL_CONTROLLERDEVICEADDED:
#ifdef __ANDROID__
                /* Android counts some keyboards and remotes as controllers: listen to every one, or
                 * the first of them would keep the real gamepad out */
                if (g_gc) {
                    SDL_GameController *c = SDL_GameControllerOpen(e.cdevice.which);
                    if (c && c != g_gc) ui_toast("Gamepad: %s", SDL_GameControllerName(c));
                    break;
                }
#endif
                if (!g_gc && !native) { g_gc = SDL_GameControllerOpen(e.cdevice.which); if (g_gc) ui_toast("Gamepad: %s", SDL_GameControllerName(g_gc)); }
                break;
            case SDL_JOYDEVICEREMOVED:
                if (g_joy && e.jdevice.which == SDL_JoystickInstanceID(g_joy)) {
                    pad_cancel(); prev_hat = 0;
                    SDL_JoystickClose(g_joy); g_joy = NULL;
                }
                break;
            case SDL_JOYDEVICEADDED:
                if (native && !g_joy) g_joy = SDL_JoystickOpen(e.jdevice.which);
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                if (g_gc && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_gc))) {
                    pad_cancel(); tr[0] = tr[1] = 0;
                    SDL_GameControllerClose(g_gc); g_gc = NULL; ui_toast("Gamepad disconnected");
                }
                break;
            }
            got = SDL_PollEvent(&e);
        }
        g_event_wall = 0;                 /* MIDI and held-button repeats: now */
        t = now_seconds();
        pad_tick(t);
        midi_poll();
        { const char *m = midi_switch_message(); if (m) { ui_toast("%s", m); g_ui.dirty = 1; } }
        edit_tick(t);
        /* playing: the playhead moves, 30 frames/s is plenty and halves GPU work */
        int moving = playing || t <= g_ui.toast_until + .1;
        int expired = last_draw <= g_ui.toast_until && t > g_ui.toast_until;
        if (g_ui.dirty || expired || (moving && t - last_draw >= 1./30)) {
            ui_draw(r, t);
            SDL_RenderPresent(r);
            g_ui.dirty = 0;
#ifdef __ANDROID__
            if (t < settle) g_ui.dirty = 1;
#endif
            last_draw = t;
        }
    }
    d4a_log("quit");
    fn_close();
    edit_quit();
    audio_close(); kits_close(); sounds_close(); wave_spare_wait();
    if (g_gc) SDL_GameControllerClose(g_gc);
    if (g_joy) SDL_JoystickClose(g_joy);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (D4A_CONSOLE) console_exit();
    return 0;
}
