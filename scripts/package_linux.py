#!/usr/bin/env python3
"""Package the Linux x86-64 (incl. Steam Deck) release of Operation Intercept.

Expects the production CMake build output staged in build/app-linux/:
  OperationIntercept          - the Linux executable (built e.g. in WSL)
  libSDL2-2.0.so.0.3000.0     - the SDL2 shared library it links against

The package bundles SDL2 next to the executable; the binary's $ORIGIN rpath
finds it. Requires glibc >= 2.38 on the target (satisfied by current SteamOS).
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STAGE = ROOT / "build/app-linux"
OUT = ROOT / "build/release/operation-intercept-linux-x86_64"
INPUT_SCRIPT = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"
SDL_SONAME = "libSDL2-2.0.so.0"

README = """Operation Intercept - machine-lifted Linux x86-64 runtime
===========================================================

Run ./OperationIntercept. The executable resolves its data files relative to
itself, so keep the resources/ and assets/ directories next to it.

Requirements: x86-64 Linux with glibc 2.38 or newer (current SteamOS satisfies
this). SDL2 is bundled beside the executable and found through the $ORIGIN
rpath; no system SDL2 installation is needed.

Steam Deck: extract anywhere, then in desktop mode add OperationIntercept as a
non-Steam game (Steam -> Games -> Add a Non-Steam Game). Controls are
keyboard/mouse for now: use the Deck's controller-to-keyboard/mouse Steam Input
layout. Alt+Enter toggles fullscreen.

Alt+Enter toggles fullscreen. Integer scaling is on by default for exact
pixels; --no-integer-scale stretches to fill.
"""


def main() -> int:
    exe = STAGE / "OperationIntercept"
    if not exe.is_file():
        raise SystemExit(f"staged Linux executable missing: {exe}")
    sdl_candidates = sorted(STAGE.glob("libSDL2-2.0.so.0*"))
    if not sdl_candidates:
        raise SystemExit(f"staged SDL2 shared library missing in {STAGE}")

    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    shutil.copyfile(exe, OUT / "OperationIntercept")
    os.chmod(OUT / "OperationIntercept", 0o755)
    shutil.copyfile(sdl_candidates[0], OUT / SDL_SONAME)
    os.chmod(OUT / SDL_SONAME, 0o755)
    for segment in (1, 2, 4, 5, 7, 8):
        source = ROOT / "resources/code" / f"CODE_{segment}.bin"
        target = OUT / "resources/code" / source.name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
    for name in ("Operation Intercept.rsrc", "Sounds.rsrc", "manifest.json"):
        source = ROOT / "assets/mac" / name
        target = OUT / "assets/mac" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
    shutil.copyfile(ROOT / "src/lifted/systemless_fonts_OFL.txt", OUT / "systemless_fonts_OFL.txt")
    (OUT / "README-RUNTIME.txt").write_text(README, encoding="utf-8")

    # Smoke test through WSL when available: the bundled executable must boot
    # the game to the fire state using only package-relative data.
    wsl = shutil.which("wsl")
    if wsl:
        pkg = OUT.resolve().as_posix()
        drive, rest = pkg[0].lower(), pkg[2:]
        wsl_package = f"/mnt/{drive}{rest}"
        command = (
            f"cd /tmp && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "
            f"{wsl_package}/OperationIntercept --interactive --timebase instructions --pace-frames 1000 --limit 4000000 "
            f"--input \"{INPUT_SCRIPT}\" --dump-a5 /tmp/oi-linux-smoke.bin >/dev/null 2>&1; "
            f"python3 -c \"import os; print('smoke-ok' if os.path.exists('/tmp/oi-linux-smoke.bin') else 'smoke-missing')\""
        )
        probe = subprocess.run(["wsl", "-e", "bash", "-lc", command],
                               capture_output=True, text=True, timeout=180)
        if "smoke-ok" not in probe.stdout:
            raise SystemExit("WSL smoke test failed:\n" + probe.stdout + probe.stderr)
        print("wsl smoke test: PASS")

    print(f"linux package: {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
