#include "ui_input.h"

UiInput g_ui_input;

static int contains(SDL_Rect r, int x, int y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

void ui_input_init(UiInput *ui) {
    ui->count = 0;
    ui->hover = -1;
    ui->capture = -1;
}

void ui_input_begin(UiInput *ui) {
    ui->count = 0;
    ui->hover = -1;
}

int ui_input_add(UiInput *ui, UiControl control) {
    if (ui->count >= (int)(sizeof ui->controls / sizeof ui->controls[0])) return -1;
    control.flags |= ui->tag;
    ui->controls[ui->count] = control;
    return ui->count++;
}

const UiControl *ui_input_at(const UiInput *ui, int x, int y) {
    /* Last registered control wins, allowing intentional overlays. */
    for (int i = ui->count - 1; i >= 0; i--)
        if (contains(ui->controls[i].rect, x, y)) return &ui->controls[i];
    return NULL;
}
int ui_input_hit(const UiInput *ui, int x, int y) { const UiControl *c = ui_input_at(ui, x, y); return c ? c->id : -1; }
const UiControl *ui_input_find(const UiInput *ui, int id) {
    for (int i = ui->count - 1; i >= 0; i--) if (ui->controls[i].id == id) return &ui->controls[i];
    return NULL;
}

void ui_input_set_hover(UiInput *ui, int x, int y) {
    ui->hover = ui_input_hit(ui, x, y);
}

int ui_input_hover(const UiInput *ui) { return ui->hover; }
void ui_input_capture(UiInput *ui, int id) { ui->capture = id; }
int ui_input_captured(const UiInput *ui) { return ui->capture; }
void ui_input_release(UiInput *ui) { ui->capture = -1; }
