# CODE 2 Analysis

**File:** `disassembly/annotated/CODE_2.asm`
**Size:** 9796 bytes (31 functions + 2 helper subroutines)
**Processor:** Motorola 68000 (Classic Mac)
**Purpose:** Primarily handles wave/level data initialization, screen buffer manipulation, and event/window management

---

## Function Index

### Wave/Level Control (Initialization & Configuration)

| JT Entry | Function | Offset | Size | Toolbox Calls | Other Calls |
|----------|----------|--------|------|---------------|--------------|
| 35 | `func_jt035` | 0x0000 | 82 | None | None |
| 36 | `func_jt036` | 0x0052 | 94 | None | None |
| 37 | `func_jt037` | 0x00B0 | 244 | None | None |
| 38 | `func_jt038` | 0x01A4 | 316 | None | None |
| 26 | `func_jt026` | 0x124A | 40 | A_TRAP_0xA346, A_TRAP_0xA746, A_TRAP_0xA090 | None |
| 22 | `func_jt022` | 0x13B4 | 270 | _StdPutPic, A_TRAP_0xA746, A_TRAP_0xA0AD, A_TRAP_0xA346, A_TRAP_0xA1AD | seg2_0x14C2, seg2_0x14D5 |
| 23 | `func_jt023` | 0x15C2 | 26 | None | None |
| 24 | `func_jt024` | 0x15DC | 20 | _PurgeSpace (A162) | None |
| 25 | `func_jt025` | 0x15F0 | 18 | _GrowWindow | None |

### Data Blitting / Screen Buffer Operations

| JT Entry | Function | Offset | Size | Pattern |
|----------|----------|--------|------|---------|
| 10 | `func_jt010` | 0x02E0 | 82 | 4x longword fill |
| 11 | `func_jt011` | 0x0332 | 94 | 8x longword fill |
| 12 | `func_jt012` | 0x0390 | 256 | 16x d0-d3 movem pattern |
| 13 | `func_jt013` | 0x0490 | 330 | 20x d0-d4 movem pattern |
| 14 | `func_jt014` | 0x05DA | 188 | 14x longword copy (no offset adjustment) |
| 15 | `func_jt015` | 0x0696 | 170 | 14x longword copy (no offset adjustment) |
| 16 | `func_jt016` | 0x0740 | 398 | 58x longword copy with post-increment |
| 17 | `func_jt017` | 0x08CE | 598 | 64x iterations of: 2x long + 1x byte copy |
| 18 | `func_jt018` | 0x0B24 | 188 | 16x longword copy |
| 19 | `func_jt019` | 0x0BE0 | 206 | 16x longword copy with stride adjustment |
| 20 | `func_jt020` | 0x0CAE | 586 | 56x iterations of: 4x long + 1x word |
| 21 | `func_jt021` | 0x0EF8 | 850 | 74x iterations of: 5x long copy |
| 27 | `func_jt027` | 0x1602 | 130 | AND/ADD operations on longwords |
| 29 | `func_jt029` | 0x1730 | 640 | 80x iterations of: AND/ADD long + AND/ADD word |
| 30 | `func_jt030` | 0x19B0 | 856 | 106x iterations of: AND/ADD longword pairs |
| 31 | `func_jt031` | 0x1D08 | 100 | movem.d0-d7 to screen with AND/ADD |
| 32 | `func_jt032` | 0x1D6C | 128 | movem.d0-d7 to screen with AND/ADD (2x blocks) |
| 33 | `func_jt033` | 0x1DEC | 760 | movem.d0-d7 with AND/ADD pattern (22x iterations) |
| 34 | `func_jt034` | 0x20E4 | 1376 | Complex blitter: movem + AND/ADD + indirect addressing |

### Helper Subroutines (not jump table entries)

| Function | Offset | Size | Called By | Description |
|----------|--------|------|-----------|-------------|
| `func_seg2_0x14C2` | 0x14C2 | — | — | False discovery row: in-line FPU handler bytes inside `func_jt022` |
| `func_seg2_0x14D5` | 0x14D5 | — | — | False discovery row: odd mid-instruction address inside `func_jt022` |

---

## Detailed Function Descriptions

### Wave Initialization Functions (JT #35-38, #10-13)

These four functions appear to initialize wave/level screen buffers with a repeating 0xFF pattern. Each successive function handles more data:

**`func_jt035` (JT #35, offset 0x0000, 82 bytes)**
- Writes 9 consecutive `0xFFFFFFFF` longwords to a destination buffer
- Parameters: destination pointer, stride (d2), index (d0), count adjustment
- Pattern: write 0xFF, add stride, repeat 9 times
- No A5 access visible in the function itself; it operates on caller-provided pointers

**`func_jt036` (JT #36, offset 0x0052, 94 bytes)**
- Writes 10 consecutive `0xFFFFFFFF` longwords
- Variant of func_jt035 handling one additional element

**`func_jt037` (JT #37, offset 0x00B0, 244 bytes)**
- Writes 18 longword + word pairs of 0xFF
- Uses 0xFF fill pattern: long + word alternating
- Subtracts 4 from stride (d2) per iteration

**`func_jt038` (JT #38, offset 0x01A4, 316 bytes)**
- Writes 29 longword pairs of 0xFFFFFFFF
- Largest of the fill functions
- Subtracts 4 from stride per iteration

These functions likely pre-initialize game field/hitmap buffers to a "no collision" state (0xFF).

### Longword Copy Functions (JT #10-13)

Four functions that copy data with different patterns:

**`func_jt010` (JT #10, offset 0x02E0, 82 bytes)**
- Copies 4 longwords from source to destination
- Source index: d0 << 2 into table, then d1 >>= 1 for element offset
- Uses 8-element stride (d2)

**`func_jt011` (JT #11, offset 0x0332, 94 bytes)**
- Copies 8 longwords from source to destination
- Same indexing scheme as func_jt010
- Uses 8-element stride

**`func_jt012` (JT #12, offset 0x0390, 256 bytes)**
- Copies 16 longwords using movem pattern
- Loads d0-d3 with 0xFFFFFFFF, stores via movem
- Copies 4 registers at a time (16 longwords total)
- Stride: 16 bytes per iteration

**`func_jt013` (JT #13, offset 0x0490, 330 bytes)**
- Copies 20 longwords using movem.d0-d4
- Loads 5 registers with 0xFFFFFFFF
- Larger version of func_jt012

### Entity/Data Copy Functions (JT #14-21)

These functions handle copying structured data with different stride patterns. They all follow the same pattern of looking up source and destination pointers from tables indexed by parameter, then copying multiple elements.

**`func_jt014` (JT #14, offset 0x05DA, 188 bytes)**
- Copies 14 longwords using simple (a0)+, (a1)+ pattern
- No offset adjustment (stride element = 8)
- d2: source stride, d3: dest stride

**`func_jt015` (JT #15, offset 0x0696, 170 bytes)**
- Also copies 14 longwords
- Structurally identical to func_jt014

**`func_jt016` (JT #16, offset 0x0740, 398 bytes)**
- Copies 58 longwords using post-increment
- Subtracts 4 from both strides after each copy
- Uses (a0)+, (a1)+ with move.l

**`func_jt017` (JT #17, offset 0x08CE, 598 bytes)**
- Copies 64 iterations of: 2 longwords + 1 byte
- Mixes long and byte operations
- Subtracts 8 from strides

**`func_jt018` (JT #18, offset 0x0B24, 188 bytes)**
- Copies 16 longwords
- Uses d4/d5 for strides (different register usage)
- Same structure as func_jt010/011

**`func_jt019` (JT #19, offset 0x0BE0, 206 bytes)**
- Copies 16 longwords with stride adjustment
- Subtracts 4 from d4 and d5 per iteration

**`func_jt020` (JT #20, offset 0x0CAE, 586 bytes)**
- Copies 56 iterations of: 4 longwords + 1 word
- Subtracts 0x10 from both strides per iteration
- Larger mixed-width operation

**`func_jt021` (JT #21, offset 0x0EF8, 850 bytes)**
- Copies 74 iterations of: 5 longwords
- Subtracts 0x14 from both strides per iteration
- Largest of the entity copy functions

### Event/Window Management (JT #26, #24, #25)

**`func_jt026` (JT #26, offset 0x124A, 40 bytes)**
- Event/state checking function
- Tests a word at offset 0x28E (A5-relative)
- If negative, branches to exit (0x1272)
- Uses A346/A746 (OS/Toolbox NGetTrapAddress) and A090 (_SysEnvirons)
- Stores result word at $4(a7) before returning

**`func_jt024` (JT #24, offset 0x15DC, 20 bytes)**
- _PurgeSpace call (A162)
- Copies A0 (largest contiguous bytes) through the first output pointer and
  D0 (total free bytes) through the second output pointer
- Removes the two stacked pointer arguments and returns via jmp (a1)

**`func_jt025` (JT #25, offset 0x15F0, 18 bytes)**
- _GrowWindow call (A9EE)
- Simple wrapper for window grow handling

### Complex Rendering Function (JT #22)

**`func_jt022` (JT #22, offset 0x13B4, 270 bytes)**
- Complex function with multiple branches
- Uses _StdPutPic, A_TRAP_0xA746, A0AD, A346, A1AD
- Contains embedded data table starting at 0x1414 (string table for ship names or similar)
- Does not call `seg2_0x14C2` or `seg2_0x14D5`; the apparent BSR bytes are ASCII data inside the Gestalt selector table
- Appears to be responsible for rendering ship selection or level intro graphics

### Bitwise Blending Functions (JT #27, #29, #30)

These functions perform bitwise operations combining source data with destination:

**`func_jt027` (JT #27, offset 0x1602, 130 bytes)**
- 5 iterations of: (longword AND/ADD) + (longword AND/ADD)
- Pattern: d1 = (a0)+ AND (a1) ADD (a0)+ -> (a1)
- d2 controls destination stride

**`func_jt029` (JT #29, offset 0x1730, 640 bytes)**
- 80 iterations of: longword AND/ADD + word AND/ADD
- Pattern: longword blend, then word blend
- Uses mulu.w #$180 for source indexing
- Subtracts 4 from d2 per iteration

**`func_jt030` (JT #30, offset 0x19B0, 856 bytes)**
- 106 iterations of: longword pair AND/ADD
- Uses mulu.w #$2C0 for source indexing
- Subtracts 4 from d2 per iteration
- Larger version of func_jt027

These are likely "blend" operations for combining damage/explosions with the game field buffer.

### Screen Buffer Blitting Functions (JT #31-34)

These large functions handle bulk screen buffer updates:

**`func_jt031` (JT #31, offset 0x1D08, 100 bytes)**
- movem.d0-d7 to screen
- AND/ADD operations in sequence
- Two blocks: first d0-d7, then d0-d5
- Stride via a2

**`func_jt032` (JT #32, offset 0x1D6C, 128 bytes)**
- Similar to func_jt031 but with two full movem.d0-d7 blocks
- Two 8-register movem operations followed by one 6-register
- Uses a2 for stride

**`func_jt033` (JT #33, offset 0x1DEC, 760 bytes)**
- 22 iterations of movem.d0-d7 with AND/ADD
- Uses a2 as stride offset (suba.w #$c, a2)
- Writes 8 longwords per iteration

**`func_jt034` (JT #34, offset 0x20E4, 1376 bytes)**
- Most complex blitter function
- Uses a2, a3, a4 registers
- movem from a2+ into d0-d7/a0-a1
- Complex AND/ADD pattern with multiple intermediate writes
- Uses a4 as negative offset for advance

---

## A5 Offset Access

The functions in CODE 2 access the following A5-relative offsets (indirect, through memory indirection):

- Functions don't directly access fixed A5 offsets in their instruction sequences
- Most operations work on stack parameters and table lookups
- The `tst.w $28e.w` in func_jt026 checks ROM85 before selecting the SysEnvirons fallback
- func_jt022 references $2ae.w and $15a.w, $12f.w, $b22.w for ship/wave configuration state

---

## Cross-Segment Calls

- **func_jt022** has no real BSR callees at `0x14C2`/`0x14D5`; those discovery rows come from ASCII bytes in its selector table
- No external CODE 4, CODE 8, or other segment calls detected
- The embedded string data at 0x1414+ in func_jt022 may reference other segments indirectly

---

## Embedded Data Tables

**Gestalt selector table at func_jt022 + 0x1414 (96 bytes):**
Contains four-byte Gestalt selectors followed by table-relative handler offsets: `vers`, `mach`, `sysv`, `proc`, `fpu `, `qd  `, `kbd `, `atlk`, `mmu `, `ram `, and `lram`, then a zero terminator. The ASCII bytes inside `atlk` and `lram` are what the linear sweep misread as BSR instructions. The `lram`/`ram ` entries use offset 0x188 and therefore target the real handler at 0x159C; `0x14D5` is only the odd middle of the valid `cmpi.w` instruction at 0x14D4.

---

## Summary

CODE 2 primarily serves as the **wave/level data management** module:

1. **Wave initialization** (JT #35-38): Pre-fills screen/collision buffers with 0xFF patterns
2. **Entity data loading** (JT #10-21): Copies structured data from level tables to active memory
3. **Bitwise blending** (JT #27-30): Combines effect data (damage, explosions) with game buffers
4. **Screen blitting** (JT #31-34): High-volume data transfer to screen buffers
5. **Event handling** (JT #26, #24, #25): Window/GrowWindow management and event processing
6. **Rendering** (JT #22): Ship selection and intro screen rendering with _StdPutPic

The functions follow a consistent parameter convention:
- Stack frame: link a6, #-N for local space
- Parameters at positive offsets from a6: $8, $c, $10, $14, $18, $1c, $20, $24
- Index calculations: d0 << 2 for table lookup, d1 >> 1 or >> 3 for element stride

No direct A5 global access in the functions themselves - they operate on caller-provided pointers.