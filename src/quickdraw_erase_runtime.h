#pragma once
#include <cstdint>

// QuickDraw erase/progress-call boundary for CODE 5 0x08DE. Addresses are
// Macintosh tokens; pattern contents, port state, and pixel output remain host owned.
struct QuickDrawEraseRuntime {
    uint32_t local_rect;
    void (*set_port)(uint32_t port);
    void (*set_rect)(uint32_t rect, uint16_t left, uint16_t top, uint16_t right, uint16_t bottom);
    void (*fore_color)(uint32_t color);
    void (*pm_back_color)(uint16_t color);
    void (*back_pat)(uint32_t pattern_address);
    void (*erase_rect)(uint32_t rect);
};
extern const QuickDrawEraseRuntime* g_quickdraw_erase_runtime;
