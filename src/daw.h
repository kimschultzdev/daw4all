/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* daw.h -- everything shared between the modules.
 *
 * Threads: the main thread owns the UI, input and the song model. The audio
 * thread owns the engine state; the UI talks to it only through the
 * lock-free command queue (cmd_send) and reads back a few atomics
 * (g_play). Nothing in the audio thread allocates or locks. */
#pragma once
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include "song.h"
#include "link.h"
#include "ui_input.h"
#include "ui_config.h"
#include "device.h"

#define D4A_NAME    "daw4all"
#define D4A_VERSION "1.4.5"
#ifndef D4A_ENGINES                       /* set by the Makefile from third_party/ENGINES */
#define D4A_ENGINES "?"
#endif
#define D4A_CREDIT  "Kim Schultz \xC2\xB7 @kimschultz.jpg \xC2\xB7 kimschultz.com.br"

void d4a_log(const char *fmt, ...);
int  envi(const char *k, int def);
double now_seconds(void);
void   test_slow(void);
extern double g_event_wall;   /* clock time of the input event being handled (0 = now) */
double audio_heard_tick(double wall);
int    audio_block(void);              /* frames per device callback (0 = no device) */   /* the tick the listener hears at clock time `wall` (UI side) */

/* ---- screen + layout grid -------------------------------------------------
 * Everything is placed in units of g_lay.u, worked out from the logical
 * screen size. Short screens (under 400 px tall, e.g. 480x320) are drawn at
 * 1.5x logical size and scaled by SDL so text stays readable. */
typedef struct {
    int W, H;          /* logical size */
    int u;             /* grid unit: 20 at 720x720, 16 at 640x480 */
    int pad;           /* gap between panels */
    int top_h;         /* tab bar + status */
    int hint_h;        /* button hint bar at the bottom */
    SDL_Rect body;     /* the tab's area */
    SDL_Rect full, pane[2];         /* all of it, and the two halves of a split view (split: body is the half with the focus) */
    int split;
    SDL_Rect desktop_panel; /* optional inspector/browser rail on large screens */
    int desktop_mode;
} Layout;
extern Layout g_lay;
void layout_compute(int w, int h);

/* ---- tabs ---------------------------------------------------------------- */
enum { TAB_ARRANGE, TAB_ROLL, TAB_SYNTH, TAB_GEN, TAB_MATRIX, TAB_MIX, TAB_PERFORM, NTABS };
#define MIX_FX_A  (-1)
#define MIX_FX_B  (-2)
#define MIX_MASTER (-3)
#define MIX_ADD    (-4)      /* the "+" after the last channel */
#define MIX_FX_TYPE 4        /* row of a return: which effect */
extern const char *TAB_NAME[NTABS];

/* ---- pad buttons + layers ------------------------------------------------ */
enum { B_A, B_B, B_X, B_Y, B_L1, B_R1, B_L2, B_R2, B_L3, B_R3,
       B_SELECT, B_START, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_FN, B_COUNT };
extern const char *BNAME[B_COUNT];
enum { LAYER_PLAIN, LAYER_EDIT /* hold SELECT */, LAYER_PROJECT /* hold START */, LAYER_FN, NLAYERS };
extern const char *LAYER_NAME[NLAYERS];

/* Every function is an action; buttons on each layer point at actions.
 * "rep" actions auto-repeat while held (cursor moves, value changes). */
#define ACTIONS(X) \
    X(NONE,        "--",                         0) \
    X(UP,          "Cursor up",                  1) \
    X(DOWN,        "Cursor down",                1) \
    X(LEFT,        "Cursor left",                1) \
    X(RIGHT,       "Cursor right",               1) \
    X(OK,          "Select / place",             0) \
    X(BACK,        "Back / erase",               0) \
    X(ALT,         "Alternate (X)",              0) \
    X(MENU,        "Options (Y)",                0) \
    X(TAB_PREV,    "Previous tab",               0) \
    X(TAB_NEXT,    "Next tab",                   0) \
    X(ZOOM_OUT,    "Zoom out",                   1) \
    X(ZOOM_IN,     "Zoom in",                    1) \
    X(PLAY_STOP,   "Play / stop",                0) \
    X(UNDO,        "Undo",                       1) \
    X(REDO,        "Redo",                       1) \
    X(COPY,        "Copy",                       0) \
    X(PASTE,       "Paste",                      0) \
    X(DUPLICATE,   "Duplicate",                  0) \
    X(DELETE,      "Delete",                     0) \
    X(QUANTIZE,    "Quantise",                   0) \
    X(SELECT_MODE, "Loop edit",                  0) \
    X(GROUP, "Toggle group", 0) \
    X(JOIN, "Consolidate", 0) \
    X(TRIM_LEFT, "Trim start", 0) \
    X(TRIM_RIGHT, "Trim end", 0) \
    X(FADE_IN, "Fade in", 0) \
    X(FADE_OUT, "Fade out", 0) \
    X(SNAP, "Grid resolution", 0) \
    X(FOLLOW, "Follow playback", 0) \
    X(SPLIT,       "Split clip at playhead",     0) \
    X(CROP_LOOP,   "Crop clip to loop",          0) \
    X(NUDGE_UP,    "Nudge up / transpose +1",    1) \
    X(NUDGE_DOWN,  "Nudge down / transpose -1",  1) \
    X(NUDGE_LEFT,  "Nudge earlier",              1) \
    X(NUDGE_RIGHT, "Nudge later",                1) \
    X(RECORD,      "Record arm",                 0) \
    X(LOOP,        "Loop on / off",              0) \
    X(METRONOME,   "Metronome on / off",         0) \
    X(SAVE,        "Save project",               0) \
    X(TEMPO_UP,    "Tempo +1 BPM",               1) \
    X(TEMPO_DOWN,  "Tempo -1 BPM",               1) \
    X(REWIND,      "Back one bar",               1) \
    X(FORWARD,     "Forward one bar",            1) \
    X(TO_START,    "Back to start",              0) \
    X(TRACK_PREV,  "Previous track",             1) \
    X(TRACK_NEXT,  "Next track",                 1) \
    X(SETTINGS,    "Settings",                   0) \
    X(TAP_TEMPO,   "Tap tempo",                  0) \
    X(RESET_ZOOM,  "Reset zoom",                 0) \
    X(ARM,         "Arm channel",                0) \
    X(MUTE,        "Mute channel",               0) \
    X(SOLO,        "Solo channel",               0) \
    X(AUDITION,    "Listen to instrument",       0) \
    X(PRESET_PREV, "Previous preset",            0) \
    X(PRESET_NEXT, "Next preset",                0) \
    X(INSTRUMENT,  "Open synth",                 0) \
    X(PADS,        "Open performance pads",      0) \
    X(PANIC,       "Stop all voices",            0) \
    X(HOLD_LEFT,   "Hold left stick",            0) \
    X(HOLD_RIGHT,  "Hold right stick",           0) \
    X(CLIP_MUTE,   "Mute clip",                  0) \
    X(LIVE_ARM,    "Record live FX",             0) \
    X(LIVE_CLEAR,  "Clear live FX",              0)
/* new actions go at the END: midi.conf stores action numbers */
#define X_ENUM(id, name, rep) ACT_##id,
enum { ACTIONS(X_ENUM) NACT };
#undef X_ENUM
extern const char *ACT_KEY[NACT], *ACT_NAME[NACT];
extern const uint8_t ACT_REPEAT[NACT];

extern int g_pad_map[NLAYERS][B_COUNT];
void mapping_defaults(void);
int  mapping_load(const char *dir);   /* 0 = file read */
int  mapping_save(const char *dir);

/* input state machine: feed raw button edges, get actions out */
typedef struct {
    uint8_t  down[B_COUNT];
    double   t_down[B_COUNT];
    int      layer_at_press[B_COUNT], action[B_COUNT];
    uint8_t  pending_ok[B_COUNT], trigger_tap[B_COUNT], grid_active;
    int      start_used, select_used;  /* another button was pressed while held */
    double   quit_t;                    /* SELECT + START held since (0 = no) */
    double   rep_next[B_COUNT];
} PadState;
extern PadState g_pad;
int arrange_snap_ticks(void);
void arrange_reset_cursor(void);
int arrange_preview(int *length);
int  pad_layer(void);
int  pad_action_for(int layer, int button);
int  pad_fx(void);
int  pad_grid(void);
const char *arrange_grid_name(void);
void pad_cancel(void);
int  fn_open(void);
void fn_poll(double t);
void fn_close(void);
void fn_source(int source, int on, double t);
enum { FN_DEVICE = 1, FN_KEYBOARD = 2, FN_CONTROLLER = 4 };
void pad_press(int b, double t);
void pad_release(int b, double t);
void pad_tick(double t);              /* auto-repeat + quit timer */
void do_action(int act);              /* edit.c */
/* mouse and touch (edit/pointer.c). button: 0 left, 1 right, 2 middle; mods: 1 Shift, 2 Ctrl / Cmd, 4 Alt */
void pointer_down(int x, int y, int button, int clicks, int mods);
void pointer_move(int x, int y, int mods);
void pointer_up(void);
void pointer_wheel(int x, int y, int dx, int dy, int mods);
/* the computer keyboard as in other DAWs (edit/keys.c) */
extern int g_ok_key;
int  keys_down(int sym, int scancode, int mod, int repeat, double t);     /* 1 = it was one of ours */
void keys_up(int scancode, double t);
int  keys_text(const char *text);
void keys_release_all(void);
extern int g_keyboard;                    /* 0 on handhelds, whose buttons arrive as keys: those stay buttons */
int  docs_write(const char *path);        /* docs/daw4all.json (docs.c) */
int  keys_held(int *notes, int max);       /* the notes musical typing holds */
int  keys_shortcuts(void);
int  keys_shortcut(int i, const char **group, const char **keys, const char **what);

/* ---- transport (UI side view of the engine) ------------------------------
 * The audio thread publishes these once per callback; the UI only reads them,
 * except stick[] and cur_track, which the UI writes and the audio thread reads. */
enum { LAUNCH_NONE = -4, LAUNCH_STOP = -2, LAUNCH_FOLLOW = -1 };   /* PERFORM: >= 0 = a launched clip */
enum { SCOPE_N = 2048 };
typedef struct {
    _Atomic int      playing;
    _Atomic int64_t  tick_x1000;   /* playhead in 1/1000 ticks */
    _Atomic int      bpm_x100;
    _Atomic int      metronome;
    _Atomic int      cpu_x10;      /* audio callback load, 0.1 % steps */
    _Atomic int      late;         /* callbacks that used more than 90 % of their block (dropout risk) */
    _Atomic int      voices;
    _Atomic int      peak[NMETERS];   /* x1000, highest since the UI last took it; [MAX_TRACKS] = master, then FX A and FX B */
    _Atomic int      ln_mode[MAX_TRACKS], ln_pend[MAX_TRACKS];
    _Atomic int      stick[4];     /* left x, y, right x, y: -1000..1000 */
    _Atomic int      scope_track;        /* SYNTH page: draw what this channel plays, -1 = nobody looks */
    _Atomic int      scope_live;         /* it is not silence */
    _Atomic unsigned scope_at;
    _Atomic short    scope[SCOPE_N];     /* the last SCOPE_N samples, a ring that ends at scope_at */
    _Atomic int      mod_now[NMODSRC];   /* MATRIX sources of the selected channel now, -1000..1000 */
    _Atomic int      live[4];      /* the same, or where PERFORM holds them after L3 / R3 */
    _Atomic int      stick_edit;   /* 1: SYNTH tab, both sticks turn the selected knob (audio must not also move stick_p) */
    _Atomic int      fx_layer;     /* 1: ARRANGE L2 (both sticks), 2: PERFORM (right only) */
    _Atomic int      zoom_layer;   /* 1: SELECT zoom/loop; 2: R2 grid, suppress stick modulation */
    _Atomic int      mod_wheel;    /* MIDI CC 1, 0..127 */
    _Atomic int      mod_buttons;  /* bit 0..7 = A B X Y L1 R1 L2 R2 held (matrix sources) */
    _Atomic int      cur_track;
    _Atomic int      countin_x1000;  /* count-in ticks left x 1000 (0 = none); the transport counts as running */
    _Atomic int64_t  blk_tick_x1000; /* tick at the start of the last rendered block ... */
    _Atomic int64_t  blk_wall_us;    /* ... the clock (now_seconds) when it was rendered ... */
    _Atomic int      tps_x1000;      /* ... and ticks per second (0 = stopped / count-in) */
} PlayState;
extern PlayState g_play;

/* commands UI -> audio thread (single producer, single consumer, lock-free) */
enum { CMD_PLAY, CMD_STOP, CMD_LOCATE, CMD_TEMPO, CMD_METRONOME, CMD_NOTE_ON, CMD_NOTE_OFF,
       CMD_ALL_OFF, CMD_LAUNCH, CMD_REC_SRC, CMD_PANIC, CMD_CLICK_TEST };
typedef struct { int type; int i, j, k; double d; } Cmd;   /* i = track, j = note / clip, k = velocity, d = value */
/* CMD_PLAY: i = count-in in ticks (0 = start at once) */
int  cmd_send(Cmd c);           /* 0 = queue full (dropped) */

int  audio_init(int rate, int block, int open_device);
int  audio_cores(void);        /* cores the sound may use (D4A_CORES overrides; 1 on consoles, where it is untested) */
int master_lufs10(void); /* momentary, -990 below floor */
void audio_render(float *out, int frames);   /* interleaved stereo, the whole engine */
void audio_close(void);
void audio_lock(void);          /* blocks the audio callback (file loads, sample swaps) */
void audio_unlock(void);
int  audio_input_open(void);
void audio_offline_start(double tick);
void audio_offline_end(int metronome);
/* Offline only. mask: one byte per clip, only those with 1 sound, whatever is muted or soloed, and GEN is silent
 * (NULL = the song as it is). dry: audio_render also adds channel dry_track's sound BEFORE its EQ / compressor / fader here. */
void audio_render_only(const uint8_t *mask, int dry_track, float *dry);
void audio_test_input(int frames);            /* D4A_INPUT_TONE: a made-up line input for the tests */
extern int g_rec_ch[16], g_rec_nch;           /* REC_CHANNELS: who is recorded; g_rec_buf is shared out between them */
extern int g_rate;
extern int16_t *g_rec_buf; extern int g_rec_cap; extern _Atomic int g_rec_frames, g_rec_on; extern double g_rec_start_tick;

/* MIDI (midi.c): Linux raw MIDI devices. A reader thread timestamps what arrives
 * (clock -> midiclock.c, notes/CCs -> midi_poll in the main loop); a writer thread
 * sends what the audio thread queued, each message at its due time. */
void midi_init(void);
void midi_poll(void);
const char *midi_status(void);
int  midi_count(void);
int  synth_active(void);   /* voices sounding now */
int  synth_panel(int panel, int step, int out[6], int *first);   /* SYNTH page: a panel's settings; returns its number of steps */
int  synth_surface(const Track *tr);          /* this channel's page is made of panels */
void synth_focus(void);                       /* the cursor back on a panel that is there */
const char *synth_param_label(int k);
const char *synth_param_text(const Track *tr, int k, char *b, int n);
int  ui_lite(void);         /* the channel on screen plays the 1.3.4 LITE */
int  synth_table_count(void);
const char *synth_table_name(int table);
void synth_wave_shape(int table, float pos, float *out, int n);   /* one cycle, -1..1 */
float synth_filter_gain(float cutoff_hz, float res, float hz);    /* visual response */
void midi_out_note(int ch, int note, int vel, int on);   /* audio thread -> MIDI out ring */
void midi_out_note_at(int ch, int note, int vel, int on, int delay);   /* delay: samples into the segment */
void midi_out_cc(int ch, int cc, int val);
void midi_out_rt(int byte, int delay);          /* 0xF8 clock, 0xFA start, 0xFB continue, 0xFC stop */
void midi_out_spp(int sixteenths, int delay);   /* song position pointer */
void midi_out_frame0(double t, int rate);       /* audio thread: clock time the segment's first sample is heard */
void midi_out_mute(int on);                     /* offline renders send nothing */
int  midi_out_drain_log(FILE *f);
int  undo_steps(int redo);                          /* steps available to undo / redo */
void layer_status(int layer, char *buf, int n);    /* 1.25: the bottom bar while SELECT / START is held */
void mix_log(void);
int  perform_note(int pad);                        /* the note a pad plays: up the song's scale */
void live_set_fx(int slot, int type);
int  mix_fit(void);                                /* channel strips that fit beside FX A, FX B and MASTER */
int  mix_rows(int ch, int out[13]);                /* the rows of a strip, top to bottom */
uint8_t *mix_ref(int ch, int row);
int  mix_count(void);
void mix_select(int ch);                           /* and scroll it into view */
void mix_turn(int ch, int row, int d);
void mix_reset(int ch, int row);
void mix_set_fx(int ch, int type);
void mix_quad_rows(int ch, int row, int out[4]);   /* MIX: rows each stick axis drives */
void audio_stem_taps(float **bufs);             /* export_render: per-channel buffers, or NULL */               /* test mode: empty the out ring into a log */
/* SETTINGS > MIDI-LINK > MIDI CLOCK (device setting, settings.conf "midiclock") */
enum { MCLK_OFF, MCLK_SEND, MCLK_FOLLOW };
extern _Atomic int g_midi_clock;
int  midi_switch_available(void);   /* the R36's r36midi scripts are present */
int  midi_usb_on(void);
int  midi_wifi_on(void);
int  midi_switch_busy(void);
void midi_switch(int which, int on);   /* 0 = USB, 1 = WiFi; runs the script in a thread */
const char *midi_switch_message(void); /* the script's answer, once */
const char *midi_net_name(void);       /* "host 192.168.0.65" */

int  midi_load(const char *dir);
int  midi_save(const char *dir);

/* ---- engines: WAVE4ALL LITE (synth.c, default) or WAVE4ALL (wave.cpp) ----------------------
 * Each channel has its own (Track.wave, the preset menu's PLUGIN column). WAVE4ALL CHANNELS caps
 * how many get an instance. The setting is only what NEW channels start with, and what songs
 * saved before 1.3 meant, because they did not store it. */
extern int g_wave_mode;        /* new synth channels: 0 LITE, 1 WAVE4ALL */
extern int g_wave_legacy;      /* the loaded song does not say which channels are WAVE4ALL */
int  wave_wanted(void);        /* channels set to WAVE4ALL, with or without an instance */
int  wave_free_for(int t);     /* t has an instance or can get one */
int  wave_sound(const Track *tr);          /* the sound to load */
int  wave_apply(Track *tr, int t, int i);  /* t plays sound i, knobs where the preset has them; 0 = none free */
void wave_new_channel(int t);  /* a new synth channel starts with the setting's engine */
void wave_first_channels(int on);          /* on: the first channels up to the cap; off: none */
extern double g_engine_bpm;    /* audio thread: the tempo now (WAVE's tempo-synced LFOs) */
void wave_sync(void);          /* UI thread, every frame: instances follow the song's channels */
int  is_wave_track(int t);     /* UI: this channel plays WAVE now */

/* ---- GEN channels: seq4all's engines play channels live (gen.c) ------------------------- */
void gen_init(void);
void gen_frame(void);
void gen_lock(void);
void gen_unlock(void);
void gen_audio(double t0, double t1, double spt, int playing, double bpm, int locked);
int  gen_modes(void);
int  gen_mode_selectable(int mode); /* false for the combined legacy SONG mode, hidden from the GEN chooser */
const char *gen_mode_name(int m);
int  gen_parts(void);
const char *gen_part_name(int p);
void gen_knobs(int m, char label[4][16], char value[4][16], int pct[4]);
void gen_turn(int m, int knob, int delta);   /* 0..3 K1..K4, 4 SELECT, 5 ALGO, 6 PRESET */
#include "gen_view.h"
void gen_view(int m, GenView *v);
void gen_set_turn(int m, int i, int dir);    /* a setting without a knob (GenView.set_*) */
void gen_seq_focus(int track, int step);     /* the STEP SEQUENCER step the knobs edit, -1 = the track */
void gen_seq_toggle(int track, int step);
void gen_seq_mute(int track);
int  gen_seq_note(int track, int step, int *part);   /* MIDI note of a step, -1 = off */
const char *gen_shortcut(int button);        /* what SELECT + button does on GEN now, NULL = nothing */
int  gen_inside(void);                       /* the cursor is inside the engine's picture */
const char *gen_trick_name(int m, int t);
int  gen_trick_on(int m, int t);
int  gen_trick(int m, int t);
int  gen_running(int m);
void gen_panic(void);
int  gen_print(int t, int bars);    /* clip index, -1 bad track, -2 nothing played */
#include <stdio.h>
void gen_write(FILE *f);
uint32_t gen_hash(void);
void gen_read(const char *hex);
void gen_reset(void);          /* every engine as in a new song */
void gen_keep(uint32_t id);    /* put the state away under a song number, and get it back */
void gen_restore(uint32_t id);

/* ---- UI state (main thread only) ------------------------------------------ */
enum { OV_NONE, OV_BROWSER, OV_SETTINGS, OV_PLUGINS, OV_INSERT };
extern int ins_preset, ins_listen;
extern const char *const ins_names[];
void insert_monitor(int track, int band);
enum { UI_CTL_TAB_BASE = 1000, UI_CTL_PLAY = 1100,
       UI_CTL_OVERLAY_ROW_BASE = 2000, UI_CTL_SETTINGS_TAB_BASE = 2500,
       UI_CTL_SYNTH_KNOB_BASE = 3000, UI_CTL_DESKTOP_BROWSER = 3100,
       UI_CTL_DESKTOP_SETTINGS = 3101,
       UI_CTL_SYNTH_PANEL_BASE = 3200, UI_CTL_SA_PAD_BASE = 3220, UI_CTL_SMP_WAVE = 3240, UI_CTL_SMP_KEYS,
       UI_CTL_LIVE_BASE = 3300, UI_CTL_PERF_SIDE_BASE = 3320, UI_CTL_PERF_PAD_BASE = 3330, UI_CTL_CLIP_BASE = 10000,
       UI_CTL_GEN_SET_BASE = 3400, UI_CTL_MATRIX_BASE = 5000,            /* + (row on screen) * 4 + column */
       UI_CTL_GEN_KNOB_BASE = 3420, UI_CTL_GEN_TRICK_BASE = 3430, UI_CTL_GEN_PREV = 3440, UI_CTL_GEN_NEXT, UI_CTL_GEN_PICTURE,
       UI_CTL_SYN_PLUGIN = 3450, UI_CTL_SYN_PRESET, UI_CTL_PICK_CAT_BASE = 3460, UI_CTL_PRESET_BASE = 50000 /* + column * 1000 + row */, UI_CTL_STICK_BASE = 3340,
       UI_CTL_ARR_RULER = 6000, UI_CTL_ARR_CANVAS, UI_CTL_ROLL_CANVAS, UI_CTL_ROLL_LANE, UI_CTL_ROLL_KEYS, UI_CTL_CUT_WAVE,
       UI_CTL_ARR_HEAD_BASE = 6100,          /* + channel * 4 + (0 name, 1 R, 2 M, 3 S) */
       UI_CTL_CUT_BASE = 6300,
       UI_CTL_MIX_BASE = 4000 };              /* + (strip + 4) * 16 + row */
int audio_rec_free(int what);
int slice_naming(void);
enum { SET_SONG, SET_RECORD, SET_RENDER, SET_SLICE, SET_THEME, SET_PAD, SET_MIDI, SET_COUNT };
#include "console.h"
#define SET_SHOWN (SET_COUNT - D4A_CONSOLE)   /* a console has no MIDI ports and no Link: no MIDI page */
enum { LANE_NOTES, LANE_VEL, LANE_A, LANE_B, NLANEMODES };
enum { CUT_START, CUT_END, CUT_GAIN, CUT_FADEIN, CUT_FADEOUT, CUT_PITCH, CUT_FINE, CUT_MODE,
       CUT_STRETCH, CUT_REVERSE, CUT_NORMALISE, CUT_FIT, NCUT };
typedef struct {
    int    tab, quit, dirty;
    int    split_up, split_low;     /* the pages of the two halves: ARRANGE or PERFORM, and one of the others (0 = MIX) */
    char   toast[128];
    double toast_until;
    int    kb_hints;        /* show keyboard names instead of pad names */
    int    keys_list, typing, type_oct, type_vel;   /* the list of shortcuts; musical typing */
    int    track;           /* current track, shared by every tab */
    int    clip;            /* clip ROLL/CUT edits (-1 = none) */
    /* ARRANGE */
    int    bar, zoom, scroll_bar;
    int    arr_sub, arr_snap, arr_follow_play, arr_preview;
    int    grid_auto, grid_bias, grid_triplet, grid_free;
    int    arr_chan;        /* 1: the selection square is on the channel headers */
    int    arr_sel_clip;    /* actively selected ARRANGE clip index, or -1 */
    uint8_t arr_group[MAX_CLIPS]; /* temporary marks, separate from linked copies */
    int    arr_loop;        /* 1: loop edit mode in ARRANGE */
    int    arr_edge;        /* active trim/fade action, or ACT_NONE */
    int    arr_env;         /* 1: AUTOMATION: editing a channel's (or the master's) lane in ARRANGE */
    int    env_track;       /* the lane being edited: channel, or -1 = master */
    int    env_pos;         /* its cursor, in ticks */
    int    track_zoom;      /* -1 = fit, 0..3 = 2..5 layout units per channel */
    int    track_scroll;    /* first visible channel */
    /* ROLL/CUT */
    int    step, pitch, roll_zoom, roll_pitch_zoom, roll_scroll, pitch_top, lane, note_len, note_vel, cut_field;
    /* SYNTH / MIX / PERFORM cursors */
    int    syn_row, syn_col, mix_ch, mix_row, perf_col, pads, pad_oct;
    int    perf_zone;        /* PERFORM: 0 the clips, 1 the cells beside them, 2 the stick effects */
    int    perf_side, perf_fx, perf_top, perf_left;   /* cell; stick direction (live.h); first channel and column shown */
    int    live_arm, live_writing; /* transient; never armed by loading a song */
    int    hold[2], hold_v[4];   /* L3 / R3: this stick stays where it was */
    int    quad_on;          /* 1.25: the sticks turn the four knobs of the group under the cursor */
    int    syn_panel;        /* instrument surface: focused panel */
    int    wave_top;         /* first visible WAVE4ALL row */
    int    syn_knob_bank;    /* how often A moved the four sticks on inside the panel (synth_panel) */
    int    sa_pad, sa_bank;
    int    smp_key;          /* SAMPLER: the key the page plays, semitones from the usual one */
    int    sa_scope;         /* 1.25: SYNTH on a kit edits 0 = the channel (all pads), 1 = the selected pad */
    int    mix_bank;        /* first channel of the visible mixer bank */
    int    mat_row, mat_col, mat_top;   /* row nmod = the empty one that adds a route */
    int    gen_row, gen_col;  /* GEN tab cursor: ENGINE, KNOBS, TRICKS, PICTURE */
    int    gen_in;            /* inside the picture of engine gen_in - 1; 0 = outside */
    int    gen_trk, gen_step; /* ... of the STEP SEQUENCER */
    int    gen_box;           /* ... of the others: which setting */
    int    mat_pick;        /* 0 off, 1 picking SOURCE, 2 picking DESTINATION */
    int    mat_pick_cat, mat_pick_sel, mat_pick_row;
    int    rec;             /* record armed */
    /* overlays */
    int    overlay, ov_sel, ov_scroll, set_page, map_layer, slot;
    int    browse_for;      /* 0 = audio clip in ARRANGE, 1 = SAMPLER engine, 2 = sample4all pad, 3 = MIDI file */
    /* preset menu: focused column (0 plugin, 1 category, 2 preset) and the selection in each */
    int    pb_col, pb_cat, pb_plug, pb_pre;
} UI;
extern UI g_ui;
extern UiInput g_ui_input;
/* where ARRANGE and ROLL were drawn last, for the mouse */
typedef struct { int x, y, bar_w, rh, bar, first, vis; } ArrGeo;                             /* x, y: bar `bar`, channel `first` */
typedef struct { int x, y, cw, rh, rows, cols, step, top, kit, lane_y, lane_h; int pitch[128]; } RollGeo;   /* step, top: at x, y */
extern ArrGeo g_arr_geo; extern RollGeo g_roll_geo;
const char *track_param(int track, int param);
const PickCat *matrix_categories(int kind, int *n);
int  ui_init(SDL_Renderer *r);
void ui_relayout(void);
void ui_draw(SDL_Renderer *r, double t);
/* UI themes (saved in data/settings.conf) */
int  theme_count(void);
int  theme_current(void);
enum { PT_PARAMS, PT_NOTES, PT_VOICES, PT_STRIPS, PT_RETURNS, PT_MASTER, NPARTS_T };
extern int g_parts_on; extern double g_parts[NPARTS_T];      /* D4A_BENCH */
int  theme_next(int id, int d);
int  ui_size_step(int d);                  /* the UI SIZE one step up or down that this screen shows differently */
void ui_size_set(int size);
const char *theme_name(int id);
void theme_set(int id);
void ui_toast(const char *fmt, ...);

/* edit.c: what every action does on every tab, recording, overlays */
void edit_init(const char *data_dir);
void edit_tick(double t);          /* once per frame: recording, auditions, deferred renders */
void edit_quit(void);              /* autosave */
int  kit_rows(const Clip *c, int pitch[128], int row[128]);
int  perform_pad(int b, int down); /* PERFORM pads: 1 = the button was used as a pad */
int  ok_held(void);
void note_live(int on, int note, int vel);   /* MIDI in / pads: play (and record) the current track */
int  rec_summary(char *b, int n);   /* 1 = REC is on; b = what it will record */
void tour_start(void);
int  tour_card(const char **l1, const char **l2, int *step, int *steps);   /* 1 = the walkthrough is showing */
void rec_prefs(int countin, int replace, int quant);   /* test scripts: count-in bars, REPLACE, quantise 0/1/2 (-1 = keep) */
void browser_list(int *n, const char ***names, const char **dir);
const char *browser_selected_info(void);
const char *browser_query(void);
void browser_query_append(const char *text);
void browser_query_backspace(void);
void browser_query_clear(void);
const char *settings_row(int i, int *is_header);
int  settings_rows(void);
void track_clamp_ui(void);
void demo_load_audio(void);         /* the demo's audio example + the PLUCK sample */
void midi_learn_feed(int is_cc, int num, int val);
int  edit_warp(int ci, char *msg, int n);   /* WARP a just-placed audio clip to the song tempo (1 = done) */
extern const char *CUT_NAME[NCUT];

/* 1.25 metronome (audio.c) */
enum { NCLICK = 5 };
extern _Atomic int g_click_snd, g_click_vol;
extern const char *CLICK_NAME[NCLICK];
int marker_jump(int dir, double *to);   /* 1.25 song markers (edit/arrange.c) */
void roll_tool(int a);                   /* 1.25 ROLL velocity scale / legato (edit/roll.c) */
int undo_describe(int redo, int k, char *o, int n);   /* 1.25 undo history (song.c) */
int mix_duck_button(void);
void duck_note_on(int t, int note, int delay);
int duck_source(const Song *s);          /* 1.25 (song.c) */
extern int g_notelog;                     /* 1.26 tests: D4A_NOTELOG=1 logs every GEN / clip note-on */
