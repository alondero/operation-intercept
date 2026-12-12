#pragma once
#include <PommeTypes.h>
#include <cstdint>

// Normalized ForeColor/PaintRect intent, independent of host pixel delivery.
struct RectDrawRuntime {
    void (*fore_color)(uint32_t color);
    void (*paint_rect)(const Rect& rect);
};
extern const RectDrawRuntime* g_rect_draw_runtime;
