#pragma once
#include <cstdint>

// Explicit Toolbox seam for JT044. Addresses are 32-bit Macintosh tokens,
// never truncated host pointers. No default allocation or OpenCPort surrogate.
struct ColourPortRuntime {
    void (*set_device)(uint32_t device_handle);
    uint32_t (*new_pointer)(uint32_t byte_count, bool clear);
    void (*open_colour_port)(uint32_t port);
    void (*allocation_error)(uint32_t pascal_string);
    // Returns owned, contiguous big-endian record bytes, or null. Storage must
    // stay stable across the call; no implicit scratch or host-pointer fallback.
    uint8_t* (*map_record)(uint32_t address, uint32_t byte_count);
};
extern const ColourPortRuntime* g_colour_port_runtime;
