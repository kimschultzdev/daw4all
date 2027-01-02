/* sample4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "sample4all.h"
#include "sample4all_kits.h"
#include <math.h>
#include <stdatomic.h>

const char *const sa_macros[] = { "TUNE", "START", "LENGTH", "REVERSE", "TONE", "GAIN", "VELOCITY", "MODE" };
const SaPreset sa_presets[] = {
    /*                 tune start len rev tone gain vel mode    A   D   S   R */
    { "CLUB KIT",        {64, 0, 127, 0, 127,  85, 100,  0}, {0,  0,127, 23} },
    { "DUST KIT",        {64, 0, 127, 0, 127,  85, 108,  0}, {0,  0,127, 24} },
    { "ELECTRO KIT",     {64, 0, 127, 0, 127,  85,  92,  0}, {0,  0,127, 20} },
    { "FELT KEYS",      {64, 0, 127, 0, 102,  75, 112, 64}, {9, 74, 72, 76} },
    { "GLASS MALLET",   {64, 0, 127, 0, 121,  76, 100,  0}, {0, 75, 42, 76} },
    { "ROUND BASS",     {64, 0, 127, 0,  78,  91,  84, 64}, {3, 62,100, 50} },
    { "TAPE STRINGS",   {64, 0, 127, 0,  75,  68,  80, 64}, {68,92, 98, 90} },
    /* 1.25 and 1.3.1 kits */
    { "808 BOOM",        {64, 0, 127, 0, 127,  85, 100,  0}, {0,  0,127, 34} },
    { "909 PUNCH",       {64, 0, 127, 0, 127,  85,  98,  0}, {0,  0,127, 28} },
    { "LO-FI TAPE",      {64, 0, 127, 0, 127,  85, 104,  0}, {0,  0,127, 26} },
    { "TECHNO STEEL",    {64, 0, 127, 0, 127,  85,  90,  0}, {0,  0,127, 24} },
    { "TRAP CRISP",      {64, 0, 127, 0, 127,  85, 100,  0}, {0,  0,127, 32} },
    { "ACOUSTIC ROOM",   {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "HAND PERC",       {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 28} },
    { "BAILE FUNK",      {64, 0, 127, 0, 127,  85,  98,  0}, {0,  0,127, 24} },
    { "DEEP HOUSE",      {64, 0, 127, 0, 127,  85, 104,  0}, {0,  0,127, 28} },
    { "TECHNO RUMBLE",   {64, 0, 127, 0, 127,  85,  94,  0}, {0,  0,127, 34} },
    { "SYNTHWAVE",       {64, 0, 127, 0, 127,  85,  98,  0}, {0,  0,127, 30} },
    { "CHIPTUNE",        {64, 0, 127, 0, 127,  85,  90,  0}, {0,  0,127, 16} },
    { "SOFT",            {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "GABBER",          {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 24} },
    { "HARD TECHNO",     {64, 0, 127, 0, 127,  85,  88,  0}, {0,  0,127, 26} },
    /* 1.3: files only, no computed version */
    { "WAREHOUSE 909",    {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "ACID TECHNO",      {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "DUB TECHNO",       {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "MINIMAL",          {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "DETROIT",          {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "INDUSTRIAL",       {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "EBM",              {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "SCHRANZ",          {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 26} },
    { "HARDSTYLE",        {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 26} },
    { "EARLY HARDCORE",   {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 26} },
    { "FRENCHCORE",       {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 26} },
    { "UPTEMPO",          {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 26} },
    { "SPEEDCORE",        {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 26} },
    { "RAVE 1992",        {64, 0, 127, 0, 127,  85,  84,  0}, {0,  0,127, 26} },
    { "CHICAGO HOUSE",    {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "GARAGE 2-STEP",    {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "TRIBAL HOUSE",     {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "DISCO",            {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "TECH HOUSE",       {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "FRENCH HOUSE",     {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "BOOM BAP",         {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "TWELVE BIT",       {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "WEST COAST",       {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "TRIP HOP",         {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "NEO SOUL",         {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "JERSEY CLUB",      {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "DRILL",            {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 34} },
    { "PHONK",            {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 34} },
    { "MEMPHIS TAPE",     {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 34} },
    { "RAGE",             {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 34} },
    { "PLUGG",            {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 34} },
    { "CRUNK",            {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 34} },
    { "JUNGLE",           {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "DRUM AND BASS",    {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "NEUROFUNK",        {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "LIQUID",           {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "BREAKBEAT",        {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "BIG BEAT",         {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "DUBSTEP",          {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "GRIME",            {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "DRY SEVENTIES",    {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "ROCK ROOM",        {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "JAZZ",             {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "FUNK TIGHT",       {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "METAL",            {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "INDIE",            {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "DUB REGGAE",       {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "RHYTHM BOX 78",    {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "606 SILVER",       {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "707 DIGITAL",      {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "DIGITAL 1982",     {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "DIGITAL 1983",     {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "HEX PADS",         {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "FM DRUMS",         {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "ITALO DISCO",      {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "NEW WAVE",         {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "GATED 84",         {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "VAPORWAVE",        {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "16 BIT CONSOLE",   {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "SYNTH POP",        {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "SAMBA",            {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "REGGAETON",        {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "AFROBEATS",        {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "AMAPIANO",         {64, 0, 127, 0, 127,  85,  96,  0}, {0,  0,127, 26} },
    { "LATIN",            {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
    { "DESERT",           {64, 0, 127, 0, 127,  85, 112,  0}, {0,  0,127, 30} },
};
/* Two banks of eight. D-pad plays hats against face-button kick/snare. */
const uint8_t sa_notes[] = { 42,46,39,37, 38,36,45,49, 51,70,54,56, 47,50,63,75 };
const char *const sa_pad_names[] = {
    "C.HAT","O.HAT","CLAP","RIM","SNARE","KICK","TOM L","CRASH",
    "RIDE","SHAKE","TAMB","BELL","TOM M","TOM H","CONGA","CLAVE"
};
const char *const sa_cat_names[] = { "TECHNO", "HARD", "HOUSE", "HIP HOP", "TRAP", "BREAKS", "ACOUSTIC", "MACHINES", "EIGHTIES", "WORLD", "KEYS" };
int sa_cat(int p) { return p >= 0 && p < SA_PRESETS ? KIT_CAT[p] : 0; }
int sa_pad(int note) {
    if (note == 35) note = 36;
    if (note == 40) note = 38;
    if (note == 44) note = 42;
    if (note == 41 || note == 43) note = 45;
    for (int i = 0; i < SA_PADS; i++) if (note == sa_notes[i]) return i;
    return -1;
}
int sa_mode(float v) { return v < 0.25f ? SA_SHOT : v < 0.75f ? SA_GATE : SA_LOOP; }
float sa_tune(float v) {
    float offset = v * 127.f - 64.f;
    return fabsf(offset) < .0001f ? 0 : offset * (offset < 0 ? 24.f/64.f : 24.f/63.f);
}

/* Render original one-shots once. No decoder, filesystem, random generator
 * or oscillator needed when playing the bank. One bank shared by all channels. */
#define RATE 24000
#define TAU 6.28318530718f
static const int ms[SA_PADS] = { 110,510,310,115,340,630,500,1100, 880,180,230,320,420,380,370,130 };
static float pcm[RATE * 140];      /* seconds of audio; sa_init() stops when it is full, so test/ checks the last pad */
static SaSource sources[SA_MADE][SA_PADS];

static float drum(int kit, int note, float t, float noise, float high) {
    float u = t * (kit == 1 ? 0.88f : kit == 2 ? 1.17f : 1.f);
    float phase = TAU * u;
    switch (note) {
    case 36: {
        float body = kit == 1 ? 60 : kit == 2 ? 47 : 52;
        float sweep = (kit == 2 ? 7.f : 3.8f) * (1.f - expf(-u * 57.f));
        return .91f * sinf(phase * body + sweep * TAU) * expf(-u * (kit == 2 ? 6 : 9))
             + .24f * noise * expf(-u * 360);
    }
    case 38:
        return .56f * sinf(phase * 184 + 7 * (1 - expf(-90*u))) * expf(-u*25)
             + (.48f * noise + .12f * high) * expf(-u*(kit == 1 ? 14 : 21));
    case 39:
        return .63f * noise * (u < .033f ? expf(-fmodf(u,.011f)*175) : expf(-19*(u-.033f)));
    case 42: case 46: case 49: case 51: case 70: case 54: {
        float decay = note == 42 ? 66 : note == 46 ? 12 : note == 49 ? 5 : note == 51 ? 7 : 31;
        float metal = sinf(phase*3321) + sinf(phase*4847) + sinf(phase*7112);
        float ping = note == 51 ? .18f * sinf(phase*1861) : 0;
        return (.28f * high + metal * (kit == 2 ? .11f : .045f) + ping) * expf(-u * decay);
    }
    case 56: return .35f * (sinf(phase*540) + sinf(phase*813)) * expf(-u*16);
    case 37: case 75:
        return (.58f * sinf(phase*(note == 37 ? 580 : 1270)) + .27f*noise) * expf(-u*54);
    default: {
        float hz = note == 45 ? 105 : note == 47 ? 139 : note == 50 ? 180 : 275;
        return .74f * sinf(phase*hz + 4*(1-expf(-u*70))) * expf(-u*13) + .16f*noise*expf(-u*96);
    }
    }
}
/* 1.25 kits: one drum voice per pad, shaped by the kit's table below */
typedef struct {
    float kick_hz, kick_sweep, kick_rate, kick_decay, kick_click, kick_len;   /* kick: body, pitch drop, its speed, decay, click, seconds */
    float sn_hz, sn_tone, sn_wire, sn_noise, sn_high;                       /* snare: tone, its decay, wire decay, noise, brightness */
    float clap_decay, clap_high;
    float hat_mul, hat_closed, hat_open, hat_metal, hat_noise;              /* hats: metal pitch, decays, metal / noise mix */
    float cym;                                                              /* cymbal decay scale (< 1 longer) */
    float tom_mul, tom_decay, perc_mul;
    float drive, len;                                                       /* saturation, length scale */
    int   crush;                                                            /* bits, 0 = clean */
} KitDef;
static const KitDef KITS[SA_MADE - 7] = {
    /* 808 BOOM: long sub kick, soft snare, sizzly metal hats, deep toms, the cowbell */
    { 47, 3.0f, 18, 1.6f, .05f, 1.5f,  205, 28, 16, .40f, .25f,  14, .45f,  1.0f, 50,  9, .16f, .16f, .9f, .78f, 6.5f, 1.0f, 1.5f, 1.0f, 0 },
    /* 909 PUNCH: fast-dropping punchy kick, noisy snare, bright open hats */
    { 56, 7.0f, 46, 6.5f, .32f, .55f,  192, 22, 15, .58f, .34f,  16, .55f,  1.15f, 72, 10, .06f, .32f, 1.0f, 1.0f, 11, 1.05f, 1.35f, 1.0f, 0 },
    /* LO-FI TAPE: rounded kick, dusty snare, dull hats, 8-bit grit */
    { 58, 3.5f, 30, 9.0f, .10f, .55f,  176, 26, 19, .46f, .12f,  18, .20f,  .85f, 60,  12, .07f, .20f, 1.3f, .92f, 13, .95f, 1.25f, 1.0f, 8 },
    /* TECHNO STEEL: hard driven kick, tight snare, steely hats, metallic percussion */
    { 51, 5.5f, 38, 5.0f, .22f, .62f,  225, 34, 24, .50f, .40f,  20, .50f,  1.35f, 84, 12, .15f, .22f, 1.1f, 1.1f, 14, 1.3f, 2.2f, .95f, 0 },
    /* TRAP CRISP: long distorted 808, crisp snare and clap, very short hats */
    { 44, 4.0f, 24, 1.3f, .08f, 1.7f,  238, 30, 22, .52f, .50f,  15, .60f,  1.2f, 115, 11, .08f, .30f, 1.0f, .85f, 8.0f, 1.1f, 2.4f, 1.0f, 0 },
    /* ACOUSTIC ROOM: woody kick with a beater, snare wires, airy hats, open toms */
    { 64, 2.5f, 60, 11.0f, .38f, .50f,  208, 30, 9.0f, .62f, .30f,  12, .45f,  .9f, 46,  7, .04f, .42f, .8f, 1.0f, 8.5f, 1.0f, 1.15f, 1.1f, 0 },
    /* HAND PERC: soft kick, rim-like snare, shakers, tuned congas and bongos */
    { 60, 2.0f, 40, 12.0f, .12f, .40f,  330, 40, 30, .28f, .20f,  20, .35f,  .95f, 70, 14, .03f, .40f, 1.2f, 1.25f, 10, 1.15f, 1.0f, .9f, 0 },
    /* BAILE FUNK: short hard kick, cracking snare, high tuned congas */
    { 55, 6.0f, 42, 7.0f, .35f, .45f,  245, 36, 26, .46f, .42f,  20, .55f,  1.2f, 90, 13, .06f, .34f, 1.1f, 1.25f, 11, 1.25f, 2.0f, .95f, 0 },
    /* DEEP HOUSE: round kick, wide clap, airy open hat */
    { 54, 5.5f, 40, 7.0f, .24f, .50f,  200, 26, 18, .52f, .34f,  13, .50f,  1.1f, 64,  9, .05f, .34f, 1.0f, 1.0f, 9, 1.0f, 1.25f, 1.0f, 0 },
    /* TECHNO RUMBLE: long driven kick with a low tail, dry metal hats */
    { 46, 5.0f, 30, 2.4f, .16f, 1.2f,  215, 34, 26, .44f, .36f,  22, .45f,  1.4f, 92, 13, .14f, .20f, 1.2f, .85f, 8, 1.2f, 2.6f, 1.0f, 0 },
    /* SYNTHWAVE: big snare, long clap, deep ringing toms */
    { 57, 4.2f, 36, 8.0f, .28f, .50f,  182, 16, 7.5f, .66f, .30f,  8, .40f,  1.0f, 60,  9, .10f, .28f, .8f, .90f, 5, 1.0f, 1.5f, 1.15f, 0 },
    /* CHIPTUNE: 5-bit drums, short and bright */
    { 62, 7.0f, 34, 11.0f, .10f, .35f,  300, 40, 20, .60f, .10f,  20, .30f,  1.5f, 80, 16, .20f, .25f, 1.3f, 1.3f, 11, 1.5f, 1.2f, .80f, 5 },
    /* SOFT: no clicks, muted tops, for ambient tracks */
    { 52, 2.4f, 22, 8.0f, .03f, .50f,  190, 30, 20, .26f, .08f,  18, .15f,  .8f, 70, 14, .03f, .16f, 1.0f, .90f, 10, .85f, 1.0f, 1.0f, 0 },
    /* GABBER: long clipped kick with a hard attack, everything into distortion */
    { 50, 11.0f, 52, 3.4f, .45f, .75f,  210, 30, 24, .40f, .30f,  18, .45f,  1.25f, 95, 14, .03f, .14f, 1.3f, 1.0f, 9, 1.2f, 7.0f, .95f, 0 },
    /* HARD TECHNO: driven kick with a tail, short snare, steel hats */
    { 47, 8.0f, 46, 2.9f, .38f, .95f,  222, 34, 28, .42f, .34f,  21, .50f,  1.45f, 100, 13, .035f, .22f, 1.2f, .90f, 9, 1.3f, 4.2f, 1.0f, 0 }
};
static float drum_kit(const KitDef *d, int note, float t, float noise, float high) {
    float ph = TAU * t;
    switch (note) {
    case 36: {
        float sweep = d->kick_sweep * (1.f - expf(-t * d->kick_rate));
        float body = sinf(ph * d->kick_hz + sweep * TAU) * expf(-t * d->kick_decay);
        float click = d->kick_click * (noise * .5f + sinf(ph * 1800)) * expf(-t * 300);
        return .95f * body + click;
    }
    case 38: {
        float tone = .55f * (sinf(ph * d->sn_hz + 6 * (1 - expf(-80 * t))) + .4f * sinf(ph * d->sn_hz * 1.62f)) * expf(-t * d->sn_tone);
        return tone * (1 - d->sn_noise * .5f) + (d->sn_noise * noise + d->sn_high * high) * expf(-t * d->sn_wire);
    }
    case 39: {                                                          /* three hands, then the tail */
        float burst = t < .036f ? expf(-fmodf(t, .012f) * 190) : expf(-d->clap_decay * (t - .036f));
        return .62f * (noise * (1 - d->clap_high) + high * d->clap_high * 1.6f) * burst;
    }
    case 42: case 46: case 49: case 51: {
        float decay = note == 42 ? d->hat_closed : note == 46 ? d->hat_open : (note == 49 ? 4.5f : 6.5f) * d->cym;
        float m = d->hat_mul;
        float metal = sinf(ph * 3321 * m) + sinf(ph * 4847 * m) + sinf(ph * 7112 * m) + sinf(ph * 5603 * m) * .6f;
        float ping = note == 51 ? .2f * sinf(ph * 1861 * m) * expf(-t * 3) : 0;
        return (d->hat_noise * high * 1.4f + metal * d->hat_metal + ping) * expf(-t * decay);
    }
    case 70: return .42f * high * (t < .02f ? t / .02f : expf(-(t - .02f) * 38)) * d->hat_noise * 2.5f;   /* shaker */
    case 54: return (.35f * high + .12f * sinf(ph * 6200) * (sinf(ph * 23) > 0)) * expf(-t * 22);           /* tambourine */
    case 56: return .36f * (sinf(ph * 540 * d->perc_mul) + sinf(ph * 813 * d->perc_mul)) * expf(-t * 15);  /* bell */
    case 37: case 75: return (.6f * sinf(ph * (note == 37 ? 520 : 2500) * d->perc_mul) + .22f * noise) * expf(-t * (note == 37 ? 48 : 60));
    case 63: {                                                          /* conga: a slap, then the tuned skin */
        float hz = 330 * d->perc_mul;
        return .7f * sinf(ph * hz + 1.5f * (1 - expf(-t * 90))) * expf(-t * 11) + .25f * noise * expf(-t * 160);
    }
    default: {                                                          /* toms */
        float hz = (note == 45 ? 98 : note == 47 ? 132 : 172) * d->tom_mul;
        return .78f * sinf(ph * hz + 3.5f * (1 - expf(-t * 60))) * expf(-t * d->tom_decay) + .14f * noise * expf(-t * 90);
    }
    }
}
static float instrument(int p, float t) {
    float a = TAU * 261.625565f * t;
    switch (p - SA_KITS) {
    case 0: return .53f * sinf(a)*expf(-2*t) + (.22f*sinf(2.004f*a)+.14f*sinf(3.01f*a))*expf(-6*t);
    case 1: return .51f*sinf(a)*expf(-4*t) + .27f*sinf(3.98f*a)*expf(-7*t) + .16f*sinf(9.12f*a)*expf(-17*t);
    case 2: return (.66f*sinf(a) + .19f*sinf(2*a) + .08f*sinf(3*a)*expf(-12*t))*expf(-2.4f*t);
    default: return .23f*(sinf(.996f*a)+sinf(1.004f*a)+sinf(a)) + .15f*sinf(2*a)+.08f*sinf(3*a);
    }
}
/* The bank is rendered in jobs, one per sound, so several threads can share the work. The noise is
 * one long random sequence: each job starts it where a single thread would have been by then. */
static struct { int p, k, at; uint32_t seed; } jobs[SA_MADE * SA_PADS];
static int njobs;
static atomic_int next_job;
static uint32_t seed_skip(uint32_t seed, uint32_t n) {      /* n steps of seed * a + c */
    uint32_t a = 1664525u, c = 1013904223u;
    for (; n; n >>= 1) { if (n & 1) seed = seed * a + c; c *= a + 1; a *= a; }
    return seed;
}
void sa_plan(void) {
    uint32_t seed = 302199;
    int used = 0;
    njobs = 0;
    atomic_store(&next_job, 0);
    for (int p = 0; p < SA_MADE; p++) {
        const KitDef *kd = p >= 7 ? &KITS[p - 7] : 0;
        for (int k = 0; k < (sa_kit(p) ? SA_PADS : 1); k++) {
            int len_ms = !sa_kit(p) ? 1800 : !kd ? ms[k] : sa_notes[k] == 36 ? (int)(kd->kick_len * 1000) : (int)(ms[k] * kd->len);
            int n = RATE * len_ms / 1000;
            if (n > (int)(sizeof pcm / sizeof *pcm) - used) return;
            sources[p][k] = (SaSource){ pcm + used, n, 1, RATE, 0, 0 };
            jobs[njobs].p = p; jobs[njobs].k = k; jobs[njobs].at = used; jobs[njobs++].seed = seed;
            used += n;
            seed = seed_skip(seed, (uint32_t)n);
        }
    }
}
static void render_job(int j) {
    int p = jobs[j].p, k = jobs[j].k, n = sources[p][k].frames;
    const KitDef *kd = p >= 7 ? &KITS[p - 7] : 0;
    uint32_t seed = jobs[j].seed;
    float *out = pcm + jobs[j].at, prev = 0;
    for (int i = 0; i < n; i++) {
        seed = seed * 1664525u + 1013904223u;
        float noise = (seed >> 8) * (1.f / 8388608.f) - 1.f, t = i / (float)RATE;
        float v = kd ? drum_kit(kd, sa_notes[k], t, noise, noise - prev) : p < SA_KITS ? drum(p, sa_notes[k], t, noise, noise - prev) : instrument(p, t);
        prev = noise;
        if (p == 1) v = roundf(v * 100) * .01f;
        if (kd) {
            if (kd->drive > 1.01f) v = tanhf(v * kd->drive) / tanhf(kd->drive) * .92f;
            if (kd->crush) { float q = (float)(1 << (kd->crush - 1)); v = roundf(v * q) / q; }
        }
        out[i] = v * fminf(1, (n - 1 - i) / (sa_kit(p) ? 240.f : 3600.f));
    }
}
void sa_work(void) { for (int j; (j = atomic_fetch_add(&next_job, 1)) < njobs; ) render_job(j); }
void sa_make(int p) {
    static uint8_t made[SA_MADE];
    if (p >= SA_MADE) p = 0;
    if (p < 0 || made[p]) return;
    for (int j = 0; j < njobs; j++) if (jobs[j].p == p) render_job(j);
    made[p] = 1;
}
void sa_init(void) { sa_plan(); sa_work(); }
SaSource sa_factory(int p, int k) {
    if (p < 0 || p >= SA_PRESETS || k < 0 || k >= SA_PADS) return (SaSource){0};
    if (p >= SA_MADE) p = 0;                  /* a kit that exists only as a file: until that is there, the first one */
    return sources[p][sa_kit(p) ? k : 0];
}

int sa_start(SaVoice *v, SaSource s, int rate, int kit, int note, int vel, const float *m) {
    if ((!s.pcm && !s.pcm16) || s.frames < 2 || rate <= 0 || s.rate <= 0 || (s.channels != 1 && s.channels != 2)) return 0;
    *v = (SaVoice){0};
    v->mode = sa_mode(m[SA_MODE]);
    v->choke = kit && (note == 42 || note == 44 || note == 46);
    v->first = (int)(m[SA_START] * (s.frames - 2));
    v->end = v->first + 2 + (int)(m[SA_LENGTH] * (s.frames - v->first - 2));
    if (v->end > s.frames) v->end = s.frames;
    v->step = (double)s.rate / rate * exp2f(((kit ? 0 : note - 60) + sa_tune(m[SA_TUNE])) / 12.f);
    v->inverse = 1.0 / v->step;
    v->pos = v->first;
    if (m[SA_REVERSE] >= .5f) { v->pos = v->end - 1; v->step = -v->step; }
    v->velocity = 1.f + m[SA_VELOCITY] * (vel / 127.f - 1.f);
    v->fade_gain = 1;
    return 1;
}
void sa_choke(SaVoice *v, int delay) { v->fade = 1; v->fade_delay = delay; }

int sa_next(SaVoice *v, SaSource s, const float *m, float *out) {
    if (!s.pcm || v->end > s.frames) return 0;
    if (v->pos < v->first || v->pos >= v->end) {
        if (v->mode != SA_LOOP) return 0;
        double len = v->end - v->first;
        v->pos -= floor((v->pos - v->first) / len) * len;
    }
    if (v->fade) {
        if (v->fade_delay > 0) v->fade_delay--;
        else if ((v->fade_gain -= 1.f/64) <= 0) return 0;
    }
    int i = (int)v->pos, j = i+1 < v->end ? i+1 : i;
    float f = (float)(v->pos - i);
    float a = s.pcm[i*s.channels], b = s.pcm[j*s.channels];
    if (s.channels == 2) {
        a = .5f*(a + s.pcm[i*2+1]);
        b = .5f*(b + s.pcm[j*2+1]);
    }
    float tone = .012f + .988f*m[SA_TONE]*m[SA_TONE];
    v->low += tone * (a + f*(b-a) - v->low);
    /* Short fade at a crop or loop seam, including reversed playback. */
    double remaining = v->step > 0 ? v->end - v->pos : v->pos - v->first + 1;
    float fade = (float)(remaining * v->inverse);
    float edge = fade < 32 ? fade/32 : 1;
    if (v->mode == SA_LOOP) {
        float start = (float)((v->end - v->first - remaining) * v->inverse);
        if (start < 32) edge *= start > 0 ? start/32 : 0;
    }
    *out = v->low * v->velocity * v->fade_gain * edge * (m[SA_GAIN]*1.5f);
    v->pos += v->step;
    return 1;
}

/* ---- recorded kits ------------------------------------------------------------------------ */
static _Atomic(const int16_t *) kit_pcm[SA_PRESETS];
uint32_t sa_kit_frames(int p) { return p >= 0 && p < SA_PRESETS ? KIT_FRAMES[p] : 0; }
int sa_kit_set(int p, const int16_t *pcm, uint32_t frames) {
    if (!sa_kit_frames(p) || frames != KIT_FRAMES[p]) return 0;
    atomic_store_explicit(&kit_pcm[p], pcm, memory_order_release);
    return 1;
}
const int16_t *sa_kit_drop(int p) { return p >= 0 && p < SA_PRESETS ? atomic_exchange_explicit(&kit_pcm[p], 0, memory_order_acq_rel) : 0; }
int sa_kit_ready(int p) { return p >= 0 && p < SA_PRESETS && atomic_load_explicit(&kit_pcm[p], memory_order_acquire) != 0; }
SaSource sa_hit(int p, int pad, int vel, unsigned turn) {
    const int16_t *pcm = p >= 0 && p < SA_PRESETS ? atomic_load_explicit(&kit_pcm[p], memory_order_acquire) : 0;
    if (!pcm || pad < 0 || pad >= SA_PADS) return (SaSource){0};
    const SaHit *h = KIT_HITS + KIT_AT[p][pad], *end = KIT_HITS + KIT_AT[p][pad + 1];
    int layers = end[-1].layer + 1, want = layers == 1 ? 0 : layers == 2 ? vel > 72 : (vel > 48) + (vel > 92);
    while (h->layer != want) h++;
    int takes = 1;
    while (h + takes < end && h[takes].layer == want) takes++;
    h += turn % (unsigned)takes;
    return (SaSource){ 0, (int)h->frames, 2 - !h->stereo, SA_KIT_RATE, pcm + 2 * (size_t)h->at, layers };
}
/* 127 = 0 dB, 100 = -2.4, 64 = -7, 40 = -12 at the usual amount: ghost notes stay behind the beat */
float sa_velocity(float amount, int vel) { return powf((vel < 1 ? 1 : vel) / 127.f, 1.5f * amount); }
int sa_start_hit(SaVoice *v, SaSource s, int rate, int pad, int vel, const float *m) {
    if (pad < 0 || pad >= SA_PADS || !sa_start(v, s, rate, 1, sa_notes[pad], vel, m)) return 0;
    v->velocity = sa_velocity(m[SA_VELOCITY], vel);
    v->choke = sa_notes[pad] == 42 || sa_notes[pad] == 46 ? 1 : sa_notes[pad] == 36 ? 2 : 0;
    v->fade_step = 1.f / (.006f * rate);
    v->soft = 1;
    /* one velocity recorded: a soft hit is a little darker too, as on a drum */
    if (vel < 100 && s.layers == 1) { float a = vel / 100.f; v->soft = 1 - expf(-6.2831853f * (2200 + 15000 * a * a) / rate); }
    return 1;
}
static inline float at16(const SaSource *s, int i) { return s->pcm ? s->pcm[i] : s->pcm16[i] * (1.f / 32768); }
/* How many samples from here on, at most want, are clear of the cuts and of the ends of the recording:
 * those need no look at START, LENGTH, the loop's seam or the neighbours' limits. */
static int clear_run(const SaVoice *v, int want) {
    const double step = fabs(v->step), lo = v->first || v->step < 0 || v->mode == SA_LOOP ? v->first + 33 * step + 2 : 1, hi = v->end - 33 * step - 4;
    if (v->pos < lo || v->pos > hi) return 0;
    const double k = (v->step > 0 ? hi - v->pos : v->pos - lo) / step;
    return k >= want ? want : (int)k;
}
/* One kind of hit per copy of this loop, chosen before it starts: 16 bit or float, one or two channels,
 * tuned or not. On the R36 that is 4 to 10 times faster than deciding for every sample. */
static inline __attribute__((always_inline)) void run_hit(SaVoice *v, const float *restrict f32, const int16_t *restrict s16, int wide, int two, int tuned,
                                                          float tone, const float *restrict env, float gl, float gr, float *restrict l, float *restrict r, int n) {
#define AT(i) (s16 ? s16[i] * (1.f / 32768) : f32[i])
    float a = v->low, b = v->right;
    int64_t at = (int64_t)(v->pos * 4294967296.0); const int64_t step = (int64_t)(v->step * 4294967296.0);
    for (int k = 0; k < n; k++, at += step) {
        const int i = (int)(at >> 32) * wide;
        float x, y;
        if (tuned) {                    /* the same four point curve as below, as one weight per point */
            const float f = (float)(uint32_t)at * 0x1p-32f, h = .5f * f, wa = h * (f * (2 - f) - 1), wb = 1 + h * f * (3 * f - 5), wc = h * (1 + f * (4 - 3 * f)), wd = h * f * (f - 1);
            x = AT(i - wide) * wa + AT(i) * wb + AT(i + wide) * wc + AT(i + 2 * wide) * wd;
            y = two ? AT(i - wide + 1) * wa + AT(i + 1) * wb + AT(i + wide + 1) * wc + AT(i + 2 * wide + 1) * wd : x;
        } else { x = AT(i); y = two ? AT(i + 1) : x; }
        a += tone * (x - a); b = two ? b + tone * (y - b) : a;
        const float e = env ? env[k] : 1;
        l[k] += a * gl * e; r[k] += b * gr * e;
    }
    v->low = a; v->right = b; v->pos += n * v->step;
#undef AT
}
static void run_hits(SaVoice *v, const SaSource *s, float tone, const float *env, float gl, float gr, float *l, float *r, int n) {
    const int tuned = v->step != 1.0 || v->pos != (int)v->pos, two = s->channels == 2;
#define RUN(f, i, w, c, t) run_hit(v, f, i, w, c, t, tone, env, gl, gr, l, r, n)
    if (s->pcm)     { if (two) { if (tuned) RUN(s->pcm, 0, 2, 1, 1); else RUN(s->pcm, 0, 2, 1, 0); } else { if (tuned) RUN(s->pcm, 0, 1, 0, 1); else RUN(s->pcm, 0, 1, 0, 0); } }
    else            { if (two) { if (tuned) RUN(0, s->pcm16, 2, 1, 1); else RUN(0, s->pcm16, 2, 1, 0); } else { if (tuned) RUN(0, s->pcm16, 2, 0, 1); else RUN(0, s->pcm16, 2, 0, 0); } }
#undef RUN
}
int sa_render(SaVoice *v, SaSource s, const float *m, const float *env, float gl, float gr, float *l, float *r, int n) {
    if ((!s.pcm && !s.pcm16) || v->end > s.frames) return 0;
    const int two = s.channels == 2, wide = s.pcm ? s.channels : 2;             /* a kit file is stereo throughout */
    const float g = v->velocity * m[SA_GAIN] * 1.5f, t0 = .012f + .988f * m[SA_TONE] * m[SA_TONE], tone = t0 < v->soft ? t0 : v->soft;
    gl *= g; gr *= g;
    for (int j = 0; j < n; ) {
        if (v->pos < v->first || v->pos >= v->end) {
            if (v->mode != SA_LOOP) return j;
            double len = v->end - v->first;
            v->pos -= floor((v->pos - v->first) / len) * len;
        }
        /* most hits: played as recorded, nothing to work out between here and the end */
        int i = (int)v->pos, run = v->end - 33 - i;
        if (v->step == 1.0 && v->pos == i && run > 0 && !v->fade && v->mode != SA_LOOP && tone > .999f && (!v->first || i >= v->first + 32)) {
            if (run > n - j) run = n - j;
            if (s.pcm16) {
                const int16_t *q = s.pcm16 + 2 * (size_t)i; const float a = gl / 32768, b = gr / 32768;
                if (env) for (int k = 0; k < run; k++) { l[j + k] += q[2 * k] * a * env[j + k]; r[j + k] += q[2 * k + 1] * b * env[j + k]; }
                else for (int k = 0; k < run; k++) { l[j + k] += q[2 * k] * a; r[j + k] += q[2 * k + 1] * b; }
            } else {
                const float *q = s.pcm + wide * (size_t)i; const int o = two;
                for (int k = 0; k < run; k++) { float e = env ? env[j + k] : 1; l[j + k] += q[wide * k] * gl * e; r[j + k] += q[wide * k + o] * gr * e; }
            }
            v->low = at16(&s, (i + run - 1) * wide); v->right = at16(&s, (i + run - 1) * wide + two);      /* TONE may move next */
            v->pos += run; j += run;
            continue;
        }
        if (!v->fade && (run = clear_run(v, n - j)) > 0) {
            run_hits(v, &s, tone, env ? env + j : 0, gl, gr, l + j, r + j, run);
            j += run;
            continue;
        }
        float e = env ? env[j] : 1;
        if (v->fade) {
            if (v->fade_delay > 0) v->fade_delay--;
            else if ((v->fade_gain -= v->fade_step) <= 0) return j;
            e *= v->fade_gain;
        }
        /* four point curve between the samples, so TUNE does not dull or roughen the sound */
        float f = (float)(v->pos - i), x[2];
        int i0 = i > v->first ? i - 1 : i, i2 = i + 1 < v->end ? i + 1 : i, i3 = i + 2 < v->end ? i + 2 : i2;
        for (int c = 0; c <= two; c++) {
            float a = at16(&s, i0 * wide + c), b = at16(&s, i * wide + c), d = at16(&s, i2 * wide + c), h = at16(&s, i3 * wide + c);
            x[c] = b + .5f * f * (d - a + f * (2 * a - 5 * b + 4 * d - h + f * (3 * (b - d) + h - a)));
        }
        if (!two) x[1] = x[0];
        v->low += tone * (x[0] - v->low); v->right += tone * (x[1] - v->right);
        /* short fades where the sound was cut: at START, at LENGTH, at a loop's seam */
        double left = v->step > 0 ? v->end - v->pos : v->pos - v->first + 1, past = v->end - v->first - left;
        float edge = (float)(left * v->inverse); edge = edge < 32 ? edge / 32 : 1;
        if (v->mode == SA_LOOP || v->first || v->step < 0) { float a = (float)(past * v->inverse); if (a < 32) edge *= a / 32; }
        e *= edge;
        l[j] += v->low * gl * e; r[j] += v->right * gr * e;
        v->pos += v->step; j++;
    }
    return n;
}
