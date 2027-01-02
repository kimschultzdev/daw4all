/* daw4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later
 * console.c -- apps without a launcher script: Nintendo Switch, Android and the desktop
 * downloads. Files and threads. Not part of the handheld build or `make host`;
 * `make console-sim` compiles it with a stand-in for the Switch's card (see console.h). */
#include "console.h"                      /* not daw.h: libnx has a PadState of its own */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

void d4a_log(const char *fmt, ...);

static int exists(const char *p) { struct stat st; return stat(p, &st) == 0; }

#ifdef __SWITCH__
#include <pthread.h>
#include <switch.h>
static const char *bundle(void) { return "romfs:"; }
const char *console_home(void) { return "sdmc:/switch/daw4all"; }
static int move_file(const char *a, const char *b) { return rename(a, b); }

/* newlib gives a thread 128 KB of stack; the synth and the clip tools want more */
int __real_pthread_create(pthread_t *th, const pthread_attr_t *attr, void *(*fn)(void *), void *arg);
int __wrap_pthread_create(pthread_t *th, const pthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    pthread_attr_t a;
    size_t size = 0;
    if (attr) a = *attr;
    else pthread_attr_init(&a);
    if (pthread_attr_getstacksize(&a, &size) != 0 || size < 0x100000) pthread_attr_setstacksize(&a, 0x100000);
    return __real_pthread_create(th, &a, fn, arg);
}
/* SDL leaves its audio thread at the lowest priority (0x3B), where drawing can starve it */
void console_audio_thread(void) {
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x2B);
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, 1, 1u << 1);
}
#elif defined(__ANDROID__)
/* Daw4all.java unpacks the app's files and sets both before main() */
static const char *bundle(void) { const char *b = getenv("D4A_BUNDLE"); return b && *b ? b : "."; }
const char *console_home(void) { const char *h = getenv("D4A_HOME"); return h && *h ? h : "."; }
static int move_file(const char *a, const char *b) { return rename(a, b); }
void console_audio_thread(void) {}
#elif defined(D4A_DESKTOP)
#include <SDL2/SDL.h>
static void slashes(char *p) {                         /* the app joins and splits paths with '/' */
#ifdef _WIN32
    for (; *p; p++) if (*p == '\\') *p = '/';
#else
    (void)p;
#endif
}
/* next to the program; in a Mac app, its Resources folder */
static const char *bundle(void) {
    static char b[1024];
    if (!b[0]) {
        char *p = SDL_GetBasePath();
        snprintf(b, sizeof b, "%s", p ? p : "./");
        SDL_free(p);
        slashes(b);
        size_t n = strlen(b);
        if (n > 1 && b[n - 1] == '/') b[n - 1] = 0;
    }
    return b;
}
/* songs and settings stay in the per-user data folder; what people look for goes in Music */
const char *console_home(void) {
    static char h[1024];
    if (!h[0]) {
        const char *set = getenv("D4A_HOME");
#ifdef _WIN32
        const char *user = getenv("USERPROFILE");
#else
        const char *user = getenv("HOME");
#endif
        if (set && *set) snprintf(h, sizeof h, "%s", set);
        else snprintf(h, sizeof h, "%s/Music/daw4all", user && *user ? user : ".");
        slashes(h);
    }
    return h;
}
static int move_file(const char *a, const char *b) { return rename(a, b); }
void console_audio_thread(void) {}
#ifdef _WIN32
static int setenv(const char *k, const char *v, int over) {
    const char *old = getenv(k);
    return !over && old && *old ? 0 : _putenv_s(k, v);
}
#endif
#else
static const char *bundle(void) { return "port/daw4all"; }
const char *console_home(void) { const char *h = getenv("D4A_SIM_HOME"); return h && *h ? h : "build/console-home"; }
static int move_file(const char *a, const char *b) {     /* as the Switch: never over an existing file */
    if (exists(b)) { errno = EEXIST; return -1; }
    return rename(a, b);
}
void console_audio_thread(void) {}
#endif

/* rename() on the Switch and Windows fails if the target exists. The old file steps aside first, so at
 * any moment either the old or the new one is complete on the card. */
int console_replace(const char *tmp, const char *dst) {
    char old[1200];
    if (snprintf(old, sizeof old, "%s.old", dst) >= (int)sizeof old) return -1;
    if (exists(dst)) {
        if (exists(old) && remove(old) != 0) return -1;
        if (move_file(dst, old) != 0) return -1;
    }
    if (move_file(tmp, dst) != 0) {
        if (exists(old)) move_file(old, dst);
        return -1;
    }
    if (exists(old)) remove(old);
    return 0;
}
void console_recover(const char *dst) {
    char old[1200];
    if (snprintf(old, sizeof old, "%s.old", dst) >= (int)sizeof old) return;
    if (!exists(dst) && exists(old)) move_file(old, dst);
}

static void copy_missing(const char *from, const char *to) {
    if (exists(to)) return;                              /* the user's own version stays */
    FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
    int ok = out != NULL;
    char buf[8192];
    size_t n;
    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0) ok = fwrite(buf, 1, n, out) == n;
    if (in) fclose(in);
    if (out && fclose(out) != 0) ok = 0;
    if (out && !ok) remove(to);
    if (!ok) d4a_log("console: cannot copy %s", from);
}
/* a desktop user or a test may have set it; a console has nobody to do that */
static void set_path(const char *key, const char *dir, const char *sub) {
    char p[1100];
    snprintf(p, sizeof p, "%s%s%s", dir, *sub ? "/" : "", sub);
    setenv(key, p, D4A_CONSOLE);
}
static void make_dirs(const char *path) {
    char p[1100];
    snprintf(p, sizeof p, "%s", path);
    for (char *c = p + 1; *c; c++)
        if (*c == '/') { *c = 0; mkdir(p, 0755); *c = '/'; }
    mkdir(p, 0755);
}

void console_init(void) {
    const char *home = console_home();
    char p[1100], from[1100];
#ifdef __SWITCH__
    Result rc = romfsInit();
#endif
    make_dirs(home);
    if (D4A_CONSOLE) { snprintf(p, sizeof p, "%s/data", home); mkdir(p, 0755); }
#ifndef D4A_CONSOLE_SIM
    if (!getenv("D4A_TEST")) {                           /* started from an icon, stderr goes nowhere */
        snprintf(p, sizeof p, "%s/log.txt", home);
        if (freopen(p, "w", stderr)) setvbuf(stderr, NULL, _IOLBF, 512);
    }
#endif
#ifdef __SWITCH__
    if (R_FAILED(rc)) d4a_log("console: no bundled files (0x%x)", rc);
#endif
    /* the bundled samples go where the browser and saved songs can find them */
    snprintf(p, sizeof p, "%s/samples", home); mkdir(p, 0755);
    snprintf(from, sizeof from, "%s/samples", bundle());
    DIR *d = opendir(from);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            snprintf(from, sizeof from, "%s/samples/%s", bundle(), e->d_name);
            snprintf(p, sizeof p, "%s/samples/%s", home, e->d_name);
            copy_missing(from, p);
        }
        closedir(d);
    } else d4a_log("console: no bundled samples in %s", from);
    /* the guide belongs to the version: always the bundled one */
    snprintf(p, sizeof p, "%s/CONTROLS.md", home);
    snprintf(from, sizeof from, "%s/CONTROLS.md", bundle());
    remove(p); copy_missing(from, p);

    set_path("D4A_SAMPLES", home, "samples");
    set_path("D4A_WAVE", bundle(), "wave");
    set_path("D4A_KITS", bundle(), "kits");
    set_path("D4A_SOUNDS", bundle(), "sounds");
#if defined(__SWITCH__)
    setenv("D4A_MUSIC", "sdmc:/music", 1);
#elif defined(D4A_DESKTOP)
    snprintf(p, sizeof p, "%s", home);                   /* the Music folder itself */
    char *up = strrchr(p, '/');
    if (up && up != p) { *up = 0; set_path("D4A_MUSIC", p, ""); }
#endif
    if (D4A_CONSOLE) {
        set_path("D4A_DATA", home, "data");
        setenv("D4A_HANDHELD", "1", 1);
        setenv("D4A_BLOCK", "1024", 0);                  /* SETTINGS > SONG > AUDIO BUFFER overrides it */
    }
}
void console_exit(void) {
#ifdef __SWITCH__
    romfsExit();
#endif
}
