#pragma once
#include <SDL2/SDL.h>

typedef struct {
    SDL_Rect rect;
    int id;
    unsigned flags;
} UiControl;

typedef struct {
    UiControl controls[512];
    int count;
    int hover;
    int capture;
} UiInput;

void ui_input_init(UiInput *ui);
void ui_input_begin(UiInput *ui);
int ui_input_add(UiInput *ui, UiControl control);
int ui_input_hit(const UiInput *ui, int x, int y);
void ui_input_set_hover(UiInput *ui, int x, int y);
int ui_input_hover(const UiInput *ui);
void ui_input_capture(UiInput *ui, int id);
int ui_input_captured(const UiInput *ui);
void ui_input_release(UiInput *ui);
