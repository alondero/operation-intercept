# Cross-platform production build

The production application is the machine-lifted runtime built by the root
`CMakeLists.txt`: optimized, GUI-subsystem on Windows, interactive by default.
It is independent of the legacy hand-translated port in `src/CMakeLists.txt`.

## Windows

Requirements: MSYS2 MinGW toolchain at `C:\msys64\mingw64`, Python, CMake
(the pip `cmake` package works). In a clean clone or worktree, the easiest
setup is `python scripts/setup_worktree.py`: it configures this production
tree and the separate legacy differential-harness tree, regenerates Musashi's
ignored opcode header, and needs no submodule network access because Pomme is
vendored. The equivalent manual production configure is:

```bat
set PATH=C:\msys64\mingw64in;%PATH%
cmake -S . -B build/app -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_CXX_COMPILER=C:/msys64/mingw64/bin/g++.exe ^
  -DCMAKE_C_COMPILER=C:/msys64/mingw64/bin/gcc.exe
cmake --build build/app
```

`python scripts/package_release.py` configures, builds, packages, and
smoke-tests the Windows release into `build/release/operation-intercept-windows-x86_64/`.

## Linux (including Steam Deck)

Requirements: g++ (11+), cmake, ninja, SDL2 development headers
(`sudo apt install g++ cmake ninja-build libsdl2-dev`).

```sh
cmake -S . -B build/app-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/app-linux
```

The Linux target statically links libstdc++/libgcc and uses an `$ORIGIN`
rpath, so the only runtime dependencies are glibc (>= 2.38; current SteamOS
satisfies this) and the bundled SDL2 shared library. `libstdc++` is static
because its versions diverge across distros far more than glibc.

Packaging (from Windows with WSL, or adapted on native Linux):

1. Build in WSL/Linux.
2. Stage the executable and the system `libSDL2-2.0.so.0.*` into
   `build/app-linux/`.
3. `python scripts/package_linux.py` assembles and smoke-tests
   `build/release/operation-intercept-linux-x86_64/`.

Steam Deck: extract the package, add `OperationIntercept` as a non-Steam game
in desktop mode, and use a Steam Input keyboard/mouse layout until gamepad
support lands. Alt+Enter toggles fullscreen.

## Player-facing controls and presentation

- Bare launch (double-click / no arguments) plays the game in a resizable
  1280x960 window with exact integer scaling of the original 640x480 indexed
  framebuffer, aspect-correct through SDL logical-size presentation.
- Alt+Enter toggles fullscreen (desktop mode, still aspect-correct).
- `--fullscreen` starts fullscreen; `--no-integer-scale` stretches non-uniformly.
- Interactive play uses a wall-clock 60 Hz Macintosh `TickCount` timebase, so
  music retriggering, enemy-wave timers, and wave-completion transitions track
  real time. Regression harnesses that need exact instruction-counted oracle
  state pass `--timebase instructions`; `--timebase wall` explicitly selects
  the production timebase.

## Regression coverage

`tests/test_production_app.py` pins the interactive-default and
harness-preservation contracts plus the boot-to-fire oracle state on the
production binary. `tests/test_package_release.py` covers the Windows
packaging and smoke test. The Linux packaging smoke test runs through WSL in
`scripts/package_linux.py` and is exercised manually per release (it requires
a WSL environment; it is not part of the Windows-only end-to-end gate).
