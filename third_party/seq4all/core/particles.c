/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * BUBBLES / PARTICLES: a 2-D physics box. A particle that touches a wall, the floor, a peg or another particle
 * plays a note: the pitch from where it touched (the floor is a keyboard in the scale), the velocity from how
 * hard, the length from its type. A cap on notes per beat and a cooldown per particle keep a synth happy. */
#include "s4a.h"
#include "ui.h"

#define NP 24
#define X0 6.0f
#define X1 234.0f
#define Y0 (float)(CY + 18)
#define Y1 (float)(CB - 10)
enum { PT_BUBBLE, PT_MARBLE, PT_SPARK, PT_DRUM, PT_COMET, PT_SEED, NPT };
enum { W_BOX, W_PLINKO, W_ORBIT, W_WIND, W_ZEROG, W_RAIN, NW };
static const char *const PT_N[NPT][2] = {{"BUBBLE", "BUBBLE"}, {"MARBLE", "MARBLE"}, {"SPARK", "SPARK"}, {"DRUM BALL", "DRUM BALL"},
                                         {"COMET", "COMET"}, {"SEED", "SEED"}};
static const char *const W_N[NW][2] = {{"BOX", "BOX"}, {"PLINKO", "GALTON BOARD"}, {"ORBIT", "ORBIT"}, {"WIND", "WIND TUNNEL"},
                                       {"SPACE", "ZERO-G"}, {"RAIN", "RAIN"}};
static const float PT_R[NPT] = {9, 6, 3, 7, 5, 5}, PT_G[NPT] = {-0.35f, 1, 0.6f, 1, 0, 0.8f}, PT_DRAG[NPT] = {0.9f, 0.05f, 0.02f, 0.05f, 0, 0.1f};
static const uint16_t PT_LEN[NPT] = {PPQN * 2, PPQN / 2, P16 / 2, P16, PPQN / 2, P16};

typedef struct { float x, y, vx, vy; uint8_t type, alive, life; uint16_t cool; uint32_t flash; float ang; int8_t ring; } Pt;
static Pt pt[NP];
typedef struct { uint8_t count, type, world, octaves; int8_t grav, bounce, energy; } BCfg;
static BCfg BC = {5, PT_MARBLE, W_BOX, 2, 50, 65, 40};
static uint32_t last_ms, tok_p;
static float tokens = 2;              /* a token bucket: notes spread evenly instead of bunching */
static int pegs_n;
static float pegs[48][2];

static const TrickDef BT[NTRICK] = {
    {"EXPLODE", "EXPLOSION", TK_ONESHOT, {{"POWER", "IMPULSE"}, {0}, {0}, {0}}, {10}, {100}, {60}, RGB(255, 120, 60)},
    {"NEXT TYPE", "MUTATE TYPE", TK_ONESHOT, {{0}}, {0}, {0}, {0}, RGB(80, 180, 255)},
    {"SHAKE", "SHAKE", TK_LATCH, {{"POWER", "IMPULSE"}, {0}, {0}, {0}}, {5}, {100}, {40}, RGB(255, 200, 40)},
    {"WIND", "WIND", TK_LATCH, {{"BLOW", "FORCE"}, {"GUSTS", "GUSTS"}, {0}, {0}}, {-100, 0}, {100, 100}, {60, 30}, RGB(170, 110, 255)},
    {"PEGS", "PEGS", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(60, 210, 120)},
    {"FLIP", "INVERT GRAVITY", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(255, 90, 170)},
    {"MAGNET", "ATTRACTOR", TK_LATCH, {{"PULL", "FORCE"}, {0}, {0}, {0}}, {-100}, {100}, {60}, RGB(255, 150, 200)},
    {"IN TIME", "QUANTISE", TK_LATCH, {{"GRID", "GRID"}, {0}, {0}, {0}}, {0}, {2}, {1}, RGB(0, 200, 230)},
};
static int bt_on(int t) { return E_BUBBLES.ts[t].on; }
static int bt_p(int t, int k) { return E_BUBBLES.ts[t].p[k]; }

static float frand(void) { return (float)rnd_n(10000) / 10000.0f; }
static void build_pegs(void)
{
    pegs_n = 0;
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 9 && pegs_n < 48; c++) {
            float x = 22 + c * 25 + (r % 2) * 12.5f, y = Y0 + 30 + r * 24;
            if (x > X1 - 8) continue;
            pegs[pegs_n][0] = x;
            pegs[pegs_n][1] = y;
            pegs_n++;
        }
}
static int pegs_active(void) { return BC.world == W_PLINKO || bt_on(TR_EDIT); }

static void spawn(float x, float y, int type)
{
    for (int i = 0; i < NP; i++)
        if (!pt[i].alive) {
            float sp = 40 + BC.energy * 2.0f;
            pt[i] = (Pt){x, y, (frand() - 0.5f) * sp, (frand() - 0.3f) * sp, (uint8_t)type, 1, 6, 0, 0, frand() * 6.28f, -1};
            return;
        }
}
static int alive_count(void)
{
    int n = 0;
    for (int i = 0; i < NP; i++) n += pt[i].alive;
    return n;
}

/* ------------------------------------------------------------------ notes --- */
static int pitch_at(float u, int type)               /* u 0..1 across the range */
{
    u = CLAMP(u, 0.0f, 0.999f);
    int base = 48 - (BC.octaves > 2 ? 12 : 0);
    if (type == PT_BUBBLE && H.ntones) {             /* bubbles sing chord tones */
        int n = H.ntones, k = (int)(u * (float)(n * BC.octaves));
        int pc = H.tones[k % n];
        return base + 12 * (k / n) + ((pc - base % 12) + 12) % 12;
    }
    const Scale *s = &SCALES[H.scale];
    int k = (int)(u * (float)(s->n * BC.octaves));
    return scale_degree_note(H.key, H.scale, k, base / 12 - (H.key > 6 ? 1 : 0));
}
static void hit(Pt *p, float u, float speed, int surface)   /* surface: 0 floor, 1 wall, 2 ceiling, 3 peg/particle */
{
    if (p->cool || !T.running || !E_BUBBLES.running) { p->flash = now_ms; return; }
    out_src = SRC_BUBBLES;
    if (speed < (surface == 3 ? 30 : 20)) return;   /* tiny rattles stay silent */
    uint32_t now = clock_now();                      /* ENERGY 40: about 4 notes a beat on average, 100: 8 */
    tokens += (float)(uint32_t)(now - tok_p) * (2 + BC.energy * 0.06f) / PPQN;
    tok_p = now;
    if (tokens > 2) tokens = 2;
    if (tokens < 1) return;
    tokens -= 1;
    int vel = CLAMP((int)(speed * 0.45f) + 25, 20, 127);
    p->cool = 70;
    p->flash = now_ms;
    uint32_t at = clock_gen();
    if (bt_on(TR_SEQ)) {
        static const uint16_t q[3] = {P16 * 2, P16, P16 / 2};
        uint32_t g = q[bt_p(TR_SEQ, 0) % 3];
        at = (at / g + 1) * g;
    }
    if (p->type == PT_DRUM) {
        int v = surface == 0 ? DV_KICK : surface == 1 ? DV_SNARE : surface == 2 ? DV_CH : DV_PERC1;
        out_drum(v, vel, at, P16);
        return;
    }
    out_note(PART_BUBBLES, pitch_at(u, p->type), vel, at, PT_LEN[p->type]);
    if (p->type == PT_SPARK && p->life) p->life--;
    if (p->type == PT_SEED && alive_count() < BC.count + 4 && alive_count() < NP) spawn(p->x, p->y, PT_SEED);
}

/* ------------------------------------------------------------------ physics --- */
static void step(float dt)
{
    float g = BC.grav * 4.0f * (bt_on(TR_GLO) ? -1 : 1), e = 0.25f + BC.bounce * 0.0075f;
    if (BC.world == W_ZEROG || BC.world == W_ORBIT) g = 0;
    float wind = BC.world == W_WIND ? 60.0f : 0;
    if (bt_on(TR_LFO)) wind += bt_p(TR_LFO, 0) * 2.0f + (frand() - 0.5f) * bt_p(TR_LFO, 1) * 4.0f;
    float cx = (X0 + X1) / 2, cy = (Y0 + Y1) / 2;
    for (int i = 0; i < NP; i++) {
        Pt *p = &pt[i];
        if (!p->alive) continue;
        int t = p->type;
        float r = PT_R[t];
        if (p->cool) p->cool = (uint16_t)(p->cool > dt * 1000 ? p->cool - (uint16_t)(dt * 1000) : 0);
        if (t == PT_COMET || BC.world == W_ORBIT) {   /* a pull to the centre: orbits */
            float dx = cx - p->x, dy = cy - p->y, d = s4_sqrtf(dx * dx + dy * dy) + 8;
            p->vx += dx / d * 220 * dt;
            p->vy += dy / d * 220 * dt;
            int ring = (int)(d / 22);
            if (p->ring >= 0 && ring != p->ring) hit(p, (float)ring / 4.0f, s4_sqrtf(p->vx * p->vx + p->vy * p->vy), 3);
            p->ring = (int8_t)ring;
        }
        if (bt_on(TR_ARP)) {
            float dx = cx - p->x, dy = cy - p->y, d = s4_sqrtf(dx * dx + dy * dy) + 10;
            p->vx += dx / d * bt_p(TR_ARP, 0) * 4 * dt;
            p->vy += dy / d * bt_p(TR_ARP, 0) * 4 * dt;
        }
        p->vy += g * PT_G[t] * dt;
        p->vx += wind * dt * (t == PT_BUBBLE ? 1.5f : 0.6f);
        float drag = 1.0f - PT_DRAG[t] * dt;
        p->vx *= drag;
        p->vy *= drag;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        float sp = s4_sqrtf(p->vx * p->vx + p->vy * p->vy);
        if (sp > 400) { p->vx *= 400 / sp; p->vy *= 400 / sp; }
        if (BC.world == W_WIND) {
            if (p->x < X0 - r) p->x = X1 + r;
            if (p->x > X1 + r) p->x = X0 - r;
        } else {
            if (p->x < X0 + r) { p->x = X0 + r; hit(p, (p->y - Y0) / (Y1 - Y0), -p->vx, 1); p->vx = -p->vx * e; }
            if (p->x > X1 - r) { p->x = X1 - r; hit(p, 1 - (p->y - Y0) / (Y1 - Y0), p->vx, 1); p->vx = -p->vx * e; }
        }
        if (p->y > Y1 - r) {
            p->y = Y1 - r;
            hit(p, (p->x - X0) / (X1 - X0), p->vy, 0);
            p->vy = -p->vy * e;
            if (BC.world == W_PLINKO || BC.world == W_RAIN || (t == PT_SPARK && !p->life)) {
                if (BC.world == W_RAIN || (t == PT_SPARK && !p->life)) p->alive = 0;
                else { p->x = cx + (frand() - 0.5f) * 30; p->y = Y0 + r; p->vx = (frand() - 0.5f) * 20; p->vy = 0; }
            }
        }
        if (p->y < Y0 + r) { p->y = Y0 + r; hit(p, (p->x - X0) / (X1 - X0), -p->vy, 2); p->vy = -p->vy * e; }
        if (pegs_active())
            for (int k = 0; k < pegs_n; k++) {
                float dx = p->x - pegs[k][0], dy = p->y - pegs[k][1], d2 = dx * dx + dy * dy, rr = r + 3;
                if (d2 >= rr * rr || d2 < 0.01f) continue;
                float d = s4_sqrtf(d2), nx = dx / d, ny = dy / d, vn = p->vx * nx + p->vy * ny;
                p->x = pegs[k][0] + nx * rr;
                p->y = pegs[k][1] + ny * rr;
                if (vn < 0) {
                    hit(p, 1 - (pegs[k][1] - Y0) / (Y1 - Y0) * 0.8f + (pegs[k][0] - X0) / (X1 - X0) * 0.2f, -vn, 3);
                    p->vx -= (1 + e) * vn * nx;
                    p->vy -= (1 + e) * vn * ny;
                }
            }
    }
    for (int i = 0; i < NP; i++) {                   /* particles bump each other */
        Pt *a = &pt[i];
        if (!a->alive) continue;
        for (int j = i + 1; j < NP; j++) {
            Pt *b = &pt[j];
            if (!b->alive) continue;
            float dx = b->x - a->x, dy = b->y - a->y, rr = PT_R[a->type] + PT_R[b->type], d2 = dx * dx + dy * dy;
            if (d2 >= rr * rr || d2 < 0.01f) continue;
            float d = s4_sqrtf(d2), nx = dx / d, ny = dy / d, ov = (rr - d) / 2;
            a->x -= nx * ov; a->y -= ny * ov; b->x += nx * ov; b->y += ny * ov;
            float vn = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
            if (vn < 0) {
                float imp = -(1 + e) * vn / 2;
                a->vx -= imp * nx; a->vy -= imp * ny; b->vx += imp * nx; b->vy += imp * ny;
                hit(a, ((a->x + b->x) / 2 - X0) / (X1 - X0), -vn, 3);
            }
        }
    }
}

/* ENERGY is heat: on every beat the floor kicks the particles that came to rest, like a speaker cone, so the
 * box keeps playing in time; 0 lets them settle and go quiet. Weightless worlds get a nudge instead. */
static void pump(void)
{
    if (!BC.energy) return;
    float target = 40 + BC.energy * 2.6f;
    int flip = bt_on(TR_GLO), weightless = BC.world == W_ZEROG || BC.world == W_ORBIT || !BC.grav;
    for (int i = 0; i < NP; i++) {
        Pt *p = &pt[i];
        if (!p->alive) continue;
        float r = PT_R[p->type], sp = s4_sqrtf(p->vx * p->vx + p->vy * p->vy);
        if (sp > target * 0.45f) continue;
        if (weightless) {
            float a = frand() * 6.283f;
            p->vx += s4_cosf(a) * target * 0.7f;
            p->vy += s4_sinf(a) * target * 0.7f;
        } else if (!flip ? p->y >= Y1 - r - 1.5f : p->y <= Y0 + r + 1.5f) {
            p->vy = (flip ? 1 : -1) * target * (0.75f + frand() * 0.5f);
            p->vx += (frand() - 0.5f) * target * 0.6f;
        }
    }
}

static void b_bg(uint32_t ms)
{
    if (!last_ms) last_ms = ms;
    uint32_t d = ms - last_ms;
    last_ms = ms;
    if (d > 60) d = 60;
    if (!E_BUBBLES.running && cur_mode != M_BUBBLES) return;
    int n = alive_count();                           /* keep the count */
    if (BC.world == W_RAIN) {
        if (n < BC.count && rnd_n(1000) < d * 8) spawn(X0 + 10 + frand() * (X1 - X0 - 20), Y0 + 10, BC.type);
    } else if (n < BC.count) {
        spawn(X0 + 20 + frand() * (X1 - X0 - 40), Y0 + 20 + frand() * 40, BC.type);
    } else if (n > BC.count) {
        for (int i = 0; i < NP; i++) if (pt[i].alive) { pt[i].alive = 0; break; }
    }
    if (bt_on(TR_ENV) && T.running && clock_now() % PPQN < 8) {
        static uint32_t last_shake;
        if (clock_now() / PPQN != last_shake) {
            last_shake = clock_now() / PPQN;
            for (int i = 0; i < NP; i++) if (pt[i].alive) { pt[i].vx += (frand() - 0.5f) * bt_p(TR_ENV, 0) * 6; pt[i].vy -= frand() * bt_p(TR_ENV, 0) * 5; }
        }
    }
    if (T.running && E_BUBBLES.running) {
        static uint32_t last_beat = 0xFFFFFFFF;
        uint32_t beat = clock_now() / (BC.energy > 75 ? PPQN / 2 : PPQN);   /* hot: every 8th */
        if (beat != last_beat) { last_beat = beat; pump(); }
    }
    for (uint32_t t = 0; t < d; t += 4) step(0.004f);
}

static void b_trick(int t, int ev)
{
    if (ev != TEV_PRESS) return;
    if (t == TR_FX) {
        float cx = (X0 + X1) / 2, cy = (Y0 + Y1) / 2;
        for (int i = 0; i < NP; i++) {
            if (!pt[i].alive) continue;
            float dx = pt[i].x - cx, dy = pt[i].y - cy, d = s4_sqrtf(dx * dx + dy * dy) + 5;
            pt[i].vx += dx / d * bt_p(TR_FX, 0) * 5;
            pt[i].vy += dy / d * bt_p(TR_FX, 0) * 5;
        }
    }
    if (t == TR_SEL) {
        BC.type = (uint8_t)((BC.type + 1) % NPT);
        for (int i = 0; i < NP; i++) if (pt[i].alive) { pt[i].type = BC.type; pt[i].life = 6; }
        toast(PT_N[BC.type][S.nerd], "");
    }
}
static void b_input(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup)
{
    int v;
    if (in->enc[E_SELECT]) { v = BC.type; enc_wrap(&v, in->enc[E_SELECT], NPT); BC.type = (uint8_t)v; }
    if (in->enc[E_ALGO]) { v = BC.world; enc_wrap(&v, in->enc[E_ALGO], NW); BC.world = (uint8_t)v; }
    if (in->enc[E_PRESET]) { v = BC.octaves; enc_add(&v, in->enc[E_PRESET], 1, 4); BC.octaves = (uint8_t)v; }
    if (in->enc[E_K1]) { v = BC.count; enc_add(&v, in->enc[E_K1], 0, NP); BC.count = (uint8_t)v; }
    if (in->enc[E_K2]) { v = BC.grav; enc_add(&v, in->enc[E_K2] * 5, -100, 100); BC.grav = (int8_t)v; }
    if (in->enc[E_K3]) { v = BC.bounce; enc_add(&v, in->enc[E_K3] * 5, 0, 100); BC.bounce = (int8_t)v; }
    if (in->enc[E_K4]) { v = BC.energy; enc_add(&v, in->enc[E_K4] * 5, 0, 100); BC.energy = (int8_t)v; }
    if (pressed & BIT(B_REC)) capture_to_steps(SRC_BUBBLES, BC.type == PT_DRUM);
    for (int k = 0; k < NKEYS; k++) {
        if (!(kdown & BIT(k))) continue;
        int w = white_index(k), b = black_index(k);
        if (w >= 0) {
            if (alive_count() >= NP) for (int i = 0; i < NP; i++) if (pt[i].alive) { pt[i].alive = 0; break; }
            spawn(X0 + 8 + (X1 - X0 - 16) * (float)w / 15.0f, Y0 + 10, BC.type);
            if (BC.count < alive_count()) BC.count = (uint8_t)alive_count();
        }
        if (b >= 0 && b < NPT) BC.type = (uint8_t)b;
        if (b == 6) { for (int i = 0; i < NP; i++) if (pt[i].alive) { pt[i].alive = 0; break; } if (BC.count) BC.count--; }
        if (b == 7) { for (int i = 0; i < NP; i++) pt[i].alive = 0; BC.count = 0; }
    }
    (void)released; (void)kup;
}

static void b_draw(void)
{
    char sub[24];
    s4_fmt(sub, 24, "%s " CH_TIMES "%d", PT_N[BC.type][S.nerd], alive_count());
    ui_header(W_N[BC.world][S.nerd], sub, RGB(40, 200, 200));
    int yb = (int)Y0 - 2, hb = (int)(Y1 - Y0) + 6;
    if (gfx_rows(yb, hb)) {
        gfx_round(4, yb, 232, hb, 8, TH->dark ? RGB(10, 30, 50) : WHITE, TH->dark ? 120 : 70);
        gfx_round_line(4, yb, 232, hb, 8, WHITE, 140);
    }
    if (gfx_rows((int)Y1 - 2, 10)) {                 /* the floor is a keyboard */
        const Scale *s = &SCALES[H.scale];
        int n = s->n * BC.octaves;
        for (int k = 0; k < n; k++) {
            int x = (int)X0 + k * (int)(X1 - X0) / n, w = (int)(X1 - X0) / n - 1;
            gfx_fill_a(x, (int)Y1 + 1, MAX(1, w), 3, k % s->n == 0 ? TH->accent : TH->accent2, k % s->n == 0 ? 230 : 120);
        }
    }
    if (pegs_active())
        for (int k = 0; k < pegs_n; k++) gfx_bubble((int)pegs[k][0], (int)pegs[k][1], 3, TH->accent2);
    for (int i = 0; i < NP; i++) {
        Pt *p = &pt[i];
        if (!p->alive) continue;
        int x = (int)p->x, y = (int)p->y, r = (int)PT_R[p->type];
        if (!gfx_rows(y - r - 8, 2 * r + 16)) continue;
        int fl = now_ms - p->flash < 160;
        uint16_t c = theme_track_color(i % 8);
        if (fl) gfx_glow(x, y, r + 8, WHITE, 200);
        switch (p->type) {
        case PT_BUBBLE: gfx_soap(x, y, r, 200); gfx_ring(x, y, r, 1, c, 120); break;
        case PT_SPARK: gfx_sparkle(x, y, r + 3, lighten(c, 80), 255); break;
        case PT_DRUM: gfx_bubble(x, y, r, RGB(255, 110, 70)); gfx_fill(x - 2, y - 1, 5, 2, WHITE); break;
        case PT_COMET: gfx_line(x, y, x - (int)(p->vx * 0.05f), y - (int)(p->vy * 0.05f), c, 160); gfx_bubble(x, y, r, c); break;
        case PT_SEED: gfx_bubble(x, y, r, RGB(120, 210, 60)); break;
        default: gfx_bubble(x, y, r, c); break;
        }
    }
}
static void b_knobs(KnobBar *kb)
{
    if (app_trick_held() >= 0) return;
    kb->color = RGB(40, 200, 200);
    ui_knob_int(kb, 0, NN("HOW MANY", "COUNT"), BC.count, 0, NP);
    ui_knob_int(kb, 1, "GRAVITY", BC.grav, -100, 100);
    ui_knob_int(kb, 2, NN("BOUNCE", "ELASTIC"), BC.bounce, 0, 100);
    ui_knob_int(kb, 3, "ENERGY", BC.energy, 0, 100);
}
static void b_help(const char **l, int *n)
{
    static const char *const H0[] = {"#BUBBLES", "K1 how many K2 gravity K3 bounce K4 energy", "SELECT type  ALGO world  PRESET octaves",
        "white keys: drop one there", "black 1-6: type  7: remove one  8: clear", "every touch plays a note; the floor is",
        "a keyboard in the scale; REC into STEPS", "#TRICKS", "FX explode SEL next type ENV shake LFO wind", "EDIT pegs GLO flip ARP magnet SEQ in time"};
    static const char *const H1[] = {"#PARTICLES", "K1 count K2 gravity K3 restitution K4 energy", "SELECT type  ALGO world  PRESET range",
        "white: spawn at x   black 1-6: type", "B7 remove  B8 clear   REC: capture", "collisions trigger notes: x = pitch,",
        "impact speed = velocity, type = length", "#TRICKS", "FX explosion SEL mutate ENV shake LFO wind", "EDIT pegs GLO invert g ARP attractor SEQ quantise"};
    const char *const *h = S.nerd ? H1 : H0;
    for (int i = 0; i < 10; i++) l[i] = h[i];
    *n = 10;
}
static void b_leds(uint32_t *btn, uint32_t *keys)
{
    if (BC.type < NPT) *keys |= BIT(BLACK_KEY[BC.type]);
    for (int i = 0; i < NP; i++)
        if (pt[i].alive && now_ms - pt[i].flash < 120) *keys |= BIT(WHITE_KEY[CLAMP((int)((pt[i].x - X0) / (X1 - X0) * 16), 0, 15)]);
    (void)btn;
}
static int b_save(uint8_t *b, int max) { if (max < (int)sizeof BC) return 0; memcpy(b, &BC, sizeof BC); return (int)sizeof BC; }
static void b_load(const uint8_t *b, int n) { if (n == (int)sizeof BC) { memcpy(&BC, b, sizeof BC); BC.type %= NPT; BC.world %= NW; } }
static void b_init(void) { build_pegs(); }

Engine E_BUBBLES = {"BUBBLES", "PARTICLES", SRC_BUBBLES, 0, BT, {{0}}, b_init, 0, 0, 0, b_bg, b_input, b_knobs, b_draw,
                    b_trick, 0, b_help, b_save, b_load, b_leds};

#ifdef S4A_VIEW
#include "s4a_view.h"
void particles_view(S4APartView *v)
{
    memset(v, 0, sizeof *v);
    for (int i = 0; i < NP; i++) {
        Pt *p = &pt[i];
        S4APtView *o = &v->pt[i];
        o->x = p->x; o->y = p->y; o->vx = p->vx; o->vy = p->vy;
        o->type = p->type; o->alive = p->alive; o->life = p->life;
        o->flash = p->flash && now_ms - p->flash < 160;
    }
    v->n = NP;
    v->count = BC.count; v->type = BC.type; v->world = BC.world; v->octaves = BC.octaves;
    v->grav = BC.grav; v->bounce = BC.bounce; v->energy = BC.energy;
    v->pegs_n = (uint8_t)pegs_n;
    for (int i = 0; i < pegs_n && i < 48; i++) { v->pegs[i][0] = pegs[i][0]; v->pegs[i][1] = pegs[i][1]; }
    v->running = E_BUBBLES.running;
}
void particles_wind(float vx, float vy)
{
    for (int i = 0; i < NP; i++)
        if (pt[i].alive) { pt[i].vx += vx; pt[i].vy += vy; }
}
void particles_gravity(int g) { BC.grav = (int8_t)CLAMP(g, -100, 100); }
void particles_clear(void)
{
    for (int i = 0; i < NP; i++) pt[i].alive = 0;
}
void particles_remove_one(void)
{
    for (int i = 0; i < NP; i++)
        if (pt[i].alive) { pt[i].alive = 0; return; }
}
void particles_fill(void)
{
    int want = BC.count > NP ? NP : BC.count;
    for (int i = 0; i < NP && alive_count() < want; i++)
        spawn(X0 + 12 + frand() * (X1 - X0 - 24), Y0 + 12 + frand() * (Y1 - Y0 - 24), BC.type % NPT);
}
#endif
