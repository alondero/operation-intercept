#pragma once
#include <cstdint>

// Narrow display-device host boundary. Device handles and the selector-based
// display/palette dispatch remain host concerns; argument order is translated.
struct DisplayRuntime {
    uint32_t (*get_main_device)();
    void (*dispatch_a13)(uint32_t stacked_long, uint16_t a5_word, uint32_t device_handle);
};
extern const DisplayRuntime* g_display_runtime;
