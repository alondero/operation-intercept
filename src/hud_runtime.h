#pragma once

#include <PommeTypes.h>
#include <cstdint>

// Numeric-status QuickDraw boundary. Text is a Macintosh Pascal string;
// supplied metrics are fixture data, not proof of a host font's pixel parity.
struct HudRuntime {
    int16_t (*string_width)(const uint8_t* text);
    void (*text_size)(int16_t size);
    void (*text_mode)(int16_t mode);
    void (*palette_back)(int16_t index);
    void (*palette_fore)(int16_t index);
    void (*back_color)(int32_t color);
    void (*fore_color)(int32_t color);
    void (*move_to)(int16_t horizontal, int16_t vertical);
    void (*draw_string)(const uint8_t* text);
    void (*set_rect)(Rect* rect, int16_t left, int16_t top, int16_t right, int16_t bottom);
    void (*erase_rect)(const Rect* rect);
    void (*text_face)(int16_t face);
    void (*text_font)(int16_t font);
    void (*paint_rect)(const Rect* rect);
    bool (*pt_in_rect)(Point point, const Rect* rect);
    void (*show_cursor)();
    void (*hide_cursor)();
};

extern const HudRuntime* g_hud_runtime;
