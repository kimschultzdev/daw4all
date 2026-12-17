/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * gfx: a band renderer for the 240x240 screen. The screen is drawn in bands of BAND_H rows into one small buffer;
 * every primitive clips to the band, so a whole frame is drawn by running the same drawing code once per band.
 * Colours are RGB565; alpha is 0..255. */
#pragma once
#include <stdint.h>

#define BAND_H 24
#define NBANDS (240 / BAND_H)

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define WHITE 0xFFFF
#define BLACK 0x0000

void gfx_band(uint16_t *buf, int y0, int h);
int gfx_band_y0(void);
int gfx_band_h(void);
int gfx_rows(int y, int h);                 /* does [y, y+h) touch the band? */
void gfx_px(int x, int y, uint16_t c, int a);   /* one pixel, alpha 0..255 */

uint16_t mix565(uint16_t a, uint16_t b, int t);   /* t 0..255: a -> b */
uint16_t lighten(uint16_t c, int t);
uint16_t darken(uint16_t c, int t);
uint16_t hsv565(int h, int s, int v);       /* h 0..359, s v 0..255 */

void gfx_clear(uint16_t c);
void gfx_fill(int x, int y, int w, int h, uint16_t c);
void gfx_fill_a(int x, int y, int w, int h, uint16_t c, int a);
void gfx_vgrad(int x, int y, int w, int h, uint16_t c0, uint16_t c1, int a);
void gfx_hgrad(int x, int y, int w, int h, uint16_t c0, uint16_t c1, int a);
void gfx_round(int x, int y, int w, int h, int r, uint16_t c, int a);
void gfx_round_grad(int x, int y, int w, int h, int r, uint16_t c0, uint16_t c1, int a);
void gfx_round_line(int x, int y, int w, int h, int r, uint16_t c, int a);   /* 1px outline */
void gfx_glass(int x, int y, int w, int h, int r, uint16_t tint, int a);   /* Aero glass panel */
void gfx_pill(int x, int y, int w, int h, uint16_t c, int lit);            /* glossy jelly button */
void gfx_circle(int cx, int cy, int r, uint16_t c, int a);
void gfx_ring(int cx, int cy, int r, int t, uint16_t c, int a);
void gfx_ellipse(int cx, int cy, int rx, int ry, uint16_t c, int a);
void gfx_ellipse_grad(int cx, int cy, int rx, int ry, uint16_t c0, uint16_t c1, int a);   /* top -> bottom */
void gfx_bubble(int cx, int cy, int r, uint16_t c);                         /* glossy sphere */
void gfx_soap(int cx, int cy, int r, int a);                                /* clear soap bubble */
void gfx_glow(int cx, int cy, int r, uint16_t c, int a);                    /* soft radial light */
void gfx_line(int x0, int y0, int x1, int y1, uint16_t c, int a);
void gfx_thick(int x0, int y0, int x1, int y1, int w, uint16_t c, int a);
void gfx_arc(int cx, int cy, int r, int a0, int a1, int w, uint16_t c, int al);   /* degrees, 0 = right, CW */
void gfx_sparkle(int cx, int cy, int r, uint16_t c, int a);
void gfx_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c, int a);
void gfx_heart(int cx, int cy, int s, uint16_t c);
void gfx_star(int cx, int cy, int r, uint16_t c, int a);

/* text: our own 5x7 font (lower case and music signs), scale 1, 2 or 3 (2 and 3 smoothed) */
#define CH_FLAT "\x80"
#define CH_SHARP "\x81"
#define CH_DEG "\x82"
#define CH_HALFDIM "\x83"
#define CH_DELTA "\x84"
#define CH_NOTE "\x85"
#define CH_PLAY "\x86"
#define CH_STOP "\x87"
#define CH_DOT "\x88"
#define CH_HEART "\x89"
#define CH_STAR "\x8A"
#define CH_LEFT "\x8B"
#define CH_RIGHT "\x8C"
#define CH_UP "\x8D"
#define CH_DOWN "\x8E"
#define CH_REC "\x8F"
#define CH_NATURAL "\x90"
#define CH_SMILE "\x91"
#define CH_ATIL "\x92"   /* ã */
#define CH_OACUTE "\x93" /* ó */
#define CH_EACUTE "\x94" /* é */
#define CH_TIMES "\x95"
#define CH_DOTS "\x96"   /* ... */
#define CH_HALF "\x97"   /* ½ */
#define CH_LOOP "\x98"
#define CH_ATIL_UP "\x99" /* Ã */
#define CH_CCED "\x9A"   /* ç */
#define CH_ARROW "\x9B"  /* → */
void font_init(void);
int gfx_text(int x, int y, const char *s, int scale, uint16_t c);           /* returns the end x */
int gfx_text_a(int x, int y, const char *s, int scale, uint16_t c, int a);
int gfx_text_w(const char *s, int scale);
int gfx_text_c(int cx, int y, const char *s, int scale, uint16_t c);       /* centred */
int gfx_text_r(int rx, int y, const char *s, int scale, uint16_t c);       /* right aligned */
void gfx_text_out(int x, int y, const char *s, int scale, uint16_t c, uint16_t o);   /* with a soft outline */
void gfx_text_out_c(int cx, int y, const char *s, int scale, uint16_t c, uint16_t o);
int gfx_text_fit(const char *s, int scale, int w);                          /* the largest scale <= scale that fits */
#define FONT_H 7                     /* cap height at scale 1 */
#define FONT_ADV 6                   /* the widest advance; the font is proportional, digits are 5 wide */
#define LINE_H 10                    /* a line with descenders at scale 1 */

/* MSN-style faces for moods */
enum { FACE_HAPPY, FACE_DREAMY, FACE_SUNNY, FACE_CHEER, FACE_MAGIC, FACE_SOUL, FACE_GROOVY, FACE_BLUE, FACE_BITTER,
       FACE_SAD, FACE_PASSION, FACE_DARK, FACE_SPICY, FACE_GOTHIC, FACE_ZEN, FACE_HAUNT, FACE_FLOATY, FACE_SUSPENSE,
       FACE_NEUTRAL, FACE_NERVOUS, FACE_WONDER, FACE_WAIT, FACE_POWER, FACE_LOVE, FACE_COOL, NFACES };
void gfx_face(int cx, int cy, int r, int face);

/* small vector icons for the modes */
enum { ICON_STEPS, ICON_BUBBLES, ICON_MOODS, ICON_TUNES, ICON_SONG, ICON_DICE, ICON_DRUM, ICON_GEAR, ICON_SAVE };
void gfx_icon(int cx, int cy, int s, int icon, uint16_t c);
