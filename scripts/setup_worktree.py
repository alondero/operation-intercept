#!/usr/bin/env python3
"""Prepare a clean clone or git worktree for Operation Intercept builds.

The repository intentionally keeps build products out of git. A fresh worktree
therefore needs two one-time local preparation steps before the normal gates can
run:

* configure the legacy hand-translated harness build in ``build/`` from
  ``src/CMakeLists.txt`` (required by scripts/build.py and run_asm_diff.py);
* configure the production machine-lifted application build in ``build/app/``
  from the root CMakeLists.txt.

Pomme is vendored as ordinary source, so no submodule or network access is
needed. Generated Musashi opcode outputs are recreated when missing. In linked
git worktrees, missing gitignored generated game data (``resources/code``,
``assets/mac``, ``disassembly``) is copied from the main checkout when present.

    python scripts/setup_worktree.py           # configure anything missing
    python scripts/setup_worktree.py --check   # report only; do not mutate
    python scripts/setup_worktree.py --build   # configure and compile both
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

from musashi_generator import ensure_generated

ROOT = Path(__file__).resolve().parents[1]
MINGW_BIN = Path(os.environ.get("MINGW_BIN", r"C:\msys64\mingw64\bin"))

GENERATED_DATA_PATTERNS: tuple[tuple[str, tuple[str, ...]], ...] = (
    ("resources/code", ("CODE_*.bin", "CODE_0_jumptable.json")),
    ("assets/mac", ("*.rsrc", "manifest.json")),
    ("disassembly", ("*.json", "*.asm", "*.dot")),
)


class BootstrapError(RuntimeError):
    pass


def environment() -> dict[str, str]:
    env = dict(os.environ)
    if MINGW_BIN.is_dir():
        env["PATH"] = str(MINGW_BIN) + os.pathsep + env.get("PATH", "")
    return env


def cmake_candidates() -> list[Path]:
    """Return CMake executables, preferring Windows-native over MSYS CMake.

    Adam's PATH exposes devkitPro's MSYS CMake before the pip-installed native
    Windows CMake. MSYS CMake writes Unix-style paths into the generator while
    selecting the Windows ninja executable; compiler probes then fail in a fresh
    worktree. Native CMake handles the Windows paths used by this project.
    """
    candidates: list[Path] = []
    explicit = os.environ.get("OI_CMAKE")
    if explicit:
        candidates.append(Path(explicit))

    names = ("cmake.exe", "cmake") if os.name == "nt" else ("cmake",)
    for entry in os.environ.get("PATH", "").split(os.pathsep):
        if not entry:
            continue
        for name in names:
            path = Path(entry) / name
            if path.is_file():
                candidates.append(path)

    if os.name == "nt":
        local_programs = Path.home() / "AppData/Local/Programs/Python"
        if local_programs.is_dir():
            for path in sorted(local_programs.glob("Python*/Lib/site-packages/cmake/data/bin/cmake.exe")):
                candidates.append(path)
        program_files = os.environ.get("ProgramFiles")
        if program_files:
            program_files_cmake = Path(program_files) / "CMake/bin/cmake.exe"
            if program_files_cmake.is_file():
                candidates.append(program_files_cmake)

    unique: list[Path] = []
    seen: set[str] = set()
    for candidate in candidates:
        key = str(candidate).lower().replace("/", "\\")
        if key not in seen:
            seen.add(key)
            unique.append(candidate)

    def score(path: Path) -> int:
        text = str(path).lower().replace("/", "\\")
        if os.environ.get("OI_CMAKE") and str(path) == os.environ["OI_CMAKE"]:
            return 0
        if "site-packages\\cmake\\data\\bin" in text:
            return 10
        if "python" in text and "\\scripts\\" in text:
            return 20
        if "\\program files\\cmake\\bin" in text:
            return 30
        if "msys2\\usr\\bin" in text or "devkitpro\\msys2\\usr\\bin" in text:
            return 100
        return 50

    return sorted(unique, key=score)


def find_cmake() -> Path:
    candidates = cmake_candidates()
    if candidates:
        return candidates[0]
    raise BootstrapError(
        "CMake was not found. Install native CMake (the pip cmake package is fine) "
        "or set OI_CMAKE to its executable."
    )


def run(command: list[str | Path], cwd: Path = ROOT) -> None:
    printable = " ".join(str(part) for part in command)
    print("+", printable)
    result = subprocess.run([str(part) for part in command], cwd=cwd, env=environment(),
                            capture_output=True, text=True)
    if result.stdout:
        sys.stdout.write(result.stdout)
    if result.stderr:
        sys.stderr.write(result.stderr)
    if result.returncode != 0:
        raise BootstrapError(f"command failed with exit {result.returncode}: {printable}")


def _normalise_cmake_path(text: str) -> str:
    # MSYS CMake can record /f/src/... while native Python sees F:/src/... .
    match = re.match(r"^/([A-Za-z])/(.*)$", text)
    if match:
        text = match.group(1).upper() + ":/" + match.group(2)
    return os.path.normcase(os.path.normpath(text))


def cache_source(build_dir: Path) -> str | None:
    cache = build_dir / "CMakeCache.txt"
    if not cache.is_file():
        return None
    for line in cache.read_text(errors="ignore").splitlines():
        if line.startswith("CMAKE_HOME_DIRECTORY:INTERNAL="):
            return line.split("=", 1)[1]
    return None


def same_path(left: str | Path, right: str | Path) -> bool:
    return _normalise_cmake_path(str(left)) == _normalise_cmake_path(str(right))


def configure_tree(label: str, source_dir: Path, build_dir: Path, check_only: bool,
                   quiet: bool = False) -> bool:
    """Configure one CMake tree if absent; return True when usable."""
    source_cache = cache_source(build_dir)
    ninja = build_dir / "build.ninja"
    if ninja.is_file() and source_cache and same_path(source_cache, source_dir):
        if check_only and not quiet:
            print(f"ok: {label} configured at {build_dir}")
        return True

    if source_cache and not same_path(source_cache, source_dir):
        raise BootstrapError(
            f"{label} directory {build_dir} is configured for {source_cache}, not {source_dir}. "
            "Move or remove that local build directory explicitly; setup will not delete build artifacts."
        )

    if check_only:
        print(f"missing: {label} is not configured at {build_dir}")
        return False

    cmake = find_cmake()
    build_dir.mkdir(parents=True, exist_ok=True)
    command: list[str | Path] = [cmake, "-S", source_dir, "-B", build_dir, "-G", "Ninja",
                                 "-DCMAKE_BUILD_TYPE=Release"]
    if os.name == "nt":
        cxx = MINGW_BIN / "g++.exe"
        cc = MINGW_BIN / "gcc.exe"
        if cxx.is_file():
            command.append(f"-DCMAKE_CXX_COMPILER={cxx.as_posix()}")
        if cc.is_file():
            command.append(f"-DCMAKE_C_COMPILER={cc.as_posix()}")
    if not quiet:
        print(f"setup: configuring {label}")
    run(command)
    return ninja.is_file()


def require_vendored_pomme() -> None:
    if not (ROOT / "Pomme/CMakeLists.txt").is_file() or not (ROOT / "Pomme/src").is_dir():
        raise BootstrapError(
            "Pomme source is missing. This repository version vendors Pomme as normal tracked source; "
            "update the checkout rather than initialising a submodule."
        )


def primary_checkout_root(root: Path = ROOT) -> Path | None:
    """Return the main checkout root when *root* is a linked git worktree."""
    git_entry = root / ".git"
    if not git_entry.is_file():
        return None
    try:
        result = subprocess.run(
            ["git", "rev-parse", "--git-common-dir"],
            cwd=root,
            capture_output=True,
            text=True,
        )
    except OSError:
        return None
    if result.returncode != 0:
        return None
    raw = result.stdout.strip()
    if not raw:
        return None
    common_dir = (root / raw).resolve()
    if common_dir.name != ".git":
        return None
    main_root = common_dir.parent
    if same_path(main_root, root.resolve()) or not main_root.is_dir():
        return None
    return main_root


def sync_generated_game_data(target_root: Path = ROOT, source_root: Path | None = None,
                             quiet: bool = False) -> list[str]:
    """Copy missing gitignored game data from the main checkout into a worktree.

    Never overwrites existing files and silently does nothing when the main
    checkout does not contain generated data (e.g. a fresh public clone).
    """
    if source_root is None:
        source_root = primary_checkout_root(target_root)
    if source_root is None:
        return []

    copied: list[str] = []
    for rel_dir, patterns in GENERATED_DATA_PATTERNS:
        src_dir = source_root / rel_dir
        if not src_dir.is_dir():
            continue
        dst_dir = target_root / rel_dir
        for pattern in patterns:
            for src_file in sorted(src_dir.glob(pattern)):
                if not src_file.is_file():
                    continue
                dst_file = dst_dir / src_file.name
                if dst_file.exists():
                    continue
                dst_dir.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src_file, dst_file)
                copied.append(f"{rel_dir}/{src_file.name}")

    if copied and not quiet:
        print(f"setup: copied {len(copied)} generated game data file(s) from {source_root}")
    return copied


def prepare(legacy: bool, production: bool, check_only: bool, quiet: bool = False) -> bool:
    require_vendored_pomme()
    ok = True

    if not check_only:
        sync_generated_game_data(ROOT, quiet=quiet)

    if check_only:
        musashi_header = ROOT / "tests/vendor/musashi/m68kops.h"
        if musashi_header.is_file():
            if not quiet:
                print("ok: Musashi generated opcode header present")
        else:
            print("missing: Musashi generated opcode header (regenerable with setup_worktree.py)")
            ok = False
    else:
        regenerated = ensure_generated(ROOT)
        if regenerated and not quiet:
            print("setup: regenerated Musashi opcode outputs")

    if legacy:
        ok = configure_tree("legacy harness build", ROOT / "src", ROOT / "build", check_only, quiet) and ok
    if production:
        ok = configure_tree("production application build", ROOT, ROOT / "build/app", check_only, quiet) and ok
    return ok


def build_trees(legacy: bool, production: bool) -> None:
    cmake = find_cmake()
    if legacy:
        run([cmake, "--build", ROOT / "build"])
    if production:
        run([cmake, "--build", ROOT / "build/app"])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="report missing setup without changing files")
    parser.add_argument("--legacy-only", action="store_true", help="prepare only the build/ legacy harness tree")
    parser.add_argument("--production-only", action="store_true", help="prepare only the build/app production tree")
    parser.add_argument("--build", action="store_true", help="compile after configuring")
    parser.add_argument("--quiet", action="store_true", help="suppress successful-check output")
    args = parser.parse_args()

    legacy = not args.production_only
    production = not args.legacy_only
    try:
        ok = prepare(legacy, production, args.check, args.quiet)
        if args.check:
            return 0 if ok else 1
        if not ok:
            raise BootstrapError("setup did not produce the requested build configuration")
        if args.build:
            build_trees(legacy, production)
        if not args.quiet:
            print("worktree setup complete")
        return 0
    except (BootstrapError, OSError, RuntimeError) as exc:
        print(f"setup_worktree.py: ERROR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
