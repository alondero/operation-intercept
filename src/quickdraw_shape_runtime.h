#pragma once
#include <cstdint>
#include "dialog_item_runtime.h"

// Narrow QuickDraw shape host boundary. The current port, pen state, pixel
// delivery, and rectangle object storage remain host concerns; argument order
// and rectangle mutation are part of the translated contract.
struct QuickDrawShapeRuntime {
    void (*pen_size)(uint16_t width, uint16_t height);
    void (*inset_rect)(DialogItemRect* rect, int16_t dh, int16_t dv);
    void (*frame_round_rect)(const DialogItemRect* rect, uint16_t oval_width, uint16_t oval_height);
};
extern const QuickDrawShapeRuntime* g_quickdraw_shape_runtime;
