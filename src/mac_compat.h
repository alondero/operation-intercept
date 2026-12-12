#pragma once
// =============================================================================
// mac_compat.h — SDL2-based Mac Toolbox function shims
//
// Functions not exposed by Pomme: GetNewWindow, WaitNextEvent, GetKeys mapping.
// These bridge SDL2 events to Mac event/window model.
// =============================================================================

#include <SDL.h>
#include <Pomme.h>
#include <cstdint>

#include "pomme_font_fallback.h"
#include "gameplay_input.h"

// ── Mac EventRecord (simplified version) ───────────────────────────────────
// Classic Mac EventRecord structure. We define our own minimal version
// since Pomme doesn't expose it; we only use the fields that matter for input.
struct EventRecord {
    uint16_t what;          // Event type (keyDown, keyUp, mouseDown, mouseUp, etc.)
    uint32_t message;       // Event-specific data (keycode in high byte for keyboard)
    uint32_t when;          // Tick count when event occurred
    Point where;            // Mouse location (x, y)
    uint16_t modifiers;     // Modifier keys (shift, cmd, etc.)
};

// Typedef for compatibility
typedef EventRecord EventRecord;

// ── Startup trace (diagnostic) ────────────────────────────────────────────
// Startup crashes happen before any output, making them indistinguishable
// from a DLL load failure. Set OI_TRACE=1 to get flushed progress markers.
// Defined in mac_compat.cpp.
namespace oi_trace { extern bool enabled; }
void emit_trace(const char* msg);
#define OI_TRACE(msg) do { if (::oi_trace::enabled) ::emit_trace(msg); } while (0)

// ── Global SDL state ──────────────────────────────────────────────────────
extern SDL_Window* g_sdl_window;
extern SDL_Renderer* g_sdl_renderer;
extern bool g_quit_requested;


// ── Window creation ───────────────────────────────────────────────────────
// Create the resource-proven 640x480 SDL window.
// Returns a non-null WindowPtr sentinel (the game only checks for null).
WindowPtr Mac_GetNewWindow(short windowID, Ptr wStorage, WindowPtr behind);

// Cleanup: destroy SDL window/renderer
void Mac_CleanupWindow();

// Cleanup: destroy starfield texture (called before renderer cleanup)
void starfield_shutdown();

// ── Event handling ────────────────────────────────────────────────────────
// Map SDL events to Mac EventRecord, providing the main event loop pump.
// sleep: timeout in ticks (ignored; SDL_PollEvent is non-blocking)
// mouseRgn: mouse region constraint (ignored on SDL2)
// Returns true if an event was delivered, false if none pending.
Boolean Mac_WaitNextEvent(short eventMask, EventRecord* event,
                          unsigned long sleep, void* mouseRgn);

// ── asm-diff harness shared counters ──────────────────────────────────────
// These are used by the asm-diff harness (tests/asm_diff.cpp) to coordinate
// state between the asm-side A-trap handlers and the C++ translations. The
// harness seeds them per drive; production code also links against them and
// gets the same behavior (a counter instead of a fresh value, which is no
// worse than the PLATFORM-ADAPT bodies that used to no-op these).
extern "C" uint32_t asm_diff_next_tick_count(void);  // A975 _TickCount

// ── Screenshot capture ────────────────────────────────────────────────────
// Save the current native renderer framebuffer as a BMP file.
// Returns true on success, false on failure.
bool take_screenshot(const char* filepath);

// ── QuickDraw Region shims (SDL2-based) ──────────────────────────────────
// Classic Mac region operations — emulated using SDL_Rect for simplicity.
// jt042 uses regions for text clipping, not complex polygon clipping.

struct RgnBlob {
    SDL_Rect bounds;
};

struct RgnHandle_Impl {
    RgnBlob rgn;
};

using RgnHandle = RgnHandle_Impl*;

// Region operations (Pomme doesn't provide these)
inline void SetEmptyRgn(RgnHandle rgn) {
    if (rgn) {
        rgn->rgn.bounds = { 0, 0, 0, 0 };
    }
}

inline void OpenRgn() {
    // Begin building a region — no-op in SDL2 (single buffer)
}

inline void RectRgn(RgnHandle rgn, short left, short top, short right, short bottom) {
    if (rgn) {
        rgn->rgn.bounds = { left, top, right - left, bottom - top };
    }
}

inline void SetRectRgn(RgnHandle rgn, short left, short top, short right, short bottom) {
    RectRgn(rgn, left, top, right, bottom);
}

inline void InsetRgn(RgnHandle rgn, short dh, short dv) {
    if (rgn) {
        rgn->rgn.bounds.x += dh;
        rgn->rgn.bounds.y += dv;
        rgn->rgn.bounds.w -= (short)(2 * dh);
        rgn->rgn.bounds.h -= (short)(2 * dv);
    }
}

inline bool PtInRgn(short h, short v, RgnHandle rgn) {
    if (!rgn) return false;
    return (h >= rgn->rgn.bounds.x && h <= rgn->rgn.bounds.x + rgn->rgn.bounds.w &&
            v >= rgn->rgn.bounds.y && v <= rgn->rgn.bounds.y + rgn->rgn.bounds.h);
}

inline void SetPortPix(void* pm) {
    (void)pm; // no-op for SDL2 — single framebuffer
}

inline void CopyPixMap(void* src, void* dst) {
    (void)src; (void)dst; // no-op — SDL2 handles texture copies
}

// Measure string width — wraps bitmap_font draw_text metric
inline short StringWidth(const char* str) {
    return str ? (short)OIText::pomme_fallback_width(str) : 0;
}

// TextWidth measures the pixel width of a Pascal string
inline short TextWidthPascal(const uint8_t* pstr) {
    if (!pstr) return 0;
    const auto* chars = reinterpret_cast<const char*>(pstr + 1);
    return (short)OIText::pomme_fallback_width(
        std::string_view(chars, static_cast<size_t>(pstr[0])));
}
