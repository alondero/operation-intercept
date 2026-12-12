# Operation Intercept — Project Assessment & Remediation Plan

> **Historical snapshot notice (2026-09-04):** This assessment records the
> 2026-05 planning baseline and is not the current release scorecard. Several
> figures and architectural assumptions below were superseded by the evidence
> in [`docs/authenticity-audit-2026-09-03.md`](authenticity-audit-2026-09-03.md)
> and the generated `scripts/authenticity_gate.py` report. In particular,
> cited-instruction coverage is not behavioral completion, and the main screens
> are PICT-plus-ASM compositions rather than an undiscovered DLOG/DITL family.

> **Date:** 2026-05-15
> **Status:** Active static recompilation project — authentic port in progress
> **Updated from:** Initial prototype assessment (2026-04-23)

---

## 1. What We Are Building

A **faithful static recompilation** of *Operation Intercept*, a Mac System 6/7-era space shooter, into a native Windows x86-64 SDL2/C++ executable.

"Faithful" means: every behavior in the running binary is traceable to a specific instruction in the original 68k disassembly. Where platform adaptation is required (keyboard replacing mouse, Mac Toolbox → SDL2), it is explicitly documented.

**This is not a clone, a remake, or an homage.** It is a mechanical translation of the original binary's logic, compiled for a different platform.

---

## 2. What We Have

### Codebase Metrics

| Metric | Value |
|--------|-------|
| C++ source | ~7,560 lines across 9 `.cpp` files |
| Original ASM | ~1MB across 6 CODE segments |
| Translation ratio | ~1:137 (dense 68k → C++) |
| Functions | 151 declared JT functions across 6 CODE segments |
| CODE segments | CODE 1, 2, 4, 5, 7, 8 (no CODE 3 or CODE 6) |

### Per-Segment Status

| CODE | Size | Functions | Translated | Stubbed | Notes |
|------|------|-----------|------------|---------|-------|
| 1 | 11,878B | 10 | 10 | 3 (division helpers) | ✅ Complete |
| 2 | 183,663B | 24 | 24 | 2 (GrowWindow/A162 traps) | ✅ Complete |
| 4 | 218,173B | 18 | 18 | Mac Toolbox stubs | ✅ Complete |
| 5 | 376,389B | 69 | ~55 | ~14 (dialog/menu stubs) | 🔶 80% — major stubs remain |
| 7 | 31,761B | 4 | 4 | None | ✅ Complete |
| 8 | 213,865B | 26 | 26 | ~5 (session/state stubs) | 🔶 90% — some partial |

**Overall estimated faithful translation: ~60-70% (OUTDATED — 2026-05-20)**
**Updated estimate:** Integration layer substantially invented. Leaf functions (CODE 1, 2, 4, 7) are well-translated. The game runs because hand-written C++ was wired around the translated pieces until the result looked like a game.

This metric counts functions with C++ counterparts, not behavioral fidelity. The gap between "has a C++ function" and "behaves exactly like the original" is significant.

---

## 3. Falsification Assessment

18 falsification items tracked in `docs/falsification-catalog.md`.

### ✅ Resolved (4)
- F-1: Player input → direct A5 writes (no more sync block)
- F-2/F-3: Sync blocks eliminated
- F-14: Debug SDL check removed

### 🔶 As-Is — Added Game Mechanics (2)
- **F-4**: Projectile-enemy collision in `func_seg8_0x2076` — **added game mechanic**, not in CODE 8 ASM. Original `func_seg8_0x12BA` provides collision but reads stale projectile positions due to game loop ordering.
- **F-5**: Player HP decrement on enemy collision — **added game mechanic**, not in `func_seg8_0x0E70` ASM. Original only deactivates enemy; HP system appears absent from this function.

### 🔶 Needs Work (11)
- **F-6**: Wave cycle 1→2→4→5→1 skips types 3, 6, 7 (incomplete translation)
- **F-8 through F-13, F-15 through F-18**: Platform adaptations and test harness artifacts needing documentation

### 🔶 Critical Gaps (2 major)
- **F-9**: Conflicting playfield dimensions (F-8=446×316, F-9=488×570) — relationship undocumented
- **Menu state machine**: The 0x387E–0x3AD0 region (~690 bytes) replaced with hand-written C++ — original behavior lost

---

## 4. Known Gaps by System

### 🔴 Critical — Breaks Core Gameplay Loop

**Enemy-player HP system (F-5):** Player HP decrement is added logic. Original game may have used a **lives-based system** (fixed lives, full ship deactivation on death) rather than per-hit HP tracking. **Gap:** No lives/continue system found in CODE 8 ASM.

**Game loop ordering:** `func_seg8_0x1EF4` (enemy AI + projectile collision) runs BEFORE `func_seg8_0x2076` (projectile movement). `func_seg8_0x12BA` always sees stale projectile positions. F-4 partially compensates.

**Wave cycle (F-6):** Only 4 of 7 wave types accessible. `func_jt039` handles all 7 types but our advancement cycle skips 3, 6, 7.

### 🟠 Medium — Degrades Intended Experience

**Menu state machine:** ~690 bytes at CODE 8 offset 0x387E–0x3AD0 replaced with hand-written C++. Menu keyboard navigation works, but exact Mac menu behavior (timing, animation sequences, sound triggers) is unverified.

**Projectile-enemy collision:** `func_seg8_0x12BA` is faithfully translated but reads stale positions. F-4 adds current-frame collision as a workaround.

**DLOG/DITL dialog system:** Mac Dialog Manager (WIND/DLOG resources, button/item hit testing) never implemented. `Mac_GetNewWindow` returns a sentinel. Mouse clicks in menus don't work.

**Enemy projectiles:** `func_seg8_0x1ABA` is a stub placeholder — enemy projectile spawning is not implemented.

**B/W rendering path:** `func_seg8_0x2D86` not translated — color path only.

**14-key keyboard mapping:** Most Mac keycodes silently fail. Menu hotkeys work; in-game controls limited to arrows, Space, Return, Escape.

### 🟡 Low — Technical Debt

**F-8/F-9 conflicting playfield dimensions:** Two different dimension sets in different contexts — relationship and intent undocumented.

**A5 hybrid architecture:** Entity struct typed fields exist but all code uses raw offsets. Entity helpers are dead code.

**~5 stub JT functions:** `func_jt068`, `func_jt074`, `func_jt061`, `func_jt070`, `func_jt055` in critical state-transition paths — marked as stubs with no original ASM translation.

---

## 5. What IS Faithfully Translated (Working Well)

- ✅ Enemy AI (`func_seg8_0x0E70`, `func_seg8_0x12BA`) — high-quality decompilation
- ✅ Enemy flight/subsidiary spawning — `func_seg8_0x0802`, `func_seg8_0x1E60`
- ✅ Wave initialization (`func_jt039`) — correctly handles all 7 wave types
- ✅ Projectile movement and cleanup — fully in `func_seg8_0x2076`
- ✅ Player input → direct A5 writes (F-1 refactor)
- ✅ CODE 2 blitter functions (22 functions)
- ✅ All CODE 4 functions (9/9)
- ✅ Sound system via SDL_mixer
- ✅ Ship selection PICT rendering
- ✅ A5 world map (entity arrays, offsets, constants)

---

## 6. Vertical Slices for Completion

### Slice V1: Collision System Truth (1-2 weeks)
**Goal:** Resolve F-4 and F-5 as faithfully translated systems

1. Search CODE 1 / CODE 2 ASM for:
   - Projectile-enemy AABB collision that uses current-frame positions
   - Player lives/HP/lives management system
   - Any writes to `kSecondaryArray + 0x1a` (HP field) outside of initialization
2. Fix game loop ordering: move projectile movement before `func_seg8_0x1EF4`
3. Remove F-4 if ordering fix makes it redundant
4. Find or reconstruct original lives system; remove F-5 if lives-based system found

**Deliverable:** Collision system is faithful translation, not added logic. F-4/F-5 eliminated or properly documented as platform adaptations.

---

### Slice V2: Complete Wave System (1 week)
**Goal:** Resolve F-6

1. Investigate `func_jt039` to confirm it does NOT auto-advance wave type
2. Extend wave cycle to 1→2→3→4→5→6→7→1 OR document why 3, 6, 7 are skipped in the original
3. Verify each wave type produces correct enemy formations and behaviors

**Deliverable:** All 7 wave types accessible. Wave system 100% faithful.

---

### Slice V3: Menu State Machine (2-3 weeks)
**Goal:** Translate the untranslated 0x387E–0x3AD0 region

1. Read CODE 8 ASM at 0x387E–0x3AD0 line by line
2. Implement each function in C++ replacing the hand-written menu state machine
3. Verify menu timing, animation sequences, and sound triggers match original

**Deliverable:** Menu state machine is faithful translation. All menu hotkeys, transitions, and animations match original Mac behavior.

**Risk:** This is the highest-effort remaining task. The original code is dense 68k sprite math. Estimated 2-3 weeks for one person.

---

### Slice V4: Dialog & Item System (1-2 weeks)
**Goal:** Make items work and dialogs interactive

1. Implement `func_seg8_0x0656` item pickup effects fully (currently health/score increments are the main gap)
2. Stub or implement mouse handling for menu dialogs
3. Clarify F-8/F-9 playfield dimension relationship

**Deliverable:** Item pickups apply correct effects (fuel, weapons, shields). Dialog system has at least keyboard interactivity.

---

### Slice V5: Polish & Platform Parity (on-going)
**Goal:** Close the gap to complete platform parity

1. Extend SDL keyboard mapping beyond 14 keys
2. Implement B/W rendering path (`func_seg8_0x2D86`)
3. Implement enemy projectile spawning (`func_seg8_0x1ABA`)
4. Document all platform adaptations (F-8 through F-18)

**Deliverable:** Game runs without visible platform artifacts. Keyboard fully functional.

---

## 7. Architectural Guidance

### Keep These Patterns
- **A5 world as flat byte array** with big-endian helpers — models original Mac memory correctly
- **Direct C++ function calls** replacing `JSR (A5, d1.w)` dispatch — correct for static recompilation
- **Pomme for Mac Toolbox shims** — appropriate abstraction
- **A5 offsets as named symbolic constants** — maintainability
- **Separate entity arrays** (kEnemyArray, kProjectileArray, kSecondaryArray) — matches original Mac data layout

### Fix These Patterns
- **Entity struct helpers** (`Entity::x_pos()`, etc.) are dead code — either use them consistently or remove them
- **Hybrid A5World struct** mixes raw bytes, unused types, and pure constants — consider separating into:
  - `MacMemory` (raw byte array + endian helpers)
  - `A5World` (pure symbol constants with no backing storage)
- **~690 bytes of "partial translation"** in `func_jt087` — this should be treated as a known gap, not a TODO
- **F-4/F-5 as ADDED GAME MECHANICS** should be moved to a separate `added_mechanics.cpp` file with clear comments about provenance — keeps faithful translation audit trail clean

### On "Starting Again"

**Not recommended.** The A5 world map, entity array layouts, calling conventions, Pomme integration, and build system represent months of recovered knowledge. Discarding them to "start from the disassembly" would cost 4-8 weeks and produce the same result: hand-written C++ approximating the original behavior, because the original collision system used a different paradigm.

The honest path forward is: **complete the translation**, not restart it.

---

## 8. Audit Trail

| Document | Purpose |
|----------|---------|
| `docs/falsification-catalog.md` | Tracks all non-ASM code with provenance status |
| `docs/collision-system-analysis.md` | Documents the 4 collision systems and their fidelity |
| `docs/analysis/CODE_*_analysis.md` | Per-segment deep dives |
| `docs/analysis/CODE_4_analysis.md` | Entity array layouts, wave system |
| `memory/reference_*.md` | Recovered knowledge about A5 offsets, function signatures |
| `disassembly/annotated/CODE_*.asm` | Ghidra output with original instruction-level annotations |

**The goal:** Any question about what a piece of code does or where it came from can be answered by tracing back through this chain:
```
C++ source → falsification catalog entry → (if platform adaptation) platform docs
                           → (if faithful) disassembly/annotated/CODE_*.asm line reference
```

---

## 9. Immediate Next Steps (This Session)

1. ✅ Falsification catalog corrected (F-4/F-5 reclassified as ADDED GAME MECHANICS)
2. ✅ Collision system analysis written
3. 🔶 This assessment document written
4. 🔶 Update `nextsessionprompt.md` with current state
5. 🔶 Choose Slice V1, V2, or V3 as focus for next session
