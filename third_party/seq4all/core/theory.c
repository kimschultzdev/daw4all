/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * theory: scales, chord qualities, progressions, harmonic functions, chord symbols and voicings.
 * Sources and reasoning: docs/RESEARCH.md (functional harmony after Riemann as taught by Almada and
 * Chediak, chord symbols after Chediak's cifragem and US lead-sheet practice, scale moods after
 * Temperley & Tan and Huron). */
#include "s4a.h"
#include "gfx.h"

/* ------------------------------------------------------------------ scales, bright -> dark --- */
const Scale SCALES[NSCALES] = {
    {"IONIAN (MAJOR)", "HAPPY", FACE_HAPPY, 7, {0, 2, 4, 5, 7, 9, 11}},
    {"LYDIAN", "DREAMY", FACE_DREAMY, 7, {0, 2, 4, 6, 7, 9, 11}},
    {"MIXOLYDIAN", "SUNNY", FACE_SUNNY, 7, {0, 2, 4, 5, 7, 9, 10}},
    {"MAJOR PENTATONIC", "CHEERFUL", FACE_CHEER, 5, {0, 2, 4, 7, 9}},
    {"LYDIAN DOMINANT", "MAGIC", FACE_MAGIC, 7, {0, 2, 4, 6, 7, 9, 10}},
    {"DORIAN", "SOULFUL", FACE_SOUL, 7, {0, 2, 3, 5, 7, 9, 10}},
    {"MINOR PENTATONIC", "GROOVY", FACE_GROOVY, 5, {0, 3, 5, 7, 10}},
    {"BLUES", "BLUE", FACE_BLUE, 6, {0, 3, 5, 6, 7, 10}},
    {"MELODIC MINOR", "BITTERSWEET", FACE_BITTER, 7, {0, 2, 3, 5, 7, 9, 11}},
    {"AEOLIAN (MINOR)", "SAD", FACE_SAD, 7, {0, 2, 3, 5, 7, 8, 10}},
    {"HARMONIC MINOR", "PASSIONATE", FACE_PASSION, 7, {0, 2, 3, 5, 7, 8, 11}},
    {"PHRYGIAN", "DARK", FACE_DARK, 7, {0, 1, 3, 5, 7, 8, 10}},
    {"PHRYGIAN DOMINANT", "SPICY", FACE_SPICY, 7, {0, 1, 4, 5, 7, 8, 10}},
    {"HUNGARIAN MINOR", "GOTHIC", FACE_GOTHIC, 7, {0, 2, 3, 6, 7, 8, 11}},
    {"HIRAJOSHI", "ZEN", FACE_ZEN, 5, {0, 2, 3, 7, 8}},
    {"LOCRIAN", "HAUNTED", FACE_HAUNT, 7, {0, 1, 3, 5, 6, 8, 10}},
    {"WHOLE TONE", "FLOATY", FACE_FLOATY, 6, {0, 2, 4, 6, 8, 10}},
    {"OCTATONIC (H-W)", "SUSPENSE", FACE_SUSPENSE, 8, {0, 1, 3, 4, 6, 7, 9, 10}},
    {"CHROMATIC", "EVERY NOTE", FACE_NEUTRAL, 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
};

/* ------------------------------------------------------------------ chord qualities --- */
#define F CH_FLAT
#define SHP CH_SHARP
const Quality QUAL[NQUAL] = {
    {"", "", "MAJOR", "HAPPY", FACE_HAPPY, 3, {0, 4, 7}},
    {"m", "m", "MINOR", "SAD", FACE_SAD, 3, {0, 3, 7}},
    {"dim", CH_DEG, "DIMINISHED", "NERVOUS", FACE_NERVOUS, 3, {0, 3, 6}},
    {"aug", "(" SHP "5)", "AUGMENTED", "WONDER", FACE_WONDER, 3, {0, 4, 8}},
    {"sus2", "2", "SUS 2", "OPEN", FACE_FLOATY, 3, {0, 2, 7}},
    {"sus4", "4", "SUS 4", "WAITING", FACE_WAIT, 3, {0, 5, 7}},
    {"5", "5", "POWER CHORD", "POWER", FACE_POWER, 2, {0, 7}},
    {"maj7", "7M", "MAJOR 7TH", "LOVELY", FACE_LOVE, 4, {0, 4, 7, 11}},
    {"m7", "m7", "MINOR 7TH", "MELLOW", FACE_COOL, 4, {0, 3, 7, 10}},
    {"7", "7", "DOMINANT 7TH", "PULLING", FACE_PASSION, 4, {0, 4, 7, 10}},
    {"m7" F "5", "m7(" F "5)", "HALF-DIMINISHED", "LONGING", FACE_BITTER, 4, {0, 3, 6, 10}},
    {"dim7", CH_DEG "7", "DIMINISHED 7TH", "THRILLER", FACE_SUSPENSE, 4, {0, 3, 6, 9}},
    {"m(maj7)", "m(7M)", "MINOR-MAJOR 7TH", "NOIR", FACE_GOTHIC, 4, {0, 3, 7, 11}},
    {"6", "6", "MAJOR 6TH", "VINTAGE", FACE_CHEER, 4, {0, 4, 7, 9}},
    {"m6", "m6", "MINOR 6TH", "MYSTERY", FACE_HAUNT, 4, {0, 3, 7, 9}},
    {"add9", "(9)", "ADD 9", "SPARKLY", FACE_WONDER, 4, {0, 4, 7, 14}},
    {"m(add9)", "m(9)", "MINOR ADD 9", "TENDER", FACE_BITTER, 4, {0, 3, 7, 14}},
    {"maj9", "7M(9)", "MAJOR 9TH", "SILKY", FACE_DREAMY, 5, {0, 4, 7, 11, 14}},
    {"m9", "m7(9)", "MINOR 9TH", "DEEP", FACE_SOUL, 5, {0, 3, 7, 10, 14}},
    {"9", "7(9)", "DOMINANT 9TH", "FUNKY", FACE_GROOVY, 5, {0, 4, 7, 10, 14}},
    {"7sus4", "7(4)", "7 SUS 4", "FLOATING", FACE_FLOATY, 4, {0, 5, 7, 10}},
    {"7" F "9", "7(" F "9)", "7 FLAT 9", "DRAMATIC", FACE_PASSION, 5, {0, 4, 7, 10, 13}},
    {"7" SHP "9", "7(" SHP "9)", "7 SHARP 9", "GRITTY", FACE_SPICY, 5, {0, 4, 7, 10, 15}},
    {"m11", "m7(11)", "MINOR 11TH", "SPACEY", FACE_ZEN, 6, {0, 3, 7, 10, 14, 17}},
    {"(4ths)", "(4as)", "QUARTAL", "MODERN", FACE_COOL, 4, {0, 5, 10, 15}},
    {"maj7" SHP "11", "7M(" SHP "11)", "MAJOR 7 SHARP 11", "MAGIC", FACE_MAGIC, 5, {0, 4, 7, 11, 18}},
    {"13", "7(13)", "DOMINANT 13TH", "SOULFUL", FACE_SOUL, 6, {0, 4, 7, 10, 14, 21}},
    {"6/9", "6(9)", "SIX NINE", "BOSSA", FACE_COOL, 5, {0, 4, 7, 9, 14}},
    {"7" F "13", "7(" F "13)", "7 FLAT 13", "STORMY", FACE_DARK, 5, {0, 4, 7, 10, 20}},
};

static int q_is_minor(int q)
{
    switch (q) {
    case Q_MIN: case Q_DIM: case Q_MIN7: case Q_HDIM: case Q_DIM7: case Q_MINMAJ7: case Q_MIN6: case Q_MADD9:
    case Q_MIN9: case Q_MIN11: return 1;
    default: return 0;
    }
}
static int q_is_dominant(int q)
{
    switch (q) {
    case Q_DOM7: case Q_DOM9: case Q_7B9: case Q_7S9: case Q_DOM13: case Q_DOM7B13: case Q_7SUS4: return 1;
    default: return 0;
    }
}

/* ------------------------------------------------------------------ progressions --- */
#define C1(r, q) {r, q, -1, 4}
#define C2(r, q) {r, q, -1, 2}
#define CB(r, q, b) {r, q, b, 4}
#define CB2(r, q, b) {r, q, b, 2}
#define CL(r, q, beats) {r, q, -1, beats}
const Progression PROGS[NPROG] = {
    {"SING-ALONG", "I-V-vi-IV", SC_IONIAN, 4, {C1(0, Q_MAJ), C1(7, Q_MAJ), C1(9, Q_MIN), C1(5, Q_MAJ)}},
    {"ANTHEM", "vi-IV-I-V", SC_IONIAN, 4, {C1(9, Q_MIN), C1(5, Q_MAJ), C1(0, Q_MAJ), C1(7, Q_MAJ)}},
    {"OLDIES", "I-vi-IV-V", SC_IONIAN, 4, {C1(0, Q_MAJ), C1(9, Q_MIN), C1(5, Q_MAJ), C1(7, Q_MAJ)}},
    {"JAZZ HOME", "ii7-V7-I7M", SC_IONIAN, 3, {C1(2, Q_MIN7), C1(7, Q_DOM7), CL(0, Q_MAJ7, 8)}},
    {"ROCK & ROLL", "I-IV-V-IV", SC_IONIAN, 4, {C1(0, Q_MAJ), C1(5, Q_MAJ), C1(7, Q_MAJ), C1(5, Q_MAJ)}},
    {"BLUES", "12-BAR BLUES", SC_MIXO, 12,
     {C1(0, Q_DOM7), C1(0, Q_DOM7), C1(0, Q_DOM7), C1(0, Q_DOM7), C1(5, Q_DOM7), C1(5, Q_DOM7), C1(0, Q_DOM7),
      C1(0, Q_DOM7), C1(7, Q_DOM7), C1(5, Q_DOM7), C1(0, Q_DOM7), C1(7, Q_DOM7)}},
    {"FLAMENCO", "i-bVII-bVI-V (ANDALUSIAN)", SC_HARMMIN, 4, {C1(0, Q_MIN), C1(10, Q_MAJ), C1(8, Q_MAJ), C1(7, Q_MAJ)}},
    {"CANON", "I-V-vi-iii-IV-I-IV-V", SC_IONIAN, 8,
     {C2(0, Q_MAJ), C2(7, Q_MAJ), C2(9, Q_MIN), C2(4, Q_MIN), C2(5, Q_MAJ), C2(0, Q_MAJ), C2(5, Q_MAJ), C2(7, Q_MAJ)}},
    {"ANIME", "IV7M-V7-iii7-vi (ROYAL ROAD)", SC_IONIAN, 4, {C1(5, Q_MAJ7), C1(7, Q_DOM7), C1(4, Q_MIN7), C1(9, Q_MIN)}},
    {"VICTORY", "bVI-bVII-I", SC_IONIAN, 3, {C1(8, Q_MAJ), C1(10, Q_MAJ), CL(0, Q_MAJ, 8)}},
    {"EPIC", "i-bVI-bIII-bVII", SC_AEOLIAN, 4, {C1(0, Q_MIN), C1(8, Q_MAJ), C1(3, Q_MAJ), C1(10, Q_MAJ)}},
    {"RAVE", "i-bVII-bVI-bVII", SC_AEOLIAN, 4, {C1(0, Q_MIN), C1(10, Q_MAJ), C1(8, Q_MAJ), C1(10, Q_MAJ)}},
    {"DARK DNB", "i-bVI-iv-v", SC_AEOLIAN, 4, {C1(0, Q_MIN), C1(8, Q_MAJ), C1(5, Q_MIN), C1(7, Q_MIN)}},
    {"LIQUID", "IV7M-iii7-ii7-I7M", SC_IONIAN, 4, {C1(5, Q_MAJ7), C1(4, Q_MIN7), C1(2, Q_MIN7), C1(0, Q_MAJ7)}},
    {"FUNK", "i7-IV7 (DORIAN)", SC_DORIAN, 2, {C1(0, Q_MIN7), C1(5, Q_DOM7)}},
    {"SUNNY ROCK", "I-bVII-IV (MIXOLYDIAN)", SC_MIXO, 3, {C1(0, Q_MAJ), C1(10, Q_MAJ), CL(5, Q_MAJ, 8)}},
    {"DREAMY", "I-II (LYDIAN)", SC_LYDIAN, 2, {C1(0, Q_MAJ7), C1(2, Q_MAJ)}},
    {"DARK TECHNO", "i-bII (PHRYGIAN)", SC_PHRYG, 2, {C1(0, Q_MIN), C1(1, Q_MAJ)}},
    {"CHURCH", "I-IV-iv-I (PLAGAL)", SC_IONIAN, 4, {C1(0, Q_MAJ), C1(5, Q_MAJ), C1(5, Q_MIN), C1(0, Q_MAJ)}},
    {"CIRCLE", "vi7-ii7-V7-I7M", SC_IONIAN, 4, {C1(9, Q_MIN7), C1(2, Q_MIN7), C1(7, Q_DOM7), C1(0, Q_MAJ7)}},
    {"RHYTHM", "I-vi-ii-V (TURNAROUND)", SC_IONIAN, 4, {C2(0, Q_MAJ7), C2(9, Q_MIN7), C2(2, Q_MIN7), C2(7, Q_DOM7)}},
    {"BOSSA", "I7M-II7-ii7-SubV7", SC_IONIAN, 4, {C1(0, Q_MAJ7), C1(2, Q_DOM7), C1(2, Q_MIN7), C1(1, Q_DOM7)}},
    {"GIANT STEPS", "COLTRANE CHANGES", SC_IONIAN, 6,
     {C2(0, Q_MAJ7), C2(3, Q_DOM7), C2(8, Q_MAJ7), C2(11, Q_DOM7), C1(4, Q_MAJ7), C1(7, Q_DOM7)}},
    {"BITTERSWEET", "I-III-IV-iv", SC_IONIAN, 4, {C1(0, Q_MAJ), C1(4, Q_MAJ), C1(5, Q_MAJ), C1(5, Q_MIN)}},
    {"BACKDOOR", "iv7-bVII7-I7M", SC_IONIAN, 3, {C1(5, Q_MIN7), C1(10, Q_DOM7), CL(0, Q_MAJ7, 8)}},
    {"DEEP HOUSE", "i9-iv9", SC_AEOLIAN, 2, {C1(0, Q_MIN9), C1(5, Q_MIN9)}},
    {"GARAGE", "i7-iv7-bVII7-bIII7M", SC_AEOLIAN, 4, {C1(0, Q_MIN7), C1(5, Q_MIN7), C1(10, Q_DOM7), C1(3, Q_MAJ7)}},
    {"LAMENT", "i-v6-iv6-V (LAMENT BASS)", SC_AEOLIAN, 4, {C1(0, Q_MIN), CB(7, Q_MIN, 10), CB(5, Q_MIN, 8), C1(7, Q_MAJ)}},
    {"SUNRISE", "i-iv-V-I (PICARDY THIRD)", SC_HARMMIN, 4, {C1(0, Q_MIN), C1(5, Q_MIN), C1(7, Q_DOM7), C1(0, Q_MAJ)}},
    {"RAGTIME", "I-III7-VI7-II7-V7", SC_IONIAN, 5,
     {C1(0, Q_MAJ), C1(4, Q_DOM7), C1(9, Q_DOM7), C2(2, Q_DOM7), C2(7, Q_DOM7)}},
    {"NOIR", "ii" CH_HALFDIM "-V7(b9)-i6", SC_HARMMIN, 4, {C1(2, Q_HDIM), C1(7, Q_7B9), C1(0, Q_MIN6), C1(0, Q_MIN6)}},
    {"SAMBA", "I-VI7-ii-V7", SC_IONIAN, 4, {C1(0, Q_MAJ), C1(9, Q_DOM7), C1(2, Q_MIN), C1(7, Q_DOM7)}},
    {"HEROIC", "I-III-bVI-I (MEDIANTS)", SC_IONIAN, 4, {C1(0, Q_MAJ), C1(4, Q_MAJ), C1(8, Q_MAJ), C1(0, Q_MAJ)}},
    {"SYNTHWAVE", "i-bVI-bVII-iv", SC_AEOLIAN, 4, {C1(0, Q_MIN), C1(8, Q_MAJ), C1(10, Q_MAJ), C1(5, Q_MIN)}},
    {"LOFI", "ii9-V13-I7M(9)-vi9", SC_IONIAN, 4, {C1(2, Q_MIN9), C1(7, Q_DOM13), C1(0, Q_MAJ9), C1(9, Q_MIN9)}},
    {"GOSPEL", "I-I7-IV-#iv" CH_DEG "7", SC_IONIAN, 4, {C1(0, Q_MAJ), CB(0, Q_DOM7, 4), C1(5, Q_MAJ), C1(6, Q_DIM7)}},
};

/* ------------------------------------------------------------------ functions --- */
const char *const FN_NERD[NFN] = {"T", "Tr", "SD", "SDr", "D", "V7/", "SubV7", "AEM", ("PASS" CH_DEG), "CHROM"};
const char *const FN_NORMAL[NFN] = {"HOME", "COZY", "AWAY", "WANDER", "TENSION", "PUSH", "SLIDE", "SHADOW", "STEP", "COLOUR"};
const uint16_t FN_COLOR[NFN] = {RGB(60, 200, 90), RGB(40, 200, 190), RGB(60, 140, 255), RGB(150, 110, 255), RGB(255, 80, 60),
                                RGB(255, 150, 30), RGB(255, 90, 180), RGB(100, 90, 200), RGB(150, 150, 170), RGB(230, 190, 0)};

/* ------------------------------------------------------------------ scale helpers --- */
static int pc(int n) { return ((n % 12) + 12) % 12; }
int scale_has(int key, int scale, int note)
{
    const Scale *s = &SCALES[scale];
    int r = pc(note - key);
    for (int i = 0; i < s->n; i++)
        if (s->iv[i] == r) return 1;
    return 0;
}
int scale_snap(int key, int scale, int note)
{
    for (int d = 0; d < 7; d++) {
        if (scale_has(key, scale, note - d)) return note - d;   /* prefer below: snapping up sounds like a leading tone */
        if (scale_has(key, scale, note + d)) return note + d;
    }
    return note;
}
int scale_degree_of(int key, int scale, int note)
{
    const Scale *s = &SCALES[scale];
    int r = pc(note - key);
    for (int i = 0; i < s->n; i++)
        if (s->iv[i] == r) return i;
    return -1;
}
int scale_degree_note(int key, int scale, int degree, int octave)
{
    const Scale *s = &SCALES[scale];
    int n = s->n, o = degree >= 0 ? degree / n : -((-degree + n - 1) / n);
    int d = degree - o * n;
    return key + (octave + o) * 12 + s->iv[d];
}
int scale_step(int key, int scale, int note, int steps)
{
    int n = scale_snap(key, scale, note), rel = n - key;
    int oct = rel >= 0 ? rel / 12 : -((-rel + 11) / 12);
    int deg = scale_degree_of(key, scale, n);
    if (deg < 0) return note + steps;
    return scale_degree_note(key, scale, deg + steps, oct);
}

int chord_notes(int root_pc, int q, int out[8])
{
    const Quality *Q = &QUAL[q];
    for (int i = 0; i < Q->n; i++) out[i] = root_pc + Q->iv[i];
    return Q->n;
}

int quality_identify(const int *iv, int n)
{
    uint16_t m = 0;
    for (int i = 0; i < n; i++) m |= (uint16_t)(1u << pc(iv[i]));
    int best = -1, best_score = -100;
    for (int q = 0; q < NQUAL; q++) {
        uint16_t qm = 0;
        for (int i = 0; i < QUAL[q].n; i++) qm |= (uint16_t)(1u << (QUAL[q].iv[i] % 12));
        int hit = __builtin_popcount(qm & m), miss = __builtin_popcount(qm & ~m), extra = __builtin_popcount(m & ~qm);
        int score = hit * 3 - miss * 4 - extra * 2;
        if (score > best_score) { best_score = score; best = q; }
    }
    return best < 0 ? Q_MAJ : best;
}

/* stack the scale's thirds on a degree (works for 5-, 6-, 7- and 8-note scales) */
int diatonic_quality(int key, int scale, int degree, int level)
{
    int root = scale_degree_note(key, scale, degree, 0), r = pc(root - key);
    int iv[6], n = 0;
    iv[n++] = 0;
    int third = scale_has(key, scale, root + 4) && !scale_has(key, scale, root + 3) ? 4 : scale_has(key, scale, root + 3) ? 3 :
                scale_has(key, scale, root + 4) ? 4 : (scale_has(key, scale, root + 5) ? 5 : 2);
    iv[n++] = third;
    int fifth = scale_has(key, scale, root + 7) ? 7 : scale_has(key, scale, root + 6) ? 6 : scale_has(key, scale, root + 8) ? 8 : 7;
    iv[n++] = fifth;
    if (level >= 1) {
        int sev = scale_has(key, scale, root + 10) ? 10 : scale_has(key, scale, root + 11) ? 11 : scale_has(key, scale, root + 9) ? 9 : -1;
        if (sev > 0) iv[n++] = sev;
    }
    if (level >= 2) {
        int nin = scale_has(key, scale, root + 2) ? 14 : -1;
        if (nin > 0) iv[n++] = nin;
    }
    (void)r;
    return quality_identify(iv, n);
}

int quality_color(int q, int level, int dominant)
{
    int minor = q_is_minor(q), dom = dominant || q_is_dominant(q);
    if (level <= 0) return q;
    if (q == Q_DIM || q == Q_HDIM) return level >= 1 ? Q_HDIM : q;
    if (q == Q_DIM7 || q == Q_AUG || q == Q_POW || q == Q_QUARTAL) return q;
    if (q == Q_SUS4 || q == Q_7SUS4) return Q_7SUS4;
    if (q == Q_SUS2) return Q_ADD9;
    if (q == Q_MINMAJ7) return q;
    switch (level) {
    case 1: return minor ? (q == Q_MIN6 ? q : Q_MIN7) : dom ? Q_DOM7 : (q == Q_SIX ? q : Q_MAJ7);
    case 2: return minor ? Q_MIN9 : dom ? Q_DOM9 : Q_MAJ9;
    case 3: return minor ? Q_MIN11 : dom ? Q_DOM13 : Q_69;
    default: return minor ? Q_MINMAJ7 : dom ? (q == Q_7S9 ? Q_7B9 : Q_7S9) : Q_MAJ7S11;
    }
}

/* ------------------------------------------------------------------ analysis --- */
static const char *const ROMAN_UP[12] = {"I", F "II", "II", F "III", "III", "IV", SHP "IV", "V", F "VI", "VI", F "VII", "VII"};
static const char *const ROMAN_LO[12] = {"i", F "ii", "ii", F "iii", "iii", "iv", SHP "iv", "v", F "vi", "vi", F "vii", "vii"};

static const char *q_roman_suffix(int q)
{
    switch (q) {
    case Q_DIM: return CH_DEG;
    case Q_DIM7: return CH_DEG "7";
    case Q_HDIM: return CH_HALFDIM;
    case Q_AUG: return "+";
    case Q_DOM7: case Q_DOM9: case Q_7B9: case Q_7S9: case Q_DOM13: case Q_DOM7B13: return "7";
    case Q_7SUS4: return "7sus";
    case Q_MAJ7: case Q_MAJ9: case Q_MAJ7S11: return "7M";
    case Q_MIN7: case Q_MIN9: case Q_MIN11: return "7";
    case Q_SUS4: return "sus";
    default: return "";
    }
}

void chord_analyse(int key, int major_ctx, int root_pc, int q, int bass_pc, int next_root_pc, ChordInfo *ci)
{
    int rel = pc(root_pc - key), minor = q_is_minor(q), dom = q_is_dominant(q);
    ci->root = (int8_t)pc(root_pc);
    ci->q = (uint8_t)q;
    ci->bass = (int8_t)(bass_pc < 0 ? -1 : pc(bass_pc));
    char *o = ci->roman;
    o[0] = 0;
    int next_rel = next_root_pc < 0 ? -1 : pc(next_root_pc - key);
    /* dominant-quality chord that falls a fifth onto something other than I: a secondary dominant */
    if (dom && next_rel >= 0 && pc(next_rel - rel) == 5 && rel != 7) {
        ci->fn = FN_SEC;
        int target_minor = major_ctx ? (next_rel == 2 || next_rel == 4 || next_rel == 9) : (next_rel == 5 || next_rel == 7);
        s4_strcpy(o, "V7/");
        s4_strcat(o, (target_minor ? ROMAN_LO : ROMAN_UP)[next_rel]);
        return;
    }
    if (dom && next_rel >= 0 && pc(rel - next_rel) == 1) {
        ci->fn = FN_SUBV;
        s4_strcpy(o, "SubV7");
        return;
    }
    s4_strcpy(o, (minor ? ROMAN_LO : ROMAN_UP)[rel]);
    s4_strcat(o, q_roman_suffix(q));
    if (q == Q_DIM7 && !(rel == 11 || (major_ctx == 0 && rel == 11))) { ci->fn = FN_PASS; return; }
    if (rel == 0) { ci->fn = (major_ctx == !minor) ? FN_T : FN_BORROW; return; }
    if (rel == 7 && !minor) { ci->fn = FN_D; return; }
    if (rel == 11 && (q == Q_DIM || q == Q_HDIM || q == Q_DIM7)) { ci->fn = FN_D; return; }
    if (major_ctx) {
        if ((rel == 9 || rel == 4) && minor) { ci->fn = FN_TR; return; }
        if (rel == 5 && !minor) { ci->fn = FN_SD; return; }
        if (rel == 2 && minor && q != Q_HDIM) { ci->fn = FN_SDR; return; }
        if ((rel == 5 && minor) || rel == 8 || rel == 10 || rel == 3 || (rel == 2 && q == Q_HDIM) || (rel == 7 && minor)) {
            ci->fn = FN_BORROW;
            return;
        }
        if (dom) { ci->fn = FN_SEC; return; }
    } else {
        if ((rel == 3 || rel == 8) && !minor) { ci->fn = FN_TR; return; }
        if (rel == 5 && minor) { ci->fn = FN_SD; return; }
        if (rel == 2 && (q == Q_DIM || q == Q_HDIM)) { ci->fn = FN_SDR; return; }
        if (rel == 10 && !minor) { ci->fn = FN_SDR; return; }        /* bVII: the subtonic, subdominant side in modal minor */
        if (rel == 7 && minor) { ci->fn = FN_D; return; }            /* modal v */
        if ((rel == 5 && !minor) || (rel == 9 && minor) || rel == 1) { ci->fn = FN_BORROW; return; }
        if (dom) { ci->fn = FN_SEC; return; }
    }
    ci->fn = FN_OTHER;
}

/* ------------------------------------------------------------------ names --- */
int key_uses_flats(int key, int scale)
{
    static const int8_t to_ionian[NSCALES] = {0, -5, -7, 0, -7, -2, 3, 3, 3, 3, 3, -4, -4, 3, 3, -11, 0, 0, 0};
    int parent = pc(key + to_ionian[scale]);
    return parent == 5 || parent == 10 || parent == 3 || parent == 8 || parent == 1 || parent == 6;
}
void note_name(int note, int key, char *out, int octave)
{
    static const char *const SHARP_N[12] = {"C", "C" SHP, "D", "D" SHP, "E", "F", "F" SHP, "G", "G" SHP, "A", "A" SHP, "B"};
    static const char *const FLAT_N[12] = {"C", "D" F, "D", "E" F, "E", "F", "G" F, "G", "A" F, "A", "B" F, "B"};
    static const char *const SOL_S[12] = {"Do", "Do" SHP, "Re", "Re" SHP, "Mi", "Fa", "Fa" SHP, "Sol", "Sol" SHP, "La", "La" SHP, "Si"};
    static const char *const SOL_F[12] = {"Do", "Re" F, "Re", "Mi" F, "Mi", "Fa", "Sol" F, "Sol", "La" F, "La", "Si" F, "Si"};
    int flats = key >= 0 ? key_uses_flats(key, H.scale) : 0, p = pc(note);
    const char *n = S.solfege ? (flats ? SOL_F : SOL_S)[p] : (flats ? FLAT_N : SHARP_N)[p];
    s4_strcpy(out, n);
    if (octave) {
        int o = note / 12 - 1;
        size_t l = s4_strlen(out);
        if (o < 0) { out[l++] = '-'; o = -o; }
        out[l++] = (char)('0' + o % 10);
        out[l] = 0;
    }
}
void chord_symbol(int root_pc, int q, int bass_pc, int key, char *out)
{
    note_name(root_pc, key, out, 0);
    s4_strcat(out, S.br_symbols ? QUAL[q].br : QUAL[q].us);
    if (bass_pc >= 0 && pc(bass_pc) != pc(root_pc)) {
        char b[8];
        note_name(bass_pc, key, b, 0);
        s4_strcat(out, "/");
        s4_strcat(out, b);
    }
}

/* ------------------------------------------------------------------ voicings --- */
const char *const VOICE_NAME[NVOICE][2] = {{"CLOSE", "CLOSE"}, {"WIDE", "OPEN"}, {"SMOOTH", "DROP 2"}, {"PIANO", "SPREAD"},
                                           {"JAZZY", "SHELL"}, {"MODERN", "QUARTAL"}, {"ROCK", "POWER"}};

static int sort_notes(int *n, int c)
{
    for (int i = 1; i < c; i++)
        for (int j = i; j > 0 && n[j - 1] > n[j]; j--) { int t = n[j]; n[j] = n[j - 1]; n[j - 1] = t; }
    int k = 0;                                              /* drop doubles */
    for (int i = 0; i < c; i++)
        if (k == 0 || n[i] != n[k - 1]) n[k++] = n[i];
    return k;
}
static int motion_cost(const int *a, int na, const int *prev, int np, int center)
{
    int cost = 0, avg = 0;
    for (int i = 0; i < na; i++) {
        avg += a[i];
        if (np) {
            int best = 99;
            for (int j = 0; j < np; j++) { int d = a[i] - prev[j]; if (d < 0) d = -d; if (d < best) best = d; }
            cost += best * 2;
        }
    }
    avg /= na;
    cost += (avg > center ? avg - center : center - avg) * (np ? 1 : 3);
    return cost;
}
int voice_chord(int root_pc, int q, int bass_pc, int style, int center, const int *prev, int nprev, int out[8])
{
    const Quality *Q = &QUAL[q];
    int tones[8], nt = 0, n = 0;
    root_pc = pc(root_pc);
    for (int i = 0; i < Q->n && nt < 6; i++) tones[nt++] = Q->iv[i];
    switch (style) {
    case VOICE_POWER:
        out[n++] = 0; out[n++] = 7; out[n++] = 12;
        break;
    case VOICE_QUARTAL:
        out[n++] = 0; out[n++] = 5; out[n++] = 10; out[n++] = q_is_minor(q) ? 15 : 16;
        break;
    case VOICE_SHELL: {
        int third = 4, sev = -1;
        for (int i = 0; i < nt; i++) {
            if (tones[i] == 3 || tones[i] == 4 || tones[i] == 5 || tones[i] == 2) third = tones[i];
            if (tones[i] >= 9 && tones[i] <= 11) sev = tones[i];
        }
        out[n++] = -12; out[n++] = third; out[n++] = sev >= 0 ? sev : 7;
        break;
    }
    case VOICE_SPREAD:
        out[n++] = -12; out[n++] = -5;
        for (int i = 1; i < nt; i++) out[n++] = tones[i] == 7 ? 19 : (tones[i] % 12) + 12;
        break;
    default:
        for (int i = 0; i < nt; i++) out[n++] = tones[i] % 12;
        break;
    }
    n = sort_notes(out, n);
    if (style == VOICE_CLOSE || style == VOICE_OPEN || style == VOICE_DROP2) {
        /* try every inversion and octave; keep the one with the least motion (or nearest the centre) */
        int best[8], bn = n, best_cost = 1 << 30;
        for (int inv = 0; inv < n; inv++)
            for (int oc = -2; oc <= 2; oc++) {
                int t[8];
                for (int i = 0; i < n; i++) t[i] = root_pc + out[(i + inv) % n] + ((i + inv) >= n ? 12 : 0) + (center / 12 + oc) * 12 - 12;
                int tn = sort_notes(t, n);
                if (style == VOICE_DROP2 && tn >= 3) { t[tn - 2] -= 12; tn = sort_notes(t, tn); }
                if (style == VOICE_OPEN && tn >= 3) { t[0] -= 12; tn = sort_notes(t, tn); }
                if (t[0] < 24 || t[tn - 1] > 108) continue;
                int c = motion_cost(t, tn, prev, nprev, center);
                if (c < best_cost) { best_cost = c; memcpy(best, t, sizeof(int) * (size_t)tn); bn = tn; }
            }
        memcpy(out, best, sizeof(int) * (size_t)bn);
        n = bn;
    } else {
        int base = root_pc + (center / 12) * 12;
        if (base > center + 6) base -= 12;
        for (int i = 0; i < n; i++) out[i] += base;
    }
    if (bass_pc >= 0 && pc(bass_pc) != root_pc && n < 8) {      /* slash chord: the bass under everything */
        int b = pc(bass_pc) + (out[0] / 12) * 12;
        while (b >= out[0]) b -= 12;
        for (int i = n; i > 0; i--) out[i] = out[i - 1];
        out[0] = b;
        n++;
    }
    return n;
}

/* ------------------------------------------------------------------ shared harmony --- */
Harmony H = {9, SC_AEOLIAN, 0, 9, Q_MIN, FN_T, {9, 0, 4}, 3, 0, 0, -1};
void harmony_default_chord(void)
{
    int q = diatonic_quality(H.key, H.scale, 0, 0), t[8];
    int n = chord_notes(H.key, q, t);
    H.root = (int8_t)H.key;
    H.q = (uint8_t)q;
    H.fn = FN_T;
    H.ntones = (uint8_t)n;
    for (int i = 0; i < n; i++) H.tones[i] = (uint8_t)pc(t[i]);
}

/* ------------------------------------------------------------------ randomness --- */
static uint32_t rs = 0x9E3779B9u;
uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
uint32_t rnd_n(uint32_t n) { return n ? rnd() % n : 0; }
int rnd_chance(int pct) { return (int)rnd_n(100) < pct; }
uint32_t rng_next(Rng *r) { uint32_t x = r->s ? r->s : 1; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return r->s = x; }
uint32_t rng_n(Rng *r, uint32_t n) { return n ? rng_next(r) % n : 0; }
