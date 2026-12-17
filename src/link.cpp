/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE
 * link.cpp -- Ableton Link (shared tempo and beat with Link apps on the same network).
 *
 * Ableton Link: github.com/Ableton/link, GPL-2.0-or-later (third_party/link);
 * asio: Boost licence (third_party/asio). Link is off until switched on in
 * Settings > MIDI. The object (and its network threads) is made the first time
 * it is switched on. The audio thread reads the session with
 * captureAudioSessionState() -- no locks, no allocation -- as Link requires.
 */
#include "link.h"
#include <atomic>
#include <chrono>

#if defined(D4A_LINK)
#include <ableton/Link.hpp>

static ableton::Link *g_link;
static std::atomic<ableton::Link *> g_link_audio(nullptr);
static std::atomic<bool> g_link_on(false);

void link_enable(int on) {
    if (on && !g_link) {
        try {
            g_link = new ableton::Link(120.0);
            g_link_audio.store(g_link, std::memory_order_release);
        } catch (...) {
            g_link = nullptr;                    /* no network / no resources: Link stays off */
        }
    }
    if (g_link) {
        g_link->enable(on != 0);
        g_link_on.store(on != 0);
    }
}
int link_enabled(void) { return g_link && g_link_on.load() && g_link->isEnabled(); }
int link_peers(void) { return link_enabled() ? (int)g_link->numPeers() : 0; }
double link_tempo(void) {
    if (!link_enabled()) return 120;
    return g_link->captureAppSessionState().tempo();
}
void link_set_tempo(double bpm) {
    if (!link_enabled() || bpm < 20 || bpm > 300) return;
    auto s = g_link->captureAppSessionState();
    s.setTempo(bpm, g_link->clock().micros());
    g_link->commitAppSessionState(s);
}
int link_audio_beat(double latency_s, double *beat, double *bpm) {
    ableton::Link *l = g_link_audio.load(std::memory_order_acquire);
    if (!l || !g_link_on.load(std::memory_order_relaxed) || !l->isEnabled()) return 0;
    auto s = l->captureAudioSessionState();
    auto t = l->clock().micros() + std::chrono::microseconds((long long)(latency_s * 1e6));
    *bpm = s.tempo();
    *beat = s.beatAtTime(t, 4.0);
    return 1;
}
#else
void link_enable(int) {}
int link_enabled(void) { return 0; }
int link_peers(void) { return 0; }
double link_tempo(void) { return 120; }
void link_set_tempo(double) {}
int link_audio_beat(double, double *, double *) { return 0; }
#endif
