/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* wave.cpp -- the WAVE engine: wave4all's sound engine (Vital's synthesis, third_party/wave4all)
 * as a channel instrument.
 *
 * LITE (synth.c) stays the default: it is light enough for 16 channels on the R36. WAVE is the
 * full wave4all sound and costs a lot more (about 40 % of one A35 core for 5 notes), so it is
 * chosen per channel and only a few channels get an instance (WAVE4ALL CHANNELS, default 3).
 * Channels past that keep playing LITE.
 *
 * Threads: instances are made and presets loaded on the UI thread with the audio callback
 * locked (audio_lock), the same pause wave4all takes. Notes and knob values come in on the
 * audio thread only (from synth.c), so no queue is needed: the audio thread owns the engine. */
#include "wave.h"
#include <cstdint>
#include "wave_bank.h"

#include "sound_engine.h"
#include "synth_constants.h"
#include "synth_parameters.h"
#include "synth_types.h"
#include "modulation_connection_processor.h"
#include "line_generator.h"
#include "wavetable.h"
#include "wave_frame.h"
#include "wavetables.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

extern "C" {
void d4a_log(const char *fmt, ...);
void audio_lock(void);
void audio_unlock(void);
void wave_spare_wait(void);
}

/* ---- the preset list: every .w4p in the folder, by name ------------------------------------
 * A sound is its NAME. Indexes are only valid while the app runs: they move when a file is
 * added to the folder, so songs never store them (song.c writes the name). */
struct WPreset { std::string path, name, style; int cat; };
static std::vector<WPreset> g_pre;
static int g_rate = 44100;
static int g_max = 3;

static int cat_of_style(const std::string &s) {   /* Vital's preset_style -> SYNTH BASS KEYS PAD LEAD PLUCK */
    if (s == "Bass") return 1;
    if (s == "Keys") return 2;
    if (s == "Pad") return 3;
    if (s == "Lead") return 4;
    if (s == "Pluck") return 5;
    return 0;
}

/* Songs saved before 1.3 stored a position in a category of the 51 bundled sounds (SYNTH listed
 * all of them). The list was the same from 1.0 to 1.2.1. FROZEN: never edit, sort or extend. */
static const struct { const char *name; int cat; } FACTORY[] = {
    {"808 BOOM",1}, {"ACID LINE",1}, {"ACID PLUCK",5}, {"ARP SPARKLE",0}, {"BERLIN SEQ",0}, {"CHIP LEAD",4},
    {"CHORUS PWM PAD",3}, {"DARK DRONE",3}, {"DEEP HOUSE PLUCK",5}, {"DONK",1}, {"DOWNLIFTER",0},
    {"DUB SIREN",0}, {"FAT MONO LEAD",4}, {"FM GROWL",1}, {"FM KEYS",2}, {"FOLD BEAST",0}, {"FUNK CLAV",2},
    {"FUTURE PLUCK",5}, {"GLASS BELL",2}, {"GLASS PAD",3}, {"GLIDE LEAD",4}, {"HOOVER",4},
    {"HOUSE ORGAN",2}, {"HOUSE ORGAN BASS",1}, {"INIT",0}, {"KALIMBA",5}, {"LADDER BASS",1},
    {"LASER ZAP",0}, {"MARIMBA",5}, {"METAL COMB",0}, {"NOISE HAT",0}, {"NOISE RISER",0}, {"NOISE SNARE",0},
    {"NYLON PLUCK",5}, {"POLY BRASS",2}, {"RAVE STAB",2}, {"REESE BASS",1}, {"SCREAMER",4}, {"SINE KICK",0},
    {"SPECTRAL DRIFT",0}, {"STRING MACHINE",3}, {"SUB BASS",1}, {"SUPERSAW",4}, {"SYNC LEAD",4},
    {"TECHNO STAB",0}, {"TINE E-PIANO",2}, {"TRANCE PAD",3}, {"WARM PAD",3}, {"WHISTLE",4}, {"WOBBLE",1},
    {"ZAP TOM",0},
};
static const int NFACTORY = (int)(sizeof FACTORY / sizeof *FACTORY);

/* ---- one instance ------------------------------------------------------------------------ */
struct Pend { int delay, note, vel, on; };
struct Binding {
    vital::Value *control = nullptr;
    float initial = 0, lo = 0, hi = 1;
    int alias = -1, steps = 0;
    const char *name = nullptr, *label = nullptr;
    float raw(int v) const {
        float x = lo + (hi - lo) * v / 127.f;
        return steps ? roundf(x) : x;
    }
    int dial(float v) const { return std::clamp((int)lroundf(127 * (v - lo) / (hi - lo)), 0, 127); }
};
struct Inst {
    Binding edit[WAVE_SLOTS];
    WaveEdits pending{}, applied{};
    float power[2][3] = {};
    vital::SoundEngine *e = nullptr;
    vital::control_map C;
    std::string mod_src[vital::kMaxModulationConnections], mod_dst[vital::kMaxModulationConnections];
    std::string knob[WAVE_KNOBS];
    vital::Value *kv[WAVE_KNOBS] = {};
    float klo[WAVE_KNOBS] = {}, khi[WAVE_KNOBS] = {};
    bool kidx[WAVE_KNOBS] = {};
    float klast[WAVE_KNOBS];
    unsigned char kdef[WAVE_KNOBS] = {};     /* where the sound has them */
    /* Some sounds put a control on the page whose module they leave switched off (DIST DRIVE without
     * distortion). Turning it away from the sound's own value switches the module on, back there off. */
    vital::Value *wake[WAVE_KNOBS] = {};     /* the switch, or null = the control works as it is */
    float asleep[WAVE_KNOBS] = {}, awake[WAVE_KNOBS] = {};
    std::atomic<int> wakes{0};               /* 0 on channels from before 1.3.4: they sound as they were saved */
    int wakes_now = -1;
    bool sync[WAVE_KNOBS] = {};              /* POSITION of a table with one frame: hard sync instead, from none upwards */
    Pend pend[64];
    int npend = 0;
    long silent = 0;
    int voices = 0;
    float bpm = 120;
    int preset = -1, bank = 0;
};
static Inst *g_inst[WAVE_MAX_TRACKS];               /* owned by the UI thread */
static std::atomic<Inst *> g_live[WAVE_MAX_TRACKS];  /* what the audio thread plays */

static const char *DEFAULT_KNOBS[WAVE_KNOBS] = { "filter_1_cutoff", "filter_1_resonance", "osc_1_wave_frame",
    "osc_1_unison_detune", "env_1_attack", "env_1_release", "distortion_drive", "reverb_dry_wet" };

static vital::modulation_change make_change(Inst *I, vital::ModulationConnection *c) {
    vital::SoundEngine *E = I->e;
    vital::modulation_change ch;
    ch.source = E->getModulationSource(c->source_name);
    ch.mono_destination = E->getMonoModulationDestination(c->destination_name);
    ch.mono_modulation_switch = E->getMonoModulationSwitch(c->destination_name);
    ch.destination_scale = vital::Parameters::getParameterRange(c->destination_name);
    ch.poly_modulation_switch = E->getPolyModulationSwitch(c->destination_name);
    ch.poly_destination = E->getPolyModulationDestination(c->destination_name);
    ch.modulation_processor = c->modulation_processor.get();
    int audio_rate = 0;
    vital::ModulationConnectionBank &bank = E->getModulationBank();
    for (int i = 0; i < vital::kMaxModulationConnections; ++i)
        if (bank.atIndex(i)->source_name == c->source_name && bank.atIndex(i)->destination_name != c->destination_name &&
            !bank.atIndex(i)->modulation_processor->isControlRate())
            audio_rate++;
    ch.num_audio_rate = audio_rate;
    ch.disconnecting = false;
    return ch;
}

/* Bind once, after factory voicing and play-knob substitutions. Never look up a
 * name or read a mutable DSP control from the UI while the engine is playing. */
static void bind_editor(Inst *I) {
    static const struct { const char *name, *label; } slots[] = {
#define OSC(p) {p "on", "POWER"}, {p "level", "LEVEL"}, {p "transpose", "SEMI"}, {p "wave_frame", "FRAME"}, {p "unison_voices", "VOICES"}, {p "destination", "TO"}
#define FILTER(p) {p "on", "POWER"}, {p "cutoff", "CUTOFF"}, {p "resonance", "RES"}, {p "blend", "BLEND"}, {p "drive", "DRIVE"}, {p "mix", "MIX"}
#define ENV(p) {p "delay", "DELAY"}, {p "attack", "ATK"}, {p "hold", "HOLD"}, {p "decay", "DEC"}, {p "sustain", "SUS"}, {p "release", "REL"}
#define LFO(p) {p "sync", "SYNC"}, {p "tempo", "DIV"}, {p "frequency", "HZ"}, {p "phase", "PHASE"}, {p "fade_time", "FADE"}, {p "delay_time", "DELAY"}
        OSC("osc_1_"), OSC("osc_2_"), FILTER("filter_1_"), FILTER("filter_2_"),
        ENV("env_1_"), ENV("env_2_"), LFO("lfo_1_"), LFO("lfo_2_"),
#undef OSC
#undef FILTER
#undef ENV
#undef LFO
        {"distortion_on", "POWER"}, {"distortion_drive", "DRIVE"}, {"distortion_mix", "MIX"}, {"distortion_type", "TYPE"}, {"distortion_filter_order", "FILTER"}, {"distortion_filter_cutoff", "CUTOFF"},
        {"chorus_on", "POWER"}, {"chorus_dry_wet", "MIX"}, {"chorus_mod_depth", "DEPTH"}, {"chorus_feedback", "FDBK"}, {"chorus_spread", "WIDTH"}, {"chorus_voices", "VOICES"},
        {"delay_on", "POWER"}, {"delay_dry_wet", "MIX"}, {"delay_feedback", "FDBK"}, {"delay_sync", "SYNC"}, {"delay_tempo", "DIV"}, {"delay_frequency", "HZ"},
        {"reverb_on", "POWER"}, {"reverb_dry_wet", "MIX"}, {"reverb_size", "SIZE"}, {"reverb_decay_time", "DECAY"}, {"reverb_delay", "PRE"}, {"reverb_pre_high_cutoff", "HI CUT"}
    };
    static_assert(sizeof slots / sizeof *slots == WAVE_SLOTS, "editor layout");
    for (int i = 0; i < WAVE_SLOTS; ++i) {
        auto &b = I->edit[i]; b = {};
        b.name = slots[i].name; b.label = slots[i].label;
        if ((i == 3 || i == 9) && I->e->getWavetable(i / 6)->numFrames() < 2) {
            b.name = i == 3 ? "osc_1_tune" : "osc_2_tune"; b.label = "FINE";
        }
        const auto it = I->C.find(b.name);
        if (it == I->C.end()) continue;
        b.control = it->second; b.initial = b.control->value();
        const auto &d = vital::Parameters::getDetails(b.name);
        b.lo = d.min; b.hi = d.max;
        if (i == 5 || i == 11) b.hi -= 1; // Vital's destination max is one past the list
        if (d.value_scale == vital::ValueDetails::kIndexed) b.steps = (int)(b.hi - b.lo) + 1;
        for (int k = 0; k < WAVE_KNOBS; k++) if (I->kv[k] == b.control) b.alias = k;
    }
    for (int j = 0; j < 2; ++j) {
        int k = 0;
        for (const char *stage : {"attack", "decay", "release"})
            I->power[j][k++] = I->C.at("env_" + std::to_string(j+1) + "_" + stage + "_power")->value();
    }
    I->pending = {}; I->applied = {};
}

static void bind_knobs(Inst *I) {
    for (int k = 0; k < WAVE_KNOBS; ++k) {
        auto it = I->C.find(I->knob[k]);
        if (it == I->C.end()) { I->knob[k] = DEFAULT_KNOBS[k]; it = I->C.find(I->knob[k]); }
        I->kv[k] = it == I->C.end() ? nullptr : it->second;
        const vital::ValueDetails &d = vital::Parameters::getDetails(I->knob[k]);
        I->klo[k] = d.min; I->khi[k] = d.max;
        I->kidx[k] = d.value_scale == vital::ValueDetails::kIndexed;
        I->klast[k] = -1;
        I->wake[k] = nullptr;
        const std::string &n = I->knob[k];
        static const char *const MODULE[] = { "filter_1_", "filter_2_", "osc_1_", "osc_2_", "osc_3_", "sample_", "distortion_", "reverb_", "delay_", "chorus_", "phaser_", "flanger_", "compressor_" };
        auto sleeper = [&](const std::string &sw, float need, float to) {
            auto c = I->C.find(sw);
            if (c == I->C.end() || c->second->value() >= need) return false;
            I->wake[k] = c->second; I->asleep[k] = c->second->value(); I->awake[k] = to; return true;
        };
        for (const char *m : MODULE) if (!n.compare(0, strlen(m), m)) {
            const std::string pre(m);
            if (!sleeper(pre + "on", .5f, 1) && n == pre + "unison_detune") sleeper(pre + "unison_voices", 1.5f, 2);
            break;
        }
        const bool pos1 = n == "osc_1_wave_frame", pos2 = n == "osc_2_wave_frame";
        I->sync[k] = false;
        if ((pos1 || pos2) && I->e->getWavetable(pos2)->numFrames() < 2) {
            const std::string pre = pos1 ? "osc_1_" : "osc_2_";
            vital::Value *type = I->C[pre + "distortion_type"], *amt = I->C[pre + "distortion_amount"];
            if (type->value() < 1.5f && !I->wake[k]) {                                    /* no other warp in the way */
                if (type->value() < .5f) { I->wake[k] = type; I->asleep[k] = 0; I->awake[k] = 1; }
                I->sync[k] = true; I->kv[k] = amt; I->klo[k] = amt->value(); I->khi[k] = 1; I->kidx[k] = false;
            }
        }
        if (!n.compare(0, 9, "filter_1_") && !I->wake[k]) {                                /* a filter nothing goes through */
            vital::Value *past = nullptr; bool fed = false;
            for (const char *src : { "osc_1_", "osc_2_", "osc_3_", "sample_" }) {
                if (I->C[std::string(src) + "on"]->value() < .5f) continue;
                vital::Value *to = I->C[std::string(src) + "destination"]; const int d = (int)to->value();
                if (d == 0 || d == 2) fed = true; else if (d == 3 && !past) past = to;
            }
            if (!fed && past) { I->wake[k] = past; I->asleep[k] = past->value(); I->awake[k] = 0; }
        }
    }
    I->wakes_now = -1;
    bind_editor(I);
}
/* audio thread, when a control moved: switch what now has to be on or off */
static void wake_modules(Inst *I, const float *p) {
    I->wakes_now = I->wakes.load(std::memory_order_relaxed);
    for (int k = 0; k < WAVE_KNOBS; ++k) {
        if (!I->wake[k]) continue;
        bool on = false;                                      /* one switch can belong to several controls */
        for (int j = 0; j < WAVE_KNOBS; ++j) if (I->wake[j] == I->wake[k] && fabsf(p[j] - I->kdef[j] / 127.f) > .5f / 127) on = true;
        const float to = on && I->wakes_now ? I->awake[k] : I->asleep[k];
        if (I->wake[k]->value() != to) I->wake[k]->set(to);
    }
}

static Inst *inst_new(void) {
    Inst *I = new Inst();
    I->e = new vital::SoundEngine();
    I->C = I->e->getControls();
    for (int o = 0; o < vital::kNumOscillators; ++o) w4_load_table(I->e->getWavetable(o), o == 0 ? W4_INIT_SAW : W4_BASIC_SHAPES);
    for (int l = 0; l < vital::kNumLfos; ++l) I->e->getLfoSource(l)->initTriangle();
    I->C["osc_1_on"]->set(1.0f);
    I->C["oversampling"]->set(0.0f);   /* 1x: the R36 can't afford more */
    for (int s = 0; s < 4; ++s) I->C["macro_control_" + std::to_string(s + 1)]->set(0.5f);
    I->e->setSampleRate(g_rate);
    I->e->setBpm(120.0f);
    I->e->updateAllModulationSwitches();
    I->e->checkOversampling();
    for (int k = 0; k < WAVE_KNOBS; ++k) I->knob[k] = DEFAULT_KNOBS[k];
    bind_knobs(I);
    return I;
}

/* load a preset (the wave4all/Vital JSON); audio is locked by the caller */
/* Match both name and exact contents; a user's file with a factory name is not a factory patch.
 * FNV-1a here is just an identity check. No new DSP, threads or per-block work. */
static void voice_factory(json &settings, const std::string &name, const std::string &raw) {
    for (const auto &v : VOICING) if (name == v.name) {
        uint64_t id = 14695981039346656037ULL;
        for (unsigned char c : raw) id = (id ^ c) * 1099511628211ULL;
        if (id == v.id) settings.update(json::parse(v.values));
        return;
    }
}
static bool inst_load(Inst *I, const WPreset &pre, std::string *note) {
    const std::string &path = pre.path;
    std::ifstream in(path, std::ios::binary);
    if (!in) { *note = "can't open the preset"; return false; }
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string raw = ss.str();
    json d = json::parse(raw, nullptr, false);
    if (d.is_discarded() || !d.is_object() || !d.count("settings") || !d["settings"].is_object()) { *note = "not a preset"; return false; }
    vital::SoundEngine *E = I->e;
    try {
        if (I->bank) voice_factory(d["settings"], pre.name, raw);
        const json &s = d["settings"];
        const json *w = d.count("wave4all") && d["wave4all"].is_object() ? &d["wave4all"] : nullptr;
        E->allSoundsOff();
        vital::ModulationConnectionBank &bank = E->getModulationBank();
        for (int i = 0; i < vital::kMaxModulationConnections; ++i) {
            if (!I->mod_src[i].empty()) {
                vital::ModulationConnection *c = bank.atIndex(i);
                vital::modulation_change ch = make_change(I, c);
                ch.disconnecting = true;
                E->disconnectModulation(ch);
                c->source_name = ""; c->destination_name = "";
                I->mod_src[i].clear(); I->mod_dst[i].clear();
            }
            bank.atIndex(i)->modulation_processor->lineMapGenerator()->initLinear();
        }
        for (auto &c : I->C) {
            if (c.first == "oversampling") continue;
            float v = vital::Parameters::getDetails(c.first).default_value;
            auto it = s.find(c.first);
            if (it != s.end() && it->is_number()) v = it->get<float>();
            c.second->set(v);
        }
        if (s.count("modulations") && s["modulations"].is_array()) {
            int i = 0;
            for (const json &m : s["modulations"]) {
                if (i >= vital::kMaxModulationConnections) break;
                int slot = i++;
                if (!m.is_object() || !m.count("source") || !m["source"].is_string() || !m["destination"].is_string()) continue;
                std::string src = m["source"], dst = m["destination"];
                if (src.empty() || dst.empty() || !E->getModulationSource(src) || !E->getMonoModulationDestination(dst)) continue;
                vital::ModulationConnection *c = bank.atIndex(slot);
                c->source_name = src; c->destination_name = dst;
                vital::modulation_change ch = make_change(I, c);
                if (ch.poly_destination && ch.poly_destination->router() == ch.modulation_processor) {
                    c->source_name = ""; c->destination_name = "";
                    continue;
                }
                E->connectModulation(ch);
                I->mod_src[slot] = src; I->mod_dst[slot] = dst;
                if (m.count("line_mapping") && LineGenerator::isValidJson(m["line_mapping"]))
                    c->modulation_processor->lineMapGenerator()->jsonToState(m["line_mapping"]);
            }
        }
        const json *lfos = s.count("lfos") && s["lfos"].is_array() ? &s["lfos"] : nullptr;
        for (int i = 0; i < vital::kNumLfos; ++i) {
            LineGenerator *g = E->getLfoSource(i);
            if (lfos && i < (int)lfos->size() && LineGenerator::isValidJson((*lfos)[i])) g->jsonToState((*lfos)[i]);
            else g->initTriangle();
        }
        for (int o = 0; o < vital::kNumOscillators; ++o) {
            int t = o == 0 ? W4_INIT_SAW : W4_BASIC_SHAPES;
            if (w && w->count("tables") && (*w)["tables"].is_array() && o < (int)(*w)["tables"].size() && (*w)["tables"][o].is_number_integer())
                t = (*w)["tables"][o].get<int>();
            if (t < 0 || t >= W4_NUM_TABLES) t = W4_INIT_SAW;
            w4_load_table(E->getWavetable(o), t);
        }
        for (int k = 0; k < WAVE_KNOBS; ++k) I->knob[k] = DEFAULT_KNOBS[k];
        if (w && w->count("play_knobs") && (*w)["play_knobs"].is_array())
            for (int k = 0; k < WAVE_KNOBS && k < (int)(*w)["play_knobs"].size(); ++k)
                if ((*w)["play_knobs"][k].is_string()) {
                    std::string n = (*w)["play_knobs"][k];
                    if (vital::Parameters::isParameter(n)) I->knob[k] = n;
                }
        E->updateAllModulationSwitches();
        E->checkOversampling();
    } catch (const std::exception &) {
        *note = "damaged preset, partly loaded";
    }
    bind_knobs(I);
    I->npend = 0;
    I->silent = 0;
    return true;
}

/* ---- C API: UI thread -------------------------------------------------------------------- */
extern "C" int wave_init(int rate, int max_tracks, const char *preset_dir) {
    g_rate = rate;
    g_max = std::max(1, std::min(WAVE_MAX_TRACKS, max_tracks));
    g_pre.clear();
    DIR *dir = opendir(preset_dir);
    if (dir) {
        struct dirent *de;
        while ((de = readdir(dir))) {
            std::string n = de->d_name;
            if (n.size() < 5 || n[0] == '.' || n.substr(n.size() - 4) != ".w4p" ||
                n.find_first_of("\r\n") != std::string::npos) continue;
            WPreset p;
            p.path = std::string(preset_dir) + "/" + n;
            p.name = n.substr(0, n.size() - 4);
            p.cat = 0;
            /* the category is "preset_style", near the top of the file */
            FILE *f = fopen(p.path.c_str(), "rb");
            if (f) {
                static char buf[16384];
                size_t len = fread(buf, 1, sizeof buf - 1, f);
                buf[len] = 0;
                fclose(f);
                const char *k = strstr(buf, "\"preset_style\"");
                if (k) {
                    const char *q = strchr(k + 14, '"');
                    if (q) { const char *e = strchr(q + 1, '"'); if (e) { p.style = std::string(q + 1, e); p.cat = cat_of_style(p.style); } }
                }
            }
            g_pre.push_back(p);
        }
        closedir(dir);
    }
    std::sort(g_pre.begin(), g_pre.end(), [](const WPreset &a, const WPreset &b) { return a.name < b.name; });
    d4a_log("wave: %d presets in %s, up to %d WAVE channels", (int)g_pre.size(), preset_dir, g_max);
    return (int)g_pre.size();
}

extern "C" void wave_set_max(int n) { g_max = std::max(1, std::min(WAVE_MAX_TRACKS, n)); }
extern "C" int wave_max(void) { return g_max; }
extern "C" int wave_preset_count(void) { return (int)g_pre.size(); }
static bool pre_ok(int i) { return i >= 0 && i < (int)g_pre.size(); }
extern "C" const char *wave_preset_name(int i) { return pre_ok(i) ? g_pre[i].name.c_str() : ""; }
extern "C" const char *wave_preset_style(int i) { return pre_ok(i) ? g_pre[i].style.c_str() : ""; }
extern "C" int wave_preset_cat(int i) { return pre_ok(i) ? g_pre[i].cat : 0; }
extern "C" int wave_preset_find(const char *name) {
    /* a saved name holds at most WAVE_NAME - 1 bytes */
    if (name && *name) for (int i = 0; i < (int)g_pre.size(); ++i)
        if (!g_pre[i].name.compare(0, WAVE_NAME - 1, name)) return i;
    return -1;
}
extern "C" int wave_preset_first(int cat) {
    for (int i = 0; i < (int)g_pre.size(); ++i) if (g_pre[i].cat == cat) return i;
    return 0;
}
extern "C" const char *wave_factory_name(int cat, int n) {
    for (int i = 0; i < NFACTORY; ++i) if ((!cat || FACTORY[i].cat == cat) && n-- == 0) return FACTORY[i].name;
    return "";
}
extern "C" int wave_factory_index(int cat, const char *name) {
    for (int i = 0, n = 0; i < NFACTORY; ++i) if (!cat || FACTORY[i].cat == cat) { if (!strcmp(FACTORY[i].name, name)) return n; n++; }
    return -1;
}
extern "C" int wave_count(void) {
    int n = 0;
    for (int t = 0; t < WAVE_MAX_TRACKS; ++t) n += g_inst[t] != nullptr;
    return n;
}
extern "C" int wave_has(int t) { return t >= 0 && t < WAVE_MAX_TRACKS && g_inst[t]; }

extern "C" int wave_loaded(int t) { return wave_has(t) ? g_inst[t]->preset : -1; }

/* Building an engine takes about a second on the R36. One is kept ready: built in the background, or left over from a channel
 * the preset menu took off WAVE4ALL. The UI thread waits for the builder before it loads anything (wave_spare_wait): the FFT is shared. */
static std::atomic<Inst *> g_spare{nullptr};
static bool g_spare_used = false;                     /* it has played: a freshly loaded song gets a new one */
extern "C" void wave_spare_build(void) { if (!g_spare.load()) { Inst *I = inst_new(); g_spare_used = false; g_spare.store(I); } }
extern "C" int wave_spare_ready(void) { return g_spare.load() != nullptr; }
static void inst_free(Inst *I) { if (I) { delete I->e; delete I; } }
extern "C" void wave_spare_drop(int used_only) { if (!used_only || g_spare_used) { inst_free(g_spare.exchange(nullptr)); g_spare_used = false; } }

/* make (or keep) track t's instance and load sound i; 0 = no instance free */
extern "C" int wave_bank(int t) { return wave_has(t) ? g_inst[t]->bank : 0; }
extern "C" int wave_attach(int t, int i, int bank, unsigned char knobs_out[WAVE_KNOBS]) {
    if (t < 0 || t >= WAVE_MAX_TRACKS) return 0;
    wave_spare_wait();
    Inst *I = g_inst[t];
    if (!I) {
        if (wave_count() >= g_max) return 0;
        I = g_spare.exchange(nullptr); g_spare_used = false;
        if (!I) I = inst_new();
        g_inst[t] = I;
    }
    std::string note;
    audio_lock();
    I->bank = bank;
    if (pre_ok(i)) { inst_load(I, g_pre[i], &note); I->preset = i; }
    unsigned char unasked[WAVE_KNOBS];
    if (!knobs_out) knobs_out = unasked;
    for (int k = 0; k < WAVE_KNOBS; ++k) {                /* before the audio thread puts the channel's values in */
        float v = I->kv[k] ? I->kv[k]->value() : 0;
        float u = I->khi[k] > I->klo[k] ? (v - I->klo[k]) / (I->khi[k] - I->klo[k]) : 0;
        I->kdef[k] = knobs_out[k] = (unsigned char)std::max(0, std::min(127, (int)lroundf(u * 127)));
    }
    g_live[t].store(I);
    audio_unlock();
    if (!note.empty()) d4a_log("wave: %s", note.c_str());
    return 1;
}
extern "C" int wave_knob_default(int t, int k) { return wave_has(t) && k >= 0 && k < WAVE_KNOBS && g_inst[t]->preset >= 0 ? g_inst[t]->kdef[k] : -1; }

extern "C" void wave_detach(int t) {
    if (t < 0 || t >= WAVE_MAX_TRACKS || !g_inst[t]) return;
    audio_lock();
    g_live[t].store(nullptr);
    audio_unlock();
    inst_free(g_inst[t]);
    g_inst[t] = nullptr;
}
extern "C" void wave_park(int t) {              /* off the channel, but kept for the way back through the menu */
    wave_spare_wait();
    if (t < 0 || t >= WAVE_MAX_TRACKS || !g_inst[t] || g_spare.load()) { wave_detach(t); return; }
    Inst *I = g_inst[t];
    audio_lock();
    g_live[t].store(nullptr); I->e->allSoundsOff(); I->npend = 0; I->silent = 0; I->voices = 0;
    audio_unlock();
    I->preset = -1; I->wakes.store(0); g_inst[t] = nullptr; g_spare_used = true; g_spare.store(I);
}

extern "C" void wave_move(int from, int to) {   /* a channel moved / was deleted: keep instances with their tracks */
    if (from < 0 || from >= WAVE_MAX_TRACKS || to < 0 || to >= WAVE_MAX_TRACKS || from == to) return;
    audio_lock();
    std::swap(g_inst[from], g_inst[to]);
    g_live[from].store(g_inst[from]);
    g_live[to].store(g_inst[to]);
    audio_unlock();
}

extern "C" void wave_wakes(int t, int on) { if (wave_has(t)) g_inst[t]->wakes.store(on != 0, std::memory_order_relaxed); }
extern "C" const char *wave_knob_name(int t, int k) {
    static char buf[WAVE_KNOBS][40];
    if (t < 0 || t >= WAVE_MAX_TRACKS || !g_inst[t] || k < 0 || k >= WAVE_KNOBS) return "--";
    if (g_inst[t]->sync[k]) return g_inst[t]->knob[k][4] == '2' ? "OSC 2 SYNC" : "OSC 1 SYNC";
    const std::string &n = g_inst[t]->knob[k];
    const vital::ValueDetails &d = vital::Parameters::getDetails(n);
    snprintf(buf[k], sizeof buf[k], "%s", (d.display_name.empty() ? n : d.display_name).c_str());
    for (char *p = buf[k]; *p; ++p) *p = (char)toupper((unsigned char)*p);
    /* short enough for a dial, a list and a stick direction */
    static const char *const SHORT[][2] = { { "OSCILLATOR", "OSC" }, { "ENVELOPE", "ENV" }, { "DISTORTION", "DIST" }, { "MODULATION", "MOD" }, { "UNISON ", "" }, { "WAVE FRAME", "WAVE" }, { "FILTER 1 ", "" }, { "PORTAMENTO TIME", "GLIDE" }, { "SPECTRAL MORPH", "MORPH" }, { "DRY/WET", "MIX" }, { "DRY WET", "MIX" } };
    std::string s = buf[k];
    for (const auto &w : SHORT) { size_t at = s.find(w[0]); if (at != std::string::npos) s.replace(at, strlen(w[0]), w[1]); }
    snprintf(buf[k], sizeof buf[k], "%s", s.c_str());
    return buf[k];
}

extern "C" void wave_knob_text(int t, int k, int v127, char *buf, int len) {
    if (t < 0 || t >= WAVE_MAX_TRACKS || !g_inst[t] || k < 0 || k >= WAVE_KNOBS) { snprintf(buf, len, "%d", v127); return; }
    Inst *I = g_inst[t];
    if (I->wake[k] && (v127 == I->kdef[k] || !I->wakes.load(std::memory_order_relaxed))) { snprintf(buf, len, "OFF"); return; }
    if (I->sync[k]) { snprintf(buf, len, "%d%%", v127 * 100 / 127); return; }
    float v = I->klo[k] + (I->khi[k] - I->klo[k]) * v127 / 127.f;
    const vital::ValueDetails &d = vital::Parameters::getDetails(I->knob[k]);
    if (d.string_lookup) {
        int i = (int)roundf(v - d.min);
        snprintf(buf, len, "%s", d.string_lookup[std::max(0, std::min(i, (int)(d.max - d.min)))].c_str());
        for (char *p = buf; *p; ++p) *p = (char)toupper((unsigned char)*p);
        return;
    }
    if (d.display_units == " semitones") {
        float hz = 440.0f * powf(2.0f, (v - 69.0f) / 12.0f);
        if (hz >= 1000.0f) snprintf(buf, len, "%.1f kHz", hz / 1000.0f); else snprintf(buf, len, "%.0f Hz", hz);
        return;
    }
    snprintf(buf, len, "%d%%", v127 * 100 / 127);
}

static const Binding &binding(int t, int slot) {
    static const Binding empty;
    return wave_has(t) && (unsigned)slot < WAVE_SLOTS ? g_inst[t]->edit[slot] : empty;
}
int wave_alias(int t, int slot) { return binding(t, slot).alias; }
int wave_steps(int t, int slot) { return binding(t, slot).steps; }
const char *wave_label(int t, int slot) { const auto &b = binding(t, slot); return b.control ? b.label : nullptr; }

/* Mirror the performance knob's auto-enable rule, unless the user has
 * explicitly edited the switch. No audio-thread values are read here. */
static float base_value(const Inst *I, int slot, const WaveEdits *ed, const unsigned char *knobs) {
    const auto &b = I->edit[slot];
    if (b.alias >= 0) return b.raw(knobs[b.alias]);
    if (ed->slot[slot]) return b.raw(ed->slot[slot] - 1);
    if (I->wakes.load(std::memory_order_relaxed)) for (int k = 0; k < WAVE_KNOBS; ++k)
        if (I->wake[k] && I->wake[k] == b.control && knobs[k] != I->kdef[k]) return I->awake[k];
    return b.initial;
}
int wave_setting(int t, int slot, const WaveEdits *ed, const unsigned char *knobs) {
    const auto &b = binding(t, slot);
    if (!b.control) return 0;
    if (b.alias >= 0) return knobs[b.alias];
    return ed->slot[slot] ? ed->slot[slot] - 1 : b.dial(base_value(g_inst[t], slot, ed, knobs));
}
/* Values and diagrams are the unmodulated patch, not an estimate of a
 * currently sounding voice. Audio-rate modulation stays inside Vital. */
static float fourth(float x) { return x*x*x*x; }
void wave_value_text(int t, int slot, const WaveEdits *ed, const unsigned char *knobs, char *out, int n) {
    const auto &b = binding(t, slot);
    if (!b.control) { snprintf(out, n, "--"); return; }
    const float v = base_value(g_inst[t], slot, ed, knobs);
    const int i = (int)roundf(v);
    const auto &d = vital::Parameters::getDetails(b.name);
    static const char *const sync[] = {"FREE", "TEMPO", "DOT", "TRIP", "KEY"};
    static const char *const dst[] = {"FLT 1", "FLT 2", "BOTH", "FX", "OUT", "CHORUS", "COMP", "DELAY", "DIST", "EQ", "FX FLT", "FLANGE", "PHASER", "VERB"};
    static const char *const type[] = {"SOFT", "HARD", "FOLD", "SINE", "CRUSH", "DOWN"};
    if (!strcmp(b.label, "POWER")) snprintf(out, n, "%s", i ? "ON" : "OFF");
    else if (!strcmp(b.label, "SYNC")) snprintf(out, n, "%s", sync[std::clamp(i,0,4)]);
    else if (!strcmp(b.label, "TO")) snprintf(out, n, "%s", dst[std::clamp(i,0,13)]);
    else if (!strcmp(b.label, "TYPE")) snprintf(out, n, "%s", type[std::clamp(i,0,5)]);
    else if (b.steps && d.string_lookup) snprintf(out, n, "%s", d.string_lookup[std::clamp(i, (int)b.lo, (int)b.hi)].c_str());
    else if (b.steps || !strcmp(b.label, "FRAME")) snprintf(out, n, "%d", i);
    else if (d.display_units == " semitones") {
        float hz = 440 * exp2f((v-69)/12);
        if (hz >= 1000) snprintf(out,n,"%.1fk",hz/1000); else snprintf(out,n,"%.0fHz",hz);
    } else if (strstr(b.name, "frequency")) snprintf(out,n,"%.2f",exp2f(v));
    else if (d.display_units == " secs" || slot == 70) {
        float sec = d.value_scale == vital::ValueDetails::kQuartic ? fourth(v) : slot == 69 ? exp2f(v) : v;
        if (sec < 1) snprintf(out,n,"%.0fms",sec*1000); else snprintf(out,n,"%.2fs",sec);
    } else if (strstr(b.name, "drive")) snprintf(out,n,"%.1fdB",v);
    else if (!strcmp(b.label,"FINE")) snprintf(out,n,"%+dc",(int)roundf(v*100));
    else if (!strcmp(b.label,"PHASE")) snprintf(out,n,"%d deg",(int)roundf(v*360));
    else snprintf(out,n,"%.0f%%",100 * (b.hi == 2 ? v/2 : v));
}

void wave_graph(int t, int m, const WaveEdits *ed, const unsigned char *knobs,
                float *points, int n, char *info, int len) {
    if (!wave_has(t) || (unsigned)m >= WAVE_MODULES || n < 2) return;
    Inst *I = g_inst[t];
    float v[6];
    for (int j = 0; j < 6; ++j) v[j] = base_value(I, m*6+j, ed, knobs);
    if (m < 2) {
        auto *table = I->e->getWavetable(m);
        int frame = table->numFrames() < 2 ? 0 : std::clamp((int)roundf(v[3]), 0, table->numFrames()-1);
        const float *data = table->getBuffer(frame);
        for (int j = 0; j < n; ++j) points[j] = data[j * vital::WaveFrame::kWaveformSize / n] * v[1];
        snprintf(info, len, "%s  /  %d FRAME%s", v[0] ? "ON" : "OFF", table->numFrames(), table->numFrames() == 1 ? "" : "S");
    } else if (m == 2 || m == 3) {
        // A cutoff/resonance point, not a fictitious low-pass response for every model.
        points[0] = (v[1] - 8) / 128; points[1] = v[2];
        snprintf(info, len, "%s  /  CUTOFF x RES", v[0] ? "ON" : "OFF");
    } else if (m < 8) {
        std::string source = (m < 6 ? "env_" : "lfo_") + std::to_string(1 + m%2);
        int routes = (int)std::count(std::begin(I->mod_src), std::end(I->mod_src), source);
        if (m == 4) snprintf(info, len, "AMPLITUDE");
        else if (!routes) snprintf(info, len, "NOT ROUTED");
        else snprintf(info, len, "%d PATCH ROUTE%s", routes, routes == 1 ? "" : "S");
        if (m >= 6) {
            auto *line = I->e->getLfoSource(m - 6);
            for (int j = 0; j < n; ++j) points[j] = 1 - 2 * line->getValueAtPhase(fmodf(v[3] + float(j) / n, 1.f));
            return;
        }
        // Compress long stages for a small screen. Sustain is the held portion.
        float span[6], total = 0;
        for (int j = 0; j < 6; ++j) {
            span[j] = j == 4 ? 1 : log1pf(100 * fourth(v[j]));
            total += span[j];
        }
        const float level[] = {0,0,1,1,v[4],v[4],0};
        const float *p = I->power[m-4];
        const float curve[] = {0,-p[0],0,p[1],0,p[2]};
        for (int j = 0; j < n; ++j) {
            float x = j * total / (n-1); int k = 0;
            while (k < 5 && x >= span[k]) { x -= span[k]; ++k; }
            float f = span[k] > 0 ? std::clamp(x/span[k],0.f,1.f) : 1;
            if (fabsf(curve[k]) > .01f) f = expm1f(curve[k]*f) / expm1f(curve[k]);
            points[j] = 2 * (level[k] + f * (level[k+1]-level[k])) - 1;
        }
    } else {
        float mix = v[m == 8 ? 2 : 1]; points[0] = mix;
        snprintf(info,len,"%s  /  DRY - WET", v[0] ? "ON" : "OFF");
    }
}

void wave_snapshot(int t, const WaveEdits *ed) {
    if (Inst *I = g_live[t].load(std::memory_order_acquire)) I->pending = *ed;
}
static void apply_edits(Inst *I, const float *p, bool moved) {
    if (!moved && !memcmp(&I->pending, &I->applied, sizeof I->pending)) return;
    // Preserve macro automation. An explicit switch or route wins over auto-wake.
    wake_modules(I, p);
    for (int s = 0; s < WAVE_SLOTS; ++s) {
        const auto &b = I->edit[s];
        if (b.alias >= 0 || !b.control) continue;
        int v = I->pending.slot[s];
        if (!v && !I->applied.slot[s]) continue;
        if (!v && std::find(I->wake, I->wake + WAVE_KNOBS, b.control) != I->wake + WAVE_KNOBS) continue;
        float x = v ? b.raw(v - 1) : b.initial;
        if (x != b.control->value()) b.control->set(x);
    }
    I->applied = I->pending;
}

/* ---- C API: audio thread ----------------------------------------------------------------- */
extern "C" int wave_live(int t) { return t >= 0 && t < WAVE_MAX_TRACKS && g_live[t].load(std::memory_order_acquire) != nullptr; }

extern "C" void wave_note(int t, int note, int vel, int delay, int on) {
    Inst *I = t >= 0 && t < WAVE_MAX_TRACKS ? g_live[t].load(std::memory_order_acquire) : nullptr;
    if (!I || note < 0 || note > 127) return;
    if (I->npend >= 64) {   /* full: play the oldest now so nothing is lost */
        Pend p = I->pend[0];
        if (p.on) I->e->noteOn(p.note, p.vel / 127.f, 0, 0); else I->e->noteOff(p.note, 0.5f, 0, 0);
        memmove(I->pend, I->pend + 1, sizeof(Pend) * 63);
        I->npend = 63;
    }
    I->pend[I->npend++] = Pend{ delay < 0 ? 0 : delay, note, vel, on };
    I->silent = 0;
}

extern "C" void wave_all_off(int t, int hard) {
    for (int k = 0; k < WAVE_MAX_TRACKS; ++k) {
        if (t >= 0 && k != t) continue;
        Inst *I = g_live[k].load(std::memory_order_acquire);
        if (!I) continue;
        I->npend = 0;
        if (hard) I->e->allSoundsOff();
        else I->e->allNotesOff(0);
    }
}

/* render n (<= 128) frames of track t into l/r (added); p = the track's 0..1 parameters
 * (knobs at P_M1..P_M8 = indices 0..7). Returns 1 if anything sounded. */
extern "C" int wave_render(int t, float *l, float *r, int n, const float *p, double bpm) {
    Inst *I = t >= 0 && t < WAVE_MAX_TRACKS ? g_live[t].load(std::memory_order_acquire) : nullptr;
    if (!I) return 0;
    vital::SoundEngine *E = I->e;
    bool moved = false;
    if (I->wakes_now != I->wakes.load(std::memory_order_relaxed)) for (float &x : I->klast) x = -1;
    for (int k = 0; k < WAVE_KNOBS; ++k) {   /* knobs: automation, sticks and the matrix arrive here */
        if (!I->kv[k] || fabsf(p[k] - I->klast[k]) < 0.5f / 127) continue;
        float v = I->klo[k] + (I->khi[k] - I->klo[k]) * p[k];
        if (I->sync[k] && !I->wakes.load(std::memory_order_relaxed)) v = I->klo[k];
        if (I->kidx[k]) v = roundf(v);
        I->kv[k]->set(v);
        I->klast[k] = p[k]; moved = true;
    }
    apply_edits(I, p, moved);
    if ((float)bpm != I->bpm) { I->bpm = (float)bpm; E->setBpm(I->bpm); }
    /* silence gate: no voices, nothing waiting, quiet for half a second -> skip the engine */
    if (I->npend == 0 && I->voices == 0 && I->silent > g_rate / 2) return 0;
    int done = 0, any = 0;
    while (done < n) {
        int seg = n - done;
        for (int i = 0; i < I->npend; ++i) {   /* events due now go in, the rest wait */
            if (I->pend[i].delay <= done) continue;
            seg = std::min(seg, I->pend[i].delay - done);
        }
        int w = 0;
        for (int i = 0; i < I->npend; ++i) {
            Pend &pe = I->pend[i];
            if (pe.delay <= done) {
                if (pe.on) E->noteOn(pe.note, pe.vel / 127.f, 0, 0); else E->noteOff(pe.note, 0.5f, 0, 0);
            } else I->pend[w++] = pe;
        }
        I->npend = w;
        seg = std::max(1, std::min(seg, vital::kMaxBufferSize));
        E->process(seg);
        const vital::mono_float *o = (const vital::mono_float *)E->output(0)->buffer;
        for (int i = 0; i < seg; ++i) {
            float a = o[vital::poly_float::kSize * i], b = o[vital::poly_float::kSize * i + 1];
            if (!std::isfinite(a) || !std::isfinite(b)) a = b = 0;
            l[done + i] += a; r[done + i] += b;
            if (fabsf(a) > 1e-5f || fabsf(b) > 1e-5f) any = 1;
        }
        done += seg;
    }
    for (int i = 0; i < I->npend; ++i) I->pend[i].delay -= n;
    I->voices = E->getNumActiveVoices();
    if (any || I->voices) I->silent = 0; else I->silent += n;
    return any || I->voices;
}

extern "C" int wave_voices(void) {
    int v = 0;
    for (int t = 0; t < WAVE_MAX_TRACKS; ++t) { Inst *I = g_live[t].load(std::memory_order_relaxed); if (I) v += I->voices; }
    return v;
}