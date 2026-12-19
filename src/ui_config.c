#include "ui_config.h"
#include <stdio.h>
#include <string.h>

UiConfig g_ui_config;

void ui_config_defaults(UiConfig *c) { c->desktop_layout = 0; c->scale = UI_SCALE_AUTO; }
int ui_config_load(UiConfig *c, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char key[64]; int value;
    while (fscanf(f, "%63s %d", key, &value) == 2) {
        if (!strcmp(key, "desktop_layout")) c->desktop_layout = value != 0;
        else if (!strcmp(key, "ui_scale")) c->scale = value < 0 || value > UI_SCALE_COMFORTABLE ? UI_SCALE_AUTO : value;
    }
    fclose(f);
    return 0;
}
