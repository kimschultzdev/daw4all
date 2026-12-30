#include <assert.h>
#include <stdio.h>
#include "../src/ui_config.h"

static void put(const char *s) { FILE *f = fopen("build/test/ui-settings.conf", "w"); assert(f); fputs(s, f); fclose(f); }
int main(void) {
    UiConfig c;
    const char *P = "build/test/ui-settings.conf";
    ui_config_defaults(&c);
    assert(!c.desktop_layout && c.size == 100 && !c.split && !c.keys && !c.win_w && !c.full);
    put("desktop_layout 1\nui_scale 2\nunknown 99\n");                     /* up to 1.3: three steps */
    assert(ui_config_load(&c, P) == 0 && c.desktop_layout && c.size == 109);
    ui_config_defaults(&c); put("ui_scale 1\n"); ui_config_load(&c, P); assert(c.size == 90);
    ui_config_defaults(&c); put("ui_size 55\nui_scale 1\nsplit 1\nkeys 1\nwin_w 1280\nwin_h 800\nfull 1\n"); ui_config_load(&c, P);
    assert(c.size == 55 && c.split && c.keys && c.win_w == 1280 && c.win_h == 800 && c.full);          /* ui_size wins, in any order */
    ui_config_defaults(&c); put("ui_size 5000\nui_scale 7\nwin_w 3\n"); ui_config_load(&c, P); assert(c.size == UI_SIZE_MAX && !c.win_w);
    assert(ui_config_old_scale(100) == 0 && ui_config_old_scale(90) == 1 && ui_config_old_scale(109) == 2 && ui_config_old_scale(50) == 1);
    assert(ui_config_load(&c, "build/test/not-there.conf") != 0);
    puts("ui config: sizes, old settings, limits OK");
    return 0;
}
