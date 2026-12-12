# Public release plan

Date: 2026-12-12. Repo: `alondero/operationinterceptdecomp` (private,
1,031 commits, ~122 MB `.git`, 759 tracked files).

> **Status (2026-12-12): decisions taken, this tree is the clean repo.**
> Authored code is MIT-licensed (see `LICENSE`); rights-holder permission
> was not sought — publication follows the standard decomp posture (no
> original game data distributed; the reader supplies their own copy),
> modeled on Ship of Harkinian and the matching-decomp projects:
> translated source is published, the original binary never is, and
> extraction outputs are gitignored. The hand-translated legacy port is
> included on that basis. Development continues in this public repo;
> the private repo is the frozen pre-publication archive. The audit
> below describes that private repo, which this tree was exported from
> curated-file-by-file.

## Verdict

**Do not flip this repository public.** Start a new, clean repository
containing only material that is safe to publish, with a single initial
commit. The README's build-from-your-own-copy flow is written for that
repo. This private repo remains the development archive; the public repo
is a curated publication (export, don't push history).

## Why flipping the current repo is not viable

Tracked today, i.e. published the moment visibility flips (and present
throughout history even if deleted at HEAD):

- `Operation_Intercept.sit` — the original game archive itself.
- `resources/code/CODE_*.bin` — verbatim original machine code.
- `assets/mac/*.rsrc` — verbatim original resource forks.
- `assets/images/` (196 PNGs) and `assets/audio/` (10 WAVs) — converted
  original art/sound.
- `disassembly/*.asm` + `instructions.json` (3.4 MB) — near-verbatim
  decode of the original code.
- `data_resource_0.bin` / `zero_resource_0.bin` under `assets/`.
- `docs/screenshots/*.bmp` (2.7 MB each) and reference-screen captures.
- No root `LICENSE`/`NOTICE` (added `NOTICE.md` 2026-12-12; a code
  license for project-authored work is still an open decision below).

"Freeware" (the game's 1992 terms) is not a redistribution license for
modified or recomposed forms, and no permission from the rights holder
has been sought or recorded. History-rewriting this repo would still
leave the private repo's history on GitHub's servers and in every clone.

## Clean public repo: include / exclude

Include (after the sweeps below):

- `CMakeLists.txt`, `src/lifted/`, `scripts/` (lifter, pipeline, gates,
  packaging), `tests/` (Musashi vendoring + harness sources),
  `Pomme/` (MIT, notice retained), `pytest.ini`.
- Curated docs: `docs/lifted-recompilation.md`,
  `docs/cross-platform-build.md`, roadmap/audit docs as reviewed,
  this file, `README.md`, `NOTICE.md`, `todo.md` (trimmed of internal
  session references if desired).
- `.gitignore` that ignores everything generated from the original game:
  `Operation_Intercept.sit`, `extracted/`, `resources/code/*.bin`,
  `resources/code/CODE_0_jumptable.json`, `assets/mac/*.rsrc`,
  `disassembly/*.json`/`*.asm`, `build/`, `artifacts/`.

Exclude:

- Original game in every form (`.sit`, CODE bins, `.rsrc`, PNG/WAV
  conversions, `.asm` listings, `instructions.json`/`functions.json`).
- `memory/` (122 tracked agent working notes), `nextsessionprompt.md`,
  `CLAUDE.md`/`CLAUDE.local.md`, `.claude/` (agent configuration;
  optionally re-add skills later as contributor tooling),
  `progress.html`, `docs/session-log.md`.
- `artifacts/`, `docs/screenshots/`, reference-screen image sets.
- Root strays: `build.bat`, `run.bat`, `run.sh` (hardcoded
  `C:\Users\<you>\...` / `C:\msys64` paths, legacy-port only),
  `analyze_sprites.py`, `decompiled_functions.md`, `bash.exe.stackdump`,
  `nul`, `.opencode/`, `extracted/`, `bin/`.
- `assets/images`, `assets/audio` **until** a script regenerates them
  from the `.sit` copy (see gap below). The production build does not
  need them; the legacy port does.

Decision needed: `src/seg*.cpp` hand translations are human-written but
are translations of the original code — the same grey zone as any
published decompilation source. Include them only if the rights-holder
position (next section) is settled; the production path (lifter + host)
does not depend on them.

## Open decisions before publishing

1. **Rights holder.** Dave Henry / Damn Good Software. Freeware ≠
   permission to redistribute derived works. Publication of a lifter +
   host that requires the reader's own copy is the standard decomp
   posture, but machine-lifted output and hand translations are
   derivative of the original code. Seek permission, or explicitly
   accept the risk and record the decision here. (This file is not
   legal advice.)
2. **Code license** for project-authored code (host, lifter, scripts,
   tests): pick one (e.g. MIT or BSD-3-Clause) and add `LICENSE`.
   `NOTICE.md` already separates third-party and original-game rights.
3. **Publishing workflow:** develop privately and export curated trees
   to the public repo per release, or move development into the public
   repo and keep this one frozen as archive. Pick one; don't do both
   informally.

## Pre-public checklist

- [ ] Machine sweep for personal paths/credentials over the export tree
      (`build.bat` plus `scripts/decode_seg4_250A.py`,
      `scripts/gen_seg4_250A.py` still carry `C:\Users\<you>\...` —
      fix or exclude).
- [ ] Pin Python deps (`rsrcdump`, `capstone`) in `requirements.txt`;
      document `python -m pip install ...` with the *same* interpreter.
- [ ] Close the legacy-asset gap or scope the legacy port out of the
      public build instructions: `assets/images` + `assets/audio`
      regeneration from a `.sit` copy is not fully scripted today
      (`extract_pic4.py` covers PIC4 only). Production path unaffected.
- [ ] Test the full stranger flow on a clean machine/VM: `.sit` → unar →
      Step 1 → build → play. Pipeline from `extracted/` is verified
      (below); the unar step and a non-author machine are not yet.
- [ ] `setup_worktree.py` portability: it already honors `MINGW_BIN` /
      `OI_CMAKE`; confirm no reliance on the author's CMake/PATH quirks
      (devkitPro MSYS CMake shadowing).
- [ ] GitHub Actions: Linux production build + `lift_diff.py` smoke;
      Windows leg later.
- [ ] Production screenshots captured from the native build, if wanted
      for the README (own captures only).

## Verification evidence (2026-12-12)

Regeneration from an existing `extracted/` tree, with the tracked
outputs deleted first, reproduced **byte-identical** files:

- `assets/mac/*.rsrc` + `manifest.json` via `prepare_mac_resources.py`
  (SHA-256 fingerprints match the pinned fork hashes);
- `resources/code/CODE_*.bin` via `extract_code_resources.py`;
- `disassembly/instructions.json` and `functions.json` via
  `disassemble.py` + `find_functions.py`;
- `CODE_0_jumptable.json` modulo CRLF line endings (Windows text mode).

Gotchas found and fixed/recorded here:

- `scripts/disassemble.py` printed a Unicode arrow that crashes on a
  stock cp1252 Windows console — replaced with ASCII (2026-12-12).
- `rsrcdump` must be installed for the interpreter that runs the
  scripts; a machine with multiple Pythons fails confusingly otherwise
  (`pip` ≠ `python -m pip`). Document the latter.
- `disassemble.py` silently writes an empty `instructions.json` when
  CODE bins are missing — run the steps in README order.
- Fresh-clone testing (2026-12-12) found two Windows bugs the private
  tree masked with stale artifacts: production builds did not stage
  runtime DLLs beside the exe (`STATUS_DLL_NOT_FOUND`; fixed in CMake
  via `TARGET_RUNTIME_DLLS`), and `parse_code0.py` wrote CRLF jump-table
  JSON that the harness's text-mode read silently rejected, disabling
  all jump-table thunks (fixed with LF output + binary-mode read).
  Both fixes were verified in this tree from a clean state.
