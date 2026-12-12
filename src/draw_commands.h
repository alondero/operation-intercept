#pragma once

#include <PommeTypes.h>
#include <cstdint>

// Mac addresses stay numeric: they are not host PixMap pointers. This seam
// records CopyBits intent; palette, clipping and pixels need separate evidence.
struct CopyBitsCommand {
    uint32_t source_bitmap;
    uint32_t destination_bitmap;
    Rect source_rect;
    Rect destination_rect;
    int16_t mode;
    uint32_t mask_region;
};

extern void (*g_copybits_sink)(const CopyBitsCommand& command);
