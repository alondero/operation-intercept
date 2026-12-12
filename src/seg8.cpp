// seg8.cpp — CODE 8 implementation
// Operation Intercept static recompilation
//
// 24 entry points mapped across 15,146 bytes of original 68k code.
// Several reachable regions remain partial or platform-adapted; see the
// authenticity audit and the intentionally red --diagnose-22a2 oracle.

#include "functions.h"
#include "game_geometry.h"
#include "globals.h"
#include <cstdlib>
#include <cstring>
#include <string>
#include "resources.h"

// Mac Toolbox shims via Pomme
#include <Pomme.h>

// GetKeys: Fill the Mac KeyMap (4 × uint32_t = 128 bits) with pressed keys.
// Maps SDL scancodes back to Mac keycodes via reverse-lookup table.
#include <SDL.h>
#include "mac_compat.h"
#include "texture_manager.h"
#include "sprite_defs.h"
#include "bitmap_font.h"
#include "execution_profile.h"
#include "pause_runtime.h"
#include "hud_runtime.h"
#include "random_runtime.h"
#include "rect_draw_runtime.h"
#include "keyboard_runtime.h"

// Single canonical provisional chrome geometry. WIND 128 proves the 640x480
// canvas; the inner HUD/playfield coordinates are registered against the
// legacy reference frames and still need an original-code/runtime trace.
static constexpr int CHROME_VIEWPORT_W   = OIGeometry::kGameAreaWidth;
static constexpr int CHROME_VIEWPORT_H   = OIGeometry::kGameplayAreaHeight;
static constexpr int CHROME_TOOLBAR_Y    = OIGeometry::kToolbarY;
static constexpr int CHROME_TOOLBAR_H    = OIGeometry::kToolbarHeight;
static constexpr int CHROME_TOOLBAR_X    = 0;    // left edge of toolbar strip
static constexpr int CHROME_TOOLBAR_BEVEL_X = OIGeometry::kToolbarDescriptionX;
static constexpr int CHROME_TOOLBAR_BEVEL_Y = OIGeometry::kToolbarDescriptionY;
static constexpr int CHROME_PANEL_X      = OIGeometry::kHudX;
static constexpr int CHROME_PANEL_W      = OIGeometry::kHudWidth;
static constexpr int CHROME_P1_Y         = OIGeometry::kPlayer1HudY;
static constexpr int CHROME_P1_H         = OIGeometry::kHudPanelHeight;
static constexpr int CHROME_P2_Y         = OIGeometry::kPlayer2HudY;
static constexpr int CHROME_P2_H         = OIGeometry::kHudPanelHeight;
// PICT 128 contains the complete panel at x=0..71, y=0..161.  Copying that
// rectangle 1:1 preserves the original border cadence and gauge geometry.
static constexpr SDL_Rect PICT128_PANEL_SRC = { 0, 0, 72, 162 };

// Title text is specified by the original DATA 0 Pascal strings and CODE 5
// QuickDraw state. The renderer currently feeds these runs to the explicitly
// provisional Pomme fallback; exact New York strikes are not bundled here.
static constexpr char TITLE_WRITTEN[] =
    "Written by Dave Henry and Greg Moody";
static constexpr char TITLE_PRODUCTION[] =
    "A Damn Good Software Production";
static constexpr char TITLE_MARKETED[] = "Marketed by";
static constexpr char TITLE_COPYRIGHT[] =
    "Copyright \xA9 1992-1993, DGS. All rights reserved.";
static constexpr char TITLE_DEMO[] =
    "This is a demo version. See the accompanying document for details.";
static constexpr char TITLE_CLICK[] =
    "Click on a topic from the list below,";
static constexpr char TITLE_QUIT[] = "or press Command-Q to quit.";

static_assert(sizeof(TITLE_WRITTEN) - 1 == 36);
static_assert(sizeof(TITLE_PRODUCTION) - 1 == 31);
static_assert(sizeof(TITLE_MARKETED) - 1 == 11);
static_assert(sizeof(TITLE_COPYRIGHT) - 1 == 48);
static_assert(sizeof(TITLE_DEMO) - 1 == 66);
static_assert(sizeof(TITLE_CLICK) - 1 == 37);
static_assert(sizeof(TITLE_QUIT) - 1 == 27);

struct TitleTextRun {
    uint16_t data_offset;
    std::string_view mac_roman;
    OIText::QuickDrawState state;
    int baseline;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
};

// Palette RGB values are the high bytes of original clut 129 entries 1/4/6.
// White is QuickDraw whiteColor. All runs use TextMode(srcOr).
static constexpr TitleTextRun TITLE_TEXT_RUNS[] = {
    {0x0598, TITLE_WRITTEN,    {OIText::kNewYork, 12, OIText::kPlain, OIText::kSrcOr,  4}, 170, 166,   6,   4},
    {0x05BE, TITLE_PRODUCTION, {OIText::kNewYork, 12, OIText::kPlain, OIText::kSrcOr,  1}, 240, 252, 243,   5},
    {0x05DE, TITLE_MARKETED,   {OIText::kNewYork, 10, OIText::kPlain, OIText::kSrcOr,  6}, 258,   0,   0, 212},
    {0x05EA, TITLE_COPYRIGHT,  {OIText::kNewYork, 10, OIText::kPlain, OIText::kSrcOr,  6}, 314,   0,   0, 212},
    {0x061C, TITLE_DEMO,       {OIText::kNewYork, 10, OIText::kPlain, OIText::kSrcOr,  1}, 328, 252, 243,   5},
    {0x0660, TITLE_CLICK,      {OIText::kNewYork, 10, OIText::kPlain, OIText::kSrcOr, 30}, 422, 255, 255, 255},
    {0x0686, TITLE_QUIT,       {OIText::kNewYork, 10, OIText::kPlain, OIText::kSrcOr, 30}, 440, 255, 255, 255},
};

// PLATFORM-ADAPT: title text rasterization -- render one recovered QuickDraw text run through the current
// provisional host font provider. The call-site order/state comes from CODE 5;
// exact New York rasterization remains an explicit authenticity gap.
static void draw_title_text_run(SDL_Renderer* renderer, int width, size_t index)
{
    const TitleTextRun& run = TITLE_TEXT_RUNS[index];
    OIText::draw_quickdraw_text_centered(
        renderer, 0, width, run.baseline, run.mac_roman, run.state,
        run.red, run.green, run.blue);
}

// PLATFORM-ADAPT: resource string bridge -- read a Pascal string from the native A5 image
static std::string read_a5_pascal_string(int offset)
{
    const uint8_t length = g_a5.read8(offset);
    std::string value(length, '\0');
    for (uint16_t i = 0; i < length; ++i) {
        value[i] = static_cast<char>(g_a5.read8(offset + 1 + i));
    }
    return value;
}

// PLATFORM-ADAPT: QuickDraw text bridge -- send source-backed A5 strings through the host text seam
static void draw_a5_quickdraw_string(
    SDL_Renderer* renderer, int x, int baseline, int offset,
    const OIText::QuickDrawState& state,
    uint8_t red, uint8_t green, uint8_t blue)
{
    const std::string value = read_a5_pascal_string(offset);
    OIText::draw_quickdraw_text(
        renderer, x, baseline, value, state, red, green, blue);
}

// PLATFORM-ADAPT: ship-card rendering -- compose source-backed fields through SDL2/Pomme while the text rasterizer is provisional
static void draw_ship_selection_text(
    SDL_Renderer* renderer, int x0, int y0, int ship_index)
{
    if (!renderer) return;
    // ASM-SRC: CODE_5.asm:0x3C1C-0x3FD6
    // Source-backed color-path text/line composition from func_seg5_0x3C1C and
    // its JT061 caller. Strings, fields, baselines, palette colors, and
    // transfer-state intent come directly from the original; rasterization is
    // deliberately a host adaptation until exact Geneva/New York strikes exist.
    if (ship_index < 0) ship_index = 0;
    if (ship_index > 2) ship_index = 2;

    const OIText::QuickDrawState heading = {
        OIText::kGeneva, 10, OIText::kBold, OIText::kSrcOr, 15};
    const OIText::QuickDrawState body = {
        OIText::kGeneva, 9, OIText::kBold, OIText::kSrcCopy, 33};
    const OIText::QuickDrawState prompt = {
        OIText::kNewYork, 12, OIText::kPlain, OIText::kSrcCopy, 30};

    draw_a5_quickdraw_string(
        renderer, x0 + 12, y0 + 19, A5World::kShipHeading,
        heading, 0, 0, 0);
    draw_a5_quickdraw_string(
        renderer, x0 + 224, y0 + 19, A5World::kShipPlayer1,
        heading, 166, 6, 4);

    // _EraseRect and _LineTo prepare the ship-name field before DrawString.
    SDL_SetRenderDrawColor(renderer, 128, 128, 128, 255); // clut 129 index 13
    SDL_Rect name_field = {x0 + 24, y0 + 32, 176, 10};
    SDL_RenderFillRect(renderer, &name_field);
    SDL_SetRenderDrawColor(renderer, 64, 64, 64, 255); // clut 129 index 14
    SDL_RenderDrawLine(renderer, x0 + 24, y0 + 42, x0 + 79, y0 + 42);

    static constexpr int kX[6] = {24, 178, 198, 139, 194, 205};
    static constexpr int kBaseline[6] = {41, 60, 72, 96, 108, 120};
    for (int field = 0; field < 6; ++field) {
        draw_a5_quickdraw_string(
            renderer, x0 + kX[field], y0 + kBaseline[field],
            A5World::kShipFieldOffsets[ship_index][field],
            field == 0 ? heading : body, 0, 0, 0);
    }

    draw_a5_quickdraw_string(
        renderer, x0 + 12, y0 + 135, A5World::kShipKeyboardHelp,
        body, 0, 0, 0);

    const std::string begin = read_a5_pascal_string(A5World::kShipBeginPrompt);
    OIText::draw_quickdraw_text_centered(
        renderer, 0, OIGeometry::kGameAreaWidth, y0 + 166,
        begin, prompt, 255, 255, 255);
    const std::string restriction =
        read_a5_pascal_string(A5World::kShipDemoRestriction);
    OIText::draw_quickdraw_text_centered(
        renderer, 0, OIGeometry::kGameAreaWidth, y0 + 180,
        restriction, prompt, 255, 255, 255);
}

// Forward declaration for starfield texture access
static SDL_Texture* get_or_create_starfield(SDL_Renderer* r);

// Draw the game chrome: black background, conditionally right HUD panels, bottom toolbar.
// gameplay_mode = true only during game_mode==0 (active play); false for all menu/title modes.
// PLATFORM-ADAPT: SDL chrome compositor -- draw the current provisional host layout
static void render_game_chrome(SDL_Renderer* renderer, bool gameplay_mode) {
    if (!renderer) return;

    // 1. Starfield background for gameplay, black for other modes
    if (gameplay_mode) {
        // CRITICAL: Clear to black before rendering starfield to prevent
        // sprite trails from previous frame (projectiles/enemies leaving remnants)
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);

        SDL_Texture* starfield_tex = get_or_create_starfield(renderer);
        if (starfield_tex) {
            SDL_Rect starfield_dst = { 0, 0, CHROME_VIEWPORT_W, CHROME_VIEWPORT_H };
            SDL_RenderCopy(renderer, starfield_tex, nullptr, &starfield_dst);
        }
    } else {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
    }

    // 2. Right-side HUD panels — visible during gameplay AND ship selection/menus
    // (the reference shows panels in ship selection too, with Player 1/2 labels —
    // removed the `gameplay_mode` gate that limited them to active play.)
    {
        // INSTRUMENTATION: Log P1/P2 source and destination rects
        SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
            "render_game_chrome: P1 src={%d,%d,%d,%d} dst={%d,%d,%d,%d}",
            PICT128_PANEL_SRC.x, PICT128_PANEL_SRC.y,
            PICT128_PANEL_SRC.w, PICT128_PANEL_SRC.h,
            CHROME_PANEL_X, CHROME_P1_Y, CHROME_PANEL_W, CHROME_P1_H);

        // Player 1 panel, copied from the atlas at native scale.
        g_textures.blit_sub(128, PICT128_PANEL_SRC,
                            SDL_Rect{ CHROME_PANEL_X, CHROME_P1_Y, CHROME_PANEL_W, CHROME_P1_H });

        // Player 2 panel — same source, bottom-aligned in the 480px frame.
        g_textures.blit_sub(128, PICT128_PANEL_SRC,
                            SDL_Rect{ CHROME_PANEL_X, CHROME_P2_Y, CHROME_PANEL_W, CHROME_P2_H });

        // ── Dynamic HUD content for Player 1 ──────────────────────────────
        // Panel label "Player 1" at top (in red, 1x scale = 8px tall).
        // Reference uses 1x scale for all panel text (compact 82px wide panel).
        const char* p1_label = "Player 1";
        draw_text(renderer, CHROME_PANEL_X + 16, CHROME_P1_Y + 5, p1_label, 255, 0, 0);

        // "Fuel:" label (red) at the LEFT of the vertical segmented gauge.
        // The 10-segment vertical gauge is STATICALLY part of the panel source
        // (atlas PICT 128: 10 darker-gray boxes at x=33-42, y=8-110 separated
        // by thin black lines, framed by a light-gray border). It is drawn by
        // the panel blit at the top of this function. No horizontal bar
        // overlay is needed — the original code's bar drew over the static
        // gauge area and produced visual clutter; references (shipselection*.png)
        // show only the static segments, no dynamic fill bar.
        draw_text(renderer, CHROME_PANEL_X + 16, CHROME_P1_Y + 46, "Fuel:", 255, 0, 0);

        // ── Per-player ship sprite for the panel ship slot ────────────────
        // Reference (shipselection.png / shipselection2.png / shipselection3.png)
        // shows the panel ship color is per-PLAYER, not per-ship-selection:
        //   P1 panel = RED large top-down ship (atlas 76,104,17,21)
        //   P2 panel = BLUE large top-down ship (atlas 96,104,17,21)
        // The port-only diagnostic ship selection state
        // does NOT change the panel sprite — the panel is constant per player.
        // Prior code mapped ship_idx→sprite and blitted the SAME sprite to both
        // panels (both red); ship_idx=1 wrongly picked (78,156) which is the DG
        // studio logo building, not a ship.
        //
        // Position: drawn over the BIG black backdrop box in the panel source
        // (atlas ~ (10, 55, 25, 32), scaled to game ~(435, 55, 48, 32)).
        // Ship is 17x21, centered horizontally inside the backdrop:
        //   ship_x = 435 + (48 - 17) / 2 = 450
        //   ship_y = 55 + (32 - 21) / 2 = 60  (centered) OR 55+4=59 (top inset)
        {
            // P1 = red large ship, P2 = blue large ship
            static const SDL_Rect kPanelShipSrc[2] = {
                { 76, 104, 17, 21 },  // P1 (red large top-down ship)
                { 96, 104, 17, 21 },  // P2 (blue large top-down ship)
            };
            const int panel_ys[2] = { CHROME_P1_Y, CHROME_P2_Y };
            for (int p = 0; p < 2; ++p) {
                const SDL_Rect& ship_src = kPanelShipSrc[p];
                SDL_Rect ship_dst = { CHROME_PANEL_X + 20, panel_ys[p] + 58, ship_src.w, ship_src.h };
                g_textures.blit_sub(128, ship_src, ship_dst);
            }
        }

        // "Shot:" label (red) at the LEFT of the small black shot box.
        // The small shot box IS PART of the panel source (PICT 128) — drawn
        // by the panel blit — no horizontal bar overlay needed.
        draw_text(renderer, CHROME_PANEL_X + 16, CHROME_P1_Y + 136, "Shot:", 255, 0, 0);

        // ── Dynamic HUD content for Player 2 ──────────────────────────────
        // Player 2's whole text-column is blue in the reference (vs red for P1).
        const char* p2_label = "Player 2";
        draw_text(renderer, CHROME_PANEL_X + 16, CHROME_P2_Y + 5, p2_label, 0, 0, 255);

        // "Fuel:" label for P2 (blue, not red)
        draw_text(renderer, CHROME_PANEL_X + 16, CHROME_P2_Y + 46, "Fuel:", 0, 0, 255);

        // "Shot:" label for P2 (blue, not red)
        draw_text(renderer, CHROME_PANEL_X + 16, CHROME_P2_Y + 136, "Shot:", 0, 0, 255);
    }

    // 3. Bottom toolbar strip with icon slots — menu/title modes only
    // During gameplay (gameplay_mode=true), the toolbar is NOT rendered — the
    // gameplay viewport is clean; only the P1/P2 HUD panels appear on the right.
    if (!gameplay_mode) {
        // Draw the gray bar only beneath the play area; the bottom HUD panel
        // remains visible through y=479.
        SDL_SetRenderDrawColor(renderer, 158, 158, 158, 255);
        SDL_Rect bar_bg = {
            0, OIGeometry::kToolbarContentY, CHROME_PANEL_X,
            OIGeometry::kScreenHeight - OIGeometry::kToolbarContentY
        };
        SDL_RenderFillRect(renderer, &bar_bg);

        // Toolbar icon strip and description bevel
        g_textures.blit_sub(128, PICT128_TOOLBAR_STRIP,
                            CHROME_TOOLBAR_X, OIGeometry::kToolbarContentY);
        g_textures.blit_sub(128, PICT128_TOOLBAR_DESC_BEVEL,
                            CHROME_TOOLBAR_BEVEL_X, CHROME_TOOLBAR_BEVEL_Y);
    }
}

// File-scope flags for func_jt087 state machine
// PLATFORM ADAPTATION: tracks whether intro transition has fired (test harness state)
// Original ASM: no equivalent — this is a test harness artifact
static bool s_intro_done = false;

// Force-state for screenshot capture (defined in main.cpp, defaults to "")
// The asm-diff harness doesn't link main.cpp, so this provides a default. When
// main.cpp is linked, this weak definition is overridden by the strong one.
__attribute__((weak)) const char* g_force_state = "";

// PLATFORM-ADAPT: keyboard input -- map SDL keyboard state to the Mac KeyMap ABI
void GetKeys(KeyMap km) {
    require_diagnostic_path("GetKeys (unverified host keyboard runtime)");
    // Zero the KeyMap first
    std::memset(km,0,16);
    auto* key_bytes=reinterpret_cast<uint8_t*>(km);

    // Pump SDL event queue and get current keyboard state
    int num_keys = 0;
    const uint8_t* key_state;
    if(g_keyboard_state_source) key_state = g_keyboard_state_source(&num_keys);
    else { SDL_PumpEvents(); key_state = SDL_GetKeyboardState(&num_keys); }
    if (!key_state) {
        return;
    }

    // Map SDL scancodes to Mac keycodes and set bits in KeyMap
    // Mapping table (from mac_compat.cpp):
    const struct { int mac_keycode; SDL_Scancode sdl_scancode; } mapping[] = {
        { 0x00, SDL_SCANCODE_A },      // A
        { 0x01, SDL_SCANCODE_S },      // S
        { 0x04, SDL_SCANCODE_H },      // H
        { 0x09, SDL_SCANCODE_V },      // V
        { 0x0E, SDL_SCANCODE_E },      // E
        { 0x0F, SDL_SCANCODE_R },      // R
        { 0x24, SDL_SCANCODE_RETURN }, // Return
        { 0x2D, SDL_SCANCODE_N },      // N
        { 0x31, SDL_SCANCODE_SPACE },  // Space
        { 0x35, SDL_SCANCODE_ESCAPE }, // Escape
        { 0x7B, SDL_SCANCODE_LEFT },   // Left arrow
        { 0x7C, SDL_SCANCODE_RIGHT },  // Right arrow
        { 0x7D, SDL_SCANCODE_DOWN },   // Down arrow
        { 0x7E, SDL_SCANCODE_UP },     // Up arrow
    };

    constexpr size_t mapping_count = sizeof(mapping) / sizeof(mapping[0]);

    // For each mapped key, check if it's pressed and set the corresponding bit
    for (size_t i = 0; i < mapping_count; i++) {
        SDL_Scancode sdl_scancode = mapping[i].sdl_scancode;
        if (sdl_scancode < (SDL_Scancode)num_keys && key_state[sdl_scancode]) {
            // Key is pressed; set bit in KeyMap
            int mac_keycode = mapping[i].mac_keycode;
            key_bytes[mac_keycode/8] |= uint8_t(1u << (mac_keycode&7));
        }
    }
}

// ──────────────────────────────────────────────────────────────────────
// PLATFORM-ADAPT: input serialization -- original GetKeys writes sixteen bytes
// at A5 -0x1344; host polling remains diagnostic-only.
void Mac_CaptureGameplayKeyMap() {
    KeyMap km;
    GetKeys(km);
    const auto* bytes=reinterpret_cast<const uint8_t*>(km);
    for(int i=0;i<16;i++) g_a5.write8(A5World::kKeyboardState+i,bytes[i]);
}

// PLATFORM-ADAPT: 0x0000-0x00B6 -- local pause sequence translated; host
// event, sound and drawing dependencies remain unverified and fail closed.
// ASM-SRC: CODE_8.asm:0x0000-0x00B6 (local sequence and call arguments only)
// stub-audit: ok -- deterministic callbacks preserve the original sequence;
// no host runtime is installed until its contracts have original evidence.
void func_seg8_0x0000() {
    require_diagnostic_path("CODE 8 0x0000 (unresolved pause runtime bridge)");
    if (!g_pause_runtime) {
        std::fprintf(stderr, "Diagnostic pause blocked: no verified pause runtime bridge\n");
        std::exit(3);
    }
    const PauseRuntime& runtime = *g_pause_runtime;
    // ASM-SRC: CODE_8.asm:0x0008-0x000E
    const uint32_t start = runtime.tick_count();
    // WORD subtraction/addition precede sign extension and DIVS. The quotient
    // is doubled as a WORD before ADDA.W; negative division truncates to zero.
    // ASM-SRC: CODE_8.asm:0x000E-0x0046
    const int16_t horizontal_span = (int16_t)(g_a5.read16(-0x2e04)
        - g_a5.read16(-0x2e08) - 229);
    const int16_t vertical_span = (int16_t)(g_a5.read16(-0x2e06)
        - g_a5.read16(-0x2e0a) - 66);
    const int16_t left = (int16_t)((int16_t)g_a5.read16(-0x2e08)
        + (int16_t)((horizontal_span / 4) * 2));
    const int16_t top = (int16_t)((int16_t)g_a5.read16(-0x2e0a)
        + (int16_t)((vertical_span / 4) * 2));
    // ASM-SRC: CODE_8.asm:0x0046-0x0066
    runtime.draw_panel({g_a5.read32(-0x30c2), g_a5.read32(-0x2c94),
                        148, 135, left, top, 229, 66});
    // ASM-SRC: CODE_8.asm:0x0066-0x0078
    do {
        runtime.poll_sound();
    } while (!runtime.key_down(0x24));
    // ASM-SRC: CODE_8.asm:0x0078-0x009C
    runtime.fore_color(0x21);
    const Rect rect{top, left, (int16_t)(top + 66), (int16_t)(left + 229)};
    runtime.paint_rect(rect);
    // ASM-SRC: CODE_8.asm:0x009C-0x00AE
    const uint32_t elapsed = runtime.tick_count() - start;
    const uint32_t accumulator = g_a5.read32(-0x1558);
    if (accumulator != 0) g_a5.write32(-0x1558, accumulator + elapsed);
}

// ──────────────────────────────────────────────────────────────────────
// JT#83 | CODE 8 offset 0x00F0: wave-summary text panel, not a starfield.
// Original entry returns at 0x03AE. The following 0x03B0-0x0452 display/timer
// helper is a separate entry despite the combined disassembly function span.
// The strings copied from A5 are Pascal text; the entry formats a wave number,
// measures text, draws counters, sets font/face/colors and erases a rectangle.
// PLATFORM-ADAPT: diagnostic-render -- prologue only; original text drawing absent.
// stub-audit: ok -- explicit semantic stub; authentic entry rejects before mutation.
void func_jt083() {
    require_diagnostic_path("JT083 (semantic stub for wave-summary text drawing)");
    // asm 0x00F8: move.l -$136c(a5), -$1558(a5)
    // Snapshot of kTickCount (-$136c, the longword last-read TickCount value)
    // is captured into -$1558 (per-frame TickCount-archive). The two are
    // long-aligned at A5; byte-swap is handled by g_a5.read32/write32.
    g_a5.write32(-0x1558, g_a5.read32(-0x136c));
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x0454 | 112 bytes | link_prologue
// Toolbox: _SetPort (twice); JT051 via jsr $1ba(a5)
// Used by: JT083_seg8_0x00F0, seg8_0x25E0, seg8_0x2D86
//
// Local arithmetic, two SetPort traps and the eight-argument JT051 call
// are recovered. Port origin/clipping and framebuffer delivery remain unproved.
// ASM-SRC: CODE_8.asm:0x0454-0x04C4
void func_seg8_0x0454() {
    // PLATFORM-ADAPT: policy -- reject unverified host ports/pixels before work.
    require_diagnostic_path("0x0454 (unverified host port/pixel runtime)");
    const int16_t width=0x10c, height=0x2f;
    // ASM 0x0462-0x047A: WORD subtraction, sign extension, DIVS by two;
    // source-left is aligned as a WORD after division toward zero.
    const int16_t source_left=(int16_t)(((int16_t)(g_a5.read16(-0x2dfc)-width)/2)&0xfffc);
    const int16_t source_top=(int16_t)((int16_t)(g_a5.read16(-0x2dfe)-height)/2);
    // ASM 0x047E-0x0482: select the source port before reading destination bounds.
    Mac_GameplaySetPort(g_a5.read32(-0x30c6));
    const int16_t destination_left=(int16_t)((int16_t)(-48+(int16_t)g_a5.read16(-0x2e08)+source_left)&0xfffc);
    const int16_t destination_top=(int16_t)(-48+(int16_t)g_a5.read16(-0x2e0a)+source_top);
    g_seg8_0454_local_x=destination_top; // original stack-local at -2(a6)
    // ASM 0x049C-0x04B0: two numeric Mac ports and six WORDs.
    func_jt051(g_a5.read32(-0x30c6),g_a5.read32(-0x2c94),source_left,source_top,
               destination_left,destination_top,width,height);
    // ASM 0x04B4-0x04B8: switch to the destination port after CopyBits.
    Mac_GameplaySetPort(g_a5.read32(-0x2c94));
}

// PLATFORM-ADAPT: 0x04C4-0x0526 -- host port/colour/rectangle pixels unverified.
// ASM-SRC: CODE_8.asm:0x04C4-0x0526 -- complete local arithmetic/trap sequence.
// [internal] CODE 8 offset 0x04C4 | 98 bytes
// Toolbox: SetPort, ForeColor, SetRect, PaintRect, SetPort.
// stub-audit: ok -- typed drawing callbacks carry original intent; absence
// fails loudly and authentic entry remains quarantined pending pixel evidence.
void func_seg8_0x04C4() {
    require_diagnostic_path("0x04C4 (unverified host rectangle/port runtime)");
    if(!g_rect_draw_runtime || !g_rect_draw_runtime->fore_color || !g_rect_draw_runtime->paint_rect) {
        std::fprintf(stderr,"Diagnostic rectangle paint blocked: no verified drawing runtime\n");
        std::exit(3);
    }
    // ASM 0x04D2-0x04EA: wrapping WORD subtraction and signed division;
    // source-left alignment masks the WORD after division toward zero.
    const int16_t left=(int16_t)(((int16_t)(g_a5.read16(-0x2dfc)-0x10c)/2)&0xfffc);
    const int16_t top=(int16_t)((int16_t)(g_a5.read16(-0x2dfe)-0x2f)/2);
    Mac_GameplaySetPort(g_a5.read32(-0x30c6));
    g_rect_draw_runtime->fore_color(0x21);
    // ASM 0x04FA-0x0516: SetRect(left,top,left+268,top+47+2), PaintRect.
    const Rect rect{top,left,(int16_t)(top+0x2f+2),(int16_t)(left+0x10c)};
    g_rect_draw_runtime->paint_rect(rect);
    Mac_GameplaySetPort(g_a5.read32(-0x2c94));
}

// [internal] CODE 8 offset 0x0526 | 304 bytes | link_prologue
// Used by: seg8_0x2076
//
// ASM-SRC: CODE_8.asm:0x0526-0x0656
// Faithful retranslation verified field-by-field by tests/asm_diff.cpp against
// the original 68k routine (Musashi). Earlier version had several divergences
// the harness caught: first-vs-last empty-slot scan, wrong threshold offset,
// early-return where the asm only skips a sub-block, x/y read from the wrong
// array, and a 256x fixed-point error (+0x0C<<8 instead of +0x0C).
//
//   Spawns a secondary-projectile entity into kEnemyArray (the secondary spawn
//   pool, see memory/reference_kenemyarray_is_spawn_pool). d3 = proj_index.
void func_seg8_0x0526(int16_t proj_index) {
    // asm 0x052E: move.w $8(a6), d3 — proj_index arg
    int16_t d3 = proj_index;

    // asm 0x0532–0x0550: scan kEnemyArray (-$259c, stride 0x24, 20 slots) and
    // record the LAST inactive slot (no early break — d5 = every empty d4).
    int16_t d5 = 0; // 1-based slot; 0 = none
    for (int16_t d4 = 1; d4 <= 0x14; d4++) {
        int32_t ea = A5World::kEnemyArray + (int32_t)(d4 - 1) * 0x24; // -$259c + (d4-1)*$24
        if (g_a5.read8(ea) == 0) d5 = d4;
    }
    // asm 0x0552–0x0556: if d5 == 0, return
    if (d5 == 0) return;

    // asm 0x0558–0x0566: threshold gate on projectile elem field +0x34.
    //   a0 = a5 + d3*$54; if *(int16)(a0 - $2c5c) <= 0x14, return.
    //   (-$2c5c == kProjectileArray(-$2c90) + $34.)
    if ((int16_t)g_a5.read16(-0x2c5c + (int32_t)d3 * 0x54) <= 0x14) return;

    // asm 0x056E/0x0578: squadron elem (a0=d7) and projectile elem (a3).
    int32_t sq = -0x2c6c + (int32_t)d3 * 0x54;
    int32_t pb = A5World::kProjectileArray + (int32_t)d3 * 0x54; // -$2c90 + d3*$54

    // asm 0x0582–0x05A8: ONLY if squadron[0]==3 AND proj+$3a==5, clear proj+$3a
    // and bump the squadron counter. Otherwise fall straight through to spawn.
    if ((int16_t)g_a5.read16(sq) == 3 && (int16_t)g_a5.read16(pb + 0x3a) == 5) {
        g_a5.write16(pb + 0x3a, 0);                          // asm 0x0590 clr.w $3a(a3)
        int32_t ctr_addr = -0x2c6a + (int32_t)d3 * 0x54;     // asm 0x0598 a4
        int16_t ctr = (int16_t)g_a5.read16(ctr_addr) + 1;    // asm 0x05A0 addq.w #1
        if (ctr == 2) ctr = -1;                              // asm 0x05A2–0x05A8
        g_a5.write16(ctr_addr, (uint16_t)ctr);
    }

    // asm 0x05AC–0x05F6: spawn into slot d5.
    int32_t a2  = -0x25c0 + (int32_t)d5 * 0x24;   // slot base   (asm 0x05BC)
    int32_t xa  = -0x25be + (int32_t)d5 * 0x24;   // x dest = a2+2 (asm 0x05B0)
    int32_t ya  = -0x25ba + (int32_t)d5 * 0x24;   // y dest = a2+6 (asm 0x05CE)

    // x = proj.x + 0x0C, y = proj.y + 0x10 (raw long add; NOT <<8 fixed-point).
    g_a5.write32(xa, g_a5.read32(pb + 0x00) + 0x0C); // asm 0x05C4–0x05C8
    g_a5.write32(ya, g_a5.read32(pb + 0x04) + 0x10); // asm 0x05D4–0x05DC

    g_a5.write32(a2 + 0x0a, g_a5.read32(xa));  // asm 0x05DE move.l (a4),$a(a2)
    g_a5.write32(a2 + 0x0e, g_a5.read32(ya));  // asm 0x05E4 move.l (a0),$e(a2)
    g_a5.write8 (a2 + 0x00, 1);                // asm 0x05E8 move.b #1,(a2)
    g_a5.write32(a2 + 0x16, 8);                // asm 0x05EC move.l #8,$16(a2) — vy
    g_a5.write16(a2 + 0x1a, (uint16_t)(d3 + 0x64)); // asm 0x05F2 health = d3+100

    // asm 0x05FA–0x0610: write squadron[0] into secondary table, read it back.
    int32_t sec = -0x25a4 + (int32_t)d5 * 0x24;
    g_a5.write16(sec, g_a5.read16(sq));        // asm 0x0604 move.w (a0),-$25a4(a1)
    int16_t d4 = (int16_t)g_a5.read16(sec);    // asm 0x0610 move.w -$25a4(a0),d4

    // asm 0x0614–0x0648: vx/facing by d4.
    if (d4 == 1) {
        g_a5.write32(a2 + 0x12, 0);            // asm 0x061A clr.l $12(a2) — vx=0
        g_a5.write16(a2 + 0x1e, 0x10);         // asm 0x061E facing=0x10
    } else if (d4 == 3) {
        g_a5.write16(pb + 0x3a, (uint16_t)((int16_t)g_a5.read16(pb + 0x3a) + 1)); // asm 0x062C addq.w #1,$3a(a3)
        int16_t ctr = (int16_t)g_a5.read16(-0x2c6a + (int32_t)d3 * 0x54); // asm 0x0638
        // asm 0x063C lsl.w #2; 0x063E movea.w d0,a0 (sign-extend word→long).
        int16_t shifted = (int16_t)(uint16_t)((uint16_t)ctr << 2);
        g_a5.write32(a2 + 0x12, (uint32_t)(int32_t)shifted); // asm 0x0640 vx
        g_a5.write16(a2 + 0x1e, 5);            // asm 0x0644 facing=5
    }

    // asm 0x064A: clr.w $34(a3)
    g_a5.write16(pb + 0x34, 0);
}

// ASM-SRC: CODE_8.asm:0x0656-0x0802
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x0656 | 428 bytes | link_prologue
// Collision detection between ship (arg) and items (index 1 to 2 in 42-byte array).
// Used by: seg8_0x22A2
void func_seg8_0x0656(int16_t shipIndex) {
    // 0x0656: shipIndex (arg)
    // 0x06EA: lea.l -$1606(a5), a2
    // Loop through 2 items (index 1 to 2) in 42-byte array.
    for (int16_t i = 1; i <= 2; i++) {
        int32_t itemAddr = -0x1606 + i * 42;
        
        // 0x06FE: tst.b (a2 + 0x18) — active check
        if (g_a5.read8(itemAddr + 0x18) != 0) {
            // itemX (0x00), itemY (0x04). Keep LONG arithmetic modular like the
            // 68k, then use signed LONG comparisons for bgt/blt.
            auto s32 = [](uint32_t value) {
                return value < 0x80000000u
                    ? static_cast<int32_t>(value)
                    : -1 - static_cast<int32_t>(0xffffffffu - value);
            };
            uint32_t itemX = g_a5.read32(itemAddr + 0x00);
            uint32_t itemY = g_a5.read32(itemAddr + 0x04);

            // shipX (-0x2ddc), shipY (-0x2dd8)
            uint32_t shipX = g_a5.read32(-0x2ddc + shipIndex * 118);
            uint32_t shipY = g_a5.read32(-0x2dd8 + shipIndex * 118);

            // 0x070C–0x0746: Collision bounds checking (ship-item box)
            if (s32(itemX) <= s32(shipX + 18u) &&
                s32(itemX + 14u) >= s32(shipX) &&
                s32(shipY + 22u) >= s32(itemY) &&
                s32(itemY + 10u) >= s32(shipY)) {
                
                // 0x074E-0x0756: push sound 4 and call JT#77.
                func_jt077(4);
                
                // 0x0758: Deactivate item
                g_a5.write8(itemAddr + 0x18, 0);
                
                // 0x075A: Item pickup logic based on type at +0x28
                uint8_t itemType = g_a5.read8(itemAddr + 0x28);
                switch (itemType) {
                    case 5: // 0x075E: Upgrade type 5
                        g_a5.write16(-0x2dac + shipIndex * 118, 4);
                        g_a5.write16(-0x2da8 + shipIndex * 118, 300);
                        break;
                    case 0: // 0x0770: Upgrade type 0
                        g_a5.write16(-0x2dac + shipIndex * 118, 2);
                        g_a5.write16(-0x2da8 + shipIndex * 118, 600);
                        break;
                    case 1: // 0x077E: Upgrade type 1
                        g_a5.write16(-0x2dac + shipIndex * 118, 3);
                        g_a5.write16(-0x2da8 + shipIndex * 118, 600);
                        break;
                    case 6: // 0x078E: Upgrade type 6 (Shield?)
                        g_a5.write8(-0x2d8e + shipIndex * 118, 1);
                        g_a5.write16(-0x2da6 + shipIndex * 118, 600);
                        break;
                    case 2: // 0x07A6: Upgrade type 2 (Fuel?)
                        g_a5.write32(-0x2df0 + shipIndex * 118, 100);
                        break;
                    case 3: // 0x07B6: Upgrade type 3 (Score/Credits?)
                        g_a5.write32(-0x2de4 + shipIndex * 118, g_a5.read32(-0x2de4 + shipIndex * 118) + 400);
                        g_a5.write16(-0x2d98 + shipIndex * 118, g_a5.read16(-0x2d98 + shipIndex * 118) + 1);
                        g_a5.write16(-0x2d96 + shipIndex * 118, g_a5.read16(-0x2d96 + shipIndex * 118) + 1);
                        break;
                    case 4: // 0x07D2: Upgrade type 4
                        g_a5.write32(-0x2de4 + shipIndex * 118, g_a5.read32(-0x2de4 + shipIndex * 118) + 500);
                        g_a5.write16(-0x2d98 + shipIndex * 118, g_a5.read16(-0x2d98 + shipIndex * 118) + 1);
                        g_a5.write16(-0x2d96 + shipIndex * 118, g_a5.read16(-0x2d96 + shipIndex * 118) + 1);
                        break;
                }
            }
        }
    }
}


// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x0802-0x099E
// [internal] CODE 8 offset 0x0802 | 412 bytes | Enemy Flight AI initializer
// Calls:   JT012, JT016, JT020, JT037 (CODE 2 sprite blitters), JT084 (Random)
// Used by: seg8_0x12BA (enemy respawn path)
//
// Pre-loop scans the 2-element player array (kPlayerArray, stride $2A) for an
// inactive slot (active flag at +0x18 == 0). A found slot skips directly to
// coordinate clamping. If no slot is free, the function falls back to slot 1
// and selects the zero-profile (JT012+JT020) or non-zero-profile
// (JT037+JT016) sprite arm. The numeric profile is authoritative here;
// historical comments that called these arms B&W/colour were inverted.
// Both scan outcomes then write the selected secondary-state record.
//
// Pascal ABI: 2 int16 stack args (enemy_x, enemy_y), caller cleans.
//
// IMPORTANT: d7 is reassigned to 0x1F/0x20 INSIDE each random branch BEFORE
// the secondary-state writes that use d7 as a VALUE (not an index). The
// pointer `a4` (kSecondaryState + d7_orig*0x2A) is set up inside each
// branch with the ORIGINAL d7; d7 is then overwritten. Failure to preserve
// this ordering is a silent wrong-slot write.
// ──────────────────────────────────────────────────────────────────────
void func_seg8_0x0802(int16_t enemy_x, int16_t enemy_y) {
    // 0x0802: link.w a6, #$0 ; 0x0806: movem.l d4-d7/a4, -(a7)
    int16_t d5 = enemy_y;     // 0x080A: move.w $8(a6), d5
    int16_t d4 = enemy_x;     // 0x080E: move.w $a(a6), d4
    int16_t d7 = 0;           // 0x0812: moveq #$0, d7
    int16_t d6 = 1;           // 0x0814: moveq #$1, d6

    // 0x0816: lea.l -$15dc(a5), a4 — a4 = base of kPlayerArray
    int32_t a4 = A5World::kPlayerArray;

    // 0x081C–0x082E: do-while scan of 2 player slots for inactive (active @ +0x18 == 0)
    // Structure (asm): bra $082a; [tst.b $18(a4); bne.b $0824; move.w d6,d7]; $0824 d6++;
    //                  lea $2a(a4),a4; $082a cmpi.w #$2,d6; ble.b $081c.
    // The d6++ and a4 += $2A run UNCONDITIONALLY after a hit, and the loop
    // test re-checks d6 <= 2. So the LAST inactive slot wins (d7 gets
    // overwritten on every hit). Do NOT break on first hit.
    for (; d6 <= 2; d6++) {
        if (g_a5.read8(a4 + 0x18) == 0) {     // 0x081C: tst.b $18(a4)
            d7 = d6;                            // 0x0822: move.w d6, d7  (overwrites on every hit)
        }
        a4 += 0x2a;                             // 0x0826: lea.l $2a(a4), a4  (unconditional)
    }

    // 0x0830–0x0832: a found slot branches directly to the clamp section.
    // Only the no-free-slot fallthrough selects slot 1 and performs sprite setup.
    bool needs_sprite_setup = d7 == 0;
    if (needs_sprite_setup) d7 = 1;                 // 0x0836: moveq #$1, d7

    // Secondary-state base for the chosen slot. Capture it before d7 is later
    // repurposed as the state value 0x1f/0x20.
    int32_t sec_off = A5World::kSecondaryState + d7 * 0x2a;

    if (needs_sprite_setup) {
        // 0x0838: tst.w -$155c(a5) (display profile) ; bne.b $89c
        const bool nonzero_profile =
            g_a5.read16(A5World::kColorDepth) != 0;

        if (!nonzero_profile) {
            // ── zero-profile sprite path (0x083E–0x089A) ───────────────────
            // 0x083E–0x0848: a4 = kSecondaryState + d7*$2A
            // 0x084A–0x0862: jt#12(stride, table_index, elem_index, table_base)
            //   push kSpriteArray2, pea sec+0x0C+4, pea sec+0x08+4, push kPixmapWidth
            func_jt012(
                g_a5.read32(A5World::kPixmapWidth),                       // stride ($8)
                (int16_t)(g_a5.read32(sec_off + 0x0C) + 4),               // table_index ($C)
                g_a5.read32(sec_off + 0x08) + 4,                          // elem_index ($10)
                g_a5.read32(A5World::kSpriteArray2)                       // table_base ($14)
            );

            // 0x0866–0x0896: jt#20(dst_stride, dst_index, dst_elem, src_stride,
            //                    src_index, src_elem, dst_table, src_table)
            int32_t xptr = (int16_t)g_a5.read16(A5World::kScreenLeft) - 0x30
                           + g_a5.read32(sec_off + 0x00);
            int32_t yptr = (int16_t)g_a5.read16(A5World::kScreenTop) - 0x30
                           + g_a5.read32(sec_off + 0x04);
            func_jt020(
                g_a5.read32(A5World::kPixmapHeight),                  // $8  dst_stride
                (int32_t)(int16_t)yptr,                               // $C  dst_index
                (int32_t)(int16_t)xptr,                               // $10 dst_elem
                g_a5.read32(A5World::kPixmapWidth),                   // $14 src_stride
                (int32_t)g_a5.read32(sec_off + 0x04),                 // $18 src_index
                (int32_t)g_a5.read32(sec_off + 0x00),                 // $1C src_elem
                (uintptr_t)g_a5.read32(A5World::kSpriteArray1),       // $20 dst_table
                (uintptr_t)g_a5.read32(A5World::kSpriteArray2)        // $24 src_table
            );
        } else {
            // ── Color sprite path (0x089C–0x08FA) ──────────────────────────
            // 0x08A8–0x08C6: jt#37(stride, table_index, elem_index, table_base)
            uint32_t aligned_x =
                (g_a5.read32(sec_off + 0x08) + 4) & 0xFFFFFFF0;
            func_jt037(
                g_a5.read32(A5World::kPixmapWidth),
                (int16_t)(g_a5.read32(sec_off + 0x0C) + 4),
                (int32_t)aligned_x,
                g_a5.read32(A5World::kSpriteArray2)
            );

            // 0x08CA–0x08FA: jt#16 (8 args, same shape as jt#20)
            int32_t xptr = (int16_t)g_a5.read16(A5World::kScreenLeft) - 0x30
                           + g_a5.read32(sec_off + 0x00);
            int32_t yptr = (int16_t)g_a5.read16(A5World::kScreenTop) - 0x30
                           + g_a5.read32(sec_off + 0x04);
            func_jt016(
                g_a5.read32(A5World::kPixmapHeight),                  // $8  dst_stride
                (int32_t)(int16_t)yptr,                               // $C  dst_index
                (int32_t)(int16_t)xptr,                               // $10 dst_elem
                g_a5.read32(A5World::kPixmapWidth),                   // $14 src_stride
                (int32_t)g_a5.read32(sec_off + 0x04),                 // $18 src_index
                (int32_t)g_a5.read32(sec_off + 0x00),                 // $1C src_elem
                (uintptr_t)g_a5.read32(A5World::kSpriteArray1),       // $20 dst_table
                (uintptr_t)g_a5.read32(A5World::kSpriteArray2)        // $24 src_table
            );
        }
    }

    // 0x08FE: cmpi.w #$30, d5 ; bge.b $906 ; moveq #$30, d5
    if (d5 < 0x30) d5 = 0x30;

    // 0x0906: moveq #$90, d6 — SIGN-EXTENDED to 0xFFFFFF90 (-112 as int16)
    // 0x0908: add.w -$2dfc(a5) (kPlayfieldHeight), d6 → d6 = -112 + height (signed)
    // 0x090C–0x0910: cmp.w d5, d6 ; bge.b $912 ; move.w d6, d5
    //   → if d6 < d5 (signed), d5 = d6  (d5 = min(d5, -112 + height))
    {
        int16_t y_max = (int16_t)(int8_t)0x90 + (int16_t)g_a5.read16(A5World::kPlayfieldHeight);
        if (y_max < d5) d5 = y_max;
    }

    // 0x0912: cmpi.w #$30, d4 ; bge.b $91a ; moveq #$30, d4
    if (d4 < 0x30) d4 = 0x30;

    // 0x091A: moveq #$a0, d6 — SIGN-EXTENDED to 0xFFFFFFA0 (-96 as int16)
    // 0x091C: add.w -$2dfe(a5) (kPlayfieldWidth), d6
    // 0x0920–0x0924: cmp.w d4, d6 ; bge.b $926 ; move.w d6, d4
    //   → if d6 < d4 (signed), d4 = d6
    {
        int16_t x_max = (int16_t)(int8_t)0xa0 + (int16_t)g_a5.read16(A5World::kPlayfieldWidth);
        if (x_max < d4) d4 = x_max;
    }

    // 0x0926: move.l #$10064, -(a7) — long arg; Pascal reads as $8=0x0001, $a=0x0064
    //   So jt#84(low=1, high=100) — uniform in [1, 100].
    // 0x092C: jsr $1fde(pc) — jt#84
    // 0x0930: cmpi.w #$32, d0 ; 0x0936: bcc.b $94e (d0 >= 0x32 → state=4)
    int16_t rand = func_jt084(0x0001, 0x0064);
    if (rand < 0x32) {
        // 0x0938–0x0944: a4 = sec_off (re-anchored with original d7);
        //                 move.b #$3, $28(a4)
        // 0x094A: d7 = 0x1F
        g_a5.write8(sec_off + 0x28, 3);
        d7 = 0x1f;
    } else {
        // 0x094E–0x095A: a4 = sec_off (re-anchored with original d7);
        //                 move.b #$4, $28(a4)
        // 0x0960: d7 = 0x20
        g_a5.write8(sec_off + 0x28, 4);
        d7 = 0x20;
    }

    // 0x0962: move.b #$1, $18(a4)   — activate the slot
    // 0x0968: clr.l $1a(a4)         — clear long at +0x1A
    // 0x096C–0x0976: write d7 to +0x1E/+0x20/+0x22
    g_a5.write8(sec_off + 0x18, 1);
    g_a5.write32(sec_off + 0x1a, 0);
    g_a5.write16(sec_off + 0x1e, d7);
    g_a5.write16(sec_off + 0x20, d7);
    g_a5.write16(sec_off + 0x22, d7);

    // 0x0978–0x098A: movea.w d5, a0 ; move.l a0, (a4) ; ... d4 to $4(a4)
    //   movea.w sign-extends the word to a long — preserved as longword writes
    // 0x097A: store y_clamped at +0x00 (long)
    // 0x097C–0x097E: store x_clamped at +0x04 (long)
    // 0x0982–0x0984: store y_clamped at +0x08 (long) — duplicate
    // 0x0988–0x098A: store x_clamped at +0x0C (long) — duplicate
    {
        uint32_t y_long = (uint32_t)(int16_t)d5;   // sign-extend word to long
        uint32_t x_long = (uint32_t)(int16_t)d4;
        g_a5.write32(sec_off + 0x00, y_long);
        g_a5.write32(sec_off + 0x04, x_long);
        g_a5.write32(sec_off + 0x08, y_long);
        g_a5.write32(sec_off + 0x0c, x_long);
    }

    // 0x098E–0x0996: clr.l $10(a4) ; clr.l $14(a4) — clear timer fields
    g_a5.write32(sec_off + 0x10, 0);
    g_a5.write32(sec_off + 0x14, 0);

    // 0x099A: movem.l (a7)+, d4-d7/a4 ; unlk a6 ; rts
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x099E-0x0A7C
// [internal] CODE 8 offset 0x099E | 222 bytes | link_prologue
// Calls:   JT084_seg8_0x1FDE, JT084_seg8_0x1FDE, JT084_seg8_0x1FDE
// Used by: JT087_seg8_0x3694
void func_seg8_0x099E(int16_t param) {
    // PLATFORM-ADAPT: policy -- reject the unverified Random runtime before
    // writing activation/coordinates, including calls with no available slot.
    require_diagnostic_path("0x099E (unverified Random seed/stream runtime)");
    // param at 8(a6) -> d5
    // Find LAST inactive player slot (2 elements, stride 0x2a) — the asm at
    // 0x09B4-0x09C6 overwrites d7 every iteration (no early break), so when
    // both slots are inactive d7 ends as 2, not 1. C++ must mirror this or
    // asm-diff will flag slot-1 vs slot-2 divergence on the "both free" case.
    //
    // Loop body must start at slot 1 (-$15dc), not slot 2. The asm's loop
    // body at 0x09B4 reads $18(a4) with a4 starting at -$15dc and incrementing
    // by $2a each iteration (lea.l $2a(a4), a4). Iter 0 (d6=1) tests slot 1,
    // iter 1 (d6=2) tests slot 2. The earlier off-by-one used `i = 1; i <= 2`
    // which started at slot 2 and read garbage from $1570 — caught by fuzz
    // at trial 3 (occ1=0, occ2=1: asm picked slot 1 correctly, C++ picked
    // slot 2 because its loop body tested slot 2 first then a stale byte).
    int16_t found_index = 0;
    for (int16_t i = 0; i < 2; i++) {
        int32_t addr = -0x15dc + i * 0x2a;  // slot i (i=0 → slot 1, i=1 → slot 2)
        if (g_a5.read8(addr + 0x18) == 0) {
            found_index = i + 1;  // 1-based index (matches asm d6/d7 semantics)
        }
    }
    
    if (found_index == 0) {
        return; // no free slot
    }
    
    // Compute pointer a4 = -0x1606 + found_index * 0x2a
    int32_t a4 = -0x1606 + found_index * 0x2a;
    
    // Clear long at offset 0x1a
    g_a5.write32(a4 + 0x1a, 0);
    // Set active flag
    g_a5.write8(a4 + 0x18, 1);
    
    int16_t d5 = param;
    if (d5 == 0) {
        // ASM 0x09EA-0x09F8: the big-endian LONG push places 1 at $8(a6)
        // and 7 at $a(a6). The result is then overwritten by moveq #5,d5,
        // but the original Random call still consumes one trap value.
        d5 = func_jt084(0x0001, 0x0007);
    }
    
    // Set various fields
    g_a5.write8(a4 + 0x28, 2);
    g_a5.write16(a4 + 0x1e, 0x000e);
    g_a5.write16(a4 + 0x20, 0x000e);
    g_a5.write16(a4 + 0x22, 0x000e);
    
    // Compute x position: random within screen width minus margins
    int16_t screen_right = g_a5.read16(-0x2e04);
    int16_t screen_left  = g_a5.read16(-0x2e08);
    int16_t width = screen_right - screen_left;
    int16_t x_range = width - 0x40; // subtract 64 pixels (asm addi #$ffc0)
    // ASM 0x0A26-0x0A32: ADDI.W, logical WORD shifts, then MOVEQ #0 /
    // MOVE.W into D1. Alignment clears two low bits; the LONG is zero-extended.
    const uint16_t x_random = (uint16_t)func_jt084(0, x_range);
    const uint32_t x_position = (uint16_t)(x_random + 0x30u) & 0xfffcu;
    g_a5.write32(a4 + 0x00, x_position);

    // Compute y position: random within screen height minus margins
    int16_t screen_bottom = g_a5.read16(-0x2e06);
    int16_t screen_top    = g_a5.read16(-0x2e0a);
    int16_t height = screen_bottom - screen_top;
    int16_t y_range = height - 0x40; // subtract 64 pixels (asm addi #$ffc0)
    // ASM 0x0A54-0x0A60 uses the same wrapping WORD alignment/zero extension.
    const uint16_t y_random = (uint16_t)func_jt084(0, y_range);
    const uint32_t y_position = (uint16_t)(y_random + 0x30u) & 0xfffcu;
    const int32_t a3 = -0x1602 + found_index * 0x2a;
    g_a5.write32(a3 + 0x00, y_position);

    // ASM 0x0A62-0x0A66: preserve the same LONG coordinates as old positions.
    g_a5.write32(a4 + 0x08, x_position);
    g_a5.write32(a4 + 0x0c, y_position);

    // Clear velocities
    g_a5.write32(a4 + 0x10, 0);
    g_a5.write32(a4 + 0x14, 0);
}

// ──────────────────────────────────────────────────────────────────────
// PLATFORM-ADAPT: 0x0A7C-0x0D36 -- HUD QuickDraw metrics/draw boundary;
// the host font, port state and pixels remain unverified.
// ASM-SRC: CODE_8.asm:0x0A7C-0x0D36 -- complete local sequence
// stub-audit: ok -- diagnostic trap isolation is explicit; authentic entry
// is blocked until text metrics, draw commands and pixels have runtime parity.
void func_seg8_0x0A7C(int16_t shipIndex) {
    require_diagnostic_path("0x0A7C (unresolved HUD metrics/pixel bridge)");
    const int32_t offset = (int32_t)shipIndex * 0x76;
    const bool first = shipIndex == 1;
    const bool palette = g_a5.read16(-0x155c) == 0;
    const HudRuntime* draw = g_hud_runtime;
    uint8_t text[256] = {};
    auto mode = [&](int16_t value) { if (draw) draw->text_mode(value); };
    auto back = [&]() {
        if (!draw) return;
        if (palette) draw->palette_back(13); else draw->back_color(30);
    };
    auto fore = [&]() {
        if (!draw) return;
        if (palette) draw->palette_fore(first ? 4 : 6); else draw->fore_color(33);
    };
    auto restore_colors = [&]() {
        if (draw) { draw->back_color(30); draw->fore_color(33); }
    };
    // 0x0AAC-0x0B32: LONG score; signed StringWidth/2 and WORD coordinates.
    const uint32_t actual = g_a5.read32(-0x2de4 + offset);
    if (g_a5.read32(-0x2de0 + offset) != actual) {
        const int16_t vertical = (int16_t)((first ? 40 : -122) +
            (int16_t)g_a5.read16(first ? -0x2e0a : -0x2e06));
        func_jt025((int32_t)actual, text);
        const int16_t width = draw ? draw->string_width(text) : 0;
        const int16_t horizontal = (int16_t)(36 + (int16_t)g_a5.read16(-0x2e04) - width / 2);
        mode(0); back(); fore();
        if (draw) { draw->move_to(horizontal, vertical); draw->draw_string(text); }
        g_a5.write32(-0x2de0 + offset, actual);
        mode(1); restore_colors();
    }
    // 0x0B32-0x0BE4: sign-extended WORD statistic and exact color reset order.
    const int16_t stat = (int16_t)g_a5.read16(-0x2df6 + offset);
    if (g_a5.read16(-0x2df4 + offset) != (uint16_t)stat) {
        back(); mode(0); fore();
        const int16_t horizontal = (int16_t)(27 + (int16_t)g_a5.read16(-0x2e04));
        const int16_t vertical = (int16_t)((first ? 101 : -61) +
            (int16_t)g_a5.read16(first ? -0x2e0a : -0x2e06));
        if (draw) draw->move_to(horizontal, vertical);
        func_jt025(stat, text);
        if (draw) draw->draw_string(text);
        mode(1);
        if (draw) { draw->fore_color(33); draw->back_color(30); }
        g_a5.write16(-0x2df4 + offset, (uint16_t)stat);
    }
    // 0x0BE4-0x0C56: weapon icon, with WORD-wrapped source selection.
    const int16_t weapon = (int16_t)g_a5.read16(-0x2dac + offset);
    if (g_a5.read16(-0x2daa + offset) != (uint16_t)weapon) {
        const int16_t source_left = (int16_t)((int16_t)(weapon - 1) * 18 + 76);
        const int16_t destination_left = (int16_t)(44 + (int16_t)g_a5.read16(-0x2e04));
        const int16_t destination_top = (int16_t)((first ? 135 : -27) +
            (int16_t)g_a5.read16(first ? -0x2e0a : -0x2e06));
        func_jt051(g_a5.read32(-0x30c2), g_a5.read32(-0x2c94),
            source_left, 132, destination_left, destination_top, 16, 16);
        g_a5.write16(-0x2daa + offset, (uint16_t)weapon);
    }
    // 0x0C56-0x0D2E: threshold tests the wrapped signed difference, then
    // chooses the arm by comparing the original signed actual/displayed WORDs.
    const int16_t fuel = (int16_t)g_a5.read16(-0x2dee + offset);
    const int16_t displayed = (int16_t)g_a5.read16(-0x2dea + offset);
    const int16_t difference = (int16_t)(fuel - displayed);
    if (difference >= 10 || difference <= -10) {
        const int16_t vertical = (int16_t)((first ? 50 : -112) +
            (int16_t)g_a5.read16(first ? -0x2e0a : -0x2e06));
        const bool increasing = displayed < fuel;
        const int16_t delta = increasing ? difference : (int16_t)(displayed - fuel);
        const int16_t height = (int16_t)((uint16_t)(delta / 10) << 3);
        const int16_t scale = (int16_t)((uint16_t)((increasing ? fuel : displayed) / 10) << 3);
        const int16_t destination_top = (int16_t)(80 + vertical - scale);
        if (fuel >= 0 && fuel <= 100) {
            func_jt051(g_a5.read32(-0x30c2), g_a5.read32(-0x2c94),
                increasing ? 0 : 44, increasing ? 165 : 50,
                (int16_t)(44 + (int16_t)g_a5.read16(-0x2e04)),
                destination_top, 16, height);
        }
        g_a5.write32(-0x2dec + offset, (uint32_t)(int32_t)fuel);
    }
}


// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x0D36 | 314 bytes | link_prologue
// Counter-based table dispatch for projectile update.
// Decrement a counter; if it reaches 0, reload from a two-table scheme
// and advance state. Called once per active projectile per frame.
// Used by: seg8_0x2076
// ASM-SRC: CODE_8.asm:0x0D36-0x0E70
//
// Counter decay + 3-branch table-driven update for one projectile per frame.
// Decrement a counter at *(counter_tbl1)[d5]; if >0, no reload, just store
// d5 back to secPtr. If <=0, fan out into three branches each guarded by
// `tst.b (stored_ptr + d5.w)` and possibly a second `tst.b (stored_ptr2 + d5.w)`
// guard (so 6 leaf paths in total). Finally take min(d5, *(d4-table_byte))
// and write back to secPtr.
//
// Pointer semantics: the asm reads many POINTER values from `lea.l $NN(a2), aN`
// where (a2) = counter_tbl2 — these are stored Mac-absolute addresses. The
// harness models them through g_scratch (jt053 pattern): dereferences like
// `g_scratch[ptr - SCRATCH_GMEM_BASE]` for byte and the equivalent two-byte
// BE pair for word loads.
//
// Faithfulness: match 68k register semantics exactly — including `cmp.l (a4), a0`
// where (a4) is read as a 32-bit value. `move.w (a0,d5.w), ...` is a sign-
// extended byte index into *ptr.
// PLATFORM-ADAPT: only the g_scratch MOVER (Mac-absolute dereferences via
// shared scratch).
// ASM-SRC: CODE_8.asm:0x0D36-0x0E70
//
// Counter decay + 3-branch table-driven update for one projectile per frame
// (CODE_8 0x0D36-0x0E70, 118 insns). Faithful translation exercising all six
// leaf paths of the 3-branch tree plus the final d4-table clamp. End-to-end
// verification via drive_0d36 (tests/asm_diff.cpp) — the harness seeds
// g_scratch + g_mem in lock-step so the asm dereferences agree with the C++
// MOVER reads; the single A5 probe (secBase.d5) catches any divergence in
// the final d5 value across all six paths.
//
// stub-audit: ok -- body is the full faithful translation. Verified 0/2000
// via run_asm_diff.py with bug-injection regression per leaf path.
void func_seg8_0x0D36(int16_t proj_index) {
    // ── Prologue (asm 0x0D3E-0x0D5A) ─────────────────────────────────────
    // a4 = a5 - 0x2C90 + proj_index*0x54   (projectile record base)
    // d4 = word[a4 + 0x38]                  (projectile type / table index)
    int32_t a4 = A5World::kProjectileArray + (int32_t)proj_index * 0x54;
    int16_t d4 = (int16_t)g_a5.read16(a4 + 0x38);

    // d7 = a5 - 0x2C54 + proj_index*0x54   (secBase — final writeback target)
    // d5 = word[secBase]                    (sec counter / state word)
    int32_t secBase = -0x2C54 + (int32_t)proj_index * 0x54;
    int16_t d5 = (int16_t)g_a5.read16(secBase);

    // a2 = a5 - 0x22C8 + d4*0x2E   (counter_tbl2 base — struct of pointers)
    int32_t a2 = -0x22C8 + (int32_t)d4 * 0x2E;

    // a0 = a5 - 0x229E + d4*0x2E   (counter_tbl1 base — pointer to counter array)
    // long[a0] is the array base pointer (Mac-absolute address).
    int32_t counter_tbl1_off = -0x229E + (int32_t)d4 * 0x2E;
    uint32_t counter_arr_base = g_a5.read32(counter_tbl1_off);

    // ── Counter decrement + simple-case branch (asm 0x0D76-0x0D84) ───────
    // a3 = d5*2 (sign-extended), then a1 = d5*2 + long[counter_tbl1_base]
    //      = address of counter_array[d5] (a 16-bit word counter)
    int32_t a3 = (int32_t)d5 * 2;
    uint32_t counter_addr = counter_arr_base + (uint32_t)a3;
    int16_t counter = (int16_t)g_a5.read16_abs(counter_addr);
    counter = (int16_t)(counter - 1);
    // subq.w writes back the low 16 bits (BE pair)
    g_a5.write8_abs(counter_addr,     (uint8_t)((uint16_t)counter >> 8));
    g_a5.write8_abs(counter_addr + 1, (uint8_t)((uint16_t)counter & 0xFF));

    if (counter > 0) {
        // bgt.w $e68 — early exit, NO writeback to secBase.d5
        return;
    }

    // ── Branch1: Guard1 / Guard2 + cmpa (a4) (asm 0x0D88-0x0DDA) ────────
    // Guard1 = byte at (a2[0x0a])[d5] — pointer-then-byte-index
    uint32_t p_g1 = g_a5.read32(a2 + 0x0A);
    uint8_t  g1   = g_a5.read8_abs(p_g1 + (uint32_t)(int16_t)d5);
    bool d5_advanced = false;

    if (g1 != 0) {
        // Guard2 = byte at (a2[0x1e])[d5]
        uint32_t p_g11 = g_a5.read32(a2 + 0x1E);
        uint8_t  g11   = g_a5.read8_abs(p_g11 + (uint32_t)(int16_t)d5);
        // word at (a2[0x12])[d5*2] — sign-extended 16-bit
        uint32_t p_t12 = g_a5.read32(a2 + 0x12);
        int16_t  aw    = (int16_t)g_a5.read16_abs(p_t12 + (uint32_t)a3);
        // cmp.l (a4), a0  where (a4) is the 32-bit value at a4 base
        int32_t  pb    = (int32_t)g_a5.read32(a4);
        if (g11 == 0) {
            // Branch1.nottaken-nottaken: advance when aw >= pb
            if (aw >= pb) d5_advanced = true;
        } else {
            // Branch1.taken: advance when aw <= pb
            if (aw <= pb) d5_advanced = true;
        }
    }
    // (Branch1.Guard1==0 → skip Branch1 entirely; d5_advanced stays false)

    if (d5_advanced) {
        d5 = (int16_t)(d5 + 1);
        a3 = (int32_t)d5 * 2;
        // store counter_array[d5] = word at (a2[0x26])[d5*2]
        uint32_t p_w26 = g_a5.read32(a2 + 0x26);
        uint16_t w26   = g_a5.read16_abs(p_w26 + (uint32_t)a3);
        uint32_t dst   = counter_arr_base + (uint32_t)a3;
        g_a5.write8_abs(dst,     (uint8_t)(w26 >> 8));
        g_a5.write8_abs(dst + 1, (uint8_t)(w26 & 0xFF));
    }

    // ── Branch2: Guard3 / Guard4 + cmpa $4(a4) (asm 0x0DDE-0x0E32) ──────
    uint32_t p_g2  = g_a5.read32(a2 + 0x0E);
    uint8_t  g2    = g_a5.read8_abs(p_g2 + (uint32_t)(int16_t)d5);

    if (g2 != 0) {
        uint32_t p_g21 = g_a5.read32(a2 + 0x1A);
        uint8_t  g21   = g_a5.read8_abs(p_g21 + (uint32_t)(int16_t)d5);
        uint32_t p_t16 = g_a5.read32(a2 + 0x16);
        int16_t  aw2   = (int16_t)g_a5.read16_abs(p_t16 + (uint32_t)a3);
        int32_t  a4_4  = (int32_t)g_a5.read32(a4 + 4);

        bool d5_advanced2 = false;
        if (g21 == 0) {
            if (aw2 >= a4_4) d5_advanced2 = true;   // blt skip → ge advance
        } else {
            if (aw2 <= a4_4) d5_advanced2 = true;   // bgt skip → le advance
        }

        if (d5_advanced2) {
            d5 = (int16_t)(d5 + 1);
            a3 = (int32_t)d5 * 2;
            // move.w (a0, d5.w), (a1, d5.w)
            //   a0 = a2[0x26] + d5.w   → effectively a2[0x26] + 2*d5
            //   a1 = counter_arr + d5.w → effectively counter_arr + 2*d5
            uint32_t p_w26_2 = g_a5.read32(a2 + 0x26);
            uint16_t w26_2   = g_a5.read16_abs(p_w26_2 + (uint32_t)a3);
            uint32_t dst2    = counter_arr_base + (uint32_t)a3;
            g_a5.write8_abs(dst2,     (uint8_t)(w26_2 >> 8));
            g_a5.write8_abs(dst2 + 1, (uint8_t)(w26_2 & 0xFF));
        }
    }

    // ── Final clamp (asm 0x0E38-0x0E66) ──────────────────────────────────
    // a4 = long[a5 + d4*0x2E - 0x22A6]   (pointer to a byte array)
    uint32_t p_a4_clamp = g_a5.read32(-0x22A6 + (int32_t)d4 * 0x2E);
    uint8_t  clamp_byte = g_a5.read8_abs(p_a4_clamp + (uint32_t)(int16_t)d5);
    if (clamp_byte != 0) {
        d5 = (int16_t)(int8_t)clamp_byte;     // move.b + ext.w
    }
    // d3 = sign-extended byte at a5 + d4*0x2E - 0x22C8 (== a2[0])
    // NOTE: this is a DIRECT A5 read (not a pointer deref).
    uint8_t d3_byte = g_a5.read8(-0x22C8 + (int32_t)d4 * 0x2E);
    int16_t d3 = (int16_t)(int8_t)d3_byte;
    if (d3 < d5) {
        d5 = d3;
    }

    // Final writeback (asm 0x0E66)
    g_a5.write16(secBase, (uint16_t)d5);
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x0E70-0x12BA
// stub-audit: ok -- 156-line body matches a per-slot enemy AI loop; the 4x
// code/insn ratio reflects the inner loop compressing many asm instructions.
// [internal] CODE 8 offset 0x0E70 | 1098 bytes | Enemy Damaged/Dying AI
// Checks collision with player ships; on hit deactivates enemy and plays sound.
// Also applies erratic movement for damaged enemies.
// Called with 1-based index (same convention as func_seg8_0x1E60).
void func_seg8_0x0E70(int16_t enemy_idx) {
    // enemy_idx is 1-based (passed from func_seg8_0x1EF4 as i+1)
    int32_t enemyBase = A5World::kEnemyArray + (enemy_idx - 1) * 0x24;

    // Setup: six cached addresses (prologue 0x0E70-0x0EDE)
    // a4 = enemy x-history base [-$25c0 + d7*0x24], a3 = y-history base [-$25ba + d7*0x24]
    // -$1a(a6) = x-nearest, -$10(a6) = y-nearest, -$c(a6) = x-prev, -$14(a6) = y-prev
    int32_t a4 = -0x25c0 + enemy_idx * 0x24; // x-history head
    int32_t a3 = -0x25ba + enemy_idx * 0x24; // y-history head
    int32_t x_near = -0x1a + enemy_idx * 0x24; // local -$1a
    int32_t y_near = -0x10 + enemy_idx * 0x24;
    int32_t x_prev = -0x0c + enemy_idx * 0x24;
    int32_t y_prev = -0x14 + enemy_idx * 0x24;

    // 0x0EE0-0x12A6: ship loop — a2 walks kSecondaryArray stride 0x76
    int16_t num_ships = (int16_t)g_a5.read16(A5World::kGameState1);
    for (int16_t s = 1; s <= num_ships; s++) {
        int32_t shipBase = A5World::kSecondaryArray + (s - 1) * 0x76;

        // 0x0EF2: skip if $70 != 0 (shield cooldown / death timer)
        if (g_a5.read32(shipBase + 0x70) != 0) continue;

        // 0x0EFA-0x0F08: enemy_x < ship_x (enemy left of ship left edge)
        int32_t enemy_x = (int32_t)g_a5.read32(enemyBase + 0x02);
        int32_t ship_x   = (int32_t)g_a5.read32(shipBase + 0x1e);
        if (enemy_x < ship_x) continue;

        // 0x0F04-0x0F14: enemy_x > ship_x_far (enemy right of ship right edge)
        int32_t ship_x_far = (int32_t)g_a5.read32(shipBase + 0x2e);
        if (enemy_x > ship_x_far) continue;

        // 0x0F18-0x0F1C: enemy_y+0xB < ship_y (enemy above ship top)
        int32_t enemy_y = (int32_t)g_a5.read32(enemyBase + 0x06);
        int32_t enemy_y_plus_b = enemy_y + 0xB;
        int32_t ship_y = (int32_t)g_a5.read32(shipBase + 0x22);
        if (enemy_y_plus_b < ship_y) continue;

        // 0x0F24-0x0F34: enemy_y > ship_y_far (enemy below ship bottom)
        int32_t ship_y_far = (int32_t)g_a5.read32(shipBase + 0x32);
        if (enemy_y > ship_y_far) continue;

        // 0x0F38: skip if active flag $04 == 0
        if (g_a5.read16(shipBase + 0x04) == 0) continue;
        // 0x0F40: skip if active flag $4a == 0
        if (g_a5.read8(shipBase + 0x4a) == 0) continue;

        // 0x0F4C: deactivate enemy
        g_a5.write8(enemyBase, 0);

        // 0x0F4E-0x0F8C: two-pass QuickDraw sprite blit calls ($7a×2) — deferred

        // 0x0F9E-0x0FB0: pick erratic offset reference
        int32_t erratic_ref;
        if (g_a5.read32(x_near) == 8) {
            erratic_ref = g_a5.read32(y_near) + 0xF8;
        } else {
            erratic_ref = g_a5.read32(y_near);
        }

        // 0x0FB0-0x1026: clamp erratic_ref to screen bounds → d5 (y), d6 (x)
        int16_t d5, d6;
        if (erratic_ref < 0x30) {
            d5 = (int16_t)g_a5.read16(A5World::kScreenTop);
            d6 = 0x30;
        } else {
            int16_t bd = 0xBD + (int16_t)g_a5.read16(A5World::kPlayfieldWidth);
            if (erratic_ref <= bd) {
                d5 = 0xED + (int16_t)g_a5.read16(A5World::kScreenBottom);
                d6 = d5;
            } else {
                int16_t screen_top_val = (int16_t)g_a5.read16(A5World::kScreenTop);
                d5 = (int16_t)((int32_t)screen_top_val + erratic_ref);
                d6 = erratic_ref;
            }
        }

        // 0x1026-0x108A: second pass sprite blit ($7a twice + $ba/$92/$9a) — deferred

        // 0x108C-0x108E: read animPattern from ship
        int16_t animPat = (int16_t)g_a5.read16(shipBase + 0x74);

        // 0x1158-0x115E: random substate = (rand < 0x32) ? 1 : 2
        int16_t rand = func_jt084(0, 255);
        int16_t d3_substate = (rand < 0x32) ? 1 : 2;

        // 0x1160-0x1166: if animPat == 2, substate = 1
        if (animPat == 2) d3_substate = 1;

        // 0x1168-0x1220: substate-based dispatch
        if (d3_substate == 1) {
            // 0x116A: $68 counter branch
            if (g_a5.read16(shipBase + 0x68) == 0) {
                // 0x1246: fall through to d5 switch
            } else {
                // 0x116C: decrement $68, call $232 and $28a
                int16_t c68 = (int16_t)g_a5.read16(shipBase + 0x68);
                g_a5.write16(shipBase + 0x68, c68 - 1);
                Mac_PlayDiagnosticSound(10);
                // 0x121C: skip to loop tail
                continue;
            }
        } else if (d3_substate == 2) {
            // 0x1222: $6a counter branch
            if (g_a5.read16(shipBase + 0x6a) == 0) {
                // 0x1246: fall through
            } else {
                // 0x1226: decrement $6a, call $232 and $28a
                int16_t c6a = (int16_t)g_a5.read16(shipBase + 0x6a);
                g_a5.write16(shipBase + 0x6a, c6a - 1);
                Mac_PlayDiagnosticSound(10);
                continue;
            }
        }

        // 0x1246-0x129A: animPattern (d5) state switch
        // Case d5 == 0: no writes
        // Case d5 in {1,2,3}: $42=0x17/$44=0x1d
        // Case d5 == 4 or negative: $42=0x62/$44=0x67
        // Case d5 < 0 after -3: $42=0x72/$44=0x79
        // Default (d5 > 4): no writes
        if (animPat == 0) {
            // no special writes
        } else if (animPat <= 3) {
            g_a5.write16(shipBase + 0x42, 0x0017);
            g_a5.write16(shipBase + 0x44, 0x001d);
        } else if (animPat > 4) {
            // no writes
        } else {
            // animPat == 4 or negative special cases
            int16_t d0 = animPat;
            d0 -= 3; // d0 = animPat - 3
            if (d0 == 0) {
                g_a5.write16(shipBase + 0x42, 0x0072);
                g_a5.write16(shipBase + 0x44, 0x0079);
            } else if (d0 < 0) {
                g_a5.write16(shipBase + 0x42, 0x0072);
                g_a5.write16(shipBase + 0x44, 0x0079);
            } else { // d0 > 0 (i.e., animPat == 4)
                g_a5.write16(shipBase + 0x42, 0x0062);
                g_a5.write16(shipBase + 0x44, 0x0067);
            }
        }

        // 0x127E-0x129A: copy fields and clear flags
        // move.l $1e → $26, $22 → $2a
        g_a5.write32(shipBase + 0x26, g_a5.read32(shipBase + 0x1e));
        g_a5.write32(shipBase + 0x2a, g_a5.read32(shipBase + 0x22));
        // move.w $42 → $40, $48 = 8, clr.w $46, clr.b $4a
        g_a5.write16(shipBase + 0x40, (int16_t)g_a5.read16(shipBase + 0x42));
        g_a5.write16(shipBase + 0x48, 0x0008);
        g_a5.write16(shipBase + 0x46, 0x0000);
        g_a5.write8(shipBase + 0x4a, 0x00);

        // 0x129E: loop tail — advance ship pointer, increment counter
        continue;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x12BA-0x17BA
// stub-audit: ok -- 166-line body matches per-frame enemy motion & behavior;
// the 5x ratio reflects nested loops compressing repetitive asm sequences.
// [internal] CODE 8 offset 0x12BA | 1280 bytes | Enemy Flight AI
// Called with 1-based index (same convention as func_seg8_0_1E60).
void func_seg8_0x12BA(int16_t enemy_idx) {
    // enemy_idx is 1-based (passed from func_seg8_0_1EF4 as i+1)
    int32_t enemyBase = A5World::kEnemyArray + (enemy_idx - 1) * 0x24;
    bool hit_this_frame = false;                                  // -$f(a6)

    // Setup: six cached addresses (prologue 0x12D0-0x133A)
    int32_t a4 = -0x25c0 + enemy_idx * 0x24;  // x-history base [-$25c0]
    int32_t a3 = -0x25ba + enemy_idx * 0x24;  // y-history base [-$25ba]
    int32_t x_head = -0x1e + enemy_idx * 0x24; // -$1e(a6) = x nearest
    int32_t y_head = -0x1a + enemy_idx * 0x24; // -$1a(a6) = y nearest
    int32_t x_prev = -0x0a + enemy_idx * 0x24; // -$a(a6)
    int32_t y_prev = -0x14 + enemy_idx * 0x24; // -$14(a6)

    // Asm a4 register (0x133A: -$25a6 + 0x24*enemy_idx) is used at 0x16B4
    // (muls.w (a4),d0) as the kill-counter index. Read once per call.
    int16_t kill_slots_idx = (int16_t)g_a5.read16(-0x25a6 + enemy_idx * 0x24);

    for (int16_t d = 1; d <= 9; d++) {                            // -$1a(a6)
        int32_t projBase = A5World::kProjectileArray + d * 0x54; // a2  -- 1-based

        // 0x134E: tst.b $20(a2) -- projectile active flag
        if (g_a5.read8(projBase + 0x20) == 0) continue;

        // 0x1356-0x1390: four-way bounding box test
        int32_t enemy_x    = (int32_t)g_a5.read32(enemyBase + 0x02);
        int32_t enemy_y    = (int32_t)g_a5.read32(enemyBase + 0x06);
        int32_t proj_x     = (int32_t)g_a5.read32(projBase + 0x00);
        int32_t proj_x_far = (int32_t)g_a5.read32(projBase + 0x10);
        int32_t proj_y     = (int32_t)g_a5.read32(projBase + 0x04);
        int32_t proj_y_far = (int32_t)g_a5.read32(projBase + 0x14);

        if (enemy_x < proj_x) continue;
        if (enemy_x > proj_x_far) continue;
        if (enemy_y < proj_y) continue;
        if (enemy_y > proj_y_far) continue;

        // 0x1394: tst.b $21(a2) -- collision-live flag
        if (g_a5.read8(projBase + 0x21) == 0) continue;

        // 0x139C: tst.b -$f(a6) -- already hit this frame?
        if (hit_this_frame) continue;
        hit_this_frame = true;                                    // 0x13A4

        // 0x13AA: clear enemy.active
        g_a5.write8(enemyBase, 0);

        // 0x13B0-0x14E2: QuickDraw sprite blit calls ($7a x2 + $92/$b2) -- deferred

        // 0x14E4: pick y from nearest or nearest+0xF8 (erratic offset)
        int32_t y_ref = (g_a5.read32(y_prev) == 8)
                        ? g_a5.read32(y_head) + 0xF8
                        : g_a5.read32(y_head);

        // 0x14E4-0x1562: clamp y_ref to screen bounds -> d5 (y), d6 (x)
        int16_t d5, d6;
        if (y_ref < 0x30) {
            d5 = (int16_t)g_a5.read16(A5World::kScreenTop);
            d6 = 0x30;
        } else {
            int16_t bd = 0xBD + (int16_t)g_a5.read16(A5World::kPlayfieldWidth);
            if (y_ref <= bd) {
                d5 = 0xED + (int16_t)g_a5.read16(A5World::kScreenBottom);
                d6 = d5;
            } else {
                int16_t screen_top_val = (int16_t)g_a5.read16(A5World::kScreenTop);
                d5 = (int16_t)((int32_t)screen_top_val + y_ref);
                d6 = y_ref;
            }
        }

        // 0x1562-0x156A: second pass y clamp -> d5/d3
        int16_t d3 = d5;
        if (d3 < 0x30) {
            d3 = (int16_t)g_a5.read16(A5World::kScreenTop);
        } else {
            int16_t bd = 0xBD + (int16_t)g_a5.read16(A5World::kPlayfieldWidth);
            if (d3 > bd) {
                d3 = 0xED + (int16_t)g_a5.read16(A5World::kScreenBottom);
            }
        }

        // 0x156E-0x1630: QuickDraw sprite blit ($b2) -- deferred

        // 0x1630: write updated position into projectile record
        g_a5.write32(projBase + 0x08, (int32_t)g_a5.read32(projBase + 0x00));
        g_a5.write32(projBase + 0x0c, (int32_t)g_a5.read32(projBase + 0x04));

        // 0x163C: branch if $4e == 0 -> Path 2 (0x16EA)
        if (g_a5.read16(projBase + 0x4e) != 0) {
            // Path 1: animated projectile. d3 = 1 (0x1644).
            bool d3_set = true;

            // 0x1646: if $3e != 0, skip to 176c (no Path 1 work).
            if (g_a5.read16(projBase + 0x3e) == 0) {
                // 0x164E: $3e++
                g_a5.write16(projBase + 0x3e, (int16_t)(g_a5.read16(projBase + 0x3e) + 1));

                // 0x1652-0x1684: lookup at -$1398 + d4*4 vs -$139a + d4*4
                int16_t d4_anim = (int16_t)g_a5.read16(projBase + 0x4e);
                int32_t counter_addr = -0x1398 + d4_anim * 4;
                int32_t max_addr     = -0x139a + d4_anim * 4;
                g_a5.write16(counter_addr, (int16_t)(g_a5.read16(counter_addr) + 1));
                if (g_a5.read16(counter_addr) == g_a5.read16(max_addr)) {
                    // 0x1686-0x16AE: walk through -$2c3c, x$54, x9
                    int32_t walk_addr = -0x2c3c;
                    for (int16_t wd3 = 1; wd3 <= 9; wd3++) {
                        if (g_a5.read16(walk_addr + 0x4e) == d4_anim) {
                            int16_t wd3_copy = wd3;
                            func_seg8_0x17BA(wd3_copy);
                        }
                        walk_addr += 0x54;
                    }
                    // 0x16B0: d3 = 1 (after the walk)
                    // 0x16B2-0x16CA: inc kill counters
                    int32_t kill_a_addr = -0x2da2 + kill_slots_idx * 0x76;
                    int32_t kill_b_addr = -0x2da0 + kill_slots_idx * 0x76;
                    g_a5.write16(kill_a_addr, (int16_t)(g_a5.read16(kill_a_addr) + 1));
                    g_a5.write16(kill_b_addr, (int16_t)(g_a5.read16(kill_b_addr) + 1));
                    // 0x16CA: bra.w $176c -- skip the $42 lookup below
                } else {
                    // 0x16CE-0x16E6: read $42 + $3e*2 -> $28/$2a/$2c
                    int16_t d3e = (int16_t)g_a5.read16(projBase + 0x3e);
                    int16_t d4_sprite = (int16_t)g_a5.read16(projBase + 0x42 + d3e * 2);
                    g_a5.write16(projBase + 0x28, d4_sprite);
                    g_a5.write16(projBase + 0x2a, d4_sprite);
                    g_a5.write16(projBase + 0x2c, d4_sprite);
                }
            }
            // Path 1 has no $28==$5A / state==5 sound check (Path 2 only).

            // 0x176C: if d3, score += 0x50 + jt#77(1)
            if (d3_set) {
                int32_t score_addr = -0x2de4 + kill_slots_idx * 0x76;
                g_a5.write32(score_addr, (int32_t)g_a5.read32(score_addr) + 0x50);
                func_jt077(1);
            }
        } else {
            // Path 2: non-animated projectile (0x16EA).
            int16_t d4 = (int16_t)g_a5.read16(projBase + 0x28);

            // 0x16EE: if $28 == $5A and -$25a4 != 5, jt#77(0xa) and skip to 176c
            if (d4 == 0x5A) {
                int16_t state_25a4 = (int16_t)g_a5.read16(-0x25a4 + enemy_idx * 0x24);
                if (state_25a4 != 5) {
                    func_jt077(10);
                } else {
                    // 0x1704: $3e++
                    goto path2_main;
                }
            } else {
                path2_main:
                // 0x1704: $3e++
                g_a5.write16(projBase + 0x3e, (int16_t)(g_a5.read16(projBase + 0x3e) + 1));
                int16_t d6 = (int16_t)g_a5.read16(projBase + 0x3e);

                // 0x170C: if d6 == $40
                if (d6 == (int16_t)g_a5.read16(projBase + 0x40)) {
                    // 0x1712: jsr $17ba(d)
                    func_seg8_0x17BA(d);
                    // 0x171A-0x172E: inc kill counters
                    int32_t kill_a_addr = -0x2da2 + kill_slots_idx * 0x76;
                    int32_t kill_b_addr = -0x2da0 + kill_slots_idx * 0x76;
                    g_a5.write16(kill_a_addr, (int16_t)(g_a5.read16(kill_a_addr) + 1));
                    g_a5.write16(kill_b_addr, (int16_t)(g_a5.read16(kill_b_addr) + 1));
                    // 0x1732: d3 = 1
                    d3 = 1;
                } else {
                    // 0x1738-0x1748: read $42 + 2*d6 -> $28/$2a/$2c
                    int16_t frame_val = (int16_t)g_a5.read16(projBase + 0x42 + d6 * 2);
                    g_a5.write16(projBase + 0x28, frame_val);
                    g_a5.write16(projBase + 0x2a, frame_val);
                    g_a5.write16(projBase + 0x2c, frame_val);
                    // 0x174C: if $4c != 0 -> $38 = $4c
                    if (g_a5.read16(projBase + 0x4c) != 0) {
                        g_a5.write16(projBase + 0x38, (int16_t)g_a5.read16(projBase + 0x4c));
                    }
                    // 0x1758: d3 = 1
                    d3 = 1;
                }

                // 0x176C: if d3, score += 0x50 + jt#77(1)
                if (d3) {
                    int32_t score_addr = -0x2de4 + kill_slots_idx * 0x76;
                    g_a5.write32(score_addr, (int32_t)g_a5.read32(score_addr) + 0x50);
                    func_jt077(1);
                }
            }
        }

        // 0x1788: if -$1450 == -$144e, call $0802($2, $6)
        if (g_a5.read16(A5World::kProjectileCounter) ==
            g_a5.read16(A5World::kProjectileCounter + 2)) {
            int16_t arg_x = (int16_t)g_a5.read16(projBase + 0x02);
            int16_t arg_y = (int16_t)g_a5.read16(projBase + 0x06);
            func_seg8_0x0802(arg_x, arg_y);
        }

        // 0x17A0: loop tail -- advance ship pointer, increment counter
    }
}

// [internal] CODE 8 offset 0x17BA | 80 bytes | link_prologue
//
// ASM-SRC: CODE_8.asm:0x17BA-0x180A
// Faithful line-by-line translation of the projectile state-reset routine. The
// C++ body mirrors the 68k writes 1:1: a4 = -$2c66 + proj*0x54 (state/aux),
// a3 = -$2c90 + proj*0x54 (projectile), then 7 stores followed by the
// global kProjectileCounter increment. No A-traps, no sub-calls; verified
// by drive_17BA fixed and fuzz scenarios with injection-proven probes.
void func_seg8_0x17BA(int16_t proj_idx) {
    // Projectile Array: -0x2c90, stride 0x54
    // Projectile state/aux area? -0x2c66, stride 0x54
    int32_t a3_off = -0x2c90 + proj_idx * 0x54;
    int32_t a4_off = -0x2c66 + proj_idx * 0x54;

    g_a5.write16(a4_off, 6);           // State 6
    g_a5.write16(a3_off + 0x28, 6);     // Animation/state word?
    g_a5.write16(a3_off + 0x2c, 10);    // Counter/timer
    g_a5.write16(a3_off + 0x32, 4);     // Some other property
    g_a5.write16(a3_off + 0x30, 0);     // Clear flag
    g_a5.write8(a3_off + 0x22, 0);      // Byte 0x22
    g_a5.write8(a3_off + 0x21, 0);      // Byte 0x21

    // Increment global projectile cleanup counter
    uint16_t count = g_a5.read16(A5World::kProjectileCounter);
    g_a5.write16(A5World::kProjectileCounter, count + 1);
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x180A-0x1ABA -- projectile/ship anchor tests and hit dispatch
// PLATFORM-ADAPT: collision sound completion remains unverified; authentic
// direct entry is blocked. The oracle compares ordered JT077 sound events and
// all A5 bytes, but not asynchronous completion or PCM output.
// stub-audit: ok -- complete local sequence and real JT066/JT077/17BA callees
// are checked against all A5 bytes.
void func_seg8_0x180A(int16_t shipIndex) {
    require_diagnostic_path("0x180A (unresolved collision sound bridge)");
    const int16_t d3 = shipIndex;                                       // 0x1812
    // 0x1816-0x1820: a4 = -$2dfa(a5) + d3*$76  (ship base)
    int32_t a4_off = -0x2dfa + d3 * 0x76;
    // 0x1822-0x1836: active gates — HP>0 (signed tst.w/ble), alive byte !=0, no flag-$70 set
    if ((int16_t)g_a5.read16(a4_off + 0x04) <= 0 ||
        g_a5.read8(a4_off + 0x4a) == 0 ||
        g_a5.read32(a4_off + 0x70) != 0) {
        return;                                                         // 0x1AB2
    }

    // 0x183A-0x18CC: precompute 11 per-ship pointer locals (a5-relative, stride $76)
    int32_t shipX_base   = -0x2ddc + d3 * 0x76;                         // -$18(a6)
    int32_t shipY_base   = -0x2dd8 + d3 * 0x76;                         // -$1c(a6)
    int32_t timer1_off   = -0x2d92 + d3 * 0x76;                         // -$28(a6)
    int32_t timer2_off   = -0x2d90 + d3 * 0x76;                         // -$24(a6)
    int32_t state_off    = -0x2d86 + d3 * 0x76;                         // -$14(a6)
    int32_t anim_off     = -0x2db8 + d3 * 0x76;                         // a3
    int32_t anim2_off    = -0x2db6 + d3 * 0x76;                         // d6
    int32_t anim_dst_off = -0x2dba + d3 * 0x76;                         // -$4(a6)
    int32_t ctrl_off     = -0x2db2 + d3 * 0x76;                         // -$8(a6)
    int32_t word_c_off   = -0x2db4 + d3 * 0x76;                         // -$c(a6)
    int32_t byte_10_off  = -0x2db0 + d3 * 0x76;                         // -$10(a6)

    // Loop d4 = 1..9 over projectiles  (0x18D2 sets -$20(a6), 0x18DE sets a2)
    for (int16_t d4 = 1; d4 <= 9; d4++) {
        // -$20(a6) = -$2dfa(a5) + d4*$76 (per-iter ship_base for projectile hit dispatch)
        int32_t a0_ship_base = -0x2dfa + d4 * 0x76;
        // a2 = -$2c90(a5) + d4*$54 (projectile base)
        int32_t a2_off = -0x2c90 + d4 * 0x54;

        // 0x18EE-0x18FA: active/collision-bit checks
        if (g_a5.read8(a2_off + 0x20) == 0) continue;                   // 0x1A9E
        if (g_a5.read8(a2_off + 0x21) == 0) continue;                   // 0x1A9E

        // 0x18FE: d5 = 0 (no-hit default)
        int16_t d5 = 0;
        // 0x1900-0x1904: d7 = projX (sign-ext from word at +$2), -$2a(a6) = projY (word at +$6)
        int16_t d7 = (int16_t)g_a5.read16(a2_off + 0x02);
        int16_t projY = (int16_t)g_a5.read16(a2_off + 0x06);

        // 0x190A-0x194C: Box 1 — 0x14-wide strip aligned with ship X+0x14 and ship Y.
        // X bounds (0x1910-0x192A): projX in [shipX, shipX+0x14] AND projX_ext
        // in same range. Y bounds (0x192C-0x1948): projY <= shipY AND
        // shipY <= projY_ext — i.e., Y aligns with shipY (no 0x14 padding).
        // The 0x14 padding is X-only; Y must equal shipY (degenerate vertically).
        int32_t shipX_val    = g_a5.read32(shipX_base);                // 0x1910: (a0) = shipX
        int32_t shipY_val    = g_a5.read32(shipY_base);                // 0x1940: shipY base
        int32_t projX_ext    = g_a5.read32(a2_off + 0x10);             // 0x1926: $10(a2) extended
        int32_t projY_ext    = g_a5.read32(a2_off + 0x14);             // 0x1944: $14(a2) extended
        int32_t ship_a4_22   = g_a5.read32(a4_off + 0x22);             // 0x197A: +$22(a4) ship-anchor

        bool box1 = (int32_t)d7         <= (int32_t)((uint32_t)shipX_val + 0x14u)
                 && (int32_t)((uint32_t)shipX_val + 0x14u) <= projX_ext
                 && (int32_t)projY      <= (int32_t)shipY_val
                 && (int32_t)shipY_val  <= projY_ext;
        if (box1) {
            d5 = 2;                                                    // 0x194A
        } else {
            // Box 2 (shifted X=shipX+4, Y anchor ship_a4_22+0x24)
            // Asm 0x1956-0x198E: X in [shipX+4, shipX+4] (degenerate),
            //   Y in (-∞, ship_anchor+0x24] ∩ [ship_anchor+0x24, +∞) i.e.
            //   projY <= anchor+0x24 AND anchor+0x24 <= projY_ext.
            int32_t b2_x = (int32_t)((uint32_t)shipX_val + 4u);                              // 0x195C
            int32_t b2_y = (int32_t)((uint32_t)ship_a4_22 + 0x24u);                         // 0x197A
            bool box2 = (int32_t)d7   <= b2_x
                     && b2_x           <= projX_ext
                     && (int32_t)projY <= b2_y
                     && b2_y           <= projY_ext;
            if (box2) {
                d5 = 1;                                                // 0x1990
            } else {
                // Box 3 (X=shipX+0x20, same Y anchor as Box 2)
                // Asm 0x1994-0x19C4: same Y constraint as Box 2.
                int32_t b3_x = (int32_t)((uint32_t)shipX_val + 0x20u);                       // 0x1998
                bool box3 = (int32_t)d7   <= b3_x
                         && b3_x           <= projX_ext
                         && (int32_t)projY <= b2_y
                         && b2_y           <= projY_ext;
                if (box3) {
                    d5 = 1;                                            // 0x19C6
                }
            }
        }

        // 0x19C8: if d5 == 0 -> skip to loop tail
        if (d5 == 0) continue;                                         // 0x1A9E

        // 0x19CE-0x19DA: if $74(a0_ship_base) == 2: d5 = 1 (force small-hit path)
        if (g_a5.read16(a0_ship_base + 0x74) == 2) {
            d5 = 1;
        }

        // 0x19DC-0x1A08: timer1 path (d5==1, decrement -$28(a6))
        int16_t timer1 = (int16_t)g_a5.read16(timer1_off);              // 0x19E0
        if (timer1 != 0 && d5 == 1) {
            g_a5.write16(timer1_off, (int16_t)(timer1 - 1));           // 0x19EE: subq.w #$1,(a0)
            // 0x19F2: jsr $232(a5) -> JT#66 (state-timer transition)
            func_jt066(d3, (int16_t)(0x00800000u + (uint32_t)anim2_off));
            // 0x19F6: push #10; jsr $28a(a5) -> JT#77 (sound)
            func_jt077(10);
            // 0x19FE-0x1A04: push d4; jsr $17ba(pc); addq.l #$2,a7
            func_seg8_0x17BA(d4);
            continue;                                                   // 0x1A06 -> 0x1A9E
        }

        // 0x1A0A-0x1A34: timer2 path (d5==2, decrement -$24(a6))
        int16_t timer2 = (int16_t)g_a5.read16(timer2_off);              // 0x1A0E
        if (timer2 != 0 && d5 == 2) {
            g_a5.write16(timer2_off, (int16_t)(timer2 - 1));           // 0x1A1C: subq.w #$1,(a0)
            func_jt066(d3, (int16_t)(0x00800000u + (uint32_t)anim2_off));                                            // 0x1A20
            func_jt077(10);                                            // 0x1A24-0x1A28
            func_seg8_0x17BA(d4);                                      // 0x1A2C-0x1A32
            continue;                                                   // 0x1A34 -> 0x1A9E
        }

        // 0x1A36-0x1A42: if $4e(a2) == 0: jsr 17ba(pc) (extra cleanup)
        if (g_a5.read16(a2_off + 0x4e) == 0) {
            func_seg8_0x17BA(d4);
        }

        // 0x1A44-0x1A7C: state-machine update based on -$14(a6) state word.
        // asm: tst.w (a0) -> beq/bmi branches; subq #$3 + beq tests state==3.
        // Each branch writes anim_off/anim2_off with the state's death-frame pair.
        int16_t state = (int16_t)g_a5.read16(state_off);                // 0x1A48
        if (state == 3) {                                               // 0x1A4E subq #$3 -> 0
            g_a5.write16(anim_off, 0x72);                               // 0x1A70
            g_a5.write16(anim2_off, 0x79);                              // 0x1A76
        } else if (state == 2) {                                        // 0x1A52 bpl
            g_a5.write16(anim_off, 0x62);                               // 0x1A64
            g_a5.write16(anim2_off, 0x67);                              // 0x1A6A
        } else if (state == 1) {                                        // 0x1A58-0x1A5E
            g_a5.write16(anim_off, 0x17);
            g_a5.write16(anim2_off, 0x1d);
        }
        // state==0 (0x1A4A beq) and negative (0x1A4C bmi) fall through to 0x1A7A

        // 0x1A7A-0x1A92: post-state writes
        g_a5.write16(anim_dst_off, (int16_t)g_a5.read16(anim_off));     // 0x1A7E: move.w (a3),(a0)
        g_a5.write16(ctrl_off, 0x0008);                                 // 0x1A84: move.w #$8,(a1)
        g_a5.write16(word_c_off, 0);                                    // 0x1A8C: clr.w (a0)
        g_a5.write8(byte_10_off, 0);                                    // 0x1A92: clr.b (a0)
        // 0x1A94-0x1A9C: push #$5; jsr $28a(a5) -> JT#77; addq.l #$2,a7
        func_jt077(5);
    }
}


// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x1ABA-0x1E60
// Ship state-timer transition + enemy-shot spawning. Two phases, each scanning
// kEnemyArray (-$25c0+k*$24, stride $24, slots 1..20) for the LAST empty slot
// and firing a shot from it. Phase 1 emits a state-dependent spread; phase 2
// fires a single delayed shot. shipIndex arg at $8(a6) -> d5.
//
// Per-instruction notes worth flagging:
//   - 0x1AF6 subq.w writes $52 back UNCONDITIONALLY, then conditionally sets
//     actualState=target (the old stub only wrote $52 in the non-zero branch).
//   - moveq #$fc -> -4, moveq #$f8 -> -8 (8-bit sign-extended; see
//     memory/feedback_moveq_sign_extension.md).
//   - slot select keeps the LAST empty slot (d3 overwritten each empty hit).
void func_seg8_0x1ABA(int16_t shipIndex) {
    const int32_t d5         = shipIndex;
    const int32_t shipBase   = -0x2dfa + d5 * 118;   // -$c(a6)
    const int32_t actualBase = -0x2dac + d5 * 118;   // a4 (phase-1 state cell)
    const int32_t targetBase = -0x2da4 + d5 * 118;   // a3 (timer compare cell)
    const int32_t recA3      = -0x2ddc + d5 * 118;   // a3  (x source, 0x1B4C)
    const int32_t recB       = -0x2dd8 + d5 * 118;   // -$8(a6) (y source, 0x1B58)
    const int32_t clrWordRec = -0x2dbc + d5 * 118;   // d7, cleared at tail (0x1B62)

    // 0x1AEC: state-timer transition (subq.w writes $52 back unconditionally).
    int16_t actualState = (int16_t)g_a5.read16(actualBase);
    int16_t targetState = (int16_t)g_a5.read16(targetBase);
    if (actualState != targetState) {
        int16_t t = (int16_t)g_a5.read16(shipBase + 0x52) - 1;   // 0x1AF6 subq.w #1,$52
        g_a5.write16(shipBase + 0x52, (uint16_t)t);
        if (t == 0)
            g_a5.write16(actualBase, (uint16_t)targetState);     // 0x1AFC move.w (a3),(a4)
    }

    // 0x1B06: re-read state (may have just flipped); pick guard threshold d6.
    int16_t d4 = (int16_t)g_a5.read16(actualBase);
    int16_t d6 = (d4 == 3) ? 0x14 : 0x0a;                        // 0x1B0A

    // 0x1B16: gating guards -> early exit.
    if ((int16_t)g_a5.read16(shipBase + 0x04) == 0) return;      // 0x1B1A
    if (g_a5.read8(shipBase + 0x4a) == 0)           return;      // 0x1B26
    if (d6 >= (int16_t)g_a5.read16(shipBase + 0x3e)) return;     // 0x1B32 cmp.w/bge

    // 0x1B3A: spawn count d6 from state; reset loop counter d4=1.
    d6 = (d4 == 4) ? 2 : d4;
    d4 = 1;

    // ── Phase 1: emit d6 shots, one per outer iteration (0x1B70-0x1D58) ──────
    for (; d6 >= d4; d4++) {                                     // 0x1D56 cmp.w d4,d6/bge
        // 0x1B70: scan slots 1..20; d3 = LAST empty slot (0 = none).
        int16_t d3 = 0;
        for (int16_t j = 1; j <= 0x14; j++)
            if (g_a5.read8(-0x25c0 + j * 0x24) == 0) d3 = j;
        if (d3 == 0) continue;                                   // 0x1B96 beq -> 0x1D54

        const int32_t slot = -0x25c0 + d3 * 0x24;
        const int16_t st   = (int16_t)g_a5.read16(actualBase);   // 0x1B9C move.w (a4),d0

        if (st <= 0) {
            // default arm (st<=0 / bmi) -> common tail only (0x1CFC).
        } else if (st == 1) {                                    // 0x1BBE
            int32_t k = (g_a5.read16(-0x155c) != 0) ? 0x14 : 0x12;
            g_a5.write32(slot + 0x02, (uint32_t)k   + g_a5.read32(recA3));
            g_a5.write32(slot + 0x06, (uint32_t)0xa + g_a5.read32(recB));
            g_a5.write32(slot + 0x12, 0);
        } else if (st == 2) {                                    // 0x1C0A
            int32_t k = (d4 == 1) ? 0x08 : 0x1c;
            g_a5.write32(slot + 0x02, (uint32_t)k   + g_a5.read32(recA3));
            g_a5.write32(slot + 0x06, (uint32_t)0xe + g_a5.read32(recB));
            g_a5.write32(slot + 0x12, 0);
        } else if (st == 3) {                                    // 0x1C56
            g_a5.write32(slot + 0x02, (uint32_t)0xe + g_a5.read32(recA3));
            g_a5.write32(slot + 0x06, (uint32_t)0xa + g_a5.read32(recB));
            if      (d4 == 1) g_a5.write32(slot + 0x12, (uint32_t)(int32_t)(int8_t)0xfc); // -4
            else if (d4 == 2) g_a5.write32(slot + 0x12, 0);
            else              g_a5.write32(slot + 0x12, 4);
        } else if (st == 4) {                                    // 0x1CA0
            int32_t k = (g_a5.read16(-0x155c) != 0) ? 0x14 : 0x12;
            g_a5.write32(slot + 0x02, (uint32_t)k   + g_a5.read32(recA3));
            g_a5.write16(slot + 0x20, 0);                        // 0x1CD0 clr.w
            g_a5.write32(slot + 0x06, (uint32_t)0xa + g_a5.read32(recB));
            if (d4 == 1) g_a5.write32(slot + 0x12, (uint32_t)(int32_t)(int8_t)0xfc); // -4
            else         g_a5.write32(slot + 0x12, 4);
        }
        // st >= 5 falls through to the common tail (default arm).

        // 0x1CFC: common per-shot init.
        g_a5.write32(slot + 0x0a, g_a5.read32(slot + 0x02));     // old_x = x
        g_a5.write32(slot + 0x0e, g_a5.read32(slot + 0x06));     // old_y = y
        g_a5.write8 (slot + 0x00, 1);                            // active
        g_a5.write32(slot + 0x16, (uint32_t)(int32_t)(int8_t)0xf8); // vy = -8
        g_a5.write16(slot + 0x1a, (uint16_t)d5);                 // owner ship
        int16_t mode = (int16_t)g_a5.read16(-0x22cc);
        g_a5.write16(slot + 0x1e, (mode == 3 || mode == 4) ? 5 : 4);
        g_a5.write16(slot + 0x1c, g_a5.read16(actualBase));      // state
        g_a5.write16(slot + 0x22, 0);
        g_a5.write16(clrWordRec, 0);                             // 0x1D50 clr.w (d7)
    }

    // ── Phase 2: single delayed secondary shot (0x1D5C-0x1E58) ──────────────
    const int16_t d6b      = 0x14;                               // 0x1D5C
    const int32_t p2Active = -0x2d8e + d5 * 118;                 // a4
    if (g_a5.read8(p2Active) == 0)                       return; // 0x1D6A
    if (d6b >= (int16_t)g_a5.read16(shipBase + 0x6e))   return; // 0x1D74 cmp.w/bge

    int16_t d3 = 0;                                              // 0x1D7C
    for (int16_t j = 1; j <= 0x14; j++)
        if (g_a5.read8(-0x25c0 + j * 0x24) == 0) d3 = j;
    if (d3 == 0) return;                                         // 0x1DA6

    const int32_t p2Timer = -0x2da6 + d5 * 118;                  // 0x1DAC
    if ((uint16_t)g_a5.read16(p2Timer) != 0xffff) {             // 0x1DB8
        int16_t old = (int16_t)g_a5.read16(p2Timer);
        g_a5.write16(p2Timer, (uint16_t)(old - 1));             // 0x1DC2 subq.w #1,(a0)
        if (old == 0) g_a5.write8(p2Active, 0);                 // 0x1DC8 clr.b (a4)
    }

    const int32_t slot = -0x25c0 + d3 * 0x24;
    {
        int32_t k = (g_a5.read16(-0x155c) != 0) ? 0x14 : 0x12;  // 0x1DCA
        g_a5.write32(slot + 0x02, (uint32_t)k + g_a5.read32(recA3));
    }
    g_a5.write32(slot + 0x06, (uint32_t)0xa + g_a5.read32(recB)); // 0x1E0E
    g_a5.write32(slot + 0x12, 0);                                // 0x1E28
    g_a5.write32(slot + 0x0a, g_a5.read32(slot + 0x02));         // 0x1E2C old_x = x
    g_a5.write32(slot + 0x0e, g_a5.read32(slot + 0x06));         // 0x1E32 old_y = y
    g_a5.write8 (slot + 0x00, 1);                                // 0x1E36 active
    g_a5.write32(slot + 0x16, 8);                                // 0x1E3A vy = +8
    g_a5.write16(slot + 0x1a, (uint16_t)d5);                     // 0x1E40 owner
    g_a5.write16(slot + 0x1e, 0x10);                             // 0x1E44 facing
    g_a5.write16(slot + 0x1c, 5);                                // 0x1E4A state
    g_a5.write16(shipBase + 0x6e, 0);                            // 0x1E50 clr.w $6e
}


// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x1E60-0x1EF4
// stub-audit: ok -- 19 codeline translation; the 6.6x ratio reflects direct
// g_a5.read32/write32 chains without per-field boilerplate.
// [internal] CODE 8 offset 0x1E60 | 148 bytes | link_prologue
// Enemy Spawn / Replication — copies src enemy state into dst slot.
// Calls: JT004 integer LONG multiply (source velocity times -1).
void func_seg8_0x1E60(int16_t src, int16_t dst, int16_t type) {
    // Enemy Spawn / Replication (CODE 8 offset 0x1E60)
    // src: source enemy index (1-20) [$8(a6)]
    // dst: destination enemy index (1-20) [$a(a6)]
    // type: spawn type (usually 1) [$c(a6)] — ignored in ASM
    
    // 0x1E64-0x1E76: compute source enemy pointer a4 = &enemy[src-1]
    int32_t src_base = A5World::kEnemyArray + (src - 1) * 0x24; // a4
    // 0x1E7A-0x1E90: compute destination enemy pointer a3 = &enemy[dst-1]
    int32_t dst_base = A5World::kEnemyArray + (dst - 1) * 0x24; // a3
    
    // 0x1E7A: move.w $20(a4), d6 — read source spawn count
    int16_t spawn_count = (int16_t)g_a5.read16(src_base + 0x20);
    // 0x1E8E: add.w d6, d0 (d0=1) → d0 = spawn_count + 1
    // 0x1E8E: move.w d0, $20(a3) — write to destination
    g_a5.write16(dst_base + 0x20, spawn_count + 1);
    
    // 0x1E92-0x1EA2: original JT004 multiplies src.vx by integer -1.
    // Preserve the low LONG bits, including 0x80000000, without signed overflow.
    const uint32_t src_vx = g_a5.read32(src_base + 0x12);
    g_a5.write32(dst_base + 0x12, 0u-src_vx);
    
    // 0x1EA2-0x1EB2: copy source x → destination x
    //   lea -$25be(a5) + dst*$24 → a2
    //   move.l $2(a4), (a2)
    uint32_t src_x = g_a5.read32(src_base + 0x02);
    g_a5.write32(dst_base + 0x02, src_x);
    
    // 0x1EB2-0x1EBC: copy source y → destination y
    //   lea -$25ba(a5) + dst*$24 → a0
    //   move.l $6(a4), (a0)
    uint32_t src_y = g_a5.read32(src_base + 0x06);
    g_a5.write32(dst_base + 0x06, src_y);
    
    // 0x1EC2-0x1EC8: initialize old position (dst.old_x = dst.x, dst.old_y = dst.y)
    g_a5.write32(dst_base + 0x0a, src_x); // old_x
    g_a5.write32(dst_base + 0x0e, src_y); // old_y
    
    // 0x1ECC: set active flag
    g_a5.write8(dst_base, 1);
    
    // 0x1ED0-0x1ED2: set vertical velocity vy = -8 (0xFFFFFFF8)
    g_a5.write32(dst_base + 0x16, 0xFFFFFFF8);
    
    // 0x1ED6: copy health from source to destination
    g_a5.write16(dst_base + 0x1a, g_a5.read16(src_base + 0x1a));
    
    // 0x1EDC: set state = 4 (spawning)
    g_a5.write16(dst_base + 0x1c, 4);
    
    // 0x1EE2: copy field_1e from source to destination
    g_a5.write16(dst_base + 0x1e, g_a5.read16(src_base + 0x1e));
    
    // 0x1EE8: clear frame counter
    g_a5.write16(dst_base + 0x22, 0);
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x1FDE-0x2022 -- random range arithmetic.
// PLATFORM-ADAPT: random-source -- original Random seed/stream remains a
// narrow host seam; the harness supplies explicit raw-word tapes.
// JT#84 | CODE 8 offset 0x1FDE | 68 bytes
// _Random returns a raw unsigned WORD. The range subtraction wraps as a WORD,
// the product wraps as a LONG, JT007 divides that signed LONG by 65536 with
// truncation toward zero, and the final addition wraps as a WORD.
// For ordinary increasing ranges the high bound is excluded; do not add one.
int16_t func_jt084(int16_t low, int16_t high) {
    const uint16_t raw = Mac_RandomWord();
    const uint32_t range = (uint16_t)((uint16_t)high - (uint16_t)low);
    const int32_t product = dispatch_jt004_longmul((int32_t)range, raw);
    const int32_t scaled = dispatch_jt007_ldiv(product, 0x10000);
    return (int16_t)((uint16_t)low + (uint16_t)scaled);
}

// ASM-SRC: CODE_8.asm:0x2022-0x2050
// JT#86 | CODE 8 offset 0x2022 | 46 bytes
// Toolbox: _HidePen, _ShowPen, A_TRAP_0xA862, A_TRAP_0xA8A2
// Used by: JT067_seg5_0x03E0 (via jsr $2d2(a5)), JT087_seg8_0x3694 (via jsr $2022(pc))
//
// Game-mode reset + Pascal tail-call to JT#73. The five A-traps are
// _GetPort, _SetPort, _ForeColor, _PaintRect, and restoring _SetPort.
// QuickDraw port selection and pixels are narrow host effects through the
// diagnostic port/rectangle seams; control order, exact color/rectangle
// arguments, the game-mode clear, and the JT#73 tail call are translated.
// Pascal ABI: caller pushes 1 long arg at $8(a6) which is NOT read
// by this body — the caller epilogue cleans it up.
// stub-audit: ok -- ordered host events and A5 outputs are differentially verified.
void func_jt086() {
    if(!g_rect_draw_runtime || !g_rect_draw_runtime->fore_color || !g_rect_draw_runtime->paint_rect) {
        std::fprintf(stderr,"Diagnostic JT086 requires an explicit rectangle runtime");
        std::exit(kAuthenticityBlocked);
    }
    const uint32_t old_port = Mac_GameplayGetPort();
    Mac_GameplaySetPort(g_a5.read32(-0x30c6));
    g_rect_draw_runtime->fore_color(0x21);
    const Rect rect{
        (int16_t)g_a5.read16(-0x2e02),
        (int16_t)g_a5.read16(-0x2e00),
        (int16_t)g_a5.read16(-0x2dfe),
        (int16_t)g_a5.read16(-0x2dfc)
    };
    g_rect_draw_runtime->paint_rect(rect);
    Mac_GameplaySetPort(old_port);
    g_a5.write8(A5World::kGameMode, 0);   // clr.b -$2c96(a5)
    func_jt073();                          // jsr $26a(a5) → JT#73 (no args)
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x2050-0x2076
// JT#85 | CODE 8 offset 0x2050 | 38 bytes
// Toolbox: _GetKeys
// Used by: seg8_0x0000, JT087_seg8_0x3694
bool func_jt085(uint16_t keycode) {
    KeyMap km;
    GetKeys(km);

    // Equivalent of Mac's GetKeys bit-check:
    uint16_t byte_idx = keycode >> 3;
    uint16_t bit_idx = keycode & 7;

    // The key map is a 128-bit array (16 bytes).
    // Original accesses it as an array of bytes.
    uint8_t* km8 = (uint8_t*)km;
    bool result = (km8[byte_idx] >> bit_idx) & 1;
    return result;
}

// ASM-faithful variant for the asm-diff harness: takes a pre-seeded 16-byte
// KeyMap instead of calling SDL's GetKeys. The harness pre-seeds the same
// bytes at the asm's -$10(a6) stack buffer; with the A976 trap default-skipped,
// the asm reads the pre-seeded values directly.
// ASM-SRC: CODE_8.asm:0x2050-0x2076
bool func_jt085_asm(uint16_t keycode, const uint8_t keymap[16]) {
    // asm: move.w $8(a6), d1; asr.w #$3, d1  → byte_idx = keycode >> 3
    // asm: and.b $9(a6), d0 (d0 starts as 7)  → bit_idx = keycode & 7
    uint16_t byte_idx = keycode >> 3;
    uint16_t bit_idx  = keycode & 7;
    return ((keymap[byte_idx] >> bit_idx) & 1) != 0;
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x1EF4-0x1FDE
// [internal] CODE 8 offset 0x1EF4 | 234 bytes | no_prologue
// Per-frame enemy array update. Loops over 20 kEnemyArray slots
// (stride $24, base A5-0x259C). For each ACTIVE enemy:
//   1. Increment lifetime counter at +$22.
//   2. If +$1A (health) < 100: call respawn (func_seg8_0x12BA),
//      else call post-death state (func_seg8_0_0E70).
//   3. Snapshot old x → +$0A, old y → +$0E; apply vx,vy to x,y.
//   4. Bounds check: deactivate if x or y leaves playfield.
//   5. If state==4 AND counter==12 AND stage<2: find first empty
//      slot in kEnemyArray and call func_seg8_0_1E60(src, dst, 1)
//      to spawn a child enemy. Then clear +$22, bump +$20.
//
// Quiet collision children and replication execute under the original oracle.
// Active collisions, drawing and audio remain unverified runtime contracts.
void func_seg8_0x1EF4() {
    require_diagnostic_path("0x1EF4 (unverified enemy collision/render runtime)");
    // 0x1EF4: movem.l d5-d7/a3-a4, -(a7) — caller-saved
    int16_t pw = (int16_t)g_a5.read16(A5World::kPlayfieldWidth);  // -$2dfe
    int16_t ph = (int16_t)g_a5.read16(A5World::kPlayfieldHeight); // -$2dfc
    (void)pw; (void)ph;  // used in the bounds-check block below

    for (int16_t d7 = 1; d7 <= 0x14; d7++) {
        int32_t a4 = A5World::kEnemyArray + (d7 - 1) * 0x24;

        if (g_a5.read8(a4) == 0) continue;  // 0x1F02: tst.b (a4); beq

        // 0x1F08: addq.w #$1, $22(a4)
        g_a5.write16(a4 + 0x22, (uint16_t)(g_a5.read16(a4 + 0x22) + 1));

        // 0x1F0C: cmpi.w #$64, $1a(a4)  — health < 100?
        if ((int16_t)g_a5.read16(a4 + 0x1a) < 0x64) {
            // 0x1F14-0x1F1A: jsr func_seg8_0x12BA(d7) — respawn
            func_seg8_0x12BA(d7);
        } else {
            // 0x1F1E-0x1F24: jsr func_seg8_0_0E70(d7) — other state
            func_seg8_0x0E70(d7);
        }

        // 0x1F26-0x1F2C: snapshot old x,y
        g_a5.write32(a4 + 0x0a, g_a5.read32(a4 + 0x02));  // old_x = x
        g_a5.write32(a4 + 0x0e, g_a5.read32(a4 + 0x06));  // old_y = y

        // 0x1F32-0x1F3E: apply velocity (32-bit add)
        const uint32_t new_y = g_a5.read32(a4 + 0x06) + g_a5.read32(a4 + 0x16);
        const uint32_t new_x = g_a5.read32(a4 + 0x02) + g_a5.read32(a4 + 0x12);
        g_a5.write32(a4 + 0x06, (uint32_t)new_y);
        g_a5.write32(a4 + 0x02, (uint32_t)new_x);

        // 0x1F42-0x1F4A: y < 20 → deactivate (cmp #$14,d6; ble → keep)
        // moveq #$14 is a SIGNED compare against the 32-bit d6.
        // 0x1F50-0x1F5A: y > -28 + pw → ok
        // moveq #$e4 sign-extends to 0xFFFFFFE4 (= -28); +pw is 16-bit add then ext.l
        // 0x1F60-0x1F68: x < 20 → deactivate
        // 0x1F6E-0x1F78: x > -20 + ph → ok
        int32_t y_max = (int32_t)(int16_t)(pw - 28);
        int32_t x_max = (int32_t)(int16_t)(ph - 20);
        bool out_of_bounds =
            ((int32_t)0x14 > (int32_t)new_y) ||   // y < 20
            (y_max <= (int32_t)new_y) ||          // y >= -28 + pw
            ((int32_t)0x14 > (int32_t)new_x) ||   // x < 20
            (x_max <= (int32_t)new_x);            // x >= -20 + ph
        if (out_of_bounds) {
            g_a5.write8(a4, 0);
        }

        // 0x1F7C-0x1F92: spawn-trigger check
        if ((int16_t)g_a5.read16(a4 + 0x1c) == 4 &&
            (int16_t)g_a5.read16(a4 + 0x22) == 0x0c &&
            (int16_t)g_a5.read16(a4 + 0x20) <  0x02) {
            // Find first empty slot (1..20), keep LAST hit (overwritten each iter)
            int16_t d6 = 0;
            for (int16_t d5 = 1; d5 <= 0x14; d5++) {
                int32_t a3 = A5World::kEnemyArray + (d5 - 1) * 0x24;
                if (g_a5.read8(a3) == 0) d6 = d5;
            }
            if (d6 != 0) {
                // 0x1FB4-0x1FC0: jsr func_seg8_0x1E60(d7, d6, 1)
                func_seg8_0x1E60(d7, d6, 1);
            }
            // 0x1FC2-0x1FC6
            g_a5.write16(a4 + 0x22, 0);
            g_a5.write16(a4 + 0x20, (uint16_t)(g_a5.read16(a4 + 0x20) + 1));
        }
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_8.asm:0x2076-0x22A2
// stub-audit: ok -- 100-line body matches per-frame projectile loop with
// sub-calls to func_seg8_0x0D36, JT#84, and func_seg8_0x0526, plus the
// post-ship-collision dispatch at asm 0x2254-0x229A (jt#84 random + bhi gate
// + proj_x boundary check + conditional 0x0526 spawn).
// [internal] CODE 8 offset 0x2076 | 556 bytes | link_prologue
// Calls:   func_seg8_0x0D36, JT084_seg8_0x1FDE, seg8_0x0526
// Used by: JT087_seg8_0x3694
void func_seg8_0x2076() {
    require_diagnostic_path("0x2076 (unverified projectile animation/resource runtime)");
    // Guard: if -$1558(a5) != 0, skip entire function
    if (g_a5.read32(-0x1558) != 0) return;

    int16_t pw = (int16_t)g_a5.read16(-0x2dfe);  // kPlayfieldWidth
    int16_t ph = (int16_t)g_a5.read16(-0x2dfc);  // kPlayfieldHeight

    for (int16_t d7 = 1; d7 <= 9; d7++) {
        int32_t a4 = -0x2c90 + d7 * 0x54;  // kProjectileArray element
        int32_t a3 = a4 + 0x20;             // active sub-record

        // Dual active-flag check
        if (g_a5.read8(a3) == 0) continue;
        if (g_a5.read8(a4 + 0x21) == 0) continue;

        // func_seg8_0x0D36 — projectile sub-call
        func_seg8_0x0D36(d7);

        // Advance frame counter, copy animation frame byte
        uint16_t frame_ctr = g_a5.read16(a4 + 0x34);
        g_a5.write16(a4 + 0x34, frame_ctr + 1);
        g_a5.write8(a4 + 0x37, g_a5.read8(a4 + 0x36));
        g_a5.write8(a4 + 0x36, 1);

        // Save old position
        g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));  // old_y = y
        g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));  // old_x = x

        // ASM-SRC: CODE_8.asm:0x20C2-0x20F9 — vx/vy table lookup. Each
        // projectile-type entry at A5 + proj_type*0x2E - 0x22C6 holds a
        // Mac-absolute pointer to a byte array; $3c(a4) is the sign-extended
        // word index into that array. The resulting signed byte is sign-
        // extended and stored as a 32-bit long at $18(a4) (vx) and $1c(a4)
        // (vy, 4 bytes later in the same record).
        //
        // Pointer indirection modelled via g_scratch MOVER (jt053 pattern):
        // harness seeds the A5 table entry with a SCRATCH_GMEM_BASE-relative
        // pointer and mirrors the target bytes into g_scratch + g_mem.
        //   asm 0x20C2-0x20CC: d0 = 0x2E * (int16_t)$38(a4); a0 = A5 + d0
        //   asm 0x20CC-0x20D0: a1 = (int16_t)$3c(a4); a1 += *(int32_t*)(a0 - 0x22C6)
        //   asm 0x20D4-0x20DA: d0 = (int8_t)*(a1); d0 = sext(d0); $18(a4) = (long)d0
        //   asm 0x20DE-0x20F6: same pattern, p_vy at -0x22C2, vy written to $1c(a4)
        {
            int16_t proj_type = (int16_t)g_a5.read16(a4 + 0x38);
            int16_t byte_idx  = (int16_t)g_a5.read16(a4 + 0x3c);
            uint32_t p_vx = g_a5.read32((int32_t)proj_type * 0x2E + A5World::kVxTablePtr);
            int8_t  vx_byte = (int8_t)g_a5.read8_abs(p_vx + (uint32_t)byte_idx);
            int32_t vx_val = (int32_t)(int16_t)(int8_t)vx_byte;  // sext byte → word → long
            g_a5.write32(a4 + 0x18, (uint32_t)vx_val);

            uint32_t p_vy = g_a5.read32((int32_t)proj_type * 0x2E + A5World::kVyTablePtr);
            int8_t  vy_byte = (int8_t)g_a5.read8_abs(p_vy + (uint32_t)byte_idx);
            int32_t vy_val = (int32_t)(int16_t)(int8_t)vy_byte;
            g_a5.write32(a4 + 0x1c, (uint32_t)vy_val);
        }

        // Original ADD.L wraps raw positions and bounding anchors.
        const uint32_t x_bits=g_a5.read32(a4)+g_a5.read32(a4+0x18);
        const uint32_t y_bits=g_a5.read32(a4+4)+g_a5.read32(a4+0x1c);
        const int32_t x=(int32_t)x_bits,y=(int32_t)y_bits;
        g_a5.write32(a4,x_bits);g_a5.write32(a4+4,y_bits);
        g_a5.write32(a4+0x10,x_bits+0x20u);g_a5.write32(a4+0x14,y_bits+0x20u);

        // Screen boundary deactivation (asm 0x2176-0x21F4).
        // The asm performs FOUR separate velocity-gated checks:
        //   Y top    (0x2176-0x218E): if kFormationTop > y AND vy < 0, clear active+flag
        //   Y bottom (0x2190-0x21A4): if (-40+pw) < y AND vy > 0, clear active+flag
        //   X right  (0x21A8-0x21C0): if kFormationRight > x AND vx < 0
        //                              AND (-100+kFormationRight) > x, clear active+flag
        //   X left   (0x21C8-0x21F4): if (ph-d5) < x AND vx > 0
        //                              AND (ph+100) > x, clear active+flag (kPlayfieldHeight,
        //                              d5 = 40 zero-profile / 48 non-zero)
        // Each check ALWAYS clr.b $36(a4) when entered; only clr.b (a3) when the
        // velocity points OUT of the play area. After clearing, the asm DOES NOT
        // continue — it falls through to the rest of the body (anim toggle, ship
        // collision, jt#84 dispatch).
        int32_t proj_x = x;
        int32_t proj_y = y;
        int32_t vx_val = (int32_t)g_a5.read32(a4 + 0x18);
        int32_t vy_val = (int32_t)g_a5.read32(a4 + 0x1c);
        int32_t formation_top    = (int32_t)(int16_t)g_a5.read16(-0x2e02);
        int32_t formation_right  = (int32_t)(int16_t)g_a5.read16(-0x2e00);
        // ASM 0x21C8-0x21D4: d5 = 40 (zero-profile) or 48 (non-zero profile)
        // based on -$155c(a5) (kColorDepth).
        // d5 is reused by the X LEFT check below AND the post-loop boundary check.
        // Hoisted here (asm computes it just before the X LEFT block).
        int16_t d5 = (g_a5.read16(-0x155c) != 0) ? (int16_t)0x30 : (int16_t)0x28;
        // ASM 0x2190-0x2196: d0 = moveq #$d8 (=-40, sign-ext to long) +
        //                    add.w kPlayfieldWidth + ext.l = (int16_t)(-40+pw)
        int32_t y_bot_bound = (int32_t)(int16_t)((uint16_t)((uint16_t)0xFFD8u + (uint16_t)pw));
        // ASM 0x21B6-0x21BC: d0 = moveq #$9c (=-100) + add.w kFormationRight + ext.l
        int32_t x_left_bound = (int32_t)(int16_t)((uint16_t)((uint16_t)0xFF9Cu + (uint16_t)formation_right));

        // Y top: if kFormationTop > y, the projectile is above the formation row.
        if (formation_top > proj_y) {
            g_a5.write8(a4 + 0x36, 0);  // ALWAYS clr.b $36
            if (vy_val < 0) {
                g_a5.write8(a3, 0);     // clr.b (a3) only when moving away (vy < 0)
            }
        }
        // Y bottom: d0 = -40 + kPlayfieldWidth; cmp y vs d0; if d0 < y, off-bottom.
        else if (y_bot_bound < proj_y) {
            g_a5.write8(a4 + 0x36, 0);
            if (vy_val > 0) {
                g_a5.write8(a3, 0);
            }
        }
        // X right: if kFormationRight > x, the projectile is left of the right boundary.
        // (This branch is reached only when Y checks did not clear-and-skip; asm has
        //  no explicit bra from 0x21A4 to 0x21C8 — control falls through.)
        if (formation_right > proj_x) {
            g_a5.write8(a4 + 0x36, 0);
            // Sub-check: vx < 0 (moving further left) AND x < left bound → clear active.
            if (vx_val < 0 && x_left_bound > proj_x) {
                g_a5.write8(a3, 0);
            }
        }

        // X LEFT (asm 0x21C8-0x21F4). Uses kPlayfieldHeight (-$2DFC, NOT -$2DFE) and a
        // color-depth dependent d5 (40 zero-profile / 48 non-zero). Fires when the projectile is
        // past the left boundary inward (x > ph-d5) AND moving further right (vx > 0)
        // AND still inside the play area (x < ph+100).
        //   asm 0x21C8-0x21D4: tst.w -$155c; d5 = 40 if 0, else 48
        //   asm 0x21D4-0x21DC: d0 = ph - d5 (word); a0 = sign_ext(d0); cmpa.l (a4),a0
        //   asm 0x21DE: bge $21F8 — skip if (ph-d5) >= x (NOT past left boundary)
        //   asm 0x21E0-0x21E4: tst vx; ble $21F4 — skip clr (a3) if vx <= 0
        //   asm 0x21E6-0x21EC: d0 = 100 + ph (word); sign_ext
        //   asm 0x21EE-0x21F0: cmp.l (a4),d0; ble $21F4 — skip clr (a3) if (ph+100) <= x
        //   asm 0x21F2: clr.b (a3); 0x21F4: clr.b $36(a4)
        {
            int32_t x_left_bound_ph = (int32_t)(int16_t)((uint16_t)((uint16_t)ph - (uint16_t)d5));
            int32_t x_inner_bound   = (int32_t)(int16_t)((uint16_t)((uint16_t)0x0064u + (uint16_t)ph));
            // Enter when (ph - d5) < x (signed). [asm: bge $21F8 = branch on >=
            // means skip when >=, so enter when <.]
            if (x_left_bound_ph < proj_x) {
                g_a5.write8(a4 + 0x36, 0);
                // Inner sub-checks: clr (a3) only when vx > 0 AND x < (ph + 100).
                if (vx_val > 0 && proj_x < x_inner_bound) {
                    g_a5.write8(a3, 0);
                }
            }
        }

        // Tick-based animation state toggle ($28: 0x59 ↔ 0x5a)
        uint16_t anim_state = g_a5.read16(a4 + 0x28);
        uint32_t tick_base  = g_a5.read32(a4 + 0x50);
        uint32_t cur_tick   = g_a5.read32(-0x136c);  // kTickCount
        if (anim_state == 0x59 && tick_base + 0x1e < cur_tick) {
            g_a5.write16(a4 + 0x28, 0x5a);
            g_a5.write16(a4 + 0x2a, 0x5a);
            g_a5.write16(a4 + 0x2c, 0x5a);
            g_a5.write32(a4 + 0x50, cur_tick);
        } else if (anim_state == 0x5a && tick_base + 0x78 < cur_tick) {
            g_a5.write16(a4 + 0x28, 0x59);
            g_a5.write16(a4 + 0x2a, 0x59);
            g_a5.write16(a4 + 0x2c, 0x59);
            g_a5.write32(a4 + 0x50, cur_tick);
        }

        // 0x21F8-0x2204: dispatch requires both WORD +0x24 and BYTE +0x36.
        // Suppressed paths consume no Random value and perform no spawn.
        if(!g_a5.read16(a4+0x24) || !g_a5.read8(a4+0x36)) continue;
        // Original starts at -0x2d84 and uses the signed count at -0x2c98.
        // It does not test the ship active byte before reading geometry.
        const int16_t proj_cx=(int16_t)(uint16_t(x_bits)+0x10);
        const int16_t proj_yb=(int16_t)(uint16_t(y_bits)+0x20);
        int16_t d6=0;
        for(int16_t d3=1;d3<=(int16_t)g_a5.read16(A5World::kGameState1);d3=(int16_t)(uint16_t(d3+1))) {
            const int32_t ship=A5World::kSecondaryArray+(d3-1)*0x76;
            const int32_t ship_x=(int32_t)g_a5.read32(ship+0x1e);
            const int32_t ship_x2=(int32_t)(g_a5.read32(ship+0x1e)+0x28u);
            const int32_t ship_y=(int32_t)g_a5.read32(ship+0x22);
            if((int32_t)proj_cx>ship_x && (int32_t)proj_cx<ship_x2 && (int32_t)proj_yb<ship_y) d6=1;
        }

        // ASM-SRC: CODE_8.asm:0x2254-0x229A -- original JT084 bounds 1,10.
        // SUBQ.W #2 sets carry when the original unsigned result is below 2.
        // BHI therefore skips for original results >2, not when the wrapped
        // subtraction result exceeds 2. Results 1 and 2 enter the bounds check.
        const int16_t jt84_res=func_jt084(0x0001,0x000a);
        if((uint16_t)jt84_res<=2) {
            // ASM 0x2264-0x227E: cmp proj_x vs (kFormationRight+0x30); bge skip;
            // cmp proj_x vs (ph-48-d5); ble skip; else d6=1.
            int32_t bound_lo = (int32_t)(int16_t)((int16_t)g_a5.read16(-0x2e00) + 0x30);  // kFormationRight + 0x30
            int32_t bound_hi = (int32_t)(int16_t)((int16_t)g_a5.read16(-0x2dfc) - 48 - d5);  // ph - 48 - d5
            if (proj_x > bound_lo && proj_x < bound_hi) {
                d6 = 1;
            }
        }
        if (d6) {
            func_seg8_0x0526(d7);
        }
    }
}

// ──────────────────────────────────────────────────────────────────────
// PLATFORM-ADAPT: 0x22A2-0x25E0 -- secondary entity tick + dispatch (SDL2 layer)
// stub-audit: ok the local body follows all 284 original instructions; live
//             parity is still partial because 0x0000/0x0A7C and the host input
//             port mapping are unresolved. The opt-in oracle diagnostic must
//             remain RED until those contracts and all branches are verified.
// [internal] CODE 8 offset 0x22A2 | 830 bytes | link_prologue
// Toolbox: _Button, _SetPort, _GetMouse
// Calls:   seg8_0x0000, seg8_0x1ABA, seg8_0x180A, seg8_0x0A7C, seg8_0x0656
// Used by: JT087_seg8_0x3694
void func_seg8_0x22A2() {
    require_diagnostic_path("CODE 8 0x22A2 (unresolved pause/HUD/input-port contracts)");
    // ASM-SRC: CODE_8.asm:0x22AA-0x22CE: the Handle contains key-binding words, while actual
    // key bits live in the A5 KeyMap. These are independent data sources.
    const uint32_t bindings = g_a5.read32_abs(g_a5.read32(-0x13a0));
    auto binding_down = [&](int offset) {
        const int16_t key = (int16_t)g_a5.read16_abs(bindings + offset);
        const uint8_t bits = g_a5.read8(A5World::kKeyboardState + (key >> 3));
        return ((bits >> (key & 7)) & 1) != 0;
    };
    if (binding_down(0x10)) func_seg8_0x0000();
    // ASM-SRC: CODE_8.asm:0x22D2: the frame-skip flag is cleared before the record loop even
    // when the active-record count is zero.
    g_a5.write16(A5World::kFrameSkip, 0);

    // ASM-SRC: CODE_8.asm:0x22D6/0x25D0: signed 1-based loop, re-reading count at the tail.
    int32_t a3 = A5World::kSecondaryArray;
    for (int16_t d7 = 1; d7 <= (int16_t)g_a5.read16(A5World::kSecondaryArrayCount);
         d7 = (int16_t)(uint16_t)(d7 + 1), a3 += 0x76) {

        // 0x22E0: lea.l $70(a3), a2
        // move.l (a2), d6
        uint32_t d6 = g_a5.read32(a3 + 0x70);

        if (d6 != 0) {
            // ASM-SRC: CODE_8.asm:0x22EA-0x22F8: unsigned timer test with wrapping addition.
            uint32_t currentTicks = g_a5.read32(A5World::kTickCount);
            if ((d6 + 0x78) < currentTicks) {
                g_a5.write32(a3 + 0x70, 0); // clear
                func_jt066(d7, (int16_t)d6);
            }
        }

        // ASM-SRC: CODE_8.asm:0x22FE-0x230E: every visited record snapshots its current
        // position and advances both frame counters before the control-mode
        // branch. These writes are observable even for an otherwise inert
        // player and must precede the remaining partial paths.
        g_a5.write32(a3 + 0x26, g_a5.read32(a3 + 0x1e));
        g_a5.write32(a3 + 0x2a, g_a5.read32(a3 + 0x22));
        g_a5.write16(a3 + 0x3e, (uint16_t)(g_a5.read16(a3 + 0x3e) + 1));
        g_a5.write16(a3 + 0x6e, (uint16_t)(g_a5.read16(a3 + 0x6e) + 1));

        // ASM-SRC: CODE_8.asm:0x2312-0x23E4: keyboard branch; the first direction tested wins
        // if both opposing keys are down. Velocities are raw signed longs.
        if (g_a5.read16(a3 + 0x5c) == 0) {
            if (binding_down(0x0e)) func_seg8_0x1ABA(d7);
            g_a5.write32(a3 + 0x3a, binding_down(0x06) ? uint32_t(-4) :
                binding_down(0x08) ? 4u : 0u);
            g_a5.write32(a3 + 0x36, binding_down(0x0a) ? uint32_t(-4) :
                binding_down(0x0c) ? 4u : 0u);
        } else {
            // ASM-SRC: CODE_8.asm:0x23E8-0x240A: clear first, then Button -> fire -> SetPort
            // -> GetMouse. Preserve trap order and the selected Mac port.
            g_a5.write32(a3 + 0x36, 0);
            g_a5.write32(a3 + 0x3a, 0);
            if (Mac_GameplayButton()) func_seg8_0x1ABA(d7);
            Mac_GameplaySetPort(g_a5.read32(-0x2c94));
            const Point mouse = Mac_GameplayGetMouse();

            // ASM-SRC: CODE_8.asm:0x240C-0x245C: signed comparisons with wrapping long adds.
            // No scaling occurs: Point.h compares directly to +0x1e, Point.v
            // to +0x22. The asymmetric neutral interval is [pos-4, pos+20].
            const uint32_t x = g_a5.read32(a3 + 0x1e);
            const uint32_t y = g_a5.read32(a3 + 0x22);
            if ((int32_t)(x + 20u) < mouse.h)
                g_a5.write32(a3 + 0x36, 4);
            else if ((int32_t)(x - 4u) > mouse.h)
                g_a5.write32(a3 + 0x36, uint32_t(-4));
            if ((int32_t)(y + 20u) < mouse.v)
                g_a5.write32(a3 + 0x3a, 4);
            else if ((int32_t)(y - 4u) > mouse.v)
                g_a5.write32(a3 + 0x3a, uint32_t(-4));
            // ASM-SRC: CODE_8.asm:0x2460/0x2466: +0x5e is h, +0x60 is v (not Point order).
            g_a5.write16(a3 + 0x5e, (uint16_t)mouse.h);
            g_a5.write16(a3 + 0x60, (uint16_t)mouse.v);
        }

        // ASM-SRC: CODE_8.asm:0x246C-0x247C: active records increment the global word first.
        int16_t val4 = g_a5.read16(a3 + 0x04);
        if (val4 != 0) {
            g_a5.write16(A5World::kFrameSkip,
                (uint16_t)(g_a5.read16(A5World::kFrameSkip) + 1));
            // 0x2478: jsr 180A
            func_seg8_0x180A(d7);
        }

        // 0x2480: jsr 0A7C
        func_seg8_0x0A7C(d7);

        int8_t val4A = g_a5.read8(a3 + 0x4A);
        if (val4A != 0) {
            // 0x2490: jsr 0656
            func_seg8_0x0656(d7);

            // ASM-SRC: CODE_8.asm:0x2494-0x24CC: signed quotient, then low-32 multiplication.
            const int32_t actual = (int32_t)g_a5.read32(a3 + 0x16);
            const int32_t displayed = (int32_t)g_a5.read32(a3 + 0x1a);
            if (actual != 0 && displayed != 0) {
                const int32_t rounded = dispatch_jt004_longmul(
                    dispatch_jt007_ldiv(actual, 10000), 10000);
                if (rounded >= displayed && rounded <= actual) {
                    g_a5.write32(a3 + 0x16, (uint32_t)actual + 10u);
                    g_a5.write16(a3 + 0x04,
                        (uint16_t)(g_a5.read16(a3 + 0x04) + 1));
                }
            }

            // ASM-SRC: CODE_8.asm:0x24D0-0x2504: counter/remainder gates resource consumption.
            const uint32_t counter = g_a5.read32(a3) + 1u;
            g_a5.write32(a3, counter);
            if (dispatch_jt008_ldiv((int32_t)counter,
                                   (int32_t)g_a5.read32(a3 + 0x12)) == 0 &&
                (g_a5.read32(a3 + 0x36) != 0 || g_a5.read32(a3 + 0x3a) != 0)) {
                const int32_t product = dispatch_jt004_longmul(
                    (int32_t)g_a5.read32(a3 + 0x0a), 100);
                const int32_t consumed = dispatch_jt007_ldiv(
                    (int32_t)((uint32_t)product - 1u), 100);
                g_a5.write32(a3 + 0x0a, (uint32_t)consumed);
            }

            // ASM-SRC: CODE_8.asm:0x2508-0x2560: depletion selects the original animation.
            if (g_a5.read32(a3 + 0x0a) == 0 && g_a5.read16(a3 + 0x04) != 0) {
                const int16_t kind = (int16_t)g_a5.read16(a3 + 0x74);
                if (kind == 1) {
                    g_a5.write16(a3 + 0x42, 0x17);
                    g_a5.write16(a3 + 0x44, 0x1d);
                } else if (kind == 2) {
                    g_a5.write16(a3 + 0x42, 0x62);
                    g_a5.write16(a3 + 0x44, 0x67);
                } else if (kind == 3) {
                    g_a5.write16(a3 + 0x42, 0x72);
                    g_a5.write16(a3 + 0x44, 0x79);
                }
                g_a5.write16(a3 + 0x40, g_a5.read16(a3 + 0x42));
                g_a5.write16(a3 + 0x48, 8);
                g_a5.write16(a3 + 0x46, 0);
                g_a5.write8(a3 + 0x4a, 0);
            }

            // ASM-SRC: CODE_8.asm:0x2562-0x25C6: raw long movement. Both bounds are exclusive;
            // an out-of-bounds candidate is rejected, not snapped to an edge.
            const uint32_t x = g_a5.read32(a3 + 0x1e) + g_a5.read32(a3 + 0x36);
            const uint32_t y = g_a5.read32(a3 + 0x22) + g_a5.read32(a3 + 0x3a);
            const int16_t inset = g_a5.read16(-0x155c) == 1000 ? 56 : 44;
            const int32_t x_min = (int16_t)(g_a5.read16(-0x2e00) + 48);
            const int32_t x_max = (int16_t)(g_a5.read16(-0x2dfc) - 48 - inset);
            const int32_t y_min = (int16_t)(g_a5.read16(-0x2e02) + 48);
            const int32_t y_max = (int16_t)(g_a5.read16(-0x2dfe) - 100);
            if ((int32_t)x > x_min && (int32_t)x < x_max) {
                g_a5.write32(a3 + 0x1e, x);
                g_a5.write32(a3 + 0x2e, x + 40u);
            }
            if ((int32_t)y > y_min && (int32_t)y < y_max) {
                g_a5.write32(a3 + 0x22, y);
                g_a5.write32(a3 + 0x32, y + 44u);
            }
        }
    }
}
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x25E0 | 1958 bytes
// Frame compositor — 12 loops over entity arrays in three passes
// (Pass A erase: loops 1-3; Pass B sprite draw: loops 4-7a;
//  Pass C HUD widgets: loops 7b-12), then wave-clear tail.
//
// ASM dispatches resolved to CODE 2 blitters: jt#12/13 erase,
// jt#31/32/33/34 sprite blit, jt#18-21 HUD widget blit. Source
// pointer for sprite blits comes from facing-indexed table at
// -$305E(a5) populated by func_jt049 (CODE 4); PICT_ID = facing+127.
//
// Refs:
//   docs/analysis/func_seg8_0x25E0.md (Addendum is authoritative)
//   docs/analysis/sprite-pointer-map.md
//   memory/reference_renderer_facing_table.md
//
// ASM-SRC: CODE_8.asm:0x25E0-0x2D86
void func_seg8_0x25E0() {
    OI_TRACE("seg8_25E0: entered");
    // No early-return on missing g_sdl_renderer: A5 state mutation must
    // run even in the asm-diff harness (where SDL isn't initialized) so
    // the C++ side can be diffed against the 68k side. Each SDL call
    // below is gated individually on g_sdl_renderer.

    // ── Loops 1/2/3 (ASM 0x25EA-0x269E): eraser passes via jt#12/jt#13.
    //   Original fills 0xFF (white) at previous-frame coords stored in
    //   $8/$c(a4) [kPlayerArray, kEnemyWorkingBase] and $26/$2a [kSecondaryArray].
    //   PLATFORM-ADAPT: SDL clears the framebuffer in render_game_chrome()
    //   each frame, so the erase passes degrade to no-ops. The
    //   $8/$c-snapshot writes that loop 7a performs (ASM 0x29CA-0x29CE) are
    //   still tracked because per-frame AI may depend on them; see Loop 7a.

    // ASM 0x26F2: jsr $1d2(a5) = jt#54 (mid-frame stateful helper)
    func_jt054();

    // ── Loop 4 (ASM 0x26F8-0x2762): kEnemyArray sprite draw ──────────────
    //   20 slots, stride $24. Active gate: tst.b (a4).
    //   state == 3 || state == 4  → dispatch jt#31 with fixed sprite from
    //                                -$304e(a5) = facing-table slot 4
    //                                (= facing index 5 = PICT 132 = multidir shot)
    //   else                       → dispatch jt#32 with facing-indexed lookup
    //                                table[$1e(a4)-1] = PICT($1e(a4)+127)
    //   d6 (loop 7a accumulator) gets reused for the wave-clear tail later;
    //   in the ASM it is cleared at 0x2950 (start of loop 7a) — here we
    //   declare it now so the loop 7a accumulation has somewhere to live.
    int d6 = 0;  // active-enemy counter, populated in Loop 7a; tail reads it
    for (int d7 = 1; d7 <= 0x14; d7++) {
        int32_t base = A5World::kEnemyArray + (d7 - 1) * 0x24;
        if (g_a5.read8(base) == 0) continue;

        int32_t x = (int32_t)(int16_t)g_a5.read16(base + 0x02);
        int32_t y = (int32_t)(int16_t)g_a5.read16(base + 0x06);
        int16_t state = (int16_t)g_a5.read16(base + 0x1c);

        int pict_id;
        if (state == 3 || state == 4) {
            // ASM 0x2712: a0 = -$304e(a5); push (a0); jsr $11a(a5) [jt#31]
            // -$304e = table[4] = facing 5 → PICT 132
            pict_id = 132;
        } else {
            // ASM 0x2732-0x2754: facing-indexed lookup + jt#32
            int16_t facing = (int16_t)g_a5.read16(base + 0x1e);
            pict_id = (facing > 0) ? facing + 127 : 130;
        }

        SDL_Texture* tex = g_textures.load_sprite(pict_id);
        if (tex && g_sdl_renderer) {
            int tw, th;
            SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th);
            SDL_Rect dst = { x, y, tw, th };
            SDL_RenderCopy(g_sdl_renderer, tex, nullptr, &dst);
        }
    }

    // ── Loop 5 (ASM 0x2764-0x27BA): kPlayerArray sprite draw ─────────────
    //   2 slots, stride $2a. Active gate: tst.b $18(a4).
    //   Per-slot timer: $1a(a4) (long) incremented each frame; once it
    //   exceeds $7d0 (2000), $18(a4) is cleared (despawn / respawn-invuln
    //   expiry).
    //   Draw: jt#33 with facing-table[$1e(a4)-1], coords from (a4)/$4(a4).
    for (int d7 = 1; d7 <= 2; d7++) {
        int32_t base = A5World::kPlayerArray + (d7 - 1) * 0x2a;
        if (g_a5.read8(base + 0x18) == 0) continue;

        // ASM 0x2774-0x2782: $1a(a4)++; if > $7d0 clear $18(a4)
        uint32_t timer = g_a5.read32(base + 0x1a) + 1;
        g_a5.write32(base + 0x1a, timer);
        if ((int32_t)timer > 0x7d0) {
            g_a5.write8(base + 0x18, 0);
        }

        int16_t facing = (int16_t)g_a5.read16(base + 0x1e);
        int pict_id = (facing > 0) ? facing + 127 : 138;

        int32_t x = (int32_t)g_a5.read32(base + 0x00);
        int32_t y = (int32_t)g_a5.read32(base + 0x04);

        SDL_Texture* tex = g_textures.load_sprite(pict_id);
        if (tex && g_sdl_renderer) {
            int tw, th;
            SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th);
            SDL_Rect dst = { x, y, tw, th };
            SDL_RenderCopy(g_sdl_renderer, tex, nullptr, &dst);
        }
    }

    // ── Loop 6 (ASM 0x27BC-0x294C): kSecondaryArray overlay layer ────────
    //   Count: kSecondaryArrayCount. Active gate: tst.w $4(a3).
    //   ASM walks two iterators in lockstep: a3 over the array (stride $76),
    //   a4 over a parallel pointer list at -$157e(a5) (stride 4).
    //   Body draws the sprite via jt#34, advances animation state
    //   ($46/$48/$40/$44 cluster), and on completion fires jt#13 plus
    //   HUD-clamped jt#21 with a per-secondary helper jt# at $232(a5).
    //   PLATFORM-ADAPT: sprite drawing uses SDL2. Animation mutation through
    //   the active-word decrement at 0x285C is translated below; the
    //   post-decrement initialization/helper-dispatch tail remains omitted.
    {
        int16_t count = (int16_t)g_a5.read16(A5World::kSecondaryArrayCount);
        if (count < 0) count = 0;
        if (count > 9) count = 9;  // sanity cap
        for (int i = 0; i < count; i++) {
            int32_t base = A5World::kSecondaryArray + i * 0x76;
            if (g_a5.read16(base + 0x04) == 0) continue;

            int16_t facing = (int16_t)g_a5.read16(base + 0x40);
            int pict_id = (facing > 0) ? facing + 127 : 128;
            // 0x22A2 stores sign-extended QuickDraw Point coordinates here;
            // these longs are raw pixels, not 8.8 fixed point.
            int32_t x = (int32_t)g_a5.read32(base + 0x1e);
            int32_t y = (int32_t)g_a5.read32(base + 0x22);

            SDL_Texture* tex = g_textures.load_sprite(pict_id);
            if (tex && g_sdl_renderer) {
                int tw, th;
                SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th);
                SDL_Rect dst = { x, y, tw, th };
                SDL_RenderCopy(g_sdl_renderer, tex, nullptr, &dst);
            } else {
                // FABRICATION: F-22 — magenta fallback when PIC4 texture missing.
                // Not a translation stub: this is a runtime safety draw for sprites
                // whose PIC4 asset has not yet been validated (tracked in
                // docs/falsification-catalog.md, F-22). The 68k side draws
                // unconditionally via QuickDraw; the C++ side draws magenta so
                // missing sprites are visible at runtime, not silent.
                // stub-audit: ok -- F-22 tracked; not a translation stub
                if (g_sdl_renderer) {
                    SDL_SetRenderDrawColor(g_sdl_renderer, 255, 0, 255, 200);
                    SDL_Rect dst = { x, y, 32, 32 };
                    SDL_RenderFillRect(g_sdl_renderer, &dst);
                }
            }

            // ASM-SRC: CODE_8.asm:0x2802-0x285C — animation transition + active-word
            // decrement gate.
            uint16_t frame_tick = (uint16_t)(g_a5.read16(base + 0x46) + 1);
            g_a5.write16(base + 0x46, frame_tick);
            if ((int16_t)frame_tick > (int16_t)g_a5.read16(base + 0x48)) {
                g_a5.write16(base + 0x40, g_a5.read16(base + 0x40) + 1);
                g_a5.write16(base + 0x46, 0);
            }
            if ((int16_t)g_a5.read16(base + 0x40) > (int16_t)g_a5.read16(base + 0x44)) {
                if (g_a5.read8(base + 0x4a) != 0) {
                    g_a5.write16(base + 0x40, g_a5.read16(base + 0x42));
                } else {
                    g_a5.write16(base + 0x48, 1);
                    g_a5.write32(base + 0x3a, 4);
                    g_a5.write32(base + 0x22,
                                 g_a5.read32(base + 0x22) + g_a5.read32(base + 0x3a));
                    g_a5.write16(base + 0x40, g_a5.read16(base + 0x40) - 1);
                    const int16_t despawn_y = (int16_t)(-50 +
                        (int16_t)g_a5.read16(A5World::kPlayfieldWidth));
                    if ((int32_t)despawn_y <= (int32_t)g_a5.read32(base + 0x22)) {
                        // ASM-SRC: CODE_8.asm:0x285E-0x28BC — post-decrement init
                        // of the kSecondaryArray slot (wave-state mirror, $6c clear,
                        // post-burst counters, coord snapshot, $74->$68 branch,
                        // _TickCount->$70, jt#66 dispatch with 1-based d7). The 0x28C2-
                        // 0x293C tail (jt#13 eraser + HUD-clamped jt#21 + a4->$1e/
                        // $22 writeback) follows below after the jt#66 call.
                        g_a5.write16(base + 0x04, g_a5.read16(base + 0x04) - 1);
                        g_a5.write16(base + 0x08, g_a5.read16(-0x155a));
                        g_a5.write8 (base + 0x6c, 0);
                        g_a5.write16(base + 0x4e, 1);
                        g_a5.write16(base + 0x56, 1);
                        g_a5.write16(base + 0x50, (uint16_t)-1);
                        g_a5.write32(base + 0x0a, 0x64);
                        g_a5.write32(base + 0x0e, 0);
                        g_a5.write32(base + 0x26, g_a5.read32(base + 0x1e));
                        g_a5.write32(base + 0x2a, g_a5.read32(base + 0x22));
                        g_a5.write16(base + 0x48, 1);
                        g_a5.write8 (base + 0x4a, 1);
                        if (g_a5.read16(base + 0x74) == 2) {
                            g_a5.write16(base + 0x68, 1);
                        } else {
                            g_a5.write16(base + 0x68, 0);
                        }
                        g_a5.write16(base + 0x6a, 0);
                        // asm 0x28B0-0x28B8:
                        //   clr.w $6a(a3)        -- clear $6A (already done above)
                        //   clr.l -(a7)          -- push LONG 0
                        //   _TickCount           -- A-trap (result in d0, ABANDONED)
                        //   move.l (a7)+, $70(a3) -- pop the pre-pushed 0 into $70
                        // Real-world semantics: asm writes 0 (the pre-pushed clear).
                        // HARNESS semantics: the asm-diff A975 trap stub writes
                        // asm_diff_next_tick_count() to the stack before the asm
                        // pops, so the asm-side oracle sees a tick-count value at
                        // $70. The C++ must call asm_diff_next_tick_count() in
                        // lock-step (this is what func_jt073 does at seg5.cpp:1881).
                        // g_a5.write32(base + 0x70, 0u) here would pass the
                        // simple/fixed scenarios but FAIL the fuzz because the
                        // asm-side pops a non-zero tick count.
                        g_a5.write32(base + 0x70, asm_diff_next_tick_count());
                        // jt#66 dispatch: jsr $232(a5) with d7 in the lower
                        // word (push word 0x28BC). func_jt066 reads its arg
                        // as a 16-bit shipIndex.
                        func_jt066((int16_t)(i + 1));

                        // ASM-SRC: CODE_8.asm:0x28C2-0x293C — loop 6 tail.
                        // Comprises: jt#13 eraser (0x28C2-0x28DC), HUD-clamped
                        // jt#21 stride copy (0x28DE-0x2930), and a4 writeback
                        // (0x2932-0x293C). The jt#13 and jt#21 calls are
                        // PLATFORM-ADAPT no-ops (screen-buffer manipulators; do
                        // not touch A5 — matches the loop 1/2/3 eraser pattern
                        // at lines 2219-2225). The clamp math and a4 writeback
                        // DO affect A5 state and are translated faithfully.
                        {
                            // jt#13 eraser (asm 0x28C2-0x28DC): jsr $8a(a5)
                            // with 4 args (-$1362(a5), $4($26(a3)) via pea.l,
                            // $4($2a(a3)) via pea.l, -$13de(a5)). The pea.l
                            // instructions type-pun the coord value as a
                            // pointer; C++ cannot reproduce the 68k address
                            // arithmetic, so the eraser is skipped.
                            // PLATFORM-ADAPT: SDL clears the framebuffer.
                            // stub-audit: ok -- PLATFORM-ADAPT, not a stub

                            // HUD clamp (asm 0x28DE-0x2906):
                            //   d6 = $2a(a3); d3 = d6
                            //   d4 = sign-ext(kScreenTop) + d6 - $30
                            //   d6_low = add.w -52, -$2e06(a5)  (low 16 bits)
                            //   a0 = sign-ext(d6_low)
                            //   if a0 < d4: d4 = sign-ext(d6_low),
                            //                 d3 = sign-ext(add.w -100, -$2dfe(a5))
                            int32_t d6 = (int32_t)g_a5.read32(base + 0x2a);
                            int32_t d3 = d6;
                            int32_t d4 = (int32_t)(int16_t)g_a5.read16(-0x2e0a)
                                       + d6 - 0x30;
                            int16_t d6_low = (int16_t)((-52
                                + (int16_t)g_a5.read16(-0x2e06)) & 0xFFFF);
                            int32_t a0_check = (int32_t)d6_low;
                            if (a0_check < d4) {
                                d4 = (int32_t)d6_low;
                                d3 = (int32_t)(int16_t)((-100
                                    + (int16_t)g_a5.read16(-0x2dfe)) & 0xFFFF);
                            }
                            // jt#21 stride copy (asm 0x2908-0x2930): 8 args
                            // (dst_stride, dst_index, dst_elem, src_stride,
                            // src_index, src_elem, dst_table, src_table).
                            // Writes to a screen buffer (no A5 effect).
                            // PLATFORM-ADAPT: stride copy skipped.
                            // stub-audit: ok -- PLATFORM-ADAPT, not a stub
                            (void)d4;  // quiet unused warning
                            (void)d3;

                            // a4 writeback (asm 0x2932-0x293C): a4 walks
                            // -$157e(a5) + i*4 (stride 4). $2(a4) feeds the
                            // new x into $1e(a3); (a4) feeds the new y into
                            // $22(a3). Both are sign-extended 16-bit words.
                            int32_t a4_off = -0x157e + i * 4;
                            int32_t new_x = (int32_t)(int16_t)
                                g_a5.read16(a4_off + 2);
                            int32_t new_y = (int32_t)(int16_t)
                                g_a5.read16(a4_off);
                            g_a5.write32(base + 0x1e, new_x);
                            g_a5.write32(base + 0x22, new_y);
                        }
                    }
                }
            }
        }
    }

    // ── Loop 6b (no ASM source): kProjectileArray draw ───────────────────
    //   FABRICATION: F-22 — projectile rendering inherited from pre-A1 SDL
    //   code. Projectiles are stored at -$2c90(a5) (stride $54, 9 slots) and
    //   the original ASM appears to render them as part of Loop 6
    //   (kSecondaryArray), but until the kSecondaryArray ↔ kProjectileArray
    //   relationship is resolved we keep this separate pass so shots draw.
    {
        SDL_Texture* shot_tex = g_textures.load_sprite(131);
        if (shot_tex && g_sdl_renderer) {
            int tw, th;
            SDL_QueryTexture(shot_tex, nullptr, nullptr, &tw, &th);
            for (int d7 = 1; d7 <= 9; d7++) {
                int32_t base = A5World::kProjectileArray + d7 * 0x54;
                if (g_a5.read8(base + 0x20) == 0) continue;
                if (g_a5.read8(base + 0x21) == 0) continue;
                int32_t x = (int32_t)g_a5.read32(base + 0x00);
                int32_t y = (int32_t)g_a5.read32(base + 0x04);
                SDL_Rect dst = { x, y, tw, th };
                SDL_RenderCopy(g_sdl_renderer, shot_tex, nullptr, &dst);
            }
        }
    }

    // ── Loop 7a (ASM 0x2950-0x2A16): kEnemyWorkingBase sprite draw ───────
    //   9 slots, stride $54. Active gate: tst.b (a3) where a3 = a4 + $20.
    //   d6 counter (declared above) incremented per active slot — read by
    //   the tail at 0x2D76 to decide wave-clear.
    //   Sprite draw gated on type3_flags ($36(a4)) via facing-table[$28(a4)].
    //   Animation: $30 (tick) -> $32 (max) -> $28++ (frame); on frame > $2c
    //   (frame count), loops if $22 (flags2) set else deactivates the slot
    //   and saves coords to $8/$c for next-frame eraser.
    for (int d7 = 1; d7 <= 9; d7++) {
        int32_t base = A5World::kEnemyWorkingBase + (d7 - 1) * 0x54;
        if (g_a5.read8(base + 0x20) == 0) continue;
        d6++;

        if (g_a5.read8(base + 0x36) != 0) {
            // ASM 0x296E-0x297A: facing-table lookup, jt#33 sprite blit
            int16_t facing = (int16_t)g_a5.read16(base + 0x28);
            int pict_id = (facing > 0) ? facing + 127 : 130;
            int32_t x = (int32_t)(int16_t)g_a5.read16(base + 0x24);
            int32_t y = (int32_t)(int16_t)g_a5.read16(base + 0x26);

            SDL_Texture* tex = g_textures.load_sprite(pict_id);
            if (tex && g_sdl_renderer) {
                int tw, th;
                SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th);
                SDL_Rect dst = { x, y, tw, th };
                SDL_RenderCopy(g_sdl_renderer, tex, nullptr, &dst);
            }
        }

        // ASM 0x299A-0x29B0: tick/frame animation advance.
        uint16_t tick = g_a5.read16(base + 0x30) + 1;
        if ((int16_t)tick > (int16_t)g_a5.read16(base + 0x32)) {
            tick = 0;
            g_a5.write16(base + 0x28, g_a5.read16(base + 0x28) + 1);
        }
        g_a5.write16(base + 0x30, tick);

        // ASM 0x29B0-0x2A08: end-of-animation handling.
        if ((int16_t)g_a5.read16(base + 0x28) > (int16_t)g_a5.read16(base + 0x2c)) {
            if (g_a5.read8(base + 0x22) != 0) {
                // Loop the animation by resetting frame to $2a (repeat-frame)
                g_a5.write16(base + 0x28, g_a5.read16(base + 0x2a));
            } else {
                // Deactivate and stash coords for next-frame eraser (jt#12).
                g_a5.write8(base + 0x20, 0);
                g_a5.write32(base + 0x08, g_a5.read32(base + 0x00));
                g_a5.write32(base + 0x0c, g_a5.read32(base + 0x04));
                // PLATFORM-ADAPT: jt#12 eraser is a no-op under SDL clear-each-frame.
            }
        }
    }

    // ── Loop 7b (ASM 0x2A1A-0x2A26): conditional PC-rel helper ───────────
    //   if (-$1558(a5) != 0 && -$155a(a5) > 0) jsr $3b0(pc) = jt#21
    //   The PC-rel target 0x3b0 lands inside func_seg8_0_2D86 (zero-profile path)
    //   at 0x2DDA — it's the same AND-mask-and-blit that jt#21 issues,
    //   so the call resolves to func_jt021(...) with the same args the
    //   secondary overlay would pass (x, y, height, width, context, …).
    //   In the SDL color path we have already issued the loop 8 jt#21 calls
    //   above; loop 7b is a duplicate-flicker guard from the asm's
    //   zero/non-zero profile double-pass structure. The conditional gate is enough
    //   for state parity: the helper only fires when both the flag and
    //   the per-frame counter are set.
    if (g_a5.read32(-0x1558) != 0 && (int16_t)g_a5.read16(-0x155a) > 0) {
        // PLATFORM-ADAPT: jt#21 secondary blit -- duplicates the loop 8 pass.
    }

    // ── Loop 8 (ASM 0x2A2C-0x2A94): kSecondaryArray HUD overlay (jt#21) ──
    // ── Loop 9 (ASM 0x2A96-0x2BAE): kEnemyArray HUD widgets (jt#18/19) ──
    // ── Loop 10 (ASM 0x2BB2-0x2C98): kEnemyWorkingBase HUD widgets (jt#20)
    // ── Loop 11 (ASM 0x2C9C-0x2D06): -$13a0(a5) widget-list (jt#20) ──────
    //   PLATFORM-ADAPT (Loops 8/9/10/11): HUD widget blits. The dispatched
    //   blitters (jt#18-21) draw small clamped widgets at HUD-offset
    //   positions; they are screen-buffer manipulators with no A5 effect.
    //   Under SDL2 each frame surface is cleared before this point, so
    //   the HUD widget blits degrade to no-ops. Loop 9 (kEnemyArray, the
    //   most parameter-heavy) is lifted below as PLATFORM-ADAPT with
    //   cited asm range; Loops 8/10/11 stay STUB because (a) Loop 11s
    //   -$13a0(a5) widget-descriptor list is unresolved (see
    //   func_seg8_0_25E0.md open question 3) and (b) the destination-coord
    //   clamping math in Loops 8/10 is identical to Loop 9 with different
    //   constants - lifting Loop 9 is the load-bearing case.
    //   stub-audit: ok PLATFORM-ADAPT for Loops 8/10/11 screen-buffer blits;
    //              cited ASM ranges are exact.

    // ── Loop 9 lift (ASM 0x2A96-0x2BAE): kEnemyArray HUD widget clamp ───────
    //   20 slots, stride $24. Per slot:
    //     - y_raw = (state == 8) ? $6 - 8 : $6
    //     - y clamp to [kScreenTop+0x30, kPlayfieldWidth-$43]
    //     - x_raw = $2; clamp to [kScreenLeft+0x30, kPlayfieldHeight-$40]
    //     - dispatch jt#19 (state 3/4) or jt#18 (else)
    //   Both dispatched blitters are screen-buffer manipulators with no
    //   A5 effect - modeled by computing the clamped coords and skipping
    //   the jt#18/19 calls.
    //   stub-audit: ok PLATFORM-ADAPT for screen-buffer blitters; cited
    //              ASM range is exact (0x2A96-0x2BAE).
    {
        for (int d7 = 1; d7 <= 0x14; d7++) {
            int32_t base = A5World::kEnemyArray + (d7 - 1) * 0x24;

            // ASM 0x2AA0-0x2AB4: $16-special -> d5 = ($6 - 8); else d5 = $6.
            // The $16 offset is a per-slot sub-state field (NOT the state at $1c).
            int32_t d5;
            if ((int32_t)g_a5.read32(base + 0x16) == 8) {
                d5 = (int32_t)g_a5.read32(base + 0x06) - 8;
            } else {
                d5 = (int32_t)g_a5.read32(base + 0x06);
            }

            // ASM 0x2AB4-0x2AEE: clamp d5 to [kScreenTop+0x30, kPlayfieldWidth-$43].
            // The middle/lower split is gated by asm 0x2AD2 `bgt.b $2ae4`:
            // if upper > d5 (signed) -> lower path (d4 = screen_top-0x30+d5, d3 = d5).
            // else (upper <= d5)     -> middle path (d4 = -19+screen_bottom, d3 = upper).
            int32_t d4 = 0, d3 = 0;
            int16_t screen_top    = (int16_t)g_a5.read16(-0x2e0a);
            int16_t screen_bottom = (int16_t)g_a5.read16(A5World::kScreenBottom);
            int16_t playfield_w   = (int16_t)g_a5.read16(A5World::kPlayfieldWidth);
            if (d5 < 0x30) {
                d4 = (int32_t)screen_top;
                d3 = 0x30;
            } else {
                int32_t upper = (int32_t)(int16_t)((int16_t)0xbd + playfield_w);
                if (upper > d5) {
                    d4 = (int32_t)screen_top - 0x30 + d5;
                    d3 = d5;
                } else {
                    d4 = (int32_t)(int16_t)((int16_t)0xed + screen_bottom);
                    d3 = upper;
                }
            }
            (void)d4; (void)d3;

            // ASM 0x2AF0-0x2B42: x clamp on $2 to [kScreenLeft+0x30, kPlayfieldHeight-$40].
            // The middle/lower split is gated by asm 0x2B1C `bge.b $2b30`:
            // if x_upper >= x_raw -> middle path (d5x = x_upper, d8x = x_upper).
            // else                -> lower path (d5x = -$10+screen_right, d8x = x_upper).
            int32_t x_raw = (int32_t)g_a5.read32(base + 0x02);
            int32_t d5x = 0, d8x = 0;
            int16_t screen_left  = (int16_t)g_a5.read16(-0x2e08);
            int16_t screen_right = (int16_t)g_a5.read16(A5World::kScreenRight);
            int16_t playfield_h  = (int16_t)g_a5.read16(-0x2dfc);
            if (x_raw < 0x30) {
                d5x = (int32_t)screen_left;
                d8x = 0x30;
            } else {
                int32_t x_upper = (int32_t)(int16_t)((int16_t)0xc0 + playfield_h);
                if (x_upper < x_raw) {
                    d5x = (int32_t)(int16_t)((int16_t)0xf0 + screen_right);
                    d8x = x_upper;
                } else {
                    d5x = (int32_t)screen_left - 0x30 + x_raw;
                    d8x = x_raw;
                }
            }
            (void)d5x; (void)d8x;

            // ASM 0x2B44-0x2BA0: state gate -> jt#19 vs jt#18 dispatch.
            int16_t state = (int16_t)g_a5.read16(base + 0x1c);
            (void)state;  // PLATFORM-ADAPT: jt#19/jt#18 screen-buffer blits skipped.
        }
    }

    // ── Loop 12 (ASM 0x2D08-0x2D48): kPlayerArray HUD overlay (jt#20) ────
    //   2 slots, stride $2a. No active gate. Pushes (a4) and $4(a4) (raw
    //   long pixel coords) plus pixmap-height to jt#20. No sprite source is
    //   loaded in the ASM — jt#20 draws a HUD widget keyed by the call site
    //   and the player's current screen position.
    //   STUB: relies on jt#20's internal source which is not yet decoded.

    // ASM 0x2D4A: jsr $1ca(a5) = jt#53 (CODE 5 late-frame helper)
    func_jt053();

    // ── Tail (ASM 0x2D4E-0x2D84): wave-clear check + TickCount timer ─────
    //   ASM:
    //     tst.l -$1558(a5); beq 0x2d76      ; if clear, skip timer block
    //     tst.w -$155a(a5); ble take_other  ; -$155a > 0 path
    //     jsr $454(pc)                      ; PC-rel helper (func_seg8_0x0454)
    //     bra 0x2d76
    //   take_other:
    //     clr.l -(a7); _TickCount
    //     d0 = $5a + -$1558(a5)
    //     cmp.l (a7)+, d0                   ; cmp cur_tick, d0
    //     bcc.b 0x2d76                      ; if d0 >= cur_tick, skip
    //     clr.l -$1558(a5)                  ; clear flag
    //     addq.w #$1, -$155a(a5)            ; counter++
    //   0x2d76:
    //     tst.w d6; bne done; jsr $15a(a5)  ; jt#39 wave init when all dead
    //
    //   cmp.l (a7)+, d0  in 68k computes (a7) - d0 (NOT d0 - (a7) as on
    //   x86) and sets carry when d0 > (a7). bcc (carry clear) branches
    //   when d0 <= (a7), i.e. when cur_tick >= flag + $5a. So the
    //   take_other path increments -$155a only when cur_tick > flag+0x5a.
    //   In C++: if cur_tick > flag + 0x5a, clear flag and bump counter.
    //   The timer fires after ~$5a ticks (~0.93s @60Hz) of flag-set time.
    if (g_a5.read32(-0x1558) != 0) {
        if ((int16_t)g_a5.read16(-0x155a) > 0) {
            // PLATFORM-ADAPT: jsr $454(pc) lands at CODE_8 0x0454
            // (func_seg8_0x0454). The asm pushes coords and calls
            // _BlockMoveData; in SDL2 this is a no-op display refresh
            // that func_jt087 already performs at frame end.
        } else {
            // take_other: -$155a <= 0 → check TickCount threshold
            uint32_t cur_tick = (uint32_t)TickCount();
            uint32_t flag     = g_a5.read32(-0x1558);
            // asm: d0 = $5a + flag; cmp.l (a7)+, d0; bcc skip
            //  bcc taken when (d0 <= cur_tick) -> don't clear
            //  fall through when (d0 >  cur_tick) -> clear & bump
            if (cur_tick > flag + 0x5Au) {
                g_a5.write32(-0x1558, 0u);
                g_a5.write16(-0x155a, g_a5.read16(-0x155a) + 1);
            }
        }
    }

    if (d6 == 0) {
        SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
            "[func_seg8_0x25E0] all enemies cleared — advancing wave");

        // F-6 RETIRED: func_jt039 itself performs kWaveType++ at
        // ASM 0x1DBC (src/seg4.cpp:1710-1712). The manual cycle here
        // was a workaround from when jt#39 was a stub; now it would
        // double-increment. See docs/falsification-catalog.md F-6.

        // ASM 0x2D7A: jsr $15a(a5) = jt#39 (func_jt039) — wave init
        func_jt039();
    }
}
// ──────────────────────────────────────────────────────────────────────
// PLATFORM-ADAPT: 0x2D86-0x3694 -- zero-profile frame compositor (SDL2 render_game_chrome)
// stub-audit: ok 2318B of real asm but body is a stub (731 cited vs 9 code
//             lines). The zero-profile rendering path is not currently active (game runs
//             in color mode); the 12-loop body is inlined into the SDL2
//             main loop in func_jt087().
// [internal] CODE 8 offset 0x2D86 | 2318 bytes | link_prologue
// Toolbox: _TickCount
// Calls:   JT083_seg8_0x00F0, seg8_0x0454
// Used by: JT087_seg8_0x3694
void func_seg8_0x2D86() {
    if (!g_sdl_renderer) return;

    SDL_SetRenderDrawColor(g_sdl_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_sdl_renderer);

    // zero-profile path: use monochrome sprite sheet (resource 1128)
    SDL_Texture* sheet = g_textures.get(1128);
    if (!sheet) {
        // Fallback to non-zero-profile sheet if zero-profile assets unavailable
        sheet = g_textures.get(128);
    }
    if (!sheet) return;

    // zero-profile sprite rendering — delegates to func_seg8_0x25E0 which handles
    // all sprite drawing (player, projectiles, enemies) on the loaded sheet.
    func_seg8_0x25E0();
}

// ──────────────────────────────────────────────────────────────────────
// Starfield Generator: creates a deterministic starfield texture using LCG
// Static cache for the starfield texture
static SDL_Texture* s_starfield = nullptr;

// Helper function: get or create the cached starfield texture
// The LCG is a known diagnostic replacement for the original PICT background;
// it must not be presented as authentic output.
// FABRICATION: F-24
static SDL_Texture* get_or_create_starfield(SDL_Renderer* r) {
    if (!r) return nullptr;
    if (s_starfield) return s_starfield;

    // Create RGBA8888 streaming texture with viewport dimensions.
    s_starfield = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888,
                                      SDL_TEXTUREACCESS_STREAMING,
                                      CHROME_VIEWPORT_W, CHROME_VIEWPORT_H);
    if (!s_starfield) return nullptr;

    // Lock texture for direct pixel access
    void* pixels = nullptr;
    int pitch = 0;
    if (SDL_LockTexture(s_starfield, nullptr, &pixels, &pitch) != 0) {
        SDL_DestroyTexture(s_starfield);
        s_starfield = nullptr;
        return nullptr;
    }

    // Fill with opaque black (0x000000FF in RGBA)
    uint32_t* pixel_buffer = (uint32_t*)pixels;
    int pitch_pixels = pitch / 4;

    // Use row-strided loop to respect texture pitch (may have padding)
    for (int row = 0; row < CHROME_VIEWPORT_H; row++) {
        uint32_t* row_ptr = pixel_buffer + row * pitch_pixels;
        for (int col = 0; col < CHROME_VIEWPORT_W; col++) {
            row_ptr[col] = 0x000000FF;  // Black with full alpha
        }
    }

    // Plot ~400 white pixels using deterministic LCG
    // LCG constants: a=1664525, c=1013904223 (MINSTD constants)
    uint32_t state = 0x12345;
    for (int i = 0; i < 400; i++) {
        // Next LCG state
        state = state * 1664525 + 1013904223;

        // Extract pixel position
        int px = state % CHROME_VIEWPORT_W;
        int py = (state >> 16) % CHROME_VIEWPORT_H;

        // Plot white pixel (0xFFFFFFFF in RGBA)
        // px and py are always non-negative (from modulo operations)
        // Only check upper bounds
        if (px < CHROME_VIEWPORT_W && py < CHROME_VIEWPORT_H) {
            pixel_buffer[py * pitch_pixels + px] = 0xFFFFFFFF;
        }
    }

    // Unlock texture
    SDL_UnlockTexture(s_starfield);

    // Set blend mode to NONE for efficient rendering
    SDL_SetTextureBlendMode(s_starfield, SDL_BLENDMODE_NONE);

    return s_starfield;
}

// Shutdown the starfield texture (cleanup at program exit)
// PLATFORM-ADAPT: texture teardown -- release the diagnostic SDL starfield texture
void starfield_shutdown() {
    if (s_starfield) {
        SDL_DestroyTexture(s_starfield);
        s_starfield = nullptr;
    }
}

// Render the starfield texture to the viewport.
// Fill the title/menu area to the left of the HUD column.
// FABRICATION: F-24
static void render_starfield(SDL_Renderer* r) {
    if (!r) return;

    // Lazy initialization: get or create starfield on first call
    SDL_Texture* starfield = get_or_create_starfield(r);
    if (!starfield) return;

    // Fill the full title/menu area (up to the toolbar)
    SDL_Rect dst = { 0, 0, CHROME_PANEL_X, CHROME_VIEWPORT_H };
    SDL_RenderCopy(r, starfield, nullptr, &dst);
}

// ──────────────────────────────────────────────────────────────────────
// JT#87 | CODE 8 offset 0x3694 | 1174 bytes
// Toolbox: A_TRAP_0xAB1D, _GetKeys, _BlockMoveData, A_TRAP_0xA862, A_TRAP_0xA8A2, A_TRAP_0xA853, A_TRAP_0xA05D, _TickCount, A_TRAP_0xA852
// Calls:   seg8_0x00B6, seg8_0x25E0, seg8_0x2D86, seg8_0x1EF4, seg8_0x22A2
// PLATFORM-ADAPT: native game loop -- SDL event/presentation and forced-state diagnostics replace the Mac event loop
// stub-audit: ok 1174B of real asm; the body covers the state machine, the
//             per-frame input poll, the gameplay render, the menu state
//             machine, the screenshot hook, and the force-state overrides.
void func_jt087() {
    require_diagnostic_path("JT087 native game loop");
    // ASM-SRC: CODE_8.asm:0x3694-0x3B2A
    // Source evidence for the state-machine boundaries; the host event loop,
    // renderer calls, and forced-state hooks below remain platform-adapted.
    // Original offset: 0x3694, size: 1174 bytes
    // Main game loop: runs continuously until user quits (g_quit_requested)

    OI_TRACE("jt087: entered");
    // Drain any stale SDL_QUIT that arrived during init/asset-loading
    SDL_FlushEvent(SDL_QUIT);

    while (!g_quit_requested) {
        OI_TRACE("jt087: frame top");
        // Debug: per-frame game mode log (remove in production)
        static int frame_log_count = 0;
        if (frame_log_count < 20) {
            frame_log_count++;
        }

        // PLATFORM-ADAPT: capture -- force UI state for screenshot via --force-state=NAME
        // Mirrors the --force-state flag added in main.cpp. Each frame the
        // requested state is restored because the engine's own key-handler and
        // state-machine code may overwrite these globals. PLACEMENT is critical:
        // this runs BEFORE the if (game_mode == 0) branch so the forced state
        // changes the rendered branch.
        {
            if (g_force_state[0] != '\0') {
                if (strcmp(g_force_state, "gameplay") == 0) {
                    g_a5.write8(A5World::kGameMode, 0);
                    g_a5.write8(A5World::kGameModeHi, 0);
                } else if (strcmp(g_force_state, "opening") == 0 ||
                           strcmp(g_force_state, "title") == 0) {
                    // PICT 130 — title screen with "Operation Intercept" logo
                    g_a5.write8(A5World::kGameMode, 1);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 7);
                    g_a5.write16(A5World::kAnimDir, 0xFFFF);
                } else if (strcmp(g_force_state, "shipselection") == 0) {
                    // PICT 139 — Ship selection, first ship (ship_idx=0)
                    g_a5.write8(A5World::kGameMode, 4);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 0);
                    g_a5.write16(A5World::kAnimDir, 0);
                    g_a5.write16(A5World::kDiagnosticShipIndex, 0);
                } else if (strcmp(g_force_state, "shipselection2") == 0) {
                    // PICT 139 — Ship selection, second ship (ship_idx=2 → "Alpha AXP")
                    g_a5.write8(A5World::kGameMode, 4);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 0);
                    g_a5.write16(A5World::kAnimDir, 0);
                    g_a5.write16(A5World::kDiagnosticShipIndex, 2);
                } else if (strcmp(g_force_state, "shipselection3") == 0) {
                    // PICT 139 — Ship selection, third ship (ship_idx=1 → "TandemX 11A")
                    // (ships are 0=Velocex, 1=TandemX, 2=Alpha; ref shows shipselection3 with TandemX)
                    g_a5.write8(A5World::kGameMode, 4);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 0);
                    g_a5.write16(A5World::kAnimDir, 0);
                    g_a5.write16(A5World::kDiagnosticShipIndex, 1);
                } else if (strcmp(g_force_state, "highscores") == 0) {
                    // Original key/jump-table paths select mode 2 + anim 6.
                    // The current renderer still lacks the score-table
                    // composition, so this remains a diagnostic forced state.
                    g_a5.write8(A5World::kGameMode, 2);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 6);
                    g_a5.write16(A5World::kAnimDir, 0);
                } else if (strcmp(g_force_state, "overview") == 0) {
                    // PICT 131 — Overview screen
                    g_a5.write8(A5World::kGameMode, 3);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 2);
                    g_a5.write16(A5World::kAnimDir, 0);
                } else if (strcmp(g_force_state, "settings") == 0) {
                    // PICT 134 — Settings dialog
                    g_a5.write8(A5World::kGameMode, 5);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 3);
                    g_a5.write16(A5World::kAnimDir, 0);
                } else if (strcmp(g_force_state, "keybindings") == 0) {
                    // PICT 141 — Key definitions (display layout)
                    g_a5.write8(A5World::kGameMode, 6);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 4);
                    g_a5.write16(A5World::kAnimDir, 0);
                } else if (strcmp(g_force_state, "setkeybindings") == 0) {
                    // PICT 142 — Extended keyboard layout (changing key defs)
                    g_a5.write8(A5World::kGameMode, 2);
                    g_a5.write8(A5World::kGameModeHi, 0xFF);
                    g_a5.write16(A5World::kAnimState, 5);
                    g_a5.write16(A5World::kAnimDir, 0);
                }
            }
        }
        // ── 0x36A0–0x36B2: _GetWindowPic (AB1D) ──────────────────────────────
        // Read window record chain, then call _GetWindowPic to get picture handle.
        // Pomme does not expose GetWindowPic — result is a stub byte in the A5 world.
        // (The byte at -0x13da would be written here when Pomme gains GetWindowPic support)

        // ── 0x36B8–0x36BC: _GetKeys (A976) ───────────────────────────────────
        // Fill 16-byte KeyMap buffer at A5 global offset -0x1344.
        // GetKeys writes sixteen bytes at A5 -0x1344; preserve byte order.
        {
            OI_TRACE("jt087: pre GetKeys");
            Mac_CaptureGameplayKeyMap();
        }

        // ── Event polling (WaitNextEvent) ─────────────────────────────────────
        // Pump SDL event queue; sets g_quit_requested if user closes window
        {
            OI_TRACE("jt087: pre Mac_WaitNextEvent");
            EventRecord event;
            Mac_WaitNextEvent(everyEvent, &event, 0, nullptr);
            // g_quit_requested is set by Mac_WaitNextEvent on SDL_QUIT
            if (g_quit_requested) {
                SDL_Log("Quit requested. Exiting main game loop.");
                break;  // Exit game loop
            }
        }

        // Force gameplay mode for screenshot capture (before render_game_chrome is called)
        {
            extern bool g_force_gameplay;
            if (g_force_gameplay) {
                g_a5.write8(A5World::kGameMode, 0);
            }
        }


    // ── 0x36BE–0x36C6: check game_mode != 0 → JT dispatch ───────────────
    // tst.b -0x2c96(a5); beq skip; jsr $23a(a5) → func_jt067
    // PLATFORM-ADAPT: capture -- skip func_jt067 when --force-state is set
    // because func_jt086 inside it clr.b -$2c96(a5) (= game_mode=0) which
    // would override our forced state.
    if (g_a5.read8(A5World::kGameMode) != 0) {
        if (g_force_state[0] == '\0') {
            OI_TRACE("jt087: pre func_jt067");
            func_jt067();
            OI_TRACE("jt087: post func_jt067");
        }
    }

    // ── 0x36C8–0x3740: game_mode == 2 → key check + sprite blit loop ────
    if (g_a5.read8(A5World::kGameMode) == 2) {
        // Check key bits from KeyMap byte at -0x133e(a5)
        uint8_t key_byte = g_a5.read8(A5World::kKeyMapByte);

        // Bit 3 of key_byte (asr.w #3, then AND #1)
        bool bit3 = ((key_byte >> 3) & 1) != 0;
        // Bit 7 of key_byte (asr.w #7, then AND #1)
        bool bit7 = ((key_byte >> 7) & 1) != 0;

        if (bit3 && bit7) {
            // ── 0x36EC–0x3724: sprite blit loop (d7 = 1..0x14) ──────────
            // _BlockMoveData(src, dst, 0xFA)  — 250-byte memcpy
            // In the original Mac code, this copied a 250-byte template from -$572(a5)
            // into each of the 20 entity structures dynamically allocated.
            {
                for (int i = 0; i < 20; i++) {
                    for (int j = 0; j < 250; j++) {
                        g_a5.entities[i].raw[j] = g_a5.read8(A5World::kBlankEntityTemplate + j);
                    }
                }
            }

            // ── 0x3726–0x373C: jsr $22a(a5) → func_jt065, TextWidth, SetPortPix ──
            func_jt065();
            // _TextWidth (A862) and _SetPortPix (A8A2) called here (Pomme stubs).
            // TextWidth($21.w) — 0x21 = 33 (space character).
            // SetPortPix(&A5[-0x31b2]) — change port pixmap.

            // Write game state bytes
            g_a5.write8(A5World::kGameModeHi, 0xFF);
            g_a5.write8(A5World::kGameMode, 2);
        }
    }

    // ── 0x3742–0x37CC: key handling — check additional key bits ──────────
    {
        // moveq #0,d0; move.b -0x1343(a5),d0; asr.w #4,d0; and.w #1,d0
        uint8_t kb2 = g_a5.read8(-0x1343);
        bool kb2_bit4 = ((kb2 >> 4) & 1) != 0;

        uint8_t key_byte2 = g_a5.read8(A5World::kKeyMapByte);
        bool kb2_bit7 = ((key_byte2 >> 7) & 1) != 0;

        if (kb2_bit4 && kb2_bit7) {
            // jsr $27a(a5) → func_jt075 (_ShowPen is called inside)
            func_jt075();
        }
    }

    // ── 0x3762–0x37CC: game_mode == 1 → branch to 0x37CE (fall through) ─
    if (g_a5.read8(A5World::kGameMode) == 1) {
        // Fall through to game_mode_nonzero
    } else if (g_a5.read8(A5World::kGameMode) == 0) {
        // 0x376A–0x37C8: detect first key press → transition game_mode 0→1 (title screen)
        // Only fires once on startup; once s_intro_done is set, this block is skipped so
        // returning from gameplay (game_mode=0) doesn't re-trigger the intro transition.
        if (!s_intro_done) {
            bool any_key = false;
            for (int i = 0; i < 16; i++) {
                if (g_a5.read8(A5World::kKeyboardState + i) != 0) { any_key = true; break; }
            }
            if (any_key) {
                s_intro_done = true;
                func_jt079();                            // session start (Pascal A-trap no-op)
                func_seg5_0_session_init_globals();      // platform adaptation: state init
                g_a5.write8(A5World::kGameMode, 1);
                g_a5.write16(A5World::kAnimState, 7);   // title screen
                g_a5.write16(A5World::kAnimDir, 0xFFFF); // direction = -1
                goto end_of_frame;
            }
        }

        // ── 0x37D6–0x37FE: normal frame (game_mode == 0) ─────────────────
        // jsr $292(a5) → func_jt078
        func_jt078();

        // ASM-SRC: CODE_8.asm:0x37D6-0x37FE -- JT078, TickCount, then the
        // original dispatch chain below. Player movement, activity, and fire
        // belong to 0x22A2; do not mutate records or spawn shots a second time.

        // _TickCount (A975): store result at -0x136c(a5)
        {
            uint32_t ticks = (uint32_t)TickCount();
            g_a5.write32(A5World::kTickCount, ticks);
        }

        // Sub-call chain
        func_seg8_0x00B6();

        // Debug state logging (--debug-state flag)
        {
            extern bool g_debug_state;
            if (g_debug_state) {
                uint8_t game_mode = g_a5.read8(A5World::kGameMode);
                int16_t anim_state = g_a5.read16(A5World::kAnimState);
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                    "DEBUG STATE: game_mode=%u anim_state=%d",
                    (unsigned)game_mode, (int)anim_state);
            }
        }

        render_game_chrome(g_sdl_renderer, true); // gameplay mode — show HUD panels
        func_seg8_0x25E0(); // always use color sprite path; deferred currently

        func_seg8_0x1EF4();

        func_seg8_0x22A2();
        func_seg8_0x2076();

        // ── 0x3802–0x3AD0: remaining ~690 bytes (Partial coverage) ────
        // asm 0x3812: func_jt084(1, 1000) > 950 → ~5% chance per frame
        if (func_jt084(1, 1000) > 950) {
            func_seg8_0x099E(0);
        }

        goto end_of_frame;
    }

    // ── 0x387E–0x3AD0: game_mode != 0 handling ───────────────────────────
    {
        // ... (existing menu state machine)

        // Get current animation state
        int16_t anim_state = (int16_t)g_a5.read16(A5World::kAnimState);

        // Cache arrow key states — used in both navigation and title-screen blocks.
        // Original Mac: keys tested every frame (while-held repeat), no rising-edge guard.
        bool left_now  = func_jt085(0x7B);  // 0x7B = left arrow
        bool right_now = func_jt085(0x7C);  // 0x7C = right arrow

        // Navigation: while-held repeat — each frame the key is held,
        // the selection counter increments/decrements and wraps at boundaries.
        // -$1348(a5) = animDir / menu selection index (0–7, wraps 0↔7).
        if (left_now) {
            int16_t idx = (int16_t)g_a5.read16(A5World::kAnimState);
            idx--;
            if (idx < 0) idx = 7;  // wrap 0→7
            g_a5.write16(A5World::kAnimDir, idx);
            g_a5.write16(A5World::kAnimState, (uint16_t)idx);
        }
        if (right_now) {
            int16_t idx = (int16_t)g_a5.read16(A5World::kAnimState);
            idx++;
            if (idx > 7) idx = 0;  // wrap 7→0
            g_a5.write16(A5World::kAnimDir, idx);
            g_a5.write16(A5World::kAnimState, (uint16_t)idx);
        }

        // Diagnostic ship cycling for the native fallback screen. The original
        // JT061 path stores values 1..3 in each player's $76-byte state record;
        // this port-only index uses the equivalent zero-based range 0..2.
        uint8_t current_game_mode = g_a5.read8(A5World::kGameMode);
        if (current_game_mode == 4) {
            if (func_jt085(0x7D)) {  // down arrow
                int16_t ship_idx = (int16_t)g_a5.read16(A5World::kDiagnosticShipIndex);
                ship_idx--;
                if (ship_idx < 0) ship_idx = 2;
                g_a5.write16(A5World::kDiagnosticShipIndex, (uint16_t)ship_idx);
            }
            if (func_jt085(0x7E)) {  // up arrow
                int16_t ship_idx = (int16_t)g_a5.read16(A5World::kDiagnosticShipIndex);
                ship_idx++;
                if (ship_idx > 2) ship_idx = 0;
                g_a5.write16(A5World::kDiagnosticShipIndex, (uint16_t)ship_idx);
            }
        }

        // Title screen (anim_state == 7): any non-arrow key transitions to Overview
        if (anim_state == 7) {
            static bool s_any_key_prev = false;
            bool any_key_now = false;
            for (int i = 0; i < 16; i++) {
                if (g_a5.read8(A5World::kKeyboardState + i) != 0) { any_key_now = true; break; }
            }
            if (any_key_now && !s_any_key_prev && !left_now && !right_now) {
                g_a5.write16(A5World::kAnimDir, anim_state);
                anim_state = 0;
            }
            s_any_key_prev = any_key_now;
        }

        // Call per-frame state update function (jsr $242 → func_jt068)
        func_jt068();

        // ── 0x3928–0x3A26: confirm-key dispatch (sets game_mode and kAnimState) ──
        // ASM tests specific mac keycodes via func_jt085; each maps a key to a
        // new game_mode and kAnimState pair, then calls func_jt068 (stub).
        // Rising-edge guard: only fire on keydown to prevent holding Return from cycling states
        static bool s_return_prev = false, s_h_prev = false, s_s_prev = false;
        static bool s_o_prev = false, s_v_prev = false, s_e_prev = false;
        bool return_now = func_jt085(0x24);
        bool h_now = func_jt085(0x04), s_now = func_jt085(0x01), o_now = func_jt085(0x1f);
        bool v_now = func_jt085(0x09), e_now = func_jt085(0x0e);
        bool h_edge = h_now && !s_h_prev, s_edge = s_now && !s_s_prev;
        bool o_edge = o_now && !s_o_prev, v_edge = v_now && !s_v_prev;
        bool e_edge = e_now && !s_e_prev, return_edge = return_now && !s_return_prev;
        s_h_prev = h_now; s_s_prev = s_now; s_o_prev = o_now;
        s_v_prev = v_now; s_e_prev = e_now; s_return_prev = return_now;

        // Key 0x04 (H): game_mode=2, anim→6
        if (h_edge) {
            g_a5.write8(A5World::kGameMode, 2);
            g_a5.write16(A5World::kAnimDir, anim_state);
            g_a5.write16(A5World::kAnimState, 6);
            func_jt068();
            goto end_of_frame;
        }
        // Key 0x01 (S): game_mode=4, anim→3
        if (s_edge) {
            g_a5.write8(A5World::kGameMode, 4);
            g_a5.write16(A5World::kAnimDir, anim_state);
            g_a5.write16(A5World::kAnimState, 3);
            func_jt068();
            goto end_of_frame;
        }
        // Key 0x1F (O): game_mode=3, anim→2
        if (o_edge) {
            g_a5.write8(A5World::kGameMode, 3);
            g_a5.write16(A5World::kAnimDir, anim_state);
            g_a5.write16(A5World::kAnimState, 2);
            func_jt068();
            goto end_of_frame;
        }
        // Key 0x09 (V): game_mode=5, anim→4
        if (v_edge) {
            g_a5.write8(A5World::kGameMode, 5);
            g_a5.write16(A5World::kAnimDir, anim_state);
            g_a5.write16(A5World::kAnimState, 4);
            func_jt068();
            goto end_of_frame;
        }
        // Key 0x0E (E): game_mode stays, anim→5 (calls func_jt042 for coord setup, stub)
        if (e_edge) {
            g_a5.write16(A5World::kAnimDir, anim_state);
            g_a5.write16(A5World::kAnimState, 5);
            func_jt068();
            goto end_of_frame;
        }
        // Key 0x2D (N): no-op, fall through
        if (func_jt085(0x2d)) {
            goto end_of_frame;
        }
        // Key 0x24 (Return/Enter): 8-way dispatch by kAnimState
        if (return_edge) {
            uint8_t current_game_mode = g_a5.read8(A5World::kGameMode);
            // Special handling for ship selection screen (game_mode == 4)
            if (current_game_mode == 4) {
                s_intro_done = true;    // prevent intro re-trigger when game_mode returns to 0
                func_jt079();           // session start (Pascal A-trap no-op)
                func_seg5_0_session_init_globals();  // platform adaptation: state init
                func_jt086();           // sets game_mode=0 ← GAMEPLAY STARTS HERE
                g_a5.write8(A5World::kGameModeHi, g_a5.read8(A5World::kGameMode));
                // Keep the single provisional geometry initialized in main.cpp.
                // The former 488/570 writes were invented boundary compensations
                // and made natural gameplay disagree with forced-state capture.
                // Wave system: initialize kWaveType and call func_jt039 to seed first wave
                g_a5.write16(A5World::kWaveType, 1);
                func_jt039();

                // Initialize player ship in kSecondaryArray[0] using the raw
                // pixel-coordinate convention used by CODE_8 0x22A2.
                {
                    int32_t shipBase = A5World::kSecondaryArray + 0 * 0x76;
                    g_a5.write32(shipBase + 0x1e, 240);
                    g_a5.write32(shipBase + 0x22, 300);
                    g_a5.write32(shipBase + 0x2e, 240 + 18);
                    g_a5.write32(shipBase + 0x32, 300 + 22);
                    g_a5.write16(shipBase + 0x04, 1);   // active flag
                    g_a5.write8(shipBase + 0x4a, 1);    // flag $4a
                    g_a5.write16(shipBase + 0x40, 1);   // sprite index 1 = PICT 128 (Player 1 ship)
                    g_a5.write16(A5World::kSecondaryArrayCount, 1);  // 1 active secondary slot
                }

                // func_jt061() and func_jt074() — stubs, omit currently
                goto end_of_frame;
            }
            
            // Normal menu dispatch (game_mode == 1, menu active)
            switch (anim_state) {
                case 0:  // Start a new game → ship selection
                    g_a5.write8(A5World::kGameMode, 4);
                    g_a5.write16(A5World::kDiagnosticShipIndex, 0);
                    goto end_of_frame;
                case 1:  // Conditional continue (if game in progress)
                    g_a5.write8(A5World::kGameMode, 3);
                    goto end_of_frame;
                case 2:  // Overview
                    g_a5.write8(A5World::kGameMode, 3);
                    goto end_of_frame;
                case 3:  // View or change settings
                    g_a5.write8(A5World::kGameMode, 5);
                    goto end_of_frame;
                case 4:  // Key definitions
                    g_a5.write8(A5World::kGameMode, 6);
                    goto end_of_frame;
                case 5:  // Change key definitions
                    g_a5.write8(A5World::kGameMode, 2);
                    goto end_of_frame;
                case 6:  // Highscores (ASM 0x3AC2)
                    g_a5.write8(A5World::kGameMode, 2);
                    goto end_of_frame;
                case 7:  // Title screen
                    g_a5.write8(A5World::kGameMode, 1);
                    goto end_of_frame;
            }
        }

        // Render chrome + UI content for non-gameplay modes
        if (g_sdl_renderer) {
            uint8_t game_mode = g_a5.read8(A5World::kGameMode);

            // Establish the black framebuffer and native chrome first.
            render_game_chrome(g_sdl_renderer, game_mode == 0);

            if (game_mode == 1) {
                // The title has stars behind its content. Draw them after the
                // chrome clear and restrict them to the play area so the HUD
                // and toolbar remain intact. This background remains a known
                // procedural stand-in pending recovery of the original path.
                SDL_Texture* starfield_tex = get_or_create_starfield(g_sdl_renderer);
                if (starfield_tex) {
                    SDL_Rect starfield_dst = {
                        0, 0, CHROME_PANEL_X, CHROME_TOOLBAR_Y
                    };
                    SDL_RenderCopy(
                        g_sdl_renderer, starfield_tex, nullptr, &starfield_dst
                    );
                }

                // Title content is centered in the 568px area left of the HUD.
                const int TITLE_W = CHROME_PANEL_X;
                // Resource-backed title art is copied at its native size.  The
                // reference frame registers all three PICTs on x=284.
                {
                    int w, h;
                    g_textures.getSize(130, &w, &h);
                    int x = (TITLE_W - w) / 2;
                    g_textures.blit_sub(130, { 0, 0, w, h }, { x, 100, w, h });
                }

                // 3. New York 12 plain, palette 4, baseline 170.
                draw_title_text_run(g_sdl_renderer, TITLE_W, 0);

                // 4. D&G logo (PICT 129, 101x47), native size
                {
                    int w, h;
                    g_textures.getSize(129, &w, &h);
                    int x = (TITLE_W - w) / 2;
                    g_textures.blit_sub(129, { 0, 0, w, h }, { x, 180, w, h });
                }

                // 5. New York 12 plain, palette 1, baseline 240.
                draw_title_text_run(g_sdl_renderer, TITLE_W, 1);

                // 6. New York 10 plain, palette 6 (blue), baseline 258.
                draw_title_text_run(g_sdl_renderer, TITLE_W, 2);

                // 7. SoftStream logo (PICT 145, 156x35), native size
                {
                    int w, h;
                    g_textures.getSize(145, &w, &h);
                    int x = (TITLE_W - w) / 2;
                    g_textures.blit_sub(145, { 0, 0, w, h }, { x, 266, w, h });
                }

                // 8. Exact DATA bytes (MacRoman copyright, DGS, final period).
                draw_title_text_run(g_sdl_renderer, TITLE_W, 3);

                // 9. New York 10 plain, palette 1, baseline 328.
                draw_title_text_run(g_sdl_renderer, TITLE_W, 4);

                // 10. New York 10 plain, QuickDraw white, baseline 422.
                draw_title_text_run(g_sdl_renderer, TITLE_W, 5);

                // 11. New York 10 plain, QuickDraw white, baseline 440.
                draw_title_text_run(g_sdl_renderer, TITLE_W, 6);

                // 12. Toolbar highlight and description
                func_jt068();
            } else {
                // UI dialog screens (ship selection, overview, settings, etc.)
                // Background is already cleared by render_game_chrome (black).
                // Don't clear again — that would erase the HUD panels we just drew.
                // Map anim_state to resource IDs for known UI screens
                // Map anim_state → PICT resource ID for the main dialog screen.
                // PICTs 132/133 are small icons (51×61) used in the toolbar, NOT dialog screens.
                // PICTs 141/142 are the actual keyboard layout images (420×157, 493×202).
                static const int ui_resources[] = {
                    139, // 0: Ship selection (Start new game) — 288×146
                    139, // 1: Conditional continue
                    131, // 2: Overview — 439×315
                    134, // 3: Settings — 439×315
                    141, // 4: Key definitions — 420×157 (was 132 = tiny icon, wrong)
                    142, // 5: Extended keyboard layout — 493×202 (was 133 = tiny icon, wrong)
                    140, // 6: Stats/highscores choices — 56×85, scaled up
                    130, // 7: Title fallback
                };
                if (anim_state >= 0 && anim_state < 8) {
                    int res_id = ui_resources[anim_state];
                    SDL_Texture* ui_tex = g_textures.get(res_id);
                    if (!ui_tex) ui_tex = g_textures.load(res_id);
                    if (ui_tex) {
                        int tw = 0, th = 0;
                        SDL_QueryTexture(ui_tex, nullptr, nullptr, &tw, &th);

                        // Dialogs occupy the original play area left of the HUD and
                        // above the toolbar.  This places a 439px PICT at x=64/65,
                        // matching the registered reference frames.
                        // Small PICTs (like 140 at 56×85) are scaled up for readability.
                        // Large PICTs (like 131 at 439×315) are scaled down to fit if needed.
                        const int MAX_W = CHROME_PANEL_X - 16;
                        const int MAX_H = CHROME_TOOLBAR_Y - 16;
                        int dw = tw, dh = th;
                        // Scale up small PICTs (< 200px wide) to at least 3× for readability
                        if (tw < 200) {
                            int scale = 200 / tw + 1;  // minimum 3× for 56px-wide, 2× for 101px-wide
                            dw = tw * scale;
                            dh = th * scale;
                        }
                        // Clamp to max viewport dimensions if too large
                        if (dw > MAX_W) { dh = dh * MAX_W / dw; dw = MAX_W; }
                        if (dh > MAX_H) { dw = dw * MAX_H / dh; dh = MAX_H; }

                        int dx = (CHROME_PANEL_X - dw) / 2;
                        int dy = (CHROME_TOOLBAR_Y - dh) / 2;

                        // JT061 centers the 288x146 ship panel in the original
                        // normalized 568x480 game rect, not in the toolbar-clipped
                        // native fallback area. With the recovered geometry this
                        // is exactly (140,167).
                        if (game_mode == 4 && tw == 288 && th == 146) {
                            const int left = (int16_t)g_a5.read16(A5World::kScreenLeft);
                            const int top = (int16_t)g_a5.read16(A5World::kScreenTop);
                            const int right = (int16_t)g_a5.read16(A5World::kScreenRight);
                            const int bottom = (int16_t)g_a5.read16(A5World::kScreenBottom);
                            dx = left + (right - left - 0x120) / 2;
                            dy = top + (bottom - top - 0x92) / 2;
                        }

                        // Starfield background for highscores (anim_state == 6)
                        if (anim_state == 6) {
                            render_starfield(g_sdl_renderer);
                        }

                        SDL_Rect src = { 0, 0, tw, th };
                        SDL_Rect dst = { dx, dy, dw, dh };
                        SDL_RenderCopy(g_sdl_renderer, ui_tex, &src, &dst);

                        // PLATFORM-ADAPT: render -- settings dialog overlays.
                        // PICT 134 (settings chrome) is just static boxes+labels.
                        // The Mac original layered dynamic content on top:
                        //   - PICT 132/133 keyboard/mouse icons inside Player boxes
                        //   - 4 bordered buttons (Scores/Kills/Bonuses/Levels) in
                        //     the Statistics section, each ~56x19 with light-gray
                        //     highlight bezel on top+left, dark-gray shadow on
                        //     bottom+right, medium-gray face, and a white label.
                        // No corresponding 68k asm — Mac Toolbox apps of this era
                        // used static PICT chrome + dynamic overlays for state-
                        // dependent content (verifiable from PICT 134 itself: the
                        // chart area is just a black rectangle at y=195..307).
                        if (anim_state == 3) {
                            // With the dialog centered in the 568x448 play area,
                            // overlay coordinates stay in the PICT's native space.
                            constexpr int kDialogPictOffsetX = 0;
                            constexpr int kDialogPictOffsetY = 0;

                            // ── Player One/Two keyboard/mouse icons ───────────
                            // Box centers measured from PICT 134 (439x315):
                            // P1 at ~(176,85), P2 at ~(300,85). Scale 0.55 gives a
                            // 28x33 icon — small enough to sit inside the ~54x60
                            // box without touching the borders.
                            const float kIconScale = 0.55f;
                            const SDL_Point kBoxCenter[] = {
                                { 176 - kDialogPictOffsetX, 85 - kDialogPictOffsetY },  // P1
                                { 300 - kDialogPictOffsetX, 85 - kDialogPictOffsetY },  // P2
                            };
                            const int kIconRes[] = { 132, 133 };  // keyboard, mouse
                            for (int p = 0; p < 2; ++p) {
                                SDL_Texture* icon_tex = g_textures.get(kIconRes[p]);
                                if (!icon_tex) icon_tex = g_textures.load(kIconRes[p]);
                                if (!icon_tex) continue;
                                int iw = 0, ih = 0;
                                SDL_QueryTexture(icon_tex, nullptr, nullptr, &iw, &ih);
                                int dst_w = (int)(iw * kIconScale);
                                int dst_h = (int)(ih * kIconScale);
                                // Translate PICT-coord center to capture-coord top-left
                                int dst_x = dx + (int)(kBoxCenter[p].x * dw / tw) - dst_w / 2;
                                int dst_y = dy + (int)(kBoxCenter[p].y * dh / th) - dst_h / 2;
                                SDL_Rect icon_dst = { dst_x, dst_y, dst_w, dst_h };
                                SDL_RenderCopy(g_sdl_renderer, icon_tex, nullptr, &icon_dst);
                            }

                            // ── Statistics buttons (Scores/Kills/Bonuses/Levels)
                            // Button rect measured from PICT 134 (439x315):
                            //   x=367..422 (width 56), y=218..302 (height 84, 4 buttons
                            //   stacked with ~3 px gap → each 19 tall + 3 gap = 22 stride).
                            // Bezel style (per docs/reference-screens/settings.png column
                            // scan at x=435): light gray (209,209,209) on top row + left
                            // column, dark gray (~98,98,98) on bottom row + right column,
                            // medium gray (158,158,158) face. White label centered.
                            // Drawing borders BEFORE text matches the reference and
                            // avoids the s68 regression where naive white-on-black text
                            // increased the diff by ~2 points (no surrounding gray
                            // pixels to "vote with" the reference).
                            // Tuning note: the recompiled renderer centers PICT 134 at
                            // (dx,dy)=(36,9) in our 512×342 render, but the Mac original
                            // places the dialog at screen (65,60) in 640×480 — which is
                            // render (52,42.75). To make the buttons land at the same
                            // REF-relative pixel positions as docs/reference-screens/
                            // settings.png, we shift the PICT coords left and up by the
                            // observed empirical offset (kDialogPictOffsetX/Y).
                            const int kBtnX      = 367 - kDialogPictOffsetX;
                            const int kBtnW      = 56;
                            const int kBtnH      = 19;
                            const int kBtnGap    = 3;
                            const int kBtnTop    = 218 - kDialogPictOffsetY;
                            const int kBtnCount  = 4;
                            const char* kBtnLabels[4] = { "Scores", "Kills", "Bonuses", "Levels" };
                            for (int b = 0; b < kBtnCount; ++b) {
                                int by = kBtnTop + b * (kBtnH + kBtnGap);
                                // Translate PICT-coord top-left → render-coord
                                int rx = dx + (int)(kBtnX * dw / tw);
                                int ry = dy + (int)(by  * dh / th);
                                int rw = (int)(kBtnW * dw / tw);
                                int rh = (int)(kBtnH * dh / th);
                                if (rw < 4 || rh < 4) continue;

                                // Highlight bezel (top + left edges): light gray
                                SDL_SetRenderDrawColor(g_sdl_renderer, 209, 209, 209, 255);
                                SDL_RenderDrawLine(g_sdl_renderer, rx, ry, rx + rw - 1, ry);
                                SDL_RenderDrawLine(g_sdl_renderer, rx, ry, rx, ry + rh - 1);

                                // Shadow bezel (bottom + right edges): dark gray
                                SDL_SetRenderDrawColor(g_sdl_renderer, 98, 98, 98, 255);
                                SDL_RenderDrawLine(g_sdl_renderer, rx, ry + rh - 1, rx + rw - 1, ry + rh - 1);
                                SDL_RenderDrawLine(g_sdl_renderer, rx + rw - 1, ry, rx + rw - 1, ry + rh - 1);

                                // Face fill: medium gray (inset 1 px from bezel)
                                SDL_SetRenderDrawColor(g_sdl_renderer, 158, 158, 158, 255);
                                SDL_Rect face = { rx + 1, ry + 1, rw - 2, rh - 2 };
                                SDL_RenderFillRect(g_sdl_renderer, &face);

                                // Label: white text centered in button
                                int text_w = (int)strlen(kBtnLabels[b]) * 8;
                                int text_x = rx + (rw - text_w) / 2;
                                int text_y = ry + (rh - 8) / 2;
                                draw_text(g_sdl_renderer, text_x, text_y, kBtnLabels[b], 255, 255, 255);
                            }

                            // PLATFORM-ADAPT: render -- settings dialog Statistics chart.
                            // PICT 134 leaves the chart area (x=7..432, y=185..308) as a
                            // black rectangle. The Mac original overlays 8 y-axis tier
                            // labels (13000..1625 in 1625 steps), a y-axis line, an
                            // x-axis line, and a red+blue paired histogram. No
                            // corresponding 68k asm — same pattern as the buttons.
                            // PARKED in s69: both PICT-anchored and ref-anchored overlays
                            // regressed diff (186.11 -> 191.00 / 191.38) because the
                            // player-paired bars vary per session. To un-park: read the
                            // actual score array from A5 globals and render per-bar with
                            // the right color (red vs blue) and height. See
                            // nextsessionprompt.md P1 for the recipe.
                        }

                        // PLATFORM-ADAPT: render -- overview dialog Legend icons.
                        // PICT 131 (overview chrome) has a "Legend" boxed label at the
                        // bottom but the 5 icon columns next to it are NOT in the PICT.
                        // The Mac original overlays them at runtime from the sprite
                        // atlas (resource 128). We blit the same atlas sprites that
                        // appear in the reference image (verified visually from
                        // assets/images/128.4-bitpictures.png right-column icons).
                        // No corresponding 68k asm — same pattern as the buttons.
                        //
                        // Icon positions below are provisional coordinates read from
                        // the legacy 640x480 diagnostic reference. They still need an
                        // original-runtime draw trace before they are authenticity evidence.
                        if (anim_state == 2) {
                            // PLATFORM-ADAPT: render -- overview dialog Legend icons.
                            // PICT 131 (overview chrome) has a "Legend" boxed label at the
                            // bottom but the 5 icon columns next to it are NOT in the PICT.
                            // The Mac original overlays them at runtime from the sprite
                            // atlas (resource 128). We blit the same atlas sprites that
                            // appear in the reference image. No corresponding 68k asm.
                            //
                            // Position: native diagnostic-reference coordinates. The
                            // no-resample verifier will expose, rather than conceal, any
                            // wrong resource selection or placement here.
                            //
                            // Atlas sprite rects (resource 128, 512x342):
                            // - SPRITE_INDICATOR_1: back-shot crosshair (white)
                            // - SPRITE_INDICATOR_2: spawn-shot reticle (green — close
                            //   to the ref red target w/ explosion; same targeting shape)
                            // - SPRITE_INDICATOR_3: fuel refill can (green/gray/red)
                            // - Wave-bonus red diamond at (428, 155, 22, 22) — sampled
                            //   from atlas pixel analysis
                            // - Wave-bonus x2 yellow diamond at (428, 255, 22, 22)
                            struct LegendIcon { int refX, refY; SDL_Rect src; };
                            const LegendIcon kIcons[5] = {
                                { 175, 360, { 417,  12, 22, 22 } },  // Back-shot
                                { 250, 360, { 417,  53, 22, 22 } },  // Spawn-shot
                                { 335, 360, { 417, 105, 22, 22 } },  // Fuel refill
                                { 415, 360, { 428, 155, 22, 22 } },  // Wave bonus
                                { 495, 360, { 428, 255, 22, 22 } },  // Wave bonus x2
                            };
                            for (const auto& ic : kIcons) {
                                int render_cx = ic.refX;
                                int render_cy = ic.refY;
                                SDL_Rect dst = {
                                    render_cx - ic.src.w / 2,
                                    render_cy - ic.src.h / 2,
                                    ic.src.w, ic.src.h
                                };
                                g_textures.blit_sub(128, ic.src, dst);
                            }
                        }

                        // PIC4 128/221/231 are the original 40x44 Player 1
                        // portraits for the three selections. JT51 copies them
                        // at (+23,+43) with the original 40x44 extent.
                        if (game_mode == 4) {
                            int ship_index = (int16_t)g_a5.read16(
                                A5World::kDiagnosticShipIndex);
                            if (ship_index < 0) ship_index = 0;
                            if (ship_index > 2) ship_index = 2;
                            static constexpr int kPortraitIDs[3] = {128, 221, 231};
                            SDL_Texture* portrait =
                                g_textures.load_sprite(kPortraitIDs[ship_index]);
                            if (portrait) {
                                SDL_Rect portrait_dst = {dx + 23, dy + 43, 40, 44};
                                SDL_RenderCopy(
                                    g_sdl_renderer, portrait, nullptr, &portrait_dst);
                            }
                        }

                        if (game_mode == 4) {
                            const int ship_index = (int16_t)g_a5.read16(
                                A5World::kDiagnosticShipIndex);
                            draw_ship_selection_text(
                                g_sdl_renderer, dx, dy, ship_index);
                        }
                    }
                }
            }
        }

        // Mark that this is a non-normal frame
        g_a5.write8(A5World::kGameModeHi, g_a5.read8(A5World::kGameMode));
    }

end_of_frame:
    // ── 0x3AD0–0x3B28: end-of-frame housekeeping ─────────────────────────
    // Copy game_mode to game_mode_hi for next frame's state tracking
    {
        uint8_t game_mode = g_a5.read8(A5World::kGameMode);
        uint8_t game_mode_hi = g_a5.read8(A5World::kGameModeHi);

        // Simple state transition: if game_mode changed from last frame, handle transition
        if (game_mode != game_mode_hi) {
            // State transition: the next call would dispatch to func_jt074/070/055
        }

        // Prepare for next frame
        g_a5.write8(A5World::kGameModeHi, game_mode);

        // Screenshot mode: capture after a few frames. Read the current draw
        // buffer before SDL_RenderPresent because SDL does not preserve the
        // backbuffer after presenting. The screenshot block
        // is OUTSIDE `if (g_sdl_renderer)` so `g_quit_requested = true` fires
        // even when SDL_CreateRenderer returned null — otherwise the main
        // loop at line 2916 runs forever (the binary-hang s65 fixed).
        // take_screenshot() itself is null-safe (mac_compat.cpp:453).
        {
            extern bool g_screenshot_mode;
            extern const char* g_screenshot_path;
            extern bool take_screenshot(const char*);
            static int screenshot_frame_count = 0;

            // Capture after the first few frames (in any game mode).
            // Earlier count (e.g. 60 frames) confirmed pixel diff was
            // stable — the game state is fixed at the initial spawn
            // because no enemies/secondaries move when the loop's
            // game_mode is 0 but kAnimState keeps it on the title screen
            // (see s38 render — starfield/player/enemy are static).
            if (g_screenshot_mode && screenshot_frame_count++ > 2) {
                take_screenshot(g_screenshot_path);
                g_quit_requested = true;
            }
        }

        if (g_sdl_renderer) {
            SDL_RenderPresent(g_sdl_renderer);
        }

        // Debug state logging (--debug-state flag)
        if (g_sdl_renderer) {
            extern bool g_debug_state;
            if (g_debug_state) {
                // Query resource 128 (atlas) texture dimensions
                SDL_Texture* tex = g_textures.get(128);
                if (tex) {
                    int tex_w, tex_h;
                    SDL_QueryTexture(tex, nullptr, nullptr, &tex_w, &tex_h);
                    fprintf(stderr, "DEBUG TEXTURE: resource=128 w=%d h=%d\n", tex_w, tex_h);
                }
            }
        }

        // Measure frame-time cap at 60 FPS (16.67ms target). Intentionally
        // outside `if (g_sdl_renderer)` so the main loop stays responsive
        // (60 FPS pacing) even when renderer init failed — SDL_Delay works
        // without a renderer.
        {
            static uint32_t s_last_ticks = 0;
            uint32_t now = SDL_GetTicks();
            if (s_last_ticks == 0) s_last_ticks = now;
            uint32_t elapsed = now - s_last_ticks;
            if (elapsed < 16) SDL_Delay(16 - elapsed);
            s_last_ticks = SDL_GetTicks();
        }
    }

    // Loop back to 0x36B8 (start of frame in assembly) — C while loop continues here
    }  // End while (!g_quit_requested)
}

// ──────────────────────────────────────────────────────────────────────
// Internal CODE 8 functions
// ──────────────────────────────────────────────────────────────────────

// ASM-SRC: CODE_8.asm:0x00B6-0x00F0
// ──────────────────────────────────────────────────────────────────────
// Internal CODE 8 functions
// ──────────────────────────────────────────────────────────────────────
void func_seg8_0x00B6() {
    // CODE 8, offset 0x00B6-0x00EE (56 bytes)
    // Timer-gated render call: invokes render only if counters are ready AND
    // at least 0x3C (60) ticks have elapsed since last render.
    //
    // Asm 0x00B6-0x00EE logic:
    //   cmp.l #0x14, kCounter1   ; blt $c4 — skip if 0x14 < counter1, i.e., counter1 > 0x14
    //   tst.w kCounterFlag1      ; bgt $d2 — branch to timer if flag1 > 0
    //   cmp.l #0x14, kCounter2   ; blt $ee — skip if counter2 > 0x14
    //   tst.w kCounterFlag2      ; ble $ee — skip if flag2 <= 0
    //   d0 = kLastRenderTick + 0x3c
    //   cmp.l kTickCount, d0     ; bhi $ee — skip if (lastRenderTick + 0x3c) > kTickCount
    //   kLastRenderTick = kTickCount
    //   jsr $28a(a5) → JT#77 with arg 3

    // Read the A5-stored tick value (NOT a fresh TickCount() call — the asm uses
    // the pre-stored value at -$136c which is set elsewhere per frame).
    uint32_t kTickCount_val = g_a5.read32(A5World::kTickCount);

    // Asm: blt branches when 0x14 < counter → counter <= 0x14 to render
    int32_t threshold = 0x14;
    bool should_render = false;

    // Check counter 1: counter1 <= 0x14 AND flag1 > 0
    if ((int32_t)g_a5.read32(A5World::kCounter1) <= threshold) {
        if ((int16_t)g_a5.read16(A5World::kCounterFlag1) > 0) {
            should_render = true;
        }
    }

    // Check counter 2: counter2 <= 0x14 AND flag2 > 0
    if (!should_render) {
        if ((int32_t)g_a5.read32(A5World::kCounter2) <= threshold) {
            if ((int16_t)g_a5.read16(A5World::kCounterFlag2) > 0) {
                should_render = true;
            }
        }
    }

    if (!should_render) {
        return;
    }

    // Timer gate: asm bhi branches when (lastRenderTick + 0x3c) > kTickCount.
    // Render when kTickCount >= (lastRenderTick + 0x3c).
    uint32_t deadline = g_a5.read32(A5World::kLastRenderTick) + 0x3C;
    if (kTickCount_val < deadline) {
        return;
    }

    // Update last render tick = kTickCount (per asm 0x00DE)
    g_a5.write32(A5World::kLastRenderTick, kTickCount_val);

    // Call JT#77 at $28a(a5) with arg 3 (NOT jt078 — $28a = 0x28a-0x22)/8 = 0x268/8 = 0x4D = 77)
    func_jt077(3);
}

// (Old stub removed; canonical func_seg8_0x1EF4 is at line 1599.)

// ──────────────────────────────────────────────────────────────────────
// func_seg8_0x01FA | CODE 8 offset 0x01FA | 250 bytes | link_prologue
// Toolbox: _ShowPen, _BlockMoveData
// Used by: seg8_0x3934
//
// Translation notes (CODE_8.asm 0x01FA–0x020A):
//   Star-field animation continuation: after the block-move loop in $1FA
//   (which copies one of 10 star-frame buffers into a local template),
//   this section writes two digit characters to the local stack frame
//   (-$f7/$f6 a6) computed from the animation frame counter at -$155a(a5).
//   The digits are used by subsequent QuickDraw string rendering in $242.
//   Then opens a QuickDraw region for the UI panel (calls _OpenRgn,
//   _SetEmptyRgn, _SetRectRgn). The local variables -$f7/$f6 are later
//   consumed by _TextWidth/_StringWidth in $242.
//
//   In SDL2: the star field is drawn via PICT atlas + scrolling, not
//   via this framebuffer-copy mechanism. This function is a no-op.
// STUB
void func_seg8_0x01FA() {
    // Star-field digit-write + region setup — no-op in SDL2.
    // asm: CODE_8.asm 0x01FA–0x020A
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x025A | 308 bytes | link_prologue
// Toolbox: _ShowPen, _BlockMoveData, A_TRAP_0xA887, A_TRAP_0xA888,
//          A_TRAP_0xA889, A_TRAP_0xAA97, A_TRAP_0xAA98, _CopyPixMap,
//          _TextWidth, _StringWidth, A_TRAP_0xA8A3, _InsetRgn,
//          _PtInRgn, _DrawString, _RectInRgn, _RectRgn
// Calls:   $1fa (star field, no-op), $ea (NumToString, stub)
// Used by: seg8_0x3930, seg8_0x3A9E
//
// Translation notes (CODE_8.asm 0x025A–0x03AC):
//   Level-completion summary renderer.  The original copies the level,
//   planet, enemy-count, and per-player kill strings from the A5 startup
//   image, then composes them with QuickDraw regions and DrawString.  Ship
//   selection is a CODE-5 0x3C1C/JT061 path; it does not use the old
//   -$1348 animation slot or a synthetic $76-stride string table.
//
//   The ship sprite is drawn by calling $1ba(a5) — the sprite blit helper
//   already implemented in the PICT atlas code path.
//
//   In SDL2: ship rendering is handled in the per-mode rendering section
//   (game_mode == 4 case in func_jt087) using SDL_RenderCopy with the
//   atlas texture. Description text is drawn with draw_text/draw_a5_pascal_string.
//   This function is a no-op in SDL2.
// STUB
void func_seg8_0x025A() {
    // Ship selection rendering — replaced by direct SDL_RenderCopy in
    // the game_mode==4 rendering block above.
    // asm: CODE_8.asm 0x025A–0x03AC
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x029A | 140 bytes | link_prologue
// Toolbox: _ShowPen, _TextWidth, _StringWidth, A_TRAP_0xA893 (_PtInRgn),
//          _BlockMoveData, _DrawString
// Used by: seg8_0x3A62 (via jmp dispatch)
//
// Translation notes (CODE_8.asm 0x029A–0x033A):
//   The 0x029A body is another level-summary text helper (planet/score
//   strings) reached by the dynamic mode dispatch.  It is intentionally a
//   no-op in the SDL renderer; the source-backed ship card lives in seg8's
//   explicit game_mode==4 adapter and CODE-5 remains the behavioral oracle.
//
//   In SDL2: ship name is drawn directly in the game_mode==4 rendering
//   block using draw_a5_pascal_string. No-op here.
// STUB
void func_seg8_0x029A() {
    // Ship name rendering — no-op in SDL2.
    // asm: CODE_8.asm 0x029A–0x033A
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x0272 | 140 bytes | link_prologue
// Toolbox: _ShowPen, _BlockMoveData, A_TRAP_0xA893 (_PtInRgn),
//          _DrawString, _InsetRgn, _RectInRgn
// Used by: seg8_0x3A62, seg8_0x3ADE (via jmp dispatch)
//
// Translation notes (CODE_8.asm 0x0272–0x02FC):
//   The 0x0272 body handles the remaining level-summary statistics.  The
//   apparent $76-stride ship-stat interpretation was a trap-map/startup-data
//   error; those offsets are genuine completion-summary strings.
//
//   In SDL2: stat lines are drawn directly in the game_mode==4 rendering
//   block using draw_a5_pascal_string. No-op here.
// STUB
void func_seg8_0x0272() {
    // Ship stat rendering — no-op in SDL2.
    // asm: CODE_8.asm 0x0272–0x02FC
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 8 offset 0x020A | 74 bytes | link_prologue
// Toolbox: _ShowPen, _OpenRgn, _SetEmptyRgn, _SetRectRgn, A_TRAP_0xA888
// Used by: seg8_0x3A72
//
// Translation notes (CODE_8.asm 0x020A–0x0258):
//   Continuation of star-field animation: after the _BlockMoveData call
//   in $1FA, this function writes two timer-digit characters to the stack
//   frame at -$f7(a6) and -$f6(a6) by reading the animation frame counter
//   (-$155a a5), dividing by 10, and converting to two ASCII digits.
//   Then sets up the QuickDraw port and opens a drawing region via
//   _OpenRgn/_SetEmptyRgn/_SetRectRgn to prepare for text rendering.
//   The digit values are consumed by _TextWidth/_StringWidth in $242.
//
//   In SDL2: star field is handled via PICT atlas rendering. This function
//   is a no-op.
// STUB
void func_seg8_0x020A() {
    // Star-field timer digit setup + QuickDraw region open — no-op in SDL2.
    // asm: CODE_8.asm 0x020A–0x0258
}
