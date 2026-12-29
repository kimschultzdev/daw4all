#include "ui_config.h"
#include <stdio.h>
#include <string.h>

UiConfig g_ui_config = { 0, 100, 0, 0, 0, 0, 0 };

void ui_config_defaults(UiConfig *c) { c->desktop_layout = 0; c->size = 100; c->split = 0; c->keys = 0; c->win_w = c->win_h = c->full = 0; }
int ui_config_old_scale(int size) { return size < 95 ? 1 : size > 104 ? 2 : 0; }
int ui_config_load(UiConfig *c, const char *path) {
    static const int OLD[3] = { 100, 90, 109 };
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char key[64]; int value, size = 0;
    while (fscanf(f, "%63s %d", key, &value) == 2) {
        if (!strcmp(key, "desktop_layout")) c->desktop_layout = value != 0;
        else if (!strcmp(key, "split")) c->split = value != 0;
        else if (!strcmp(key, "win_w")) c->win_w = value < 320 || value > 16384 ? 0 : value;
        else if (!strcmp(key, "win_h")) c->win_h = value < 320 || value > 16384 ? 0 : value;
        else if (!strcmp(key, "full")) c->full = value != 0;
        else if (!strcmp(key, "keys")) c->keys = value != 0;
        else if (!strcmp(key, "ui_scale")) c->size = OLD[value < 0 || value > 2 ? 0 : value];
        else if (!strcmp(key, "ui_size")) size = value < UI_SIZE_MIN ? UI_SIZE_MIN : value > UI_SIZE_MAX ? UI_SIZE_MAX : value;
    }
    if (size) c->size = size;
    fclose(f);
    return 0;
}
