/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * clock: the transport, the look-ahead scheduler and the MIDI router.
 *
 * The main loop generates every pulse (96 per quarter) about 40 ms ahead and puts the MIDI messages
 * in a lock-free pool; the 1 kHz tick sends whatever is due, note-offs first. Each note-on carries an
 * instance number, so a note-off from an older note never cuts a newer note of the same pitch: in a
 * live set that would be a hole in a pad or a hanging bass note. Stop and PANIC send every note-off
 * still owed. */
#include "s4a.h"

Transport T = {1240, 50, 100, 0, 0, 0};
uint8_t out_src;
static int out_oct;
void out_set_oct(int semis) { out_oct = semis; }
void app_pulse(uint32_t p);          /* app.c: run the engines for pulse p */
void app_transport(int running);     /* app.c: engines start / stop */

const char *const DV_NAME[NDV] = {"KICK", "SNARE", "GHOST", "RIM", "CLAP", "C.HAT", "O.HAT", "RIDE", "CRASH",
                                  "TOM LO", "TOM MID", "TOM HI", "PERC 1", "PERC 2"};
static const uint8_t DMAP[3][NDV] = {
    /* GM */ {36, 38, 38, 37, 39, 42, 46, 51, 49, 45, 47, 50, 63, 70},
    /* TR-8S */ {36, 38, 38, 37, 39, 42, 46, 51, 49, 43, 47, 50, 56, 54},
    /* VOLCA BEATS */ {36, 38, 38, 75, 39, 42, 46, 67, 49, 43, 43, 50, 75, 67},
};

/* ------------------------------------------------------------------ the event pool --- */
#define NEV 256
typedef struct {
    volatile uint8_t state;          /* 0 free, 1 waiting: main loop 0->1, tick 1->0 */
    uint8_t st, d1, d2, ports, part;
    uint8_t src;                     /* host (daw4all): the engine that made it (out_src) */
    uint16_t inst;
    uint32_t at;
} Ev;
static Ev ev[NEV];
static uint16_t next_inst = 1;
static int ev_hint;

typedef struct { uint8_t ch, note, ports, part; uint16_t inst; uint8_t src; } Snd;   /* a note that is sounding (+ the engine that played it) */
#define NSND 128
static Snd snd[NSND];
static int nsnd;
static uint32_t act_ms[NPARTS];

static void push(uint32_t at, uint8_t st, uint8_t d1, uint8_t d2, uint8_t ports, uint8_t part, uint16_t inst)
{
    for (int k = 0; k < NEV; k++) {
        int i = (ev_hint + k) & (NEV - 1);
        if (ev[i].state == 0) {
            ev[i].at = at; ev[i].st = st; ev[i].d1 = d1; ev[i].d2 = d2; ev[i].ports = ports; ev[i].part = part; ev[i].inst = inst; ev[i].src = out_src;
            s4_barrier();                           /* the fields first, then the slot is the tick's */
            ev[i].state = 1;
            ev_hint = i + 1;
            return;
        }
    }
    /* full: drop the event. A dropped note-off would hang, so the note-on is only pushed if 2 slots are free (out_note). */
}
static int pool_free(void)
{
    int n = 0;
    for (int i = 0; i < NEV; i++) n += ev[i].state == 0;
    return n;
}

/* host (daw4all): who the event being sent belongs to (read by daw4all's pf_midi) */
int s4a_fire_part = -1, s4a_fire_src = -1;
/* host (daw4all): a note-off for a sounding note goes to the engine and part that started it (two engines can
 * play the same note on the same channel; the off used to follow whoever fired last and the note hung) */
static void snd_off(const Snd *n)
{
    s4a_fire_part = n->part; s4a_fire_src = n->src;
    pf_midi(n->ports, (uint8_t)(0x80 | n->ch), n->note, 0);
}
/* tick side: send one event */
static void fire(Ev *e)
{
    s4a_fire_part = e->part; s4a_fire_src = e->src;
    uint8_t type = e->st & 0xF0, ch = e->st & 15;
    if (type == 0x80) {
        for (int i = 0; i < nsnd; i++)
            if (snd[i].inst == e->inst && snd[i].ch == ch && snd[i].note == e->d1) {
                snd_off(&snd[i]);
                snd[i] = snd[--nsnd];
                return;
            }
        for (int i = 0; i < nsnd; i++)
            if (snd[i].ch == ch && snd[i].note == e->d1 && snd[i].src == e->src && snd[i].part == e->part)
                return;                              /* retriggered since: the newer note owns the off */
        pf_midi(e->ports, e->st, e->d1, 0);          /* not in the list (it was full): send it anyway, an extra off is harmless */
        return;
    }
    if (type == 0x90) {
        for (int i = 0; i < nsnd; i++)
            if (snd[i].ch == ch && snd[i].note == e->d1 && snd[i].src == e->src && snd[i].part == e->part) {   /* the same note again: close the old one first */
                snd_off(&snd[i]);
                snd[i] = snd[--nsnd];
                break;
            }
        s4a_fire_part = e->part; s4a_fire_src = e->src;
        if (nsnd < NSND) snd[nsnd++] = (Snd){ch, e->d1, e->ports, e->part, e->inst, e->src};
        if (e->part < NPARTS) act_ms[e->part] = pf_ms();
    }
    pf_midi(e->ports, e->st, e->d1, e->d2);
}
static void dispatch(uint32_t now)
{
    for (int pass = 0; pass < 2; pass++)            /* note-offs first, then the rest */
        for (int i = 0; i < NEV; i++) {
            Ev *e = &ev[i];
            if (e->state != 1 || (int32_t)(e->at - now) > 0) continue;
            s4_barrier();
            if (((e->st & 0xF0) == 0x80) != (pass == 0)) continue;
            fire(e);
            s4_barrier();
            e->state = 0;
        }
}
static void flush_sounding(void)
{
    for (int i = 0; i < nsnd; i++) snd_off(&snd[i]);
    nsnd = 0;
}
static void clear_pool(void)
{
    for (int i = 0; i < NEV; i++) ev[i].state = 0;
}

/* ------------------------------------------------------------------ transport --- */
static volatile uint32_t acc;        /* tempo accumulator, units of 1/600000 pulse */
static volatile uint32_t free_acc, free_pulse;   /* for clock out while stopped */
static uint32_t gen;                 /* next pulse to generate */
static uint32_t ext_last_ms, ext_beat_ms[24], ext_seen_ms;
static volatile uint32_t ext_count;  /* F8s since start */
static uint8_t ext_n, ext_port;
static volatile uint32_t ext_acc;
static uint32_t ext_period_x16 = 16 * 21;   /* ms per F8, x16 */

static int clock_external(void)
{
    if (S.clock_src == CLK_INTERNAL) return 0;
    return ext_seen_ms && pf_ms() - ext_seen_ms < 600;
}

void clock_init(void)
{
    clear_pool();
    nsnd = 0;
    T.running = 0;
    T.pulse = 0;
    gen = 0;
}

void clock_tick(void)
{
    uint32_t ms = pf_ms();
    int ext = clock_external();
    T.ext_locked = (uint8_t)ext;
    if (!ext && S.clock_out == CLKOUT_ALWAYS && !T.running) {
        free_acc += (uint32_t)T.bpm10 * PPQN;
        while (free_acc >= 600000) {
            free_acc -= 600000;
            if ((free_pulse++ & 3) == 0) pf_midi(S.clock_ports, 0xF8, 0, 0);
        }
    }
    if (!T.running) return;
    if (ext) {
        /* interpolate 4 pulses per F8 at the measured rate, never running more than 3 ahead of the last F8 */
        ext_acc += 4u * 16u * 65536u / (ext_period_x16 ? ext_period_x16 : 1);
        while (ext_acc >= 65536) {
            ext_acc -= 65536;
            if (T.pulse + 1 <= ext_count * 4 + 3) T.pulse++;
        }
    } else {
        acc += (uint32_t)T.bpm10 * PPQN;
        while (acc >= 600000) {
            acc -= 600000;
            T.pulse++;
            if ((T.pulse & 3) == 0 && S.clock_out != CLKOUT_OFF) pf_midi(S.clock_ports, 0xF8, 0, 0);
        }
    }
    (void)ms;
    dispatch(T.pulse);
}

uint32_t clock_now(void) { return T.pulse; }
uint32_t clock_gen(void) { return gen; }
int clock_bar(uint32_t p) { return (int)(p / PBAR); }
int clock_beat(uint32_t p) { return (int)((p / PPQN) & 3); }
uint32_t swing_at(uint32_t p, int swing)
{
    if (swing <= 50 || (p % (2 * P16)) != P16) return p;
    return p + (uint32_t)(P16 * 2 * (swing - 50) / 100);   /* 66 % = triplet feel */
}

static void start_at(uint32_t p)
{
    uint32_t f = pf_lock();
    clear_pool();
    flush_sounding();
    acc = 0;
    T.pulse = p;
    gen = p;
    T.running = 1;
    pf_unlock(f);
    app_transport(1);
}
void clock_start(void)
{
    if (T.running) return;
    if (!clock_external() && S.transport_out) pf_midi(S.clock_ports, 0xFA, 0, 0);
    ext_count = 0;
    start_at(0);
}
void clock_stop(void)
{
    if (!T.running) return;
    uint32_t f = pf_lock();
    T.running = 0;
    clear_pool();
    flush_sounding();
    pf_unlock(f);
    if (!clock_external() && S.transport_out) pf_midi(S.clock_ports, 0xFC, 0, 0);
    app_transport(0);
}
void clock_toggle(void) { if (T.running) clock_stop(); else clock_start(); }

/* host (daw4all): the host's playhead drives the pulses (sample-accurate, Link and loop aware) */
void clock_follow_start(uint32_t p) { if (T.running) { T.running = 0; app_transport(0); } start_at(p); }
void clock_follow(uint32_t p) { T.pulse = p; clock_service(); dispatch(p); }

void clock_set_bpm10(int bpm10) { T.bpm10 = (uint16_t)CLAMP(bpm10, 400, 3000); }

static uint32_t tap_ms[5];
static int ntap;
void clock_tap(void)
{
    uint32_t now = pf_ms();
    if (ntap && now - tap_ms[ntap - 1] > 2000) ntap = 0;
    if (ntap == 5) { for (int i = 0; i < 4; i++) tap_ms[i] = tap_ms[i + 1]; ntap = 4; }
    tap_ms[ntap++] = now;
    if (ntap >= 2) {
        uint32_t span = tap_ms[ntap - 1] - tap_ms[0];
        if (span) clock_set_bpm10((int)(600000u * (uint32_t)(ntap - 1) / span));
    }
}

void clock_service(void)
{
    if (!T.running) return;
    uint32_t now = T.pulse;
    uint32_t ahead = (uint32_t)T.bpm10 * PPQN * 40u / 600000u;   /* 40 ms worth of pulses */
    if (ahead < 4) ahead = 4;
    if ((int32_t)(now - gen) > 12) gen = now;                    /* fell behind (a long redraw): skip, don't flood */
    while ((int32_t)(gen - (now + ahead)) <= 0) {
        if (pool_free() < 24) break;                             /* the pool is full: wait for the tick */
        app_pulse(gen);
        gen++;
    }
}

void clock_midi_in(uint8_t st, uint8_t d1, uint8_t d2, int port)
{
    int want = S.clock_src == CLK_AUTO || (S.clock_src == CLK_USB && port == 0) || (S.clock_src == CLK_BLE && port == 1) ||
               (S.clock_src == CLK_TRS && port == 2);
    if (st >= 0xF8 && want) {
        uint32_t now = pf_ms();
        switch (st) {
        case 0xF8:
            if (S.clock_src == CLK_AUTO && ext_seen_ms && now - ext_seen_ms < 600 && port != ext_port) return;
            ext_port = (uint8_t)port;
            ext_seen_ms = now;
            if (ext_last_ms) {
                uint32_t d = now - ext_last_ms;
                if (d < 200) ext_period_x16 = (ext_period_x16 * 7 + d * 16) / 8;
            }
            ext_last_ms = now;
            ext_beat_ms[ext_n % 24] = now;
            ext_n++;
            if (ext_n >= 24) {
                uint32_t beat = now - ext_beat_ms[ext_n % 24];
                if (beat > 0 && beat < 3000) T.bpm10 = (uint16_t)CLAMP(600000u / beat, 400, 3000);
            }
            if (T.running) {
                ext_count++;
                if (T.pulse < ext_count * 4) T.pulse = ext_count * 4;    /* behind: catch up */
            }
            break;
        case 0xFA: ext_seen_ms = now; ext_count = 0; ext_acc = 0; if (T.running) clock_stop(); start_at(0); break;
        case 0xFB: ext_seen_ms = now; if (!T.running) start_at(T.pulse); break;
        case 0xFC: if (T.running) clock_stop(); break;
        default: break;
        }
        return;
    }
    if (st == 0xF2 && want && !T.running) { T.pulse = (uint32_t)(d1 | (d2 << 7)) * P16; ext_count = T.pulse / 4; return; }
    if (S.thru && st < 0xF0) {
        uint32_t ports = PORT_ALL & ~(port == 0 ? PORT_USB : port == 1 ? PORT_BLE : 0u);
        pf_midi(ports, st, d1, d2);
    }
}

void panic(void)
{
    uint32_t f = pf_lock();
    clear_pool();
    flush_sounding();
    pf_unlock(f);
    for (int ch = 0; ch < 16; ch++) {
        pf_midi(PORT_ALL, (uint8_t)(0xB0 | ch), 64, 0);       /* sustain up */
        pf_midi(PORT_ALL, (uint8_t)(0xB0 | ch), 123, 0);      /* all notes off */
    }
}

/* ------------------------------------------------------------------ the router --- */
typedef struct { uint32_t at, len; uint8_t part, note, vel, drum, src; } CapRec;
static CapRec cap[CAP_MAX];
static uint16_t cap_head;
static void cap_push(uint32_t at, uint32_t len, int part, int note, int vel, int drum)
{
    CapRec *c = &cap[cap_head++ % CAP_MAX];
    *c = (CapRec){at, len, (uint8_t)part, (uint8_t)note, (uint8_t)vel, (uint8_t)drum, out_src};
}
int capture_collect(uint32_t from, uint32_t to, int src, CapEv *out, int max)
{
    int n = 0;
    for (int k = 0; k < CAP_MAX && n < max; k++) {
        CapRec *c = &cap[(cap_head + k) % CAP_MAX];
        if (!c->vel || (src >= 0 && c->src != src) || c->at < from || c->at >= to) continue;
        out[n++] = (CapEv){c->at, c->len, c->part, c->note, c->vel, c->drum};
    }
    return n;
}

static int fold(int note, const PartCfg *pc)
{
    int lo = pc->lo, hi = pc->hi;
    if (hi - lo < 11) hi = lo + 11;
    while (note < lo) note += 12;
    while (note > hi) note -= 12;
    return CLAMP(note, 0, 127);
}
static int shape_vel(int vel, const PartCfg *pc, int live)
{
    if (pc->vel_mode == VEL_FIXED) vel = pc->vel_val;
    else if (pc->vel_mode == VEL_SCALED) vel = vel * pc->vel_val / 100;
    if (!live) vel = vel * T.energy / 100;
    return CLAMP(vel, 1, 127);
}
int out_part_ch(int part) { return S.part[part].ch & 15; }
uint32_t out_activity(int part) { return act_ms[part & 7]; }

void out_note(int part, int note, int vel, uint32_t at, uint32_t len)
{
    if (part < 0 || part >= NPARTS || vel <= 0) return;
    cap_push(at, len, part, note, vel, 0);
    const PartCfg *pc = &S.part[part];
    if (pc->mute || !pc->ports) return;
    int n = fold(note + pc->transpose + (part == PART_DRUMS ? 0 : out_oct), pc), v = shape_vel(vel, pc, 0);
    uint32_t l = len * pc->gate / 100;
    if (l < 2) l = 2;
    if (pool_free() < 4) return;
    uint16_t inst = next_inst++;
    if (!next_inst) next_inst = 1;
    push(at, (uint8_t)(0x90 | pc->ch), (uint8_t)n, (uint8_t)v, pc->ports, (uint8_t)part, inst);
    push(at + l, (uint8_t)(0x80 | pc->ch), (uint8_t)n, 0, pc->ports, (uint8_t)part, inst);
}

int out_drum_note(int voice, int *ch)
{
    int base = S.part[PART_DRUMS].ch & 15;
    *ch = base;
    switch (S.drum_map) {
    case DMAP_GM: case DMAP_TR8S: case DMAP_VOLCA: return DMAP[S.drum_map][voice];
    case DMAP_CHAN: *ch = (base + voice) & 15; return 60;
    default:
        if (S.drum_ch[voice] < 16) *ch = S.drum_ch[voice];
        return S.drum_note[voice] & 127;
    }
}
void out_drum(int voice, int vel, uint32_t at, uint32_t len)
{
    if (voice < 0 || voice >= NDV || vel <= 0) return;
    cap_push(at, len, PART_DRUMS, voice, vel, 1);
    const PartCfg *pc = &S.part[PART_DRUMS];
    if (pc->mute || !pc->ports) return;
    if (voice == DV_GHOST) vel = vel * 45 / 100;
    int ch, n = out_drum_note(voice, &ch), v = shape_vel(vel, pc, 0);
    if (pool_free() < 4) return;
    uint16_t inst = next_inst++;
    if (!next_inst) next_inst = 1;
    push(at, (uint8_t)(0x90 | ch), (uint8_t)n, (uint8_t)v, pc->ports, PART_DRUMS, inst);
    push(at + (len ? len : P16 / 2), (uint8_t)(0x80 | ch), (uint8_t)n, 0, pc->ports, PART_DRUMS, inst);
}
void out_cc(int part, int cc, int val, uint32_t at)
{
    const PartCfg *pc = &S.part[part & 7];
    if (pc->mute || !pc->ports || pool_free() < 4) return;
    push(at, (uint8_t)(0xB0 | pc->ch), (uint8_t)(cc & 127), (uint8_t)CLAMP(val, 0, 127), pc->ports, (uint8_t)part, 0);
}

/* live keys: sent now, from the main loop (the tick may run between: lock the sounding list) */
static void live_send(int part, uint8_t st, int n, int v, uint32_t ports)
{
    uint32_t f = pf_lock();
    Ev e = {0, st, (uint8_t)n, (uint8_t)v, (uint8_t)ports, (uint8_t)part, 0, 0};
    fire(&e);                                        /* an off: fire() leaves a note a sequence retriggered since */
    pf_unlock(f);
}
/* live keys remember what they sent, so the release reaches the same note even if the part's channel, transpose or
 * range changed while the key was down */
typedef struct { uint8_t used, part, in, ch, note, ports; uint16_t age; } Live;
static Live lv[32];
static uint16_t lv_age;
void out_live_on(int part, int note, int vel)
{
    const PartCfg *pc = &S.part[part & 7];
    if (T.running) cap_push(T.pulse, P16, part, note, vel, 0);
    if (pc->mute || !pc->ports) return;
    uint8_t keep = out_src;
    out_src = SRC_LIVE;
    int n = fold(note + pc->transpose + (part == PART_DRUMS ? 0 : out_oct), pc), slot = -1, same = 0, oldest = 0;
    for (int i = 0; i < COUNT(lv); i++) {
        if (lv[i].used && lv[i].part == part && lv[i].in == (uint8_t)note) { slot = i; same = 1; break; }
        if (!lv[i].used && slot < 0) slot = i;
        if ((uint16_t)(lv_age - lv[i].age) > (uint16_t)(lv_age - lv[oldest].age)) oldest = i;
    }
    if (slot < 0) slot = oldest;                     /* full (a release went missing): the oldest one gives way */
    if (same || lv[slot].used) live_send(lv[slot].part, (uint8_t)(0x80 | lv[slot].ch), lv[slot].note, 0, lv[slot].ports);
    live_send(part, (uint8_t)(0x90 | pc->ch), n, shape_vel(vel, pc, 1), pc->ports);
    lv[slot] = (Live){1, (uint8_t)part, (uint8_t)note, pc->ch, (uint8_t)n, pc->ports, lv_age++};
    out_src = keep;
}
void out_live_off(int part, int note)
{
    for (int i = 0; i < COUNT(lv); i++)
        if (lv[i].used && lv[i].part == part && lv[i].in == (uint8_t)note) {
            live_send(part, (uint8_t)(0x80 | lv[i].ch), lv[i].note, 0, lv[i].ports);
            lv[i].used = 0;
            return;
        }
}
void out_live_drum(int voice, int vel)
{
    int ch, n = out_drum_note(voice, &ch);
    const PartCfg *pc = &S.part[PART_DRUMS];
    if (T.running) cap_push(T.pulse, P16, PART_DRUMS, voice, vel, 1);
    if (pc->mute || !pc->ports) return;
    uint16_t inst = next_inst++;
    if (!next_inst) next_inst = 1;
    uint32_t f = pf_lock();
    Ev on = {0, (uint8_t)(0x90 | ch), (uint8_t)n, (uint8_t)shape_vel(vel, pc, 1), pc->ports, PART_DRUMS, inst, 0};
    fire(&on);
    if (!T.running) {                                /* stopped: the tick sends nothing, close it now (a one-shot) */
        Ev off = {0, (uint8_t)(0x80 | ch), (uint8_t)n, 0, pc->ports, PART_DRUMS, inst, 0};
        fire(&off);
    }
    pf_unlock(f);
    if (T.running) push(T.pulse + P16 / 2, (uint8_t)(0x80 | ch), (uint8_t)n, 0, pc->ports, PART_DRUMS, inst);
}
void out_release_part(int part)
{
    uint32_t f = pf_lock();
    for (int i = 0; i < nsnd;) {
        if (snd[i].part == part) {
            pf_midi(snd[i].ports, (uint8_t)(0x80 | snd[i].ch), snd[i].note, 0);
            snd[i] = snd[--nsnd];
        } else {
            i++;
        }
    }
    pf_unlock(f);
}
