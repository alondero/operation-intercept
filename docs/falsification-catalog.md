# Falsification Catalog — Operation Intercept Static Recompilation

> **Purpose:** Track all hand-written C++ code added to make the game run that doesn't come from the 68k disassembly.
> **Goal:** Each entry should either be traceable to original ASM or clearly documented as platform adaptation / added game mechanic.
> **Updated:** 2026-10-02 - F-1/F-15 removed; prior 2026-05-20 audit — F-20 through F-30 added; F-4/F-5 reclassified and removed from codebase.

---

## F-1: Player Input Handling (REMOVED 2026-10-02)
**Location:** formerly the normal-frame path in `src/seg8.cpp::func_jt087`.
**Type:** Fabricated gameplay, previously mislabeled as a resolved platform adaptation.
**What it did:** Applied extra arrow-key movement/clamps, forced activity, created
spacebar projectiles in a different record pool, played JT082(4), and imposed a
host-only cooldown of 15 frames before the recovered secondary tick ran.

**Original ASM:** CODE 8 0x37D6-0x37FE calls JT078, TickCount, 0x00B6,
the selected renderer, 0x1EF4, 0x22A2, and 0x2076. The earlier comment claiming
0x36E0-0x3720 directly moved player coordinates was false: that range handles
a key-bit branch, buffer clears, and BlockMove. The recovered 0x22A2 input and
motion path delegates projectile creation to 0x1ABA and compares raw signed
LONG coordinates with no guessed 8.8 conversion.

**Resolution:** Removed the entire invented block and its static cooldown.
The original secondary tick remains the sole normal-frame player input/motion/
fire path. Its 217-case oracle covers local state, ordered input/draw/sound,
and stack cleanup. The runtime remains diagnostic-only until its host input,
render, and audio dependencies pass; removal does not certify the whole game loop.
The earlier claim that writing directly to A5 made F-1 faithful is withdrawn.

---

## F-2: Player-to-A5 Sync Block
**Location:** `src/seg8.cpp:1981–2002` (ELIMINATED)
**Type:** Falsification — papered over F-1 disconnect
**What it did:** Each frame, wrote `player_x/y` into `kSecondaryArray+0x1e/+0x22/+0x2e/+0x32`
**Original ASM:** No equivalent.
**Resolution:** ✅ ELIMINATED — absorbed into F-1 refactor. That direct-input shim was also removed with F-1 on 2026-10-02; the recovered 0x22A2 path now owns normal-frame movement.

---

## F-3: Duplicate Player-to-A5 Sync
**Location:** `src/seg8.cpp:2240–2241` (ELIMINATED)
**Type:** Falsification — duplicate of F-2
**Resolution:** ✅ ELIMINATED — absorbed into F-1 refactor.

---

## F-4: Projectile-Enemy Collision (REMOVED from codebase)
**Location:** `src/seg8.cpp:1464-1484` (inside `func_seg8_0x2076`) — **DELETED 2026-05-20**
**Type:** ADDED GAME MECHANIC — no equivalent in CODE 8 ASM
**Status:** 🔶 REMOVED — collision block excised; source moved to `src/added_mechanics.cpp`
**What it did:**
```cpp
// Iterate all 20 enemy slots at kEnemyArray (stride $24)
// AABB: projectile [x, x+4] vs enemy [ex, ex+18], [y, y+8] vs [ey, ey+13]
if (proj_x + 4 > ex && proj_x < ex + 18 && proj_y + 8 > ey && proj_y < ey + 13) {
    g_a5.write8(ebase, 0);    // deactivate enemy
    func_seg8_0x17BA(d7);    // cleanup projectile
    func_jt082(1);            // play sound 1 (enemykill)
    break;
}
```
**Why it was removed (2026-05-20):**
- No `subq.w #1, $1a(a2)` exists anywhere in any segment. No lives counter exists. No enemy-bullet collision function exists.
- The `+0x1a` field is written as LONG 0xFF in func_jt073 — structurally a counter, not HP.
- func_seg8_0x1ABA is a spawner stub, not a hit-test.
- This block was invented to compensate for game loop ordering (func_seg8_0x1EF4 runs before projectile movement — faithfully).
- Removing it gives looser but faithful hit detection via func_seg8_0x12BA.

**Verdict:** REMOVED. Single collision system (func_seg8_0x12BA) is faithful. The one-frame lag on projectile positions is original behavior, not a bug.

---

## F-5: Player Damage on Enemy Collision (REMOVED from codebase)
**Location:** `src/seg8.cpp:875-891` (inside `func_seg8_0x0E70`) — **DELETED 2026-05-20**
**Type:** FABRICATION — misread field type; no HP system in original
**Status:** 🔶 REMOVED — HP block excised; source moved to `src/added_mechanics.cpp`
**What it did:**
```cpp
int16_t ship_hp = (int16_t)g_a5.read16(shipBase + 0x1a);
if (ship_hp > 0) {
    ship_hp--;
    g_a5.write16(shipBase + 0x1a, ship_hp);
    g_a5.write32(shipBase + 0x70, 60);  // invincibility timer (~1 sec at 60fps)
    func_jt082(3);  // damage sound
    if (ship_hp == 0) {
        g_a5.write8(shipBase, 0);        // deactivate ship
        g_a5.write8(shipBase + 0x04, 0);  // clear active flag
        func_jt082(5);  // death sound
    }
}
```
**Why it was removed (2026-05-20):**
- The field at +0x1a is written as a LONG (0xFF) in func_jt073 — not a 16-bit HP counter.
- No `subq.w #1, $1a(a2)` exists anywhere in any CODE segment (all 31 references audited).
- No lives counter exists. The ship-count global at -$2c98(a5) is only ever read as an iteration bound, never decremented.
- No enemy-bullet collision function exists; func_seg8_0x1ABA is a spawner stub.
- The original game: player **cannot be killed** by enemy contact.

**Verdict:** REMOVED. The original collision handler only deactivates the enemy — no HP decrement occurs.

---

## F-6: Manual Wave Advancement
**Location:** `src/seg8.cpp:2047–2087`
**Type:** INCOMPLETE TRANSLATION — manual cycle skips wave types 3, 6, 7
**What it does:**
```cpp
// Wave cycle: 1→2→4→5→1 (skips 3, 6, 7)
int16_t current_wave = g_a5.read16(A5World::kWaveType);
int16_t next_wave = 1;
if (current_wave == 1) next_wave = 2;
else if (current_wave == 2) next_wave = 4;
else if (current_wave == 4) next_wave = 5;
else if (current_wave == 5) next_wave = 1;
g_a5.write16(A5World::kWaveType, next_wave);
func_jt039();
```
**Original ASM:** `func_jt039` (CODE 4 offset 0x15C8) handles wave types 1–7 with `cmpi.w #$7` dispatch. Our cycle only touches types 1, 2, 4, 5 — types 3 (complex 3-enemy formation), 6, and 7 are never reached.
**Note:** `func_jt039` itself does NOT auto-advance the wave type — it initializes a given wave type. Wave type advancement is our own logic.
**Verdict:** 🔶 INCOMPLETE — needs either completing the 7-type cycle or documenting why the original skipped some types.

---

## F-7: Session Init Array Clearing
**Location:** `src/seg5.cpp:159–181` (inside `func_jt079`)
**Type:** Platform adaptation — Mac OS setup replication
**What it does:** Clears `kSecondaryArray` (9 slots), initializes `kGameState1`, `kInitFlag1/2/3`, `kCounter1`, `kCounterFlag1`
**Original ASM:** Explicitly NOT in original ASM. Mac OS/Toolbox performed this before the static recomp entry point.
**Resolution:** ✅ DOCUMENTED — labeled "PLATFORM ADAPTATION LAYER" in seg5.cpp:159-181.

---

## F-8: Hardcoded Playfield Dimensions
**Location:** `src/main.cpp:188–198`
**Type:** Platform adaptation — resolution scaling
**What it does:** Sets kPlayfieldWidth=446, kPlayfieldHeight=316, kScreenRight=512, kScreenLeft=0, kScreenBottom=342
**Note:** "was 640×480" comment indicates scaling from Mac II resolution (640×480) to Mac Classic (512×342)
**Resolution:** → Needs documentation

---

## F-9: Playfield Dimensions (Gameplay Init)
**Location:** `src/seg8.cpp:2216–2217`
**Type:** Platform adaptation — different viewport context
**What it does:** Sets kPlayfieldWidth=488, kPlayfieldHeight=570 during gameplay init
**Note:** Differs from F-8 (446×316). May represent different viewport contexts (e.g., gameplay vs chrome).
**Resolution:** → Needs investigation: do F-8 and F-9 serve different viewport contexts?

---

## F-10: Chrome Layout Constants
**Location:** `src/seg8.cpp:24–38`
**Type:** Platform adaptation — empirical from PICT atlas analysis
**What it does:** CHROME_VIEWPORT_W=446, CHROME_VIEWPORT_H=316, CHROME_TOOLBAR_Y=316, CHROME_TOOLBAR_H=26, CHROME_PANEL_W=66
**Source:** PICT atlas pixel analysis + Mac Classic resolution scaling. No original ASM source.
**Resolution:** → Document as empirical platform adaptation

---

## F-11: UI Scaling Logic
**Location:** `src/seg8.cpp:2444–2455`
**Type:** Platform adaptation — empirical
**What it does:** Empirical scaling rules for dialog PICTs: scale up small PICTs (<200px wide), clamp large PICTs to 496×318
**Resolution:** → Document as empirical

---

## F-12: UI Positioning Offsets
**Location:** `src/seg8.cpp:2457–2460`
**Type:** Platform adaptation — empirical
**What it does:** Dialog centering: `dx=(512-dw)/2`, `dy=TITLE_H-dh)/2`, inset by 20px/40px
**Resolution:** → Document as empirical

---

## F-13: SDL Keyboard Mapping Table
**Location:** `src/mac_compat.cpp:27–42` (and duplicate in `seg8.cpp:170–185`)
**Type:** Platform adaptation — input translation
**What it does:** Maps 14 Mac keycodes to SDL scancodes (arrows, WASD, H, V, E, O, Return, Space, Escape, N)
**Risk:** Most Mac keycodes silently fail. Game only uses arrows, Space, Return, Escape for controls.
**Resolution:** → Extend mapping if more keys needed; document as platform limitation

---

## F-14: Direct SDL Keyboard State Check
**Location:** `src/seg8.cpp:1401–1407` (removed)
**Type:** Redundant debug artifact
**What it did:** Checked SDL keyboard state directly in addition to KeyMap — debug noise
**Resolution:** ✅ REMOVED — was redundant with proper `func_jt085` KeyMap implementation

---

## F-15: Projectile Cooldown Variable (REMOVED 2026-10-02)
**Location:** formerly `src/seg8.cpp::player_cooldown` and JT087's shooting block.
**Type:** Fabrication, previously mislabeled as a mouse-event adaptation.
**What it did:** Imposed 15 host frames between invented spacebar projectiles.
**Original ASM:** No corresponding static cooldown. Original 0x22A2 tests the
configured fire binding or Button and calls 0x1ABA, whose record counters,
weapon state, activity, and timer guards control spawning.
**Resolution:** Deleted with F-1. Original local firing behavior is exercised by
the 0x22A2 oracle; natural firing and runtime integration remain unproved.

---

## F-16: `s_intro_done` Flag
**Location:** `src/seg8.cpp:150`
**Type:** Platform adaptation — test harness
**What it does:** Skips intro transition on subsequent runs
**Original ASM:** No equivalent — test harness artifact
**Resolution:** → Document as test harness

---

## F-17: `g_force_gameplay` Flag
**Location:** `src/main.cpp:151`
**Type:** Platform adaptation — test harness
**What it does:** `--force-gameplay` command-line flag bypasses menu
**Original ASM:** No equivalent
**Resolution:** → Document as test harness

---

## F-18: Screenshot Mode
**Location:** `src/main.cpp:149`, `mac_compat.cpp:212–275`
**Type:** Platform adaptation — test/debug tool
**What it does:** Captures rendered frame as BMP file
**Original ASM:** No equivalent
**Resolution:** → Document as debug tool

---

## F-19: UI Coordinate System — Made-Up Positions
**Location:** `src/seg8.cpp` — title screen (lines 2337–2384), dialog (lines 2444–2536)
**Type:** Platform adaptation — replaced QuickDraw screen composition with
hardcoded pixel coordinates
**What it does:** The depth dialog is resource-driven, but the main screens are
PICT-plus-CODE compositions. The SDL2 port still uses hand-calculated positions
whose inner geometry, clipping, and text metrics are not fully traced.

**Specific issues:**
- **Title screen** (seg8.cpp:2337–2384): Entirely hand-written C++. Y-positions (40, 148, 165, 260, 275, 290) hardcoded with no disasm source.
- **Dialog centering** (seg8.cpp:2457–2458): The recovered 640→568→664
  centering chain is source-backed for the ship card; other screen placements
  remain provisional.
- **Ship sprite in dialog** (seg8.cpp:2477–2480): The 40×44 portrait resource
  and JT51 destination are recovered; exact text/font and natural navigation
  remain open.
- **Text overlay positions** (seg8.cpp:2511–2513): Disassembly values with unverified centering formula.

**Historical root cause:** Mac Dialog Manager (DLOG/DITL) was initially assumed
to drive every screen. Resource decoding now shows that only the screen-depth
dialog uses DLOG 130/DITL 131; the main screens are PICT-plus-CODE 5/CODE 8
compositions. The port still has direct PICT/SDL adapters, but the remaining
problem is recovering their QuickDraw rectangles, clipping, and text metrics,
not finding a DLOG for each screen.

**Risk:** HIGH — affects all non-gameplay screens.

**Resolution:** → See `docs/authenticity-audit-2026-09-03.md` and the historical
notes in `docs/ui-sprite-placement-issues.md`. Keep the depth dialog separate
from the PICT-plus-ASM screen workstream.

---

## F-20: Hardcoded Menu Strings — ✅ RESOLVED (2026-05-20; loader verified 2026-09-04)
**Location:** `src/main.cpp:load_a5_startup_image()` / `assets/data_resource_0.bin`
**Severity:** Medium
**Type:** Platform adaptation — DATA resource never loaded
**Resolution:** `scripts/dump_data_resource.py` extracts DATA 0 from the
AppleDouble-wrapped resource fork. Startup now expands DATA 0 and ZERO 0 into
the original 12,808-byte A5 image before `func_jt000`; no synthetic
`init_menu_strings()` writer remains. The exact expanded hash is covered by
`tests/test_a5_startup_image.py` and the native dump in
`scripts/authenticity_gate.py`.

**Fidelity finding surfaced during resolution:**
- kMenuString1 / kMenuString2 were previously hardcoded as `"Continue game"` / `"Start a new game."`. The real DATA strings at those slots are `"Number of players: 1"` / `"Number of players: 2"`. The anim-state-1 conditional in the original menu is a **1P/2P selector**, not a continue/new-game toggle. The previous hardcoded pair was itself a small fabrication — corrected.

---

## F-21: Hardcoded Ship-Selection Strings — 🔶 PARTIALLY RESOLVED (source-backed fields; rasterization open)
**Location:** `src/seg5.cpp:func_seg5_0x3C1C`, `src/seg8.cpp:draw_ship_selection_text`
**Severity:** Medium
**Type:** Platform adaptation — DATA resources partially loaded
**Status (2026-09-04):**
- ✅ The original expanded A5 image supplies all six independent fields for
  each ship, preserving Pascal lengths and trailing spaces. The renderer reads
  the real offsets; it no longer joins fabricated `stat1`/`stat2` slots.
- ✅ CODE 5 `0x3C1C` is called with the recovered four-word ABI
  `(y0, x0, player, ship)` and the original 40x44 portrait resources are used.
- 🔶 Exact Geneva font metrics/rasterization, natural two-player navigation,
  and the JT061 prompt path remain unproved; the visible SDL helper is still a
  diagnostic adapter and can overflow with the wider Pomme fallback.

**Resolution path:** Replace the fallback font with original Macintosh strikes
or a captured-equivalent rasterizer, then compare ship-selection checkpoints
after entering the screen through natural menu/input transitions.

---

## F-22: func_seg8_0x25E0 Replaced with Custom SDL Renderer
**Location:** `src/seg8.cpp:1532-1620`
**Severity:** HIGH
**Type:** FABRICATION — 1958-byte ASM function entirely replaced
**What it does:** Per-frame sprite renderer replaced with custom SDL2 texture blitting and parity heuristics.
**Original ASM:** CODE 8 offset 0x25E0 (1958 bytes). NOT a QuickDraw chain — it dispatches to **CODE 2 memory-blit functions** (jt#10–13, 18–21, 31–34) which do direct sprite-buffer→framebuffer copy with movem and AND/ADD masking. 12 sequential loops over 4 entity arrays in 3 passes (primary sprites / overlay layer / HUD widgets).
**Status (2026-05-20):** Discovery doc complete — see `docs/analysis/func_seg8_0x25E0.md`. All 12 loops mapped; all dispatch targets resolved to JT entries; entity-slot fields documented. Implementation blocked on resolving the sprite-pointer→atlas mapping (entity slots store raw pointers into pre-loaded sprite buffers, not PICT IDs).
**Resolution:** → Step 2 of Twinkly Dragon plan, after sprite-pointer mapping trace.

---

## F-23: HUD Score/Fuel-Bar Widgets with Invented Math
**Location:** `src/seg8.cpp:90-132`
**Severity:** HIGH
**Type:** FABRICATION — no ASM source for widget rendering
**What it does:** Score display, fuel bar, and HUD widgets computed with color-interpolation math not found in any CODE segment.
**Original ASM:** HUD rendering was part of the QuickDraw sprite system (PICT resources + GrafPort).
**Resolution:** → Original PICT-based HUD via func_seg8_0x25E0 translation (F-22)

---

## F-24: Procedural Starfield (LCG) — Original Was PICT
**Location:** `src/seg8.cpp:2973-3060`
**Severity:** Medium
**Type:** FABRICATION — replacing a PICT background with procedural generation
**What it does:** Starfield generated via LCG PRNG (seed 0x12345, multiplicative 1664525, modulus 1013904223) — random dots drawn each frame.
**Original ASM:** Starfield was a static PICT background loaded once, not regenerated per frame.
**Resolution:** → Find and load the original PICT resource for the starfield background

---

## F-25: Dual-Array Entity Copy Plumbing — ✅ RESOLVED (2026-05-22)
**Location:** `src/seg8.cpp` (deleted — formerly the wave-clear tail and game_mode==4 first-wave init copy)
**Severity:** Medium
**Type:** Fabrication — fully removed
**Resolution (2026-05-22):** The populator for `kEnemyArray` (-$259c, stride $24) was traced to **`func_seg8_0x0526`** (already translated at `src/seg8.cpp:317-418`), called per-frame from `func_seg8_0x2076` (`src/seg8.cpp:1467`) on player-projectile vs `kSecondaryArray` collisions. The function is gated by three projectile-state checks and writes one new `kEnemyArray` slot per qualifying collision.

**Architectural finding:** The two arrays are *semantically distinct*, not duplicates:
- `kEnemyWorkingBase` (-$2c3c, stride $54, 9 slots) — main wave formation, populated by `func_jt039 → func_seg4_0x03A6`.
- `kEnemyArray` (-$259c, stride $24, 20 slots) — **secondary-projectile spawn pool**. Stored sprites are `$1e=$10` (PICT 143 = enemy shot) or `$1e=5` (PICT 132 = multidirectional shot). Never holds enemy-ship entities.

The renderer's Loop 4 was already correct — it draws nothing until a collision spawns secondary fire. The F-25 plumbing was wrong: it copied formation data into the secondary-spawn array, causing duplicated enemy renders.

**Comprehensive grep audit (`-$259c(a5)` across all CODE_*.asm):**
- CODE 1, 2, 4, 7 — zero references.
- CODE 5 — one LEA (0x1BB8): the wipe pass.
- CODE 8 — eleven LEAs total: ten are iteration starts (read-only); only **CODE_8.asm:0x0526 (`func_seg8_0x0526`)** writes new entries.

**Code change:** Both F-25 copy loops deleted from `src/seg8.cpp`. Build green; strict-freeze CI clean.

---

## F-26: Wave-Clear All-Enemies-Dead Poll
**Location:** `src/seg8.cpp:2036-2057`
**Severity:** Low (reclassified 2026-05-20)
**Type:** RIGHT BEHAVIOUR, WRONG LOCATION (was: INCOMPLETE TRANSLATION)
**What it does:** Polls kEnemyArray for all-inactive every frame to detect wave clearance.
**Original ASM (discovered 2026-05-20):** The poll IS in the original, but it's embedded inside `func_seg8_0x25E0` (the renderer): a `d6` counter increments inside the working-base enemy loop (line 0x2966 of CODE 8), then the tail at 0x2D76 does `tst.w d6; bne; jsr $15a(a5)` (= jt#39 = func_jt039) when all enemies are dead. Not event-driven — it's a natural side-effect of the per-frame enemy iteration the renderer is already doing.
**Resolution:** → Move the poll inside the F-22 implementation (Step 2 of Twinkly Dragon plan). The external poll in seg8.cpp:2036-2057 can then be deleted. Reclassified from "fabrication" to "correct behaviour, wrong location" — the polling pattern itself is faithful to the original.

---

## F-27: SDL_Delay-Based 60 FPS Cap
**Location:** `src/seg8.cpp:2601-2609`
**Severity:** Low
**Type:** Platform adaptation — parallel to original TickCount pacing
**What it does:** `SDL_Delay(16)` added to cap frame rate; original used `TickCount` for frame pacing without a hard cap.
**Original ASM:** func_seg8_0x00B6 used `TickCount` wait — frame pacing was implicit in the OS scheduler.
**Resolution:** → Document as platform adaptation

---

## F-28: Forced kColorDepth = 1
**Location:** `src/seg5.cpp:1172`
**Severity:** Low
**Type:** FABRICATION — bypasses Dialog Manager/Gestalt detection
**What it does:** `g_a5.write16(A5World::kColorDepth, 1)` forces B&W rendering mode, making all color-path branching unconditional.
**Original ASM:** Color depth detected via Gestalt or Dialog Manager — returned 1 on color Macs.
**Resolution:** → Restore Gestalt/Dialog Manager detection; color depth = 1 is a valid outcome, not a forced constant

---

## F-29: Menu Dispatch Table — No ASM Attribution
**Location:** `src/seg8.cpp:2289-2316`
**Severity:** Medium
**Type:** INCOMPLETE TRANSLATION — reverse-engineered from behavior testing
**What it does:** `anim_state → game_mode` dispatch table for menu navigation. Verified by watching game behavior, not traced to ASM.
**Original ASM:** Menu state dispatch at CODE 8 offset 0x387E–0x3AD0 was the authoritative source.
**Resolution:** → Verify against original ASM at 0x387E–0x3AD0 (P2)

---

## F-30: Direct func_jt087() Call Bypassing Mac Event Dispatch
**Location:** `src/seg5.cpp:1318`
**Severity:** Medium
**Type:** FABRICATION — replaces Mac event architecture
**What it does:** Game loop calls `func_jt087()` directly every frame, bypassing `WaitNextEvent → A5 dispatch`.
**Original ASM:** Mac game ran via event dispatcher: `WaitNextEvent` → event record → A5 dispatch table → CODE handler.
**Resolution:** → Restore Mac event dispatch architecture (P3)

---

## F-31: func_jt022 Ship-Preview Rendering — ✅ RESOLVED (2026-07-28)
**Location:** `src/seg2.cpp:585-660` (formerly 583-695)
**Severity:** Low
**Type:** FABRICATION — invented ship-preview rendering for an unreachable code path
**What it did:** Drew PICT-based ship previews via Pomme `GetPicture`/`DrawPicture`, with comment "We simulate... Since we don't have the actual table". The function had ZERO production callers (verified via grep across `src/`).
**Original ASM:** CODE_2 0x13B4-0x14C2 is a Pascal-convention Gestalt-like hardware query with two paths: (1) EQUAL → dispatch table at 0x1414 with 11 Pascal-string entries ('vers', 'mch\0', 'sysv', 'proc', 'fp\0', 'qd\0', 'kbd\0', 'atlk', 'mmu\0', 'ram\0', 'lram') + 11 handlers, (2) NOT EQUAL → A1AD (_GetErrProc) → A0 stored at *out_ptr + `(int16_t)mode_value` written to `$10(a6).w`.
**Resolution (s29):** Replaced fabrication with a faithful 10-line translation of the FALL-THROUGH (A1AD) path. The harness plants SCRATCH+0x400 as out_ptr + a 4-byte mode_value, runs the asm under Musashi with A746/A346 returning DISTINCT A0 values (forcing the NOT-EQUAL branch), and diffs the 4-byte *out_ptr write + the 2-byte `$10(a6).w` write. Drive passes 0/2000 fuzz. The DISPATCH-TABLE path (0x13DC-0x1472) is documented but not exercised — deferred (parked item). Helper static functions `seg2_0x14C2_check` and `seg2_0x14D5_render` that served the fabrication were also removed (they had stale "called from func_jt022" comments and no remaining callers).

**Completion (s30):** s29's removal of the two helpers left 155 CODE_2 instructions genuinely untranslated (overall coverage fell 100.00% → 99.34%), so s30 translated the whole region. The function is a **Gestalt-compatibility shim**, not a "hardware query": `_Gestalt` ($A0AD) only shipped from System 6.0.4, so the code probes for it with `NGetTrapAddress` and, when absent, answers the selectors itself out of Mac low-memory globals.

Corrections to the s29 reading recorded above:
- The A-traps are **not** `_GetPort`/`_GetNextEvent`/`_GetErrProc`. `A746` = `NGetTrapAddress(D0, ToolTrap)` and `A346` = `NGetTrapAddress(D0, OSTrap)` — the same trap number with different table-selector bits. `func_jt026` (CODE_2 0x1250) uses the identical idiom with `#$90` (`_SysEnvirons`) and `#$9f` (`_Unimplemented`).
- The selector keys are 4-byte OSTypes, not Pascal strings: `'vers' 'mach' 'sysv' 'proc' 'fpu ' 'qd  ' 'kbd ' 'atlk' 'mmu ' 'ram ' 'lram'` (both `'ram '` and `'lram'` dispatch to the same handler, so there are 11 entries and 10 handlers).
- The table lives at 0x1414, not 0x1472, and the handlers run to 0x15C0.

All ten handlers are now translated with per-handler `ASM-SRC` citations, both embedded data tables are generated by `scripts/asmq.py table`, and `drive_jt022_dispatch` verifies the fallback path at 0/2000 with a path-coverage self-check (asserts noErr / 0xEA51 / 0xEA52 results and the F-line `fsave` probe all occur).

---

## Summary

| ID | Type | Status | Original ASM? |
|----|------|--------|---------------|
| F-1 | Fabrication | Removed 2026-10-02 | Original 0x22A2/0x1ABA retained; runtime diagnostic-only |
| F-2 | Falsification | ✅ Eliminated | No |
| F-3 | Falsification | ✅ Eliminated | No |
| F-4 | Added game mechanic | 🔶 As-is — REMOVED | NO — second collision check, no ASM source |
| F-5 | Fabrication (misread field) | 🔶 As-is — REMOVED | NO — HP field is LONG 0xFF, not 16-bit HP |
| F-6 | Incomplete translation | ✅ RETIRED 2026-07-27 | Was manual kWaveType cycle in seg8_0x25E0 tail; func_jt039 now handles wave_type++ at ASM 0x1DBC (src/seg4.cpp:1710-1712). |
| F-7 | Platform adapt | ✅ Documented | Explicitly not in ASM |
| F-8 | Platform adapt | 🔶 Needs doc | Empirical resolution scaling |
| F-9 | Platform adapt | 🔶 Investigate | May conflict with F-8 |
| F-10 | Platform adapt | 🔶 Needs doc | Empirical from PICT atlas |
| F-11 | Platform adapt | 🔶 Needs doc | Empirical |
| F-12 | Platform adapt | 🔶 Needs doc | Empirical |
| F-13 | Platform adapt | 🔶 Needs doc | 14-key mapping limitation |
| F-14 | Debug artifact | ✅ Removed | No |
| F-15 | Fabrication | Removed 2026-10-02 | Original record counter/weapon guards retained |
| F-16 | Test harness | 🔶 Needs doc | Test artifact |
| F-17 | Test harness | 🔶 Needs doc | Test artifact |
| F-18 | Test harness | 🔶 Needs doc | Debug tool |
| F-19 | UI coord system | 🔶 Needs work | NO — replaced DLOG/DITL with hardcoded pixels |
| F-20 | Platform adapt | ✅ Resolved (2026-05-20) | Yes — DATA 0 loaded; 1P/2P fidelity finding corrected |
| F-21 | Platform adapt | 🔶 Partial (2026-05-20) | Partial — names/prompt from DATA; stat1/2 concatenation pending func_jt083 trace |
| F-22 | Fabrication | 🔶 Discovery doc complete (2026-05-20) | Discovery in `docs/analysis/func_seg8_0x25E0.md`; impl blocked on sprite-ptr mapping |
| F-23 | Fabrication | 🔶 Closes-with-F22 | NO — HUD widgets are Pass C inside func_seg8_0x25E0 |
| F-24 | Fabrication | 🔶 Needs work | NO — PICT replaced with LCG starfield |
| F-25 | Fabrication | ✅ Resolved (2026-05-22) | NO — kEnemyArray is secondary-projectile spawn pool; populator is func_seg8_0x0526 (faithful, already wired) |
| F-26 | Right behaviour, wrong location | 🔶 Reclassified (2026-05-20) | YES — poll is faithful; lives inside func_seg8_0x25E0 |
| F-27 | Platform adapt | 🔶 Needs doc | Low — SDL_Delay parallel to TickCount |
| F-28 | Fabrication | 🔶 Needs work | NO — kColorDepth forced, not detected |
| F-29 | Incomplete translation | 🔶 Needs work | NO — dispatch table not traced to ASM |
| F-30 | Fabrication | 🔶 Needs work | NO — event dispatch bypassed |
| F-31 | Fabrication (ship preview) | ✅ RETIRED 2026-07-28 | NO — unreachable fabrication; replaced with faithful fall-through (A1AD) path. Drive passes 0/2000. Dispatch-table path (0x13DC-0x1472) deferred. |

**F-4/F-5 reclassification (2026-05-20):**
- F-4: REMOVED from codebase (P1). Second collision check had no ASM source. Game loop ordering is faithful — stale projectile positions are original behavior.
- F-5: REMOVED from codebase (P1). Field at +0x1a written as LONG 0xFF in func_jt073, not a 16-bit HP counter. No `subq.w #1, $1a(a2)` exists anywhere in any segment. No lives counter exists. Original game: player **cannot be killed** by enemy contact.

**Overall estimate (2026-05-20): Integration layer substantially invented. Leaf functions (CODE 1, 2, 4, 7) are well-translated. The game runs because hand-written C++ was wired around translated pieces until the result looked like a game.**

**Total: 31 items. ✅ Resolved/Removed: 10. 🔶 Partial: 1. 🔶 Needs work: 20.**


## F-32: WAV Playback Substituted for JT082 (initializer restored 2026-10-02)

**Location:** formerly `src/seg7.cpp::func_jt082`; now `Mac_PlayDiagnosticSound`.
**Type:** Existing fabricated audio mapping, isolated from the recovered JT slot.
**Original ASM:** CODE 7 0x011C-0x0B3E has no sound traps or sound argument.
It initializes sixteen movement-table records used by CODE 8 0x0D36/0x2076.
The old differential drive tested a separate sixteen-byte surrogate and patched
out the allocation callee; it did not validate the production WAV body.

**Resolution:** Restored the no-argument JT082 table initializer with generated
static native data checked against original bytes. The full A5/heap oracle
executes unchanged JT082 and 0x001C, with independent allocation cursors.
Existing guessed sound call sites now name `Mac_PlayDiagnosticSound`; its
entry guard rejects authentic mode before host audio access. These calls and
the guessed channel/volume map remain diagnostic fabrications to replace with
original sound events. JT082 and its allocator also guard authentic entry
because the scratch allocation surrogate is not a proven live Macintosh
memory runtime. Restoring the initializer does not certify natural startup.


## F-33: Diagnostic Startup Display-Pitch and Base Substitution

**Location:** src/seg5.cpp::func_seg5_0x244E, unresolved 0x267E pointer chain.
**Type:** Existing fabricated fallback values, now explicitly classified.
When device/port pointers cannot be read from mapped Macintosh records, the
native route substitutes pitch 40 and scratch bases +0x200/+0x240. The original
reads PixMap row sizes and addresses; it has no such fallback.

**Status:** Authentic entry rejects before startup mutation. The separate
mapped colour-port/table extraction matches the original with declared fixtures;
ordinary startup still bypasses it because memory ownership is unresolved.
Remove this fallback only after real device/port allocations and the colour
startup chain are connected. A forced capture cannot retire it.


## F-34: Diagnostic Monochrome Port Allocator and Skipped QuickDraw

**Location:** src/seg4.cpp::func_jt046, CODE 4 0x022C-0x02C2.
**Type:** Existing known-partial implementation, quarantined from authentic.
The native scratch allocator bounds allocations and clears NewPtr storage;
GetPort/OpenPort/RectRgn/EraseRect/SetPort behavior is omitted. The original
performs those operations and uses non-clear NewPtr. Misleading trap labels
and the claim of complete mirroring have been corrected.

**Status:** Direct authentic entry rejects before state mutation. A process-exit
observer verifies unchanged full A5, scratch storage, and allocation cursor.
The legacy drive checks only one A5 LONG and D0, with the low-memory error
branch disabled. Its unused JT063 patch has been removed. No monochrome
runtime claim is made, and B&W is outside the v1 colour release target.


## F-35: Diagnostic Null Offscreen Ports and Wrong Monochrome Pointer Copy

**Location:** formerly func_seg5_0x1EAA; null ports now isolated in
src/seg5.cpp::initialize_diagnostic_offscreen_placeholder, called by partial
0x244E startup only. Authentic entry rejects before placeholder mutation.
**Type:** Existing null-port substitution quarantined, not retired from previews.
The previous body wrote zero to both port slots, skipped creation/QuickDraw,
and copied A5-0x1374 to -0x1370 in colour mode. The original colour caller
creates both ports and never makes that copy. The wrong copy is removed from
both the recovered caller and diagnostic placeholder.

**Status:** The native colour caller invokes real JT044 twice and exposes
explicit mapped QuickDraw/JT048 boundaries. Sixty-four full-A5/owned-heap
cases match unchanged original code to the real JT048 entry. Its missing
runtime, unmapped storage and monochrome probes reject before mutation.
Ordinary diagnostic startup has no port owner and now names its F-35
placeholder explicitly instead of silently invoking a different 0x1EAA body.
Original picture/QuickDraw effects and natural startup remain unverified;
forced previews cannot certify this path. All authentic entries stay blocked.

## F-36: Diagnostic Six-Argument Picture Preview

**Status: quarantined, authentic blocked.** The former host-authored JT048
substitution has a six-argument interface, adds 128 to the resource index,
and skips the original port/resource lifecycle. It is now explicitly named
Mac_DrawDiagnosticPicture and guards authentic entry before accessing host
resources. Existing diagnostic callers retain preview behavior under that
name; they are not recovered original call sites or release evidence.

The actual JT048 slot is a separately recovered four-argument routine with
absolute PICT master-pointer access, wrapped signed centering, exact resource
ID and explicit port/draw/release callbacks. Its default provider is absent
and authentic entry remains blocked because actual QuickDraw/resource effects
are unverified. See docs/picture-contract.md for 2,020 bounded cases and 64
completed offscreen compositions. No resource/pixel authenticity is claimed.
