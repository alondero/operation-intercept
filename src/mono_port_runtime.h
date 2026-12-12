#pragma once
#include <cstdint>

// Monochrome QuickDraw port host boundary for CODE 4 0x022C. The runtime owns
// Memory Manager allocation, OpenPort/region contents, port selection, erasing,
// and the fatal-error path; translated game logic keeps address arithmetic and ordering.
struct MonoPortRuntime {
    uint32_t (*get_port)();
    uint32_t (*new_pointer)(int32_t byte_count);
    void (*open_port)(uint32_t port);
    void (*rect_region)(uint32_t region_handle, uint32_t rect);
    void (*set_port)(uint32_t port);
    void (*erase_rect)(uint32_t rect);
    void (*allocation_error)(uint32_t pascal_string);
    // Optional absolute-memory mapper for caller-owned records outside the
    // harness scratch/A5 windows (notably the original stack-local Rect).
    uint8_t* (*map_record)(uint32_t address,uint32_t size)=nullptr;
};
extern const MonoPortRuntime* g_mono_port_runtime;
