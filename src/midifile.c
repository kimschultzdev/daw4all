/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* midifile.c -- standard MIDI files (.mid), main thread only.
 *
 * EXPORT: type 1, 96 ticks per beat (the song's own grid, so nothing is
 * rounded). Track 1 holds the song name, tempo, 4/4 and the key. Then one
 * track per channel that has MIDI clips, named after the channel. Notes are
 * written as they sound: swing applied, cut at the clip end, linked clips
 * included. Drum kits go out on MIDI channel 10 (General MIDI drums, which is
 * also what sample4all's kits play); the others get 1, 2, 3 ... skipping 10.
 * Audio clips and GEN channels that were never PRINTed have no notes to write.
 *
 * IMPORT: type 0 or 1, any resolution. Each MIDI track (and each MIDI
 * channel inside it) becomes a new daw4all channel, named after the track;
 * channel 10 gets the CLUB KIT. Notes are cut into clips at bar lines: a clip
 * holds at most 16 bars and 192 notes, and an empty bar starts a new clip.
 * The file's tempo is used when the song has no clips yet. */
#include "daw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

/* ---- writing ----------------------------------------------------------------------- */
typedef struct { uint8_t *p; size_t n, cap; int err; } Buf;
static void put(Buf *b, const void *d, size_t n) {
    if (b->err) return;
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 4096;
        while (c < b->n + n) c *= 2;
        uint8_t *q = realloc(b->p, c);
        if (!q) { b->err = 1; return; }
        b->p = q; b->cap = c;
    }
    memcpy(b->p + b->n, d, n); b->n += n;
}
static void put1(Buf *b, int v) { uint8_t c = (uint8_t)v; put(b, &c, 1); }
static void put_vlq(Buf *b, uint32_t v) {
    uint8_t t[5]; int n = 0;
    t[n++] = v & 127;
    while ((v >>= 7)) t[n++] = (uint8_t)(128 | (v & 127));
    while (n) put1(b, t[--n]);
}
static void put_be(Buf *b, uint32_t v, int bytes) { while (bytes--) put1(b, (int)(v >> (8 * bytes)) & 255); }
static void put_meta(Buf *b, int type, const void *d, int n) { put_vlq(b, 0); put1(b, 0xFF); put1(b, type); put_vlq(b, (uint32_t)n); put(b, d, (size_t)n); }
static void put_track(Buf *file, const Buf *tr) {
    put(file, "MTrk", 4); put_be(file, (uint32_t)tr->n, 4); put(file, tr->p, tr->n);
}

typedef struct { int32_t t; uint8_t st, d1, d2; } Ev;
static int ev_cmp(const void *a, const void *b) {
    const Ev *x = a, *y = b;
    if (x->t != y->t) return x->t < y->t ? -1 : 1;
    return (int)((x->st & 0xF0) == 0x90) - (int)((y->st & 0xF0) == 0x90);   /* offs before ons */
}

/* key signature: sharps (+) / flats (-) of each major key, C = 0 */
static const int8_t KEY_SF[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };

int midi_file_export(const char *path, char *msg, int n) {
    Buf file = { 0 }, tr = { 0 };
    int ntracks = 1, written = 0, gen_only = 0;
    Ev *ev = malloc(sizeof(Ev) * MAX_NOTES * 2 * 32);
    int evcap = MAX_NOTES * 2 * 32;
    if (!ev) { snprintf(msg, n, "Out of memory"); return -1; }
    for (int t = 0; t < g_song.track_count; t++) {
        int has = 0;
        for (int i = 0; i < g_song.clip_top; i++) if (g_song.clip[i].used && g_song.clip[i].track == t && (g_song.clip[i].kind == CLIP_MIDI || g_song.clip[i].frozen) && g_song.clip[i].nnotes) has = 1;
        if (has) ntracks++;
        else if (g_song.tr[t].gen) gen_only++;
    }
    /* header */
    put(&file, "MThd", 4); put_be(&file, 6, 4); put_be(&file, 1, 2); put_be(&file, (uint32_t)ntracks, 2); put_be(&file, TPB, 2);
    /* track 1: name, 4/4, tempo, key */
    put_meta(&tr, 0x03, g_song.name, (int)strlen(g_song.name));
    static const uint8_t ts[4] = { 4, 2, 24, 8 };
    put_meta(&tr, 0x58, ts, 4);
    uint32_t us = (uint32_t)lround(60000000.0 / (g_song.bpm > 0 ? g_song.bpm : 120));
    uint8_t tempo[3] = { (uint8_t)(us >> 16), (uint8_t)(us >> 8), (uint8_t)us };
    put_meta(&tr, 0x51, tempo, 3);
    int k = g_song.key % 12;
    uint8_t ks[2] = { (uint8_t)(int8_t)(g_song.scale ? KEY_SF[k] : KEY_SF[(k + 3) % 12]), (uint8_t)(g_song.scale ? 0 : 1) };
    put_meta(&tr, 0x59, ks, 2);
    put_vlq(&tr, 0); put1(&tr, 0xFF); put1(&tr, 0x2F); put1(&tr, 0);
    put_track(&file, &tr);
    /* one track per channel with notes */
    int next_ch = 0;
    for (int t = 0; t < g_song.track_count; t++) {
        const Track *trk = &g_song.tr[t];
        int ne = 0, sw = swing_pct(&g_song, t);
        int ch = track_kit(trk) ? 9 : -1;
        for (int i = 0; i < g_song.clip_top; i++) {
            const Clip *c = &g_song.clip[i];
            if (!c->used || c->muted || c->track != t || (c->kind != CLIP_MIDI && !c->frozen)) continue;
            for (int j = 0; j < c->nnotes; j++) {
                const Note *no = &c->notes[j];
                if (!clip_in_window(c, no->t) || !note_fires(c, no, 0)) continue;
                NoteRun r = note_run(c, no);
                if (ne + 2 * r.count > evcap) {
                    Ev *q = realloc(ev, sizeof(Ev) * evcap * 2);
                    if (!q) { free(ev); free(file.p); free(tr.p); snprintf(msg, n, "Out of memory"); return -1; }
                    ev = q; evcap *= 2;
                }
                for (int hit = 0; hit < r.count; hit++) {
                    double on = swing_warp((double)c->start + note_edge(r, hit), sw);
                    double off = swing_warp((double)c->start + note_edge(r, hit + 1), sw);
                    if (no->slide && hit + 1 == r.count) off = note_slide_off(c, j, 0, c->start, sw, on, off);
                    int32_t ton = (int32_t)lround(on), toff = (int32_t)lround(off);
                    if (toff <= ton) toff = ton + 1;
                    ev[ne++] = (Ev){ ton, 0x90, no->pitch & 127, (uint8_t)(r.vel ? r.vel : 1) };
                    ev[ne++] = (Ev){ toff, 0x80, no->pitch & 127, 64 };
                }
            }
        }
        if (!ne) continue;
        if (ch < 0) { ch = next_ch++ % 15; if (ch >= 9) ch++; }   /* 1..16 without 10 */
        qsort(ev, (size_t)ne, sizeof(Ev), ev_cmp);
        tr.n = 0;
        put_meta(&tr, 0x03, trk->name, (int)strnlen(trk->name, sizeof trk->name));
        int32_t last = 0;
        for (int i = 0; i < ne; i++) {
            put_vlq(&tr, (uint32_t)(ev[i].t - last)); last = ev[i].t;
            put1(&tr, ev[i].st | ch); put1(&tr, ev[i].d1); put1(&tr, ev[i].d2);
        }
        put_vlq(&tr, 0); put1(&tr, 0xFF); put1(&tr, 0x2F); put1(&tr, 0);
        put_track(&file, &tr);
        written++;
    }
    free(ev); free(tr.p);
    if (file.err) { free(file.p); snprintf(msg, n, "Out of memory"); return -1; }
    if (!written) { free(file.p); snprintf(msg, n, gen_only ? "No notes yet: PRINT the GEN channels first (Y on GEN)" : "No MIDI notes to export"); return 0; }
    /* Muted or conditional-only channels may have produced no events. */
    file.p[10] = (uint8_t)((written + 1) >> 8);
    file.p[11] = (uint8_t)(written + 1);
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(file.p, 1, file.n, f) == file.n;
    if (f && fclose(f) != 0) ok = 0;
    free(file.p);
    if (!ok) { snprintf(msg, n, "Could not write the MIDI file"); return -1; }
    const char *base = strrchr(path, '/');
    snprintf(msg, n, "MIDI file: %d channel%s -> renders/%s%s", written, written == 1 ? "" : "s", base ? base + 1 : path,
             gen_only ? "  (GEN channels: PRINT them first)" : "");
    return written;
}

/* ---- reading ----------------------------------------------------------------------- */
typedef struct { int32_t t, len; uint8_t pitch, vel; } INote;
typedef struct {
    int trk, ch;
    char name[32];
    INote *v; int n, cap;
    int32_t open_t[128][4]; uint8_t open_v[128][4]; uint8_t nopen[128];   /* note-ons waiting for their off */
} Group;
#define MAX_GROUPS 64

static uint32_t rd_be(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }
static int rd_vlq(const uint8_t *p, const uint8_t *end, uint32_t *v, const uint8_t **next) {
    uint32_t x = 0;
    for (int i = 0; i < 4 && p < end; i++) {
        uint8_t c = *p++;
        x = x << 7 | (c & 127);
        if (!(c & 128)) { *v = x; *next = p; return 1; }
    }
    return 0;
}
static int add_note(Group *g, int32_t t, int32_t len, int pitch, int vel) {
    if (g->n == g->cap) {
        int c = g->cap ? g->cap * 2 : 256;
        INote *q = realloc(g->v, sizeof(INote) * c);
        if (!q) return 0;
        g->v = q; g->cap = c;
    }
    g->v[g->n++] = (INote){ t, len, (uint8_t)pitch, (uint8_t)vel };
    return 1;
}
static void close_note(Group *g, int pitch, int32_t t) {
    if (!g->nopen[pitch]) return;
    int32_t t0 = g->open_t[pitch][0]; uint8_t v = g->open_v[pitch][0];
    memmove(g->open_t[pitch], g->open_t[pitch] + 1, sizeof(int32_t) * 3);
    memmove(g->open_v[pitch], g->open_v[pitch] + 1, 3);
    g->nopen[pitch]--;
    add_note(g, t0, t - t0 > 0 ? t - t0 : 1, pitch, v);
}
static int inote_cmp(const void *a, const void *b) {
    const INote *x = a, *y = b;
    return x->t != y->t ? (x->t < y->t ? -1 : 1) : (int)x->pitch - (int)y->pitch;
}
static int group_cmp(const void *a, const void *b) {
    const Group *x = *(Group *const *)a, *y = *(Group *const *)b;
    return x->trk != y->trk ? x->trk - y->trk : x->ch - y->ch;
}

int midi_file_import(const char *path, int32_t at, char *msg, int n) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(msg, n, "Cannot open the file"); return -1; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz < 14 || sz > 8 << 20) { fclose(f); snprintf(msg, n, "Not a MIDI file (or too big)"); return -1; }
    uint8_t *d = malloc((size_t)sz);
    if (!d || fread(d, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(d); snprintf(msg, n, "Cannot read the file"); return -1; }
    fclose(f);
    const uint8_t *end = d + sz;
    if (memcmp(d, "MThd", 4) || rd_be(d + 4, 4) < 6) { free(d); snprintf(msg, n, "Not a MIDI file"); return -1; }
    int fmt = (int)rd_be(d + 8, 2), div = (int)rd_be(d + 12, 2);
    if (div & 0x8000 || div == 0) { free(d); snprintf(msg, n, "SMPTE-timed MIDI files are not supported"); return -1; }
    Group *gs = calloc(MAX_GROUPS, sizeof(Group));
    if (!gs) { free(d); snprintf(msg, n, "Out of memory"); return -1; }
    int ng = 0, trk = 0, dropped_groups = 0;
    double bpm = 0;
    const uint8_t *p = d + 8 + rd_be(d + 4, 4);
    while (p + 8 <= end) {
        uint32_t len = rd_be(p + 4, 4);
        const uint8_t *q = p + 8, *te = q + len;
        if (te > end) te = end;
        if (memcmp(p, "MTrk", 4)) { p = te; continue; }
        char tname[32] = "";
        int first_group = ng;
        uint32_t tick = 0; uint8_t rs = 0;
        while (q < te) {
            uint32_t dt;
            if (!rd_vlq(q, te, &dt, &q)) break;
            tick += dt;
            if (q >= te) break;
            uint8_t st = *q;
            if (st & 0x80) q++; else if (rs) st = rs; else break;
            if (st == 0xFF) {
                if (q >= te) break;
                uint8_t type = *q++; uint32_t ml;
                if (!rd_vlq(q, te, &ml, &q) || q + ml > te) break;
                if (type == 0x51 && ml == 3 && bpm == 0) { uint32_t us = rd_be(q, 3); if (us) bpm = 60000000.0 / us; }
                if (type == 0x03 && !tname[0]) { int l = ml < sizeof tname - 1 ? (int)ml : (int)sizeof tname - 1; memcpy(tname, q, (size_t)l); tname[l] = 0; }
                if (type == 0x2F) { q = te; break; }
                q += ml; rs = 0; continue;
            }
            if (st == 0xF0 || st == 0xF7) { uint32_t ml; if (!rd_vlq(q, te, &ml, &q)) break; q += ml; rs = 0; continue; }
            if (st >= 0xF0) { rs = 0; continue; }          /* other system messages have no place in a file */
            rs = st;
            int typ = st & 0xF0, ch = st & 15, need = typ == 0xC0 || typ == 0xD0 ? 1 : 2;
            if (q + need > te) break;
            int d1 = q[0] & 127, d2 = need > 1 ? q[1] & 127 : 0;
            q += need;
            if (typ != 0x90 && typ != 0x80) continue;
            /* the group for this track + channel */
            Group *g = NULL;
            for (int i = first_group; i < ng; i++) if (gs[i].ch == ch) g = &gs[i];
            if (!g) {
                if (ng == MAX_GROUPS) { dropped_groups++; continue; }
                g = &gs[ng++]; g->trk = trk; g->ch = ch;
            }
            int32_t t = (int32_t)llround((double)tick * TPB / div);
            if (typ == 0x90 && d2 > 0) {
                if (g->nopen[d1] == 4) close_note(g, d1, t);   /* a fifth stacked note-on: close the oldest */
                g->open_t[d1][g->nopen[d1]] = t; g->open_v[d1][g->nopen[d1]] = (uint8_t)d2; g->nopen[d1]++;
            } else close_note(g, d1, t);
        }
        /* notes never turned off end where the track ends */
        int32_t tend = (int32_t)llround((double)tick * TPB / div);
        for (int i = first_group; i < ng; i++) {
            for (int k = 0; k < 128; k++) while (gs[i].nopen[k]) close_note(&gs[i], k, tend);
            snprintf(gs[i].name, sizeof gs[i].name, "%s", tname);
        }
        trk++;
        p = te;
    }
    free(d);
    (void)fmt;
    /* tracks + channels in file order */
    Group *order[MAX_GROUPS]; int no = 0;
    for (int i = 0; i < ng; i++) if (gs[i].n) order[no++] = &gs[i];
    qsort(order, (size_t)no, sizeof order[0], group_cmp);
    if (!no) { for (int i = 0; i < ng; i++) free(gs[i].v); free(gs); snprintf(msg, n, "No notes in this MIDI file"); return 0; }

    undo_push(0);
    int song_empty = song_end() == 0, added = 0, clips = 0, lost_notes = 0, lost_ch = 0, full = 0;
    for (int gi = 0; gi < no && !full; gi++) {
        Group *g = order[gi];
        qsort(g->v, (size_t)g->n, sizeof(INote), inote_cmp);
        int t = song_add_track();
        if (t < 0) { lost_ch = no - gi; break; }
        added++;
        song_lock();
        Track *tr = &g_song.tr[t];
        if (g->ch == 9) track_set_engine(t, ENG_SA, 0);   /* General MIDI drums: CLUB KIT */
        char nm[sizeof tr->name];
        int l = 0;
        for (const char *s = g->name; *s && l < (int)sizeof nm - 1; s++) if ((unsigned char)*s >= 32 && (unsigned char)*s < 127) nm[l++] = (char)toupper((unsigned char)*s);
        while (l && nm[l - 1] == ' ') l--;
        nm[l] = 0;
        if (l) snprintf(tr->name, sizeof tr->name, "%s", nm);
        else snprintf(tr->name, sizeof tr->name, g->ch == 9 ? "DRUMS %d" : "MIDI %d", t + 1);
        /* cut into clips at bar lines */
        int i = 0;
        while (i < g->n) {
            int32_t s0 = at + g->v[i].t;
            int32_t bar0 = s0 / BAR_TICKS, cstart = bar0 * BAR_TICKS, maxend = cstart + MAX_CLIP_BARS * BAR_TICKS;
            int32_t end_bar = bar0 + 1;
            int j = i;
            while (j < g->n && j - i < MAX_NOTES) {
                int32_t nt = at + g->v[j].t;
                if (nt >= maxend) break;
                int32_t nb = nt / BAR_TICKS;
                if (nb > end_bar) break;                  /* a whole empty bar: the next clip */
                if (nb + 1 > end_bar) end_bar = nb + 1;
                j++;
            }
            if (j - i == MAX_NOTES && j < g->n && (at + g->v[j].t) / BAR_TICKS == (at + g->v[j - 1].t) / BAR_TICKS) {
                int32_t b = (at + g->v[j].t) / BAR_TICKS;
                if (b > bar0) {                           /* end before the crowded bar; it starts the next clip */
                    while (j > i && (at + g->v[j - 1].t) / BAR_TICKS == b) j--;
                    end_bar = b;
                } else {                                  /* one bar with more than 192 notes: keep 192 */
                    int k = j;
                    while (k < g->n && (at + g->v[k].t) / BAR_TICKS == b) k++;
                    lost_notes += k - j;
                    int32_t len = BAR_TICKS;
                    int ci = clip_alloc(t, cstart, len, CLIP_MIDI);
                    if (ci < 0) { full = 1; break; }
                    Clip *c = &g_song.clip[ci];
                    for (int m = i; m < j; m++) {
                        int32_t nt = at + g->v[m].t - cstart, nl = g->v[m].len;
                        if (nt + nl > len) nl = len - nt;
                        c->notes[c->nnotes++] = (Note){ (uint16_t)nt, (uint16_t)(nl < 1 ? 1 : nl), g->v[m].pitch, g->v[m].vel };
                    }
                    song_sort_notes(c); clips++;
                    i = k;
                    continue;
                }
            }
            /* let the last notes ring to their end, up to the next clip and 16 bars */
            int32_t tail = 0;
            for (int m = i; m < j; m++) { int32_t e = at + g->v[m].t + g->v[m].len; if (e > tail) tail = e; }
            int32_t cap = bar0 + MAX_CLIP_BARS, tail_bar = (tail + BAR_TICKS - 1) / BAR_TICKS;
            if (j < g->n && (at + g->v[j].t) / BAR_TICKS < cap) cap = (at + g->v[j].t) / BAR_TICKS;
            if (tail_bar > cap) tail_bar = cap;
            if (tail_bar > end_bar) end_bar = tail_bar;
            int32_t len = (end_bar - bar0) * BAR_TICKS;
            int ci = clip_alloc(t, cstart, len, CLIP_MIDI);
            if (ci < 0) { full = 1; break; }
            Clip *c = &g_song.clip[ci];
            for (int m = i; m < j; m++) {
                int32_t nt = at + g->v[m].t - cstart, nl = g->v[m].len;
                if (nt + nl > len) nl = len - nt;
                if (nl > 65535) nl = 65535;
                c->notes[c->nnotes++] = (Note){ (uint16_t)nt, (uint16_t)(nl < 1 ? 1 : nl), g->v[m].pitch, g->v[m].vel };
            }
            song_sort_notes(c); clips++;
            i = j;
        }
        song_unlock();
    }
    if (song_empty && bpm >= 20 && bpm <= 300 && !link_enabled()) {
        song_lock(); g_song.bpm = (float)(fabs(bpm - lround(bpm)) < 0.01 ? (double)lround(bpm) : bpm); song_unlock();
        cmd_send((Cmd){ CMD_TEMPO, 0, 0, 0, g_song.bpm });
        atomic_store(&g_play.bpm_x100, (int)lround(g_song.bpm * 100));
    }
    for (int i = 0; i < ng; i++) free(gs[i].v);
    free(gs);
    int m = snprintf(msg, n, "MIDI file: %d channel%s, %d clip%s", added, added == 1 ? "" : "s", clips, clips == 1 ? "" : "s");
    if (song_empty && bpm >= 20 && bpm <= 300 && m < n) m += snprintf(msg + m, n - m, ", %.0f BPM", g_song.bpm);
    if ((lost_ch || dropped_groups) && m < n) m += snprintf(msg + m, n - m, "  (no room for %d part%s: 16 channels max)", lost_ch + dropped_groups, lost_ch + dropped_groups == 1 ? "" : "s");
    if (full && m < n) m += snprintf(msg + m, n - m, "  (clip pool full: the rest was left out)");
    if (lost_notes && m < n) snprintf(msg + m, n - m, "  (%d notes over 192 in one bar left out)", lost_notes);
    return added;
}
