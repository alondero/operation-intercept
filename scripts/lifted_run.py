#!/usr/bin/env python3
"""Boot the machine-lifted game natively and report how far it gets.

Generates the lifted C++ (scripts/lift68k.py), builds it with the host layer
in src/lifted/lifted_host.cpp, and runs the program from its real entry point
(CODE 1, func_jt000). The run stops at the first A-trap that has no host
implementation and names it: implementing that trap is the next task.

    python scripts/lifted_run.py
    python scripts/lifted_run.py --dump-a5 build/a5.bin   # globals at the stop
    python scripts/lifted_run.py --limit 1000000          # instruction cap

Exit code: 0 the game exited by itself, 3 stopped at an unimplemented trap,
4 instruction limit reached (a loop waiting on the host), 2 any other stop.
"""
from __future__ import annotations

import concurrent.futures
import hashlib
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lift_diff  # noqa: E402  (shared compiler discovery)
from atrap_table import resolve_trap  # noqa: E402

ROOT = lift_diff.ROOT
MINGW_BIN = Path(os.environ.get("MINGW_BIN", r"C:\msys64\mingw64\bin"))
MINGW_LIB = Path(os.environ.get("MINGW_LIB", r"C:\msys64\mingw64\lib"))
SDL2_INCLUDE = Path(os.environ.get("SDL2_INCLUDE_DIR", r"C:\msys64\mingw64\include\SDL2"))
RUNTIME_DLLS = (
    "SDL2.dll",
    "libgcc_s_seh-1.dll",
    "libstdc++-6.dll",
    "libwinpthread-1.dll",
)


def stage_runtime_dlls(out):
    """Make the dynamically linked lifted host load outside an MSYS shell."""
    for name in RUNTIME_DLLS:
        source = MINGW_BIN / name
        target = out / name
        if not source.is_file():
            continue
        if target.is_file() and source.read_bytes() == target.read_bytes():
            continue
        target.write_bytes(source.read_bytes())


def main():
    if any(a in ("-h", "--help") for a in sys.argv[1:]):
        print(__doc__)
        return 0
    out = ROOT / "build/lifted_run"
    out.mkdir(parents=True, exist_ok=True)
    flags = ["g++", "-O0", "-std=c++20", "-w", "-DM68K_INSTRUMENT",
             "-I", out, "-I", ROOT / "src/lifted", "-I", SDL2_INCLUDE]
    sources = [out / ("lifted_seg%d.cpp" % s) for s in lift_diff.SEGMENTS]
    sources += [out / "lifted_dispatch.cpp", ROOT / "src/lifted/lifted_host.cpp"]
    objs = [out / (src.stem + ".o") for src in sources]

    inputs = [ROOT / "scripts/lift68k.py", ROOT / "scripts/lift_diff.py",
              ROOT / "src/lifted/lifted_host.cpp", ROOT / "src/lifted/m68k_rt.h",
              ROOT / "src/mac_sane.h", ROOT / "src/execution_profile.h",
              ROOT / "src/lifted/systemless_fonts.h",
              ROOT / "disassembly/instructions.json", ROOT / "disassembly/functions.json",
              ROOT / "resources/code/CODE_0_jumptable.json"]
    inputs += sorted((ROOT / "resources/code").glob("CODE_*.bin"))
    digest = hashlib.sha256()
    digest.update(b"lifted-run-cache-v1\0")
    digest.update("\0".join(map(str, flags)).encode())
    for path in inputs:
        digest.update(str(path.relative_to(ROOT)).encode())
        digest.update(b"\0")
        digest.update(path.read_bytes())
    stamp = out / "input.sha256"
    exe = out / "lifted_run.exe"
    cache_valid = (exe.exists() and stamp.exists() and all(o.exists() for o in objs)
                   and stamp.read_text().strip() == digest.hexdigest())
    if not cache_valid:
        lift_diff.run([sys.executable, ROOT / "scripts/lift68k.py", "gen", "--out", out.relative_to(ROOT).as_posix()])
        with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
            try:
                list(pool.map(lift_diff.run, [[*flags, "-c", s, "-o", o] for s, o in zip(sources, objs)]))
                lift_diff.run(["g++", "-o", exe, *objs, str(MINGW_LIB / "libSDL2.dll.a")])
            except RuntimeError as e:
                raise SystemExit("build step failed: %s" % e)
        stamp.write_text(digest.hexdigest() + "\n")
    stage_runtime_dlls(out)
    r = subprocess.run([str(out / "lifted_run.exe"), *sys.argv[1:]], cwd=ROOT, env=lift_diff.env(), capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    sys.stderr.write(r.stderr)
    for line in r.stdout.splitlines():
        if "has no host implementation" in line:
            word = int(line.split("trap ")[1][:4], 16)
            print("NEXT: implement %s (%04X) in src/lifted/lifted_host.cpp, then rerun." % (resolve_trap(word), word))
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
