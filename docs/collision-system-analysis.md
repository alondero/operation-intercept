# Collision System Analysis — Operation Intercept

> **Date:** 2026-05-15
> **Purpose:** Document the original Mac game's collision architecture vs. our C++ port's collision systems, clarifying what is faithful translation vs. added game logic.

---

## Overview

The original Mac *Operation Intercept* has **three distinct collision/proximity systems**:

1. **Enemy-vs-player collision** — handled in `func_seg8_0x0E70` (CODE 8 offset 0x0E70)
2. **Projectile-vs-enemy collision** — handled in `func_seg8_0x12BA` (CODE 8 offset 0x12BA)
3. **Ship-item pickup** — handled in `func_seg8_0x0656` (CODE 8 offset 0x0656)

Our C++ port added a **fourth** system:
4. **F-4 projectile-enemy collision (current-frame)** — added in `func_seg8_0x2076` (seg8.cpp:1468–1484) and F-5 HP system (seg8.cpp:875–891)

---

## System 1: Enemy-vs-Player Collision (`func_seg8_0x0E70`)

**Location:** CODE 8 offset 0x0E70, ~1098 bytes
**C++ port:** `src/seg8.cpp:826–1000` (`func_seg8_0x0E70`)

### What the Original ASM Does

1. Iterates over all 9 ship slots in `kSecondaryArray` (stride $76)
2. Guards: skip if shield timer (+0x70) != 0, skip if active flags (+0x04, +0x4a) == 0
3. **4-way AABB check:**
   - `enemy_x < ship_x + ship_width` (enemy left of ship right edge)
   - `enemy_x > ship_x_far` (enemy right of ship left edge)
   - `enemy_y + 0xB < ship_y` (enemy top above ship bottom)
   - `enemy_y > ship_y_far` (enemy bottom below ship top)
4. On hit: `clr.b (a0)` — deactivates the enemy
5. Calls QuickDraw sprite blit traps ($7a × 2) for visual effect
6. Computes erratic movement offset (clamped to screen bounds)
7. Writes damage animation state to ship's secondary record

### What Our C++ Port Added (F-5)

```cpp
// Read health from ship structure (offset +0x1a)
int16_t ship_hp = (int16_t)g_a5.read16(shipBase + 0x1a);
if (ship_hp > 0) {
    ship_hp--;
    g_a5.write16(shipBase + 0x1a, ship_hp);
    g_a5.write32(shipBase + 0x70, 60);  // invincibility timer
    func_jt082(3);  // damage sound
    if (ship_hp == 0) { /* deactivate ship */ func_jt082(5); }
}
```

**This HP decrement is NOT in the original ASM.** The original only deactivates the enemy (`clr.b (a0)`), triggers sprite blits, and calculates erratic movement. No `subq.w #1, $1a(a2)` instruction exists in the function's disassembly.

### Implications

The original Mac game did NOT use per-hit HP decrement. Possible explanations:
- **Lives-based system:** Player had N lives; losing a life triggered a full ship deactivation + respawn, not gradual HP loss
- **Health elsewhere:** HP may have been decremented by a different system (e.g., fuel drain, enemy bullets — none currently found in CODE 8)
- **Different death paradigm:** The "game over" state may have been triggered when all N ships were deactivated, not by HP reaching zero

The F-5 HP system is an **authentic reconstruction** of what "makes gameplay work" but is not traceable to a specific instruction in the disassembly.

---

## System 2: Projectile-vs-Enemy Collision (`func_seg8_0x12BA`)

**Location:** CODE 8 offset 0x12BA, ~820 bytes
**C++ port:** `src/seg8.cpp:1005–1171` (`func_seg8_0x12BA`)

### What the Original ASM Does

1. Loops through 9 projectile slots in `kProjectileArray` (stride $54)
2. Guards: active flag (+0x20) != 0, collision-live flag (+0x21) != 0
3. **AABB check:** enemy (x, y) point vs projectile rect at +0x00/+0x10 (x/x_far) and +0x04/+0x14 (y/y_far)
4. On hit: deactivates enemy (`clr.b`), calls screen-clamp function for erratic offset
5. Updates sprite position from history cache
6. Advances animation frames via per-projectile counter system
7. Calls `func_seg8_0x17BA` (projectile cleanup) with the projectile index

### What Our C++ Port Does

Faithful translation. The C++ matches the ASM closely — the function is considered one of the best-translated pieces of CODE 8.

### The Ordering Problem

`func_seg8_0x12BA` runs inside `func_seg8_0x1EF4`, which is called **before** `func_seg8_0x2076` (projectile movement) in the game loop:

```
Game Loop (func_jt087):
  → func_seg8_0x25E0()    — sprite rendering
  → func_seg8_0x1EF4()    — enemy AI + calls func_seg8_0x12BA  ← collision check here (STALE projectile positions)
  → func_seg8_0x22A2()     — ship processing
  → func_seg8_0x2076()    — projectile movement (UPDATED positions)
```

Since `func_seg8_0x12BA` sees projectile positions from the **previous frame**, fast-moving projectiles can pass through enemies without triggering a hit. This is a **structural ordering bug in the original game loop**, not something we introduced.

---

## System 3: F-4 — Current-Frame Projectile-Enemy Collision

**Location:** `src/seg8.cpp:1468–1484` (inside `func_seg8_0x2076`, after projectile position update)
**Type:** ADDED GAME MECHANIC — no equivalent in CODE 8 ASM

### What It Does

```cpp
for (int e = 0; e < 20; e++) {
    int32_t ebase = A5World::kEnemyArray + e * 0x24;
    if (g_a5.read8(ebase) == 0) continue;
    // AABB: projectile [x, x+4] vs enemy [ex, ex+18], [y, y+8] vs [ey, ey+13]
    if (proj_x + 4 > ex && proj_x < ex + 18 && proj_y + 8 > ey && proj_y < ey + 13) {
        g_a5.write8(ebase, 0);
        func_seg8_0x17BA(d7);
        func_jt082(1);
        break;
    }
}
```

### Why It Was Added

`func_seg8_0x12BA` (running from the previous frame's positions) frequently misses fast projectiles. F-4 provides a **second collision check** using current-frame positions, catching hits that the original collision system missed.

### Relationship to `func_seg8_0x12BA`

F-4 is **NOT** `func_seg8_0x12BA` reimplemented. It uses different hitbox dimensions (4×8 vs 18×13), runs after position update vs before, and deactivates enemies differently. It is additive, not a replacement.

### Proper Fix (Future)

Reorder the game loop so projectile movement happens before `func_seg8_0x1EF4` → `func_seg8_0x12BA`. Then F-4 becomes redundant and can be removed.

---

## System 4: Ship-Item Pickup (`func_seg8_0x0656`)

**Location:** CODE 8 offset 0x0656, 428 bytes
**C++ port:** `src/seg8.cpp:432–495` (`func_seg8_0x0656`)

### What It Does

1. Checks 2 item slots per ship (array at -0x1606, stride 42 bytes)
2. AABB check: item rect vs ship rect
3. On hit: plays sound, deactivates item, applies effect by type:
   - Type 0/1: weapon upgrade (duration 600)
   - Type 2: fuel = 100
   - Type 3/4: score += 400/500, count++, ships++
   - Type 5: weapon 4, duration 300
   - Type 6: shield, timer 600

### Status

**Faithfully translated.** No added mechanics, no ordering issues. This function is working correctly.

---

## Entity Array Summary

| Array | A5 Offset | Stride | Elements | Used In |
|-------|-----------|--------|----------|---------|
| `kEnemyArray` | -0x259c | $24 | 20 | Systems 1, 2, 3 |
| `kProjectileArray` | -0x2c90 | $54 | 9 | Systems 2, 3 |
| `kSecondaryArray` | -0x2d84 | $76 | 9 | System 1 |
| `kItemArray` | -0x1606 | $2a | 2 per ship | System 4 |
| `kEnemyWorkingBase` | -0x2c3c | $54 | 9 | Wave init only |

---

## Key Finding: HP Field Location

Player HP is stored at **`kSecondaryArray + 0x1a`** (16-bit word). Ships are initialized with HP = 3 (per `seg8.cpp:1971-1973` and `seg8.cpp:2282`).

The F-5 HP decrement at `shipBase + 0x1a` uses the correct offset. The issue is that **no instruction in `func_seg8_0x0E70` ASM decrements this field** — the original collision handler only deactivates the enemy and plays sprites.

---

## Conclusion

| System | Faithfulness | Notes |
|--------|-------------|-------|
| Enemy-player collision geometry | ✅ HIGH | AABB checks faithfully translated |
| Enemy-player damage (F-5) | ❌ ADDED | HP decrement not in original ASM |
| Projectile-enemy collision (func_seg8_0x12BA) | ✅ HIGH | Faithfully translated, but stale positions due to game loop ordering |
| F-4 current-frame collision | ❌ ADDED | Band-aid for game loop ordering; not in original |
| Ship-item pickup | ✅ HIGH | Fully faithful |

**Recommendation:** Maintain F-4 and F-5 as documented ADDED GAME MECHANICS. In a future session, investigate the game loop reordering to potentially eliminate F-4, and search CODE 1/CODE 2 for the original lives/HP management system.