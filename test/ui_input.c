#include <assert.h>
#include <stdio.h>
#include "../src/ui_input.h"

int main(void) {
    UiInput ui;
    ui_input_init(&ui);
    ui_input_begin(&ui);
    assert(ui_input_add(&ui, (UiControl){ .rect = { 10, 20, 100, 40 }, .id = 7 }) == 0);
    assert(ui_input_add(&ui, (UiControl){ .rect = { 10, 70, 100, 40 }, .id = 8 }) == 1);
    assert(ui_input_hit(&ui, 10, 20) == 7);
    assert(ui_input_hit(&ui, 109, 59) == 7);
    assert(ui_input_hit(&ui, 50, 100) == 8);
    assert(ui_input_hit(&ui, 110, 60) == -1);
    assert(ui_input_hit(&ui, -1, 20) == -1);
    ui_input_set_hover(&ui, 12, 22);
    assert(ui_input_hover(&ui) == 7);
    ui_input_capture(&ui, 7);
    assert(ui_input_captured(&ui) == 7);
    ui_input_release(&ui);
    assert(ui_input_captured(&ui) == -1);
    ui_input_begin(&ui);
    assert(ui.count == 0 && ui_input_hover(&ui) == -1 && ui_input_captured(&ui) == -1);
    puts("ui input: hit testing, hover and capture OK");
    return 0;
}
