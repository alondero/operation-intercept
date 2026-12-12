# Phase 5: Pomme/SDL2 Integration & Function Translation

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Get the C++ scaffold compiling with Pomme + SDL2, then translate the startup function (`func_jt000`) and application init sequence (`seg5_0x244E`) from 68k assembly to C++.

**Architecture:** Pomme provides Mac Toolbox shims (QuickDraw, Sound Manager, Resource Manager); SDL2 provides the window/audio/input layer underneath it. The scaffold (`src/`) already exists with empty stubs — we translate functions one at a time, starting with the startup path.

**Tech Stack:** CMake 3.16+, C++20, SDL2, Pomme (github.com/jorio/Pomme), Python 3 (for analysis scripts)

---

## Pre-flight: Check Your Environment

Before starting, verify:
```bash
cmake --version      # need 3.16+
sdl2-config --version  # or: pkg-config --modversion sdl2
git --version
python3 --version
```

If SDL2 is missing on Ubuntu/Debian: `sudo apt install libsdl2-dev`

---

## Task 1: Fix Unknown Trap Mappings

The disassembler has 5 unmapped A-Traps. Adding them gives accurate annotations in CODE 5 (the biggest segment).

**Files:**
- Modify: `scripts/atrap_table.py`

**Step 1: Open atrap_table.py and find `_TOOLBOX_TRAPS`**

Look for the dict near the top of the file. Find where `0xA862` would slot in (they're in hex order).

**Step 2: Add the 5 missing trap mappings**

In `_TOOLBOX_TRAPS`, add (in numeric order):
```python
0xA862: "_TextWidth",       # 87 calls — text string width measurement
0xA863: "_StringWidth",     # 44 calls — Pascal string width
0xAA97: "_CopyPixMap",      # 38 calls — color QuickDraw pixmap copy
0xA8A2: "_SetPortPix",      # 31 calls — set color GrafPort pixmap
0xA8A7: "_SetCPixel",       # 28 calls — set a single color pixel
```

**Step 3: Verify the self-tests still pass**

```bash
cd /home/alond/operationinterceptdecomp
python3 scripts/atrap_table.py
```
Expected: `9/9 tests passed` (or similar — all tests pass, no failures)

**Step 4: Re-run the disassembly pipeline to pick up new names**

```bash
python3 scripts/disassemble.py
python3 scripts/annotate.py
```
Expected: No errors. Check `disassembly/annotated/CODE_5.asm` — the 5 trap names should now appear instead of `A_TRAP_0xA862` etc.

**Step 5: Commit**
```bash
git add scripts/atrap_table.py disassembly/
git commit -m "feat: add 5 missing QuickDraw/TextEdit trap mappings"
```

---

## Task 2: Clone and Integrate Pomme

Pomme is the Mac Toolbox C API shim library. The scaffold's `CMakeLists.txt` already expects it.

**Files:**
- New directory: `Pomme/` (git submodule — lives at repo root, not inside `src/`)
- Modify: `src/CMakeLists.txt` (minor tweak to the `option()` line — it's malformed)

**Step 1: Clone Pomme as a submodule**

```bash
cd /home/alond/operationinterceptdecomp
git submodule add https://github.com/jorio/Pomme Pomme
git submodule update --init --recursive
```

Expected: A `Pomme/` directory appears containing `CMakeLists.txt`, `src/`, `include/` etc.

**Step 2: Fix the malformed `option()` call in CMakeLists.txt**

Open `src/CMakeLists.txt`. The current line:
```cmake
option(POMME_DIR "" "Path to Pomme source directory")
```
is backwards — `option()` takes `(NAME DESCRIPTION DEFAULT)`, not a path. Replace the Pomme block with a proper `set()`:

Find:
```cmake
option(POMME_DIR "" "Path to Pomme source directory")
if(POMME_DIR)
    add_subdirectory(${POMME_DIR} pomme_build)
else()
    message(WARNING "POMME_DIR not set — Toolbox shims will be missing. "
            "Clone https://github.com/jorio/Pomme and set -DPOMME_DIR=<path>")
    # Create a stub Pomme target so the build doesn't fail immediately
    add_library(Pomme INTERFACE)
endif()
```

Replace with:
```cmake
# Pomme: Mac Toolbox shim library. Defaults to sibling Pomme/ directory.
if(NOT DEFINED POMME_DIR)
    set(POMME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Pomme")
endif()
if(EXISTS "${POMME_DIR}/CMakeLists.txt")
    add_subdirectory(${POMME_DIR} pomme_build)
else()
    message(FATAL_ERROR "Pomme not found at ${POMME_DIR}. "
            "Run: git submodule update --init --recursive")
endif()
```

**Step 3: Attempt first build**

```bash
cmake -S src -B build
cmake --build build 2>&1 | head -60
```

Expected: CMake configures successfully (finds SDL2 and Pomme). The build will likely fail with **linker errors** about unresolved `func_jt*` symbols — that's expected since all stubs are empty and return nothing. Compile errors in `main.cpp` about `Pomme::Init()` or `Pomme::Shutdown()` not existing are also possible since Pomme's API varies by version.

**Step 4: Fix Pomme API mismatch (if needed)**

Check Pomme's actual API:
```bash
grep -r "void Init" Pomme/src/ Pomme/include/ 2>/dev/null | head -20
grep -r "namespace Pomme" Pomme/src/ Pomme/include/ 2>/dev/null | head -10
```

If `Pomme::Init()` / `Pomme::Shutdown()` don't exist, look at what Pomme's example main does:
```bash
cat Pomme/README.md | head -80
find Pomme -name "*.cpp" | xargs grep -l "main(" 2>/dev/null | head -5
```

Update `src/main.cpp` to match Pomme's actual initialization API.

**Step 5: Get a clean compile (link errors OK, compile errors not OK)**

```bash
cmake --build build 2>&1 | grep -E "^.*error:" | head -20
```

Goal: Zero **compiler** errors. Linker errors about missing symbols are acceptable at this stage.

**Step 6: Commit**
```bash
git add Pomme src/CMakeLists.txt src/main.cpp .gitmodules
git commit -m "feat: add Pomme submodule and fix CMake integration"
```

---

## Task 3: Translate `func_jt000` — Application Startup

This is CODE 1, offset 0x0008, 158 bytes. It is the Mac application entry point — called directly from our `main()`. The full disassembly is in `disassembly/annotated/CODE_1.asm` lines 21–78.

**Reference assembly (CODE_1.asm lines 21–78):**
```asm
func_jt000:
  clr.w $a4a.w          ; clear low-mem global (QuickDraw state)
  suba.l a6, a6         ; null A6 frame pointer
  jsr $44(pc)           ; call inner function (offset 0x44 = resource loader below)
  jsr $38(pc)           ; call another inner (offset 0x38 = DREL patcher)
  ; --- set up stack for a JT call ---
  clr.w -(a7)           ; push 0 word
  pea $ffff.l           ; push -1 as long
  pea $4(a7)            ; push ptr to above
  pea (a7)              ; push ptr to stack
  pea $1.w              ; push 1
  move.l $0(pc), d1     ; load JT offset (points to func_jt001 or similar)
  jsr (a5, d1.w)        ; call via jump table — enters main loop
  movea.l $6c(a5), a0   ; load fn ptr from JT
  jsr (a0)              ; call it
  _ExitToShell          ; never returns

  ; -- inner: load ZERO and DATA resources, copy to A5 world --
  subq.l #4, a7
  move.l #'ZERO', -(a7)
  clr.w -(a7)
  _GetResource          ; GetResource('ZERO', 0) → handle in A2
  movea.l (a7), a2
  subq.l #4, a7
  move.l #'DATA', -(a7)
  clr.w -(a7)
  _GetResource          ; GetResource('DATA', 0) → handle in A0
  movea.l (a0), a0      ; dereference handle → ptr
  movea.l $908.w, a1    ; A1 = start of A5 world base
  movea.l (a2), a2      ; dereference ZERO handle → ptr
  ; copy DATA words until reaching A5, zero-filling from ZERO
  bra loop_end
loop: move.w (a0)+, (a1)+
      bne loop_end
      move.w (a2)+, d1
      bra inner_loop
      clr.b (a1)+
inner_loop: dbra d1, -2
loop_end: cmpa.l a1, a5
          bne loop
  _ReleaseResource      ; release ZERO
  _ReleaseResource      ; release DATA

  ; -- inner: load DREL, patch jump table --
  subq.l #4, a7
  move.l #'DREL', -(a7)
  clr.w -(a7)
  _GetResource          ; GetResource('DREL', 0)
  movea.l (a7), a0      ; dereference handle
  _MoreMasters          ; allocate master pointer block
  movea.l (a0), a0
  asr.w #1, d0          ; D0 = count/2 (each DREL entry is a JT offset)
  move.l a5, d2         ; D2 = A5 value (for patching)
  bra patch_end
patch: move.w (a0)+, d1
       add.l d2, (a5, d1.w)  ; patch JT entry by adding A5
patch_end: dbra d0, patch
  _ReleaseResource
  rts
```

**What this does in plain English:**
1. Load `'ZERO'` and `'DATA'` resources → copy them into the A5 global area (initializes all globals)
2. Load `'DREL'` resource → for each entry, add the A5 base address to that jump-table slot (relocates the JT)
3. Call `_MoreMasters` to pre-allocate Mac memory handles
4. Jump into the main game via the jump table

**Key insight for C++ translation:** In our static recompile, the A5 world (`g_a5`) is a pre-allocated C++ struct. We don't need to:
- Do the ZERO/DATA copy (our struct initializes to zero by default)
- Patch jump table entries (our JT is direct C++ function pointers)
- Call `_MoreMasters` (no Mac Memory Manager in static recomp)

So `func_jt000` in C++ just needs to call the game's main init function and enter the event loop.

**Files:**
- Modify: `src/seg1.cpp`

**Step 1: Identify what `jsr (a5, d1.w)` jumps to**

In the assembly, after the resource setup, there's:
```asm
move.l $0(pc), d1   ; load JT offset
jsr (a5, d1.w)      ; call via JT
```
The JT offset loaded here is the game's actual main function. Look at `disassembly/call_graph.json`:
```bash
python3 -c "
import json
cg = json.load(open('disassembly/call_graph.json'))
# Find what func_jt000 calls via JT
print(json.dumps(cg.get('func_jt000', cg.get('JT000_seg1_0x0008', {})), indent=2))
"
```

**Step 2: Look at what `seg5_0x244E` does (it's the init sequence)**

```bash
grep -A 50 "offset 0x244E" disassembly/annotated/CODE_5.asm | head -60
```

**Step 3: Write `func_jt000` in seg1.cpp**

Replace the empty stub with:
```cpp
void func_jt000() {
    // Original startup loaded ZERO/DATA resources into the A5 world and patched
    // the jump table. In our static recompile, g_a5 is zero-initialized and the
    // jump table is direct C++ calls — so we skip that machinery.
    //
    // The original then called into the game via JT; we replicate that directly.
    // Based on call_graph.json: func_jt000 → seg5_0x244E (init) → game loop

    func_seg5_0x244E();  // Mac init sequence: InitGraf, windows, menus, etc.
}
```

(We'll fill in `func_seg5_0x244E` in Task 4. For now this just needs to compile.)

**Step 4: Add `func_seg5_0x244E` forward declaration to functions.h if missing**

```bash
grep "seg5_0x244E" src/functions.h
```

If it's not there, add it to the `// CODE 5` section of `functions.h`:
```cpp
void func_seg5_0x244E();  // App init: InitGraf, window, menus, event loop entry
```

**Step 5: Build and verify it compiles**

```bash
cmake --build build 2>&1 | grep -E "seg1|func_jt000|error:"
```
Expected: `seg1.cpp` compiles without errors.

**Step 6: Commit**
```bash
git add src/seg1.cpp src/functions.h
git commit -m "feat: translate func_jt000 startup stub — skips Mac memory init, calls seg5 init"
```

---

## Task 4: Translate `func_seg5_0x244E` — Application Init Sequence

This is the function with 21 outgoing calls including `_InitGraf`, `_GetNewWindow`, `_InitMenus`. It's the Mac "application initialization" pattern. Find it in `disassembly/annotated/CODE_5.asm`.

**Files:**
- Modify: `src/seg5.cpp`

**Step 1: Read the annotated disassembly for seg5_0x244E**

```bash
grep -n "0x244E\|0x2450\|seg5_0x244E" disassembly/annotated/CODE_5.asm | head -5
# Then read from that line number:
sed -n '<LINE_NUMBER>,+150p' disassembly/annotated/CODE_5.asm
```

(Replace `<LINE_NUMBER>` with what grep returned.)

**Step 2: Identify the Mac Toolbox calls in order**

Look for lines with `_InitGraf`, `_InitFonts`, `_InitWindows`, `_InitMenus`, `_TEInit`, `_InitDialogs`, `_FlushEvents`, `_GetNewWindow`, etc. These are the standard "Mac application startup" sequence from Inside Macintosh.

**Step 3: Write the C++ translation in seg5.cpp**

Find the `func_seg5_0x244E` stub and replace with (adapt based on what you actually see in the disassembly):

```cpp
void func_seg5_0x244E() {
    // Mac application initialization sequence.
    // Original: LINK A6, #-N / ... / UNLK A6; RTS
    //
    // Toolbox calls: _InitGraf, _InitFonts, _InitWindows, _InitMenus,
    //                _TEInit, _InitDialogs, _FlushEvents, _GetNewWindow
    //
    // In Pomme, most of these are no-ops or handled by Pomme::Init().
    // We call them explicitly to match the original execution path.

    InitGraf(nullptr);   // QuickDraw initialization (Pomme: sets up GrafPort)
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(nullptr);
    FlushEvents(everyEvent, 0);

    // GetNewWindow: open the main game window from WIND resource
    // Original: pea (window rect), push WIND id, push nil for behind
    // Pomme will create the SDL2 window here
    // TODO: fill in WIND resource ID from disassembly (look for GetNewWindow call)
    // WindowPtr w = GetNewWindow(128, nullptr, (WindowPtr)-1);

    // Enter the game's main event/render loop
    // TODO: identify the loop function from the call graph and call it here
}
```

**Step 4: Check which Pomme headers are needed**

```bash
find Pomme/include -name "*.h" | sort
```

Common headers: `<Pomme.h>` (umbrella), or individual: `<QD/QuickDraw.h>`, `<Movies/Sound.h>` etc. Check what `seg5.cpp` already includes.

**Step 5: Build**
```bash
cmake --build build 2>&1 | grep -E "seg5|error:" | head -30
```
Expected: compiles. If Pomme doesn't export a symbol (e.g. `TEInit`), comment it out with a `// TODO:` note.

**Step 6: Commit**
```bash
git add src/seg5.cpp
git commit -m "feat: partial translation of seg5_0x244E Mac init sequence"
```

---

## Task 5: Identify and Stub the Game Loop

The game loop function is called from the init sequence. Knowing which function it is lets us understand the overall execution path.

**Files:**
- Read-only: `disassembly/call_graph.json`, `disassembly/annotated/CODE_5.asm`, `disassembly/annotated/CODE_8.asm`

**Step 1: Find what seg5_0x244E calls near the end**

```bash
python3 -c "
import json
cg = json.load(open('disassembly/call_graph.json'))
# The call_graph has entries like {funcname: {calls: [...], traps: [...]}}
for name, data in cg.items():
    if '244E' in name or '244e' in name:
        print(name, json.dumps(data, indent=2))
"
```

**Step 2: Trace the call path to JT087_seg8_0x3694**

The nextsessionprompt.md identifies `JT087_seg8_0x3694` as likely the game loop (21 calls, uses `_GetKeys`, `_BlockMoveData`). Verify:
```bash
grep -A 5 "JT087\|JT#87\|0x3694" disassembly/annotated/CODE_8.asm | head -20
```

**Step 3: Document the execution path**

Write a comment at the top of `src/main.cpp` documenting what you found:
```cpp
// Execution path:
//   main() → func_jt000() → func_seg5_0x244E() [init]
//          → func_jt0NN() [game loop, CODE 8 offset 0x3694]
//          → ExitToShell() → SDL_Quit()
```

**Step 4: Commit**
```bash
git add src/main.cpp
git commit -m "docs: document game execution path in main.cpp"
```

---

## Task 6: First Successful Build (Linking)

Goal: get a binary that links. All untranslated stubs just return immediately.

**Step 1: Check current link errors**
```bash
cmake --build build 2>&1 | grep "undefined reference\|unresolved external" | sort | uniq -c | sort -rn | head -20
```

**Step 2: Ensure all stub functions have bodies**

Every function in `functions.h` must have a body in some `.cpp` file. They already should — the scaffold generator created them all. If any are missing:
```bash
grep "^void func_" src/functions.h | sed 's/void \(func_[^(]*\).*/\1/' | while read f; do
    grep -rl "$f()" src/*.cpp | head -1
done
```

**Step 3: Fix any Pomme header issues**

If Pomme's CMake target name differs (e.g. `pomme` vs `Pomme`):
```bash
grep "add_library\|project(" Pomme/CMakeLists.txt | head -5
```
Update `src/CMakeLists.txt` `target_link_libraries` if needed.

**Step 4: Build to successful link**
```bash
cmake --build build 2>&1 | tail -20
```
Expected: `[100%] Linking CXX executable OperationIntercept` — binary exists even if it crashes immediately at runtime.

**Step 5: Verify binary exists and starts**
```bash
ls -la build/OperationIntercept* 2>/dev/null || ls -la build/Debug/OperationIntercept* 2>/dev/null
# Try running briefly (will crash or do nothing — that's OK)
timeout 2 ./build/OperationIntercept 2>&1 | head -10 || echo "(exited, expected)"
```

**Step 6: Commit**
```bash
git add src/
git commit -m "feat: Phase 5 complete — scaffold links to binary with Pomme/SDL2"
```

---

## Task 7: Update nextsessionprompt.md

After completing the above, update the session notes for next time.

**Files:**
- Modify: `nextsessionprompt.md`

**Step 1: Record what was accomplished**
- Pomme integrated as submodule
- func_jt000 translated
- func_seg5_0x244E partially translated (list which Toolbox calls succeeded/failed)
- Build links to a binary

**Step 2: Record the next steps**
- Continue translating seg5_0x244E: fill in GetNewWindow + game loop call
- Translate JT087_seg8_0x3694 (game loop): _GetKeys input handling
- Begin translating _BlockMoveData callers (sprite blitting, 236 calls = core render path)
- For each global variable accessed in translated functions, add a named field to `globals.h`

**Step 3: Commit**
```bash
git add nextsessionprompt.md todo.md
git commit -m "docs: update session notes after Phase 5 Pomme integration"
```

---

## Quick Reference

**Check what a trap name maps to:**
```bash
python3 -c "from scripts.atrap_table import trap_name; print(trap_name(0xA862))"
```

**Find a function in the annotated disassembly:**
```bash
grep -n "func_jt087\|JT#87\|0x3694" disassembly/annotated/CODE_8.asm | head -5
```

**See all callers of a function:**
```bash
python3 -c "
import json
cg = json.load(open('disassembly/call_graph.json'))
target = 'seg5_0x244E'
callers = [k for k,v in cg.items() if any(target in str(c) for c in v.get('calls',[]))]
print(callers)
"
```

**Pomme QuickDraw header location:**
```bash
find Pomme -name "QuickDraw.h" 2>/dev/null
```
