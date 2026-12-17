/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * ui: the shared widgets every page uses (app.c). The screen: top bar 0-19, content 22-203, knob bar 206-239. */
#pragma once
#include "gfx.h"
#include "theme.h"

#define TOP_H 20
#define CY 22                        /* content top */
#define CH 182                       /* content height */
#define CB (CY + CH)                 /* content bottom */
#define KNOB_Y 206

void ui_panel(int x, int y, int w, int h);                                   /* a glass panel */
void ui_panel_tint(int x, int y, int w, int h, uint16_t tint, int a);
int ui_chip(int x, int y, const char *s, uint16_t c, int lit);              /* a small jelly label; returns its width */
int ui_chip_w(const char *s);
void ui_row(int y, int h, const char *label, const char *val, int sel, uint16_t c);   /* a settings-style row */
void ui_meter(int x, int y, int w, int h, int pct, uint16_t c);             /* a rounded bar */
void ui_header(const char *title, const char *sub, uint16_t c);             /* the content's title line, y CY..CY+16 */
void ui_dots(int cx, int y, int n, int cur, uint16_t c);                    /* page dots */
uint16_t ui_ink(void);                                                      /* text on the background */
uint16_t ui_ink_dim(void);
void ui_help_lines(const char *const *lines, int n);                        /* the HOME-hold control map */
