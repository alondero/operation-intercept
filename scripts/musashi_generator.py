#!/usr/bin/env python3
"""Regenerate Musashi's generated opcode outputs in a clean checkout.

`m68kops.c` is tracked because it is large and stable, but `m68kops.h` is
generated local state and intentionally ignored. Both files must exist before
either differential harness can compile. This helper rebuilds them from the
tracked generator inputs without relying on another checkout's build artifacts.
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

MINGW_BIN = Path(os.environ.get("MINGW_BIN", r"C:\msys64\mingw64\bin"))


def _environment() -> dict[str, str]:
    env = dict(os.environ)
    if MINGW_BIN.is_dir():
        env["PATH"] = str(MINGW_BIN) + os.pathsep + env.get("PATH", "")
    return env


def _gcc() -> str:
    candidate = MINGW_BIN / "gcc.exe"
    if candidate.is_file():
        return str(candidate)
    return os.environ.get("CC", "gcc")


def _run(command: list[str], cwd: Path) -> subprocess.CompletedProcess:
    result = subprocess.run([str(part) for part in command], cwd=cwd, env=_environment(),
                            capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(
            "Musashi generator command failed: " + " ".join(map(str, command)) + "\n"
            + result.stdout + result.stderr
        )
    return result


def _newer_than(source: Path, target: Path) -> bool:
    return not target.exists() or source.stat().st_mtime > target.stat().st_mtime


def ensure_generated(root: Path | str) -> bool:
    """Ensure m68kops.c/m68kops.h exist under root; return True if regenerated."""
    root = Path(root)
    musashi = root / "tests" / "vendor" / "musashi"
    generator_source = musashi / "m68kmake.c"
    input_source = musashi / "m68k_in.c"
    ops_c = musashi / "m68kops.c"
    ops_h = musashi / "m68kops.h"
    for required in (generator_source, input_source):
        if not required.is_file():
            raise FileNotFoundError(f"required Musashi generator input missing: {required}")

    stale = (_newer_than(input_source, ops_c) or _newer_than(input_source, ops_h)
             or _newer_than(generator_source, ops_c) or _newer_than(generator_source, ops_h))
    if not stale:
        return False

    exe_name = "m68kmake.exe" if os.name == "nt" else "m68kmake"
    generator = musashi / exe_name
    if _newer_than(generator_source, generator):
        _run([_gcc(), "-O2", "-o", generator, generator_source], cwd=musashi)
    result = _run([generator.resolve(), ".", "m68k_in.c"], cwd=musashi)
    if result.stdout:
        sys.stdout.write(result.stdout)
    if not ops_c.is_file() or not ops_h.is_file():
        raise RuntimeError("Musashi generator completed without producing m68kops.c and m68kops.h")
    return True


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    print("Musashi generated outputs", "regenerated" if ensure_generated(root) else "already current")
