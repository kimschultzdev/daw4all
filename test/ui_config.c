#include <assert.h>
#include <stdio.h>
#include "../src/ui_config.h"

int main(void) {
    UiConfig c;
    ui_config_defaults(&c);
    assert(c.desktop_layout == 0 && c.scale == UI_SCALE_AUTO);
    FILE *f = fopen("build/test/ui-settings.conf", "w");
    fputs("desktop_layout 1\nui_scale 2\nunknown 99\n", f); fclose(f);
    assert(ui_config_load(&c, "build/test/ui-settings.conf") == 0);
    assert(c.desktop_layout == 1 && c.scale == UI_SCALE_COMFORTABLE);
    puts("ui config: desktop mode and scale persistence OK");
    return 0;
}
