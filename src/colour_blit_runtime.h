#pragma once
#include <cstdint>

// Original four-bit movers read Macintosh pointer tables and big-endian LONGs.
// The mapper receives physical 24-bit 68000 addresses and must return stable,
// owned contiguous bytes. No Pomme/host-pointer cast or default mapper exists.
struct ColourBlitRuntime {
    uint8_t* (*map_record)(uint32_t address,uint32_t byte_count);
    // Optional read-only evidence of each original LONG write, after mutation.
    // Includes intermediate AND writes as well as final ADD/MOVE writes.
    void (*observe_write)(uint32_t address,uint32_t before,uint32_t value)=nullptr;
};
extern const ColourBlitRuntime* g_colour_blit_runtime;
