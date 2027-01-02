/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
static char g_data[1024], g_proj_dir[1100], g_rec_dir[1100], g_samples_dir[1100], g_music_dir[1100];
static char g_midi_dir[1100], g_renders_dir[1100];   /* 1.24: MIDI files to import, exports */
static void app_settings_save(void);
static int g_audio_block_pref;   /* AUDIO BUFFER: 0 = the launcher's choice, else 256 / 512 / 1024 (next start) */
const char *CUT_NAME[NCUT] = { "START", "END", "GAIN", "FADE IN", "FADE OUT", "PITCH", "FINE", "MODE", "STRETCH", "REVERSE", "NORMALISE", "FIT TO CLIP" };

/* midi.c */
typedef struct { uint8_t used, is_cc, num, kind, id; } MidiMap;
#define MIDI_MAPS 32
extern MidiMap g_midi_map[MIDI_MAPS];
extern int g_midi_learn, g_midi_learn_id;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static double play_tick(void) { return atomic_load(&g_play.tick_x1000) / 1000.0; }
static int playing(void) { return atomic_load(&g_play.playing); }
static double countin_left(void) { return atomic_load(&g_play.countin_x1000) / 1000.0; }
/* where a played note goes: the tick the player heard when the button or key went down */
static double rec_tick(void) { return audio_heard_tick(g_event_wall > 0 ? g_event_wall : now_seconds()); }
/* recording preferences, saved in settings.conf */
static int g_countin;        /* bars of count-in before a recording starts: 0, 1, 2 */
static const char *const REC_SRC_NAME[NREC_SRC] = { "NOTES + STICKS", "THE MIX", "AUDIO INPUT", "ARMED CHANNELS" };
/* the audio of a frozen clip was made from its notes: editing it would part the two */
static int clip_ice(int ci) {
    if (ci < 0 || ci >= MAX_CLIPS || !g_song.clip[ci].used || !g_song.clip[ci].frozen) return 0;
    ui_toast("Frozen clip: unfreeze it to edit (START + X, RENDER)");
    return 1;
}
static int g_rec_replace;    /* loop recording: 0 = overdub (add), 1 = replace each pass */
static int g_rec_quant;      /* recorded note starts: 0 = 1/16, 1 = 1/32, 2 = off (as played) */
static const char *REC_Q_NAME[3] = { "1/16", "1/32", "OFF  (as played)" };

/* the button mapped to A ("Select / place") held down: d-pad changes values */
/* the left stick as the channel's two settings see it, up = positive: 0 where PERFORM has an effect there */
static int stick_channel(int a) {
    float v = atomic_load(&g_play.live[a]) / (a ? -1000.f : 1000.f);
    if (g_ui.tab == TAB_PERFORM) v = live_channel_axis(g_song.live_fx, a, v);
    return (int)(v * 1000);
}
int ok_held(void) {
    if (g_ok_key) return 1;                                      /* an arrow with ALT on a computer keyboard */
    /* A tap is dispatched on release. A chord uses the latched action. */
    int a_down = 0, other = 0;
    for (int b = 0; b < B_COUNT; b++) {
        if (!g_pad.down[b]) continue;
        if (g_pad.action[b] == ACT_OK && g_pad.layer_at_press[b] == pad_layer()) a_down = 1;
        else other = 1;
    }
    return a_down && other;
}

/* ---- audition: a short note so you hear what you touch ------------------------ */
static double g_act_at;                       /* when the last button did something */
static struct { int track, note; double off_at; } g_aud = { -1, 0, 0 };
static struct { int track, note, vel, whole; } g_aud_late = { -1, 0, 0, 0 };
/* how long a preview holds its note: an instrument needs time to be known by its sound, a third of a second hides it */
static double sound_seconds(const Track *tr, int note, int vel) {
    const SmpInst *in = smp_track_inst(tr); const Sample *f = smp_track_file(tr); double len;
    if (!smp_track(tr) || track_pads(tr)) return .35;
    if (in && in->nz) {
        const int k = smp_zone(in, note, vel, 0); const SmpZone *z = &in->z[k < 0 ? 0 : k];
        if (z->loopb && smp_pick(tr->p[SMP_LOOP] / 127.f, SMP_LOOPS)) return 1.8;
        len = z->frames / (double)(in->rate ? in->rate : 44100) * exp2((z->root - note) / 12.);
        if (!strcmp(sounds_cat(in->cat), "FX")) return len > 8 ? 8 : len;
    } else if (f && f->data) len = f->frames / 44100. * exp2((60 - note) / 12.);
    else return .35;
    return len > 2.5 ? 2.5 : len < .35 ? .35 : len;
}
static void audition_for(int t, int note, int vel, int whole) {
    const Track *tr = &g_song.tr[t]; g_aud_late.track = -1;
    if (g_aud.track >= 0) { cmd_send((Cmd){ CMD_NOTE_OFF, g_aud.track, g_aud.note, 0, 0 }); g_aud.track = -1; }       /* first: the last sound must not ring under the next one's name */
    if (smp_track(tr) && tr->wsound && !sounds_need(tr->wsound - 1, 0)) {       /* still being read: it sounds as soon as it is there */
        if (sounds_loading(tr->wsound - 1)) { g_aud_late.track = t; g_aud_late.note = note; g_aud_late.vel = vel; g_aud_late.whole = whole; }
        return;
    }
    cmd_send((Cmd){ CMD_NOTE_ON, t, note, vel, 0 });
    g_aud.track = t; g_aud.note = note; g_aud.off_at = now_seconds() + (whole ? sound_seconds(tr, note, vel) : .35);
}
static void audition_stop(void) { g_aud_late.track = -1; if (g_aud.track >= 0) cmd_send((Cmd){ CMD_NOTE_OFF, g_aud.track, g_aud.note, 0, 0 }); g_aud.track = -1; }
static void audition(int t, int note, int vel) { audition_for(t, note, vel, 0); }          /* one note, as in a clip */
static void audition_late(void) {
    if (g_aud_late.track < 0) return;
    g_ui.dirty = 1;
    if (g_aud_late.track < g_song.track_count) audition_for(g_aud_late.track, g_aud_late.note, g_aud_late.vel, g_aud_late.whole); else g_aud_late.track = -1;
}
static int track_note(int t) {     /* a typical note to audition a track with */
    if (track_kit(&g_song.tr[t]) || smp_track(&g_song.tr[t])) return track_pad_note(&g_song.tr[t]);
    int f = plugin_flags(g_song.tr[t].engine);
    return (f & PF_MONO) ? 45 : 60;
}
static void audition_sound(int t, int vel) { audition_for(t, track_note(t), vel, 1); }     /* the sound of a channel: what is it? */

/* ---- the song changes everyone makes ------------------------------------------ */
static void set_param(int t, int k, int v) {
    song_lock(); g_song.tr[t].p[k] = (uint8_t)clampi(v, 0, 127); song_unlock();
}

/* ---- arm + automation ------------------------------------------------------------- */
static void rec_toggle(void);

/* ---- arm + automation ------------------------------------------------------------- */
static void arm_toggle(int t) {
    if (t < 0 || t >= g_song.track_count) return;
    undo_push(0);
    song_lock(); g_song.tr[t].armed ^= 1; song_unlock();
    if (g_song.tr[t].armed) ui_toast("%s ARMED  \xC2\xB7  A again to disarm  \xC2\xB7  REC + play", g_song.tr[t].name);
    else ui_toast("%s disarmed", g_song.tr[t].name);
}

/* Add a visible automation mapping: a stick -> a channel parameter. The first
 * press puts STICK L X -> CUTOFF in the matrix; later presses add the next
 * parameter/stick pair. It also enables auto-write and the channel arm. */
static void automation_add(int t) {
    if (t < 0 || t >= g_song.track_count) return;
    Track *tr = &g_song.tr[t];
    int stick_slots = 0;
    for (int m = 0; m < tr->nmod; m++) if (tr->mod[m].amount && tr->mod[m].src >= MOD_LX && tr->mod[m].src <= MOD_RY) stick_slots++;
    static const int DST[8] = { P_M5, P_M6, P_M7, P_M2, P_M1, P_M8, P_SENDA, P_SENDB };
    int src = MOD_LX + (stick_slots % 4);
    int dst = DST[stick_slots % 8];
    undo_push(0);
    song_lock();
    int at = mod_add(tr, src, dst, 64);
    tr->auto_write = 1;
    tr->armed = 1;
    song_unlock();
    if (g_song.rec_src != REC_NOTES) { song_lock(); g_song.rec_src = REC_NOTES; song_unlock(); cmd_send((Cmd){ CMD_REC_SRC, REC_NOTES, 0, 0, 0 }); }
    if (!g_ui.rec) rec_toggle();
    ui_toast("AUTO %d: %s -> %s  \xC2\xB7  armed + REC  \xC2\xB7  PLAY over a MIDI clip and move the stick", at + 1, MOD_SRC_NAME[src], track_param(t, dst));
}
static int scale_note(int degree, int base_oct) {   /* degree 0.. in the song's scale */
    static const int MIN[7] = { 0, 2, 3, 5, 7, 8, 10 }, MAJ[7] = { 0, 2, 4, 5, 7, 9, 11 };
    int o = degree / 7, d = degree % 7;
    return 12 * (base_oct + 1) + g_song.key + (g_song.scale ? MAJ[d] : MIN[d]) + 12 * o;
}


static int file_exists(const char *p) { struct stat st; return stat(p, &st) == 0; }
/* a file name of its own, also when several are made within one second */
static void rn_path(char *p, size_t n, const char *dir, const char *what) {
    char when[32]; time_t now = time(NULL); strftime(when, sizeof when, "%Y%m%d-%H%M%S", localtime(&now));
    for (int k = 1; k < 1000; k++) {
        if (k == 1) snprintf(p, n, "%s/%s-%s.wav", dir, what, when); else snprintf(p, n, "%s/%s-%s-%d.wav", dir, what, when, k);
        if (!file_exists(p)) return;
    }
}
