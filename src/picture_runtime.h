#pragma once
#include <PommeTypes.h>
#include <cstdint>

// JT048 resource/draw dependencies. Handles and ports are Macintosh tokens.
// No default host bridge; recorded draw intent does not establish pixel parity.
struct PictureRuntime {
    uint32_t (*get_port)();
    void (*set_port)(uint32_t port);
    uint32_t (*get_picture)(uint16_t resource_id);
    uint8_t* (*map_record)(uint32_t address, uint32_t byte_count);
    void (*resource_error)(uint32_t pascal_string);
    void (*draw_picture)(uint32_t picture_handle, const Rect& destination);
    void (*release_resource)(uint32_t picture_handle);
};
extern const PictureRuntime* g_picture_runtime;
