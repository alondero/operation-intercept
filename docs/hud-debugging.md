# HUD Debugging Guide

## Overview

The HUD panels (P1 and P2 on the right side of the gameplay screen) have automated verification tools to enable systematic debugging.

## Quick Start

```bash
# 1. Build
cd build && cmake --build . -j

# 2. Run with screenshot mode
./OperationIntercept --screenshot /tmp/capture.bmp --debug-state

# 3. Verify panels against reference
python3 scripts/verify_panels.py /tmp/capture.bmp docs/reference-screens/gameplay.png

# 4. Test specific rect values before building
python3 scripts/test_atlas_rect.py --p1
python3 scripts/test_atlas_rect.py --p2
```

## The Verification Tools

### 1. `scripts/verify_panels.py`

Compares a captured BMP gameplay frame against the reference PNG.

**Usage:**
```bash
python3 scripts/verify_panels.py <capture.bmp> <reference.png>
```

**Reports:**
- `Visible width`: 90th-percentile rightmost non-black column per row (px)
- `Left edge`: 10th-percentile leftmost non-black column per row (px)
- `Fuel bar detected`: start position and width (px)
- `Color histogram`: R/G/B 16-bin distribution
- `Reference diff score`: lower is better, 0=identical

**Example output:**
```
=== P1 Panel Metrics ===
  Visible width: 81 px
  Left edge (10th pct): 0 px
  Fuel bar detected: start=6, width=44
=== P2 Panel Metrics ===
  Visible width: 81 px
  Left edge (10th pct): 0 px
=== Reference Comparison ===
  P1 region diff score: 100.50
```

### 2. `scripts/test_atlas_rect.py`

Tests what a source rect produces when scaled to display size — before building the game.

**Usage:**
```bash
# Test P1 panel at current rect
python3 scripts/test_atlas_rect.py --p1

# Test P2 panel at current rect
python3 scripts/test_atlas_rect.py --p2

# Test custom rect
python3 scripts/test_atlas_rect.py --src-x 0 --src-y 0 --src-w 26 --src-h 245 --dst-w 82 --dst-h 245
```

**Output:**
- Console metrics: visible width, left edge, color distribution
- PNG saved to `test_output/` for visual inspection

**Example output:**
```
Saved: test_output/P1_panel_test.png
Source rect: (0, 0, 26x245)
Dest size: 82x245
Metrics:
  Visible width: 81 px
  Left edge (10th pct): 2.0
  Rightmost (90th pct): 81
  Rows with content: 243/245
  Color dominance: {'yellow': 1629, 'green': 680, 'white': 598}
```

### 3. Render Instrumentation (`src/seg8.cpp`)

Logs actual source/dest rects and fuel bar parameters during `render_game_chrome()`.

**Enable with `--debug-state` flag:**
```bash
./OperationIntercept --debug-state 2>&1 | grep "DEBUG"
```

**Output (stderr):**
```
DEBUG TEXTURE: resource=128 w=512 h=342
DEBUG TEXTURE: resource=128 w=512 h=342
...
```

**Note**: `SDL_LogDebug` calls are present in code but output only to SDL log system. The primary debug output uses `fprintf(stderr, ...)` which appears directly in terminal output.

## Files Involved

| File | Line | Purpose |
|------|------|---------|
| `src/sprite_defs.h` | 131, 135 | Source rects for P1/P2 (`PICT128_PANEL_P1_HUD`, `PICT128_PANEL_P2_HUD`) |
| `src/seg8.cpp` | 42-111 | `render_game_chrome()` — renders panels + fuel bar |
| `src/seg8.cpp` | 1656 | Call site during game_mode==0 |
| `src/texture_manager.cpp` | 120-134 | `blit_sub()` — performs SDL_RenderCopy |
| `src/main.cpp` | 113-127 | `--screenshot` and `--debug-state` flag parsing |

## Current Rect Definitions

```cpp
// sprite_defs.h (updated 2026-04-13)
inline constexpr SDL_Rect PICT128_PANEL_P1_HUD = { 7, 0, 43, 158 };
inline constexpr SDL_Rect PICT128_PANEL_P2_HUD = { 7, 0, 43, 158 };
```

**Verification**: `python3 scripts/test_atlas_rect.py --p1` and `--p2` show:
- Visible width: 81 px
- Color dominance: white + yellow (gold border + content)
- These match the expected gold/gray/white panel structure

## Display Layout Constants

```cpp
// seg8.cpp:27-38
CHROME_PANEL_X = 558   // right panel column left edge
CHROME_PANEL_W = 82    // display width of panel column
CHROME_P1_Y = 0        // P1 panel top
CHROME_P1_H = 158      // P1 panel height (updated to match atlas source)
CHROME_P2_Y = 330      // P2 panel top (below P1 with gap)
CHROME_P2_H = 158      // P2 panel display height (same as source)
```

## Iteration Workflow

1. **Edit** rect values in `src/sprite_defs.h`
2. **Build**: `cd build && cmake --build . -j`
3. **Run**: `./OperationIntercept --screenshot /tmp/capture.bmp --debug-state 2>&1 | tee /tmp/build.log`
4. **Verify**: `python3 scripts/verify_panels.py /tmp/capture.bmp docs/reference-screens/gameplay.png`
5. **Atlas test**: `python3 scripts/test_atlas_rect.py --p1` and `--p2`
6. **Check logs**: `grep "render_game_chrome" /tmp/build.log` (if SDL_LogDebug output is enabled)
7. **Repeat** until metrics match reference

## Troubleshooting

**verify_panels.py fails with "ModuleNotFoundError: No module named 'PIL'"**
```bash
pip install pillow --break-system-packages
```

**No debug output appears**
The game runs in headless/screenshot mode and exits quickly. Debug output goes to stderr — make sure to redirect: `2>&1 | grep DEBUG`

**P2 shows 0px visible width in test_atlas_rect.py**
Bug was fixed — the script now scans right-to-left for the rightmost non-black column. Update if you have an older version.

**Screenshot is all black**
The game renders to the window before capturing. Make sure gameplay_mode is active (game_mode==0). The screenshot captures after 2+ frames.

## Reference Information

- **Atlas**: `assets/images/128.4-bitpictures.png` (512x342)
- **Reference**: `docs/reference-screens/gameplay.png` (643x483)
- **Capture dimensions**: 640x480 (BMP format, BGRA pixel order)
- **Panel regions in capture**: P1=(558,0,82,245), P2=(558,330,82,150)
- **Fuel bar region in capture**: (564,230,70,10) within P1 panel