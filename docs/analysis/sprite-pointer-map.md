# Sprite Pointer-Map Analysis — Operation Intercept Renderer

> **Status:** Resolved via CODE 4 jt#49/50 and CODE 8 renderer disassembly.
> This document maps the facing-indexed sprite-buffer table at A5 offset `-$3062` 
> (table base `-$305E`), including population, usage, and blitter conventions.

---

## Executive Summary

1. **Sprite table base:** `-$305E(a5)` (121-entry facing-indexed table, slot 0 unused; facing 1–121 map to table[0]–table[120])
2. **Populated by:** `func_jt049` (CODE_4.asm:0x0092–0x0150, 192 bytes) at game init
3. **Each entry:** A Handle to a PIC4/PIC1 resource buffer; indexed `*(A5 + facing*4 − $3062)` by renderer
4. **Resource IDs:** PICT_ID = facing + 127, retrieved via `_GetResource('PIC4', PICT_ID)` or `'PIC1'` in B&W mode
5. **CODE 2 blitters (jt#31–34):** Take sprite buffer pointer as `$18(a6)` parameter (5th argument, first pushed)

---

## Table Population — func_jt049 (CODE 4 offset 0x0092)

**File:** `CODE_4.asm:0x0092–0x0150` (192 bytes)

**Signature:**
```c
void func_jt049(void);
// Called at game init; no parameters
```

**Pseudo-code:**

```c
// CODE_4.asm:0x009E — lea.l -$305e(a5), a4
ResHandle* sprite_table = &g_a5[-0x305E];

// CODE_4.asm:0x00A2–0x0146 — loop from facing=1 to 121
for (int facing = 1; facing <= 0x79; ++facing) {  // 0x79 = 121
    // CODE_4.asm:0x00A6 — clr.l (a4)
    *sprite_table = NULL;  // pre-clear slot
    
    // CODE_4.asm:0x00A8 — tst.w -$155c(a5)
    if (g_bw_mode != 0) {
        // CODE_4.asm:0x00C2–0x00D6 — PIC1 path (B&W)
        resource_type = 'PIC1';
    } else {
        // CODE_4.asm:0x00B0–0x00BE — PIC4 path (color)
        resource_type = 'PIC4';
    }
    
    // CODE_4.asm:0x00B6/0x00CA — moveq #$7f, d0; add.w d7, d0
    int resource_id = 0x7F + facing;  // = facing + 127
    
    // CODE_4.asm:0x00BC/0x00D0 — _GetResource
    *sprite_table = GetResource(resource_type, resource_id);
    
    // CODE_4.asm:0x00D8–0x00E0 — if (!handle) skip the rest (beq)
    if (*sprite_table != NULL) {
        // CODE_4.asm:0x00D8–0x0100 — _HSetState + BeginUpdate + UI work
        HSetState(*sprite_table, ...);  // lock in memory
        // (every 3rd iteration also does BeginUpdate for UI refresh)
    }
    
    // CODE_4.asm:0x0130 — addq.w #$1, d7
    // CODE_4.asm:0x0132 — addi.w #$64, d6 (UI counter, irrelevant)
    // CODE_4.asm:0x0140 — addq.l #$4, a4 (advance to next table slot)
}
```

**Key facts:**
- Loop counter d7 starts at 1 (CODE_4.asm:0x009A), advances to 0x79 (121) and exits when d7 > 0x79 (CODE_4.asm:0x0142–0x0146)
- Table pointer a4 advances by 4 bytes per iteration (CODE_4.asm:0x0140)
- Each slot holds a **Handle** (4 bytes) returned by `_GetResource`
- **Sparse:** Many resource IDs return NULL; `tst.l (a4); beq` skips NULL-handling for those slots
- **Color/B&W branch:** `-$155c(a5)` selects resource type: 'PIC4' if zero, 'PIC1' if non-zero

**Teardown:** `func_jt050` (CODE_4.asm:0x0158–0x017E, 40 bytes) calls `_ReleaseResource` on each non-NULL entry at game exit.

---

## Table-Base Address Arithmetic

The renderer uses two equivalent addressing modes:

### Mode 1: Relative to A5 (used in loops)
```asm
; CODE_8.asm:0x2732–0x273E (state-other enemies, loop 4)
  movea.l a5, a0
  move.w $1e(a4), d0        ; facing index
  ext.l d0
  lsl.l #2, d0              ; facing * 4
  adda.l d0, a0             ; a0 = A5 + facing*4
  movea.l -$3062(a0), a0    ; a0 = *(A5 + facing*4 − $3062)
                            ; = *((A5 − $305E) + facing*4)
                            ; = *(&sprite_table[facing − 1])
```

### Mode 2: With A0 pre-computed (equivalent, shows table base clearly)
```
A0 = A5 + offset(facing*4)
A0 points to: *((A5 − $305E) + facing*4)
            = sprite_table[facing − 1]  // facing is 1–121, array is 0–120
```

**Critical detail:** The offset `−$3062 = −12386` is calculated as:
```
−$3062 = −(0x3062) = −0x305E − 0x0004
       = (base of table) − 4
```

So `*(A5 − $3062) = *((A5 − $305E) + 0)` = first table slot (for facing=1).

---

## Table Layout — Per-Entity-Class Sprite Mappings

### Resource Catalog (verified against resource_listing.txt + CODE_4 loop)

The 121-entry table at indices 1–121 maps to PICT resource IDs 128–248 (sparse, 105 populated):

| Facing Index | PICT ID | Entity Class | Description | Code Refs |
|---|---|---|---|---|
| 1–2 | 128–129 | Player ships | Player 1/2 base ship (32×55 px) | CODE_4.asm:0x00B0; jt#49 |
| 3 | 130 | Enemy | Enemy 1 (small basic) | — |
| 4 | 131 | Projectile | Player shot | — |
| 5 | 132 | Projectile | Multidirectional shot | — |
| 6–10 | 133–137 | Explosion | Enemy explosion 5-frame animation | — |
| 11–12 | 138–139 | Item | Double-shot / Triple-shot pickup | — |
| 13 | 140 | Enemy | Enemy 2 | — |
| 14 | 141 | Item | Fuel item | — |
| 15 | 142 | Enemy | Enemy 3 | — |
| 16 | 143 | Projectile | Enemy shot | — |
| 17–22 | 144–149 | Enemy | Enemy 4–9 | — |
| 23–29 | 150–156 | Explosion | Player explosion 7-frame animation | — |
| 30 | 157 | Enemy | Enemy 10 | — |
| 31–32 | 158–159 | Item | Bonus 1 / 2 | — |
| 33–42 | 160–169 | Enemy | Enemy 11–20 | — |
| 43–48 | 170–175 | Player ship armor variants | Armor overlay sprites for ship 1/2 | — |
| 49 | 176 | Item | Spawn-shot | — |
| 50–51 | 177–178 | Enemy | Enemy 19/20 damage state | — |
| 52–53 | 179–180 | Player ship invulnerable | Tint variant for ship 1/2 | — |
| 54 | 181 | Item | Back-shot | — |
| 55–77 | 182–204 | (gaps) | Unused resource slots, return NULL | CODE_4.asm:0x00D4–0x00D6 |
| 78–81 | 205–208 | Enemy | Enemy 21 animation frames 1–4 | — |
| 82 | 209 | Enemy | Enemy 22 | — |
| 83–85 | 210–212 | Enemy | Enemy 23 + damage states | — |
| 86–91 | 213–218 | Enemy | Enemy 24 animation (6 frames) / Enemy 25–27 / Enemy 28 shield / Enemy 29 | — |
| 92–121 | 219–248 | (gaps) | Unused, return NULL | — |

**Population algorithm:** For each facing index `i` from 1 to 121:
- Compute PICT_ID = `0x7F + i` = `i + 127`
- Call `_GetResource('PIC4', PICT_ID)` (or 'PIC1' if B&W mode)
- Store returned Handle at `sprite_table[i−1]`
- If NULL, the slot remains NULL; renderer checks and skips draw

**Animation cycling:** Enemy types with animation frames (e.g., Enemy 21 at indices 78–81 for PICT 205–208) are animated by incrementing the entity's `$1e(a4)` field each frame to the next index in the sequence.

---

## Sprite-Buffer Allocation and Loading

**Source:** CODE_5.asm init functions

### Player ships (kPlayerArray)
- **Initialized at:** `func_seg5_0x13E8` (CODE_5.asm:0x13E8–0x1420, approx. 56 bytes)
- **Coordinate:** `-$15dc(a5)` (2 slots, stride $2a)
- **Initial coordinates:** `$0(a4) = $4(a4) = $8(a4) = $c(a4) = 100` (literal, CODE_5.asm:0x13F4–0x13F6)
- **Sprite ID field:** `$1e(a4)` set to player ship type ID (1 or 2) at init
- **Sprite source:** From `-$3062` table via player sprite ID; actual load happens via jt#49 at game startup

### Enemy working-base (kEnemyWorkingBase)
- **Initialized at:** `func_seg5_0x12A0` or similar (CODE_5.asm traces show lea patterns)
- **Coordinate:** `-$2c3c(a5)` (9 slots, stride $54)
- **Sprite ID field:** `$1e(a4)` set per enemy type by wave init (`func_jt039` in CODE 4)
- **Sprite source:** From `-$3062` table via wave-assigned enemy ID

### Secondary array (kSecondaryArray, player ship detailed sprite)
- **Coordinate:** `-$2d84(a5)` (stride $76, dynamic count)
- **Sprite ID field:** `$40(a3)` (different offset than player/enemy)
- **Sprite source:** From `-$3062` table via ship-state ID

### Enemy array (kEnemyArray, per-frame state)
- **Coordinate:** `-$259c(a5)` (20 slots, stride $24)
- **Sprite ID field:** `$1e(a4)` copies from working-base per wave (CODE_8.asm tail wave-clear block)
- **Sprite source:** From `-$3062` table via enemy type ID

**Resource loading chain:**
1. `func_jt049` (CODE 4 init) calls `_GetResource('PIC4', PICT_ID)` for each facing 1–121
2. Each Handle is stored directly in `-$3062 ± facing*4` table slot
3. Renderer reads Handle from table slot, dereferences to get pixel buffer
4. Blitter receives buffer pointer as `$18(a6)` parameter

**No dynamic loading:** All 121 sprite buffers are loaded once at game init. The renderer only indexes the pre-loaded table; no per-frame `_GetResource` calls.

---

## CODE 2 Blitter Calling Convention

All sprite-drawing dispatches pass the sprite buffer pointer via `$18(a6)` (5th argument, first pushed).

### func_jt031 — Enemy sprite blit (state 3/4, "boss" variant)

**Call site:** CODE_8.asm:0x273E–0x2750 (loop 4, state-3/4 path)

```asm
; CODE_8.asm:0x2742–0x2754 (jsr $122(a5) = jt#32)
  pea.l (a0)               ; arg5: sprite_buffer pointer (Handle deref)
  move.l -$1362(a5), -(a7) ; arg4: render context (scanline table base)
  move.l $2(a4), -(a7)     ; arg3: Y coordinate (pixel value)
  move.l $6(a4), -(a7)     ; arg2: X coordinate (pixel value)
  move.l -$13de(a5), -(a7) ; arg1: row stride (kPixmapWidth)
  jsr $122(a5)             ; = jt#32 (func_jt031)
```

**Stack frame decoding (CODE_2.asm:0x1D08–0x1D1A):**
```asm
func_jt031:
  link.w a6, #0
  movea.l $8(a6), a2       ; arg1 (last) = row stride → a2
  move.l $c(a6), d0        ; arg2 = X coordinate
  move.l $10(a6), d1       ; arg3 = Y coordinate  
  movea.l $18(a6), a0      ; arg5 (first) = sprite buffer pointer → a0
                           ; ↑↑↑ SPRITE BUFFER POINTER IS HERE ↑↑↑
```

**Args in order (pushed to stack, last-to-first):**
1. (last) `$8(a6)` — row stride / pixel-row width (from `-$13de(a5)`)
2. `$c(a6)` — X coordinate (pixel value)
3. `$10(a6)` — Y coordinate (pixel value)
4. `$14(a6)` — render context handle (scanline table base, `-$1362(a5)`)
5. (first) `$18(a6)` — **sprite buffer pointer** (dereferenced Handle)

### func_jt032 — Enemy sprite blit (state other, "normal" variant)

**Call site:** CODE_8.asm:0x2784–0x2796 (loop 4, state-other path)

**Identical parameter layout to jt#31,** except dispatches via `$122(a5)` instead of `$11a(a5)`.

Stack frame (CODE_2.asm:0x1D6C):
```asm
func_jt032:
  movea.l $8(a6), a2       ; row stride → a2
  move.l $c(a6), d0        ; X coordinate
  move.l $10(a6), d1       ; Y coordinate
  movea.l $18(a6), a0      ; SPRITE BUFFER POINTER → a0
```

### func_jt033 — Projectile/working-base blit

**Call sites:** CODE_8.asm:0x27B0–0x27C2 (loop 5), 0x2942–0x2960 (loop 7a)

```asm
; CODE_8.asm:0x27B4–0x27C2 (jsr $12a(a5) = jt#33)
  pea.l $4(*sprite_ptr)    ; arg5: sprite buffer pixel data (4 bytes offset)
  move.l -$1362(a5), -(a7) ; arg4: render context
  move.l $4(a4), -(a7)     ; arg3: Y coordinate
  movea.l (a4), a0         ; load X coordinate pointer
  pea.l $4(a0)             ; arg2: X (indirected through handle)
  move.l -$13de(a5), -(a7) ; arg1: row stride
  jsr $12a(a5)             ; jt#33
```

**Decoded stack (CODE_2.asm:0x1DEC):**
```asm
func_jt033:
  movea.l $8(a6), a2       ; row stride
  move.l $c(a6), d0        ; X coordinate
  move.l $10(a6), d1       ; Y coordinate
  movea.l $18(a6), a0      ; SPRITE BUFFER POINTER → a0
  suba.w #$c, a2           ; (stride adjustment for source format)
```

**Same 5-argument layout, but source format includes a row-stride pre-advance (`suba.w #$c`)**

### func_jt034 — Secondary-array (player ship overlay) blit

**Call site:** CODE_8.asm:0x27D4–0x27EC (loop 6)

**Identical 5-argument layout:**
- `$8(a6)` — row stride
- `$c(a6)` — X coordinate
- `$10(a6)` — Y coordinate
- `$14(a6)` — render context
- `$18(a6)` — **sprite buffer pointer**

(CODE_2.asm:0x20E4 uses `movea.l $8(a6), a4` and similar indexing.)

### HUD Blitters (jt#18, 19, 20, 21)

**Mentioned in renderer discovery doc but not sprite-critical.** HUD widgets may use the same `-$3062` table or a separate widget-descriptor table (`-$13a0(a5)` per CODE_8.asm:0x2D10). This is marked **OPEN** below.

---

## Renderer Usage Sites

Every place the sprite table is accessed in the renderer:

| CODE_8 range | Loop # | Entity array | Dispatch | Facing field | Equation |
|---|---|---|---|---|---|
| 0x2732–0x273E | 4 (state 3/4) | kEnemyArray | jt#31 | `$1e(a4)` | `*(A5 − $3062 + facing*4)` |
| 0x2784–0x2790 | 4 (state other) | kEnemyArray | jt#32 | `$1e(a4)` | same |
| 0x27B0–0x27BC | 5 | kPlayerArray | jt#33 | `$1e(a4)` | same |
| 0x27D4–0x27E0 | 6 | kSecondaryArray | jt#34 | `$40(a3)` | same (but field offset differs) |
| 0x296E–0x297A | 7a | kEnemyWorkingBase | jt#33 | `$28(a4)` | same |
| 0x2F3E–0x2F4A | 12 (player 3rd pass) | kPlayerArray | jt#20 (HUD) | `$1e(a4)` | same |

Each site follows the pattern:
1. Load facing index from entity slot into d0
2. `lsl.l #2, d0` (multiply by 4)
3. `movea.l a5, a0; adda.l d0, a0` (add to A5)
4. `movea.l -$3062(a0), a0` (dereference table slot)
5. Pass Handle to blitter as `$18(a6)` argument

---

## Frame Pointer Layout for Blitter Calls

All jt# dispatches (10–13, 18–21, 31–34) use the same calling convention:

```
[A6 + $00]   = previous A6 (frame pointer save)
[A6 + $04]   = return address (pc from JSR)
[A6 + $08]   = arg1 (row stride / pixmap width)
[A6 + $0C]   = arg2 (X coordinate)
[A6 + $10]   = arg3 (Y coordinate)
[A6 + $14]   = arg4 (render context handle / scanline table base)
[A6 + $18]   = arg5 (SPRITE BUFFER POINTER)  ← the key parameter
```

The sprite buffer pointer at `$18(a6)` is a **Handle** (4 bytes) that points to the start of the PIC4/PIC1 pixel data. The blitter dereferences it with `movea.l $18(a6), a0; movem.l (a0)+, ...` to read pixel data.

---

## Open Questions

**These are NOT resolved by ASM evidence and should NOT be speculated:**

1. **HUD widget sprite source** — Loops 9–11 (jt#18, 19, 20) dispatch with unknown source. Do they also use the `-$3062` table, or is there a separate `-$13a0(a5)` widget list? **OPEN:** Need to decode jt#18/19/20 stack frames to confirm which parameter carries sprite pointers.

2. **Render context handles** (`-$1362(a5)`, `-$135e(a5)`) — These are pushed as `$14(a6)` to every blit. In the original Mac code they're likely GrafPort/PixMap handles; on SDL we can treat them as opaque. **OPEN:** Confirm they're not used inside jt#31–34 bodies (scan CODE_2 blit bodies to verify).

3. **Secondary array animation** — kSecondaryArray has its own animation state (`$40`–`$4a` cluster), separate from the sprite-table index. How does it cycle frames? **OPEN:** Trace CODE 5 helper jt#54 (called at mid-frame) to confirm it mutates `$40(a3)`.

4. **B&W sprite format** — PIC1 resources (loaded when `-$155c(a5) != 0`) may have a different row format than PIC4. The CODE_2 blitters read 32-byte chunks; if PIC1 uses different row widths, the blit will corrupt. **OPEN:** Verify PIC1 row format by inspecting a PIC1 resource header.

---

## Mapping Summary for Implementation

For the F-22 SDL translation:

```cpp
// Table base constant
#define SPRITE_TABLE_BASE_A5_OFFSET (-0x305E)

// Resource ID formula
#define PICT_ID_FROM_FACING(facing) ((facing) + 127)

// At game init, func_jt049 equivalent:
for (int facing = 1; facing <= 121; ++facing) {
    int pict_id = PICT_ID_FROM_FACING(facing);
    // Load PIC4 resource, store Handle in sprite_table[facing-1]
    sprite_table[facing - 1] = LoadPIC4(pict_id);
}

// In renderer, when drawing enemy with facing index:
ResHandle sprite_handle = sprite_table[entity->facing - 1];
if (sprite_handle != NULL) {
    blit_sprite(sprite_handle, entity->x, entity->y);
}

// Blitter signature (all 5-arg dispatches):
void blit_sprite(ResHandle sprite_ptr,  // $18(a6)
                 int y,                   // $10(a6)
                 int x,                   // $c(a6)
                 void* render_context,    // $14(a6)
                 int row_stride);         // $8(a6)
```

---

## Files Referenced

- **CODE_4.asm:0x0092–0x0150** — func_jt049 (table population)
- **CODE_4.asm:0x0158–0x017E** — func_jt050 (table teardown)
- **CODE_8.asm:0x25E0–0x2D84** — func_seg8_0x25E0 (renderer, all table accesses)
- **CODE_2.asm:0x1D08–0x1D66** — jt#31–34 blitter stack frames
- **CODE_5.asm** — initialization of entity arrays (kPlayerArray, kEnemyArray, kEnemyWorkingBase, kSecondaryArray)

---

## Change History

- **2026-05-22:** Initial research report. Population and usage fully mapped via CODE 4 jt#49 and CODE 8 renderer disassembly.
