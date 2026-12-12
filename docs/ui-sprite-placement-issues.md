# UI / Sprite Placement Issues — Operation Intercept

> **Historical note (2026-09-03):** This document remains useful as a record
> of the hard-coded placement problem, but its claim that every main screen is
> driven by an undiscovered DLOG/DITL is false. The resource fork contains only
> the screen-depth DLOG 130; the main screens are PICT-plus-ASM compositions.
> The current evidence and remediation plan are in
> [the authenticity audit](authenticity-audit-2026-09-03.md). Line numbers and
> the 512×342/scaled-PICT descriptions below are also historical.

> **Date:** 2026-05-15
> **Problem:** Multiple UI and sprite positions are hand-written pixel values not traceable to original disassembly. Coordinates "made up" to make elements appear on screen.

---

## Scope of the Problem

The UI coordinate system in the C++ port uses a significant amount of **empirical/hardcoded pixel positions** that were never verified against the original Mac disassembly. This affects:

1. **Title screen** — all positions hardcoded in seg8.cpp:2337–2384
2. **Dialog/ship selection centering** — empirical formulas at seg8.cpp:2444–2458
3. **Ship sprite inside dialog** — guessed offsets at seg8.cpp:2477–2480
4. **Text overlay positions** — disassembly values with "provisional" adjustments at seg8.cpp:2489–2515
5. **Chrome layout constants** — empirical scaling at seg8.cpp:24–38 (F-10)
6. **P1/P2 panel dimensions** — corrected but previously "provisional" at seg8.cpp:34–37

---

## Known Issues

### Title Screen (seg8.cpp:2337–2384)

**Entirely hand-written C++.** The original Mac menu's title screen logic at CODE 8 offset 0x387E–0x3AD0 was replaced, not translated. Current positions:

| Element | Y Position | Source |
|---------|-----------|---------|
| Intercept logo (PICT 130, scaled 2×) | 40 | Hardcoded |
| "Written by Dave Henry..." | 148 | Hardcoded |
| D&G logo (PICT 129, scaled 2×) | 165 | Hardcoded |
| "A Damn Good Software Production" | 260 | Hardcoded |
| "Marketed by" | 275 | Hardcoded |
| SoftStream logo (PICT 145, scaled 2×) | 290 | Hardcoded |

None of these are verified against disassembly. The title screen may not match the original's layout, spacing, or proportions.

### Dialog / Ship Selection Centering (seg8.cpp:2444–2460)

**Empirical formula:**
```cpp
int dx = (512 - dw) / 2;           // true centering on 512 width
int dy = (MAX_H - dh) / 2 + 8;     // +8 offset — "provisional"
const int MAX_H = 318;              // 342 - toolbar 26px - 2×8px margin — provisional
```

The `+ 8` offset in the vertical centering formula is unverified. The original Mac centering logic (likely using `_TextWidth` + margin calculations from the DLOG/DITL resources) was replaced with this simple empirical approximation.

### Ship Sprite Position in Dialog (seg8.cpp:2477–2480)

**Guessed offsets:**
```cpp
int dialog_left = dx + 20;    // inset from left edge of dialog — GUESSED
int dialog_top = dy + 40;     // below the top bar area — GUESSED
int ship_x = dialog_left;       // directly uses guessed value
int ship_y = dialog_top;
```

PICT 139 (288×146) is the ship selection dialog. The ship sprite is placed at an arbitrary inset from the dialog's top-left corner. The original Mac likely used the DLOG/DITL item positioning — this is unknown.

### Text Overlay Positions (seg8.cpp:2489–2515)

**Disassembly values with unverified adjustments:**
```cpp
// From disassembly: d5=$cc (204), d7=$94 (148), d6=$1a0 (416)
//   y name/stat1: d5 + $1b = 204 + 27 = 231
//   y stat2: d5 + $28 = 204 + 40 = 244
//   centering: (text_right - text_left) / 2 + d7
//   x centering: (416 - 196) / 2 + 148 = 258 — provisional, verify from disasm
int name_y = 204 + 27;   // = 231 — provisional
int text_centered_x = (328 - text_region_left) / 2 + 148;  // "verify from disasm"
```

The vertical offsets (d5 + $1b, d5 + $28) are likely correct — they come from real disassembly values. But the horizontal centering calculation (`(328 - text_region_left) / 2 + 148`) may not match the original's `_TextWidth`-based centering.

### Chrome Layout Constants (seg8.cpp:24–38)

| Constant | Value | Comment |
|----------|-------|---------|
| `CHROME_VIEWPORT_W` | 446 | "was 558 (558 * 0.8 ≈ 446) — provisional" |
| `CHROME_VIEWPORT_H` | 316 | "was 448 (342 - 26px toolbar) — provisional" |
| `CHROME_TOOLBAR_H` | 26 | "was 32 (32 * 0.8 ≈ 26) — provisional" |
| `CHROME_PANEL_W` | 66 | "was 82 (82 * 0.8 ≈ 66) — provisional" |
| `CHROME_PANEL_X` | 446 | left edge of right panel |
| `CHROME_TOOLBAR_Y` | 316 | top of bottom toolbar |

All derived from scaling 640×480 → 512×342 Mac Classic resolution, with pixel-perfect adjustments from PICT atlas analysis. **These are among the better-documented coordinates**, but the "was X" pattern means they may not match original Mac behavior at all resolutions.

---

## Original Mac UI Architecture (historical hypothesis)

The section below records the original working hypothesis. Resource decoding
now shows that only the screen-depth flow is a DLOG/DITL dialog (`DLOG 130`,
`DITL 131`); the opening, title, overview, settings, ship-selection, keyboard,
and statistics screens are composed from PICT resources and CODE 5/CODE 8
QuickDraw calls. Treat the DLOG/DITL claims below as historical context, not as
the current implementation plan. The authoritative correction is in the
[authenticity audit](authenticity-audit-2026-09-03.md).

The depth-selection flow uses standard Mac UI paradigms:

1. **WIND resource** — defines the window/port bounds
2. **DLOG resource** — defines the dialog template (position, size, items)
3. **DITL resource** — defines individual dialog items (text, buttons, rectangles)
4. **_GetNewDialog / _NewDialog** — creates the dialog from resources
5. **_DrawDialog / _DrawDialogItem** — renders dialog items at their resource-defined positions
6. **_DialogSelect** — handles mouse click hit-testing against DITL items

The original depth dialog is resource-driven. The main menu/screens are not a
family of undiscovered DLOG/DITL resources; they are PICT-plus-ASM compositions.
The SDL2 port still needs to recover those QuickDraw rectangles, copy modes,
and text metrics instead of accepting empirical coordinates.

**The remaining root cause:** the port replaced those main-screen QuickDraw
operations with hand-calculated pixel positions. The two systems produce the
same visual result only if the recovered coordinates, clipping, and rasterization
match the original.

---

## What Needs Verification

To make the UI coordinate system authentic:

1. **Find the WIND/DLOG/DITL resources** for each dialog — they define original positions
2. **Extract original QuickDraw coordinates** from the resource data (all positions are stored in the resource fork)
3. **Map Mac QuickDraw coordinate space** to our SDL2 coordinate space (origin, scaling, coordinate direction)
4. **Verify PICT cropping rectangles** — PICT 139's internal layout (dialog borders, ship area bounds) should come from the PICT's own vector data, not guessed from pixel analysis
5. **Verify toolbar bevel position** — `CHROME_TOOLBAR_BEVEL_X = 420` is from PICT128 atlas analysis and is one of the better-verified values

---

## Classification

| Type | Count | Examples |
|------|-------|---------|
| Hardcoded (no disasm source) | 6+ | Title screen y-positions, ship sprite inset |
| Empirical (from PICT atlas analysis) | ~15 | Chrome layout constants, panel positions |
| From disassembly, unverified | 3+ | Text overlay centering formula |
| Properly verified | ~3 | Toolbar bevel x-position |

---

## Relationship to Falsification Catalog

F-10, F-11, F-12 are the documented platform adaptations for UI scaling. The UI placement issues described here go beyond those items — they represent **incorrect coordinates** that need to be replaced with verified positions from Mac resources.

This should be a separate investigation track from F-8/F-9/F-10/F-11/F-12 documentation.

---

## Recommended Investigation Path

1. **Find WIND/DLOG/DITL resources** in the resource fork — these define ALL original UI positions
2. **Cross-reference with CODE 5 disassembly** — functions like `func_jt061` and `func_jt062` handle dialog item rendering and should reference DITL item positions
3. **Check for `_GetResource('DLOG', ...)` calls** in the disassembly — these load the resource IDs used for each screen
4. **Map PICT internal bounds** — PICT files contain their own vector-defined bounds, not just pixel data

---

## Priority

**High** — UI placement issues affect the visual authenticity of every non-gameplay screen (title, menu, ship selection, dialogs). Even if the gameplay loop is correct, a "broken menu" makes the game feel like a tech demo rather than an authentic port.
