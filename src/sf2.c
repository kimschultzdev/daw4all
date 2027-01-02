/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* sf2.c -- SoundFont 2 files as instruments of the SAMPLER: every preset of a file is one.
 *
 * sf2_open() reads the lists of a file (presets, zones, samples), not its audio. sf2_read() reads the audio of one
 * preset when a channel needs it. Taken over: key and velocity ranges, layers, root key, tuning, volume, pan, the
 * loudness envelope and the loop of every zone; cutoff and vibrato of the preset's middle zone. Left out: the
 * modulation envelope, effects, modulators, choke groups.
 *
 * Nothing in the file is trusted: every index and every length is checked before it is used. */
#include "sampler.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { G_START = 0, G_END = 1, G_LA = 2, G_LB = 3, G_START_C = 4, G_VIB_PITCH = 6, G_FC = 8, G_END_C = 12, G_PAN = 17, G_VIB_DELAY = 23, G_VIB_HZ = 24,
       G_ATT = 34, G_HOLD = 35, G_DEC = 36, G_SUS = 37, G_REL = 38, G_INST = 41, G_KEYS = 43, G_VELS = 44, G_LA_C = 45, G_KEY = 46, G_VEL = 47, G_GAIN = 48,
       G_LB_C = 50, G_COARSE = 51, G_FINE = 52, G_SAMPLE = 53, G_MODES = 54, G_SCALE = 56, G_ROOT = 58, NGEN = 61,
       MOST_ZONES = 1024, UNROLL = 1024, TAIL = 4 };
typedef struct { const uint8_t *d; uint32_t n; } Rec;                       /* a list of records of one size */
typedef struct { uint8_t *all; Rec phdr, pbag, pgen, inst, ibag, igen, shdr; uint32_t smpl, points; } Font;
typedef struct { int16_t v[NGEN]; uint64_t set; } Gens;

static unsigned u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | (uint32_t)u16(p + 2) << 16; }
static int has(const Gens *g, int k) { return g->set >> k & 1; }

static int font_open(FILE *f, Font *o) {
    uint8_t h[12]; memset(o, 0, sizeof *o);
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "sfbk", 4)) return 0;
    fseek(f, 0, SEEK_END); const long size = ftell(f); long at = 12; uint32_t plen = 0;
    while (at + 12 <= size) {
        if (fseek(f, at, SEEK_SET) || fread(h, 1, 12, f) != 12) break;
        const uint32_t n = u32(h + 4); if (memcmp(h, "LIST", 4) || n < 4 || (uint64_t)at + 8 + n > (uint64_t)size) break;
        if (!memcmp(h + 8, "sdta", 4)) {
            uint8_t c[8]; long q = at + 12; const long end = at + 8 + (long)n;
            while (q + 8 <= end && !fseek(f, q, SEEK_SET) && fread(c, 1, 8, f) == 8) {
                const uint32_t m = u32(c + 4); if ((uint64_t)q + 8 + m > (uint64_t)end) break;
                if (!memcmp(c, "smpl", 4)) { o->smpl = (uint32_t)(q + 8); o->points = m / 2; }
                q += 8 + (long)m + (m & 1);
            }
        } else if (!memcmp(h + 8, "pdta", 4) && !o->all && n < 1u << 26) {
            plen = n - 4; o->all = malloc(plen ? plen : 1);
            if (!o->all || fread(o->all, 1, plen, f) != plen) break;
        }
        at += 8 + (long)n + (n & 1);
    }
    static const struct { char id[5]; uint8_t size; size_t to; } L[] = { { "phdr", 38, offsetof(Font, phdr) }, { "pbag", 4, offsetof(Font, pbag) }, { "pgen", 4, offsetof(Font, pgen) },
        { "inst", 22, offsetof(Font, inst) }, { "ibag", 4, offsetof(Font, ibag) }, { "igen", 4, offsetof(Font, igen) }, { "shdr", 46, offsetof(Font, shdr) } };
    for (uint32_t q = 0; o->all && q + 8 <= plen; ) {
        const uint32_t m = u32(o->all + q + 4); if (m > plen - q - 8) break;
        for (size_t i = 0; i < sizeof L / sizeof *L; i++) if (!memcmp(o->all + q, L[i].id, 4)) *(Rec *)((char *)o + L[i].to) = (Rec){ o->all + q + 8, m / L[i].size };
        q += 8 + m + (m & 1);
    }
    if (o->all && o->smpl && o->phdr.n > 1 && o->pbag.n > 1 && o->inst.n > 1 && o->ibag.n > 1 && o->shdr.n > 1) return 1;
    free(o->all); o->all = NULL; return 0;
}
/* the settings of zone b on top of those in g */
static void gens(const Rec *bag, const Rec *gen, uint32_t b, Gens *g) {
    if (b + 1 >= bag->n) return;
    const uint32_t a = u16(bag->d + 4 * b), e = u16(bag->d + 4 * (b + 1));
    for (uint32_t i = a; i < e && i < gen->n; i++) { const unsigned k = u16(gen->d + 4 * i); if (k < NGEN) { g->v[k] = (int16_t)u16(gen->d + 4 * i + 2); g->set |= 1ull << k; } }
}
static void range(const Gens *g, int k, int *lo, int *hi) {
    if (!has(g, k)) return;
    const int a = (uint16_t)g->v[k] & 255, b = (uint16_t)g->v[k] >> 8; if (a > *lo) *lo = a; if (b < *hi) *hi = b;
}
static double secs(double tc) { return tc <= -12000 ? 0 : pow(2, tc / 1200); }
static uint8_t knob(double s) { const double v = s <= .0011 ? 0 : 127 * log(s / .001) / log(4000); return (uint8_t)(v > 127 ? 127 : v < 0 ? 0 : v + .5); }      /* smp_time, the other way round */

/* one zone: instrument settings i, preset settings p on top of them (they add up) */
static int zone_of(const Font *o, const Gens *i, const Gens *p, SmpZone *z, int *rate) {
    int lo = 0, hi = 127, vlo = 1, vhi = 127; const unsigned id = (uint16_t)i->v[G_SAMPLE];
    range(i, G_KEYS, &lo, &hi); range(p, G_KEYS, &lo, &hi); range(i, G_VELS, &vlo, &vhi); range(p, G_VELS, &vlo, &vhi);
    if (!has(i, G_SAMPLE) || id + 1 >= o->shdr.n || lo > hi || vlo > vhi) return 0;
    const uint8_t *s = o->shdr.d + 46 * id; const int type = (int)u16(s + 44);
    if (type & 0x8000 || type & 0x10) return 0;                             /* in a synthesizer's ROM; compressed (SF3) */
    #define SUM(K, D) ((has(i, K) ? i->v[K] : (D)) + (has(p, K) ? p->v[K] : 0))
    const int64_t a = (int64_t)u32(s + 20) + i->v[G_START] + 32768ll * i->v[G_START_C], b = (int64_t)u32(s + 24) + i->v[G_END] + 32768ll * i->v[G_END_C];
    const int64_t la = (int64_t)u32(s + 28) + i->v[G_LA] + 32768ll * i->v[G_LA_C], lb = (int64_t)u32(s + 32) + i->v[G_LB] + 32768ll * i->v[G_LB_C];
    const uint32_t r = u32(s + 36);
    if (a < 0 || b <= a + 8 || b > o->points || r < 400 || r > 192000) return 0;
    memset(z, 0, sizeof *z);
    z->lo = (uint8_t)lo; z->hi = (uint8_t)hi; z->vlo = (uint8_t)vlo; z->vhi = (uint8_t)vhi;
    const int root = has(i, G_ROOT) && i->v[G_ROOT] >= 0 && i->v[G_ROOT] < 128 ? i->v[G_ROOT] : s[40] < 128 ? s[40] : 60, scale = SUM(G_SCALE, 100);
    z->root = (uint8_t)root; z->fixed = scale < 50; z->src = (uint32_t)a; z->size = (uint32_t)(b - a); *rate = (int)r;
    z->tune = (float)(SUM(G_COARSE, 0) + (SUM(G_FINE, 0) + (int8_t)s[41]) / 100.0);
    if (z->fixed) z->tune += (float)(((has(i, G_KEY) ? i->v[G_KEY] : lo) - root) * scale / 100.0);
    const int mode = i->v[G_MODES] & 3, loops = (mode == 1 || mode == 3) && la >= a && lb > la + 1 && lb <= b;
    if (loops) { z->sla = (uint32_t)(la - a); z->slb = (uint32_t)(lb - a); } else z->once = 1;
    const double dB = SUM(G_GAIN, 0) * .04;                                 /* in practice fonts mean 0.4 of what they write, as their first players did */
    z->gain = (float)-(dB < 0 ? 0 : dB > 96 ? 96 : dB);
    const int pan = SUM(G_PAN, 0); z->pan = (int8_t)(pan < -500 ? -63 : pan > 500 ? 63 : pan * 63 / 500);
    const double sus = SUM(G_SUS, 0) / 10.0; double dec = secs(SUM(G_DEC, -12000)) * .5;
    if (sus > .1) dec += secs(SUM(G_HOLD, -12000));
    z->own_env = 1; z->env[0] = knob(secs(SUM(G_ATT, -12000))); z->env[1] = knob(dec); z->env[2] = (uint8_t)(sus <= 0 ? 127 : sus > 96 ? 0 : 127 * pow(10, -sus / 40) + .5);
    z->env[3] = knob(secs(SUM(G_REL, -12000)) * .45); if (z->env[3] < 30) z->env[3] = 30;      /* 7 ms: a wave cut in the middle clicks */
    return 1;
}
static void text_of(char *o, size_t n, const uint8_t *s) {                  /* 20 bytes, maybe without an end */
    size_t k = 0; for (int i = 0; i < 20 && s[i] && k + 1 < n; i++) o[k++] = s[i] < 32 || s[i] > 126 || s[i] == '|' ? ' ' : (char)s[i];
    while (k && o[k - 1] == ' ') k--; o[k] = 0;
}
static int preset(const Font *o, uint32_t ph, const char *file, SmpInst *in) {
    const uint8_t *h = o->phdr.d + 38 * ph; const unsigned b0 = u16(h + 24), b1 = u16(h + 38 + 24), bank = u16(h + 22); char nm[24], font[40];
    Gens pg = { { 0 }, 0 }; memset(in, 0, sizeof *in); smp_usual(in->p);
    SmpZone *zs = NULL; int nz = 0, *rates = NULL, mid = -1, far = 999; Gens midi = { { 0 }, 0 }, midp = midi;
    for (unsigned b = b0; b < b1 && b + 1 < o->pbag.n; b++) {
        Gens p = pg; gens(&o->pbag, &o->pgen, b, &p);
        if (!has(&p, G_INST)) { if (b == b0) pg = p; continue; }
        const unsigned ins = (uint16_t)p.v[G_INST]; if (ins + 1 >= o->inst.n) continue;
        const unsigned c0 = u16(o->inst.d + 22 * ins + 20), c1 = u16(o->inst.d + 22 * (ins + 1) + 20); Gens ig = { { 0 }, 0 };
        for (unsigned c = c0; c < c1 && c + 1 < o->ibag.n && nz < MOST_ZONES; c++) {
            Gens i = ig; gens(&o->ibag, &o->igen, c, &i);
            if (!has(&i, G_SAMPLE)) { if (c == c0) ig = i; continue; }
            SmpZone z; int r; if (!zone_of(o, &i, &p, &z, &r)) continue;
            if (!(nz & 31)) { SmpZone *q = realloc(zs, (size_t)(nz + 32) * sizeof *q); if (!q) break; zs = q; int *w = realloc(rates, (size_t)(nz + 32) * sizeof *w); if (!w) break; rates = w; }
            const int d = z.lo > 60 ? z.lo - 60 : z.hi < 60 ? 60 - z.hi : 0; if (d < far) { far = d; mid = nz; midi = i; midp = p; }
            rates[nz] = r; zs[nz++] = z;
        }
    }
    if (!nz) { free(zs); free(rates); return 0; }
    text_of(nm, sizeof nm, h); snprintf(font, sizeof font, "%.38s", file); char *dot = strrchr(font, '.'); if (dot) *dot = 0;
    for (char *c = font; *c; c++) if (*c == '|' || *c == '\n') *c = ' ';
    snprintf(in->name, sizeof in->name, "%s / %s", nm[0] ? nm : "PRESET", font);
    snprintf(in->info, sizeof in->info, "%s, bank %u, program %u", file, bank, u16(h + 20));
    snprintf(in->file, sizeof in->file, "%s", file);
    in->from = SMP_SF2; in->drums = bank == 128; in->smpl = o->smpl; in->ch = 1; in->rate = rates[mid]; in->nz = nz; in->z = zs;
    int loop = 0;
    for (int i = 0; i < nz; i++) { zs[i].tune += 12 * log2f((float)rates[i] / (float)in->rate); loop |= !zs[i].once; }
    free(rates);
    const int home = in->drums ? 36 : 60, lo = zs[mid].lo, hi = zs[mid].hi; in->home = (uint8_t)(home >= lo && home <= hi ? home : in->drums ? lo : home < lo ? lo : hi); if (in->home < 21) in->home = 21; if (in->home > 108) in->home = 108;
    if (loop) in->p[SMP_LOOP] = 63;                                         /* FORWARD */
    for (int i = 0; i < 4; i++) in->p[P_ATK + i] = zs[mid].env[i];
    const Gens *i = &midi, *p = &midp; const double fc = 8.176 * pow(2, SUM(G_FC, 13500) / 1200.0);
    if (fc < 16000) { const double v = 127 * log(fc / 30) / log(600); in->p[SMP_CUTOFF] = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); }
    const double vib = abs(SUM(G_VIB_PITCH, 0));
    if (vib >= 3) {                                                         /* cents up and down; the SAMPLER's LFO: amount squared, an octave at the most */
        const double hz = 8.176 * pow(2, SUM(G_VIB_HZ, 0) / 1200.0), a = 127 * sqrt(vib / 1200), r = 127 * log(hz / .05) / log(400);
        in->p[P_LFO_AMT] = (uint8_t)(a > 127 ? 127 : a); in->p[P_LFO_RATE] = (uint8_t)(r < 0 ? 0 : r > 127 ? 127 : r); in->p[SMP_FADE] = knob(secs(SUM(G_VIB_DELAY, -12000)) * 2);
    }
    return 1;
}
int sf2_open(const char *path, const char *file, int (*add)(const SmpInst *)) {
    FILE *f = fopen(path, "rb"); Font o; int n = 0; if (!f) return -1;
    const int ok = font_open(f, &o); fclose(f); if (!ok) return -1;
    for (int drums = 0; drums < 2; drums++) for (uint32_t i = 0; i + 1 < o.phdr.n; i++) {             /* the kits last */
        SmpInst in; if ((u16(o.phdr.d + 38 * i + 22) == 128) != drums || !preset(&o, i, file, &in)) continue;
        if (add(&in)) n++; else free(in.z);
    }
    free(o.all); return n;
}
/* Short loops are written out until they last a thousand samples: a chip's wave is often 32 samples long, and every turn
 * costs the player time. Recordings several zones share are kept once. */
int16_t *sf2_read(const char *path, SmpInst *in, uint32_t *frames) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    uint64_t total = 0; int ok = 1;
    for (int i = 0; i < in->nz; i++) {
        SmpZone *z = &in->z[i]; int j = 0;
        while (j < i && !(in->z[j].src == z->src && in->z[j].size == z->size && in->z[j].sla == z->sla && in->z[j].slb == z->slb)) j++;
        if (j < i) { z->at = in->z[j].at; z->frames = in->z[j].frames; z->loopa = in->z[j].loopa; z->loopb = in->z[j].loopb; continue; }
        const uint32_t span = z->slb - z->sla; uint32_t turns = span ? (UNROLL + span - 1) / span : 0;
        z->at = (uint32_t)total; z->loopa = z->sla; z->loopb = span ? z->sla + turns * span : 0; z->frames = span ? z->loopb + TAIL : z->size < 64 ? 64 : z->size;
        total += z->frames; if (total > 1u << 27) { ok = 0; break; }
    }
    int16_t *pcm = ok && total ? calloc((size_t)total, 2) : NULL;
    for (int i = 0; pcm && i < in->nz; i++) {
        const SmpZone *z = &in->z[i]; int j = 0; while (j < i && in->z[j].at != z->at) j++;
        if (j < i) continue;
        int16_t *d = pcm + z->at; const uint32_t n = z->loopb ? z->slb : z->size, span = z->slb - z->sla;
        if (fseek(f, (long)in->smpl + 2 * (long)z->src, SEEK_SET) || fread(d, 2, n, f) != n) { free(pcm); pcm = NULL; break; }
        #if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        for (uint32_t k = 0; k < n; k++) d[k] = (int16_t)u16((uint8_t *)(d + k));
        #endif
        if (z->loopb) for (uint32_t k = z->slb; k < z->frames; k++) d[k] = d[k - span];
    }
    fclose(f); *frames = (uint32_t)total; return pcm;
}
