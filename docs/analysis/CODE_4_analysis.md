# CODE 4 Analysis — Complete

**Date:** 2026-04-19
**Status:** Complete — major systems identified
**Annotated:** `disassembly/annotated/CODE_4.asm` (18 functions, 18,014 bytes)

---

## Executive Summary

CODE 4 is the **entity and wave management system**. It handles:
1. Enemy wave initialization (9 enemies per wave)
2. Enemy entity slot management (position, health, velocity)
3. Sprite/PICT blitting
4. HUD text rendering (score, fuel, wave number)

All gameplay logic is invoked via the shared **jump table dispatch** — there are no static cross-segment calls. CODE 4 is loaded on demand and called through `JSR (A5, d1.w)`.

---

## Three Entity Arrays

The A5 world manages three separate entity pools:

| Array | A5 Offset | Stride | Count | Purpose |
|-------|-----------|--------|-------|---------|
| `kProjectileArray` | -0x2C90 | $54 (84 bytes) | 9 | Player projectile slots |
| `kSecondaryArray` | -0x2D84 | $76 (118 bytes) | 9 | Ship / player entity slots |
| `kEnemyArray` | -0x259C | $24 (36 bytes) | 20 | Enemy entity slots |

Note: These offsets are already named in `globals.h` — the analysis confirmed their correctness.

---

## Enemy Entity Slot Layout ($54 bytes per slot)

Derived from `jt039` initialization code (offset 0x15C8) and `seg4_0x03A6`:

| Offset | Field | Size | Description |
|--------|-------|------|-------------|
| $20 | `active` | byte | 1 = enemy present |
| $21 | `flags` | byte | state flags |
| $22 | `flags` | byte | state flags |
| $24 | `x_pos` | word | X position (pixels) |
| $26 | `y_pos` | word | Y position |
| $2C | `x_vel` | word | X velocity |
| $30 | `y_vel` | word | Y velocity |
| $32 | `health` | word | set to 0x64 (100) on init |
| $34 | `max_health` | word | set to 0x64 (100) |
| $36 | `flags` | byte | flag field |
| $37 | `flags` | byte | flag field |
| $3C | `width` | word | sprite width |
| $3E | `height` | word | sprite height |
| $40 | `type` | word | enemy type ID |
| $4C | `state` | word | AI state |
| $4E | `timer` | word | AI timer |
| $50 | `data` | long | type-specific data (e.g., flight path index) |

---

## Key Functions

### jt039 (offset 0x15C8) — Wave Initialization

**The main enemy wave setup function.**

```
- Initializes 9 enemy slots at base A5-0x2C3C, stride $54
- Sets health = 100 (0x64) for each slot
- Sets active = 1 for each slot
- Clears wave tracking counters at -0x1396, -0x1394, -0x1392, -0x1390
- Calls seg4_0x03A6 15 times (per-enemy AI init)
- Conditional logic based on game state at -0x22CA(a5)
```

### seg4_0x03A6 (called by jt039) — Per-Enemy AI Init

**Called 15 times per wave** (9 enemies + 6 additional slots for other entity types).

Key operations:
- Computes screen-relative position: `enemy_index * 0x58 + offset`
- Reads screen dimension globals: `-0x2E00`, `-0x2DFC`, `-0x2E02`, `-0x2DFE`
- Stores x_pos at `$24(a4)`, x_vel at `$2C(a4)`
- Enemy slot index determines starting position and formation

### jt042 (offset 0x3E02) — HUD Text Rendering

**Draws score, fuel, wave number, and status text.**

Uses:
- `_DrawString` via A-trap 0xA884
- `_TextWidth` / `_StringWidth` for centering
- `_BlockMoveData` to copy string data
- Region calls (`_OpenRgn`, `_RectRgn`, `_InsetRgn`) for clipping
- Reads text content from A5 globals

This is what renders the HUD panel content — wiring this up is M2.

### jt051 (offset 0x0000) — Sprite Blitting

**Copies pixel data from offscreen buffer to screen.**

Uses:
- `_CopyBits` (A-trap 0xA8EC) — the main blit operation
- `_SetCPixel` for direct pixel writes
- Reads from GrafPort structure at A5 offset

### jt048 (offset 0x02E0) — Picture Loading

**Loads and draws PICT resources.**

Uses:
- `_GetPicture` — load a PICT resource by id
- `_DrawPicture` — decode and draw PICT
- `_ReleaseResource` — cleanup

Called when rendering the game chrome / playfield.

---

## A5 Offsets Used by CODE 4

| Offset | Name | Description |
|--------|------|-------------|
| -0x2C3C | (unnamed) | Enemy slot working area base |
| -0x2C90 | `kProjectileArray` | Player projectile array |
| -0x2D84 | `kSecondaryArray` | Ship/player entity array |
| -0x259C | `kEnemyArray` | Enemy entity array |
| -0x2E00 | `kScreenTop` | Screen top boundary |
| -0x2DFC | `kPlayfieldWidth` | Playfield width |
| -0x2E02 | `kScreenLeft` | Screen left boundary |
| -0x2DFE | `kPlayfieldHeight` | Playfield height |
| -0x155C | `kAnimState` | Animation state |
| -0x22CA | (unnamed) | Game state flag (wave type?) |
| -0x1396..-0x1390 | (unnamed) | Wave tracking counters |
| -0xEAE, -0xEAA, -0xEA6, -0xEA2 | (unnamed) | Near-A5 data pointers |

---

## Calling Convention

All CODE 4 functions use the standard Mac jump table convention:

```
Parameters on stack (from caller):
  $8(a6)   = arg1 (often an index or handle)
  $c(a6)   = arg2
  $10(a6)  = arg3
  $14(a6)  = arg4
  $18(a6)  = arg5
  $1c(a6)  = arg6

Return: result in D0 or A0 depending on function
Jump table dispatch via: JSR (A5, d1.w)
```

---

## Open Questions

1. **Enemy types** — How are different enemy types differentiated? The type field at $40 likely indexes into a type table
2. **Flight paths** — How are enemy movement patterns stored? Likely data tables in the CODE segment or DATA resource
3. **Enemy shooting** — Projectile spawning for enemies is probably in another CODE segment (not CODE 4)
4. **Wave progression** — How does difficulty increase? The -0x22CA flag likely selects wave variants
5. **Player entity** — The player ship is in kSecondaryArray, but how is it controlled?

---

## Next Steps for Implementation

1. **Implement jt039** — wire up wave initialization in `seg4.cpp`
2. **Implement jt042** — connect HUD text rendering (M2 priority)
3. **Implement seg4_0x03A6** — per-enemy AI setup
4. **Map complete enemy struct** — add named fields to entity reading code
5. **Find enemy projectile code** — likely in CODE 8 or another segment
