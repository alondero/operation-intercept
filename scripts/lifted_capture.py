#!/usr/bin/env python3
"""Capture the machine-lifted host's indexed framebuffer as a native BMP.

This is diagnostic scene evidence for the active machine-lifted path.  The
capture sidecar deliberately remains authenticity-ineligible until input,
clock, and asset provenance are complete.
"""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
WIDTH = 640
HEIGHT = 480
EXPECTED_RAW_SIZE = WIDTH * HEIGHT
HARNESS_VERSION = "lifted-capture-v1"


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def find_resource(fork, wanted_type, wanted_id):
    def be16(offset):
        return int.from_bytes(fork[offset:offset + 2], "big")

    def be32(offset):
        return int.from_bytes(fork[offset:offset + 4], "big")

    data_offset = be32(0)
    map_offset = be32(4)
    types = map_offset + be16(map_offset + 24)
    for type_index in range(be16(types) + 1):
        entry = types + 2 + 8 * type_index
        if fork[entry:entry + 4] != wanted_type:
            continue
        refs = types + be16(entry + 6)
        for ref_index in range(be16(entry + 4) + 1):
            ref = refs + 12 * ref_index
            resource_id = int.from_bytes(fork[ref:ref + 2], "big", signed=True)
            if resource_id != wanted_id:
                continue
            offset = data_offset + (int.from_bytes(fork[ref + 4:ref + 8], "big") & 0xFFFFFF)
            size = be32(offset)
            return fork[offset + 4:offset + 4 + size]
    raise ValueError("required clut 129 resource not found")


def mac_gamma_channel(value):
    return int(255 * ((value / 255) ** (1 / 1.45)))


def load_clut129(path):
    data = find_resource(Path(path).read_bytes(), b"clut", 129)
    count = int.from_bytes(data[6:8], "big") + 1
    palette = [(0, 0, 0)] * 256
    offset = 8
    for _ in range(count):
        value = int.from_bytes(data[offset:offset + 2], "big")
        red = int.from_bytes(data[offset + 2:offset + 4], "big") >> 8
        green = int.from_bytes(data[offset + 4:offset + 6], "big") >> 8
        blue = int.from_bytes(data[offset + 6:offset + 8], "big") >> 8
        palette[value & 0xFF] = tuple(map(mac_gamma_channel, (red, green, blue)))
        offset += 8
    return palette


def git_identity():
    def git(*args):
        result = subprocess.run(
            ["git", *args], cwd=ROOT, capture_output=True, text=True
        )
        return result.stdout.strip() if result.returncode == 0 else None

    return {
        "head": git("rev-parse", "HEAD"),
        "dirty": bool(git("status", "--porcelain")),
    }


def write_sidecar(capture, scene, command):
    input_script = None
    patches = []
    index = 0
    while index < len(command):
        if command[index] == "--input" and index + 1 < len(command):
            input_script = command[index + 1]
            index += 1
        elif command[index] == "--patch-memory" and index + 1 < len(command):
            patches.append(command[index + 1])
            index += 1
        index += 1
    payload = {
        "schema_version": 1,
        "harness_version": HARNESS_VERSION,
        "capture_kind": "machine-lifted-diagnostic",
        "authenticity_eligible": False,
        "state": scene,
        "capture": {
            "file": capture.name,
            "sha256": sha256(capture),
            "size_bytes": capture.stat().st_size,
            "width": WIDTH,
            "height": HEIGHT,
        },
        "source": git_identity(),
        "command": command,
        "provenance": {
            "scenario_id": scene,
            "random": {"seed": None, "tape_sha256": None},
            "clock": {"virtualized": True, "sequence_sha256": None},
            "input": {
                "sequence_sha256": hashlib.sha256(input_script.encode("utf-8")).hexdigest() if input_script else None,
                "memory_patches": patches,
            },
            "display": {"pixel_format": "BGR24", "source": "machine-lifted indexed PixMap", "gamma": "Mac 1.45 floor"},
        },
    }
    sidecar = Path(f"{capture}.json")
    sidecar.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    return sidecar


def capture(scene, output, limit, input_script=None, patches=None):
    output = Path(output).resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    palette = load_clut129(ROOT / "assets/mac/Operation Intercept.rsrc")
    with tempfile.TemporaryDirectory() as temp:
        raw_path = Path(temp) / "screen.indexes"
        command = [
            sys.executable,
            str(ROOT / "scripts/lifted_run.py"),
            "--limit", str(limit),
            "--dump-screen", str(raw_path),
        ]
        if input_script:
            command += ["--input", input_script]
        for patch in patches or []:
            command += ["--patch-memory", patch]
        result = subprocess.run(
            command, cwd=ROOT, capture_output=True, text=True, timeout=120
        )
        if result.returncode not in (0, 4):
            sys.stderr.write(result.stdout)
            sys.stderr.write(result.stderr)
            raise RuntimeError(f"lifted capture run failed with code {result.returncode}")
        raw = raw_path.read_bytes() if raw_path.is_file() else b""

    if len(raw) != EXPECTED_RAW_SIZE:
        raise RuntimeError(
            f"lifted framebuffer dump must be {EXPECTED_RAW_SIZE} bytes; got {len(raw)}"
        )
    image = Image.new("RGB", (WIDTH, HEIGHT))
    image.putdata([palette[index] for index in raw])
    if output.exists():
        output.unlink()
    sidecar = Path(f"{output}.json")
    if sidecar.exists():
        sidecar.unlink()
    image.save(output, format="BMP")
    sidecar = write_sidecar(output, scene, command)
    print(f"Screenshot: {output}")
    print(f"Diagnostic manifest: {sidecar}")
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scene", required=True)
    parser.add_argument("--capture", type=Path,
                        help="exact output path (default: artifacts/screenshots/<scene>_current.bmp)")
    parser.add_argument("--limit", type=int, default=1000000)
    parser.add_argument("--input", help="lifted_run raw-key input script")
    parser.add_argument("--patch-memory", action="append", default=[],
                        help="forward a lifted_run memory patch; may be repeated")
    args = parser.parse_args()
    try:
        output = args.capture or ROOT / "artifacts" / "screenshots" / f"{args.scene}_current.bmp"
        capture(args.scene, output, args.limit, args.input, patches=args.patch_memory)
    except (OSError, RuntimeError, ValueError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
