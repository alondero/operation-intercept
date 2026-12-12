#!/usr/bin/env python3
"""Build and smoke-test the machine-lifted Windows x86-64 release package.

The package is intentionally small and explicit: the native executable, its
MinGW/SDL runtime libraries, the original CODE/resource data needed at
runtime, and generated documentation/manifest files. It deliberately excludes
generated lifted C++, object files, test captures, and build-system state.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MINGW_BIN = Path(os.environ.get("MINGW_BIN", r"C:\msys64\mingw64\bin"))

from setup_worktree import find_cmake  # noqa: E402
# The release artifact is the optimized CMake production application, not the
# -O0 instrumented development harness: same machine-lifted game and host, but
# GUI-subsystem, interactive-by-default, and built for players rather than
# tracing.
LIFTED_EXE = ROOT / "build/app/OperationIntercept.exe"
INPUT_SCRIPT = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"

RUNTIME_DLLS = (
    "SDL2.dll",
    "libgcc_s_seh-1.dll",
    "libstdc++-6.dll",
    "libwinpthread-1.dll",
)
CODE_SEGMENTS = (1, 2, 4, 5, 7, 8)
FORBIDDEN_PATTERNS = (
    re.compile(r"(^|/)lifted_(seg\d+|dispatch)\.cpp$"),
    re.compile(r"\.(o|obj)$", re.IGNORECASE),
    re.compile(r"(^|/)input\.sha256$"),
    re.compile(r"(^|/)CMakeFiles(/|$)"),
    re.compile(r"(^|/)a5-[^/]*\.bin$"),
)

README = """Operation Intercept - machine-lifted Windows x86-64 runtime

Run OperationIntercept.exe. The executable resolves its default data files
relative to itself, so it may be launched from another working directory.
Keep the directory layout intact.

Runtime data:
- resources/code/CODE_1.bin, CODE_2.bin, CODE_4.bin, CODE_5.bin,
  CODE_7.bin, and CODE_8.bin are the original 68k CODE byte streams used by
  the machine-lifted runtime. CODE 0 is the original jump-table resource and
  is already represented in the compiled program, so it is not a runtime file.
- assets/mac/Operation Intercept.rsrc is the original application resource
  fork. It supplies pictures, color tables, sounds references, preferences,
  statistics, and high-score resources.
- assets/mac/Sounds.rsrc is the original companion sound resource fork.
- assets/mac/manifest.json records byte provenance for those resource forks.

Runtime libraries:
- SDL2.dll provides video, input, and audio.
- libgcc_s_seh-1.dll, libstdc++-6.dll, and libwinpthread-1.dll are required
  MinGW C++ runtime libraries.

Current authenticity boundary:
This package is playable evidence for the machine-lifted static
recompilation, but it is not pixel- or timing-authentic proof against an
original Macintosh capture. Text uses the OFL-licensed Systemless Kurrajong
and Ironbark replacement strikes with classic-compatible layout metrics; they
are not Apple-original Geneva or New York glyph data. Frame pacing is a host
scheduler cap, and accepted scene references are regression references rather
than authoritative original-hardware references.
"""


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def ensure_lifted_build() -> None:
    env = dict(os.environ)
    env["PATH"] = str(MINGW_BIN) + os.pathsep + env.get("PATH", "")
    configure = subprocess.run(
        [str(find_cmake()), "-S", str(ROOT), "-B", str(ROOT / "build/app"), "-G", "Ninja",
         "-DCMAKE_BUILD_TYPE=Release",
         "-DCMAKE_CXX_COMPILER=C:/msys64/mingw64/bin/g++.exe",
         "-DCMAKE_C_COMPILER=C:/msys64/mingw64/bin/gcc.exe"],
        cwd=ROOT, capture_output=True, text=True, timeout=300, env=env,
    )
    if configure.returncode != 0 and not LIFTED_EXE.is_file():
        raise RuntimeError("production configure failed:\n" + configure.stdout + configure.stderr)
    build = subprocess.run(
        [str(find_cmake()), "--build", str(ROOT / "build/app")],
        cwd=ROOT, capture_output=True, text=True, timeout=1200, env=env,
    )
    if build.returncode != 0:
        raise RuntimeError("production build failed:\n" + build.stdout + build.stderr)
    if not LIFTED_EXE.is_file():
        raise RuntimeError(f"production executable missing: {LIFTED_EXE}")
    # GUI-subsystem executable: stage the MinGW runtime DLLs the same way the
    # harness does, since the CMake build does not copy them.
    for name in RUNTIME_DLLS:
        source = MINGW_BIN / name
        target = LIFTED_EXE.parent / name
        if source.is_file() and not target.is_file():
            target.write_bytes(source.read_bytes())


def copy_runtime(package: Path) -> None:
    package.mkdir(parents=True)
    shutil.copyfile(LIFTED_EXE, package / "OperationIntercept.exe")
    for name in RUNTIME_DLLS:
        source = MINGW_BIN / name
        if not source.is_file():
            raise RuntimeError(f"required runtime library missing: {source}")
        shutil.copyfile(source, package / name)
    for segment in CODE_SEGMENTS:
        source = ROOT / "resources/code" / f"CODE_{segment}.bin"
        target = package / "resources/code" / source.name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
    for name in ("Operation Intercept.rsrc", "Sounds.rsrc", "manifest.json"):
        source = ROOT / "assets/mac" / name
        target = package / "assets/mac" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
    shutil.copyfile(ROOT / "src/lifted/systemless_fonts_OFL.txt", package / "systemless_fonts_OFL.txt")
    (package / "README-RUNTIME.txt").write_text(README, encoding="utf-8")


def generated_artifact_audit(package: Path) -> dict:
    files = sorted(path.relative_to(package).as_posix() for path in package.rglob("*") if path.is_file())
    forbidden = [name for name in files if any(pattern.search(name) for pattern in FORBIDDEN_PATTERNS)]
    return {
        "passed": not forbidden,
        "file_count": len(files),
        "forbidden": forbidden,
        "policy": "no generated lifted C++, object files, build-system state, or test captures",
    }


def read_u32be(data: bytes, offset: int) -> int:
    return int.from_bytes(data[offset:offset + 4], "big", signed=True)


def smoke_test(package: Path) -> dict:
    exe = package / "OperationIntercept.exe"
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    with tempfile.TemporaryDirectory(prefix="oi-release-smoke-") as temp_name:
        temp = Path(temp_name)
        dump = temp / "a5.bin"
        command = [
            str(exe.resolve()),
            "--interactive",
            "--timebase", "instructions",
            "--pace-frames", "1000",
            "--limit", "4000000",
            "--input", INPUT_SCRIPT,
            "--dump-a5", str(dump),
        ]
        result = subprocess.run(
            command,
            cwd=temp,  # outside the package: proves executable-relative data lookup
            env=env,
            capture_output=True,
            text=True,
            timeout=90,
        )
        output = result.stdout + result.stderr
        counters = re.search(
            r"interactive host: (\d+) video frames, (\d+) key events, (\d+) mouse events, (\d+) sounds queued",
            result.stdout,
        )
        state_ok = False
        state_detail = "A5 dump missing"
        if dump.is_file():
            image = dump.read_bytes()
            ship = 12808 - 0x2D84
            projectile = 12808 - 0x25C0 + 20 * 0x24
            state = {
                "ship_x": read_u32be(image, ship + 0x1E),
                "ship_y": read_u32be(image, ship + 0x22),
                "ship_horizontal_velocity": read_u32be(image, ship + 0x36),
                "ship_vertical_velocity": read_u32be(image, ship + 0x3A),
                "projectile_active": image[projectile],
                "projectile_x": read_u32be(image, projectile + 2),
                "projectile_y": read_u32be(image, projectile + 6),
                "projectile_owner": int.from_bytes(image[projectile + 0x1A:projectile + 0x1C], "big"),
                "projectile_type": int.from_bytes(image[projectile + 0x1E:projectile + 0x20], "big"),
            }
            state_ok = state == {
                "ship_x": 284,
                "ship_y": 468,
                "ship_horizontal_velocity": 4,
                "ship_vertical_velocity": 0,
                "projectile_active": 1,
                "projectile_x": 246,
                "projectile_y": 254,
                "projectile_owner": 1,
                "projectile_type": 4,
            }
            state_detail = state
        smoke = {
            "passed": False,
            "command": command,
            "working_directory": str(temp),
            "returncode": result.returncode,
            "interactive_video_frames": int(counters.group(1)) if counters else 0,
            "interactive_key_events": int(counters.group(2)) if counters else 0,
            "interactive_mouse_events": int(counters.group(3)) if counters else 0,
            "interactive_sounds_queued": int(counters.group(4)) if counters else 0,
            "exact_boot_to_fire_state": state_detail,
            "output_tail": output.splitlines()[-20:],
        }
        smoke["passed"] = (
            result.returncode in (0, 4)
            and smoke["interactive_video_frames"] >= 100
            and smoke["interactive_key_events"] >= 9
            and smoke["interactive_sounds_queued"] >= 1
            and state_ok
            and "has no host implementation" not in output
        )
        return smoke


def write_archive(package: Path) -> Path:
    archive = Path(str(package) + ".zip")
    if archive.exists():
        archive.unlink()
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED) as zipped:
        for path in sorted(package.rglob("*")):
            if path.is_file():
                zipped.write(path, path.relative_to(package).as_posix())
    return archive


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "build/release/operation-intercept-windows-x86_64",
                        help="package directory to create; <out>.zip is also written")
    parser.add_argument("--force", action="store_true",
                        help="replace an existing generated package directory and archive")
    args = parser.parse_args()
    package = args.out.resolve()
    if package.exists():
        if not args.force:
            raise SystemExit(f"package output already exists; choose a new --out or remove it first: {package}")
        shutil.rmtree(package)
    archive_path = Path(str(package) + ".zip")
    if archive_path.exists():
        if not args.force:
            raise SystemExit(f"package archive already exists; choose a new --out or remove it first: {archive_path}")
        archive_path.unlink()

    ensure_lifted_build()
    copy_runtime(package)
    audit = generated_artifact_audit(package)
    smoke = smoke_test(package)

    files = {}
    for path in sorted(package.rglob("*")):
        if path.is_file():
            relative = path.relative_to(package).as_posix()
            files[relative] = {"bytes": path.stat().st_size, "sha256": sha256_file(path)}
    manifest = {
        "schema_version": 1,
        "package_kind": "operation-intercept-machine-lifted-windows-x86_64",
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "runtime_asset_documentation": "README-RUNTIME.txt",
        "generated_artifact_audit": audit,
        "smoke": smoke,
        "files": files,
    }
    (package / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    archive = write_archive(package)
    print(f"package: {package}")
    print(f"archive: {archive}")
    print(f"generated-artifact audit: {'PASS' if audit['passed'] else 'FAIL'}")
    print(f"interactive boot-to-fire smoke: {'PASS' if smoke['passed'] else 'FAIL'}")
    return 0 if audit["passed"] and smoke["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
