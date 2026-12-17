/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * font: our own 5x7 pixel font (lower case with descenders, music signs, a few Portuguese letters).
 * Proportional, digits fixed width. Scales 2, 3, 4 and 6 are smoothed with EPX / Scale3x, plus a soft
 * fill of the inner corners, so big text looks round and cute instead of blocky. */
#include "gfx.h"
#include "s4a.h"

/* 9 rows per glyph (rows 7-8 are descenders); bit 4 = the left column */
static const uint8_t FONT[][9] = {
    /* ' ' */ {0}, /* ! */ {4, 4, 4, 4, 4, 0, 4}, /* " */ {10, 10}, /* # */ {10, 10, 31, 10, 31, 10, 10},
    /* $ */ {4, 15, 20, 14, 5, 30, 4}, /* % */ {24, 25, 2, 4, 8, 19, 3}, /* & */ {12, 18, 20, 8, 21, 18, 13},
    /* ' */ {4, 4}, /* ( */ {2, 4, 8, 8, 8, 4, 2}, /* ) */ {8, 4, 2, 2, 2, 4, 8}, /* * */ {0, 4, 21, 14, 21, 4},
    /* + */ {0, 4, 4, 31, 4, 4}, /* , */ {0, 0, 0, 0, 0, 6, 6, 2, 4}, /* - */ {0, 0, 0, 31}, /* . */ {0, 0, 0, 0, 0, 12, 12},
    /* / */ {1, 1, 2, 4, 8, 16, 16}, /* 0 */ {14, 17, 19, 21, 25, 17, 14}, /* 1 */ {4, 12, 4, 4, 4, 4, 14},
    /* 2 */ {14, 17, 1, 2, 4, 8, 31}, /* 3 */ {31, 2, 4, 2, 1, 17, 14}, /* 4 */ {2, 6, 10, 18, 31, 2, 2},
    /* 5 */ {31, 16, 30, 1, 1, 17, 14}, /* 6 */ {6, 8, 16, 30, 17, 17, 14}, /* 7 */ {31, 1, 2, 4, 8, 8, 8},
    /* 8 */ {14, 17, 17, 14, 17, 17, 14}, /* 9 */ {14, 17, 17, 15, 1, 2, 12}, /* : */ {0, 12, 12, 0, 12, 12},
    /* ; */ {0, 12, 12, 0, 12, 4, 8}, /* < */ {2, 4, 8, 16, 8, 4, 2}, /* = */ {0, 0, 31, 0, 31}, /* > */ {8, 4, 2, 1, 2, 4, 8},
    /* ? */ {14, 17, 1, 2, 4, 0, 4}, /* @ */ {14, 17, 1, 13, 21, 21, 14}, /* A */ {14, 17, 17, 17, 31, 17, 17},
    /* B */ {30, 17, 17, 30, 17, 17, 30}, /* C */ {14, 17, 16, 16, 16, 17, 14}, /* D */ {28, 18, 17, 17, 17, 18, 28},
    /* E */ {31, 16, 16, 30, 16, 16, 31}, /* F */ {31, 16, 16, 30, 16, 16, 16}, /* G */ {14, 17, 16, 23, 17, 17, 15},
    /* H */ {17, 17, 17, 31, 17, 17, 17}, /* I */ {14, 4, 4, 4, 4, 4, 14}, /* J */ {7, 2, 2, 2, 2, 18, 12},
    /* K */ {17, 18, 20, 24, 20, 18, 17}, /* L */ {16, 16, 16, 16, 16, 16, 31}, /* M */ {17, 27, 21, 21, 17, 17, 17},
    /* N */ {17, 17, 25, 21, 19, 17, 17}, /* O */ {14, 17, 17, 17, 17, 17, 14}, /* P */ {30, 17, 17, 30, 16, 16, 16},
    /* Q */ {14, 17, 17, 17, 21, 18, 13}, /* R */ {30, 17, 17, 30, 20, 18, 17}, /* S */ {15, 16, 16, 14, 1, 1, 30},
    /* T */ {31, 4, 4, 4, 4, 4, 4}, /* U */ {17, 17, 17, 17, 17, 17, 14}, /* V */ {17, 17, 17, 17, 17, 10, 4},
    /* W */ {17, 17, 17, 21, 21, 21, 10}, /* X */ {17, 17, 10, 4, 10, 17, 17}, /* Y */ {17, 17, 17, 10, 4, 4, 4},
    /* Z */ {31, 1, 2, 4, 8, 16, 31}, /* [ */ {14, 8, 8, 8, 8, 8, 14}, /* \ */ {16, 16, 8, 4, 2, 1, 1},
    /* ] */ {14, 2, 2, 2, 2, 2, 14}, /* ^ */ {4, 10, 17}, /* _ */ {0, 0, 0, 0, 0, 0, 31}, /* ` */ {8, 4},
    /* a */ {0, 0, 14, 1, 15, 17, 15}, /* b */ {16, 16, 22, 25, 17, 17, 30}, /* c */ {0, 0, 14, 16, 16, 17, 14},
    /* d */ {1, 1, 13, 19, 17, 17, 15}, /* e */ {0, 0, 14, 17, 31, 16, 14}, /* f */ {6, 9, 8, 28, 8, 8, 8},
    /* g */ {0, 0, 15, 17, 17, 17, 15, 1, 14}, /* h */ {16, 16, 22, 25, 17, 17, 17}, /* i */ {4, 0, 12, 4, 4, 4, 14},
    /* j */ {2, 0, 6, 2, 2, 2, 2, 18, 12}, /* k */ {16, 16, 18, 20, 24, 20, 18}, /* l */ {12, 4, 4, 4, 4, 4, 14},
    /* m */ {0, 0, 26, 21, 21, 17, 17}, /* n */ {0, 0, 22, 25, 17, 17, 17}, /* o */ {0, 0, 14, 17, 17, 17, 14},
    /* p */ {0, 0, 30, 17, 17, 17, 30, 16, 16}, /* q */ {0, 0, 15, 17, 17, 17, 15, 1, 1}, /* r */ {0, 0, 22, 25, 16, 16, 16},
    /* s */ {0, 0, 15, 16, 14, 1, 30}, /* t */ {8, 8, 28, 8, 8, 9, 6}, /* u */ {0, 0, 17, 17, 17, 19, 13},
    /* v */ {0, 0, 17, 17, 17, 10, 4}, /* w */ {0, 0, 17, 17, 21, 21, 10}, /* x */ {0, 0, 17, 10, 4, 10, 17},
    /* y */ {0, 0, 17, 17, 17, 17, 15, 1, 14}, /* z */ {0, 0, 31, 2, 4, 8, 31}, /* { */ {2, 4, 4, 8, 4, 4, 2},
    /* | */ {4, 4, 4, 4, 4, 4, 4, 4}, /* } */ {8, 4, 4, 2, 4, 4, 8}, /* ~ */ {0, 0, 8, 21, 2},
    /* 0x7F unused */ {0},
    /* 0x80 flat */ {16, 16, 22, 25, 18, 20, 24}, /* sharp */ {10, 11, 30, 10, 11, 30, 10},
    /* degree */ {12, 18, 18, 12}, /* half-dim */ {0, 1, 14, 19, 21, 25, 14, 16},
    /* delta */ {0, 4, 4, 10, 10, 17, 31}, /* note */ {4, 6, 5, 4, 4, 28, 28}, /* play */ {16, 24, 28, 30, 28, 24, 16},
    /* stop */ {0, 31, 31, 31, 31, 31}, /* dot */ {0, 0, 0, 12, 12}, /* heart */ {0, 10, 31, 31, 14, 4},
    /* star */ {4, 4, 31, 14, 10, 17}, /* left */ {2, 6, 14, 30, 14, 6, 2}, /* right */ {8, 12, 14, 15, 14, 12, 8},
    /* up */ {0, 0, 4, 14, 31}, /* down */ {0, 0, 31, 14, 4}, /* rec */ {0, 14, 31, 31, 31, 14},
    /* natural */ {16, 16, 19, 29, 17, 23, 25, 1, 1}, /* smile */ {14, 17, 27, 17, 21, 14},
    /* a tilde */ {13, 22, 14, 1, 15, 17, 15}, /* o acute */ {2, 4, 14, 17, 17, 17, 14}, /* e acute */ {2, 4, 14, 17, 31, 16, 14},
    /* times */ {0, 17, 10, 4, 10, 17}, /* dots */ {0, 0, 0, 0, 0, 0, 21}, /* half */ {18, 20, 8, 19, 1, 2, 3},
    /* loop */ {14, 17, 1, 23, 14, 4}, /* A tilde */ {13, 22, 14, 17, 31, 17, 17}, /* c cedilla */ {0, 0, 14, 16, 16, 17, 14, 4, 8},
    /* arrow */ {0, 4, 2, 31, 2, 4},
};
#define NGLYPH COUNT(FONT)
_Static_assert(sizeof(FONT) / sizeof(FONT[0]) == 96 + 28, "glyph table out of step with the CH_ codes");
static uint8_t GL[NGLYPH], GW[NGLYPH];   /* left column and width of each glyph */

void font_init(void)
{
    for (int g = 0; g < NGLYPH; g++) {
        uint8_t m = 0;
        for (int r = 0; r < 9; r++) m |= FONT[g][r];
        int lo = 5, hi = -1;
        for (int c = 0; c < 5; c++)
            if (m & (16 >> c)) { if (c < lo) lo = c; hi = c; }
        int digit = g >= '0' - 32 && g <= '9' - 32;
        if (hi < 0) { GL[g] = 0; GW[g] = 3; }              /* space */
        else if (digit) { GL[g] = 0; GW[g] = 5; }
        else { GL[g] = (uint8_t)lo; GW[g] = (uint8_t)(hi - lo + 1); }
    }
}

static int glyph_of(unsigned char ch)
{
    int g = ch >= 0x80 ? ch - 0x80 + 96 : ch - 32;
    return g >= 0 && g < NGLYPH ? g : '?' - 32;
}

/* ---- smooth scaling ---- */
#define BMAX 54
static uint8_t bm_a[BMAX * BMAX], bm_b[BMAX * BMAX];
static inline int at(const uint8_t *b, int w, int h, int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0 : b[y * w + x]; }
static void scale2x(const uint8_t *s, int w, int h, uint8_t *d)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int P = s[y * w + x], A = at(s, w, h, x, y - 1), B = at(s, w, h, x + 1, y), C = at(s, w, h, x - 1, y), D = at(s, w, h, x, y + 1);
            uint8_t *o = d + (2 * y) * (2 * w) + 2 * x;
            o[0] = (C == A && C != D && A != B) ? A : P;
            o[1] = (A == B && A != C && B != D) ? B : P;
            o[2 * w] = (D == C && D != B && C != A) ? C : P;
            o[2 * w + 1] = (B == D && B != A && D != C) ? D : P;
        }
}
static void scale3x(const uint8_t *s, int w, int h, uint8_t *d)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int A = at(s, w, h, x - 1, y - 1), B = at(s, w, h, x, y - 1), C = at(s, w, h, x + 1, y - 1);
            int D = at(s, w, h, x - 1, y), E = s[y * w + x], F = at(s, w, h, x + 1, y);
            int G = at(s, w, h, x - 1, y + 1), Hh = at(s, w, h, x, y + 1), I = at(s, w, h, x + 1, y + 1);
            uint8_t *o = d + (3 * y) * (3 * w) + 3 * x;
            int W3 = 3 * w;
            o[0] = (D == B && B != F && D != Hh) ? D : E;
            o[1] = ((D == B && B != F && D != Hh && E != C) || (B == F && B != D && F != Hh && E != A)) ? B : E;
            o[2] = (B == F && B != D && F != Hh) ? F : E;
            o[W3] = ((D == B && B != F && D != Hh && E != G) || (D == Hh && D != B && Hh != F && E != A)) ? D : E;
            o[W3 + 1] = E;
            o[W3 + 2] = ((B == F && B != D && F != Hh && E != I) || (Hh == F && D != Hh && B != F && E != C)) ? F : E;
            o[2 * W3] = (D == Hh && D != B && Hh != F) ? D : E;
            o[2 * W3 + 1] = ((D == Hh && D != B && Hh != F && E != I) || (Hh == F && D != Hh && B != F && E != G)) ? Hh : E;
            o[2 * W3 + 2] = (Hh == F && D != Hh && B != F) ? F : E;
        }
}

static int draw_glyph(int x, int y, int g, int s, uint16_t c, int a)
{
    int w = GW[g], l = GL[g], adv = (w + 1) * s;
    if (!gfx_rows(y - s, 9 * s + 2 * s)) return adv;
    if (s <= 1) {
        for (int r = 0; r < 9; r++) {
            uint8_t bits = FONT[g][r];
            if (bits)
                for (int col = 0; col < w; col++)
                    if (bits & (16 >> (col + l))) gfx_px(x + col, y + r, c, a);
        }
        return adv;
    }
    int bw = w, bh = 9;
    for (int r = 0; r < 9; r++)
        for (int col = 0; col < w; col++) bm_a[r * bw + col] = (FONT[g][r] >> (4 - col - l)) & 1;
    uint8_t *src = bm_a, *dst = bm_b;
    int steps[2] = {0, 0};                  /* the scalers to run in order: 2 or 3 */
    switch (s) {
    case 2: steps[0] = 2; break;
    case 3: steps[0] = 3; break;
    case 4: steps[0] = 2; steps[1] = 2; break;
    default: steps[0] = 3; steps[1] = 2; s = 6; break;
    }
    for (int i = 0; i < 2 && steps[i]; i++) {
        if (steps[i] == 2) scale2x(src, bw, bh, dst);
        else scale3x(src, bw, bh, dst);
        bw *= steps[i];
        bh *= steps[i];
        uint8_t *t = src; src = dst; dst = t;
    }
    int soft = a * 80 / 255;
    for (int r = 0; r < bh; r++) {
        int py = y + r;
        if (py < gfx_band_y0() || py >= gfx_band_y0() + gfx_band_h()) continue;
        for (int col = 0; col < bw; col++) {
            if (src[r * bw + col]) { gfx_px(x + col, py, c, a); continue; }
            int n = at(src, bw, bh, col - 1, r) + at(src, bw, bh, col + 1, r) + at(src, bw, bh, col, r - 1) + at(src, bw, bh, col, r + 1);
            if (n >= 2) gfx_px(x + col, py, c, soft);
        }
    }
    return adv;
}

int gfx_text_a(int x, int y, const char *s, int scale, uint16_t c, int a)
{
    if (!s) return x;
    if (scale < 1) scale = 1;
    if (!gfx_rows(y - scale, 11 * scale)) return x + gfx_text_w(s, scale);
    for (; *s; s++) x += draw_glyph(x, y, glyph_of((unsigned char)*s), scale, c, a);
    return x;
}
int gfx_text(int x, int y, const char *s, int scale, uint16_t c) { return gfx_text_a(x, y, s, scale, c, 255); }
int gfx_text_w(const char *s, int scale)
{
    int w = 0;
    if (!s) return 0;
    if (scale > 4) scale = 6;
    for (; *s; s++) w += (GW[glyph_of((unsigned char)*s)] + 1) * scale;
    return w > 0 ? w - scale : 0;
}
int gfx_text_c(int cx, int y, const char *s, int scale, uint16_t c) { return gfx_text(cx - gfx_text_w(s, scale) / 2, y, s, scale, c); }
int gfx_text_r(int rx, int y, const char *s, int scale, uint16_t c) { return gfx_text(rx - gfx_text_w(s, scale), y, s, scale, c); }
void gfx_text_out(int x, int y, const char *s, int scale, uint16_t c, uint16_t o)
{
    if (!gfx_rows(y - scale - 1, 11 * scale + 2)) return;
    static const int8_t d[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
    for (int i = 0; i < 8; i++) gfx_text_a(x + d[i][0], y + d[i][1], s, scale, o, i < 4 ? 200 : 90);
    gfx_text(x, y, s, scale, c);
}
void gfx_text_out_c(int cx, int y, const char *s, int scale, uint16_t c, uint16_t o) { gfx_text_out(cx - gfx_text_w(s, scale) / 2, y, s, scale, c, o); }
int gfx_text_fit(const char *s, int scale, int w)
{
    while (scale > 1 && gfx_text_w(s, scale) > w) scale = scale == 6 ? 4 : scale - 1;
    return scale;
}
