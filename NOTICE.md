# Notices

## Original game

*Operation Intercept* — code, art, music, and sound — is © Dave Henry /
Damn Good Software. No original game files are distributed in the public
repository. Generated files (`Operation_Intercept.sit` extraction output,
CODE binaries, resource forks, disassembly listings/inventory, lifted C++
under `build/`) are produced locally from a copy you supply yourself and
must not be redistributed under this project's authority. No rights in
the original game are granted or implied by this project.

## Third-party components in this repository

- **Pomme** (legacy-port Mac Toolbox shim, `Pomme/`) — MIT License,
  © 2020 Iliyas Jorio. Full text in `Pomme/LICENSE.md`. This project
  carries local patches to the vendored copy.
- **Musashi** (68000 emulator, test harness only, `tests/vendor/musashi/`) —
  © Karl Stenerud. Permission notice in `tests/vendor/musashi/m68k.h`.
  The generated opcode tables are regenerated locally by
  `scripts/musashi_generator.py`.
- **stb_image** (`src/stb_image.h`, legacy port) — public domain
  (see header).
- **Systemless Kurrajong / Ironbark bitmap fonts**
  (`src/lifted/systemless_fonts.h`) — SIL Open Font License 1.1;
  full text in `src/lifted/systemless_fonts_OFL.txt`. These are
  independently authored replacements, not Apple-original font data.
- **SDL2** — a system dependency (not vendored), zlib-style license,
  © Sam Lantinga and contributors.
