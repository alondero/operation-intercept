# Fix Menu-to-Gameplay Transition Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Fix two bugs that prevent the game from ever launching from the menu — wrong initial screen and a re-trigger that sends the player back to the title every time they try to start.

**Architecture:** Two targeted edits across `src/seg8.cpp` and `src/seg5.cpp`. No new files or abstractions needed.

**Tech Stack:** C++17, SDL2, existing `A5World` globals, `func_jt087()` game loop in `seg8.cpp`.

---

## Bug Analysis

### Bug 1 — Game never starts (Critical)

`s_intro_done` is a `static bool` declared inside an anonymous block at `seg8.cpp:769`. It is only set `true` when the intro detection fires: `game_mode==0` AND any key is pressed. But `func_seg5_0x244E()` (`seg5.cpp:515`) sets `game_mode=1` during init, so the intro block is **never reached on startup**. `s_intro_done` stays `false` forever.

Sequence of failure:
1. User navigates to Overview (`kAnimState=0`), presses Return.
2. Case 0 fires → `func_jt086()` → `game_mode=0` → `goto end_of_frame`.
3. **Next frame**: `game_mode==0`, `s_intro_done==false`, Return key **still physically held** (60 FPS — key held for many frames).
4. Intro detection fires → `game_mode=1`, `kAnimState=7` → back to title screen.
5. Game never starts.

### Bug 2 — Wrong opening screen (UX)

`kAnimState` zero-initialises to `0` (Overview, resource 131). `func_seg5_0x26CE()` sets it to `7` (Title, resource 130) but is never called. User sees the game lobby immediately instead of the title/splash.

---

## Tasks

### Task 1: Move `s_intro_done` to file scope

**Files:**
- Modify: `src/seg8.cpp`

The variable needs to be reachable from both the intro detection block and the case 0 Return dispatch. Moving it to file-static scope (top of `seg8.cpp`) is the minimal change.

**Step 1: Read the current variable location**

In `seg8.cpp` at line ~769, inside `func_jt087()`:
```cpp
static bool s_intro_done = false;
```

**Step 2: Add file-scope declaration near the top of seg8.cpp**

After the `#include` block (around line 20, after `#include "sprite_defs.h"`), add:
```cpp
// File-scope flags for func_jt087 state machine
static bool s_intro_done = false;
```

**Step 3: Remove the local static declaration**

In `func_jt087()`, remove the local declaration:
```cpp
static bool s_intro_done = false;
```
The variable reference on the lines immediately after (`if (!s_intro_done)`, `s_intro_done = true;`) stay unchanged — they now refer to file scope.

**Step 4: Build to verify no compile errors**

Run: `cd /home/alond/operationinterceptdecomp/.claude/worktrees/piped-mixing-floyd && make -C build 2>&1 | tail -20`
Expected: clean compile, no `s_intro_done` errors.

**Step 5: Commit**

```bash
git add src/seg8.cpp
git commit -m "refactor: move s_intro_done to file scope to enable cross-block access"
```

---

### Task 2: Set `s_intro_done = true` in case 0 Return dispatch

**Files:**
- Modify: `src/seg8.cpp`

**Step 1: Locate case 0 in the Return key dispatch**

In `func_jt087()` inside `game_mode_nonzero`, find:
```cpp
case 0:  // Overview → start gameplay!
    func_jt079();           // session start (stub)
    func_jt086();           // sets game_mode=0 ← GAMEPLAY STARTS HERE
    g_a5.write8(A5World::kGameModeHi, g_a5.read8(A5World::kGameMode));
    // func_jt061() and func_jt074() — stubs, omit for now
    goto end_of_frame;
```

**Step 2: Add `s_intro_done = true` before `func_jt086()`**

Replace that block with:
```cpp
case 0:  // Overview → start gameplay!
    s_intro_done = true;    // prevent intro re-trigger when game_mode returns to 0
    func_jt079();           // session start (stub)
    func_jt086();           // sets game_mode=0 ← GAMEPLAY STARTS HERE
    g_a5.write8(A5World::kGameModeHi, g_a5.read8(A5World::kGameMode));
    // func_jt061() and func_jt074() — stubs, omit for now
    goto end_of_frame;
```

**Step 3: Build to verify no compile errors**

Run: `cd /home/alond/operationinterceptdecomp/.claude/worktrees/piped-mixing-floyd && make -C build 2>&1 | tail -20`
Expected: clean compile.

**Step 4: Commit**

```bash
git add src/seg8.cpp
git commit -m "fix: set s_intro_done=true when starting gameplay from menu to prevent intro re-trigger"
```

---

### Task 3: Initialize `kAnimState = 7` on startup

**Files:**
- Modify: `src/seg5.cpp`

`func_seg5_0x26CE()` was never wired into `func_seg5_0x244E()`. Its final flag writes (lines 808–815 in seg5.cpp) set `kAnimState=7`, `kAnimDir=0xffff`, and `kGameModeHi=0xff`. We add these directly to `func_seg5_0x244E()`.

**Step 1: Locate the game flags section in `func_seg5_0x244E()`**

Find the block near the end of `func_seg5_0x244E()` (around line 515):
```cpp
// ── Set game flags (0x264C–0x2658) ────────────────────────────────────
// move.b #1, -$2c96(a5)
g_a5.write8(A5World::kGameMode, 1);    // -$2c96(a5): game active byte = 1
// clr.b -$2c95(a5)
g_a5.write8(A5World::kGameModeHi, 0);    // -$2c95(a5): game active flag = 0
// move.w #1, -$2c98(a5)
g_a5.write16(A5World::kGameState1, 1);  // mode word = 1
```

**Step 2: After those flag writes and before `func_jt087()`, add the kAnimState init**

Find the line just before `func_jt087()` at the end of `func_seg5_0x244E()`:
```cpp
// Call the main game loop so the program doesn't exit immediately
func_jt087();
```

Insert before it:
```cpp
// ── Initial menu state (from func_seg5_0x26CE section J) ─────────────
// The original BSR at 0x2668 → func_seg5_0x26CE sets these flags.
// We apply them directly since func_seg5_0x26CE is not yet fully wired.
g_a5.write8(A5World::kGameModeHi, 0xff);   // move.b #$ff, -$2c95(a5)
g_a5.write16(A5World::kAnimState, 7);       // move.w #$7, -$1348(a5) — show Title first
g_a5.write16(A5World::kAnimDir, 0xffff);    // move.w #$ffff, -$1346(a5)
```

**Step 3: Build**

Run: `cd /home/alond/operationinterceptdecomp/.claude/worktrees/piped-mixing-floyd && make -C build 2>&1 | tail -20`
Expected: clean compile.

**Step 4: Commit**

```bash
git add src/seg5.cpp
git commit -m "fix: initialize kAnimState=7 on startup so Title screen shows before menu navigation"
```

---

### Task 4: End-to-end verification

**Step 1: Build release**

Run: `cd /home/alond/operationinterceptdecomp/.claude/worktrees/piped-mixing-floyd && make -C build 2>&1 | tail -5`
Expected: `[100%] Linking CXX executable operation_intercept` (or similar success line), no errors.

**Step 2: Run and test manually**

Run the binary. Expected sequence:
1. Window opens → shows Title screen (resource 130, centred on black background with sprite sheet behind).
2. Press Left/Right arrow → `kAnimState` cycles through 6, 5, 4... or 8 wraps to 0.
3. Navigate to `kAnimState=0` (Overview, resource 131 — the "Start Game" screen).
4. Press Return → **window switches to gameplay**: sprite sheet fills screen, player sprite visible at centre-bottom, enemies inactive.
5. Arrow keys move player; Spacebar fires projectiles.
6. Pressing Escape (or closing window) exits cleanly.

**Step 3: Confirm no intro re-trigger**

While on the gameplay screen, hold Return for several seconds. The game should NOT jump back to the title screen.

**Step 4: Update nextsessionprompt.md**

Update the "Current State" section in `nextsessionprompt.md` to reflect the working menu→gameplay flow and mark this as fixed.

**Step 5: Final commit**

```bash
git add nextsessionprompt.md
git commit -m "docs: update nextsessionprompt after fixing menu-to-gameplay transition"
```

---

## Summary of Changes

| File | Change | Lines affected |
|------|--------|---------------|
| `src/seg8.cpp` | Move `s_intro_done` from local to file scope | ~20 + ~769 |
| `src/seg8.cpp` | Set `s_intro_done=true` in case 0 Return dispatch | ~949 |
| `src/seg5.cpp` | Add kAnimState=7 init before `func_jt087()` call | ~537 |

Total: 3 small edits, no new files, no new abstractions.
