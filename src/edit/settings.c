/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- settings ------------------------------------------------------------------------- */
enum { SR_SAVE, SR_LOAD, SR_NEW, SR_DEMO, SR_EXPORT, SR_STEMS, SR_MIDI_EXPORT, SR_MIDI_IMPORT, SR_TEMPO, SR_KEY, SR_SWING, SR_CHSWING, SR_ENGINE, SR_WAVEMAX, SR_BUFFER, SR_TOUR, SR_ABOUT, SR_ENGINES, SR_NAMED_SAVE, SR_NAMED_LOAD, SR_RECOVER, SR_RELINK, NSONG };
enum { RR_SOURCE, RR_COUNTIN, RR_LOOPREC, RR_QUANT, RR_NOTES, RR_MIX, RR_CHANNELS, RR_INPUT, RR_WRITE, RR_CLOSE, NRECORD };
enum { TH_THEME, TH_SCALE, TH_SPLIT, TH_DESKTOP, TH_KEYS, TH_PREVIEW, TH_INFO, NTHEME_ROWS };
static int th_row(int i) { return i >= TH_KEYS && !g_keyboard ? i + 1 : i; }        /* no KEYBOARD row where there is none */
static const char *NOTE_NAMES[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static void slot_path(char *out, size_t n, int slot) { snprintf(out, n, "%s/SONG%d.d4a", g_proj_dir, slot + 1); }
/* Select files without a fixed list limit. Scan only on entry or navigation,
 * never in the frame loop. The PROJECT- prefix protects reserved slot names. */
static char named_file[128], recovery_file[128];
static char draft[32];
static int name_cursor = -1, confirm_replace;
static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";

static void project_step(int recovery, int d) {
    char *current = recovery ? recovery_file : named_file;
    char first[128] = "", next[128] = "";
    DIR *dir = opendir(g_proj_dir);
    if (!dir) { current[0] = 0; return; }
    struct dirent *e;
    while ((e = readdir(dir))) {
        const char *n = e->d_name;
        size_t len = strlen(n);
        if (len >= sizeof first || n[0] == '.') continue;
        if (recovery ? (len <= 8 || strcmp(n + len - 8, ".d4a.bak")) :
            (len <= 12 || strncmp(n, "PROJECT-", 8) || strcmp(n + len - 4, ".d4a"))) continue;
        if (!first[0] || (d < 0 ? strcmp(n, first) > 0 : strcmp(n, first) < 0)) strcpy(first, n);
        int cmp = strcmp(n, current);
        if ((d < 0 ? cmp < 0 : d > 0 ? cmp > 0 : cmp == 0) &&
            (!next[0] || (d < 0 ? strcmp(n, next) > 0 : strcmp(n, next) < 0))) strcpy(next, n);
    }
    closedir(dir);
    strcpy(current, next[0] ? next : first);
}

static int offline_count(void) {
    int n = 0;
    for (int i = 0; i < MAX_SAMPLES; i++) n += g_samples[i].path[0] && !g_samples[i].data;
    return n;
}
static void offline_step(int d) {
    for (int i = 0; i < MAX_SAMPLES; i++) {
        relink_slot = (relink_slot + d + MAX_SAMPLES) % MAX_SAMPLES;
        if (g_samples[relink_slot].path[0] && !g_samples[relink_slot].data) return;
        if (!d) d = 1;
    }
}
static void project_open(const char *path) {
    if (g_ui.rec) { ui_toast("Stop recording first"); return; }
    if (song_load(path)) { ui_toast(file_exists(path) ? "Invalid project - song unchanged" : "Project not found"); return; }
    cmd_send((Cmd){ CMD_REC_SRC, g_song.rec_src });
    track_clamp_ui(); g_ui.clip = -1; g_ui.arr_sel_clip = -1; g_ui.overlay = OV_NONE;
    int n = offline_count();
    if (n) ui_toast("%d offline - Settings > Song > Relink", n);
    else ui_toast("Loaded %s", g_song.name);
}

static void project_edit_name(int a) {
    if (a != ACT_OK) confirm_replace = 0;
    if (a == ACT_BACK || a == ACT_MENU || a == ACT_ALT) { name_cursor = -1; return; }
    if (a == ACT_LEFT || a == ACT_RIGHT) {
        name_cursor = clampi(name_cursor + (a == ACT_LEFT ? -1 : 1), 0, (int)sizeof draft - 2);
        if (!draft[name_cursor]) draft[name_cursor] = ' ';
    } else if (a == ACT_UP || a == ACT_DOWN) {
        int n = (int)strlen(alphabet), at = (int)(strchr(alphabet, draft[name_cursor]) - alphabet);
        draft[name_cursor] = alphabet[(at + (a == ACT_UP ? 1 : n - 1)) % n];
    } else if (a == ACT_OK) {
        char name[32], path[1300], old[32];
        snprintf(name, sizeof name, "%s", draft + strspn(draft, " "));
        size_t len = strlen(name);
        while (len && name[len - 1] == ' ') name[--len] = 0;
        if (!len) { ui_toast("Choose a name"); return; }
        snprintf(path, sizeof path, "%s/PROJECT-%s.d4a", g_proj_dir, name);
        if (file_exists(path) && !confirm_replace) { confirm_replace = 1; ui_toast("Press A again to replace %s", name); return; }
        song_lock(); strcpy(old, g_song.name); strcpy(g_song.name, name); song_unlock();
        if (song_save(path)) {
            song_lock(); strcpy(g_song.name, old); song_unlock();
            ui_toast("Save failed"); return;
        }
        snprintf(named_file, sizeof named_file, "PROJECT-%s.d4a", name);
        name_cursor = -1;
        ui_toast("Saved %s", name);
    }
}

enum { MR_USB, MR_WIFI, MR_LINK, MR_CLOCK, MR_IN, MR_LEARN_SET, MR_LEARN_ACT, MR_MAP0 };
int settings_rows(void) {
    if (g_ui.set_page == SET_PAD) return 1 + B_COUNT - 3;
    if (g_ui.set_page == SET_MIDI) { int n = MR_MAP0; for (int i = 0; i < MIDI_MAPS; i++) n += g_midi_map[i].used; return n; }
    if (g_ui.set_page == SET_RECORD) return NRECORD;
    if (g_ui.set_page == SET_RENDER) return NRENDER;
    if (g_ui.set_page == SET_THEME) return NTHEME_ROWS - !g_keyboard;
    return NSONG;
}
static int pad_row_button(int r) { int b = r - 1; if (b >= B_SELECT) b += 2; return b; }   /* skip SELECT / START */
static int learn_action = ACT_UP;
static int midi_row_map(int r) { int k = r - MR_MAP0; for (int i = 0; i < MIDI_MAPS; i++) if (g_midi_map[i].used && k-- == 0) return i; return -1; }
const char *settings_row(int i, int *hdr) {
    static char b[160];
    *hdr = 0;
    if (g_ui.set_page == SET_PAD) {
        if (i == 0) { snprintf(b, sizeof b, "LAYER   < %s >", g_ui.map_layer == 0 ? "PLAIN" : g_ui.map_layer == 1 ? "HOLD SELECT" : g_ui.map_layer == LAYER_FN ? "HOLD " FN_KEY : "HOLD START"); *hdr = 1; return b; }
        int bt = pad_row_button(i);
        snprintf(b, sizeof b, "%-7s %s", BNAME[bt], ACT_NAME[g_pad_map[g_ui.map_layer][bt]]);
        return b;
    }
    if (g_ui.set_page == SET_MIDI) {
        if (i == MR_USB) {
            if (!midi_switch_available()) snprintf(b, sizeof b, "USB MIDI       NOT AVAILABLE  (no r36midi)");
            else if (midi_switch_busy()) snprintf(b, sizeof b, "USB MIDI       < WORKING... >");
            else snprintf(b, sizeof b, "USB MIDI       < %s >%s", midi_usb_on() ? "ON" : "OFF", midi_usb_on() ? "   cable in" : "");
            return b;
        }
        if (i == MR_WIFI) {
            if (!midi_switch_available()) snprintf(b, sizeof b, "WiFi MIDI      NOT AVAILABLE  (no r36midi)");
            else if (midi_switch_busy()) snprintf(b, sizeof b, "WiFi MIDI      < WORKING... >");
            else snprintf(b, sizeof b, "WiFi MIDI      < %s >   %s", midi_wifi_on() ? "ON" : "OFF", midi_net_name());
            return b;
        }
        if (i == MR_LINK) {
            snprintf(b, sizeof b, "ABLETON LINK   < %s >   %d peer%s", link_enabled() ? "ON" : "OFF", link_peers(), link_peers() == 1 ? "" : "s");
            return b;
        }
        if (i == MR_CLOCK) {
            int m = atomic_load(&g_midi_clock);
            if (m == MCLK_SEND) snprintf(b, sizeof b, "MIDI CLOCK     < SEND >   gear follows daw4all (start / stop / bar)");
            else if (m == MCLK_FOLLOW) {
                MclkSnap xs; double bpm = mclk_get(&xs) ? mclk_bpm(&xs, now_seconds()) : 0;
                if (link_enabled()) snprintf(b, sizeof b, "MIDI CLOCK     < FOLLOW >   Link is on: Link leads");
                else if (bpm > 0) snprintf(b, sizeof b, "MIDI CLOCK     < FOLLOW >   %.1f BPM in, %s", bpm, xs.running ? "playing" : "stopped");
                else snprintf(b, sizeof b, "MIDI CLOCK     < FOLLOW >   waiting for a clock...");
            } else snprintf(b, sizeof b, "MIDI CLOCK     < OFF >");
            return b;
        }
        if (i == MR_IN) { snprintf(b, sizeof b, "MIDI IN: %s", midi_status()); *hdr = 1; return b; }
        if (i == MR_LEARN_SET) { snprintf(b, sizeof b, "LEARN SETTING  < %s >%s", track_param(g_ui.track, g_midi_learn_id < NPARAMS ? g_midi_learn_id : 0), g_midi_learn == 1 ? "   (move a knob...)" : "   A = learn"); return b; }
        if (i == MR_LEARN_ACT) { snprintf(b, sizeof b, "LEARN BUTTON   < %s >%s", ACT_NAME[learn_action], g_midi_learn == 2 ? "   (press a key / pad...)" : "   A = learn"); return b; }
        int m = midi_row_map(i);
        if (m < 0) return "";
        MidiMap *mm = &g_midi_map[m];
        snprintf(b, sizeof b, "%s %3d  ->  %s   (B removes)", mm->is_cc ? "CC  " : "NOTE", mm->num, mm->kind ? ACT_NAME[mm->id % NACT] : track_param(g_ui.track, mm->id % NPARAMS));
        return b;
    }
    char p[1200];
    if (g_ui.set_page == SET_THEME) {
        switch (th_row(i)) {
        case TH_THEME: snprintf(b, sizeof b, "THEME  < %s >", theme_name(theme_current())); break;
        case TH_DESKTOP: snprintf(b, sizeof b, "DESKTOP LAYOUT  < %s >", g_ui_config.desktop_layout ? "ON" : "OFF"); break;
        case TH_SCALE: snprintf(b, sizeof b, "UI SIZE  < %d %% >   %s", g_ui_config.size, ui_size_step(-1) == g_ui_config.size ? "smallest that can be read here" : ui_size_step(1) == g_ui_config.size ? "biggest that fits here" : "smaller shows more at once"); break;
        case TH_SPLIT: snprintf(b, sizeof b, "SPLIT VIEW  < %s >   %s", g_ui_config.split ? "OFF" : "AUTO", g_ui_config.split ? "one page at a time" : g_lay.split ? "two pages at once" : "two pages when both fit: a big screen or a smaller UI SIZE"); break;
        case TH_KEYS: snprintf(b, sizeof b, "KEYBOARD  < %s >   %s", g_ui_config.keys ? "PAD BUTTONS" : "DAW SHORTCUTS", g_ui_config.keys ? "Z X S A = A B X Y" : "H lists them"); break;
        case TH_PREVIEW: snprintf(b, sizeof b, "PREVIEW   panels, text, accent, play and the 16 channel colours"); *hdr = 1; break;
        case TH_INFO: snprintf(b, sizeof b, "Saved in data/settings.conf   \xC2\xB7   left/right or A changes"); *hdr = 1; break;
        }
        return b;
    }
    if (g_ui.set_page == SET_RENDER) return render_row(i, hdr);
    if (g_ui.set_page == SET_RECORD) {
        switch (i) {
        case RR_SOURCE: snprintf(b, sizeof b, "RECORD SOURCE  < %s >", g_song.rec_src == REC_MIX ? "THE MIX (resample)" : REC_SRC_NAME[g_song.rec_src]); break;
        case RR_COUNTIN: snprintf(b, sizeof b, "COUNT-IN  < %s >", g_countin == 0 ? "OFF" : g_countin == 1 ? "1 BAR" : "2 BARS"); break;
        case RR_LOOPREC: snprintf(b, sizeof b, "LOOP RECORDING  < %s >", g_rec_replace ? "REPLACE  (each pass replaces the last)" : "OVERDUB  (add to what is there)"); break;
        case RR_QUANT: snprintf(b, sizeof b, "RECORD QUANTISE  < %s >", REC_Q_NAME[g_rec_quant]); break;
        case RR_NOTES: snprintf(b, sizeof b, "NOTES + STICKS   pads / MIDI notes + stick automation"); *hdr = 1; break;
        case RR_MIX: snprintf(b, sizeof b, "THE MIX   resample the master into a new audio clip"); *hdr = 1; break;
        case RR_CHANNELS: snprintf(b, sizeof b, "ARMED CHANNELS   each into an audio channel of its own"); *hdr = 1; break;
        case RR_INPUT: snprintf(b, sizeof b, "AUDIO INPUT   line in / mic; over an audio clip: an overdub"); *hdr = 1; break;
        case RR_WRITE: snprintf(b, sizeof b, "AUTO on a MIX strip sets this source and turns REC on"); *hdr = 1; break;
        case RR_CLOSE: snprintf(b, sizeof b, "Arm the channel with R on its strip, then play"); *hdr = 1; break;
        }
        return b;
    }
    switch (i) {
    case SR_NAMED_SAVE:
        if (name_cursor >= 0) snprintf(b, sizeof b, "%.*s[%c]%s   UP/DOWN letter   <> move   A save   B cancel",
            name_cursor, draft, draft[name_cursor], draft + name_cursor + 1);
        else snprintf(b, sizeof b, "SAVE AS    %s   (A edit name)", g_song.name);
        break;
    case SR_NAMED_LOAD: snprintf(b, sizeof b, "OPEN PROJECT    < %s >", named_file[0] ? named_file + 8 : "choose"); break;
    case SR_RECOVER: snprintf(b, sizeof b, "RECOVER    < %s >", recovery_file[0] ? recovery_file : "choose backup"); break;
    case SR_RELINK: {
        offline_step(0);
        const char *path = g_samples[relink_slot].path, *slash = strrchr(path, '/');
        int n = offline_count();
        snprintf(b, sizeof b, "RELINK    %d offline   < %s >", n, n ? (slash ? slash + 1 : path) : "none");
        break;
    }
    case SR_SAVE: slot_path(p, sizeof p, g_ui.slot); snprintf(b, sizeof b, "SAVE SONG    < slot %d >%s", g_ui.slot + 1, file_exists(p) ? "  (overwrites)" : ""); break;
    case SR_LOAD: slot_path(p, sizeof p, g_ui.slot); snprintf(b, sizeof b, "LOAD SONG    < slot %d >%s", g_ui.slot + 1, file_exists(p) ? "" : "  (empty)"); break;
    case SR_NEW: snprintf(b, sizeof b, "NEW SONG"); break;
    case SR_DEMO: snprintf(b, sizeof b, "LOAD THE DEMO"); break;
    case SR_EXPORT: snprintf(b, sizeof b, "EXPORT SONG AS WAV  (renders/)"); break;
    case SR_STEMS: snprintf(b, sizeof b, "EXPORT STEMS  one WAV per channel + FX, all from bar 1"); break;
    case SR_MIDI_EXPORT: snprintf(b, sizeof b, "EXPORT MIDI FILE  (.mid, one track per channel)"); break;
    case SR_MIDI_IMPORT: snprintf(b, sizeof b, "IMPORT MIDI FILE  as new channels (midi/ folder)"); break;
    case SR_TEMPO: snprintf(b, sizeof b, "TEMPO      < %.0f BPM >", g_song.bpm); break;
    case SR_KEY: snprintf(b, sizeof b, "KEY        < %s %s >", NOTE_NAMES[g_song.key % 12], g_song.scale ? "major" : "minor"); break;
    case SR_SWING: { int v = g_song.swing > 50 ? g_song.swing : 50;
        snprintf(b, sizeof b, "SWING      < %d %% >%s", v, v == 50 ? "  straight" : v >= 66 && v <= 67 ? "  triplet feel" : ""); break; }
    case SR_CHSWING: { int t = clampi(g_ui.track, 0, g_song.track_count - 1), v = g_song.tr[t].swing;
        if (v) snprintf(b, sizeof b, "CHANNEL SWING  %s  < %d %% >", g_song.tr[t].name, v);
        else snprintf(b, sizeof b, "CHANNEL SWING  %s  < SONG (%d %%) >", g_song.tr[t].name, swing_pct(&g_song, t));
        break; }
    case SR_ENGINE: snprintf(b, sizeof b, "NEW SYNTH CHANNELS  < %s >", PLG_NAME[g_wave_mode ? PLG_WAVE : PLG_LITE]); break;
    case SR_WAVEMAX: snprintf(b, sizeof b, "WAVE4ALL CHANNELS  < %d >   %d in use", wave_max(), wave_count()); break;
    case SR_BUFFER: {
        int now = audio_block();
        char want[24]; if (g_audio_block_pref) snprintf(want, sizeof want, "%d", g_audio_block_pref); else snprintf(want, sizeof want, "AUTO");
        if (now) snprintf(b, sizeof b, "AUDIO BUFFER < %s >   now %d (%.1f ms)  \xC2\xB7  late %d%s", want, now, now * 1000.0 / g_rate,
                          atomic_load(&g_play.late), g_audio_block_pref && g_audio_block_pref != now ? "  \xC2\xB7  restart to apply" : "");
        else snprintf(b, sizeof b, "AUDIO BUFFER < %s >   (no audio device)", want);
        break;
    }
    case SR_TOUR: snprintf(b, sizeof b, "WALKTHROUGH  %s", g_tour >= 0 ? "< ON: step %d of 7 >" : "(A starts it)"); if (g_tour >= 0) { char tmp[64]; snprintf(tmp, sizeof tmp, b, g_tour + 1); snprintf(b, sizeof b, "%s", tmp); } break;
    case SR_ABOUT: snprintf(b, sizeof b, "daw4all %s  -  %s", D4A_VERSION, D4A_CREDIT); *hdr = 1; break;
    case SR_ENGINES: snprintf(b, sizeof b, "ENGINES  %s", D4A_ENGINES); *hdr = 1; break;
    }
    return b;
}
static void settings_action(int a) {
    static const int ORDER[SET_COUNT] = { SET_SONG, SET_RECORD, SET_RENDER, SET_THEME, SET_PAD, SET_MIDI };
    if (name_cursor >= 0 && g_ui.set_page == SET_SONG && g_ui.ov_sel == SR_NAMED_SAVE) {
        project_edit_name(a); return;
    }
    name_cursor = -1;
    if (a == ACT_TAB_PREV || a == ACT_TAB_NEXT) {
        int k = 0;
        for (int i = 0; i < SET_SHOWN; i++) if (ORDER[i] == g_ui.set_page) k = i;
        if (g_ui.set_page == SET_PAD) mapping_save(g_data);
        if (g_ui.set_page == SET_MIDI) { g_midi_learn = 0; midi_save(g_data); }
        k = (k + (a == ACT_TAB_NEXT ? 1 : SET_SHOWN - 1)) % SET_SHOWN;
        g_ui.set_page = ORDER[k]; g_ui.ov_sel = 0; g_ui.ov_scroll = 0;
        return;
    }
    int n = settings_rows(), r = g_ui.ov_sel;
    int d = a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : 0;
    if (a == ACT_UP || a == ACT_DOWN) {
        g_ui.ov_sel = clampi(r + (a == ACT_UP ? -1 : 1), 0, n - 1);
        if (g_ui.set_page == SET_SONG && (g_ui.ov_sel == SR_NAMED_LOAD || g_ui.ov_sel == SR_RECOVER))
            project_step(g_ui.ov_sel == SR_RECOVER, 0);
        return;
    }
    if (g_ui.set_page == SET_PAD) {
        if (a == ACT_BACK) { mapping_save(g_data); g_ui.overlay = OV_NONE; ui_toast("Gamepad mapping saved"); return; }
        if (r == 0 && d) { g_ui.map_layer = (g_ui.map_layer + d + NLAYERS) % NLAYERS; return; }
        if (r > 0 && d) {
            int bt = pad_row_button(r);
            int *m = &g_pad_map[g_ui.map_layer][bt];
            *m = (*m + d + NACT) % NACT;
            if (g_ui.map_layer == LAYER_PLAIN && (bt == B_L1 || bt == B_R1) && *m != ACT_TAB_PREV && *m != ACT_TAB_NEXT) ui_toast("Careful: keep a button for changing tabs");
            return;
        }
        if (a == ACT_OK && r > 0) {                           /* A: this button back to its default */
            int save[NLAYERS][B_COUNT]; memcpy(save, g_pad_map, sizeof save);
            mapping_defaults();
            int bt = pad_row_button(r), def = g_pad_map[g_ui.map_layer][bt];
            memcpy(g_pad_map, save, sizeof save);
            g_pad_map[g_ui.map_layer][bt] = def;
        }
        return;
    }
    if (g_ui.set_page == SET_MIDI) {
        if (r == MR_LEARN_SET && d) { g_midi_learn_id = (g_midi_learn_id + d + NPARAMS) % NPARAMS; return; }
        if (r == MR_LEARN_ACT && d) { learn_action = (learn_action + d + NACT) % NACT; if (!learn_action) learn_action = d > 0 ? 1 : NACT - 1; return; }
        if (a == ACT_OK && r == MR_USB && midi_switch_available() && !midi_switch_busy()) {
            midi_switch(0, !midi_usb_on()); ui_toast("USB MIDI %s...", midi_usb_on() ? "off" : "on"); return;
        }
        if (a == ACT_OK && r == MR_WIFI && midi_switch_available() && !midi_switch_busy()) {
            midi_switch(1, !midi_wifi_on()); ui_toast("WiFi MIDI %s...", midi_wifi_on() ? "off" : "on"); return;
        }
        if (a == ACT_OK && r == MR_LINK) {
            int on = !link_enabled();
            link_enable(on);
            if (on) link_set_tempo(g_song.bpm);
            else cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });   /* back to the song's tempo */
            app_settings_save();
            ui_toast("Ableton Link %s", on ? "on - following the session tempo" : "off");
            return;
        }
        if (r == MR_CLOCK && (d || a == ACT_OK)) {
            int m = (atomic_load(&g_midi_clock) + (d ? d : 1) + 3) % 3;
            atomic_store(&g_midi_clock, m);
            app_settings_save();
            ui_toast(m == MCLK_SEND ? "MIDI clock: SEND - drum machines and sequencers follow daw4all" :
                     m == MCLK_FOLLOW ? "MIDI clock: FOLLOW - tempo, start and stop come from the MIDI master" : "MIDI clock: off");
            if (m != MCLK_FOLLOW) cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });   /* back to the song's tempo */
            return;
        }
        if (a == ACT_OK && r == MR_LEARN_SET) { g_midi_learn = 1; return; }
        if (a == ACT_OK && r == MR_LEARN_ACT) { g_midi_learn = 2; g_midi_learn_id = learn_action; return; }
        if (a == ACT_BACK) {
            int m = midi_row_map(r);
            if (m >= 0) { g_midi_map[m].used = 0; midi_save(g_data); return; }
            g_midi_learn = 0; midi_save(g_data); g_ui.overlay = OV_NONE; return;
        }
        return;
    }
    if (g_ui.set_page == SET_THEME) {
        if (a == ACT_BACK || a == ACT_ALT || a == ACT_MENU) { g_ui.overlay = OV_NONE; return; }
        r = th_row(r);
        if (r == TH_THEME && (d || a == ACT_OK)) {
            int n = theme_next(theme_current(), d ? d : 1);
            theme_set(n); app_settings_save();
            ui_toast("Theme: %s", theme_name(n));
        }
        if (r == TH_DESKTOP && (d || a == ACT_OK)) {
            g_ui_config.desktop_layout = d ? d > 0 : !g_ui_config.desktop_layout;
            ui_relayout();
            app_settings_save();
            ui_toast("Desktop layout: %s", g_ui_config.desktop_layout ? "on" : "off");
        }
        if (r == TH_SPLIT && (d || a == ACT_OK)) { g_ui_config.split = !g_ui_config.split; ui_relayout(); app_settings_save(); }
        if (r == TH_KEYS && (d || a == ACT_OK)) { g_ui_config.keys = !g_ui_config.keys; g_ui.typing = 0; app_settings_save(); ui_toast(g_ui_config.keys ? "Keyboard: the buttons of the pad" : "Keyboard: DAW shortcuts, H lists them"); }
        if (r == TH_SCALE && (d || a == ACT_OK)) {
            ui_size_set(d ? ui_size_step(d) : 100);
        }
        return;
    }
    if (g_ui.set_page == SET_RENDER) { render_action(a, r, d); return; }
    if (g_ui.set_page == SET_RECORD) {
        if (a == ACT_BACK || a == ACT_ALT || a == ACT_MENU) { g_ui.overlay = OV_NONE; return; }
        if (r == RR_COUNTIN && (d || a == ACT_OK)) {
            g_countin = (g_countin + (d ? d : 1) + 3) % 3; app_settings_save();
            ui_toast("Count-in: %s", g_countin == 0 ? "off" : g_countin == 1 ? "1 bar" : "2 bars");
        }
        if (r == RR_QUANT && (d || a == ACT_OK)) {
            g_rec_quant = (g_rec_quant + (d ? d : 1) + 3) % 3; app_settings_save();
            ui_toast("Record quantise: %s", REC_Q_NAME[g_rec_quant]);
        }
        if (r == RR_LOOPREC && (d || a == ACT_OK)) {
            g_rec_replace = !g_rec_replace; app_settings_save();
            ui_toast(g_rec_replace ? "Loop recording: REPLACE" : "Loop recording: OVERDUB");
        }
        if (r == RR_SOURCE && (d || a == ACT_OK)) {
            if (a == ACT_OK && !d) d = 1;
            song_lock(); g_song.rec_src = (uint8_t)((g_song.rec_src + d + NREC_SRC) % NREC_SRC); song_unlock();
            cmd_send((Cmd){ CMD_REC_SRC, g_song.rec_src, 0, 0, 0 });
            ui_toast("Record source: %s", REC_SRC_NAME[g_song.rec_src]);
        }
        return;
    }
    char p[1200];
    if (a == ACT_BACK || a == ACT_ALT || a == ACT_MENU) { g_ui.overlay = OV_NONE; return; }
    switch (r) {
    case SR_SAVE: case SR_LOAD:
        if (d) { g_ui.slot = (g_ui.slot + d + 8) % 8; break; }
        if (a != ACT_OK) break;
        slot_path(p, sizeof p, g_ui.slot);
        if (r == SR_SAVE) ui_toast(song_save(p) == 0 ? "Saved to slot %d" : "Could not save slot %d", g_ui.slot + 1);
        else project_open(p);
        break;
    case SR_NAMED_SAVE:
        if (a == ACT_OK) {
            memset(draft, 0, sizeof draft);
            for (int i = 0; g_song.name[i] && i < (int)sizeof draft - 1; i++) {
                int ch = toupper((unsigned char)g_song.name[i]);
                draft[i] = strchr(alphabet, ch) ? (char)ch : '_';
            }
            if (!draft[0]) draft[0] = ' ';
            name_cursor = confirm_replace = 0;
        }
        break;
    case SR_NAMED_LOAD: case SR_RECOVER: {
        project_step(r == SR_RECOVER, d);
        const char *file = r == SR_RECOVER ? recovery_file : named_file;
        if (!*file) { ui_toast(r == SR_RECOVER ? "No backups" : "No named projects"); break; }
        if (a == ACT_OK) {
            char path[1300]; snprintf(path, sizeof path, "%s/%s", g_proj_dir, file);
            project_open(path);
        }
        break;
    }
    case SR_RELINK:
        if (!offline_count()) { ui_toast("No offline samples"); break; }
        offline_step(d);
        if (a == ACT_OK) {
            g_ui.overlay = OV_BROWSER; g_ui.browse_for = 4;
            g_br_dir[0] = g_br_query[0] = 0; g_ui.ov_sel = g_ui.ov_scroll = 0;
            br_scan();
        }
        break;
    case SR_NEW: if (a == ACT_OK) { cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 }); undo_push(0); song_new(); track_clamp_ui(); g_ui.clip = -1; g_ui.arr_sel_clip = -1; g_ui.overlay = OV_NONE; ui_toast("New song"); } break;
    case SR_DEMO: if (a == ACT_OK) { cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 }); undo_push(0); song_demo(); demo_load_audio(); track_clamp_ui(); g_ui.clip = -1; g_ui.arr_sel_clip = -1; g_ui.overlay = OV_NONE; ui_toast("Demo loaded"); } break;
    case SR_EXPORT: case SR_STEMS:
        if (a == ACT_OK) {
            int32_t end = song_end();
            if (!end) { ui_toast("Nothing to export"); break; }
            char name[64], safe[40]; time_t now = time(NULL); strftime(name, sizeof name, "%Y%m%d-%H%M%S", localtime(&now));
            snprintf(safe, sizeof safe, "%s", g_song.name);
            for (char *c = safe; *c; c++) if (*c == '/' || *c == '\\') *c = '_';
            mkdir(g_renders_dir, 0755);
            cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 });
            double t0 = now_seconds();
            if (r == SR_EXPORT) {
                snprintf(p, sizeof p, "%s/%s-%s.wav", g_renders_dir, safe, name);
                int ok = export_wav(p, 0, end) == 0;
                ui_toast(ok ? "Exported in %.1f s: renders/%s-%s.wav" : "Export failed", now_seconds() - t0, safe, name);
            } else {
                char dir[1200]; snprintf(dir, sizeof dir, "%s/%s-%s STEMS", g_renders_dir, safe, name);
                mkdir(dir, 0755);
                snprintf(p, sizeof p, "%s/MIX.wav", dir);
                int ns = 0, ok = export_render(p, dir, 0, end, &ns) == 0;
                if (ok) ui_toast("%d stems + MIX in %.1f s: renders/%s-%s STEMS/", ns, now_seconds() - t0, safe, name);
                else ui_toast("Stem export failed (card full?)");
            }
        }
        break;
    case SR_MIDI_EXPORT:
        if (a == ACT_OK) {
            char name[64], safe[40], msg[200]; time_t now = time(NULL); strftime(name, sizeof name, "%Y%m%d-%H%M%S", localtime(&now));
            snprintf(safe, sizeof safe, "%s", g_song.name);
            for (char *c = safe; *c; c++) if (*c == '/' || *c == '\\') *c = '_';
            mkdir(g_renders_dir, 0755);
            snprintf(p, sizeof p, "%s/%s-%s.mid", g_renders_dir, safe, name);
            midi_file_export(p, msg, sizeof msg);
            ui_toast("%s", msg);
        }
        break;
    case SR_MIDI_IMPORT:
        if (a == ACT_OK) { g_ui.overlay = OV_BROWSER; g_ui.browse_for = 3; g_br_dir[0] = 0; g_ui.ov_sel = 0; g_ui.ov_scroll = 0; }
        break;
    case SR_TEMPO: if (d) {
        song_lock(); g_song.bpm = (float)clampi((int)g_song.bpm + d, 20, 300); song_unlock();
        cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });
        if (link_enabled()) link_set_tempo(g_song.bpm);
    } break;
    case SR_KEY: if (d) { song_lock(); int k = g_song.key + g_song.scale * 12 + d; k = (k + 24) % 24; g_song.key = (uint8_t)(k % 12); g_song.scale = (uint8_t)(k / 12); song_unlock(); } break;
    case SR_SWING: if (d) {
        undo_push(960);
        song_lock(); g_song.swing = (uint8_t)clampi((g_song.swing > 50 ? g_song.swing : 50) + d, 50, 75); song_unlock();
    } break;
    case SR_CHSWING: if (d || a == ACT_OK) {
        int t = clampi(g_ui.track, 0, g_song.track_count - 1), v = g_song.tr[t].swing;
        if (a == ACT_OK && !d) v = 0;                                   /* A: follow the song again */
        else v = v == 0 ? (d > 0 ? 50 : 75) : v + d;                    /* SONG <-> 50 .. 75 */
        if (v < 50 || v > 75) v = 0;
        undo_push(961);
        song_lock(); g_song.tr[t].swing = (uint8_t)v; song_unlock();
    } break;
    case SR_ENGINE: if (d || a == ACT_OK) {
        g_wave_mode = !g_wave_mode;
        app_settings_save();
        ui_toast("New synth channels start as %s. Each channel: SYNTH > presets.", PLG_NAME[g_wave_mode ? PLG_WAVE : PLG_LITE]);
    } break;
    case SR_BUFFER: if (d || a == ACT_OK) {
        static const int B[4] = { 0, 256, 512, 1024 };
        int i = 0; while (i < 3 && B[i] != g_audio_block_pref) i++;
        i = (i + (d ? d : 1) + 4) % 4; g_audio_block_pref = B[i];
        atomic_store(&g_play.late, 0);
        app_settings_save();
        if (g_audio_block_pref) ui_toast("Audio buffer %d frames (%.1f ms) from the next start. Watch \"late\": it should stay 0.", g_audio_block_pref, g_audio_block_pref * 1000.0 / g_rate);
        else ui_toast("Audio buffer: the launcher's choice from the next start");
    } break;
    case SR_TOUR: if (a == ACT_OK || d) {
        if (g_tour >= 0) { g_tour = -1; ui_toast("Walkthrough off"); }
        else { tour_start(); g_ui.overlay = OV_NONE; g_ui.tab = TAB_ARRANGE; g_ui.arr_chan = 0; ui_toast("Walkthrough: follow the card at the top"); }
        app_settings_save();
    } break;
    case SR_WAVEMAX: if (d) {
        wave_set_max(clampi(wave_max() + d, 1, WAVE_MAX_TRACKS));
        if (wave_count() > wave_max())   /* fewer allowed: the last channels play LITE */
            for (int t = MAX_TRACKS - 1; t >= 0 && wave_count() > wave_max(); t--) wave_detach(t);
        app_settings_save();
    } break;
    }
}

/* ---- tap tempo -------------------------------------------------------------------------
 * Tap along on the beat: the tempo is the average of the last taps (up to 8 gaps), so it
 * settles fast and one late tap barely moves it. A pause of more than 2 s starts over.
 * Club music sits on whole BPM, so a result within 0.15 of a whole number snaps to it;
 * otherwise it keeps one decimal. Needs 4 taps (3 gaps) before it changes the tempo. */
static double g_taps[9]; static int g_ntaps;
static void tap_tempo(void) {
    double now = now_seconds();
    if (g_ntaps && now - g_taps[g_ntaps - 1] > 2.0) g_ntaps = 0;
    if (g_ntaps == 9) { memmove(g_taps, g_taps + 1, sizeof(double) * 8); g_ntaps = 8; }
    g_taps[g_ntaps++] = now;
    if (g_ntaps < 4) { ui_toast("Tap tempo: %d", g_ntaps); return; }
    double bpm = 60.0 * (g_ntaps - 1) / (g_taps[g_ntaps - 1] - g_taps[0]);
    if (bpm < 40 || bpm > 300) { ui_toast("Tap tempo: too slow / fast"); return; }
    double w = floor(bpm + 0.5);
    bpm = fabs(bpm - w) < 0.15 ? w : floor(bpm * 10 + 0.5) / 10;
    song_lock(); g_song.bpm = (float)bpm; song_unlock();
    cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, bpm }); atomic_store(&g_play.bpm_x100, (int)(bpm * 100));
    if (link_enabled()) link_set_tempo(bpm);
    ui_toast("Tap tempo: %.1f BPM", bpm);
}

/* the browser's choice for IMPORT MIDI FILE: new channels from the ARRANGE cursor bar */
static void midi_import_pick(const char *path) {
    char msg[240];
    cmd_send((Cmd){ CMD_STOP, 0, 0, 0, 0 });
    int got = midi_file_import(path, g_ui.bar * BAR_TICKS, msg, sizeof msg);
    track_clamp_ui();
    if (got > 0) { g_ui.overlay = OV_NONE; g_ui.tab = TAB_ARRANGE; g_ui.track = g_song.track_count - got; g_ui.clip = -1; arr_follow(); }
    ui_toast("%s", msg);
}
