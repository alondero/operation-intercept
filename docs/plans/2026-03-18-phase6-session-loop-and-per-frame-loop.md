# Phase 6: Game Session Loop and Per-Frame Loop Translation

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Translate the game session setup (`func_seg5_0x26CE`), the per-frame game loop (`func_jt087`), and resolve the remaining unknown A-Traps needed for both — making the game's core execution path translatable.

**Architecture:** We continue the "translate from assembly to C++" pattern. Each function is read from `disassembly/annotated/CODE_N.asm`, understood structurally (loops, conditionals, Toolbox calls), then re-expressed in C++ using `g_a5.read/write` helpers and Pomme Toolbox shims. Unknown traps are resolved first so annotations are accurate before translation begins.

**Tech Stack:** C++20, Pomme, SDL2, CMake, Python 3 (scripts)

---

## Quick Reference

```bash
# Build
cmake --build build 2>&1 | tail -5

# Trap lookup
python3 -c "import sys; sys.path.insert(0,'scripts'); import atrap_table as t; print(t.resolve_trap(0xAA2A))"

# Find function in disassembly
grep -n "0x26CE\|func_seg5_0x26CE" disassembly/annotated/CODE_5.asm | head -5

# A5 offset → raw array index:
#   read16(off) / write16(off, v): idx = -off - 2
#   read32(off) / write32(off, v): idx = -off - 4
#   write8(off, v):  idx = -off - 1
```

---

## Task 1: Resolve Unknown A-Traps Used in Phase 6 Functions

Five trap opcodes appear in `func_seg5_0x26CE` and `func_jt087` but have no name yet. Resolving them gives accurate annotations and guides translation.

**Files:** `scripts/atrap_table.py`

**Background — Mac trap numbering:**
- Traps 0xA000–0xA7FF = OS traps (Memory Manager, File Manager, etc.)
- Traps 0xA800–0xAFFF = Toolbox traps (QuickDraw, Event Manager, etc.)
- Traps 0xAA00–0xAAFF = Color QuickDraw / System 7 extended traps
- Traps 0xAB00–0xABFF = Various extended managers

The 5 unknown traps and their canonical Mac Toolbox names (from Inside Macintosh):

| Opcode | Name | Description |
|--------|------|-------------|
| `0xAA2A` | `_WaitNextEvent` | System 7 event pump — returns next event; replaces `_GetNextEvent` |
| `0xAB1D` | `_GetWindowPic` | Returns the picture handle stored in a window record |
| `0xA852` | `_HidePen` | QuickDraw — makes drawing pen invisible |
| `0xA853` | `_ShowPen` | QuickDraw — makes drawing pen visible |
| `0xA05D` | `_Enqueue` | OS — enqueues a queue element |

**Note:** `0xAA2A` context check: in `func_seg5_0x26CE` at offset 0x271E, the pattern is `clr.l -(a7) / AA2A / move.l (a7)+, global` — pushing a null EventRecord pointer and getting back an event result. This matches `_WaitNextEvent` (System 7 trap 0xAA2A per the Color QuickDraw trap table). If Pomme handles `WaitNextEvent` under a different opcode, the C++ code will call `WaitNextEvent(...)` directly regardless of opcode.

**Step 1: Open `scripts/atrap_table.py`, find `_TOOLBOX_TRAPS`**

**Step 2: Add the 5 entries in hex-numeric order**

```python
# Near 0xA852 region (find surrounding entries and insert):
0xA852: "_HidePen",
0xA853: "_ShowPen",

# Near 0xA05D region in _OS_TRAPS (or _TOOLBOX_TRAPS — check which dict it fits):
0xA05D: "_Enqueue",

# Near 0xAA2A region:
0xAA2A: "_WaitNextEvent",

# Near 0xAB1D region:
0xAB1D: "_GetWindowPic",
```

Note: `_Enqueue` (0xA05D) is an OS trap — it may belong in `_OS_TRAPS` rather than `_TOOLBOX_TRAPS`. Check which dict contains neighboring 0xA05x entries and add it to the correct one.

**Step 3: Run self-tests**
```bash
python3 scripts/atrap_table.py
```
Expected: All tests pass (same count as before, just checking nothing broke).

**Step 4: Re-run disassembly pipeline**
```bash
python3 scripts/disassemble.py
python3 scripts/annotate.py
```

**Step 5: Verify new names appear**
```bash
grep "_WaitNextEvent\|_ShowPen\|_HidePen\|_GetWindowPic\|_Enqueue" \
    disassembly/annotated/CODE_5.asm disassembly/annotated/CODE_8.asm | head -20
```
Expected: at least `_WaitNextEvent` appears in CODE_5.asm and `_ShowPen`/`_GetWindowPic` appear in CODE_8.asm.

**Step 6: Commit**
```bash
git add scripts/atrap_table.py disassembly/
git commit -m "feat: resolve 5 unknown traps (WaitNextEvent, ShowPen, HidePen, GetWindowPic, Enqueue)"
```

---

## Task 2: Complete Window Creation in `func_seg5_0x244E`

There are TODO stubs left from Phase 5 in `src/seg5.cpp` for `NewCWindow` and the main color window. Now that we understand the structure better, we can fill them in.

**Files:** `src/seg5.cpp`

**Step 1: Find all TODO stubs in `func_seg5_0x244E`**
```bash
grep -n "TODO" src/seg5.cpp | head -30
```

**Step 2: Read the assembly for the window-creation section**

Read `disassembly/annotated/CODE_5.asm` from offset 0x244E to ~0x260E. Look specifically for the `_NewCWindow` (AA46) and `_GetNewWindow` (A9BD) calls.

The key pattern: before each window creation trap, the assembly pushes:
- A `WindowRecord`-sized null pointer (storage for the window record)
- The resource ID (e.g., `#128`)
- A `behind` pointer (`-1L` = in front of all others)
- A boolean for visibility

In C++ with Pomme: `CWindowPtr w = NewCWindow(nullptr, &bounds, title, true, 0, (WindowPtr)-1L, true, 0L);`
Or via resource: `WindowPtr w = GetNewCWindow(128, nullptr, (WindowPtr)-1L);`

**Step 3: Check what Pomme exports for color windows**
```bash
grep -r "NewCWindow\|GetNewCWindow\|NewWindow\|GetNewWindow" Pomme/include/ Pomme/src/ 2>/dev/null | grep -v "\.o:" | head -20
```

Use whatever Pomme exports. If only `GetNewWindow` exists (not `GetNewCWindow`), use that.

**Step 4: Replace the window TODO stubs in seg5.cpp**

For each TODO related to window creation, write:
```cpp
// GetNewCWindow(id=128, storage=nullptr, behind=front)
// Assembly: pea.l $80.w / ... / AA46 or A9BD
WindowPtr gMainWindow = GetNewWindow(128, nullptr, (WindowPtr)-1L);
if (gMainWindow) {
    SetPort(gMainWindow);
    g_a5.write32(-0x30c6, (uint32_t)(uintptr_t)gMainWindow); // store in global (adjust offset from assembly)
}
```

The global offset where the window is stored: look for `move.l a0, -$XXXX(a5)` after the window trap call in the assembly. That negative offset is where to write it.

**Step 5: Build — must compile cleanly**
```bash
cmake --build build 2>&1 | grep -E "seg5|error:" | head -20
```

**Step 6: Commit**
```bash
git add src/seg5.cpp
git commit -m "feat: implement window creation in func_seg5_0x244E using GetNewWindow"
```

---

## Task 3: Translate `func_seg5_0x26CE` — Game Session Setup

This 522-byte function initializes game board state and enters the event loop. It is called from `func_seg5_0x244E` at offset 0x2668 via BSR.

**Files:** `src/seg5.cpp`

**Step 1: Read the full assembly**

```bash
# Find line number, read 200 lines from there
LINE=$(grep -n "func_seg5_0x26CE:" disassembly/annotated/CODE_5.asm | cut -d: -f1)
sed -n "${LINE},$((LINE+200))p" disassembly/annotated/CODE_5.asm
```

Then continue reading more if the function extends beyond 200 lines (522 bytes ≈ ~130–200 assembly lines).

**Step 2: Understand the structure**

The function has several sections:
1. **Entry (0x26CE):** This is a BSR target — the code jumps here from mid-loop in the caller. The first instruction `ror.b #$6, d6` suggests this is actually the *continuation* of a loop that was already set up. Check what instructions come before 0x26CE in the file (around 0x26CA) — there's likely a branch back to 0x26CA which is the loop head.

2. **Board initialization loops (~0x26CE–0x2712):** Two loops that use `jsr $42(a5)` (a JT call to an unknown function) to compute positions and store into arrays at `g_a5` offsets `-0x135e` and `-0x1362`. These are sprite/entity position arrays.

3. **Event pump section (~0x2716–0x275A):** Uses `_WaitNextEvent` (0xAA2A) to get events; branches based on global `-$2c96(a5)`.

4. **More position computation (~0x275C–0x27E8):** Similar array-filling loops using stored pixmap dimensions.

5. **Global initialization (~0x2816+):** Writes constants to multiple A5 globals (game flags/counters).

**Step 3: Identify `jsr $42(a5)` target**

`jsr $42(a5)` is a jump-table call. Look in `disassembly/call_graph.json` for what seg5_0x26CE calls via JT:
```bash
python3 -c "
import json
cg = json.load(open('disassembly/call_graph.json'))
entry = cg.get('seg5_0x26CE', {})
print(json.dumps(entry, indent=2))
"
```

The JT offset $42 = 66 decimal. JT starts at +32 above A5, entries are 8 bytes each → entry index = (66-32)/8 = not integer. This suggests it may be a different JT layout — look for the JT function that gets called from 0x26CE in the call graph under `calls_made`.

**Step 4: Write the C++ translation**

Find `func_seg5_0x26CE` stub in `src/seg5.cpp` and replace with:

```cpp
void func_seg5_0x26CE() {
    // Game session setup (CODE 5, offset 0x26CE, 522 bytes)
    // Called from func_seg5_0x244E at offset 0x2668 via BSR.
    // Sets up board state arrays, then enters the WaitNextEvent event loop.
    //
    // Toolbox: _WaitNextEvent (AA2A)
    // Calls: seg5_0x2902, func_jt069

    // ── Section 1: Initialize first sprite/position array ─────────────
    // Loop: for i in 0..d7 { array1[i] = jt_call(stride*i + base) + offset1 }
    // Assembly offsets 0x26CA–0x2712
    {
        int32_t count = (int16_t)g_a5.read16(-0x2dfe);  // move.w -$2dfe(a5), d7 then ext.l
        int32_t base1 = (int32_t)g_a5.read32(-0x135e);  // -$135e(a5) = array1 ptr
        int32_t stride = (int32_t)g_a5.read32(-0x1380); // -$1380(a5) = row stride
        // TODO: inner computation uses jsr $42(a5) — identify JT target and call func_jtXXX(i, stride)
        // For now: stub with comment
        // for (int32_t i = 0; i < count; i++) { /* g_a5.write32(base1 + i*4, func_jtXXX(i, stride)); */ }
    }

    // ── Section 2: Initialize second sprite/position array ────────────
    // Similar loop for array at -$1362(a5)
    // Assembly offsets 0x26F4–0x2712
    {
        // TODO: same pattern as Section 1 but with -$1362 and different addend
    }

    // ── Section 3: Wait for event / pixmap branch ─────────────────────
    // Assembly offsets 0x2716–0x275A
    // if (-$1378(a5) != 0):
    //   WaitNextEvent → dereference to get pixmap dimensions
    // else:
    //   Use pixmap from -$2c94(a5)
    {
        if (g_a5.read32(-0x1378) != 0) {
            // _WaitNextEvent (AA2A): push null EventRecord, call, get event ptr
            // Result → dereference chain to get PixMap bounds
            // TODO: EventRecord ev = {}; WaitNextEvent(everyEvent, &ev, 0, nullptr);
            // Then: g_a5.write32(-0x13e2, pixmap_width_from_ev);
            //       g_a5.write32(-0x13de, pixmap_width_from_ev_2);
            //       g_a5.write32(-0x1380, pixmap_rowbytes);
            //       g_a5.write32(-0x137c, pixmap_rowbytes_2);
        } else {
            // Use existing pixmap pointer at -$2c94(a5)
            // move.l $6(a0), d0 / andi.w #$3fff, d0 = pixmap rowBytes (masked)
            int32_t pix_ptr = (int32_t)g_a5.read32(-0x2c94);
            // TODO: interpret pix_ptr as PixMap*, extract rowBytes, bounds
            (void)pix_ptr;
        }
    }

    // ── Section 4: More position arrays using pixmap dimensions ───────
    // Assembly offsets 0x2794–0x27E6 (two more loops like Section 1/2)
    // TODO: translate loops once JT target and pixmap dimensions are known

    // ── Section 5: Game flags initialization ──────────────────────────
    // Assembly offsets 0x2816–0x282C (writes constants to A5 globals)
    g_a5.write16(-0x2d28, 0);        // clr.w -$2d28(a5)
    g_a5.write16(-0x2cb2, 1);        // move.w #$1, -$2cb2(a5)
    g_a5.write16(-0x2d10, 1);        // move.w #$1, -$2d10(a5)
    g_a5.write16(-0x2c9a, 1);        // move.w #$1, -$2c9a(a5)

    // ── Remaining sections ────────────────────────────────────────────
    // TODO: continue translation from 0x282C onward (~200 bytes remaining)
    // Calls: func_seg5_0x2902(), func_jt069()
}
```

**Important:** This is a complex function. Translate what you can accurately — stub anything that requires identifying the `jsr $42(a5)` JT target first. The game flags section (constants written to A5) can be done accurately. The loops need the JT target resolved.

**Step 5: Check all called stubs exist in functions.h**
```bash
grep "seg5_0x2902\|func_jt069" src/functions.h
```
Both should be declared. If not, add them.

**Step 6: Build**
```bash
cmake --build build 2>&1 | grep -E "seg5|error:" | head -20
```
Zero compile errors required.

**Step 7: Commit**
```bash
git add src/seg5.cpp
git commit -m "feat: partial translation of func_seg5_0x26CE — game session init and flags"
```

---

## Task 4: Translate `func_jt087` — Per-Frame Game Loop (Partial)

1174 bytes, 21 outgoing calls. This is the heart of the game — keyboard input, timing, sprite blitting, rendering sub-calls. We translate the outer frame (control flow + key Toolbox calls) and stub the inner sub-calls.

**Files:** `src/seg8.cpp`

**Step 1: Read the full assembly**

```bash
LINE=$(grep -n "func_jt087:" disassembly/annotated/CODE_8.asm | cut -d: -f1)
sed -n "${LINE},$((LINE+300))p" disassembly/annotated/CODE_8.asm
```

Then read another 300 lines to cover the full 1174 bytes.

**Step 2: Understand the high-level structure**

The function has this skeleton (from reading the assembly head):
1. **Stack frame:** `LINK A6, #-$128` (296 bytes of locals)
2. **Game mode check (0x369C–0x36BE):** Reads game mode flag from `$-2c96(a5)`. Branches on mode 1 vs mode 2.
3. **`_GetWindowPic` (AB1D) at 0x36A4:** Gets a window's picture handle — used to check window state.
4. **`_GetKeys` (A976) at 0x36BC:** Reads keyboard state into a 16-byte buffer at `g_a5` offset `-$1344`.
5. **Mode 2 branch (0x36D0–0x3740):** Checks specific key bits (asr.w #3, andi #1 etc.) — this is checking if specific keys are held down.
6. **`_BlockMoveData` (A02E) at 0x3716:** Copies sprite data — 0xFA = 250 bytes per call, in a loop over 21 entities (0x14 = 20 iterations).
7. **`_TextWidth` (A862) at 0x372E:** Measures text width (likely score display).
8. **`_SetPortPix` (A8A2) at 0x3734:** Sets the color port's pixmap.
9. **`_TickCount` (A975) at 0x37DC:** Gets current tick count for timing.
10. **Sub-function calls:** `seg8_0x00B6`, `seg8_0x25E0`/`seg8_0x2D86` (conditional), `seg8_0x1EF4`, `seg8_0x22A2`, `seg8_0x2076`.

**Step 3: Understand the keyboard input pattern**

At 0x36BC–0x36DE:
```asm
pea.l -$1344(a5)   ; push ptr to 16-byte KeyMap buffer
_GetKeys           ; fills buffer with keyboard state
tst.b -$2c96(a5)   ; check game mode flag
beq.b ...
jsr (a5, d1.w)     ; JT call to some function

cmpi.b #$2, -$2c96(a5)  ; check if mode == 2
bne.b $3742
; --- key decode ---
move.b -$133e(a5), d7    ; load key byte from KeyMap
move.w d7, d0
asr.w #$3, d0            ; bit 3
andi.w #$1, d0           ; test
beq → skip
move.w d7, d0
asr.w #$7, d0            ; bit 7
andi.w #$1, d0           ; test
beq → skip
```

This checks two specific key bits. Bit 3 and bit 7 of the byte at `g_a5` offset `-$133e`. Bit 3 of the KeyMap entry for that offset = a specific key. In C++:

```cpp
// _GetKeys: fill 16-byte keyboard state buffer
uint8_t keymap[16] = {};
// Pomme: GetKeys((KeyMap*)keymap) or use SDL_GetKeyboardState
// Store into A5 globals
// ... (copy keymap bytes to g_a5 at offset -0x1344)

uint8_t keyByte = g_a5.raw[/*-0x133e mapped to raw index*/];
bool key_bit3 = (keyByte >> 3) & 1;
bool key_bit7 = (keyByte >> 7) & 1;
```

**Step 4: Write the C++ translation in seg8.cpp**

Find `func_jt087` stub (line ~226) and replace with:

```cpp
void func_jt087() {
    // Per-frame game loop (CODE 8, offset 0x3694, 1174 bytes)
    // Called dynamically via jump table — no static callers.
    // Sequence: check game mode → poll keyboard → blit sprites → render sub-calls
    //
    // Toolbox: _GetWindowPic(AB1D), _GetKeys, _BlockMoveData, _TextWidth,
    //          _SetPortPix, _TickCount, _HidePen(A852), _ShowPen(A853)

    // ── Stack locals (LINK A6, #-$128 = 296 bytes) ─────────────────────
    // Notable locals at A6 offsets (from assembly):
    //   -$1344(a5) = 16-byte KeyMap buffer (not A6-relative — this is A5-relative)

    // ── 1. Get window picture state (AB1D = _GetWindowPic) ─────────────
    // Assembly 0x36A0–0x36B4: dereferences window handle at -$30e6(a5)
    // to get a picture handle, then calls AB1D.
    {
        uint32_t win_handle_ptr = g_a5.read32(-0x30e6);
        (void)win_handle_ptr; // TODO: call GetWindowPic((WindowPtr)win_handle_ptr)
    }

    // ── 2. Poll keyboard (_GetKeys) ─────────────────────────────────────
    // Assembly 0x36B6–0x36BC: pea -$1344(a5) / _GetKeys
    {
        // GetKeys fills a 16-byte KeyMap. Store into g_a5 at -0x1344.
        // Pomme/SDL: call GetKeys or SDL_GetKeyboardState
        // TODO: uint8_t km[16]{}; GetKeys((KeyMap*)km);
        // Then copy km into g_a5 at offset -0x1344 (raw index: 0x1344-1 = 0x1343)
        // for (int i = 0; i < 16; i++) g_a5.write8(-0x1344 + i, km[i]);
    }

    // ── 3. Check game mode flag ─────────────────────────────────────────
    // Assembly 0x36BE: tst.b -$2c96(a5) / beq → (mode 0 = normal)
    // Assembly 0x36C8: cmpi.b #$2, -$2c96(a5) / bne → $3742
    uint8_t game_mode = g_a5.raw[0x2c96 - 1]; // -0x2c96 mapped: raw[0x2c95]
    // Note: write8(-0x2c96, x) maps to raw[0x2c95]. Use consistent API:
    // uint8_t game_mode = 0; g_a5.read8(-0x2c96) if read8 exists, else use raw directly.

    if (game_mode != 0) {
        // mode != 0: branch at 0x36C4
        // jsr (a5, d1.w) — dynamic JT call; d1 loaded from some offset
        // TODO: identify which JT function is dispatched here
    }

    if (game_mode == 2) {
        // ── Mode 2: check specific key bits ────────────────────────────
        // Assembly 0x36D0–0x373E
        // Reads key byte at -$133e(a5), checks bits 3 and 7
        uint8_t key_byte = g_a5.raw[/*-0x133e → raw[0x133d]*/0x133d];
        bool bit3 = (key_byte >> 3) & 1;
        bool bit7 = (key_byte >> 7) & 1;

        if (bit3 && bit7) {
            // ── Sprite blit loop ────────────────────────────────────────
            // Assembly 0x36EA–0x3724: loop 21 times, _BlockMoveData 250 bytes each
            // for d7 in 1..0x14 (21 iterations):
            //   src = sprite_base + a4 (a4 incremented by 0x100 per iteration)
            //   dst = entity_array[a3] (a3 incremented by 4 per iteration)
            //   _BlockMoveData(src, dst, 0xFA)  ← memcpy equivalent
            uint32_t sprite_base = g_a5.read32(-0x1586);  // -$1586(a5) = sprite data ptr
            // TODO: translate blit loop — needs sprites loaded from resources
            // for (int i = 1; i <= 0x14; i++) {
            //     uint8_t* src = (uint8_t*)(uintptr_t)(sprite_base + i * 0x100);
            //     // dst = entity_ptr_array[i-1]
            //     // BlockMoveData(src, dst, 0xFA);  // 250 bytes = memcpy
            // }
            (void)sprite_base;

            // _TextWidth on literal 0x21 = score/status string width
            // TODO: TextWidth(...)

            // _SetPortPix: switch to game pixel buffer
            // TODO: SetPortPix(...)

            // Update game mode to 2
            g_a5.write8(-0x2c95, 0xff);  // move.b #$ff, -$2c95(a5)
            g_a5.write8(-0x2c96, 2);     // move.b #$2, -$2c96(a5)
        }
    }

    // ── 4. Normal frame path (mode == 0 or after mode handling) ────────
    // Assembly 0x37CE–0x3AD0 (bulk of function)
    if (game_mode == 0) {
        // jsr $292(a5) — JT call (index computed from offset)
        // TODO: identify and call func_jtXXX()

        // _TickCount: get frame timing
        uint32_t tick = 0; // TODO: g_a5.write32(-0x136c, TickCount());

        // Sub-function dispatch
        func_seg8_0x00B6();

        if (g_a5.read16(-0x155c) == 0) {
            func_seg8_0x25E0();
        } else {
            func_seg8_0x2D86();
        }

        func_seg8_0x1EF4();
        func_seg8_0x22A2();
        func_seg8_0x2076();

        (void)tick;
    }

    // ── 5. Remaining ~600 bytes (0x3800–0x3AD0) ─────────────────────────
    // TODO: translate remainder — involves more game state updates,
    //       additional sub-calls (seg8_0x099E, seg8_0x0802, JT084-JT086),
    //       and end-of-frame housekeeping
}
```

**Step 5: Add `read8` helper to globals.h if missing**

Check `src/globals.h` — if `read8()` doesn't exist (only `write8` was added last session), add it:
```cpp
uint8_t read8(int a5_offset) const {
    int idx = -a5_offset - 1;
    if (idx < 0 || idx >= (int)raw.size()) return 0;
    return raw[idx];
}
```

**Step 6: Build**
```bash
cmake --build build 2>&1 | grep -E "seg8|error:" | head -20
```
Zero compile errors. Warnings OK.

**Step 7: Commit**
```bash
git add src/seg8.cpp src/globals.h
git commit -m "feat: partial translation of func_jt087 — input, blit loop skeleton, sub-call chain"
```

---

## Task 5: Named Globals for Most-Used A5 Offsets

Replace the most-accessed raw `g_a5.read16/write16(-0xXXXX)` calls with named fields in `globals.h` for readability. Only name offsets that appear in multiple translated functions.

**Files:** `src/globals.h`

**Step 1: Identify the most-used offsets from translated code**
```bash
grep -h "g_a5\.\(read\|write\)" src/seg5.cpp src/seg8.cpp src/seg1.cpp | \
    grep -oP '[-]0x[0-9a-fA-F]+' | sort | uniq -c | sort -rn | head -20
```

**Step 2: From the output, name the top 10+ offsets**

Common ones based on what we've seen:

| A5 offset | Likely name | Evidence |
|-----------|-------------|----------|
| `-0x2c96` | `game_mode` | Checked in both func_jt087 and func_seg5_0x244E |
| `-0x2c95` | `game_mode_hi` | Written alongside game_mode |
| `-0x30e6` | `main_window_handle` | Dereferenced for window ops |
| `-0x30c6` | `screen_port` | Used in pixmap operations |
| `-0x135e` | `sprite_array_1` | Array 1 base ptr in seg5_0x26CE |
| `-0x1362` | `sprite_array_2` | Array 2 base ptr |
| `-0x1380` | `row_stride_1` | Stride used in blit loops |
| `-0x137c` | `row_stride_2` | Second stride |
| `-0x1344` | `keyboard_state` | GetKeys buffer (16 bytes) |
| `-0x136c` | `tick_count` | TickCount stored value |
| `-0x1586` | `sprite_data_ptr` | Sprite source data |
| `-0x1378` | `has_color_window` | Branched on for color vs mono |

**Step 3: Add named fields to `A5World` in globals.h**

After the `raw` array, add a comment block with the named offset constants:

```cpp
// ── Named A5 globals (identified from disassembly) ─────────────────
// Use these instead of magic numbers in translated functions.
// All offsets are negative (globals live BELOW A5).
static constexpr int kGameMode        = -0x2c96;  // uint8: 0=normal,1=pause,2=init
static constexpr int kGameModeHi      = -0x2c95;  // uint8: paired with kGameMode
static constexpr int kMainWindow      = -0x30e6;  // Handle: main window
static constexpr int kScreenPort      = -0x30c6;  // GrafPtr: screen port
static constexpr int kSpriteArray1    = -0x135e;  // Ptr: sprite position array 1
static constexpr int kSpriteArray2    = -0x1362;  // Ptr: sprite position array 2
static constexpr int kRowStride1      = -0x1380;  // int32: row stride for array 1
static constexpr int kRowStride2      = -0x137c;  // int32: row stride for array 2
static constexpr int kKeyboardState   = -0x1344;  // uint8[16]: GetKeys buffer
static constexpr int kTickCount       = -0x136c;  // uint32: last TickCount result
static constexpr int kSpriteDataPtr   = -0x1586;  // Ptr: sprite data source
static constexpr int kHasColorWindow  = -0x1378;  // int32: non-zero = color window active
```

**Step 4: Update translated functions to use named constants**

In `src/seg5.cpp` and `src/seg8.cpp`, replace the raw offsets with the named constants:
```cpp
// Before:
uint8_t game_mode = g_a5.raw[0x2c95];
// After:
uint8_t game_mode = g_a5.read8(A5World::kGameMode);
```

Only update the offsets you added named constants for. Don't mass-replace — just the top 5–10.

**Step 5: Build**
```bash
cmake --build build 2>&1 | tail -5
```

**Step 6: Commit**
```bash
git add src/globals.h src/seg5.cpp src/seg8.cpp
git commit -m "refactor: add named A5 global constants for most-used offsets"
```

---

## Task 6: Update `nextsessionprompt.md`

**Files:** `nextsessionprompt.md`, `todo.md`

**Step 1: Update with Phase 6 results**

Record:
- Which traps were resolved
- What was translated in func_seg5_0x26CE (fully vs partially)
- What was translated in func_jt087 (outer skeleton vs remaining ~600 bytes)
- Named globals added

**Step 2: Set next steps for Phase 7**

Phase 7 priorities (in order):
1. Identify the `jsr $42(a5)` JT target in `func_seg5_0x26CE` — this unlocks the position initialization loops
2. Complete `func_seg5_0x26CE` (remaining 200 bytes from 0x282C onward)
3. Complete `func_jt087` (remaining ~600 bytes: 0x3800–0x3AD0)
4. Translate `func_seg8_0x00B6` (called from func_jt087 every frame — likely the main sprite renderer)
5. Wire up `_GetKeys` via Pomme/SDL2 (current stub doesn't actually read keyboard)

**Step 3: Commit**
```bash
git add nextsessionprompt.md todo.md
git commit -m "docs: update session notes after Phase 6"
```

---

## Verification Checklist (after all tasks)

```bash
# All 6 tasks done:
python3 scripts/atrap_table.py                    # tests pass
cmake --build build 2>&1 | tail -3               # [100%] Built target OperationIntercept
grep "_WaitNextEvent" disassembly/annotated/CODE_5.asm | head -3  # new trap name appears
grep "kGameMode\|kSpriteArray" src/globals.h      # named constants present
grep "func_seg5_0x26CE\|func_jt087" src/seg5.cpp src/seg8.cpp | grep -v "TODO\|stub"  # real code
```
