#!/usr/bin/env python3
"""Accepted current-scene reference matrix for the machine-lifted host.

These references are regression references, not proof of authentic rendering.
They pin the current machine-lifted scene output so later host changes are
reviewed as deliberate pixel changes instead of silent regressions.
"""

import argparse
import hashlib
import json
from dataclasses import dataclass
from pathlib import Path
import sys
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from scripts import lifted_capture  # noqa: E402

REFERENCE_DIR = ROOT / "docs" / "current-scene-references"
MANIFEST_PATH = REFERENCE_DIR / "manifest.json"

START_SHIP_SELECTION = "500:124d,510:124u,700:36d,710:36u"
START_GAMEPLAY = START_SHIP_SELECTION + ",1000:36d,1010:36u"
TOOLBAR_HIGHSCORES = (
    "500:mouse:88:465,500:buttond,510:buttonu,"
    "1000:mouse:122:465,1000:buttond,1010:buttonu,"
    "1500:mouse:156:465,1500:buttond,1510:buttonu,"
    "2000:mouse:224:465,2000:buttond,2010:buttonu"
)


@dataclass(frozen=True)
class Scene:
    name: str
    limit: int
    input_script: str | None
    memory_patches: tuple[str, ...] = ()
    visual_note: str = ""

    @property
    def reference_file(self):
        return REFERENCE_DIR / f"{self.name}.png"


SCENES = {
    "title": Scene(
        "title", 1000000, None,
        visual_note="opening title/menu artwork before input",
    ),
    "menu": Scene(
        "menu", 5000000,
        START_GAMEPLAY + ",1100:53d,1110:53u",
        visual_note="menu after Escape returns from gameplay",
    ),
    "shipselection": Scene(
        "shipselection", 2500000, START_SHIP_SELECTION,
        visual_note="ship-selection screen after the first Return",
    ),
    "gameplay": Scene(
        "gameplay", 4000000,
        START_GAMEPLAY + ",1100:49d,1110:49u,1115:124d",
        visual_note="active gameplay after moving right and firing once",
    ),
    "pause": Scene(
        "pause", 5000000,
        START_GAMEPLAY + ",1150:48d,1160:48u",
        visual_note="modal pause panel; Return is intentionally not pressed",
    ),
    "dialog": Scene(
        "dialog", 50000000, START_GAMEPLAY,
        memory_patches=("a5280,2,1,6000000", "a5292,4,1770,6000000"),
        visual_note="high-score name-entry dialog left open",
    ),
    "gameover": Scene(
        "gameover", 50000000, START_GAMEPLAY,
        memory_patches=("a5280,2,1,6000000",),
        visual_note="terminal post-final-life menu return; the original game has no separate Game Over visual",
    ),
    "highscores": Scene(
        "highscores", 450000, TOOLBAR_HIGHSCORES,
        visual_note="high-score screen after mouse selection of overview, settings, key definitions, and high-score toolbar topics",
    ),
}


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def selected_scenes(text):
    if not text:
        return list(SCENES)
    names = [name.strip() for name in text.split(",") if name.strip()]
    unknown = sorted(set(names) - set(SCENES))
    if unknown:
        raise ValueError(f"unknown scene(s): {', '.join(unknown)}")
    return names


def rgb_sha256(path):
    with Image.open(path) as image:
        return hashlib.sha256(image.convert("RGB").tobytes()).hexdigest()


def scene_payload(scene, png_path):
    return {
        "file": png_path.name,
        "sha256": sha256(png_path),
        "pixel_sha256": rgb_sha256(png_path),
        "limit": scene.limit,
        "input_sha256": hashlib.sha256(scene.input_script.encode("utf-8")).hexdigest() if scene.input_script else None,
        "memory_patches": list(scene.memory_patches),
        "visual_note": scene.visual_note,
    }


def write_manifest(entries):
    payload = {
        "schema_version": 1,
        "reference_kind": "machine-lifted-current-regression",
        "authenticity_eligible": False,
        "status": "accepted current-output regression references; not authoritative original-game references",
        "scenes": entries,
    }
    MANIFEST_PATH.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8", newline="\n")


def convert_to_reference(capture_path, scene):
    REFERENCE_DIR.mkdir(parents=True, exist_ok=True)
    with Image.open(capture_path) as image:
        image.convert("RGB").save(scene.reference_file, format="PNG", optimize=True)
    return scene.reference_file


def accept(names, from_current_artifacts=False):
    entries = {}
    with tempfile.TemporaryDirectory() as temp:
        for name in names:
            scene = SCENES[name]
            if from_current_artifacts:
                capture_path = ROOT / "artifacts" / "screenshots" / f"{name}_current.bmp"
                if not capture_path.is_file():
                    raise ValueError(f"current artifact missing for {name}: {capture_path}")
            else:
                capture_path = Path(temp) / f"{name}.bmp"
                lifted_capture.capture(
                    name, capture_path, scene.limit, scene.input_script,
                    patches=list(scene.memory_patches),
                )
            reference = convert_to_reference(capture_path, scene)
            entries[name] = scene_payload(scene, reference)
            print(f"accepted {name}: {reference}")
    if MANIFEST_PATH.is_file():
        existing = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))["scenes"]
        existing.update(entries)
        entries = existing
    write_manifest(entries)
    print(f"manifest: {MANIFEST_PATH}")


def pixels(path):
    with Image.open(path) as image:
        return image.convert("RGB").tobytes()


def check(names):
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    results = {}
    failures = 0
    with tempfile.TemporaryDirectory() as temp:
        for name in names:
            scene = SCENES[name]
            capture_path = Path(temp) / f"{name}.bmp"
            lifted_capture.capture(
                name, capture_path, scene.limit, scene.input_script,
                patches=list(scene.memory_patches),
            )
            reference_path = REFERENCE_DIR / manifest["scenes"][name]["file"]
            match = pixels(capture_path) == pixels(reference_path)
            capture_hash = rgb_sha256(capture_path)
            expected_hash = manifest["scenes"][name]["pixel_sha256"]
            results[name] = {
                "status": "PIXEL-EXACT" if match else "DIFFERENT",
                "capture_pixel_sha256": capture_hash,
                "reference_pixel_sha256": expected_hash,
            }
            if not match:
                failures += 1
            print(f"{name}: {results[name]['status']}")
    print(json.dumps({"scenes": results, "failures": failures}, indent=2))
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for command in ("accept", "check"):
        sub = commands.add_parser(command)
        sub.add_argument("--scenes", help="comma-separated scene subset")
        if command == "accept":
            sub.add_argument("--from-current-artifacts", action="store_true",
                             help="convert already generated artifacts/screenshots/*_current.bmp files")
    args = parser.parse_args()
    try:
        names = selected_scenes(args.scenes)
        if args.command == "accept":
            accept(names, from_current_artifacts=args.from_current_artifacts)
            return 0
        return check(names)
    except (OSError, RuntimeError, ValueError, KeyError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
