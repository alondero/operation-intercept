#pragma once

// Provisional text provider used while the original New York and Geneva
// QuickDraw font strikes are unavailable.  Keeping this behind one project
// header also avoids including Pomme's unguarded SysFont header twice in a
// translation unit.

#include <SDL.h>
#include <Graphics/SysFont.h>

#include <cstdint>
#include <string_view>

namespace OIText {

// Preserve the original QuickDraw state at call sites even though the only
// in-tree rasterizer is Pomme's one-strike ASCII fallback. An exact provider
// can therefore replace it without another renderer rewrite.
struct QuickDrawState {
    int16_t font_id;
    int16_t point_size;
    uint8_t face;
    int16_t mode;
    int16_t foreground_index;
};

inline constexpr int16_t kNewYork = 2;
inline constexpr int16_t kGeneva = 3;
inline constexpr uint8_t kPlain = 0;
inline constexpr uint8_t kBold = 1;
inline constexpr int16_t kSrcCopy = 0;
inline constexpr int16_t kSrcOr = 1;

// Explicitly provisional: family, size, face, and transfer mode are not yet
// honored, and non-ASCII MacRoman bytes use Pomme's placeholder glyph.
inline int pomme_fallback_width(std::string_view text)
{
    if (text.empty()) return 0;
    int width = -Pomme::SysFont::charSpacing;
    for (char ch : text) {
        width += Pomme::SysFont::charSpacing;
        width += Pomme::SysFont::GetGlyph(ch).width;
    }
    return width;
}

inline void draw_pomme_fallback_at_top(
    SDL_Renderer* r, int x, int top, std::string_view text,
    uint8_t red, uint8_t green, uint8_t blue)
{
    if (!r || text.empty()) return;
    SDL_SetRenderDrawColor(r, red, green, blue, 255);
    int pen_x = x;
    for (char ch : text) {
        const auto& glyph = Pomme::SysFont::GetGlyph(ch);
        const int glyph_x = pen_x - Pomme::SysFont::leftMargin;
        for (int row = 0; row < Pomme::SysFont::rows; ++row) {
            unsigned short bits = glyph.bits[row];
            for (int col = 0; col < Pomme::SysFont::widthBits; ++col) {
                if (bits & (1u << col)) {
                    SDL_RenderDrawPoint(r, glyph_x + col, top + row);
                }
            }
        }
        pen_x += glyph.width + Pomme::SysFont::charSpacing;
    }
}

// QuickDraw MoveTo/DrawString takes a baseline. Pomme's fallback is always
// transparent, so mode 0 background replacement remains an explicit gap.
inline void draw_quickdraw_text(
    SDL_Renderer* r, int x, int baseline, std::string_view text,
    const QuickDrawState& state,
    uint8_t red, uint8_t green, uint8_t blue)
{
    (void)state;
    draw_pomme_fallback_at_top(
        r, x, baseline - Pomme::SysFont::ascend, text, red, green, blue);
}

inline void draw_quickdraw_text_centered(
    SDL_Renderer* r, int left, int width, int baseline, std::string_view text,
    const QuickDrawState& state,
    uint8_t red, uint8_t green, uint8_t blue)
{
    const int x = left + (width - pomme_fallback_width(text)) / 2;
    draw_quickdraw_text(r, x, baseline, text, state, red, green, blue);
}

} // namespace OIText
