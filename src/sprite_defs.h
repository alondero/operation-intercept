#pragma once
// =============================================================================
// sprite_defs.h — Sprite sheet sub-rectangle definitions
//
// Resource 128 (512x342) contains all game sprites packed together.
// These rectangles define source regions for SDL_RenderCopy.
// Coordinates are approximate and will be refined iteratively.
// =============================================================================

#include <SDL.h>

enum SpriteID {
    // Player ships (left column of atlas, top section)
    SPRITE_PLAYER_UP = 0,
    SPRITE_PLAYER_LEFT,
    SPRITE_PLAYER_RIGHT,
    SPRITE_PLAYER_DOWN,

    // Enemy ships — red variants (rows below player in left column)
    SPRITE_ENEMY_RED_UP,
    SPRITE_ENEMY_RED_DOWN,
    SPRITE_ENEMY_RED_LEFT,
    SPRITE_ENEMY_RED_RIGHT,

    // Enemy ships — blue variants
    SPRITE_ENEMY_BLUE_UP,
    SPRITE_ENEMY_BLUE_DOWN,
    SPRITE_ENEMY_BLUE_LEFT,
    SPRITE_ENEMY_BLUE_RIGHT,

    // Toolbar icons (bottom row)
    SPRITE_TOOLBAR_ARROW,
    SPRITE_TOOLBAR_MAP,
    SPRITE_TOOLBAR_SHIP,
    SPRITE_TOOLBAR_GRID,
    SPRITE_TOOLBAR_INFO,
    SPRITE_TOOLBAR_HELP,
    SPRITE_TOOLBAR_EXTRA1,
    SPRITE_TOOLBAR_EXTRA2,

    // Right-column indicators (circular gauges)
    SPRITE_INDICATOR_1,
    SPRITE_INDICATOR_2,
    SPRITE_INDICATOR_3,
    SPRITE_INDICATOR_4,

    // Pausing dialog overlay
    SPRITE_PAUSE_DIALOG,

    SPRITE_PROJECTILE,

    SPRITE_COUNT
};

// Source rectangles within resource 128 (512x342 sprite sheet).
// Format: { x, y, w, h }
//
// ATLAS ANALYSIS (Python pixel analysis, pure-black background):
// - Top-down small fighters (panel ships): (76,87) RED 18x13, (96,87) BLUE 18x13
// - Top-down large player ships: (76,104) RED 17x21, (96,104) BLUE 17x21
// - (78,156) is the DG (Damn Good) studio logo building, NOT a player ship
//   (prior code incorrectly treated this as SPRITE_PLAYER_UP — see s67 fix)
// - Enemy ships: paired regions at y=188,238 (red DD0806 left, blue 0101EF right)
// - Toolbar icons: (148,290) 34x25 each, 34px stride starting at x=148
//   Icon content verified at y=290-314 with colored pixels; gray separator at y=316-341
//
// NOTE: The game uses SDL_RenderCopy which copies pixel data directly.
// If sprites appear wrong, check: (1) correct atlas PNG loaded, (2) correct src rect,
// (3) dst position matches game coordinates, (4) color key / alpha handling.
inline const SDL_Rect SPRITE_RECTS[SPRITE_COUNT] = {
    // Large top-down RED player ship — atlas (76,104) 17x21
    // (was wrongly {78,156} DG logo building before s67 fix; see s67 mem).
    // All 4 directional variants point to the same rect — the game rotates/flips
    // the sprite at runtime. LEFT/RIGHT/DOWN are reserved enum values (unused at
    // present — see seg8.cpp:3577 which uses only SPRITE_PLAYER_UP for the
    // ship-selection dialog sprite).
    [SPRITE_PLAYER_UP]     = { 76, 104, 17, 21 },
    [SPRITE_PLAYER_LEFT]   = { 76, 104, 17, 21 },
    [SPRITE_PLAYER_RIGHT]  = { 76, 104, 17, 21 },
    [SPRITE_PLAYER_DOWN]   = { 76, 104, 17, 21 },

    // Red enemy: Red Small Fighter — CORRECTED from atlas pixel analysis
    // Atlas pair at y=87: Red=(76, 87, 18x13), Blue=(96, 87, 18x13)
    // These are the smallest enemy sprites
    [SPRITE_ENEMY_RED_UP]    = { 76, 87, 18, 13 },
    [SPRITE_ENEMY_RED_DOWN]  = { 76, 87, 18, 13 },
    [SPRITE_ENEMY_RED_LEFT]  = { 76, 87, 18, 13 },
    [SPRITE_ENEMY_RED_RIGHT] = { 76, 87, 18, 13 },

    // Blue enemy: Blue Small Fighter
    [SPRITE_ENEMY_BLUE_UP]    = { 96, 87, 18, 13 },
    [SPRITE_ENEMY_BLUE_DOWN]  = { 96, 87, 18, 13 },
    [SPRITE_ENEMY_BLUE_LEFT]  = { 96, 87, 18, 13 },
    [SPRITE_ENEMY_BLUE_RIGHT] = { 96, 87, 18, 13 },

    // Toolbar icons (bottom strip) — VERIFIED from pixel analysis
    // Atlas y=290 (NOT 295 or 316), each icon 34x25, stride 34px starting at x=148
    // Icon content runs y=290 to y=314, verified by colored pixel presence
    [SPRITE_TOOLBAR_ARROW] = { 148, 290, 34, 25 },
    [SPRITE_TOOLBAR_MAP]   = { 182, 290, 34, 25 },
    [SPRITE_TOOLBAR_SHIP]  = { 216, 290, 34, 25 },
    [SPRITE_TOOLBAR_GRID]  = { 250, 290, 34, 25 },
    [SPRITE_TOOLBAR_INFO]  = { 284, 290, 34, 25 },
    [SPRITE_TOOLBAR_HELP]  = { 318, 290, 34, 25 },
    [SPRITE_TOOLBAR_EXTRA1] = { 352, 290, 34, 25 },
    [SPRITE_TOOLBAR_EXTRA2] = { 386, 290, 34, 25 },

    // Right-column UI indicators (from UI icon grid at x≈417)
    [SPRITE_INDICATOR_1] = { 417,  12, 22, 22 },  // Target Reticle (White)
    [SPRITE_INDICATOR_2] = { 417,  53, 22, 22 },  // Target Reticle (Green)
    [SPRITE_INDICATOR_3] = { 417, 105, 22, 22 },  // Health Pack / Battery
    [SPRITE_INDICATOR_4] = { 417, 157, 22, 22 },  // Red Ship Portrait

    // Pausing dialog (center) - placeholder
    [SPRITE_PAUSE_DIALOG] = { 150, 120, 260, 80 },

    // Projectile: drawn as bright rectangle, not from atlas
    [SPRITE_PROJECTILE]   = { 0, 0, 4, 8 },
};

// =============================================================================
// PICT 128 UI Panel Sub-Rectangles (512x342)
// These rectangles define the major UI panel regions within the sprite sheet.
// Format: { x, y, width, height }
// =============================================================================

// Left-side panels: vertical bars containing fuel/status indicators for each player
// P1/P2 HUD Panel Source Rect (PICT 128 atlas 512x342) — moved to seg8.cpp
// as PICT128_PANEL_SRC since it's only used inside render_game_chrome()
// (single rect, applied at two destination y-offsets for P1 and P2 panels).
// Atlas analysis:
// - GRAY (128,128,128) content spans x=7-488, y=0-155 (481px wide!)
// - GOLD (255,246,16) vertical dashes at x=0,5,10,15,20,25,30,35,40,45
// - Player ship (cyan/teal) starts at y=165+ — below panel content
// - Panel source: x=7..50, scaled to 82px display width (~1.91x)

// Bottom toolbar region and description bevel
// VERIFIED from pixel analysis:
// - Icon content runs y=290 to y=314 (25 pixels tall) with colored pixels throughout
// - Gray separator stripe at y=316-341 (26 pixels)
// - The strip ends at x=415 (not x=420) to avoid overlapping the description bevel
//   which starts at x=420 with darker gray pixels and separators
// Strip: {148, 290, 267, 25} (covers icons, ends before bevel at x=420)
// Description bevel: exact empty field at x=339..485, y=320..337.  The
// similarly coloured area at x=420,y=290 overlaps the right-hand reticle
// sprites and is not the toolbar description field.
inline constexpr SDL_Rect PICT128_TOOLBAR_STRIP      = { 148, 290, 267, 25 };
inline constexpr SDL_Rect PICT128_TOOLBAR_DESC_BEVEL = { 339, 320, 147, 18 };
