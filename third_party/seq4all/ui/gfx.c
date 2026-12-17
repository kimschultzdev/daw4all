/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * gfx: band renderer primitives (see gfx.h). Everything is drawn in code: no images. */
#include "gfx.h"
#include "s4a.h"

static uint16_t *g_buf;
static int g_y0, g_y1;                       /* band rows [g_y0, g_y1) */

void gfx_band(uint16_t *buf, int y0, int h) { g_buf = buf; g_y0 = y0; g_y1 = y0 + h; }
int gfx_band_y0(void) { return g_y0; }
int gfx_band_h(void) { return g_y1 - g_y0; }
int gfx_rows(int y, int h) { return y < g_y1 && y + h > g_y0; }

/* ------------------------------------------------------------------ colour --- */
uint16_t mix565(uint16_t a, uint16_t b, int t)
{
    if (t <= 0) return a;
    if (t >= 255) return b;
    int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
    int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    ar += ((br - ar) * t + 127) / 255;
    ag += ((bg - ag) * t + 127) / 255;
    ab += ((bb - ab) * t + 127) / 255;
    return (uint16_t)((ar << 11) | (ag << 5) | ab);
}
uint16_t lighten(uint16_t c, int t) { return mix565(c, WHITE, t); }
uint16_t darken(uint16_t c, int t) { return mix565(c, BLACK, t); }
uint16_t hsv565(int h, int s, int v)
{
    h %= 360;
    if (h < 0) h += 360;
    int region = h / 60, rem = (h % 60) * 255 / 60;
    int p = v * (255 - s) / 255, q = v * (255 - s * rem / 255) / 255, t = v * (255 - s * (255 - rem) / 255) / 255;
    int r, g, b;
    switch (region) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
    return RGB(r, g, b);
}

static inline void put(int x, int y, uint16_t c, int a)
{
    if (a <= 0 || x < 0 || x >= 240 || y < g_y0 || y >= g_y1) return;
    uint16_t *p = g_buf + (y - g_y0) * 240 + x;
    *p = a >= 255 ? c : mix565(*p, c, a);
}
void gfx_px(int x, int y, uint16_t c, int a) { put(x, y, c, a); }
static inline void span(int x0, int x1, int y, uint16_t c, int a)   /* [x0, x1) on row y (already in band) */
{
    if (x0 < 0) x0 = 0;
    if (x1 > 240) x1 = 240;
    if (x0 >= x1 || a <= 0) return;
    uint16_t *p = g_buf + (y - g_y0) * 240 + x0;
    if (a >= 255)
        for (int x = x0; x < x1; x++) *p++ = c;
    else
        for (int x = x0; x < x1; x++, p++) *p = mix565(*p, c, a);
}
static inline int clip_rows(int y, int h, int *r0, int *r1)
{
    *r0 = y < g_y0 ? g_y0 : y;
    *r1 = y + h > g_y1 ? g_y1 : y + h;
    return *r0 < *r1;
}
static inline float cov(float d) { return d >= 0.5f ? 0.0f : d <= -0.5f ? 1.0f : 0.5f - d; }

/* ------------------------------------------------------------------ rectangles --- */
void gfx_clear(uint16_t c) { for (int i = 0; i < 240 * (g_y1 - g_y0); i++) g_buf[i] = c; }
void gfx_fill(int x, int y, int w, int h, uint16_t c) { gfx_fill_a(x, y, w, h, c, 255); }
void gfx_fill_a(int x, int y, int w, int h, uint16_t c, int a)
{
    int r0, r1;
    if (w <= 0 || !clip_rows(y, h, &r0, &r1)) return;
    for (int r = r0; r < r1; r++) span(x, x + w, r, c, a);
}
void gfx_vgrad(int x, int y, int w, int h, uint16_t c0, uint16_t c1, int a)
{
    int r0, r1;
    if (w <= 0 || h <= 0 || !clip_rows(y, h, &r0, &r1)) return;
    for (int r = r0; r < r1; r++) span(x, x + w, r, mix565(c0, c1, h > 1 ? (r - y) * 255 / (h - 1) : 0), a);
}
void gfx_hgrad(int x, int y, int w, int h, uint16_t c0, uint16_t c1, int a)
{
    int r0, r1;
    if (w <= 0 || !clip_rows(y, h, &r0, &r1)) return;
    for (int r = r0; r < r1; r++)
        for (int i = 0; i < w; i++) put(x + i, r, mix565(c0, c1, w > 1 ? i * 255 / (w - 1) : 0), a);
}

/* rounded rectangle by its signed distance: crisp straight edges, antialiased corners */
static float rr_sd(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = s4_fabsf(px - cx) - (hw - r), qy = s4_fabsf(py - cy) - (hh - r);
    if (qx > 0 && qy > 0) return s4_sqrtf(qx * qx + qy * qy) - r;
    return (qx > qy ? qx : qy) - r;
}
static void round_rows(int x, int y, int w, int h, int r, uint16_t c0, uint16_t c1, int a, int outline)
{
    int r0, r1;
    if (w <= 0 || h <= 0 || !clip_rows(y, h, &r0, &r1)) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    float cx = x + w * 0.5f, cy = y + h * 0.5f, hw = w * 0.5f, hh = h * 0.5f;
    for (int row = r0; row < r1; row++) {
        uint16_t c = c0 == c1 ? c0 : mix565(c0, c1, h > 1 ? (row - y) * 255 / (h - 1) : 0);
        int in_corner = row < y + r || row >= y + h - r;
        if (!outline && !in_corner) { span(x, x + w, row, c, a); continue; }
        if (outline && !in_corner) {                 /* the straight sides */
            put(x, row, c, a);
            put(x + w - 1, row, c, a);
            if (row == y || row == y + h - 1) span(x + 1, x + w - 1, row, c, a);
            continue;
        }
        for (int i = 0; i < w; i++) {
            int px = x + i;
            if (!outline && i >= r && i < w - r) { put(px, row, c, a); continue; }
            float d = rr_sd(px + 0.5f, row + 0.5f, cx, cy, hw, hh, (float)r);
            float k = outline ? (cov(d) - cov(d + 1.0f)) : cov(d);
            if (k > 0.0f) put(px, row, c, (int)(a * k));
        }
    }
}
void gfx_round(int x, int y, int w, int h, int r, uint16_t c, int a) { round_rows(x, y, w, h, r, c, c, a, 0); }
void gfx_round_grad(int x, int y, int w, int h, int r, uint16_t c0, uint16_t c1, int a) { round_rows(x, y, w, h, r, c0, c1, a, 0); }
void gfx_round_line(int x, int y, int w, int h, int r, uint16_t c, int a) { round_rows(x, y, w, h, r, c, c, a, 1); }

void gfx_glass(int x, int y, int w, int h, int r, uint16_t tint, int a)
{
    if (!gfx_rows(y - 2, h + 6)) return;
    gfx_round(x + 1, y + 3, w, h, r, BLACK, a / 5);                     /* soft shadow */
    gfx_round_grad(x, y, w, h, r, lighten(tint, 170), tint, a);         /* body */
    gfx_round_grad(x + 2, y + 1, w - 4, h / 2, r > 2 ? r - 1 : r, WHITE, lighten(tint, 120), a * 2 / 5);   /* shine */
    gfx_round_line(x, y, w, h, r, WHITE, MIN(255, a + 60));
}

void gfx_pill(int x, int y, int w, int h, uint16_t c, int lit)
{
    if (!gfx_rows(y - 3, h + 7)) return;
    int r = h / 2;
    if (lit) gfx_round(x - 2, y - 2, w + 4, h + 4, r + 2, lighten(c, 80), 110);
    gfx_round(x, y + 2, w, h, r, BLACK, 50);
    gfx_round_grad(x, y, w, h, r, lighten(c, 50), darken(c, 30), 255);
    gfx_ellipse(x + w / 2, y + h - h / 4, w / 2 - 2, h / 4, lighten(c, 110), 90);   /* the jelly's inner glow */
    gfx_round_grad(x + 2, y + 1, w - 4, h / 2, r - 1, WHITE, lighten(c, 90), 170);   /* the shine */
    gfx_round_line(x, y, w, h, r, darken(c, 90), 170);
}

/* ------------------------------------------------------------------ circles --- */
void gfx_circle(int cx, int cy, int r, uint16_t c, int a)
{
    int r0, r1;
    if (r <= 0 || !clip_rows(cy - r - 1, 2 * r + 3, &r0, &r1)) return;
    float rf = (float)r;
    for (int y = r0; y < r1; y++) {
        float dy = y + 0.5f - cy, dy2 = dy * dy;
        if (dy2 > (rf + 0.5f) * (rf + 0.5f)) continue;
        float in = rf - 0.6f, out = rf + 0.6f;
        int xin = in * in > dy2 ? (int)s4_sqrtf(in * in - dy2) : -1;
        int xout = (int)s4_sqrtf(out * out > dy2 ? out * out - dy2 : 0) + 1;
        if (xin >= 0) span(cx - xin, cx + xin, y, c, a);
        for (int x = cx - xout; x < cx + xout; x++) {
            if (xin >= 0 && x >= cx - xin && x < cx + xin) continue;
            float dx = x + 0.5f - cx;
            float d = s4_sqrtf(dx * dx + dy2) - rf;
            float k = cov(d);
            if (k > 0) put(x, y, c, (int)(a * k));
        }
    }
}
void gfx_ring(int cx, int cy, int r, int t, uint16_t c, int a)
{
    int r0, r1;
    if (r <= 0 || !clip_rows(cy - r - 1, 2 * r + 3, &r0, &r1)) return;
    for (int y = r0; y < r1; y++) {
        float dy = y + 0.5f - cy;
        for (int x = cx - r - 1; x <= cx + r + 1; x++) {
            float dx = x + 0.5f - cx, d = s4_sqrtf(dx * dx + dy * dy);
            float k = cov(d - r) - cov(d - (r - t));
            if (k > 0) put(x, y, c, (int)(a * k));
        }
    }
}
void gfx_ellipse(int cx, int cy, int rx, int ry, uint16_t c, int a) { gfx_ellipse_grad(cx, cy, rx, ry, c, c, a); }
void gfx_ellipse_grad(int cx, int cy, int rx, int ry, uint16_t c0, uint16_t c1, int a)
{
    int r0, r1;
    if (rx <= 0 || ry <= 0 || !clip_rows(cy - ry - 1, 2 * ry + 3, &r0, &r1)) return;
    float m = (float)(rx < ry ? rx : ry);
    for (int y = r0; y < r1; y++) {
        float ny = (y + 0.5f - cy) / ry;
        if (ny * ny > 1.2f) continue;
        uint16_t c = c0 == c1 ? c0 : mix565(c0, c1, (int)((ny + 1.0f) * 127.5f));
        for (int x = cx - rx - 1; x <= cx + rx; x++) {
            float nx = (x + 0.5f - cx) / rx;
            float d = s4_sqrtf(nx * nx + ny * ny);
            float k = cov((d - 1.0f) * m);
            if (k > 0) put(x, y, c, (int)(a * k));
        }
    }
}
void gfx_glow(int cx, int cy, int r, uint16_t c, int a)
{
    int r0, r1;
    if (r <= 0 || !clip_rows(cy - r, 2 * r + 1, &r0, &r1)) return;
    for (int y = r0; y < r1; y++)
        for (int x = cx - r; x <= cx + r; x++) {
            float dx = (float)(x - cx) / r, dy = (float)(y - cy) / r, d = 1.0f - (dx * dx + dy * dy);
            if (d > 0) put(x, y, c, (int)(a * d * d));
        }
}
void gfx_bubble(int cx, int cy, int r, uint16_t c)
{
    int r0, r1;
    if (r <= 0 || !clip_rows(cy - r - 2, 2 * r + 6, &r0, &r1)) return;
    gfx_circle(cx + 1, cy + 2, r, BLACK, 40);                             /* shadow */
    uint16_t lite = lighten(c, 110), dark = darken(c, 70), rim = darken(c, 110);
    float rf = (float)r;
    for (int y = r0; y < r1; y++) {
        float dy = (y + 0.5f - cy) / rf;
        for (int x = cx - r - 1; x <= cx + r; x++) {
            float dx = (x + 0.5f - cx) / rf, d = s4_sqrtf(dx * dx + dy * dy);
            float k = cov((d - 1.0f) * rf);
            if (k <= 0) continue;
            float lx = dx + 0.35f, ly = dy + 0.45f, l = 1.0f - s4_sqrtf(lx * lx + ly * ly) / 1.5f;
            if (l < 0) l = 0;
            uint16_t col = mix565(dark, lite, (int)(l * 255));
            if (dy > 0.25f && d < 0.9f) col = mix565(col, lite, (int)((dy - 0.25f) * 110));   /* inner glow below */
            if (d > 0.78f) col = mix565(col, rim, (int)((d - 0.78f) / 0.22f * 150));
            put(x, y, col, (int)(255 * k));
        }
    }
    gfx_ellipse_grad(cx - r / 10, cy - r * 45 / 100, r * 6 / 10, r * 36 / 100, WHITE, lighten(c, 150), 175);
    gfx_circle(cx - r / 2, cy - r / 2, MAX(1, r / 9), WHITE, 200);
}
void gfx_soap(int cx, int cy, int r, int a)
{
    if (!gfx_rows(cy - r - 1, 2 * r + 3)) return;
    gfx_circle(cx, cy, r, WHITE, a / 6);
    gfx_ring(cx, cy, r, 2, RGB(200, 245, 255), a);
    gfx_arc(cx, cy, r - 3, 200, 250, 2, WHITE, a + 40);
    gfx_circle(cx - r / 2, cy - r / 2, MAX(1, r / 7), WHITE, MIN(255, a + 60));
}

/* ------------------------------------------------------------------ lines and shapes --- */
static float seg_dist(float px, float py, float ax, float ay, float bx, float by)
{
    float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    float l2 = vx * vx + vy * vy, t = l2 > 0 ? (wx * vx + wy * vy) / l2 : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    float dx = wx - t * vx, dy = wy - t * vy;
    return s4_sqrtf(dx * dx + dy * dy);
}
void gfx_thick(int x0, int y0, int x1, int y1, int w, uint16_t c, int a)
{
    int pad = w / 2 + 2, ylo = MIN(y0, y1) - pad, yhi = MAX(y0, y1) + pad, r0, r1;
    if (!clip_rows(ylo, yhi - ylo + 1, &r0, &r1)) return;
    int xlo = MIN(x0, x1) - pad, xhi = MAX(x0, x1) + pad;
    float hw = w * 0.5f;
    for (int y = r0; y < r1; y++)
        for (int x = xlo; x <= xhi; x++) {
            float d = seg_dist(x + 0.5f, y + 0.5f, x0 + 0.5f, y0 + 0.5f, x1 + 0.5f, y1 + 0.5f) - hw;
            float k = cov(d);
            if (k > 0) put(x, y, c, (int)(a * k));
        }
}
void gfx_line(int x0, int y0, int x1, int y1, uint16_t c, int a) { gfx_thick(x0, y0, x1, y1, 1, c, a); }
void gfx_arc(int cx, int cy, int r, int a0, int a1, int w, uint16_t c, int al)
{
    if (!gfx_rows(cy - r - w, 2 * (r + w) + 1)) return;
    int step = r > 20 ? 8 : 15, px = 0, py = 0;
    for (int deg = a0; ; deg += step) {
        if (deg > a1) deg = a1;
        float rad = deg * 0.0174533f;
        int x = cx + s4_roundi(s4_cosf(rad) * r), y = cy + s4_roundi(s4_sinf(rad) * r);
        if (deg != a0) gfx_thick(px, py, x, y, w, c, al);
        px = x;
        py = y;
        if (deg >= a1) break;
    }
}
void gfx_sparkle(int cx, int cy, int r, uint16_t c, int a)
{
    if (!gfx_rows(cy - r - 1, 2 * r + 3)) return;
    gfx_glow(cx, cy, r, c, a / 2);
    gfx_tri(cx - 1, cy, cx + 1, cy, cx, cy - r, c, a);
    gfx_tri(cx - 1, cy, cx + 1, cy, cx, cy + r, c, a);
    gfx_tri(cx, cy - 1, cx, cy + 1, cx - r, cy, c, a);
    gfx_tri(cx, cy - 1, cx, cy + 1, cx + r, cy, c, a);
    gfx_circle(cx, cy, MAX(1, r / 4), WHITE, a);
}
void gfx_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c, int a)
{
    int ylo = MIN(y0, MIN(y1, y2)), yhi = MAX(y0, MAX(y1, y2)), r0, r1;
    if (!clip_rows(ylo - 1, yhi - ylo + 3, &r0, &r1)) return;
    int xlo = MIN(x0, MIN(x1, x2)) - 1, xhi = MAX(x0, MAX(x1, x2)) + 1;
    float area = (float)((x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0));
    if (area == 0) return;
    float s = area > 0 ? 1.0f : -1.0f;
    float e[3][3];                                    /* edge functions normalised to pixel distance */
    int px[3] = {x0, x1, x2}, py[3] = {y0, y1, y2};
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3;
        float ex = (float)(px[j] - px[i]), ey = (float)(py[j] - py[i]), l = s4_sqrtf(ex * ex + ey * ey);
        if (l == 0) l = 1;
        e[i][0] = -ey * s / l;
        e[i][1] = ex * s / l;
        e[i][2] = -(e[i][0] * px[i] + e[i][1] * py[i]);
    }
    for (int y = r0; y < r1; y++)
        for (int x = xlo; x <= xhi; x++) {
            float fx = x + 0.5f, fy = y + 0.5f, m = 1e9f;
            for (int i = 0; i < 3; i++) {
                float d = e[i][0] * fx + e[i][1] * fy + e[i][2];
                if (d < m) m = d;
            }
            float k = cov(-m);
            if (k > 0) put(x, y, c, (int)(a * k));
        }
}
void gfx_heart(int cx, int cy, int s, uint16_t c)
{
    int r = s / 2;
    gfx_circle(cx - r + 1, cy - r / 2, r, c, 255);
    gfx_circle(cx + r - 1, cy - r / 2, r, c, 255);
    gfx_tri(cx - s + 1, cy - r / 4, cx + s - 1, cy - r / 4, cx, cy + s, c, 255);
    gfx_circle(cx - r + 1, cy - r + 1, MAX(1, r / 3), WHITE, 170);
}
void gfx_star(int cx, int cy, int r, uint16_t c, int a)
{
    int xs[10], ys[10];
    for (int i = 0; i < 10; i++) {
        float rad = (-90 + i * 36) * 0.0174533f, rr = (i & 1) ? r * 0.45f : (float)r;
        xs[i] = cx + s4_roundi(s4_cosf(rad) * rr);
        ys[i] = cy + s4_roundi(s4_sinf(rad) * rr);
    }
    for (int i = 0; i < 10; i++) gfx_tri(cx, cy, xs[i], ys[i], xs[(i + 1) % 10], ys[(i + 1) % 10], c, a);
}

/* ------------------------------------------------------------------ faces --- */
static void eye_dot(int x, int y, int r) { gfx_ellipse(x, y, MAX(1, r / 6), MAX(1, r / 4), RGB(40, 30, 20), 255); }
static void eye_closed(int x, int y, int r, int up)
{
    if (up) gfx_arc(x, y + r / 10, r / 6, 200, 340, MAX(1, r / 10), RGB(40, 30, 20), 255);
    else gfx_arc(x, y - r / 10, r / 6, 20, 160, MAX(1, r / 10), RGB(40, 30, 20), 255);
}
static void tear(int x, int y, int r)
{
    gfx_circle(x, y + r / 6, r / 7, RGB(90, 180, 255), 230);
    gfx_tri(x - r / 7, y + r / 6, x + r / 7, y + r / 6, x, y - r / 6, RGB(90, 180, 255), 230);
}
void gfx_face(int cx, int cy, int r, int face)
{
    if (!gfx_rows(cy - r - 3, 2 * r + 8)) return;
    uint16_t skin = RGB(255, 214, 40), ink = RGB(40, 30, 20);
    switch (face) {
    case FACE_BLUE: skin = RGB(120, 180, 255); break;
    case FACE_DARK: skin = RGB(170, 120, 230); break;
    case FACE_SPICY: case FACE_PASSION: skin = RGB(255, 120, 80); break;
    case FACE_GOTHIC: skin = RGB(225, 225, 240); break;
    case FACE_HAUNT: skin = RGB(245, 250, 255); break;
    case FACE_ZEN: skin = RGB(170, 235, 170); break;
    case FACE_MAGIC: case FACE_DREAMY: skin = RGB(255, 190, 230); break;
    default: break;
    }
    gfx_bubble(cx, cy, r, skin);
    int ex = r * 38 / 100, ey = cy - r / 6, my = cy + r * 3 / 10, mw = MAX(1, r / 9);
    int sm = r * 45 / 100;
    switch (face) {
    case FACE_HAPPY: case FACE_LOVE:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_arc(cx, cy, sm, 30, 150, mw, ink, 255);
        if (face == FACE_LOVE) { gfx_heart(cx - ex, ey, r / 5, RGB(255, 60, 110)); gfx_heart(cx + ex, ey, r / 5, RGB(255, 60, 110)); }
        break;
    case FACE_DREAMY:
        eye_closed(cx - ex, ey, r, 1); eye_closed(cx + ex, ey, r, 1);
        gfx_arc(cx, cy, sm * 8 / 10, 40, 140, mw, ink, 255);
        gfx_ellipse(cx - ex - 2, cy + r / 6, r / 6, r / 10, RGB(255, 120, 150), 120);
        gfx_ellipse(cx + ex + 2, cy + r / 6, r / 6, r / 10, RGB(255, 120, 150), 120);
        break;
    case FACE_SUNNY: case FACE_CHEER:
        eye_closed(cx - ex, ey, r, 1); eye_closed(cx + ex, ey, r, 1);
        gfx_ellipse_grad(cx, my - r / 12, r * 4 / 10, r / 4, RGB(150, 40, 40), RGB(255, 110, 120), 255);
        gfx_fill_a(cx - r * 4 / 10, my - r / 12 - r / 4, r * 8 / 10 + 1, r / 4, skin, 255);
        gfx_line(cx - r * 4 / 10, my - r / 12, cx + r * 4 / 10, my - r / 12, ink, 200);
        break;
    case FACE_MAGIC:
        gfx_star(cx - ex, ey, r / 5, RGB(255, 230, 60), 255); gfx_star(cx + ex, ey, r / 5, RGB(255, 230, 60), 255);
        gfx_arc(cx, cy, sm, 30, 150, mw, ink, 255);
        break;
    case FACE_SOUL: case FACE_GROOVY: case FACE_COOL:
        gfx_round(cx - ex - r / 4, ey - r / 8, r / 2, r / 4, r / 10, RGB(20, 20, 40), 255);
        gfx_round(cx + ex - r / 4, ey - r / 8, r / 2, r / 4, r / 10, RGB(20, 20, 40), 255);
        gfx_line(cx - ex + r / 4, ey - r / 12, cx + ex - r / 4, ey - r / 12, RGB(20, 20, 40), 255);
        gfx_line(cx - ex - r / 6, ey - r / 10, cx - ex - r / 12, ey - r / 10, WHITE, 150);
        if (face == FACE_SOUL) gfx_arc(cx + r / 8, cy, sm * 8 / 10, 30, 110, mw, ink, 255);
        else gfx_arc(cx, cy, sm, 30, 150, mw, ink, 255);
        break;
    case FACE_BLUE: case FACE_NEUTRAL:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_thick(cx - r / 4, my, cx + r / 4, my, mw, ink, 255);
        break;
    case FACE_BITTER:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_arc(cx, cy, sm * 8 / 10, 45, 135, mw, ink, 255);
        tear(cx + ex + r / 10, ey + r / 3, r);
        break;
    case FACE_SAD:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_arc(cx, my + sm * 7 / 10, sm * 7 / 10, 220, 320, mw, ink, 255);
        tear(cx - ex, ey + r / 3, r);
        break;
    case FACE_PASSION:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_thick(cx - ex - r / 6, ey - r / 4, cx - ex + r / 6, ey - r / 7, mw, ink, 255);
        gfx_thick(cx + ex + r / 6, ey - r / 4, cx + ex - r / 6, ey - r / 7, mw, ink, 255);
        gfx_arc(cx, cy, sm * 8 / 10, 40, 140, mw, ink, 255);
        break;
    case FACE_DARK:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_thick(cx - ex - r / 6, ey - r / 7, cx - ex + r / 6, ey - r / 4, mw, ink, 255);
        gfx_thick(cx + ex + r / 6, ey - r / 7, cx + ex - r / 6, ey - r / 4, mw, ink, 255);
        gfx_arc(cx, my + sm * 7 / 10, sm * 7 / 10, 230, 310, mw, ink, 255);
        break;
    case FACE_SPICY:
        eye_closed(cx - ex, ey, r, 0); eye_closed(cx + ex, ey, r, 0);
        gfx_ellipse(cx, my, r / 5, r / 6, RGB(120, 20, 20), 255);
        gfx_tri(cx - r / 8, cy - r - r / 6, cx + r / 8, cy - r - r / 6, cx, cy - r - r / 2, RGB(255, 150, 30), 230);
        break;
    case FACE_GOTHIC:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_thick(cx - r / 4, my - r / 12, cx + r / 4, my - r / 12, mw, ink, 255);
        gfx_tri(cx - r / 5, my - r / 12, cx - r / 10, my - r / 12, cx - r * 3 / 20, my + r / 8, WHITE, 255);
        gfx_tri(cx + r / 10, my - r / 12, cx + r / 5, my - r / 12, cx + r * 3 / 20, my + r / 8, WHITE, 255);
        break;
    case FACE_ZEN:
        eye_closed(cx - ex, ey, r, 0); eye_closed(cx + ex, ey, r, 0);
        gfx_arc(cx, cy, sm * 6 / 10, 50, 130, mw, ink, 255);
        break;
    case FACE_HAUNT: case FACE_SUSPENSE: case FACE_WONDER:
        gfx_ellipse(cx - ex, ey, r / 7, r / 5, ink, 255); gfx_ellipse(cx + ex, ey, r / 7, r / 5, ink, 255);
        gfx_ellipse(cx, my, r / 7, r / 6, ink, 255);
        if (face == FACE_WONDER) { gfx_sparkle(cx + r, cy - r, r / 3, WHITE, 230); }
        break;
    case FACE_FLOATY:
        gfx_ring(cx - ex, ey, r / 6, MAX(1, r / 14), ink, 255); gfx_ring(cx + ex, ey, r / 6, MAX(1, r / 14), ink, 255);
        gfx_arc(cx, my, r / 5, 0, 180, mw, ink, 255);
        break;
    case FACE_NERVOUS:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        for (int i = -2; i < 2; i++)
            gfx_line(cx + i * r / 8, my + ((i & 1) ? -r / 14 : r / 14), cx + (i + 1) * r / 8, my + ((i & 1) ? r / 14 : -r / 14), ink, 255);
        tear(cx + r * 7 / 10, cy - r / 2, r * 8 / 10);
        break;
    case FACE_WAIT:
        eye_dot(cx - ex, ey - r / 10, r); eye_dot(cx + ex, ey - r / 10, r);
        gfx_thick(cx - r / 6, my, cx + r / 6, my, mw, ink, 255);
        gfx_text_a(cx + r * 6 / 10, cy - r - 2, CH_DOTS, 1, ink, 230);
        break;
    case FACE_POWER:
        eye_closed(cx - ex, ey, r, 0); eye_closed(cx + ex, ey, r, 0);
        gfx_ellipse_grad(cx, my, r / 3, r / 5, RGB(150, 40, 40), RGB(255, 110, 120), 255);
        break;
    default:
        eye_dot(cx - ex, ey, r); eye_dot(cx + ex, ey, r);
        gfx_arc(cx, cy, sm, 30, 150, mw, ink, 255);
        break;
    }
}

/* ------------------------------------------------------------------ icons --- */
void gfx_icon(int cx, int cy, int s, int icon, uint16_t c)
{
    if (!gfx_rows(cy - s - 2, 2 * s + 5)) return;
    int u = MAX(1, s / 4);
    switch (icon) {
    case ICON_STEPS:
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 3; i++) {
                int lit = (i + j * 2) % 3 == 0;
                gfx_round(cx - s + i * (2 * s / 3) + 1, cy - s + j * (2 * s / 3) + 1, 2 * s / 3 - 2, 2 * s / 3 - 2, u / 2 + 1,
                          lit ? c : WHITE, lit ? 255 : 150);
            }
        break;
    case ICON_BUBBLES:
        gfx_circle(cx - s / 3, cy + s / 4, s / 2, c, 230);
        gfx_circle(cx + s / 2, cy - s / 6, s / 3, c, 200);
        gfx_circle(cx - s / 6, cy - s / 2, s / 4, c, 170);
        gfx_circle(cx - s / 2, cy + s / 8, s / 7, WHITE, 200);
        break;
    case ICON_MOODS:
        for (int i = 0; i < 3; i++) {
            gfx_ellipse(cx - s / 4 + (i == 1 ? s / 3 : 0), cy + s / 2 - i * s / 2, s / 3, s / 4, c, 255);
        }
        gfx_thick(cx + s / 4 + 1, cy + s / 2, cx + s / 4 + 1, cy - s, MAX(1, u / 2), c, 255);
        break;
    case ICON_TUNES:
        gfx_ellipse(cx - s / 3, cy + s / 2, s / 3, s / 4, c, 255);
        gfx_thick(cx - s / 3 + s / 3 - 1, cy + s / 2, cx, cy - s, MAX(2, u / 2), c, 255);
        gfx_thick(cx, cy - s, cx + s / 2, cy - s / 2, MAX(2, u / 2), c, 255);
        break;
    case ICON_SONG: gfx_heart(cx, cy - s / 6, s * 3 / 4, c); break;
    case ICON_DICE: {
        uint16_t ink = darken(c, 150);
        gfx_round(cx - s, cy - s, 2 * s, 2 * s, s / 3, c, 255);
        gfx_round_line(cx - s, cy - s, 2 * s, 2 * s, s / 3, ink, 160);
        static const int8_t dx[5] = {-1, 1, 0, -1, 1}, dy[5] = {-1, -1, 0, 1, 1};
        for (int i = 0; i < 5; i++) gfx_circle(cx + dx[i] * s / 2, cy + dy[i] * s / 2, MAX(1, s / 5), ink, 255);
        break;
    }
    case ICON_DRUM: {
        uint16_t ink = darken(c, 150);
        gfx_round(cx - s, cy - s / 4, 2 * s, s + s / 4, s / 4, c, 255);
        gfx_fill_a(cx - s, cy + s / 3, 2 * s, MAX(1, s / 5), ink, 140);
        gfx_ellipse(cx, cy - s / 4, s, s / 3, c, 255);
        gfx_ellipse(cx, cy - s / 4, s - 2, s / 3 - 1, lighten(ink, 120), 120);
        gfx_thick(cx - s, cy - s, cx + s / 5, cy - s / 3, MAX(1, u / 2), ink, 230);
        gfx_thick(cx + s, cy - s, cx - s / 5, cy - s / 3, MAX(1, u / 2), ink, 230);
        break;
    }
    case ICON_GEAR:
        for (int i = 0; i < 8; i++) {
            float a = i * 0.785398f;
            gfx_thick(cx, cy, cx + (int)(s4_cosf(a) * s), cy + (int)(s4_sinf(a) * s), MAX(2, s / 3), c, 255);
        }
        gfx_circle(cx, cy, s * 3 / 4, c, 255);
        gfx_circle(cx, cy, s / 3, WHITE, 255);
        break;
    case ICON_SAVE:
        gfx_round(cx - s, cy - s, 2 * s, 2 * s, MAX(1, s / 5), c, 255);
        gfx_fill(cx - s / 2, cy - s, s, s * 2 / 3, WHITE);
        gfx_fill(cx - s * 2 / 3, cy + s / 5, s * 4 / 3, s * 3 / 4, lighten(c, 160));
        break;
    }
}
