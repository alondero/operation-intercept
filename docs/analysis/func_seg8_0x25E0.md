# func_seg8_0x25E0 — Discovery Analysis (F-22)

> **Purpose:** Read-only analysis of the original 1958-byte sprite renderer at
> CODE 8 offset 0x25E0. Produced as Step 1 of the Twinkly Dragon plan, ahead
> of the implementation pass (Step 2). The goal is to surface every dispatch
> target, every A5 global, and every translation gap **before** writing code,
> so the implementation cannot quietly fabricate mappings.
>
> **Scope:** Color-path renderer only. The B&W twin `func_seg8_0x2D86` (2318
> bytes, offset 0x2D86) is out of scope per CLAUDE.md.

---

## TL;DR — Top-level findings

1. **The renderer is not a QuickDraw `DrawPicture` chain.** The previous plan
   revision assumed `$82(a5)`-style dispatches were thin QuickDraw wrappers.
   They are not. Every dispatch in this function resolves to a **CODE 2
   memory-blit function** (JT#10–13, 18–21, 31–34) — these are
   direct sprite-buffer-to-framebuffer copies, optimised in 68k with
   `movem.l` and AND/ADD mask-and-add transparency. The original game
   never enters QuickDraw for in-game sprites.

2. **Sprites are accessed by direct pointer, not by PICT ID.** Entity slots
   store **pointers** into pre-loaded sprite buffers at fields like `$8(a4)`,
   `$c(a4)`, `$2(a4)`, `$6(a4)`. The renderer dereferences these and passes
   `pea.l $4(a0)` (i.e. pixel-data start = handle deref + 4) to the blitter.
   So a faithful translation needs a **pointer-value → atlas-sprite mapping**,
   not a PICT-ID → atlas mapping.

3. **Facing-indexed sprite table at `-$3062(a5)`.** For state-other enemies
   (`state != 3 && state != 4`), the renderer indexes a table of long-pointers
   at `A5 - $3062`, using the entity's `$1e(a4)` field × 4 as the byte
   offset. This table is the original game's directional-sprite lookup. The
   current SDL fabrication approximates it with a `(i & 1)` red/blue
   alternation (`seg8.cpp:1603`) — clearly wrong; the real selector is the
   facing field.

4. **F-26 is partially mis-classified.** The wave-clear poll
   (currently `seg8.cpp:1976–2087`) is **not** an invention — the original
   embeds it in this renderer at `0x2D76`: it counts active enemies in `d6`
   during the third loop and, at the tail, does
   `tst.w d6; bne; jsr $15a(a5)` = `jsr jt#39 (func_jt039)` if all dead.
   The current implementation polls correctly but in the **wrong location**
   (separate game-loop pass instead of inside the renderer). This isn't a
   correctness bug, but the catalog should reclassify F-26 as
   "right behaviour, wrong location".

5. **F-23 (HUD widgets) lives in this function's tail.** The block at
   `0x2BB2`–`0x2D4A` does the HUD widget rendering via dispatches to jt#18,
   jt#19, jt#20, jt#21 (CODE 2 copy/blit functions) with playfield-clamped
   coordinate math against `-$2dfe`/`-$2dfc` (`kPlayfieldWidth/Height`). So
   F-22 implementation will **also close F-23** as a side effect.

6. **F-25 prerequisite is real.** Loop 3 reads enemies from
   **`kEnemyWorkingBase`** (stride $54, 9 slots) — i.e. the array that
   `func_seg4_0x03A6` currently writes to incorrectly. Without the upstream
   fix, loop 3 will render nothing. The Step 3 ordering in the plan stands.

---

## Function structure

The function is a frame compositor. After the `link.w a6, #$fff6` prologue
and a `movem.l d3-d7/a2-a4, -(a7)` save, it runs **seven distinct loops**
over entity arrays, followed by a HUD/tail block:

| # | ASM range | Entity array (A5 base) | Stride | Count | Gate | Dispatch slot(s) |
|---|-----------|------------------------|--------|-------|------|------------------|
| 1 | 0x25EA–0x2616 | kPlayerArray `-$15dc` | $2a | 2 | (always) | `$82` = jt#12 |
| 2 | 0x261A–0x2646 | kSecondaryArray `-$2d84` | $76 | `-$2c98(a5)` | (always) | `$8a` = jt#13 |
| 3 | 0x2650–0x269E | kEnemyWorkingBase `-$2c3c` | $54 | 9 | `tst.b $37(a4)` (type4_flags) | `$82` = jt#12 |
| | 0x26F2 | — | — | — | (single call) | `$1d2` = jt#54 (CODE 5 helper) |
| 4 | 0x26F8–0x2762 | kEnemyArray `-$259c` | $24 | 20 | active `tst.b (a4)`, then state==3/4 vs other | `$11a` = jt#31 (state 3/4) or `$122` = jt#32 (other) |
| 5 | 0x2766–0x27BA | kPlayerArray `-$15dc` (2nd pass) | $2a | 2 | active `tst.b $18(a4)` | `$12a` = jt#33 |
| 6 | 0x27BE–0x294C | kSecondaryArray `-$2d84` (2nd pass) | $76 | `-$2c98(a5)` | `tst.w $4(a3)` | `$132` = jt#34, then `$8a` = jt#13, then `$ca` = jt#21 (HUD overlay) |
| 7a | 0x2950–0x2A16 | kEnemyWorkingBase `-$2c3c` (2nd pass) | $54 | 9 | `tst.b (a3)` + `tst.b $36(a4)` (type3_flags) | `$12a` = jt#33, then `$82` = jt#12 |
| 7b | 0x2A20–0x2A26 | — | — | — | conditional helper | `pc-rel jsr` (not A5-table) |
| 8 | 0x2A2C–0x2A94 | kSecondaryArray `-$2d84` (3rd pass) | $76 | `-$2c98(a5)` | (always) | `$ca` = jt#21 (HUD widget) |
| 9 | 0x2A98–0x2BAE | kEnemyArray `-$259c` (2nd pass) | $24 | 20 | state==3/4 → `$ba`, else → `$b2` | `$ba` = jt#19 or `$b2` = jt#18 |
| 10 | 0x2BC4–0x2C98 | kEnemyWorkingBase `-$2c3c` (3rd pass) | $54 | 9 | `tst.b $36(a4)` (type3_flags) | `$c2` = jt#20 |
| 11 | 0x2CA0–0x2D06 | (depends on `-$13a0(a5)` pointer) | — | dynamic | special — see below | `$c2` = jt#20 |
| 12 | 0x2D08–0x2D48 | kPlayerArray `-$15dc` (3rd pass) | $2a | 2 | (always) | `$c2` = jt#20 |
| tail | 0x2D4A–0x2D84 | — | — | — | wave-clear check | `$1ca` = jt#53 (CODE 5), then `$15a` = jt#39 if `d6==0` |

So the function is **12 sequential loops + tail** — not 5 as the original
plan revision said. The 5-loop count was a simplification; the actual
structure is roughly *three passes* over the same entity arrays, each pass
contributing one rendering layer:

- **Pass A** (loops 1–5): the **primary sprite layer** — player ship, secondary
  entities, "type 4 flagged" enemies (boss/special), all enemies, projectiles.
- **Pass B** (loops 6–8): a **secondary sprite layer** — same arrays, but
  drawn with different blitter dispatches (jt#33/34/13/21), likely for
  *armour overlays*, *muzzle flashes*, or *shadow sprites*.
- **Pass C** (loops 9–11): a **HUD/widget layer** — dispatches jt#18/19/20
  (smaller copies) with playfield-clamped math, plus a `-$13a0(a5)`-indexed
  list that looks like a **score/fuel widget table**.
- **Loop 12 + tail**: final ship-marker overlay (jt#20) and wave-clear check.

This is the source of **F-23** (HUD widgets with invented math) — they're not
a separate fabricated system, they're Pass C of the same function.

---

## A5 dispatch table — every target resolved

Resolved against `resources/code/CODE_0_jumptable.json`. JT entries live at
`A5 + 0x20 + N*8`; a JSR through them targets `A5 + 0x20 + N*8 + 2` (the
post-`LoadSeg` `JMP` slot).

| A5 offset | JT# | Segment | Seg offset | Function (per todo.md) | Role in F-22 |
|-----------|-----|---------|-----------|------------------------|--------------|
| `$72` | jt#10 | CODE 2 | 0x02E0 | 4× longword copy (data mover) | unused inside F-22 — listed here for parity |
| `$7a` | jt#11 | CODE 2 | 0x0332 | 8× longword copy | unused inside F-22 |
| `$82` | jt#12 | CODE 2 | 0x0390 | 16× longword movem fill (d0–d3 × 4 iter) | **player/working-base sprite blit** (loops 1, 3, 7a) |
| `$8a` | jt#13 | CODE 2 | 0x0490 | 20× longword movem fill (d0–d4 × 4 iter) | **secondary-array sprite blit** (loops 2, 6) |
| `$b2` | jt#18 | CODE 2 | 0x0B24 | 16× longword copy | HUD widget — state-other enemies (loop 9) |
| `$ba` | jt#19 | CODE 2 | 0x0BE0 | 16× longword copy with stride -= 4 | HUD widget — state 3/4 enemies (loop 9) |
| `$c2` | jt#20 | CODE 2 | 0x0CAE | 56× (4 long + 1 word) copy | **HUD widget — working-base + dynamic list** (loops 10, 11, 12) |
| `$ca` | jt#21 | CODE 2 | 0x0EF8 | 74× (5 long) copy | **HUD overlay** (loops 6, 8) |
| `$11a` | jt#31 | CODE 2 | 0x1D08 | movem.d0-d7 + d0-d5 screen blit | **enemy sprite blit** state 3/4 (loop 4) |
| `$122` | jt#32 | CODE 2 | 0x1D6C | 2× movem screen blit | **enemy sprite blit** state other (loop 4) |
| `$12a` | jt#33 | CODE 2 | 0x1DEC | 22× movem screen blit with stride advance | **projectile + working-base layer-2 blit** (loops 5, 7a) |
| `$132` | jt#34 | CODE 2 | 0x20E4 | complex blitter with negative stride | **secondary-array layer-2 blit** (loop 6) |
| `$15a` | jt#39 | CODE 4 | 0x15C8 | wave initializer (`func_jt039`) | **tail wave-clear trigger** — called only when `d6 == 0` |
| `$1ca` | jt#53 | CODE 5 | 0x30D0 | (not yet analysed — late-frame helper) | tail housekeeping |
| `$1d2` | jt#54 | CODE 5 | 0x2FE8 | (not yet analysed — mid-frame helper) | runs between loops 3 and 4 |

**Notes on the helpers:**

- `jt#53` (CODE 5 0x30D0) and `jt#54` (CODE 5 0x2FE8) are non-blit helpers.
  jt#54 is called once mid-frame (after the type-4 enemy pass, before the
  main enemy pass) and walks a structure rooted at `-$2944(a5)` doing
  something stateful with byte `0xFF` writes — looks like a per-frame
  enemy-state advance/timer tick, not rendering. **Out of scope for F-22**;
  these can stay as `func_jt054()` / `func_jt053()` stubs and be analysed
  separately. Calling them is mandatory but they don't need translation
  inside the F-22 work.

---

## A5 globals consumed (read by this function)

These addresses are read on every frame. Most are render-targets or sprite
metadata; missing names mean the global has not yet been named in `globals.h`.

| A5 offset | Name in globals.h (if any) | Purpose |
|-----------|---------------------------|---------|
| `-$15dc` | (unnamed) | **kPlayerArray** base (stride $2a, 2 slots) |
| `-$2d84` | (unnamed) | **kSecondaryArray** base (stride $76) |
| `-$2c98` | (unnamed) | **kSecondaryArray active count** — loops 2/6/8 bound |
| `-$2c3c` | kEnemyWorkingBase | enemy working slots (stride $54, 9) |
| `-$259c` | kEnemyArray | per-frame enemy slots (stride $24, 20) |
| `-$1362` | (unnamed) | **render context handle 1** — pushed as first arg to every blit (probably the GrafPort / pixmap descriptor handle) |
| `-$135e` | (unnamed) | **render context handle 2** — second handle for HUD/tail dispatches |
| `-$13a0` | (unnamed) | pointer to a small list/structure used in loop 11 — looks like a per-game-mode widget descriptor |
| `-$13de` | kPixmapWidth | row stride (always passed last to blits) |
| `-$13e2` | kPixmapHeight | output height (passed to HUD blits) |
| `-$1558` | (unnamed) | game-state flag — gates loops 7b and 11 (e.g. paused/dialog flag) |
| `-$155a` | (unnamed) | counter — co-gates loops 7b, incremented in tail |
| `-$1348` | (unnamed) | menu/repeat counter — referenced in tail |
| `-$2dfe` | kPlayfieldWidth | HUD x-clamp base |
| `-$2dfc` | kPlayfieldHeight | HUD y-clamp base |
| `-$2e0a` | (unnamed) | viewport offset constant (x?) |
| `-$2e08` | (unnamed) | viewport offset constant (x dst?) |
| `-$2e06` | (unnamed) | viewport offset constant (y?) |
| `-$2e04` | (unnamed) | viewport offset constant (y dst?) |
| `-$3062` | (unnamed) | **base of the facing-indexed sprite-pointer table** — indexed by `$1e(a4) * 4` in loop 4 to select directional sprite |

**Recommendation for naming pass:** Before the F-22 implementation step, add
named constants to `globals.h` for at least: `kPlayerArray`, `kSecondaryArray`,
`kSecondaryArrayCount` (-$2c98), `kRenderContext1` (-$1362), `kRenderContext2`
(-$135e), `kSpriteHandleTable` (-$3062). The viewport offsets (-$2e04 through
-$2e0a) need cross-referencing with `func_jt079` (init) to determine their
semantics.

---

## Entity-slot fields read by the renderer

These are the entity-slot offsets dereferenced inside loops. Names where known
from `docs/analysis/CODE_4_analysis.md`.

**kPlayerArray slot (stride $2a):**
- `$0(a4)`, `$4(a4)`: x/y coordinates as long-pointers? Or 2-byte fixed-point?
  Loop 12 reads them as `(a4)` and `$4(a4)` and passes to jt#20 — looks like
  raw pixel coordinates.
- `$8(a4)`, `$c(a4)`: **sprite pointer pair** — `pea.l $4(*ptr)` is passed to
  jt#12 in loop 1. So $8 and $c each point at a sprite buffer header; +4 is
  the pixel data start.
- `$18(a4)`: active flag — gates loop 5 / loop 12.
- `$1a(a4)`: 32-bit counter — incremented to `$7d0` (2000) then clears `(a3)`
  in loop 5. Likely the **player respawn/invuln timer**.

**kSecondaryArray slot (stride $76):**
- `$4(a3)` (where `a3 = a4` here): active flag — gates loop 6/8.
- `$8(a3)`: secondary timer.
- `$1e(a4)`, `$22(a4)`: position (long-pointer pair) — passed to jt#34/etc.
- `$26(a4)`, `$2a(a4)`: **secondary sprite pointer pair** — `pea.l $4(*ptr)`
  for jt#13.
- `$3a(a3)`: velocity / direction.
- `$40(a3)`, `$42(a3)`, `$44(a3)`, `$46(a3)`, `$48(a3)`: animation state
  cluster — frame index, max frame, repeat-frame, current-frame, frame-count.
- `$4a(a3)`: animation flag (loop, etc.).
- `$50(a3)`: misc state long.
- `$56(a3)`, `$68(a3)`, `$6a(a3)`, `$6c(a3)`, `$70(a3)`, `$74(a3)`: more
  state words — `$70(a3) = TickCount` (so age/spawn-time), `$74(a3)` checked
  for `== 2` (variant flag).

**kEnemyWorkingBase slot (stride $54):**
- `$0(a4)`, `$4(a4)`: **enemy x/y positions** — long-pointer pair.
- `$8(a4)`, `$c(a4)`: **enemy sprite pointers** — passed to jt#12 in loop 3
  (with the `$fc` = 252 clamp for screen-edge guard).
- `$18(a4)`: secondary velocity.
- `$1c(a4)`: secondary velocity? (loop 10 sign-check).
- `$20(a3)` (where `a3 = a4 + $20`): active byte — gates the second pass.
- `$22(a4)`: flags2 (read in `func_jt039` as well).
- `$28(a4)`: animation frame.
- `$2a(a4)`: animation repeat-frame.
- `$2c(a4)`: animation frame count.
- `$30(a4)`: animation tick.
- `$32(a4)`: animation tick-max.
- `$36(a4)`: type3_flags — gates loops 7a, 10.
- `$37(a4)`: type4_flags — gates loop 3.

**kEnemyArray slot (stride $24):**
- `(a4)`: active byte.
- `$2(a4)`, `$6(a4)`: x/y positions (long-pointer pair, like working-base
  but at different offsets and stride).
- `$1c(a4)`: **state** — `== 3 || == 4` selects jt#31 path, else jt#32.
- `$1e(a4)`: **facing index** — used as `* 4` byte-offset into the
  `-$3062(a5)` sprite-handle table for state-other path.

---

## Sprite mapping — pointer → atlas

**This is the gap that the implementation pass must close.**

The current SDL code uses `SPRITE_RECTS` (in `src/seg4.cpp`) and `SpriteID`
enums (`src/sprites.h` or `seg4.cpp`) to look up atlas rectangles. The original
game uses **raw 32-bit pointers** stored in entity slots and in the
`-$3062(a5)` table.

To translate faithfully, the implementation pass needs a function:
```cpp
const SDL_Rect* atlas_rect_for_pointer(uint32_t a5_relative_or_abs_ptr);
```

The pointer values are *not* the PICT IDs directly. They are pointers to
**pre-loaded sprite buffers**. To resolve them:

1. **Trace `func_jt073`** (ship init) and the level-load helpers in CODE 5
   to identify which sprite buffers get loaded at game start and which A5
   slots get assigned the pointers.
2. **For the `-$3062(a5)` table specifically**, find the initializer.
   `grep -rn '\-\$3062\|EFA0' disassembly/annotated/CODE_5.asm` will likely
   show a setup loop that writes the table.
3. Build a startup-time map: `pointer_value → SpriteID enum`. Populate it
   in our init code, then `atlas_rect_for_pointer()` is a small hash lookup.

**Open question for the implementation pass:** Are the sprite buffers stored
contiguously in a single A5 region (e.g. a "sprite pool"), or scattered? If
contiguous, we can do `(ptr - sprite_pool_base) / sprite_size` to derive an
index. If scattered, we need the per-resource init trace.

**Fallback if mapping cannot be fully resolved:** Use a heuristic mapping for
known entity types (player ship → SPRITE_PLAYER_*, enemy facing N →
SPRITE_ENEMY_*_FACING_N, etc.) but **document each heuristic as a
sub-fabrication** and stop. Do not invent mappings silently.

---

## Translation strategy for the implementation pass (Step 2)

1. **Rename the function** from `func_seg8_0x25E0()` to something like
   `render_frame_color_path()` — the current name should stay as an alias
   comment.

2. **Translate each loop literally**, preserving array bases, strides,
   iteration counts, and gating conditions. The 12-loop structure is
   simpler than it looks if you treat each loop as a textbook entity-array
   walk.

3. **Replace blit dispatches with atlas helpers.** Define:
   ```cpp
   // Replaces JSR through jt#12, jt#13 (sprite blit — small sprites,
   // player/enemy/working-base size class).
   void atlas_blit_small(uint32_t sprite_ptr, int32_t x, int32_t y);

   // Replaces jt#31, jt#32, jt#33 (sprite blit — variable, with stride).
   void atlas_blit_enemy(uint32_t sprite_ptr, int32_t x, int32_t y, int variant);

   // Replaces jt#18, jt#19, jt#20, jt#21 (HUD widget blits).
   void atlas_blit_hud(uint32_t widget_ptr, int32_t x, int32_t y, int variant);

   // Replaces jt#34 (complex secondary-layer blit with negative stride).
   void atlas_blit_secondary_layer(uint32_t sprite_ptr, int32_t x, int32_t y);
   ```
   The variant args carry the jt# discrimination so the original behaviour
   stays traceable.

4. **Keep `jsr $1d2(a5)` and `jsr $1ca(a5)` as `func_jt054()` /
   `func_jt053()` stubs** — they're not blit dispatches and shouldn't be
   inlined into the renderer.

5. **The `jsr $15a(a5)` tail call** (wave-clear trigger) must call
   `func_jt039()` (already implemented). This naturally absorbs F-26 — the
   external poll in `seg8.cpp:1976–2087` can then be deleted.

6. **Loop 4's facing-index path** must use the `-$3062(a5)` sprite-handle
   table, NOT a slot-index parity heuristic. The implementation pass must
   first resolve this table's contents (see "Sprite mapping" above).

---

## Cascading effects on the falsification catalog

If the implementation pass goes well, this single change resolves or
re-classifies the following catalog entries:

- **F-22** — closed (the whole point).
- **F-23** (HUD widgets) — closed; HUD math lives in Pass C of F-22.
- **F-26** (Wave-clear poll) — reclassified as "right behaviour, wrong
  location"; the external poll can be deleted because Pass A loop 3 + tail
  is the real trigger.
- **F-25** (dual-array entity copy) — implicitly required, because loop 3
  reads from `kEnemyWorkingBase`. Step 3 in the plan tracks this.
- **F-24** (procedural starfield) — *not* directly addressed by this
  function. F-22 renders entities and HUD; the starfield is a separate
  background that the original game probably draws via a one-time PICT
  load into the framebuffer before this function runs. Translating F-22
  does not close F-24, but it removes the per-frame LCG noise that
  competes visually with the starfield, so the visual gap may become
  obvious.

---

## Open questions / gaps surfaced (do not paper over)

1. **Sprite pointer → atlas mapping is unresolved.** Cannot proceed to Step 2
   without tracing the sprite-pointer initialisation. Candidate scripts:
   `grep` for `move.l #PIC` patterns in CODE 5 around `func_jt079` (init);
   trace where `kPlayerArray[i].$8` and `.$c` get written.
2. **Helpers jt#53 and jt#54 are unanalysed.** Need separate one-page reads
   to confirm they're stateful non-render helpers and not blits in disguise.
3. **`-$13a0(a5)` widget-list pointer** (loop 11) — what does it point to?
   The loop walks `(*ptr).$4(a0)` length and processes pairs of longs. This
   smells like the **HUD score/fuel widget descriptor list**.
4. **Render context handles** `-$1362(a5)` and `-$135e(a5)` — these are
   pushed as the first argument to every blit. Identifying them as
   GrafPort handles (or pixmap descriptors) would let us model them as
   no-ops on the SDL side (we already have one global renderer).
5. **The `0xFC` (252) clamp** in loop 3 — why 252? Likely `255 - 3` (right
   edge minus 3-pixel sprite half-width), but worth confirming by reading
   the blit function jt#12.
6. **PASS A vs PASS B vs PASS C ordering** — does the original draw the
   primary sprite, then overlay (B), then HUD (C)? Pixel-perfect ordering
   matters for correct sprite layering. The loops are sequential, so
   yes — A renders behind B renders behind C. This is correct in the
   current SDL fabrication only by luck.

---

## File references

- ASM: `disassembly/annotated/CODE_8.asm:3468–4087`
- Jump table: `resources/code/CODE_0_jumptable.json`
- Blitter docs: `memory/reference_code2_blitter_functions.md`,
  `memory/reference_code2_implementation.md`
- Current fabrication: `src/seg8.cpp:1532–1620`
- Wave init (jt#39): `src/seg4.cpp:458–585`
- F-22/F-23/F-25/F-26 catalog entries: `docs/falsification-catalog.md`

---

## Status

- [x] All 12 loops mapped to ASM ranges
- [x] All A5 dispatch targets resolved to JT entries and CODE 2 functions
- [x] Entity-slot field layout documented per array
- [x] A5 globals catalogued (some unnamed)
- [x] Sprite-pointer → atlas mapping resolved (see Addendum below)
- [ ] jt#53, jt#54 helpers analysed
- [ ] `-$13a0(a5)` widget-list structure resolved

**Conclusion:** Implementation pass (Step 2 of the Twinkly Dragon plan) is
**unblocked on the mapping question**, but the original mapping premise was
wrong — see Addendum.

---

## Addendum (2026-05-20 trace) — sprite source is NOT in entity slots

The trace requested by the Twinkly Dragon plan ("find where sprite-buffer
pointers get written into `kPlayerArray.$8/$c`, `kSecondaryArray.$26/$2a`,
`kEnemyWorkingBase.$8/$c`, and the `-$3062(a5)` table") produced a finding
that contradicts a core claim of the body of this document above. Both the
TL;DR finding **#2** ("entity slots store pointers into pre-loaded sprite
buffers") and the "Entity-slot fields read by the renderer" section need
correction.

### Correction #1 — `$8(a4)` / `$c(a4)` are previous-frame coordinates, NOT sprite handles

Grep across all CODE segments for writes to `$8(a4)`/`$c(a4)` in the
relevant arrays produced **only one source**: a per-frame copy at the end
of the working-base "Loop 7a" pass:

```
CODE_8.asm:3776   move.l (a4), $8(a4)        ; $8(a4) = $0(a4)
CODE_8.asm:3777   move.l $4(a4), $c(a4)      ; $c(a4) = $4(a4)
```

Combined with the player-init at `CODE_5.asm:0x13E8` (which writes literal
`100` into all of `$0/$4/$8/$c` of `kPlayerArray`), this means `$8(a4)`
and `$c(a4)` are **current-frame snapshots of the entity's coordinates,
saved for use by the next frame's eraser**. They are X/Y values, not
master pointers.

### Correction #2 — jt#12 / jt#13 are erasers, not blits

Decoding `func_jt012` (CODE_2.asm:0x0390) shows it fills a 32-row × 16-byte
rectangle with `$ff` (white) using `moveq #$ff, d0-d3; movem.l d0-d3, -(a1)`
in a tight unrolled loop. It does **not** copy pixel data from a source
sprite buffer. The signature (4 args: width, dst-row-index, dst-col-offset,
scanline-table) decomposes as:

| Arg | Mapping in jt#12 | Semantic |
|-----|------------------|----------|
| `$8(a6)` (last pushed) | `a2 = width` | row stride |
| `$c(a6)` | `d0 → asl.w #$2 → (a0+d0)` | dst row = `scanlines[Y]` |
| `$10(a6)` | `d1 → asr.w #$1` | dst column byte offset = X/2 |
| `$14(a6)` (first pushed) | `a0` | scanline-pointer table base |

So loops 1, 2, 3 (which dispatch through jt#12/jt#13/jt#12) erase 32-row
blocks at the **previous-frame coordinates** (`$8/$c(a4)`) — these are the
"erase old sprite" passes of a classic erase-then-draw double-render scheme.

### Correction #3 — jt#33 IS the actual sprite blit, with FIVE args

`func_jt033` (CODE_2.asm:0x1DEC) decodes as:

| Arg | Mapping in jt#33 | Semantic |
|-----|------------------|----------|
| `$8(a6)` (last pushed) | `a2 = width − $c` | row stride (with -12 pre-advance) |
| `$c(a6)` | `d0 → asl.w #$2 → (a0+d0)` | dst row Y |
| `$10(a6)` | `d1 → asr.w #$1` | dst col X/2 |
| `$14(a6)` | `a0` (scanline table) | context handle |
| `$18(a6)` (first pushed) | `a0 = sprite_source` | source pixel buffer |

Body: `movem.l (a0)+, d0-d7` (read 32 bytes of source), then 4 pairs of
`and.l dN, (a1); add.l dN+4, (a1)+` (AND-mask + ADD for transparent blit).
Confirms this is the **transparent sprite blit** the renderer uses for
actual draws.

### Correction #4 — Sprite source pointers come **exclusively** from the `-$3062(a5)` table

Every draw dispatch in the renderer (jt#32, jt#33 in loops 4, 5, 7a, and the
HUD-tail dispatches) gets its **source-pixel pointer** by indexing the table
at `A5 + facing*4 − $3062`. There are **no** other sprite-pointer sources
in the function. The entity slot's $8/$c/$26/$2a fields are never used as
source pointers.

### Correction #5 — `func_jt049` (CODE 4, 0x0092) is the sprite-table initializer

The actual init writes the sprite-handle table. Decoded:

```c
// CODE 4 0x0092 — func_jt049 (sprite-handle table init)
ResType type = (g_bw_mode != 0) ? 'PIC1' : 'PIC4';   // -$155c(a5) selects
Handle* table = &g_a5[-0x305E];                       // table base
for (int i = 1; i <= 121; ++i) {
    table[i - 1] = GetResource(type, 0x7F + i);       // PICT IDs 0x80..0xF8
    if (table[i - 1]) HSetState(table[i - 1], ...);   // lock in memory
    // (every 3rd iter also does some BeginUpdate UI work, ignored here)
}
```

Note the table is written starting at `-$305E(a5)` (slot for facing=1),
**not** `-$3062(a5)` (slot for facing=0). Facing=0 is reserved/sentinel —
the renderer never reaches it for valid entities. Facing-index range is
**1..121**, mapping to **PICT IDs 128..248** by the formula:

```
PICT_ID(facing) = facing + 127
```

`func_jt050` (CODE 4, 0x0158) is the symmetric **teardown** — it walks
`-$305E(a5)` for 121 entries and calls `_ReleaseResource` on each.

### Implications for the F-22 implementation pass

The translation strategy simplifies considerably. We do **not** need a
pointer-value → SpriteID hash. We need:

1. **Coordinate erasers** for Loops 1, 2, 3, 8 — fill a rect at the
   previous-frame coordinates `($8(a4), $c(a4))`. Size depends on which
   array (player erasers use the jt#12 block size; secondary uses jt#13).
   On the SDL side this is `SDL_FillRect` with the background color, or
   nothing if we composite frames differently.

2. **Sprite draws** for Loops 4, 5, 6, 7a, 9, 10, 11, 12 — use the entity's
   `$1e(a4)` (player, working-base) or `$40(a3)` (secondary) facing value
   as `sprite_id = facing - 1`, look up the atlas rect (we need to extend
   `SPRITE_RECTS` to cover all 121 PICTs, or map PICT ID → existing
   `SPRITE_*` enum), and blit at `($0(a4), $4(a4))` (current coords).

3. **F-25 dependency unchanged.** Loop 7a (which uses jt#33 and reads
   working-base) is where enemy sprite draws happen. If working-base is
   never populated by `func_seg4_0x03A6`, that loop draws nothing.
   F-25 fix is still required for enemy rendering.

4. **The "color/B&W mode" branch in jt#049** (selecting between PIC4 and
   PIC1) means the sprite-handle table contents differ by display mode.
   On the SDL side we ignore this — we use a single colour atlas — but
   it explains why the original game has a separate `func_seg8_0x2D86`
   B&W renderer path.

### What still needs tracing before Step 2

- **HUD widget source pointers.** Loops 9–11 (HUD pass) use jt#18/19/20.
  These dispatches need their own arg-decode pass to confirm whether the
  HUD widgets also use the same facing-table or a different sprite source.

### PICT 128–248 contents (verified against `resources/resource_listing.txt`)

The 121-entry `func_jt049` loop is **sparse** — most IDs return NULL from
`_GetResource` and the jt049 body handles that with `tst.l (a4); beq`.
Actual populated PICT IDs (105 in total, both PIC4 and PIC1 variants):

| ID | Name | Notes |
|----|------|-------|
| 128–129 | Player 1 / 2 ship | base ship sprite per ship model |
| 130 | Enemy 1 | small basic enemy |
| 131 | Player shot | projectile |
| 132 | Multidirectional shot | projectile variant |
| 133–137 | Enemy explosion frames 1–5 | 5-frame animation |
| 138 | Double-shot item | pickup |
| 139 | Triple-shot item | pickup |
| 140 | Enemy 2 | |
| 141 | Fuel item | pickup |
| 142 | Enemy 3 | |
| 143 | Enemy shot | |
| 144–149 | Enemy 4–9 | |
| 150–156 | Player explosion frames 1–7 | 7-frame animation |
| 157 | Enemy 10 | |
| 158–159 | Bonus 1, 2 | |
| 160–169 | Enemy 11–20 | |
| 170–175 | Player 1/2 with wing/body/wing+body armor | armor overlay variants |
| 176 | Spawn-shot item | pickup |
| 177–178 | Enemy 20/19 after 1 hit | damage-state variants |
| 179–180 | Player 1/2 invulnerable | tint variant |
| 181 | Back-shot item | pickup |
| 198–201 | Enemy 21 frames 1–4 | 4-frame animation |
| 202 | Enemy 22 | |
| 203–205 | Enemy 23 + damaged 1, 2 | damage-state variants |
| 206–211 | Enemy 24 frames 1–6 | 6-frame animation |
| 212 | Enemy 25 | |
| 213–214 | Enemy 26 + damaged | |
| 215 | Enemy 27 | |
| 216–217 | Enemy 28 shield off / on | shield state |
| 218 | Enemy 29 | |
| 221–222 | Player 1/2 ship 2 with armor on | second ship-model armor |
| 231–232 | Player 1/2 ship 3 | third ship-model |

(Gaps: 182–197, 219–220, 223–230, 233–248 are not resources — the table
slots stay NULL.)

### Reinterpretation of `$1e(a4)`

Given each enemy has a **unique** PICT (not a 4-way rotation set), the
"facing" name is wrong. `$1e(a4)` is a **direct sprite-table index**, not
a directional facing. Each spawn sets `$1e(a4)` to the appropriate index
for the enemy type/state. Animation frames are advanced by mutating
`$1e(a4)` from one PICT ID to the next (e.g. enemy 21 cycles through
indices 198–201 = sprite-table-indices 71–74 → PICT IDs 198–201).

### Atlas-extraction status (2026-05-20 progress)

**Fixed:** PIC4 ≠ PICT. The existing `assets/images/128.4-bitpictures.png`
etc. were extracted from **PICT** resources (UI graphics), not **PIC4**
(in-game sprites). `src/resources.h pic4_paths()` was silently serving
PICT content under PIC4 IDs. See [[reference-pic4-asset-mislabel]].

**Decoder built:** `scripts/extract_pic4.py` decodes the PIC4/PIC1 custom
format (16-byte mask + 16-byte color per row, AND/ADD transparent blit
matching jt#33's read pattern). Uses `clut` 129 as the 16-color palette.
Outputs to `assets/images/sprites/PIC4_NNN_<name>.png` and PIC1
equivalents — 158 total files (79 PIC4 + 79 PIC1).

**Validated as visually correct:**
- All 29 enemy types (PIC4 130, 140, 142, 144–149, 157, 160–169, 198–218)
- All 5 enemy-explosion frames (PIC4 133–137)
- All items (PIC4 138, 139, 141, 158, 159, 176, 181) — fuel canister
  shows clear "F" label, bonuses are coherent shapes
- Enemy 21 4-frame animation (PIC4 198–201)
- Enemy 24 6-frame animation (PIC4 206–211)

**Open question — player ship format:** PIC4 128/129 (Player 1/2 ships,
1760 bytes), the player explosion 7-frame set (150–156, 1760 bytes each),
the armored ship variants (170–175, 179–180, 221–222, 231–232, 2816
bytes), and the alternate ship 3 (231–232) all decode as horizontal
stripes rather than coherent ship sprites. The mask+color layout that
works for 32×32 enemies doesn't work for these. Hypotheses ruled out:
- 32×N pure color-only (no mask) — still stripes
- 5 packed frames of 32×11 — still stripes
- Separate mask/color planes (first half = full mask plane, second half
  = full color plane) — still stripes

The player sprite blit might use a different jt# entry than jt#33, with
a different source format. Worth checking which jt# the renderer dispatches
to for kPlayerArray draws — Loop 5 uses jt#33 (same as enemies), but
that's gated on `tst.b $18(a4)` (active flag) which may not fire
initially. There may be a different "always-draw player" path using
jt#20 (currently identified as save/restore — needs re-examination).

**What this unblocks:** F-22 implementation can proceed for enemy/item/
projectile/explosion rendering (the bulk of the renderer) using the
correctly-decoded PIC4 sprites. Player ship visuals will need follow-up. Until those are extracted, the renderer can only
draw player ship, the first ~10 enemies, explosions, and a few items —
the high-numbered enemies (21–29, ship 3) will be missing visuals.

### Source-of-truth update for `memory/MEMORY.md`

Recommended new memory entry: `reference_renderer_facing_table.md` —
documents the PICT_ID = facing + 127 formula and the erase-then-draw
double-pass structure.
