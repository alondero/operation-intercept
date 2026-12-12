# Gameplay Bug Fixes Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Fix five confirmed bugs that prevent basic gameplay from working: no second wave, projectiles never hitting enemies, wrong sprite sizes, and incorrect menu rendering.

**Architecture:** All changes are in `src/seg8.cpp` and `src/sprite_defs.h`. Each fix is a small, isolated edit confirmed against the original 68k disassembly. No new files. No refactoring beyond the exact lines named.

**Tech Stack:** C++17, SDL2, CMake. Build: `cd build && cmake --build . -j`. Run: `./OperationIntercept` from `build/`. Reference disassembly lives in `disassembly/annotated/CODE_8.asm`. Reference screenshots in `docs/reference-screens/`.

---

## Context for the Implementing Engineer

This is a static recompilation of a 1992 Mac shooter. The source of truth for every fix below is the original 68k assembly. All five bugs were confirmed by reading the disassembly. Do not guess — if something is unclear, check the named `.asm` file at the line cited.

**Key globals layout reminder:**
- `kProjectileArray = -0x2c90` — 9 projectile slots, stride `0x54`, **1-indexed** (slot 1 starts at `-0x2c3c`, not `-0x2c90`)
- `kEnemyArray = -0x259c` — 20 enemy slots, stride `0x24`, 0-indexed from that base
- `kPlayfieldWidth` (`-0x2dfe`) — overridden to **488** at gameplay start; boundary formula: `y_max = -28 + 488 = 460`
- `kPlayfieldHeight` (`-0x2dfc`) — overridden to **570** at gameplay start; boundary formula: `x_max = -20 + 570 = 550`

**Build command:** `cd /home/alond/operationinterceptdecomp/.claude/worktrees/cuddly-dancing-shamir/build && cmake --build . -j 2>&1 | tail -5`

---

## Task 1: Fix Enemy Respawn — Waves After Wave 1 Immediately Die

**Root cause (confirmed):** `func_jt087` respawn block (line 1527) seeds enemy Y via `func_jt084(-30, -10)` → values −30..−10. The movement loop `func_seg8_0x1EF4` deactivates any enemy with `y < 20` on its very first frame. The first-wave seed on line 1683 even has a comment: "y >= 25 to survive boundary check (ey < 20 = deactivate)" — but the respawn code forgot to match it.

**Files:**
- Modify: `src/seg8.cpp:1527-1539`

**Step 1: Locate the respawn block**

Open `src/seg8.cpp` and find the block starting at line ~1513:
```cpp
// Respawn: if all 20 enemy slots cleared, seed 3 new enemies from above
```
The bad line is approximately line 1528:
```cpp
int16_t ey = func_jt084(-30, -10); // above screen, fly in
```

**Step 2: Fix the Y seed range**

Change:
```cpp
int16_t ey = func_jt084(-30, -10); // above screen, fly in
```
To:
```cpp
int16_t ey = func_jt084(25, 80); // y >= 25 to survive boundary check (ey < 20 = deactivate)
```

**Step 3: Build and verify no compile errors**

```bash
cd /home/alond/operationinterceptdecomp/.claude/worktrees/cuddly-dancing-shamir/build && cmake --build . -j 2>&1 | tail -5
```
Expected: `[100%] Built target OperationIntercept` with no errors.

**Step 4: Verify the fix in logs**

Run the game, start a session, let the first wave die off (about 200 frames). Watch for:
- `SDL_Log` output `"All enemies dead — seeding new wave"` should appear once per wave death, NOT every frame
- After seeding, the log `"Enemy N deactivated at..."` should NOT appear immediately on the next frame

**Step 5: Commit**

```bash
cd /home/alond/operationinterceptdecomp/.claude/worktrees/cuddly-dancing-shamir
git add src/seg8.cpp
git commit -m "fix: respawn wave seeds enemies at y=25..80, not y=-30..-10

Boundary check in func_seg8_0x1EF4 deactivates enemies at y<20.
Respawn code was using -30..-10 (immediately fatal). First wave
already used 25..80 with a comment explaining the constraint;
respawn block simply forgot to match it."
```

---

## Task 2: Fix Projectile Collision — Off-by-One in `func_seg8_0x12BA`

**Root cause (confirmed from ASM `0x1336–0x1348`):**
```asm
; loop counter initialized to 1
3D7C0001FFE6  move.w #$1, -$1a(a6)
; then at 0x1342:
7054          moveq #$54, d0
C1EEFFE6      muls.w -$1a(a6), d0    ; d0 = 0x54 * 1
45EDD370      lea.l -$2c90(a5), a2   ; base = A5-0x2c90
D08A          add.l a2, d0            ; a2 = -0x2c90 + 0x54*1 = -0x2c3c  ← SLOT 1
```
The array is **1-indexed**: slot 1 lives at `kProjectileArray + 1*0x54 = -0x2c3c`. The shoot code and render loop both use `i * 0x54` (1-based). The collision code currently uses `(d-1) * 0x54` (0-based), so it reads from slots 0–8 while projectiles are written to slots 1–9. The active flag it checks is always 0 → misses every shot.

**Files:**
- Modify: `src/seg8.cpp:682`

**Step 1: Locate the broken line**

In `src/seg8.cpp`, find `func_seg8_0x12BA` (around line 667). Locate:
```cpp
int32_t projBase = A5World::kProjectileArray + (d - 1) * 0x54; // a2
```

**Step 2: Fix to 1-based indexing**

Change:
```cpp
int32_t projBase = A5World::kProjectileArray + (d - 1) * 0x54; // a2
```
To:
```cpp
int32_t projBase = A5World::kProjectileArray + d * 0x54; // a2  — 1-based per ASM 0x1342
```

**Step 3: Build**

```bash
cd /home/alond/operationinterceptdecomp/.claude/worktrees/cuddly-dancing-shamir/build && cmake --build . -j 2>&1 | tail -5
```
Expected: clean build.

**Step 4: Commit**

```bash
git add src/seg8.cpp
git commit -m "fix: projectile collision uses correct 1-based index in func_seg8_0x12BA

ASM at 0x1342 confirms loop starts at slot 1 (a2 = -0x2c90 + 0x54*1).
Was using (d-1)*0x54 (0-based), reading slots 0-8. Shoot/render
code uses d*0x54 (1-based, slots 1-9). Collision never fired."
```

---

## Task 3: Fix Same Off-by-One in `func_seg8_0x0D36`

**Root cause (confirmed from ASM `0x0D3E–0x0D4A`):**
```asm
7054          moveq #$54, d0
C1EE0008      muls.w $8(a6), d0      ; d0 = 0x54 * proj_index (the arg, 1-based)
49EDD370      lea.l -$2c90(a5), a4
D08C          add.l a4, d0            ; a4 = -0x2c90 + 0x54 * proj_index  ← 1-based
```
Same 1-based pattern. Current C++ incorrectly uses `(proj_index - 1) * 0x54`.

**Files:**
- Modify: `src/seg8.cpp:559`

**Step 1: Locate the broken line**

In `func_seg8_0x0D36` (around line 556), find:
```cpp
int32_t projBase = A5World::kProjectileArray + (proj_index - 1) * 0x54;
```

**Step 2: Fix to 1-based indexing**

Change:
```cpp
int32_t projBase = A5World::kProjectileArray + (proj_index - 1) * 0x54;
```
To:
```cpp
int32_t projBase = A5World::kProjectileArray + proj_index * 0x54; // 1-based per ASM 0x0D3E
```

**Step 3: Build**

```bash
cd /home/alond/operationinterceptdecomp/.claude/worktrees/cuddly-dancing-shamir/build && cmake --build . -j 2>&1 | tail -5
```

**Step 4: Commit**

```bash
git add src/seg8.cpp
git commit -m "fix: func_seg8_0x0D36 projectile base uses 1-based index

ASM 0x0D3E-0x0D4A: a4 = -0x2c90 + 0x54*proj_index (1-based).
Was using (proj_index-1)*0x54, reading wrong slot and potentially
corrupting unrelated memory on every active projectile frame."
```

---

## Task 4: Show HUD Panels on All Screens (Not Just Gameplay)

**Root cause (confirmed from reference screenshots):**
All three reference screens — `titlescreen.png`, `overview.png`, `shipselection.png` — show the Player 1 and Player 2 HUD panels on the right side. The current code passes `gameplay_mode=false` to `render_game_chrome` in the menu path (line ~1734), which hides both panels. This was incorrectly added in Phase 14.

**The fix** is to always pass `gameplay_mode=true` so the panels always render, then conditionally add/suppress the separator line if needed (the separator between viewport and HUD is fine to keep always on).

**Files:**
- Modify: `src/seg8.cpp` — the `render_game_chrome(g_sdl_renderer, false)` call on line ~1734

**Step 1: Find the broken call**

Search for `render_game_chrome(g_sdl_renderer, false)` in the menu render block inside `func_jt087`. It is inside the `if (g_sdl_renderer)` block under the comment "Render chrome + UI content for non-gameplay modes".

**Step 2: Change to always show panels**

Change:
```cpp
render_game_chrome(g_sdl_renderer, false);
```
To:
```cpp
render_game_chrome(g_sdl_renderer, true);
```

**Step 3: Verify reference match**

Run the game. The title screen should now show:
- Player 1 panel top-right with hazard-stripe borders
- Player 2 panel further down on the right
- Starfield + title PICT content in the center
- Toolbar at bottom

Compare against `docs/reference-screens/titlescreen.png`.

**Step 4: Build and commit**

```bash
cd /home/alond/operationinterceptdecomp/.claude/worktrees/cuddly-dancing-shamir/build && cmake --build . -j 2>&1 | tail -5
```

```bash
git add src/seg8.cpp
git commit -m "fix: show HUD panels on all screens, not just gameplay

Reference screenshots (titlescreen.png, overview.png, shipselection.png)
all show Player 1/2 panels visible. Phase 14 incorrectly hid them in
menu modes by passing gameplay_mode=false."
```

---

## Task 5: Calibrate Sprite Atlas Coordinates

**Root cause:** All `SPRITE_RECTS` in `src/sprite_defs.h` were estimated at `22×22px`. The actual atlas (`assets/images/128.4-bitpictures.png`, 512×342) shows sprites are approximately `32×42px` and at different x positions. The reference gameplay screenshot shows a large detailed ship.

**Atlas layout from visual inspection:**
```
x=0..52    : Left HUD panel strips (fuel/hazard bars)
x=55..145  : Ship sprite column (2 sprites wide per row)
x=145..375 : Center dialog/viewport area + "Pausing..." overlay
x=375..512 : Right-side circular gauges / indicators
y=0..305   : Above area (sprite rows, dialog)
y=308..342 : Bottom toolbar strip (8 icon slots)
```

**Step 1: Open the atlas for measurement**

Open `assets/images/128.4-bitpictures.png` in an image viewer that shows pixel coordinates. This is the authoritative source.

**Step 2: Measure each sprite rect**

For each sprite, record `{x, y, w, h}` where:
- `x`, `y` = top-left pixel of the sprite in the atlas
- `w`, `h` = width and height of the sprite

**Measurement guide (approximate starting points from visual inspection):**

| Sprite | Expected atlas region | Notes |
|--------|----------------------|-------|
| `SPRITE_PLAYER_UP` | x≈57, y≈46, w≈32, h≈42 | Red/orange upward-pointing ship |
| `SPRITE_PLAYER_LEFT` | x≈93, y≈46, w≈32, h≈42 | Same ship, left-facing? |
| `SPRITE_PLAYER_RIGHT` | x≈57, y≈92, w≈32, h≈42 | Right-facing variant |
| `SPRITE_PLAYER_DOWN` | x≈93, y≈92, w≈32, h≈42 | Down-facing |
| `SPRITE_ENEMY_RED_UP` | x≈57, y≈138, w≈32, h≈42 | Red enemy ship, upward |
| `SPRITE_ENEMY_RED_DOWN` | x≈93, y≈138, w≈32, h≈42 | |
| `SPRITE_ENEMY_BLUE_UP` | x≈57, y≈184, w≈32, h≈42 | Blue enemy variant |
| `SPRITE_ENEMY_BLUE_DOWN` | x≈93, y≈184, w≈32, h≈42 | |

These are **starting estimates** — use the actual image to get exact values. The atlas pixel grid is the ground truth.

**Step 3: Update `sprite_defs.h`**

Open `src/sprite_defs.h` and replace `SPRITE_RECTS[]` values with the measured coordinates. Keep the same array structure; only change the numbers.

Example of the change format (values are placeholders — use YOUR measured values):
```cpp
[SPRITE_PLAYER_UP]     = { 57, 46, 32, 42 },  // measured from atlas
[SPRITE_PLAYER_LEFT]   = { 93, 46, 32, 42 },
// ... etc
```

Also update `PICT128_PANEL_P1_HUD`, `PICT128_PANEL_P2_HUD`, `PICT128_TOOLBAR_STRIP`, and `PICT128_TOOLBAR_DESC_BEVEL` if the current values look wrong against the atlas.

**Step 4: Build and run, compare against reference**

```bash
cd /home/alond/operationinterceptdecomp/.claude/worktrees/cuddly-dancing-shamir/build && cmake --build . -j 2>&1 | tail -5
```

Run `./OperationIntercept`, enter gameplay, then compare:
- Player ship on screen against `docs/reference-screens/gameplay.png`
- Enemy ship against the same reference (V-formation white sprites near top)

Iterate the measurements until sprites match the reference screenshot in size and position.

**Step 5: Commit**

```bash
git add src/sprite_defs.h
git commit -m "fix: calibrate sprite atlas coordinates to measured values

Previous 22x22 estimates were too small. Actual sprites are ~32x42px
based on atlas inspection and reference gameplay screenshot."
```

---

## Final Verification

After all 5 tasks, run through the following manual checks against the reference screenshots in `docs/reference-screens/`:

| Check | Reference file | Pass criteria |
|-------|---------------|---------------|
| Title screen shows HUD panels | `titlescreen.png` | Player 1/2 panels visible on right |
| Toolbar highlight + text | `titlescreen.png` | Slot 7 (rightmost) highlighted, "Title screen." text in bevel |
| Ship selection shows correct PICT | `shipselection.png` | Dialog with ship name and specs |
| Gameplay: enemies appear, move down | `gameplay.png` | Enemies visible near top of viewport |
| Gameplay: shooting hits enemies | `gameplay.png` | Projectile + enemy disappear on collision |
| Gameplay: wave 2 appears after wave 1 clears | (in-game) | New enemies seed after all 20 slots empty |
| Player sprite matches reference | `gameplay.png` | Large detailed ship, not tiny placeholder |

Then commit the updated `nextsessionprompt.md`:

```bash
# After editing nextsessionprompt.md to reflect completed tasks:
git add nextsessionprompt.md todo.md
git commit -m "docs: update session notes after bug fix phase"
```
