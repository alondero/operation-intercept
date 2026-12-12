#!/usr/bin/env python3
"""Build and run Operation Intercept for a headless screenshot capture.

Examples:
  python scripts/game_runner.py --state gameplay
  python scripts/game_runner.py --state title --capture artifacts/title.bmp

``--output`` remains the directory used for timestamped captures. Use
``--capture`` when a caller needs a stable, explicit filename.
"""

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path


# Project paths
PROJECT_ROOT = Path(__file__).parent.parent.resolve()
BUILD_DIR = PROJECT_ROOT / "build"
SRC_DIR = PROJECT_ROOT / "src"
BUILD_SCRIPT = PROJECT_ROOT / "scripts" / "build.py"
BINARY_NAME = "OperationIntercept"
BUILD_CONFIGS = ("Debug", "Release", "RelWithDebInfo", "MinSizeRel")
NATIVE_CAPTURE_SIZE = (640, 480)
CAPTURE_HARNESS_VERSION = "game-runner-diagnostic-v2"
ORIGINAL_RESOURCE_FORK = (
    PROJECT_ROOT / "extracted" / "Operation Intercept" / "Operation Intercept.rsrc"
)

# Keep this public constant for callers which imported the old module. On
# Windows the actual CMake target has an .exe suffix.
BINARY_PATH = BUILD_DIR / (
    f"{BINARY_NAME}.exe" if sys.platform.startswith("win") else BINARY_NAME
)

# All supported states (cmd-line mapping + verifier state names)
ALL_STATES = [
    "opening", "gameplay", "highscores",
    "keybindings", "overview", "setkeybindings",
    "settings", "shipselection", "shipselection2",
    "shipselection3", "title",
]

# State -> --force-state argument sent to the game binary.
# "gameplay" uses --force-gameplay (set up earlier than --force-state).
# All other states use --force-state=NAME which main.cpp interprets to
# initialize A5 globals (game_mode, kAnimState, kAnimDir) so the game
# starts in the requested state without keyboard input.
STATE_TO_FORCE = {
    "gameplay":        ["--force-gameplay"],
    "opening":         ["--force-state=opening"],
    "title":           ["--force-state=title"],
    "shipselection":   ["--force-state=shipselection"],
    "shipselection2":  ["--force-state=shipselection2"],
    "shipselection3":  ["--force-state=shipselection3"],
    "highscores":      ["--force-state=highscores"],
    "overview":        ["--force-state=overview"],
    "settings":        ["--force-state=settings"],
    "keybindings":     ["--force-state=keybindings"],
    "setkeybindings":  ["--force-state=setkeybindings"],
}


def _is_windows(platform_name=None):
    """Return whether *platform_name* (or this host) is Windows."""
    return (platform_name or sys.platform).lower().startswith("win")


def executable_candidates(build_dir=BUILD_DIR, config=None, windows=None):
    """Return likely CMake output paths, in preference order.

    Single-config generators normally put the executable directly in
    ``build/``. Visual Studio and Ninja Multi-Config commonly put it in a
    configuration subdirectory. A few project/toolchain layouts add ``bin``
    or ``src`` as another level, so include those inexpensive fallbacks too.
    """
    build_dir = Path(build_dir)
    windows = _is_windows() if windows is None else windows
    suffixes = (".exe",) if windows else ("", ".exe")

    configs = []
    if config:
        configs.append(config)
    configs.extend(name for name in BUILD_CONFIGS if name not in configs)

    # When a configuration was explicitly requested, prefer its output over a
    # possibly stale executable from a different, single-config build.
    directories = []
    if config:
        directories.extend((
            build_dir / config,
            build_dir / "bin" / config,
            build_dir / "src" / config,
        ))
    directories.extend((build_dir, build_dir / "bin", build_dir / "src"))
    for name in configs:
        if name == config:
            continue
        directories.extend((
            build_dir / name,
            build_dir / "bin" / name,
            build_dir / "src" / name,
        ))

    candidates = []
    seen = set()
    for directory in directories:
        for suffix in suffixes:
            candidate = directory / f"{BINARY_NAME}{suffix}"
            if candidate not in seen:
                seen.add(candidate)
                candidates.append(candidate)
    return candidates


def resolve_binary(build_dir=BUILD_DIR, config=None, windows=None):
    """Find an existing game executable, including multi-config outputs."""
    for candidate in executable_candidates(build_dir, config, windows):
        if candidate.is_file():
            return candidate.resolve()
    return None


def _cmake_generator(cache_path):
    """Read CMAKE_GENERATOR from a cache without depending on CMake itself."""
    try:
        cache_lines = cache_path.read_text(
            encoding="utf-8", errors="replace"
        ).splitlines()
        for line in cache_lines:
            if line.startswith("CMAKE_GENERATOR:") and "=" in line:
                return line.split("=", 1)[1].strip()
    except OSError:
        pass
    return None


def _show_process_output(result):
    if getattr(result, "stdout", None):
        print(result.stdout.rstrip())
    if getattr(result, "stderr", None):
        print(result.stderr.rstrip(), file=sys.stderr)


def _run_build_command(cmd, description, env=None):
    printable_command = subprocess.list2cmdline([str(part) for part in cmd])
    print(f"  {description}: {printable_command}")
    try:
        result = subprocess.run(
            [str(part) for part in cmd],
            cwd=PROJECT_ROOT,
            env=env,
            capture_output=True,
            text=True,
        )
    except OSError as exc:
        print(
            f"  ERROR: Could not start {description.lower()}: {exc}",
            file=sys.stderr,
        )
        return False

    if result.returncode != 0:
        print(f"  ERROR: {description} failed with exit code {result.returncode}.",
              file=sys.stderr)
        _show_process_output(result)
        return False
    return True


def build_project(config=None):
    """Configure when necessary, then build through the project wrapper.

    ``scripts/build.py`` is important on the normal Ninja build: it supplies
    the MinGW runtime PATH and stages the DLLs needed to launch the executable.
    Existing non-Ninja build trees are left intact and use CMake's
    generator-aware build command as a compatibility fallback.
    """
    print("=== Building project ===")
    BUILD_DIR.mkdir(parents=True, exist_ok=True)

    cache_path = BUILD_DIR / "CMakeCache.txt"
    generator = _cmake_generator(cache_path) if cache_path.is_file() else None

    # build.py drives Ninja, so a fresh tree must explicitly use that generator.
    # Re-running configure also repairs a configured Ninja tree whose build file
    # has gone missing.
    ninja_tree = generator is None or "Ninja" in generator
    needs_configure = not cache_path.is_file() or (
        ninja_tree and not (BUILD_DIR / "build.ninja").is_file()
    )
    if needs_configure:
        configure_cmd = ["cmake", "-S", SRC_DIR, "-B", BUILD_DIR]
        if generator is None:
            if not shutil.which("ninja"):
                print(
                    "  ERROR: A fresh build requires Ninja because scripts/build.py "
                    "is the project build wrapper, but ninja was not found on PATH.",
                    file=sys.stderr,
                )
                return False
            configure_cmd.extend(["-G", "Ninja"])
        if not _run_build_command(configure_cmd, "CMake configure"):
            return False
        generator = _cmake_generator(cache_path) or generator or "Ninja"
        ninja_tree = "Ninja" in generator

    if ninja_tree:
        build_cmd = [sys.executable, BUILD_SCRIPT]
        # Ninja Multi-Config selects a configuration through its generated
        # per-config build file. Ordinary Ninja ignores this branch.
        config_file = BUILD_DIR / f"build-{config}.ninja" if config else None
        if config_file and config_file.is_file():
            build_cmd.extend(["-f", config_file.name])
        if not _run_build_command(build_cmd, "Project build"):
            return False
    else:
        print(
            f"  Configured generator is {generator!r}; using its CMake build "
            "fallback (scripts/build.py supports Ninja trees)."
        )
        build_cmd = [
            "cmake", "--build", BUILD_DIR,
            "--parallel", str(os.cpu_count() or 4),
        ]
        if config:
            build_cmd.extend(["--config", config])
        if not _run_build_command(build_cmd, "Project build"):
            return False

    print("  Build succeeded")
    return True


def capture_environment(base_env=None):
    """Return a deterministic SDL environment suitable for headless capture."""
    env = dict(os.environ if base_env is None else base_env)
    env["SDL_AUDIODRIVER"] = "dummy"
    env["SDL_VIDEODRIVER"] = "dummy"
    # Ensure SDL does not try a hardware-only renderer with the dummy backend.
    env["SDL_RENDER_DRIVER"] = "software"
    return env


def find_xvfb(platform_name=None, which=None):
    """Find xvfb-run only on Unix platforms where it is normally usable."""
    platform_name = (platform_name or sys.platform).lower()
    if _is_windows(platform_name) or platform_name == "darwin":
        return None
    if not platform_name.startswith(("linux", "freebsd", "openbsd", "netbsd")):
        return None
    return (which or shutil.which)("xvfb-run")


def game_command(binary_path, screenshot_path, force_flags, xvfb_path=None,
                 extra_flags=None):
    """Construct the capture command; ``xvfb_path=None`` means direct execution.

    ``extra_flags`` is reserved for evidence hooks such as ``--dump-a5``.  It
    is kept separate from the state flags so callers cannot accidentally lose
    the forced-state contract when adding a diagnostic option.
    """
    cmd = [
        str(binary_path),
        "--profile=diagnostic",
        "--screenshot", str(screenshot_path),
    ] + list(extra_flags or []) + list(force_flags)
    if xvfb_path:
        cmd = [str(xvfb_path), "-a"] + cmd
    return cmd


def _timestamped_capture_path(state, output_dir):
    """Choose a timestamped filename which did not exist before this run."""
    timestamp = int(time.time())
    candidate = output_dir / f"{state}_{timestamp}.bmp"
    sequence = 1
    while candidate.exists():
        candidate = output_dir / f"{state}_{timestamp}_{sequence}.bmp"
        sequence += 1
    return candidate


def _prepare_capture_path(state, output_dir, screenshot_path=None):
    """Create the parent directory and guarantee the target starts absent."""
    if screenshot_path is None:
        output_dir = Path(output_dir).expanduser().resolve()
        output_dir.mkdir(parents=True, exist_ok=True)
        return _timestamped_capture_path(state, output_dir)

    screenshot_path = Path(screenshot_path).expanduser().resolve()
    screenshot_path.parent.mkdir(parents=True, exist_ok=True)
    if screenshot_path.exists():
        if not screenshot_path.is_file():
            raise OSError(f"capture target is not a file: {screenshot_path}")
        # An explicit capture path is an overwrite request. Removing it first
        # prevents an old, non-empty image from masquerading as a fresh result.
        screenshot_path.unlink()
    sidecar = Path(f"{screenshot_path}.json")
    if sidecar.is_file():
        sidecar.unlink()
    return screenshot_path


def inspect_native_bmp(path):
    """Return BMP metadata, rejecting corrupt or non-native captures."""
    try:
        with Path(path).open("rb") as handle:
            header = handle.read(54)
    except OSError as exc:
        raise OSError(f"could not read capture: {exc}") from exc

    if len(header) < 34 or header[:2] != b"BM":
        raise ValueError("capture is not a valid Windows BMP")
    dib_size = struct.unpack_from("<I", header, 14)[0]
    if dib_size < 40:
        raise ValueError(f"unsupported BMP DIB header size {dib_size}")
    width, signed_height = struct.unpack_from("<ii", header, 18)
    planes, bits_per_pixel = struct.unpack_from("<HH", header, 26)
    compression = struct.unpack_from("<I", header, 30)[0]
    if width <= 0 or signed_height == 0 or planes != 1:
        raise ValueError("capture has invalid BMP geometry")
    size = (width, abs(signed_height))
    if size != NATIVE_CAPTURE_SIZE:
        raise ValueError(
            f"capture must be {NATIVE_CAPTURE_SIZE[0]}x{NATIVE_CAPTURE_SIZE[1]}; "
            f"got {size[0]}x{size[1]}"
        )
    if bits_per_pixel not in {24, 32}:
        raise ValueError(f"capture has unsupported {bits_per_pixel}-bit pixels")

    # SDL's 32-bit BMP writer uses BI_BITFIELDS.  Record the masks instead of
    # assuming a channel order; this makes a red/blue swap an explicit,
    # machine-checkable provenance failure.  BITMAPV4/V5 stores the masks in
    # the DIB body (offset 54 for the common 108-byte header); the older
    # BITMAPINFOHEADER puts three masks immediately after the DIB.
    channel_masks = None
    if bits_per_pixel == 32 and compression == 3:
        mask_offset = 54 if dib_size >= 108 else 14 + dib_size
        try:
            with Path(path).open("rb") as handle:
                handle.seek(mask_offset)
                raw_masks = handle.read(16)
        except OSError as exc:
            raise OSError(f"could not read BMP channel masks: {exc}") from exc
        if len(raw_masks) < 12:
            raise ValueError("32-bit BI_BITFIELDS capture is missing channel masks")
        masks = struct.unpack_from("<III", raw_masks, 0)
        alpha = struct.unpack_from("<I", raw_masks, 12)[0] if len(raw_masks) >= 16 else 0
        channel_masks = {
            "red": f"0x{masks[0]:08x}",
            "green": f"0x{masks[1]:08x}",
            "blue": f"0x{masks[2]:08x}",
            "alpha": f"0x{alpha:08x}" if alpha else None,
        }

    if bits_per_pixel == 24 and compression == 0:
        pixel_format = "BGR24"
    elif bits_per_pixel == 32 and compression == 3:
        pixel_format = "32-bit BI_BITFIELDS"
    elif bits_per_pixel == 32 and compression == 0:
        pixel_format = "BGRX32"
    else:
        pixel_format = f"BMP-{compression}"
    return {
        "width": size[0],
        "height": size[1],
        "bits_per_pixel": bits_per_pixel,
        "top_down": signed_height < 0,
        "pixel_format": pixel_format,
        "channel_masks": channel_masks,
    }


def _sha256_file(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _sha256_tree(path):
    """Hash relative names and contents of a runtime asset tree."""
    root = Path(path)
    digest = hashlib.sha256()
    for file_path in sorted(p for p in root.rglob("*") if p.is_file()):
        relative = file_path.relative_to(root).as_posix().encode("utf-8")
        digest.update(len(relative).to_bytes(4, "big"))
        digest.update(relative)
        digest.update(bytes.fromhex(_sha256_file(file_path)))
    return digest.hexdigest()


def _git_capture_identity():
    def run_git(*args):
        try:
            result = subprocess.run(
                ["git", *args],
                cwd=PROJECT_ROOT,
                capture_output=True,
                text=True,
            )
        except OSError:
            return None
        return result.stdout.strip() if result.returncode == 0 else None

    status = run_git("status", "--porcelain=v1")
    return {
        "head": run_git("rev-parse", "HEAD"),
        "dirty": None if status is None else bool(status),
    }


def write_capture_manifest(screenshot_path, state, binary_path, command,
                           environment, capture_info):
    """Write an identity sidecar for a forced-state diagnostic capture."""
    screenshot_path = Path(screenshot_path)
    assets_path = PROJECT_ROOT / "assets"
    resource_hash = (
        _sha256_file(ORIGINAL_RESOURCE_FORK)
        if ORIGINAL_RESOURCE_FORK.is_file() else None
    )
    asset_hash = _sha256_tree(assets_path) if assets_path.is_dir() else None
    metadata = {
        "schema_version": 1,
        "harness_version": CAPTURE_HARNESS_VERSION,
        "authenticity_eligible": False,
        "execution_profile": "diagnostic",
        "capture_kind": "forced-state-diagnostic",
        "limitations": [
            "forced state bypasses natural navigation and initialization",
            "Macintosh TickCount is not virtualized",
            "RNG state and consumption are not recorded",
            "no timestamped input sequence is replayed",
        ],
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "state": state,
        "capture": {
            "file": screenshot_path.name,
            "sha256": _sha256_file(screenshot_path),
            "size_bytes": screenshot_path.stat().st_size,
            **capture_info,
        },
        "binary": {
            "path": str(Path(binary_path)),
            "sha256": _sha256_file(binary_path),
        },
        "source": _git_capture_identity(),
        "inputs": {
            "original_resource_fork_sha256": resource_hash,
            "converted_asset_tree_sha256": asset_hash,
        },
        # These fields are intentionally explicit even for a forced-state
        # diagnostic.  A missing/null policy is evidence that the artifact is
        # not admissible as an original-vs-native authenticity trace.
        "provenance": {
            "scenario_id": state,
            "scenario_kind": "forced-state-diagnostic",
            "fixture_sha256": asset_hash,
            "random": {
                "seed": None,
                "tape_sha256": None,
                "policy": "host/default RNG; not recorded",
            },
            "clock": {
                "virtualized": False,
                "policy": "host SDL_GetTicks; sequence not recorded",
                "sequence_sha256": None,
            },
            "input": {
                "replayed": False,
                "sequence_sha256": None,
                "policy": "no timestamped input sequence",
            },
            "display": {
                "canvas": [capture_info["width"], capture_info["height"]],
                "content_rect": [0, 0, capture_info["width"], capture_info["height"]],
                "depth_bits": capture_info["bits_per_pixel"],
                "pixel_format": capture_info["pixel_format"],
                "channel_masks": capture_info["channel_masks"],
                "palette": None,
            },
        },
        "runtime": {
            "platform": sys.platform,
            "working_directory": str(PROJECT_ROOT),
            "sdl_video_driver": environment.get("SDL_VIDEODRIVER"),
            "sdl_audio_driver": environment.get("SDL_AUDIODRIVER"),
            "sdl_render_driver": environment.get("SDL_RENDER_DRIVER"),
        },
        "command": [str(part) for part in command],
    }
    manifest_path = Path(f"{screenshot_path}.json")
    manifest_path.write_text(
        json.dumps(metadata, indent=2) + "\n", encoding="utf-8"
    )
    return manifest_path


def run_game(
    state,
    output_dir,
    verbose=False,
    screenshot_path=None,
    binary_path=None,
    config=None,
    extra_flags=None,
):
    """Run the game and return a newly-created, non-empty screenshot Path.

    The first three parameters retain the original public API. The optional
    ``screenshot_path`` provides deterministic output for automation, while
    ``binary_path`` is useful for callers that already resolved a build target.
    """
    requested_binary = Path(binary_path).resolve() if binary_path else None
    binary_path = requested_binary or resolve_binary(config=config)
    if binary_path is None or not binary_path.is_file():
        if requested_binary:
            detail = f"Requested path: {requested_binary}"
        else:
            searched = "\n".join(
                f"    {path}" for path in executable_candidates(config=config)
            )
            detail = f"Searched:\n{searched}"
        print(
            f"  ERROR: Game executable was not found. {detail}",
            file=sys.stderr,
        )
        return None

    try:
        screenshot_path = _prepare_capture_path(
            state, output_dir, screenshot_path
        )
    except OSError as exc:
        print(
            f"  ERROR: Could not prepare screenshot output: {exc}",
            file=sys.stderr,
        )
        return None

    force_flags = STATE_TO_FORCE.get(state, [])
    xvfb_path = find_xvfb()
    cmd = game_command(
        binary_path, screenshot_path, force_flags, xvfb_path,
        extra_flags=extra_flags,
    )
    env = capture_environment()

    print(f"=== Running game (state={state}) ===")
    print(f"  Command: {subprocess.list2cmdline(cmd)}")
    print(f"  Working directory: {PROJECT_ROOT}")
    print(f"  Output: {screenshot_path}")

    try:
        result = subprocess.run(
            cmd,
            cwd=PROJECT_ROOT,
            env=env,
            capture_output=True,
            text=True,
            timeout=60,
        )
    except subprocess.TimeoutExpired as exc:
        print("  ERROR: Game did not finish within 60 seconds.", file=sys.stderr)
        if verbose:
            if exc.stdout:
                print(f"  stdout:\n{exc.stdout}")
            if exc.stderr:
                print(f"  stderr:\n{exc.stderr}", file=sys.stderr)
        return None
    except OSError as exc:
        print(f"  ERROR: Could not launch game: {exc}", file=sys.stderr)
        return None

    if verbose or result.returncode != 0:
        if result.stdout:
            print(f"  stdout:\n{result.stdout}")
        if result.stderr:
            print(f"  stderr:\n{result.stderr}", file=sys.stderr)

    if result.returncode != 0:
        print(
            f"  ERROR: Game exited with code {result.returncode}.",
            file=sys.stderr,
        )
        return None

    try:
        capture_size = screenshot_path.stat().st_size
    except OSError as exc:
        print(
            f"  ERROR: Game exited successfully but did not create a fresh "
            f"screenshot at {screenshot_path}: {exc}",
            file=sys.stderr,
        )
        return None

    if not screenshot_path.is_file():
        print(
            f"  ERROR: Capture target is not a regular file: {screenshot_path}.",
            file=sys.stderr,
        )
        return None

    if capture_size <= 0:
        print(
            f"  ERROR: Game created an empty screenshot at {screenshot_path}.",
            file=sys.stderr,
        )
        return None

    try:
        capture_info = inspect_native_bmp(screenshot_path)
    except (OSError, ValueError) as exc:
        print(f"  ERROR: Invalid screenshot: {exc}.", file=sys.stderr)
        return None

    try:
        manifest_path = write_capture_manifest(
            screenshot_path,
            state,
            binary_path,
            cmd,
            env,
            capture_info,
        )
    except OSError as exc:
        print(f"  ERROR: Could not write capture manifest: {exc}", file=sys.stderr)
        return None

    print(
        f"  Screenshot saved: {screenshot_path} ({capture_size} bytes, "
        f"{capture_info['width']}x{capture_info['height']}, "
        f"{capture_info['bits_per_pixel']}-bit BMP)"
    )
    print(f"  Diagnostic manifest: {manifest_path}")
    return screenshot_path


def main():
    parser = argparse.ArgumentParser(
        description="Headless game runner with screenshot capture"
    )
    parser.add_argument(
        "--state",
        choices=ALL_STATES,
        default="gameplay",
        help="Game state to capture (default: gameplay)",
    )
    parser.add_argument(
        "--build",
        action=argparse.BooleanOptionalAction,
        default=True,
        help=(
            "Build before capture (default); --no-build deliberately reuses "
            "an existing development binary"
        ),
    )
    parser.add_argument(
        "--config",
        choices=BUILD_CONFIGS,
        help="CMake configuration for a multi-config build",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=PROJECT_ROOT / "artifacts" / "screenshots",
        help="Output directory for timestamped screenshots",
    )
    parser.add_argument(
        "--capture",
        type=Path,
        help=(
            "Exact screenshot path (replaces an existing file; overrides "
            "--output)"
        ),
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Print game stdout/stderr",
    )
    parser.add_argument(
        "--dump-a5",
        type=Path,
        help=(
            "Write the canonical expanded A5 startup image before translated "
            "startup code mutates it"
        ),
    )

    args = parser.parse_args()

    binary_path = resolve_binary(config=args.config)
    if args.build:
        if not build_project(args.config):
            return 1
        binary_path = resolve_binary(config=args.config)

    if binary_path is None:
        searched = "\n".join(
            f"  {path}" for path in executable_candidates(config=args.config)
        )
        print(
            "ERROR: Build completed but OperationIntercept could not be found. "
            f"Searched:\n{searched}",
            file=sys.stderr,
        )
        return 1

    screenshot = run_game(
        args.state,
        args.output,
        args.verbose,
        screenshot_path=args.capture,
        binary_path=binary_path,
        config=args.config,
        extra_flags=(
            ["--dump-a5", str(args.dump_a5)] if args.dump_a5 is not None else None
        ),
    )

    if screenshot:
        print(f"\nScreenshot: {screenshot}")
        return 0
    return 1


if __name__ == "__main__":
    sys.exit(main())
