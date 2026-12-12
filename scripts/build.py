#!/usr/bin/env python3
"""
build.py -- run the ninja build with a correct environment.

Why this exists: g++ spawns cc1plus.exe, which exits with a SILENT status 1
(0xC0000135, STATUS_DLL_NOT_FOUND) when C:\\msys64\\mingw64\\bin is not on
PATH -- no error message at all, every TU "fails" with zero diagnostics.
Shells in agent sessions often lack that PATH entry. Always build via:

    python scripts/build.py            # = ninja in build/ with PATH fixed
    python scripts/build.py <args...>  # extra args passed to ninja

Also: copies the SDL2 runtime DLL into build/ if the local copy is stale
or missing. Without a working SDL2.dll the built exe aborts at startup
with STATUS_ENTRYPOINT_NOT_FOUND (0xC0000139). The source DLL is the
mingw64 toolchain's bundled one. Skips the copy if --no-sdl2dll is passed.
"""
import hashlib
import os
import shutil
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MINGW_BIN = r"C:\msys64\mingw64\bin"

# Load-time imports of OperationIntercept.exe that live in the mingw64
# toolchain rather than System32. ALL of these must sit next to the exe or the
# image fails to load before main() with STATUS_DLL_NOT_FOUND (0xC0000135)
# / "%1 is not a valid Win32 application" -- and, because the failure is
# pre-main, with completely empty stdout+stderr.
#
# Check the authoritative list after a linker change with:
#   objdump -p build/OperationIntercept.exe | grep "DLL Name"
RUNTIME_DLLS = (
    "SDL2.dll",
    "libgcc_s_seh-1.dll",     # GCC SEH unwinder (C++ exceptions)
    "libstdc++-6.dll",        # GNU C++ standard library
    "libwinpthread-1.dll",    # transitive dep of BOTH libs above
)


def _sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def copy_runtime_dlls():
    """Stage every mingw64 runtime DLL the exe imports into build/.

    Two distinct failure modes this prevents:

    1. A STALE SDL2.dll (e.g. the Jan 2022 2.0.20 build) -> the exe aborts
       with STATUS_ENTRYPOINT_NOT_FOUND because our code references symbols
       added in newer SDL2 minor versions. Fixed by hash-comparing and
       recopying.
    2. A MISSING libstdc++-6.dll / libgcc_s_seh-1.dll -> the image will not
       load at all ("%1 is not a valid Win32 application"), so the exe only
       runs in a shell that happens to have mingw64/bin on PATH. Staging
       them makes build/OperationIntercept.exe self-contained.
    """
    if "--no-dll-staging" in sys.argv:
        sys.argv.remove("--no-dll-staging")
        return

    build_dir = os.path.join(REPO, "build")
    if not os.path.isdir(build_dir):
        return

    for name in RUNTIME_DLLS:
        src = os.path.join(MINGW_BIN, name)
        dst = os.path.join(build_dir, name)
        if not os.path.exists(src):
            # Toolchain file absent: warn, since a missing import DLL is a
            # pre-main load failure with no diagnostics of its own.
            if not os.path.exists(dst):
                print(f"build.py: WARNING {name} not found in {MINGW_BIN} "
                      f"and not staged in build/ — exe may fail to load.",
                      file=sys.stderr)
            continue
        if os.path.exists(dst):
            try:
                if _sha256(src) == _sha256(dst):
                    continue  # already current
            except OSError:
                pass
        try:
            shutil.copyfile(src, dst)
            print(f"build.py: staged {name} -> build/")
        except OSError as e:
            print(f"build.py: WARNING failed to copy {name}: {e}",
                  file=sys.stderr)


def ensure_legacy_build_configured():
    """Bootstrap the local CMake tree when running in a fresh worktree."""
    setup = subprocess.run(
        [sys.executable, os.path.join(REPO, "scripts", "setup_worktree.py"),
         "--legacy-only", "--quiet"],
        cwd=REPO, capture_output=True, text=True)
    if setup.returncode != 0:
        sys.stdout.write(setup.stdout)
        sys.stderr.write(setup.stderr)
        print("build.py: ERROR legacy harness build is not configured; "
              "run `python scripts/setup_worktree.py` for details.", file=sys.stderr)
        sys.exit(setup.returncode)
    # First-time configuration is useful evidence; repeat no-op checks are quiet.
    if setup.stdout:
        sys.stdout.write(setup.stdout)
    if setup.stderr:
        sys.stderr.write(setup.stderr)


ensure_legacy_build_configured()
copy_runtime_dlls()

env = dict(os.environ)
env["PATH"] = MINGW_BIN + os.pathsep + env.get("PATH", "")
rc = subprocess.run(["ninja"] + sys.argv[1:],
                    cwd=os.path.join(REPO, "build"), env=env).returncode
sys.exit(rc)
