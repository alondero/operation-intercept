#pragma once
#include <cstdint>

// Explicit QuickDraw dependencies of CODE 5 0x1EAA. Macintosh addresses only.
// local_rect names eight stable mapped bytes for the original stack-local Rect.
// No default drawing implementation; authentic entry remains blocked.
struct OffscreenRuntime {
    uint32_t local_rect;
    void (*set_port)(uint32_t port);
    void (*fore_color)(uint32_t colour);
    void (*clip_rect)(uint32_t rect);
    void (*rect_region)(uint32_t rect, uint32_t region);
    void (*paint_rect)(uint32_t rect);
    void (*draw_picture)(uint16_t resource_id, uint32_t port, uint16_t h, uint16_t v);
    // Optional Toolbox SetRect provider for composed startup call tracing.
    // Without one the recovered caller writes its eight proven Rect bytes.
    void (*set_rect)(uint32_t rect,uint16_t left,uint16_t top,uint16_t right,uint16_t bottom)=nullptr;
};
extern const OffscreenRuntime* g_offscreen_runtime;
