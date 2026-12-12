#pragma once
#include <cstdint>

// Window Manager host boundary. Window records, reordering, and screen
// compositing stay outside the static game-logic contract; the exact ordered
// arguments are original logic.
struct WindowRuntime {
    void (*move_window)(uint32_t window, uint16_t horizontal, uint16_t vertical,
                        uint8_t bring_to_front);
};
extern const WindowRuntime* g_window_runtime;

void mac_move_window(uint32_t window, uint16_t horizontal, uint16_t vertical,
                     uint8_t bring_to_front);
