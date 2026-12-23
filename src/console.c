/* daw4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later
 * console.c -- Nintendo Switch homebrew: files, threads. Not part of the handheld or desktop
 * builds; `make console-sim` compiles it with a stand-in for the card (see console.h). */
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
#define BUNDLE "romfs:"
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
#else
#define BUNDLE "port/daw4all"
const char *console_home(void) { const char *h = getenv("D4A_SIM_HOME"); return h && *h ? h : "build/console-home"; }
static int move_file(const char *a, const char *b) {     /* as the Switch: never over an existing file */
    if (exists(b)) { errno = EEXIST; return -1; }
    return rename(a, b);
}
void console_audio_thread(void) {}
#endif

/* The Switch's rename() fails if the target exists. The old file steps aside first, so at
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
static void set_path(const char *key, const char *dir, const char *sub) {
    char p[1100];
    snprintf(p, sizeof p, "%s/%s", dir, sub);
    setenv(key, p, 1);
}

void console_init(void) {
    const char *home = console_home();
    char p[1100], from[1100];
#ifdef __SWITCH__
    Result rc = romfsInit();
    mkdir("sdmc:/switch", 0755);
#endif
    mkdir(home, 0755);
    snprintf(p, sizeof p, "%s/data", home); mkdir(p, 0755);
#ifdef __SWITCH__
    snprintf(p, sizeof p, "%s/log.txt", home);
    if (freopen(p, "w", stderr)) setvbuf(stderr, NULL, _IOLBF, 512);
    if (R_FAILED(rc)) d4a_log("console: no bundled files (0x%x)", rc);
#endif
    /* the bundled samples live on the card, where the browser and saved songs can find them */
    snprintf(p, sizeof p, "%s/samples", home); mkdir(p, 0755);
    DIR *d = opendir(BUNDLE "/samples");
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            snprintf(from, sizeof from, BUNDLE "/samples/%s", e->d_name);
            snprintf(p, sizeof p, "%s/samples/%s", home, e->d_name);
            copy_missing(from, p);
        }
        closedir(d);
    }
    /* the guide belongs to the version: always the bundled one */
    snprintf(p, sizeof p, "%s/CONTROLS.md", home);
    remove(p); copy_missing(BUNDLE "/CONTROLS.md", p);

    set_path("D4A_DATA", home, "data");
    set_path("D4A_SAMPLES", home, "samples");
    setenv("D4A_WAVE", BUNDLE "/wave", 1);
#ifdef __SWITCH__
    setenv("D4A_MUSIC", "sdmc:/music", 1);
#endif
    setenv("D4A_HANDHELD", "1", 1);
    setenv("D4A_BLOCK", "1024", 0);                      /* SETTINGS > SONG > AUDIO BUFFER overrides it */
}
void console_exit(void) {
#ifdef __SWITCH__
    romfsExit();
#endif
}
