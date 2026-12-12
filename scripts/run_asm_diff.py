#!/usr/bin/env python3
"""CI gate: 68k differential faithfulness test.

Builds and runs tests/asm_diff.cpp, which executes the ORIGINAL 68k routine
(via the vendored Musashi core, on the real CODE_*.bin bytes) and the C++
TRANSLATION on identical A5-world inputs, then diffs the resulting game state.

A nonzero exit from the harness means a translation diverged from the original
on at least one field — a faithfulness bug. This catches a class of error that
screenshots and citation review miss (wrong A5 offsets, off-by-one slot scans,
fixed-point scale errors), with no human in the loop.

Usage:  python scripts/run_asm_diff.py
Exit:   0 = all translations under test are faithful; nonzero = divergence.

Drives the MSYS2 MinGW compiler directly (no bash) for portability. The harness
links against the real game objects, so this script rebuilds them via
scripts/build.py FIRST -- without that step an edit to src/*.cpp is invisible
here and the harness happily reports GREEN against the previous translation.
See memory/feedback_asm_diff_stale_objects.md. Pass --no-rebuild to skip it
when you have only touched tests/ or the Musashi vendor tree.

Use --diagnose-22a2 for the focused CODE_8 input/state matrix or
--diagnose-pause for pause state/call order. Exit 2 deliberately reports
incomplete live contracts even when local probes match.
"""
import os
import subprocess
import sys

from musashi_generator import ensure_generated

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MSYS = r"C:\msys64\mingw64"
CC = os.path.join(MSYS, "bin", "gcc.exe")
CXX = os.path.join(MSYS, "bin", "g++.exe")
M = os.path.join("tests", "vendor", "musashi")
OUT = os.path.join("tests", "build")

# 68000-only: disable higher CPU variants (avoids unused decode paths).
DEFS = [f"-DM68K_EMULATE_{x}=0" for x in
        ("010", "EC020", "020", "030", "040", "PMMU")]
GAME_INC = ["-Isrc", "-IPomme/src", "-IPomme/src/QD3D",
            "-isystem", os.path.join(MSYS, "include", "SDL2")]
GAME_OBJS = [os.path.join("build", "CMakeFiles", "OperationIntercept.dir",
                          f"{n}.cpp.obj") for n in
             ("mac_compat", "seg1", "seg2", "seg4", "seg5", "seg7", "seg8",
              "texture_manager")]
LIBS = [os.path.join(MSYS, "lib", "libSDL2.dll.a"),
        os.path.join(MSYS, "lib", "libSDL2main.a"),
        os.path.join("build", "pomme_build", "libPomme.a"),
        "-lkernel32", "-luser32", "-lgdi32", "-lwinspool", "-lshell32",
        "-lole32", "-loleaut32", "-luuid", "-lcomdlg32", "-ladvapi32"]


def run(cmd, **kw):
    print("+", " ".join(cmd))
    # Ensure mingw64\bin is on PATH for every child: g++ spawns cc1plus.exe,
    # which dies with a SILENT exit 1 (0xC0000135, DLL not found) if the
    # MinGW DLLs aren't resolvable. Same for the runtime DLLs at run time.
    env = kw.pop("env", None) or dict(os.environ)
    env["PATH"] = os.path.join(MSYS, "bin") + os.pathsep + env.get("PATH", "")
    return subprocess.run(cmd, cwd=REPO, env=env, **kw).returncode


def main():
    os.makedirs(os.path.join(REPO, OUT), exist_ok=True)

    # 0. Rebuild the game objects the harness links against. Skipping this is
    #    how you get a GREEN run that tested the PREVIOUS translation --
    #    see memory/feedback_asm_diff_stale_objects.md.
    if "--no-rebuild" not in sys.argv:
        if run([sys.executable, os.path.join("scripts", "build.py")],
               stdout=subprocess.DEVNULL):
            print("ERROR: scripts/build.py failed — refusing to run the harness "
                  "against stale objects.", file=sys.stderr)
            return 1

    # 1. Generate Musashi opcode tables if missing or stale. m68kops.h is
    #    ignored local state, so this is mandatory in a clean worktree even
    #    though m68kops.c itself is tracked.
    try:
        ensure_generated(REPO)
    except (OSError, RuntimeError) as exc:
        print(f"ERROR: failed to generate Musashi opcode tables: {exc}", file=sys.stderr)
        return 1

    # 2. Compile the Musashi core (C).
    core = {"m68kcpu": "m68kcpu.c", "m68kops": "m68kops.c",
            "m68kdasm": "m68kdasm.c", "softfloat": "softfloat/softfloat.c",
            "sane_softfloat_oracle": "../../sane_softfloat_oracle.c"}
    for obj, src in core.items():
        if run([CC, "-O2", *DEFS, f"-I{M}", "-MMD", "-MF", os.path.join(OUT, obj + ".d"), "-c", os.path.join(M, src),
                "-o", os.path.join(OUT, obj + ".o")]):
            return 1

    # 3. Compile the harness (C++).
    if run([CXX, "-O2", "-std=c++20", *DEFS, "-Itests", "-Isrc", "-MMD", "-MF", os.path.join(OUT, "asm_diff.d"),
            "-IPomme/src", "-IPomme/src/QD3D", "-isystem", os.path.join(MSYS,"include","SDL2"), "-c",
            "tests/asm_diff.cpp", "-o", os.path.join(OUT, "asm_diff.o")]):
        return 1

    # 4. Link against the real, already-compiled game objects.
    core_objs = [os.path.join(OUT, o + ".o") for o in core]
    if run([CXX, "-O2", "-o", os.path.join(OUT, "asm_diff.exe"),
            os.path.join(OUT, "asm_diff.o"), *GAME_OBJS, *core_objs, *LIBS]):
        print("ERROR: harness link failed (run `cd build && ninja` first?)",
              file=sys.stderr)
        return 1

    # 5. Run, with the MSYS runtime DLLs (SDL2.dll etc.) on PATH.
    env = dict(os.environ)
    env["PATH"] = os.path.join(MSYS, "bin") + os.pathsep + env.get("PATH", "")
    flags = [flag for flag in ("--diagnose-22a2", "--diagnose-pause", "--diagnose-jt051", "--diagnose-jt078", "--diagnose-jt077", "--diagnose-hud", "--diagnose-4620", "--diagnose-menu-copy", "--diagnose-5426", "--diagnose-54fe", "--diagnose-5266", "--diagnose-jt062", "--diagnose-collision", "--diagnose-jt066", "--diagnose-jt084", "--diagnose-jt026", "--diagnose-jt000", "--diagnose-0454", "--diagnose-04c4", "--diagnose-keyboard", "--diagnose-enemy", "--diagnose-projectiles", "--diagnose-startup", "--diagnose-startup-resources", "--diagnose-startup-palettes", "--diagnose-startup-ports", "--diagnose-startup-sane", "--diagnose-startup-windows", "--diagnose-colour-blits", "--diagnose-startup-tables", "--diagnose-colour-port", "--diagnose-region-helpers", "--diagnose-jt076", "--diagnose-shutdown", "--diagnose-35e6", "--diagnose-menu-cursor", "--diagnose-offscreen-mono", "--diagnose-jt069", "--diagnose-jt046") if flag in sys.argv]
    if len(flags) > 1:
        print("ERROR: choose one focused diagnostic", file=sys.stderr)
        return 1
    diagnostic = bool(flags)
    if not flags or any(flag in flags for flag in ("--diagnose-startup-resources", "--diagnose-startup-palettes", "--diagnose-startup-ports", "--diagnose-startup-sane", "--diagnose-startup-windows", "--diagnose-colour-blits")):
        from prepare_mac_resources import prepare_oracle
        prepare_oracle()
    rc = run([os.path.join(REPO, OUT, "asm_diff.exe"), *flags], env=env)
    if diagnostic:
        if flags[0] == "--diagnose-collision":
            print(f"\nASM-DIFF: focused drive_180A exit {rc}; the same drive is part of the live suite.")
        elif flags[0] == "--diagnose-jt000":
            print(f"\nASM-DIFF: focused drive_jt000 exit {rc}; the same drive is part of the live suite.")
        elif flags[0] == "--diagnose-jt062":
            print(f"\nASM-DIFF: focused drive_jt062 exit {rc}; the same drive is part of the live suite.")
        else:
            print(f"\nASM-DIFF: {flags[0]} diagnostic exit {rc}; not a live faithfulness drive.")
        return rc
    print("\nASM-DIFF: all translations under test are faithful." if rc == 0
          else f"\nASM-DIFF: FAILED (exit {rc}) — a translation diverged.",
          file=sys.stderr if rc else sys.stdout)
    return rc


if __name__ == "__main__":
    sys.exit(main())
