#pragma once

enum { UI_SCALE_AUTO, UI_SCALE_COMPACT, UI_SCALE_COMFORTABLE };
typedef struct { int desktop_layout; int scale; } UiConfig;
extern UiConfig g_ui_config;
void ui_config_defaults(UiConfig *c);
int ui_config_load(UiConfig *c, const char *path);
