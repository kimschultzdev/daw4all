#pragma once

/* UI SIZE in percent: 100 is the size of the handhelds, whatever the screen. Until 1.3.4 there were
 * three steps (ui_scale 0 AUTO, 1 COMPACT, 2 COMFORTABLE): 100, 90 and 109 % are exactly those. */
enum { UI_SIZE_MIN = 25, UI_SIZE_MAX = 200 };
typedef struct { int desktop_layout; int size; int split /* 0 when two pages fit, 1 never */; int keys /* 0 DAW shortcuts, 1 the pad's buttons */; int win_w, win_h, full /* the window as it was left; 0 = never moved */; } UiConfig;
extern UiConfig g_ui_config;
void ui_config_defaults(UiConfig *c);
int ui_config_load(UiConfig *c, const char *path);
int ui_config_old_scale(int size);          /* the nearest of the three, for older versions */
