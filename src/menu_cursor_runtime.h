#pragma once
#include <cstdint>

// Menu cursor hit-test host boundary. Button/GetMouse/PtInRect are Toolbox
// input and geometry services; render_item is the separately inventoried
// CODE 5 0x36DC composition boundary.
struct MenuCursorRuntime {
    bool (*button)();
    void (*get_mouse)(int16_t* horizontal,int16_t* vertical);
    bool (*pt_in_rect)(int16_t horizontal,int16_t vertical,
                       int16_t top,int16_t left,int16_t bottom,int16_t right);
    void (*render_item)(int16_t item);
};
extern const MenuCursorRuntime* g_menu_cursor_runtime;
