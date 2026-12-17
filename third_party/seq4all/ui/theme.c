/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * theme: 9 colour sets. Every background is painted in code: a three-stop sky, glossy white swooshes
 * (the Vista-era "aurora" ribbons), clear soap bubbles and sparkles. Cheap per pixel: the swoosh centre
 * lines are tables of 240 values computed once per frame. */
#include "theme.h"
#include "gfx.h"
#include "s4a.h"

const Theme THEMES[NTHEMES] = {
    {"AERO SKY", RGB(40, 150, 235), RGB(120, 205, 250), RGB(200, 240, 255), RGB(215, 240, 255),
     RGB(30, 170, 255), RGB(120, 215, 60), RGB(255, 170, 40), RGB(15, 55, 100), RGB(70, 120, 165), WHITE,
     RGB(235, 248, 255), RGB(150, 200, 235), RGB(200, 230, 250), RGB(255, 140, 40), 0, DECO_BUBBLES},
    {"AQUA", RGB(0, 120, 160), RGB(40, 200, 210), RGB(170, 245, 235), RGB(205, 250, 245),
     RGB(0, 190, 200), RGB(60, 140, 255), RGB(255, 120, 150), RGB(0, 60, 75), RGB(40, 120, 130), WHITE,
     RGB(225, 252, 250), RGB(120, 210, 210), RGB(180, 240, 235), RGB(255, 100, 140), 0, DECO_BUBBLES},
    {"BLOSSOM", RGB(250, 160, 200), RGB(255, 205, 225), RGB(255, 240, 245), RGB(255, 235, 245),
     RGB(245, 90, 160), RGB(160, 120, 240), RGB(90, 200, 150), RGB(110, 30, 70), RGB(170, 90, 130), WHITE,
     RGB(255, 245, 250), RGB(240, 180, 210), RGB(250, 215, 230), RGB(150, 90, 230), 0, DECO_PETALS},
    {"LIME FIZZ", RGB(80, 190, 40), RGB(170, 230, 90), RGB(235, 255, 200), RGB(235, 255, 215),
     RGB(90, 200, 30), RGB(0, 170, 230), RGB(255, 200, 0), RGB(30, 80, 10), RGB(90, 140, 60), WHITE,
     RGB(245, 255, 235), RGB(170, 220, 130), RGB(215, 245, 180), RGB(0, 150, 230), 0, DECO_BUBBLES},
    {"SUNSET VISTA", RGB(250, 110, 60), RGB(255, 175, 90), RGB(255, 225, 170), RGB(255, 235, 215),
     RGB(255, 120, 40), RGB(230, 60, 120), RGB(70, 160, 255), RGB(110, 40, 10), RGB(170, 100, 60), WHITE,
     RGB(255, 245, 235), RGB(240, 180, 140), RGB(255, 215, 180), RGB(200, 40, 120), 0, DECO_SWOOSH},
    {"NIGHT AURORA", RGB(5, 15, 45), RGB(20, 50, 100), RGB(30, 110, 130), RGB(40, 80, 130),
     RGB(40, 230, 170), RGB(140, 110, 255), RGB(255, 90, 180), RGB(220, 245, 255), RGB(120, 170, 200), RGB(10, 30, 40),
     RGB(25, 45, 85), RGB(60, 100, 150), RGB(35, 65, 110), RGB(255, 220, 80), 1, DECO_AURORA},
    {"BUBBLEGUM", RGB(140, 110, 250), RGB(210, 150, 250), RGB(255, 205, 240), RGB(245, 230, 255),
     RGB(255, 90, 190), RGB(90, 200, 255), RGB(255, 210, 60), RGB(70, 30, 110), RGB(140, 100, 170), WHITE,
     RGB(250, 240, 255), RGB(210, 170, 240), RGB(235, 210, 250), RGB(40, 200, 220), 0, DECO_BUBBLES},
    {"NEON", RGB(5, 0, 25), RGB(25, 0, 50), RGB(10, 20, 60), RGB(60, 30, 110),
     RGB(255, 40, 200), RGB(0, 240, 255), RGB(255, 240, 0), RGB(240, 230, 255), RGB(160, 120, 210), BLACK,
     RGB(30, 15, 60), RGB(100, 40, 160), RGB(55, 25, 95), RGB(0, 255, 160), 1, DECO_GRID},
    {"HIGH CONTRAST", RGB(0, 0, 0), RGB(0, 0, 0), RGB(0, 0, 0), RGB(40, 40, 40),
     RGB(255, 220, 0), RGB(0, 220, 255), RGB(255, 80, 80), WHITE, RGB(200, 200, 200), BLACK,
     RGB(20, 20, 20), RGB(120, 120, 120), RGB(60, 60, 60), RGB(255, 255, 255), 1, DECO_NONE},
};
const Theme *TH = &THEMES[0];
void theme_set(int i) { TH = &THEMES[CLAMP(i, 0, NTHEMES - 1)]; }

static const uint16_t PART_HUE[NPARTS] = {330, 30, 200, 180, 270, 100, 50, 0};
uint16_t theme_part_color(int part)
{
    if (TH->deco == DECO_NONE) return part == PART_DRUMS ? RGB(255, 80, 80) : RGB(255, 220, 0);
    return hsv565(PART_HUE[part & 7], TH->dark ? 190 : 200, 250);
}
uint16_t theme_track_color(int i)
{
    static const uint16_t hue[8] = {350, 25, 50, 95, 175, 205, 255, 300};
    return hsv565(hue[i & 7], TH->dark ? 180 : 190, 245);
}

/* swoosh centre lines, rebuilt when the time changes */
static int8_t sw_y[2][240];
static uint32_t sw_t = 0xFFFFFFFF;
static void swoosh_build(uint32_t t)
{
    if (t == sw_t) return;
    sw_t = t;
    float ph = t * 0.00025f;
    for (int x = 0; x < 240; x++) {
        float u = x / 240.0f;
        sw_y[0][x] = (int8_t)(s4_sinf(u * 3.4f + 0.6f + ph) * 26.0f + u * 18.0f);
        sw_y[1][x] = (int8_t)(s4_sinf(u * 2.6f + 2.2f - ph * 0.7f) * 20.0f - u * 10.0f);
    }
}

static void deco_bubbles(uint32_t t)
{
    static const int16_t B[][3] = {{30, 70, 16}, {200, 50, 22}, {170, 150, 12}, {55, 190, 9}, {120, 105, 7},
                                   {215, 205, 14}, {95, 35, 6}, {12, 140, 10}};
    for (int i = 0; i < COUNT(B); i++) {
        int dy = (int)((t / (90 + i * 23)) % 280);
        int y = (B[i][1] - dy + 280) % 280 - 20;
        gfx_soap(B[i][0], y, B[i][2], TH->dark ? 70 : 120);
    }
}

void theme_bg(uint32_t t)
{
    int y0 = gfx_band_y0(), h = gfx_band_h();
    uint32_t at = S.anim == ANIM_FULL ? t : 0;          /* CALM: only musical things move */
    /* sky: top -> middle -> bottom */
    if (y0 < 120) gfx_vgrad(0, 0, 240, 120, TH->sky0, TH->sky1, 255);
    if (y0 + h > 120) gfx_vgrad(0, 120, 240, 120, TH->sky1, TH->sky2, 255);
    switch (TH->deco) {
    case DECO_BUBBLES:
    case DECO_SWOOSH:
    case DECO_PETALS:
    case DECO_AURORA: {
        swoosh_build(at / 50 * 50);
        int base[2] = {150, 175};
        for (int k = 0; k < 2; k++)
            for (int y = y0; y < y0 + h; y++)
                for (int x = 0; x < 240; x++) {
                    int c = base[k] + sw_y[k][x], d = y - c;
                    if (TH->deco == DECO_AURORA) {      /* soft coloured curtains */
                        if (d > -40 && d < 6) {
                            int a = d < 0 ? (40 + d) * 3 : (6 - d) * 18;
                            gfx_px(x, y, k ? TH->accent2 : TH->accent, MIN(a, 110) / (k + 1));
                        }
                    } else if (d >= 0 && d < 28) {      /* a glossy ribbon: bright edge fading down */
                        int a = d < 2 ? 150 : (28 - d) * 4;
                        gfx_px(x, y, WHITE, a / (k + 1));
                    }
                }
        if (TH->deco == DECO_BUBBLES || TH->deco == DECO_SWOOSH) deco_bubbles(at);
        if (TH->deco == DECO_PETALS) {
            for (int i = 0; i < 9; i++) {
                int px = (i * 61 + (int)(at / 70)) % 260 - 10, py = (i * 47 + (int)(at / 40)) % 260 - 10;
                gfx_ellipse(px, py, 5, 3, RGB(255, 255, 255), 120);
                gfx_ellipse(px + 1, py, 3, 2, RGB(255, 170, 200), 160);
            }
        }
        if (TH->deco == DECO_AURORA)
            for (int i = 0; i < 14; i++) gfx_px((i * 97 + 13) % 240, (i * 53 + 7) % 120, WHITE, 120 + (i * 37) % 120);
        break;
    }
    case DECO_GRID: {                                   /* a neon floor grid */
        for (int y = MAX(y0, 150); y < y0 + h; y++) {
            int d = y - 150;
            if (d % (4 + d / 8) == 0) gfx_fill_a(0, y, 240, 1, TH->accent, 70 + d);
        }
        for (int i = -8; i <= 8; i++) gfx_line(120 + i * 8, 150, 120 + i * 40, 240, TH->accent2, 60);
        break;
    }
    default: break;
    }
}
