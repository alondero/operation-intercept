# The ASM-SRC Rule

Every function in `src/seg{1,2,4,5,7,8}.cpp` (and `added_mechanics.cpp`) must
carry a comment that says where it came from. The checker is
`scripts/check_asm_src.py`. CI fails on any new function that lacks a marker.

## Why

The project is a static recompilation. The only thing that distinguishes it
from a clone or homage is the chain of evidence connecting every C++ line back
to a specific 68k instruction. When that chain breaks silently, the project
quietly becomes a clone.

The four legitimate origins of code in this repo:

| Marker | Meaning |
|---|---|
| `// ASM-SRC: CODE_X.asm:NNN-MMM` | Faithful translation — points at the ASM range it was translated from. |
| `// PLATFORM-ADAPT: <cat> -- <reason>` | Bridges Mac Toolbox → SDL2 / Pomme / Win32. No ASM source exists by definition. |
| `// FABRICATION: F-NN` | Known fabrication tracked in `docs/falsification-catalog.md`. *New* fabrications are not allowed under strict-freeze. This marker only exists to compile the existing catalog entries while they are worked off. |
| `// STUB` | Function body is empty or a single TODO. Marks a known gap. |

Legacy `// ASM 0xNNNN-0xMMMM` headers from older sessions are also accepted by
the checker (`LEGACY-ASM` kind) so existing seg4 wave dispatch keeps building.
Do not write new code in that style — use `ASM-SRC:` with the explicit
filename.

## Examples

Faithful translation:
```cpp
// ASM-SRC: CODE_8.asm:1480-1535
void func_seg8_0x22A2() {
    // ... translated from the lines above
}
```

Platform adapter:
```cpp
// PLATFORM-ADAPT: input -- SDL keyboard event → Mac event queue
void translate_sdl_keypress(SDL_KeyboardEvent& ev) {
    // ...
}
```

Known fabrication (catalog entry F-24, procedural starfield):
```cpp
// FABRICATION: F-24
SDL_Texture* get_or_create_starfield(SDL_Renderer* r) {
    // ... LCG-generated stars; original ASM uses a PICT background
}
```

Stub:
```cpp
// STUB
void func_seg8_0x1ABA() {} // enemy projectile spawn -- not yet translated
```

## Running the checker

```
python scripts/check_asm_src.py                # report all functions
python scripts/check_asm_src.py --new-only     # only flag new ones
python scripts/check_asm_src.py --strict       # exit 1 on any missing
python scripts/check_asm_src.py --json         # machine-readable
python scripts/check_asm_src.py --baseline     # re-snapshot the legacy set
```

`--new-only` compares against `artifacts/asm_src_baseline.json`, which records
the set of unmarked functions present at the time the baseline was taken.
Incremental CI may run with `--new-only --strict`; the authenticity gate uses
full `--strict` so legacy omissions cannot hide behind the baseline. Bumping
the baseline (i.e. silently
absorbing a new unmarked function into the legacy set) is *not* an acceptable
way to make the check pass — annotate the function instead.

## Annotating legacy code

The legacy baseline exists so we are not blocked on annotating ~140 existing
functions before we can move. Annotate them opportunistically: any time you
touch a legacy function for translation work, add the marker as part of the
change. Over time the baseline drains to zero.

## Why not enforce on `main.cpp`, `mac_compat.cpp`, `texture_manager.cpp`?

Those files are platform layer end-to-end. Every line is `PLATFORM-ADAPT`
by construction. Per-line annotations would just be noise. If a function in
those files *does* contain a faithful translation block, annotate the block
with `// ASM-SRC: ...` as an inline comment so future readers know.
