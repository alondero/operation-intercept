# Operation Intercept — Native Recompilation

A native Windows/Linux port of *Operation Intercept* (1992, Dave Henry /
Damn Good Software), a vertical-scrolling shooter for the Motorola 68000
Macintosh (System 6/7 era). The game is recompiled ahead of time from its
original 68k machine code into C++ — there is **no emulator in the shipped
game**. Each Macintosh system call ("A-trap") the game makes is implemented
by a small native host layer on top of SDL2.

> **Status: playable, still being finished.** The production build boots
> through the real startup code into the menu, ship selection, and gameplay,
> with scripted evidence covering waves, enemy destruction and scoring,
> pause/resume, death/respawn, game over, and return to menu. Known gaps
> being worked through: no gamepad support yet (original keyboard/mouse
> controls only), text is rendered with licensed replacement bitmap fonts
> rather than original Apple font data, and frame timing is a 60 Hz
> wall-clock approximation rather than cycle-accurate original hardware
> timing. A human hand-play pass is part of the remaining QA.
> See [`todo.md`](todo.md) and
> [`docs/lifted-recompilation.md`](docs/lifted-recompilation.md).

## The original game is not included — bring your own copy

The public repository contains **no original game code, art, sound, or data
files**. *Operation Intercept* remains © Dave Henry / Damn Good Software;
"freeware" in 1992 did not grant redistribution rights in modified forms,
so nothing from the game is distributed here. To build and play, you need
your own copy of the original release (`Operation_Intercept.sit`, widely
archived for abandonware-era Macintosh software, e.g. via the
[Macintosh Repository](https://www.macintoshrepository.org/6733-operation-intercept)).

Building then regenerates everything the game needs from that copy:

1. unpack the StuffIt archive preserving Mac resource forks,
2. extract the CODE resources and Mac resource forks,
3. disassemble and inventory the functions,
4. mechanically lift the 68k code to C++ at build time,
5. compile the lifted game plus the native host.

The extraction step is hash-checked: `scripts/prepare_mac_resources.py`
pins the SHA-256 fingerprint of both original resource forks and refuses
to proceed if they differ, so you know you are building from the same
game version the port was verified against. (In the author's private
development repository these generated files are also tracked for
convenience; the commands below regenerate them identically, and a fresh
public clone treats them as local build inputs.)

## Prerequisites

- **Python 3.11+** with pip packages `rsrcdump` and `capstone`
  (`python -m pip install rsrcdump capstone` — use the same interpreter
  that will run the scripts)
- **unar** (or The Unarchiver) to unpack `.sit` while preserving resource
  forks — macOS: `brew install unar`; Debian/Ubuntu: `apt install unar`
- **CMake 3.21+**, **Ninja**, a **C++20 compiler** (GCC 11+, Clang 12+,
  or MSVC 2019+; on Windows MSYS2 MinGW-w64 at `C:\msys64\mingw64` works)
- **SDL2** development libraries
  - Ubuntu/Debian: `sudo apt install libsdl2-dev`
  - Fedora: `sudo dnf install SDL2-devel`
  - Windows: `vcpkg install sdl2:x64-windows`, or MSYS2's SDL2 package

## Step 1: Regenerate the game data from your copy

```bash
# Unpack the original archive. Expect an
# "Operation Intercept/" folder containing
# "Operation Intercept.rsrc" and "Sounds.rsrc".
unar -o extracted Operation_Intercept.sit

# Hash-checked resource forks -> assets/mac/*.rsrc
python scripts/prepare_mac_resources.py

# CODE resources -> resources/code/CODE_N.bin, then jump table JSON
python scripts/extract_code_resources.py "extracted/Operation Intercept/Operation Intercept.rsrc" resources/code
python scripts/parse_code0.py resources/code/CODE_0.bin

# Disassembly + function inventory (the lifter's inputs)
python scripts/disassemble.py
python scripts/find_functions.py
```

These steps were verified on 2026-12-12 to regenerate the CODE binaries,
resource forks, and disassembly inventory byte-identically.

## Step 2: Build the production game

```bash
# Configure + build the production app (build/app/).
# Idempotent; safe to re-run. Pomme (below) is vendored as ordinary
# source, so no submodule or network access is needed.
python scripts/setup_worktree.py --production-only --build
```

The equivalent manual CMake invocation, Windows notes, and Linux/Steam
Deck packaging are in
[`docs/cross-platform-build.md`](docs/cross-platform-build.md).

## Step 3: Play

```bash
build/app/OperationIntercept          # Windows: build\app\OperationIntercept.exe
```

Bare launch (including double-click) starts the game interactively in a
1280×960 integer-scaled window (the original framebuffer is 640×480,
4-bit colour). Controls are the original Macintosh keyboard/mouse
mapping. Useful flags:

- `--fullscreen` — start fullscreen (Alt+Enter toggles at any time)
- `--no-integer-scale` — stretch to fill instead of integer scaling
- `--timebase wall|instructions` — `wall` (default) is real-time play;
  `instructions` selects the deterministic instruction-counted clock
  used by regression oracles

The executable finds its staged `resources/code/` and `assets/mac/`
data next to itself, so the whole `build/app/` directory can be copied
as a portable game folder.

## Two builds exist — don't confuse them

| Build | What | Where |
|---|---|---|
| **Production** (play this) | Machine-lifted game + native SDL2 host, optimized, interactive by default | root `CMakeLists.txt` → `build/app/OperationIntercept` |
| **Legacy diagnostic port** (development) | Hand-translated C++ used by the differential test harness to check translations against the original code running in the Musashi emulator | `src/CMakeLists.txt` → `build/OperationIntercept` |

Both executables share a name; the directory differs. The legacy port's
`--profile=authentic` mode intentionally refuses to run (exit status 3)
because parts of its native startup route are still diagnostic
stand-ins. Use the production build to play.

## Development and verification

```bash
python scripts/build.py            # legacy harness build (build/)
python scripts/run_asm_diff.py     # hand port vs original, 166 functions
python scripts/lift_diff.py        # lifted C++ vs original, 166/166 functions
python scripts/lifted_run.py       # boot the lifted game headlessly
python scripts/progress.py         # coverage dashboard + gates summary
```

- `scripts/lift68k.py` is the 68k→C++ lifter. Generated C++ lands in
  `build/` and is never committed or hand-edited; if `lift_diff.py`
  fails, the lifter is wrong — fix the lifter.
- Every function is checked mechanically against the original code, so
  no per-function test code is needed. Current state (2026-12-12):
  166/166 lifted functions agree with the original; all 123 distinct
  A-traps used by the game have host implementations; 17,532 of 23,669
  instructions (74.1%) exercised and agreeing by the default
  300-trial differential run.
- Citation/coverage percentages in `progress.py` measure how much
  hand-translation paperwork exists; they are **not** gameplay or
  rendering authenticity metrics. See
  [`docs/lifted-recompilation.md`](docs/lifted-recompilation.md) for
  what the lifted-path evidence does and does not prove.

Key documents: [`docs/cross-platform-build.md`](docs/cross-platform-build.md)
(build/packaging per platform), [`todo.md`](todo.md) (milestones),
[`docs/public-release.md`](docs/public-release.md) (what is and is not
distributed, and why).

## Repository layout

| Path | Contents |
|---|---|
| `src/lifted/` | Native host layer for the lifted game (SDL2 video/input/audio, Toolbox shims) |
| `scripts/lift68k.py` | The 68k→C++ lifter (build-time code generation) |
| `scripts/` | Extraction, disassembly, verification, packaging pipeline |
| `src/` (legacy) | Hand-translated port + differential harness drives |
| `tests/` | Musashi-based differential harness |
| `Pomme/` | Vendored Mac Toolbox shim (legacy port only), with local patches |
| `docs/` | Build, evidence, and design documents |
| `resources/code/`, `assets/mac/`, `disassembly/` | **Generated from your copy of the game** (Step 1) |

## Licensing

Project-authored code and third-party components are covered by the
notices in [`NOTICE.md`](NOTICE.md) (including vendored Pomme under the
MIT License and Musashi under its included permission notice, and
OFL-licensed replacement fonts). **Nothing in this repository licenses
the original game**: *Operation Intercept* code, art, and sound remain
© Dave Henry / Damn Good Software. You must supply your own lawful copy
of the original game to build or play this port, and no rights to the
original game's data are granted by this project.
