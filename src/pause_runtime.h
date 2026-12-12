#pragma once

#include <PommeTypes.h>
#include <cstdint>

// CODE 8 0x0000's 20-byte call to JT051: two ports and six words.
// This records the call boundary, not verified QuickDraw output.
struct PausePanelCall {
    uint32_t source_port;
    uint32_t destination_port;
    int16_t source_left;
    int16_t source_top;
    int16_t destination_left;
    int16_t destination_top;
    int16_t width;
    int16_t height;
};

// Deterministic pause dependencies. The host event/drawing bridge is not yet
// verified; an absent runtime must fail instead of inventing elapsed time.
struct PauseRuntime {
    uint32_t (*tick_count)();
    void (*draw_panel)(const PausePanelCall& call);
    void (*poll_sound)();                 // JT078 boundary
    bool (*key_down)(uint16_t keycode);   // JT085 boundary
    void (*fore_color)(uint32_t color);
    void (*paint_rect)(const Rect& rect);
};

extern const PauseRuntime* g_pause_runtime;
