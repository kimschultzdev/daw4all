/* daw4all -- GPL-3.0-or-later
 * Choppah SDK adapter. The pinned SDK remains MPL-2.0. */
#include "choppah_device.h"
#include <choppah/engine/brk_context.h>
#include <choppah/engine/brk.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

#define CHOPPAH_TRACKS 16
#define CHOPPAH_FRAMES 44100
static void *g_mem[CHOPPAH_TRACKS];
static brk_engine_context_t *g_ctx[CHOPPAH_TRACKS];
static int16_t g_pcm[CHOPPAH_FRAMES];
static brk_break_t g_break;
static int g_ready;

static void make_break(void) {
    memset(&g_break, 0, sizeof g_break);
    for (int i = 0; i < CHOPPAH_FRAMES; i++) {
        double t = (double)i / CHOPPAH_FRAMES;
        double env = 0.55 + 0.45 * sin(t * 2.0 * M_PI);
        g_pcm[i] = (int16_t)(sin(t * 2.0 * M_PI * 110.0) * env * 12000.0);
    }
    g_break.pcm = g_pcm; g_break.len = CHOPPAH_FRAMES; g_break.rate = 44100;
    g_break.bpm_x100 = 12000; g_break.bars = 1; g_break.nslices = 16;
    for (int i = 0; i <= 16; i++) g_break.slice[i] = (uint32_t)((uint64_t)CHOPPAH_FRAMES * i / 16);
    snprintf(g_break.name, sizeof g_break.name, "DAW4ALL DEMO");
}

int choppah_device_init(void) {
    if (g_ready) return 1;
    size_t bytes = brk_engine_context_size(), align = brk_engine_context_alignment();
    if (!bytes || !align) return 0;
    make_break();
    for (int t = 0; t < CHOPPAH_TRACKS; t++) {
        if (posix_memalign(&g_mem[t], align, bytes) != 0 || !g_mem[t]) { choppah_device_shutdown(); return 0; }
        memset(g_mem[t], 0, bytes);
        g_ctx[t] = brk_engine_context_init(g_mem[t], bytes);
        if (!g_ctx[t]) { choppah_device_shutdown(); return 0; }
        brk_set_break_ctx(g_ctx[t], &g_break);
    }
    g_ready = 1;
    return 1;
}
void choppah_device_shutdown(void) {
    for (int t = 0; t < CHOPPAH_TRACKS; t++) { free(g_mem[t]); g_mem[t] = NULL; g_ctx[t] = NULL; }
    g_ready = 0;
}
void choppah_device_note_on(int track, int note, int velocity) {
    (void)velocity;
    if (!g_ready || track < 0 || track >= CHOPPAH_TRACKS) return;
    brk_key_vel_ctx(g_ctx[track], note % 16, 1, velocity > 127 ? 127 : velocity);
}
void choppah_device_note_off(int track, int note) {
    if (!g_ready || track < 0 || track >= CHOPPAH_TRACKS) return;
    if (note < 0) { brk_ly_stop_ctx(g_ctx[track]); return; }
    brk_key_ctx(g_ctx[track], note % 16, 0);
}
void choppah_device_all_off(void) {
    if (!g_ready) return;
    for (int t = 0; t < CHOPPAH_TRACKS; t++) brk_ly_stop_ctx(g_ctx[t]);
}
int choppah_device_render(int track, float *left, float *right, int frames) {
    if (!g_ready || track < 0 || track >= CHOPPAH_TRACKS) return 0;
    brk_engine_context_render(g_ctx[track], left, (uint32_t)frames);
    if (right) memcpy(right, left, (size_t)frames * sizeof *right);
    return 1;
}
int choppah_device_selftest(void) {
    if (!choppah_device_init()) return 0;
    float out[4096], right[4096]; memset(out, 0, sizeof out); memset(right, 0, sizeof right);
    choppah_device_note_on(0, 0, 100);
    int ok = choppah_device_render(0, out, right, 4096);
    float peak = 0;
    for (int i = 0; i < 4096; i++) if (fabsf(out[i]) > peak) peak = fabsf(out[i]);
    choppah_device_note_off(0, 0);
    choppah_device_shutdown();
    return ok && peak > 1e-5f;
}
