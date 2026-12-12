#pragma once

// Native geometry of the original colour build.
//
// WIND 128 stores a QuickDraw bounds rectangle of {0, 0, 480, 640}; those
// dimensions describe the game window. PICT 128 is a 512x342 sprite/chrome
// atlas and must not be used as the display size. CODE 5's 0x1DD0 initializer
// subtracts the 72px HUD from the device width, proving the 568px game-area
// boundary. Toolbar coordinates remain registered diagnostic evidence.
namespace OIGeometry {
inline constexpr int kScreenWidth = 640;
inline constexpr int kScreenHeight = 480;

inline constexpr int kGameAreaWidth = 568;
inline constexpr int kGameplayAreaHeight = 448;

inline constexpr int kHudX = kGameAreaWidth;
inline constexpr int kHudWidth = 72;
inline constexpr int kHudPanelHeight = 162;
inline constexpr int kPlayer1HudY = 0;
inline constexpr int kPlayer2HudY = kScreenHeight - kHudPanelHeight;

inline constexpr int kToolbarY = kGameplayAreaHeight;
inline constexpr int kToolbarHeight = kScreenHeight - kToolbarY;
inline constexpr int kToolbarContentY = 454;
inline constexpr int kToolbarDescriptionX = 416;
inline constexpr int kToolbarDescriptionY = 458;

inline constexpr int kAtlasWidth = 512;
inline constexpr int kAtlasHeight = 342;

// CODE 5 0x1EAA constructs a padded offscreen port by adding 96 to the
// 568x480 screen rectangle. These are A5 Rect bottom/right fields, not the
// visible playfield width/height implied by their older names.
inline constexpr int kOffscreenPortBottom = 576;
inline constexpr int kOffscreenPortRight = 664;

// Keep the host output native-sized while captures are the authenticity
// oracle.  A user-selectable integer presentation scale can be added later
// without changing the logical framebuffer.
inline constexpr int kWindowScale = 1;
}
