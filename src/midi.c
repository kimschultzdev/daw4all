/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* midi.c -- MIDI in, MIDI out, MIDI learn and the R36 USB / WiFi MIDI switches.
 *
 * Linux handhelds: every /dev/snd/midiC*D* device is opened read/write and
 * polled from the main loop -- no ALSA library, no reader thread. A USB
 * keyboard, the R36's USB MIDI gadget (card R36MIDI) and the WiFi port
 * (VirMIDI through rtpmidid) all appear as these devices and work the same.
 *
 * Out: the audio thread never touches a device. It pushes 3-byte messages
 * into a single-producer / single-consumer ring; the main loop empties it in
 * midi_poll(). A track whose engine is MIDI OUT sends its notes there.
 *
 * The USB and WiFi MIDI on/off switches run the R36's r36midi scripts in a
 * thread (the USB gadget waits for the 5 V rail, so it can take a moment) and
 * report the last line back as a toast. D4A_R36MIDI points at the r36midi
 * folder; the launcher sets it on the device.
 *
 * MIDI learn: a CC or note can drive any track parameter or any action. The
 * table is saved as midi.conf next to mapping.conf. */
#include "daw.h"
#include "midiclock.h"
#if defined(__linux__) && !defined(__ANDROID__)
#define D4A_RAW_MIDI 1                    /* /dev/snd/midi*: Android apps may not open them */
#else
#define D4A_RAW_MIDI 0
#endif
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#if defined(__linux__) || defined(__APPLE__)
#include <unistd.h>
#endif

typedef struct { uint8_t used, is_cc, num, kind, id; } MidiMap;   /* kind 0 = setting (P_*), 1 = action */
#define MIDI_MAPS 32
MidiMap g_midi_map[MIDI_MAPS];
int g_midi_learn, g_midi_learn_id;

/* ---- MIDI out ring: audio thread -> writer thread ------------------------------------
 * Every message carries the clock time it is due: the audio thread stamps it with
 * the moment its sample is heard (block start + output latency + the sample's
 * offset), and the writer sends it then. Notes and clock pulses leave in time
 * with the audio instead of in a burst at the start of each 11-23 ms block. */
#define OUTQ 1024
typedef struct { uint8_t b[3], n; double due; } OutMsg;
static OutMsg g_outq[OUTQ];
static _Atomic unsigned g_oh, g_ot;
static double g_out_t0, g_out_rate = 44100;   /* audio thread only */
static int g_out_mute;
_Atomic int g_midi_clock;                       /* MCLK_OFF / MCLK_SEND / MCLK_FOLLOW (settings.conf) */

void midi_out_frame0(double t, int rate) { g_out_t0 = t; if (rate > 0) g_out_rate = rate; }
void midi_out_mute(int on) { g_out_mute = on; }
static void out_push(int n, uint8_t a, uint8_t b, uint8_t c, int delay) {
    if (g_out_mute) return;                       /* offline renders (export, bench) send nothing */
    unsigned h = atomic_load_explicit(&g_oh, memory_order_relaxed);
    unsigned t = atomic_load_explicit(&g_ot, memory_order_acquire);
    if (h - t >= OUTQ) return;                    /* full: drop, never block the audio thread */
    OutMsg *m = &g_outq[h & (OUTQ - 1)];
    m->b[0] = a; m->b[1] = b; m->b[2] = c; m->n = (uint8_t)n;
    m->due = g_out_t0 + (delay > 0 ? delay : 0) / g_out_rate;
    atomic_store_explicit(&g_oh, h + 1, memory_order_release);
}
void midi_out_note_at(int ch, int note, int vel, int on, int delay) {
    if (ch < 1) ch = 1;
    if (ch > 16) ch = 16;
    if (note < 0 || note > 127) return;
    if (vel < 0) vel = 0;
    if (vel > 127) vel = 127;
    out_push(3, (uint8_t)((on ? 0x90 : 0x80) | (ch - 1)), (uint8_t)note, (uint8_t)vel, delay);
}
void midi_out_note(int ch, int note, int vel, int on) { midi_out_note_at(ch, note, vel, on, 0); }
void midi_out_cc(int ch, int cc, int val) {
    if (ch < 1) ch = 1;
    if (ch > 16) ch = 16;
    if (cc < 0 || cc > 127 || val < 0 || val > 127) return;
    out_push(3, (uint8_t)(0xB0 | (ch - 1)), (uint8_t)cc, (uint8_t)val, 0);
}
void midi_out_rt(int byte, int delay) { out_push(1, (uint8_t)byte, 0, 0, delay); }
void midi_out_spp(int sixteenths, int delay) {
    if (sixteenths < 0) sixteenths = 0;
    if (sixteenths > 16383) sixteenths = 16383;
    out_push(3, 0xF2, (uint8_t)(sixteenths & 127), (uint8_t)(sixteenths >> 7), delay);
}
static int out_peek(OutMsg **m) {
    unsigned t = atomic_load_explicit(&g_ot, memory_order_relaxed);
    if (t == atomic_load_explicit(&g_oh, memory_order_acquire)) return 0;
    *m = &g_outq[t & (OUTQ - 1)];
    return 1;
}
static void out_pop(void) { atomic_store_explicit(&g_ot, atomic_load_explicit(&g_ot, memory_order_relaxed) + 1, memory_order_release); }
/* test mode: what would have gone out, one line per message: due time and bytes */
int midi_out_drain_log(FILE *f) {
    OutMsg *m; int n = 0;
    while (out_peek(&m)) {
        if (f) { fprintf(f, "%.6f", m->due); for (int i = 0; i < m->n; i++) fprintf(f, " %02X", m->b[i]); fputc('\n', f); }
        out_pop(); n++;
    }
    return n;
}

/* ---- MIDI in ring: reader thread -> main loop (notes, CCs, with the time they arrived) */
#define INQ 512
typedef struct { uint8_t st, d1, d2; double t; } InMsg;
static InMsg g_inq[INQ];
static _Atomic unsigned g_ih, g_it;
#if D4A_RAW_MIDI
static void in_push(uint8_t st, uint8_t d1, uint8_t d2, double t) {
    unsigned h = atomic_load_explicit(&g_ih, memory_order_relaxed);
    if (h - atomic_load_explicit(&g_it, memory_order_acquire) >= INQ) return;
    g_inq[h & (INQ - 1)] = (InMsg){ st, d1, d2, t };
    atomic_store_explicit(&g_ih, h + 1, memory_order_release);
}
#endif
static int in_recv(InMsg *m) {
    unsigned t = atomic_load_explicit(&g_it, memory_order_relaxed);
    if (t == atomic_load_explicit(&g_ih, memory_order_acquire)) return 0;
    *m = g_inq[t & (INQ - 1)];
    atomic_store_explicit(&g_it, t + 1, memory_order_release);
    return 1;
}

static _Atomic int g_run;

/* ---- Linux raw MIDI ------------------------------------------------------------------ */
#if D4A_RAW_MIDI
static SDL_SpinLock g_dev_lock;
#include <fcntl.h>
#include <glob.h>
#include <unistd.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#define MAXDEV 8
static int g_fd[MAXDEV], g_nfd;
static char g_path[MAXDEV][64], g_label[MAXDEV][40];
static uint8_t g_st[MAXDEV], g_d[MAXDEV][2];
static int g_dn[MAXDEV];

static void port_label(const char *path, char *out, int n) {
    int card = 0;
    const char *p = strstr(path, "midiC");
    if (p) card = atoi(p + 5);
    char f[64], id[64] = "";
    snprintf(f, sizeof f, "/proc/asound/card%d/id", card);
    FILE *fp = fopen(f, "r");
    if (fp) { if (fgets(id, sizeof id, fp)) id[strcspn(id, "\r\n")] = 0; fclose(fp); }
    if (!strncmp(id, "R36MIDI", 7)) snprintf(out, n, "USB (computer)");
    else if (!strncmp(id, "VirMIDI", 7)) snprintf(out, n, "WiFi");
    else snprintf(out, n, "%s", id[0] ? id : path + 9);
}
static void rescan(void) {
    glob_t g;
    if (glob("/dev/snd/midiC*D*", 0, NULL, &g) != 0) return;
    for (size_t i = 0; i < g.gl_pathc && g_nfd < MAXDEV; i++) {
        int have = 0;
        for (int k = 0; k < g_nfd; k++) if (!strcmp(g_path[k], g.gl_pathv[i])) have = 1;
        if (have) continue;
        int fd = open(g.gl_pathv[i], O_RDWR | O_NONBLOCK);
        if (fd < 0) fd = open(g.gl_pathv[i], O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        char label[40];
        port_label(g.gl_pathv[i], label, sizeof label);
        SDL_AtomicLock(&g_dev_lock);
        snprintf(g_path[g_nfd], sizeof g_path[0], "%s", g.gl_pathv[i]);
        memcpy(g_label[g_nfd], label, sizeof label);
        g_st[g_nfd] = 0; g_dn[g_nfd] = 0;
        g_fd[g_nfd++] = fd;
        SDL_AtomicUnlock(&g_dev_lock);
        d4a_log("midi: %s (%s)", g.gl_pathv[i], label);
    }
    globfree(&g);
}
static void drop_dev(int k) {
    SDL_AtomicLock(&g_dev_lock);
    close(g_fd[k]);
    d4a_log("midi: %s gone", g_label[k]);
    g_fd[k] = g_fd[g_nfd - 1];
    memcpy(g_path[k], g_path[g_nfd - 1], sizeof g_path[0]);
    memcpy(g_label[k], g_label[g_nfd - 1], sizeof g_label[0]);
    g_st[k] = g_st[g_nfd - 1]; g_dn[k] = g_dn[g_nfd - 1];
    memcpy(g_d[k], g_d[g_nfd - 1], sizeof g_d[0]);
    g_nfd--;
    SDL_AtomicUnlock(&g_dev_lock);
}
#endif

#if D4A_RAW_MIDI
/* Dedicated writer: sends each queued message when its time comes (see out_push). */
static int midi_out_thread(void *ud) {
    (void)ud;
    while (atomic_load(&g_run)) {
        OutMsg *m;
        if (!out_peek(&m)) { SDL_Delay(1); continue; }
        double wait = m->due - now_seconds();
        if (wait > 0.0004) {                     /* not yet: sleep most of the way */
            if (wait > 0.05) wait = 0.05;
            struct timespec ts = { 0, (long)((wait - 0.0002) * 1e9) };
            nanosleep(&ts, NULL);
            continue;
        }
        uint8_t b[3] = { m->b[0], m->b[1], m->b[2] }; int n = m->n;
        out_pop();
        SDL_AtomicLock(&g_dev_lock);
        for (int k = 0; k < g_nfd; k++) if (write(g_fd[k], b, n) < 0) { /* a full or gone port: the reader drops it */ }
        SDL_AtomicUnlock(&g_dev_lock);
    }
    return 0;
}

/* Reader: blocks in poll() on every port, so a byte is read (and timestamped) the
 * moment it arrives. Clock bytes go straight to the clock follower (midiclock.c);
 * notes and CCs go to the main loop through g_inq. Ports come and go here too. */
static void parse(int k, const uint8_t *buf, int n, double t) {
    for (int i = 0; i < n; i++) {
        uint8_t b = buf[i];
        if (b >= 0xF8) { mclk_byte(b, t); continue; }   /* realtime: may sit between any two bytes */
        if (b & 0x80) { g_st[k] = b == 0xF2 || b < 0xF0 ? b : 0; g_dn[k] = 0; continue; }
        if (!g_st[k]) continue;
        g_d[k][g_dn[k]++] = b;
        int need = (g_st[k] & 0xF0) == 0xC0 || (g_st[k] & 0xF0) == 0xD0 ? 1 : 2;
        if (g_dn[k] == need) {
            if (g_st[k] == 0xF2) { mclk_spp(g_d[k][0] | g_d[k][1] << 7, t); g_st[k] = 0; }
            else in_push(g_st[k], g_d[k][0], need > 1 ? g_d[k][1] : 0, t);
            g_dn[k] = 0;
        }
    }
}
static int midi_in_thread(void *ud) {
    (void)ud;
    double last_scan = now_seconds();
    while (atomic_load(&g_run)) {
        double now = now_seconds();
        if (now - last_scan > 2.0) { last_scan = now; rescan(); }
        int n = g_nfd;
        if (!n) { SDL_Delay(200); continue; }
        struct pollfd pf[MAXDEV];
        for (int k = 0; k < n; k++) pf[k] = (struct pollfd){ g_fd[k], POLLIN, 0 };
        if (poll(pf, (nfds_t)n, 250) <= 0) continue;
        double t = now_seconds();
        for (int k = n - 1; k >= 0; k--) {
            if (!(pf[k].revents & (POLLIN | POLLERR | POLLHUP))) continue;
            uint8_t buf[256];
            ssize_t r = read(g_fd[k], buf, sizeof buf);
            if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) { drop_dev(k); continue; }
            while (r > 0) {
                parse(k, buf, (int)r, t);
                r = read(g_fd[k], buf, sizeof buf);
            }
        }
    }
    return 0;
}
#endif

void midi_init(void) {
    atomic_store(&g_oh, 0); atomic_store(&g_ot, 0);
    atomic_store(&g_ih, 0); atomic_store(&g_it, 0);
    atomic_store(&g_run, 1);
    mclk_reset();
#if D4A_RAW_MIDI
    rescan();
    SDL_Thread *th = SDL_CreateThread(midi_out_thread, "midi-out", NULL);
    if (th) SDL_DetachThread(th);
    th = SDL_CreateThread(midi_in_thread, "midi-in", NULL);
    if (th) SDL_DetachThread(th);
#endif
    d4a_log("midi: %d input/output port(s)", midi_count());
}

int midi_count(void) {
#if D4A_RAW_MIDI
    return g_nfd;
#else
    return 0;
#endif
}
const char *midi_status(void) {
#if D4A_RAW_MIDI
    static char b[200];
    if (!g_nfd) return "none - plug in USB MIDI or turn WiFi MIDI on";
    b[0] = 0;
    SDL_AtomicLock(&g_dev_lock);
    for (int k = 0; k < g_nfd; k++) {
        if (k) strncat(b, ", ", sizeof b - strlen(b) - 1);
        strncat(b, g_label[k], sizeof b - strlen(b) - 1);
    }
    SDL_AtomicUnlock(&g_dev_lock);
    return b;
#else
    return "not on this system";
#endif
}

/* ---- MIDI learn + live notes ---------------------------------------------------------- */
static void handle(int st, int d1, int d2) {
    int type = st & 0xF0;
    int is_note_on = type == 0x90 && d2 > 0, is_note_off = type == 0x80 || (type == 0x90 && d2 == 0), is_cc = type == 0xB0;
    if (g_midi_learn && (is_cc || is_note_on)) { midi_learn_feed(is_cc, d1, d2); return; }
    for (int i = 0; i < MIDI_MAPS; i++) {
        MidiMap *m = &g_midi_map[i];
        if (!m->used || m->num != d1 || m->is_cc != is_cc) continue;
        if (!is_cc && !is_note_on) continue;
        if (m->kind == 1) { if (!is_cc || d2 >= 64) do_action(m->id); }
        else if (is_cc) { song_lock(); g_song.tr[g_ui.track].p[m->id % NPARAMS] = (uint8_t)d2; song_unlock(); g_ui.dirty = 1; }
        return;                                          /* mapped: not also a note */
    }
    if (is_cc && d1 == 1) { atomic_store(&g_play.mod_wheel, d2); return; }
    if (is_note_on) note_live(1, d1, d2);
    else if (is_note_off) note_live(0, d1, 0);
}

void midi_learn_feed(int is_cc, int num, int val) {
    (void)val;
    if (g_midi_learn == 1 && !is_cc) return;             /* settings need a knob (CC) */
    int slot = -1;
    for (int i = 0; i < MIDI_MAPS; i++) if (g_midi_map[i].used && g_midi_map[i].is_cc == is_cc && g_midi_map[i].num == num) slot = i;
    for (int i = 0; i < MIDI_MAPS && slot < 0; i++) if (!g_midi_map[i].used) slot = i;
    if (slot < 0) { ui_toast("MIDI map full"); g_midi_learn = 0; return; }
    g_midi_map[slot] = (MidiMap){ 1, (uint8_t)is_cc, (uint8_t)num, (uint8_t)(g_midi_learn == 2), (uint8_t)g_midi_learn_id };
    ui_toast("%s %d -> %s", is_cc ? "CC" : "Note", num, g_midi_learn == 2 ? ACT_NAME[g_midi_learn_id % NACT] : track_param(g_ui.track, g_midi_learn_id % NPARAMS));
    g_midi_learn = 0;
    g_ui.dirty = 1;
}

/* main loop: notes and CCs the reader thread queued. A recorded note uses the time
 * its bytes arrived (g_event_wall), not the time the main loop got round to it. */
void midi_poll(void) {
    InMsg m;
    double keep = g_event_wall;
    while (in_recv(&m)) { g_event_wall = m.t; handle(m.st, m.d1, m.d2); }
    g_event_wall = keep;
}

/* ---- USB MIDI / WiFi MIDI switches (R36 r36midi scripts, AURKNIX) --------------------- */
static _Atomic int g_busy;
static char g_msg[256];
static _Atomic int g_msg_new;

#if D4A_RAW_MIDI
static const char *r36midi_dir(void) {
    const char *d = getenv("D4A_R36MIDI");
    return d && *d ? d : NULL;
}
#endif
int midi_switch_available(void) {
#if D4A_RAW_MIDI
    const char *d = r36midi_dir();
    if (!d) return 0;
    char p[512];
    snprintf(p, sizeof p, "%s/usbmidi.sh", d);
    return access(p, R_OK) == 0;
#else
    return 0;
#endif
}
int midi_usb_on(void) {
#if D4A_RAW_MIDI
    FILE *f = fopen("/sys/kernel/config/usb_gadget/r36midi/UDC", "r");
    if (!f) return 0;
    char b[64] = "";
    int on = fgets(b, sizeof b, f) && b[0] > ' ';
    fclose(f);
    return on;
#else
    return 0;
#endif
}
int midi_wifi_on(void) {
#if D4A_RAW_MIDI
    FILE *f = fopen("/var/run/rtpmidid/rtpmidid.pid", "r");
    if (!f) return 0;
    int pid = 0;
    int ok = fscanf(f, "%d", &pid) == 1 && pid > 0;
    fclose(f);
    if (!ok) return 0;
    char p[64];
    snprintf(p, sizeof p, "/proc/%d", pid);
    FILE *q = fopen(p, "r");
    if (q) fclose(q);
    return q != NULL;
#else
    return 0;
#endif
}
int midi_switch_busy(void) { return atomic_load(&g_busy) != 0; }

#if D4A_RAW_MIDI
typedef struct { char cmd[700]; } SwitchJob;
static int switch_thread(void *ud) {
    SwitchJob *j = (SwitchJob *)ud;
    char line[256] = "", last[256] = "";
    FILE *p = popen(j->cmd, "r");
    if (p) {
        while (fgets(line, sizeof line, p)) { line[strcspn(line, "\r\n")] = 0; if (line[0]) snprintf(last, sizeof last, "%s", line); }
        pclose(p);
    }
    const char *m = last;
    if (strlen(m) > 20 && m[4] == '-' && m[13] == ':') m += 20;
    snprintf(g_msg, sizeof g_msg, "%s", m);
    d4a_log("r36midi: %s", last);
    atomic_store(&g_msg_new, 1);
    atomic_store(&g_busy, 0);
    free(j);
    return 0;
}
#endif
void midi_switch(int which, int on) {
#if D4A_RAW_MIDI
    const char *d = r36midi_dir();
    if (!d || atomic_load(&g_busy)) return;
    atomic_store(&g_busy, which + 1);
    SwitchJob *j = malloc(sizeof *j);
    if (!j) { atomic_store(&g_busy, 0); return; }
    snprintf(j->cmd, sizeof j->cmd, "sh '%s/%s' %s 2>&1", d, which ? "wifimidi.sh" : "usbmidi.sh", on ? "on" : "off");
    SDL_Thread *th = SDL_CreateThread(switch_thread, "midi-switch", j);
    if (th) SDL_DetachThread(th);
    else { free(j); atomic_store(&g_busy, 0); }
#else
    (void)which; (void)on;
#endif
}
const char *midi_switch_message(void) {
    if (!atomic_exchange(&g_msg_new, 0)) return NULL;
    return g_msg;
}
const char *midi_net_name(void) {
    static char b[96];
    char host[64] = "?";
    const char *ip = "no network";
#if D4A_RAW_MIDI
    char ipt[32] = "";
    struct ifaddrs *ifs = NULL;
    if (getifaddrs(&ifs) == 0) {
        for (struct ifaddrs *i = ifs; i; i = i->ifa_next)
            if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && strcmp(i->ifa_name, "lo")) {
                inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, ipt, sizeof ipt);
                if (!strncmp(i->ifa_name, "wlan", 4)) break;
            }
        freeifaddrs(ifs);
    }
    if (ipt[0]) ip = ipt;
#endif
#if !defined(__SWITCH__) && !defined(_WIN32)
    gethostname(host, sizeof host);
#endif
    snprintf(b, sizeof b, "%s  %s", host, ip);
    return b;
}

/* ---- saved learn map ----------------------------------------------------------------- */
int midi_load(const char *dir) {
    char p[1100];
    snprintf(p, sizeof p, "%s/midi.conf", dir);
    FILE *f = fopen(p, "r");
    if (!f) return -1;
    char line[128];
    int n = 0;
    while (fgets(line, sizeof line, f) && n < MIDI_MAPS) {
        int cc, num, kind, id;
        if (sscanf(line, "%d %d %d %d", &cc, &num, &kind, &id) == 4)
            g_midi_map[n++] = (MidiMap){ 1, (uint8_t)cc, (uint8_t)num, (uint8_t)kind, (uint8_t)id };
    }
    fclose(f);
    return 0;
}
int midi_save(const char *dir) {
    char p[1100];
    snprintf(p, sizeof p, "%s/midi.conf", dir);
    FILE *f = fopen(p, "w");
    if (!f) return -1;
    fprintf(f, "# daw4all MIDI map: is_cc number kind(0 setting, 1 action) id\n");
    for (int i = 0; i < MIDI_MAPS; i++)
        if (g_midi_map[i].used) fprintf(f, "%d %d %d %d\n", g_midi_map[i].is_cc, g_midi_map[i].num, g_midi_map[i].kind, g_midi_map[i].id);
    return fclose(f);
}
