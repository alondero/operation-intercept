#!/usr/bin/env python3
"""Current scene-reference matrix contract."""

import hashlib
import json
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))


def test_scene_matrix_covers_required_milestone_scenes():
    from scripts import scene_matrix

    assert tuple(scene_matrix.SCENES) == (
        "title", "menu", "shipselection", "gameplay", "pause", "dialog", "gameover", "highscores"
    )
    for scene in scene_matrix.SCENES.values():
        assert scene.limit > 0
        assert scene.input_script is not None or scene.name == "title"
        assert scene.reference_file.name == f"{scene.name}.png"


def test_scene_matrix_highscores_uses_mouse_toolbar_sequence():
    from scripts import scene_matrix

    script = scene_matrix.SCENES["highscores"].input_script
    assert "mouse:88:465" in script
    assert "mouse:122:465" in script
    assert "mouse:156:465" in script
    assert "mouse:224:465" in script
    assert scene_matrix.SCENES["highscores"].limit == 450000


def test_scene_matrix_identifies_terminal_gameover_as_menu_return():
    from scripts import scene_matrix

    assert "no separate" in scene_matrix.SCENES["gameover"].visual_note
    assert scene_matrix.SCENES["gameover"].memory_patches == ("a5280,2,1,6000000",)


def test_scene_reference_manifest_hash_pins_pixels_not_png_encoding(tmp_path):
    from scripts import scene_matrix

    image_path = tmp_path / "pixel.png"
    Image.new("RGB", (1, 1), (12, 34, 56)).save(image_path)
    payload = scene_matrix.scene_payload(scene_matrix.SCENES["title"], image_path)
    assert payload["pixel_sha256"] == hashlib.sha256(bytes([12, 34, 56])).hexdigest()


def test_scene_reference_manifest_uses_portable_lf_newlines(tmp_path, monkeypatch):
    from scripts import scene_matrix

    manifest = tmp_path / "manifest.json"
    monkeypatch.setattr(scene_matrix, "MANIFEST_PATH", manifest)
    image_path = tmp_path / "pixel.png"
    Image.new("RGB", (1, 1), (12, 34, 56)).save(image_path)
    entries = {"title": scene_matrix.scene_payload(scene_matrix.SCENES["title"], image_path)}
    scene_matrix.write_manifest(entries)
    data = manifest.read_bytes()
    assert b"\r" not in data
    assert data.endswith(b"\n")


def test_scene_matrix_accept_subset_preserves_existing_manifest_entries(tmp_path, monkeypatch):
    from scripts import scene_matrix

    reference_dir = tmp_path / "references"
    reference_dir.mkdir()
    manifest = reference_dir / "manifest.json"
    monkeypatch.setattr(scene_matrix, "REFERENCE_DIR", reference_dir)
    monkeypatch.setattr(scene_matrix, "MANIFEST_PATH", manifest)

    image_path = tmp_path / "seed.png"
    Image.new("RGB", (1, 1), (12, 34, 56)).save(image_path)
    scene_matrix.write_manifest({
        "title": scene_matrix.scene_payload(scene_matrix.SCENES["title"], image_path)
    })

    def fake_capture(name, capture_path, limit, input_script=None, patches=None):
        Image.new("RGB", (1, 1), (65, 67, 68)).save(capture_path)

    monkeypatch.setattr(scene_matrix.lifted_capture, "capture", fake_capture)
    scene_matrix.accept(["dialog"])

    written = json.loads(manifest.read_text(encoding="utf-8"))
    assert tuple(written["scenes"]) == ("title", "dialog")
