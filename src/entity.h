#pragma once
// =============================================================================
// entity.h — Operation Intercept Entity Structure
//
// Represents the 250-byte entity structure used in the game.
// These are managed in an array of 20 slots, copied from a template at startup.
// =============================================================================

#include <cstdint>

struct Entity {
    // 250 bytes raw data initially
    // As we decode the assembly, we will map these to named typed fields.
    uint8_t raw[250];

    // Helpers to read/write specific fields inside the raw array
    // (Data is stored big-endian matching the original Mac memory)
    uint16_t read16(int offset) const {
        if (offset < 0 || offset + 1 >= (int)sizeof(raw)) return 0;
        return (uint16_t(raw[offset]) << 8) | raw[offset + 1];
    }
    uint32_t read32(int offset) const {
        if (offset < 0 || offset + 3 >= (int)sizeof(raw)) return 0;
        return (uint32_t(raw[offset]) << 24) | (uint32_t(raw[offset+1]) << 16) |
               (uint32_t(raw[offset+2]) << 8)  | raw[offset+3];
    }
    void write16(int offset, uint16_t val) {
        if (offset < 0 || offset + 1 >= (int)sizeof(raw)) return;
        raw[offset]   = (val >> 8) & 0xFF;
        raw[offset+1] = val & 0xFF;
    }
    void write32(int offset, uint32_t val) {
        if (offset < 0 || offset + 3 >= (int)sizeof(raw)) return;
        raw[offset]   = (val >> 24) & 0xFF;
        raw[offset+1] = (val >> 16) & 0xFF;
        raw[offset+2] = (val >>  8) & 0xFF;
        raw[offset+3] =  val        & 0xFF;
    }
    
    // Named fields will be added here:
    // e.g. int16_t x_pos() const { return read16(0x02); }

    // ── Enemy slot field helpers ─────────────────────────────────────────
    // Enemy slots use offsets $20-$50 (84 bytes total).
    // active at offset $20 = index 0x20 in raw[]
    uint8_t& active()     { return raw[0x20]; }
    uint8_t  active()    const { return raw[0x20]; }
    uint8_t& flags1()    { return raw[0x21]; }
    uint8_t& flags2()    { return raw[0x22]; }
    uint16_t& x_pos()    { return *(uint16_t*)&raw[0x24]; }
    uint16_t& y_pos()    { return *(uint16_t*)&raw[0x26]; }
    uint16_t& x_vel()    { return *(uint16_t*)&raw[0x2C]; }
    uint16_t& y_vel()    { return *(uint16_t*)&raw[0x30]; }
    uint16_t& health()   { return *(uint16_t*)&raw[0x32]; }
    uint16_t& max_health(){ return *(uint16_t*)&raw[0x34]; }
    uint8_t& type3_flags() { return raw[0x36]; }
    uint8_t& type4_flags() { return raw[0x37]; }
    uint16_t& type_id()  { return *(uint16_t*)&raw[0x40]; }
    uint16_t& state()    { return *(uint16_t*)&raw[0x4C]; }
    uint16_t& timer()    { return *(uint16_t*)&raw[0x4E]; }
    uint32_t& data_ptr() { return *(uint32_t*)&raw[0x50]; }
};
