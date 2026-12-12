#!/usr/bin/env python3
"""Machine-lifted scene capture contract."""

import hashlib
import json
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from scripts import lifted_capture, verify  # noqa: E402


def test_clut129_capture_palette_uses_reference_mac_gamma():
    palette = lifted_capture.load_clut129(ROOT / "assets/mac/Operation Intercept.rsrc")
    assert palette[:16] == [
        (255, 255, 255), (252, 246, 16), (255, 133, 9), (231, 23, 19),
        (189, 19, 14), (168, 0, 255), (0, 0, 224), (0, 0, 193),
        (59, 202, 44), (0, 133, 39), (120, 75, 16), (171, 145, 91),
        (209, 209, 209), (158, 158, 158), (98, 98, 98), (0, 0, 0),
    ]


def run_capture(capture):
    return subprocess.run(
        [
            sys.executable,
            str(ROOT / "scripts/lifted_capture.py"),
            "--scene", "title",
            "--capture", str(capture),
            "--limit", "1000000",
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=120,
    )


def test_lifted_title_capture_is_deterministic_and_auto_selected(tmp_path):
    capture = tmp_path / "title_current.bmp"
    first = run_capture(capture)
    assert first.returncode == 0, first.stdout + first.stderr
    assert capture.is_file()
    sidecar = Path(f"{capture}.json")
    assert sidecar.is_file()

    with Image.open(capture) as image:
        assert image.size == (640, 480)
        pixels = list(image.convert("RGB").getdata())
    assert len(set(pixels)) > 1, "capture is a blank frame"
    background = max(set(pixels), key=pixels.count)
    assert background == (0, 0, 0), (
        "standard QuickDraw blackColor must resolve to black, not truncate "
        f"to a low palette nibble; predominant color was {background}"
    )

    first_hash = hashlib.sha256(capture.read_bytes()).hexdigest()
    second = run_capture(capture)
    assert second.returncode == 0, second.stdout + second.stderr
    assert hashlib.sha256(capture.read_bytes()).hexdigest() == first_hash

    original = verify.SCREENSHOTS_DIR
    try:
        verify.SCREENSHOTS_DIR = tmp_path
        assert verify.find_latest_capture("title") == capture
        comparison = verify._state_result("title")
    finally:
        verify.SCREENSHOTS_DIR = original
    assert comparison["capture"] == str(capture)
    assert comparison["status"] in {"DIFFERENT", "PIXEL-EXACT"}
    assert comparison["metrics"]["compared_pixels"] == 640 * 480
    assert comparison["metrics"]["coverage_fraction"] == 1.0

    # PICT playback must place real title imagery in the frame. The text-only
    # capture had about ten thousand non-black pixels and 49,820 reference
    # differences after the standard-colour repair. Replacement typography
    # reduced the diagnostic difference to 4,875 pixels; keep a causal margin
    # without returning to the old loose threshold.
    non_black = sum(1 for pixel in pixels if pixel != (0, 0, 0))
    assert non_black > 45000
    assert comparison["metrics"]["different_pixels"] < 7000

    manifest = json.loads(sidecar.read_text(encoding="utf-8"))
    assert manifest["capture_kind"] == "machine-lifted-diagnostic"
    assert manifest["authenticity_eligible"] is False
    assert manifest["capture"]["sha256"] == first_hash


def test_bitsrect_diagnostic_render_matches_one_bit_resource_artwork(tmp_path):
    assets = {
        1136: "assets/images/1136.1-bitslider.png",
        1137: "assets/images/1137.1-bitLRsliderbox.png",
        1138: "assets/images/1138.1-bitUDsliderbox.png",
    }
    for resource_id, asset_name in assets.items():
        raw_path = tmp_path / f"pict{resource_id}.indexes"
        result = subprocess.run(
            [
                sys.executable,
                str(ROOT / "scripts/lifted_run.py"),
                "--limit", "100000",
                "--render-pict", str(resource_id),
                "--dump-screen", str(raw_path),
            ],
            cwd=ROOT,
            capture_output=True,
            text=True,
            timeout=120,
        )
        assert result.returncode in (0, 4), result.stdout + result.stderr
        raw = raw_path.read_bytes()
        assert len(raw) == lifted_capture.EXPECTED_RAW_SIZE

        with Image.open(ROOT / asset_name) as asset_image:
            asset = asset_image.convert("RGBA")
        for y in range(asset.height):
            for x in range(asset.width):
                red, green, blue, alpha = asset.getpixel((x, y))
                assert alpha == 255
                expected = 15 if (red, green, blue) == (0, 0, 0) else 0
                assert raw[y * lifted_capture.WIDTH + x] == expected, (
                    resource_id, x, y, expected, raw[y * lifted_capture.WIDTH + x]
                )


def pict_source_colors(resource_id):
    fork = (ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes()
    data = lifted_capture.find_resource(fork, b"PICT", resource_id)
    opcode_pos = next(pos for pos in (58, 62) if data[pos:pos + 2] in (bytes((0x00, 0x98)), bytes((0x00, 0x99))))
    pos = opcode_pos + 2 + 2 + 8 + 36
    count = int.from_bytes(data[pos + 6:pos + 8], "big") + 1
    pos += 8
    colors = []
    for _ in range(count):
        colors.append(tuple(data[pos + channel] for channel in (2, 4, 6)))
        pos += 8
    return colors


def test_packbitsrgn_diagnostic_render_matches_resource_artwork_and_mask(tmp_path):
    assets = {
        129: "assets/images/129.4-bitlogo.png",
        141: "assets/images/141.4-bitKeyboardII.png",
        142: "assets/images/142.4-bitExtendedKeyboard.png",
        143: "assets/images/143.4-bitSelectedkeys.png",
    }
    for resource_id, asset_name in assets.items():
        raw_path = tmp_path / f"pict{resource_id}.indexes"
        result = subprocess.run(
            [
                sys.executable,
                str(ROOT / "scripts/lifted_run.py"),
                "--limit", "100000",
                "--render-pict", str(resource_id),
                "--dump-screen", str(raw_path),
            ],
            cwd=ROOT,
            capture_output=True,
            text=True,
            timeout=120,
        )
        assert result.returncode in (0, 4), result.stdout + result.stderr
        raw = raw_path.read_bytes()
        assert len(raw) == lifted_capture.EXPECTED_RAW_SIZE

        colors = pict_source_colors(resource_id)
        color_to_index = {color: index for index, color in enumerate(colors)}
        with Image.open(ROOT / asset_name) as asset_image:
            asset = asset_image.convert("RGBA")
        mismatches = []
        for y in range(asset.height):
            for x in range(asset.width):
                red, green, blue, alpha = asset.getpixel((x, y))
                actual = raw[y * lifted_capture.WIDTH + x]
                if alpha == 0:
                    expected = 15
                else:
                    expected = color_to_index[(red, green, blue)]
                if actual != expected:
                    mismatches.append((x, y, alpha, expected, actual))
        assert mismatches == [], (resource_id, len(mismatches), mismatches[:20])


def test_indexed_pict_diagnostic_renders_match_converted_resource_artwork(tmp_path):
    for resource_id in range(128, 146):
        asset_path = next((ROOT / "assets/images").glob(f"{resource_id}.4-bit*.png"))
        raw_path = tmp_path / f"pict{resource_id}.indexes"
        result = subprocess.run(
            [
                sys.executable,
                str(ROOT / "scripts/lifted_run.py"),
                "--limit", "100000",
                "--render-pict", str(resource_id),
                "--dump-screen", str(raw_path),
            ],
            cwd=ROOT,
            capture_output=True,
            text=True,
            timeout=120,
        )
        assert result.returncode in (0, 4), result.stdout + result.stderr
        raw = raw_path.read_bytes()
        colors = pict_source_colors(resource_id)
        color_to_index = {color: index for index, color in enumerate(colors)}
        with Image.open(asset_path) as asset_image:
            asset = asset_image.convert("RGBA")
        mismatches = []
        for y in range(asset.height):
            for x in range(asset.width):
                red, green, blue, alpha = asset.getpixel((x, y))
                actual = raw[y * lifted_capture.WIDTH + x]
                expected = 15 if alpha == 0 else color_to_index[(red, green, blue)]
                if actual != expected:
                    mismatches.append((x, y, alpha, expected, actual))
        assert mismatches == [], (resource_id, len(mismatches), mismatches[:10])


def test_palette_probe_copies_clut_entries_with_palette_manager_layout(tmp_path):
    result = subprocess.run(
        [
            sys.executable,
            str(ROOT / "scripts/lifted_run.py"),
            "--limit", "100000",
            "--palette-probe",
            "--dump-screen", str(tmp_path / "palette.indexes"),
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert result.returncode in (0, 4), result.stdout + result.stderr
    assert "[palette-probe] entries=16 size=272" in result.stdout
    assert "[palette-probe] entry0 rgb=(ffff,ffff,ffff) usage=2 tolerance=0" in result.stdout
    assert "[palette-probe] entry4 rgb=(a6cc,0607,0487) usage=2 tolerance=0" in result.stdout
    assert "[palette-probe] entry15 rgb=(0000,0000,0000) usage=2 tolerance=0" in result.stdout
    assert "[palette-probe] tolerant fore entry4=6" in result.stdout
    assert "[palette-probe] explicit fore entry5=5" in result.stdout
    assert "[palette-probe] tolerant back entry7=1" in result.stdout


def test_text_probe_uses_classic_compatible_font_metrics_and_artwork(tmp_path):
    for font, size, expected_width in ((2, 12, 60), (3, 9, 43), (3, 10, 47)):
        raw_path = tmp_path / f"text{font}-{size}.indexes"
        result = subprocess.run(
            [
                sys.executable,
                str(ROOT / "scripts/lifted_run.py"),
                "--limit", "100000",
                "--render-text", f"{font},{size},0,Operation",
                "--dump-screen", str(raw_path),
            ],
            cwd=ROOT,
            capture_output=True,
            text=True,
            timeout=120,
        )
        assert result.returncode in (0, 4), result.stdout + result.stderr
        assert f"[text-probe] width={expected_width}" in result.stdout
        if (font, size) != (3, 9):
            continue

        raw = raw_path.read_bytes()
        assert len(raw) == lifted_capture.EXPECTED_RAW_SIZE
        # Geneva 9 'O' at pen x=10, baseline=40: seven rows high, with the
        # top row .###. beginning at x=11 and the second row #...# at x=10/14.
        assert raw[33 * lifted_capture.WIDTH + 11] == 15
        assert raw[33 * lifted_capture.WIDTH + 12] == 15
        assert raw[33 * lifted_capture.WIDTH + 13] == 15
        assert raw[33 * lifted_capture.WIDTH + 10] == 0
        assert raw[34 * lifted_capture.WIDTH + 10] == 15
        assert raw[34 * lifted_capture.WIDTH + 14] == 15
        assert raw[34 * lifted_capture.WIDTH + 11] == 0


def test_text_probe_reports_classic_new_york10_line_metrics(tmp_path):
    result = subprocess.run(
        [
            sys.executable,
            str(ROOT / "scripts/lifted_run.py"),
            "--limit", "100000",
            "--render-text", "2,10,0,O",
            "--dump-screen", str(tmp_path / "ny10.indexes"),
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert result.returncode in (0, 4), result.stdout + result.stderr
    # Measured classic New York 10 GetFontInfo values, as encoded in
    # Systemless's compatibility metadata: ascent, descent, widMax, leading.
    assert "metrics=10,2,13,0" in result.stdout


def test_text_mode_probe_distinguishes_copy_erase_from_srcor_overlay(tmp_path):
    result = subprocess.run(
        [
            sys.executable,
            str(ROOT / "scripts/lifted_run.py"),
            "--limit", "100000",
            "--text-mode-probe",
            "--dump-screen", str(tmp_path / "text-mode.indexes"),
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert result.returncode in (0, 4), result.stdout + result.stderr
    assert "[text-mode-probe] copy-zero=1 copy-tail=1 copy-ascent=1 copy-outside=9 copy-bottom=9 copy-ink=15" in result.stdout
    assert "[text-mode-probe] or-zero=9 or-tail=9 or-ascent=9 or-ink=15" in result.stdout


def test_copybits_probe_clips_to_current_port_regions(tmp_path):
    raw_path = tmp_path / "copybits.indexes"
    result = subprocess.run(
        [
            sys.executable,
            str(ROOT / "scripts/lifted_run.py"),
            "--limit", "100000",
            "--copybits-probe",
            "--dump-screen", str(raw_path),
        ],
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert result.returncode in (0, 4), result.stdout + result.stderr
    assert "[copybits-mask-probe] center2x2=5555" in result.stdout
    assert "[copybits-mask-probe] corner00=0" in result.stdout
    assert "[copybits-scale-probe] 2x2to4x4=1100110000110011" in result.stdout
    assert "[copybits-probe] complete" in result.stdout

    raw = raw_path.read_bytes()
    assert len(raw) == lifted_capture.EXPECTED_RAW_SIZE
    # The probe copies a 4×4 source rectangle to destination (0,0)-(4,4)
    # while the current port's clip and visible regions intersect at
    # destination x=1..2, y=1..2. CopyBits must respect that intersection.
    for y in range(4):
        for x in range(4):
            expected = 5 if x in (1, 2) and y in (1, 2) else 0
            assert raw[y * lifted_capture.WIDTH + x] == expected, (x, y)

    # One-bit Boolean source modes have unambiguous basic QuickDraw semantics.
    # Color-pixel modes are intentionally not inferred from bit operations on
    # color-table indexes.
    source = [0, 1, 1, 0, 1, 0, 0, 1]
    destination = [0, 0, 1, 1, 0, 1, 0, 1]
    for mode in range(1, 8):
        expected = []
        for src, dst in zip(source, destination):
            if mode == 1:
                value = src | dst
            elif mode == 2:
                value = src ^ dst
            elif mode == 3:
                value = (1 - src) & dst
            elif mode == 4:
                value = 1 - src
            elif mode == 5:
                value = (1 - src) | dst
            elif mode == 6:
                value = (1 - src) ^ dst
            else:
                value = src & dst
            expected.append(str(value))
        line = "[copybits-mode-probe] mode{}={}".format(mode, ''.join(expected))
        assert line in result.stdout


def test_capture_forwards_memory_patches_for_dialog_scenes(monkeypatch, tmp_path):
    commands = []

    def fake_run(command, **kwargs):
        if command[0] == "git":
            return SimpleNamespace(returncode=0, stdout="", stderr="")
        commands.append(command)
        raw_path = Path(command[command.index("--dump-screen") + 1])
        raw_path.write_bytes(bytes(lifted_capture.EXPECTED_RAW_SIZE))
        return SimpleNamespace(returncode=0, stdout="", stderr="")

    monkeypatch.setattr(lifted_capture.subprocess, "run", fake_run)
    output = tmp_path / "dialog.bmp"
    lifted_capture.capture(
        "dialog", output, 1000, input_script="500:36d,510:36u",
        patches=["12fd68,2,8,25782"]
    )

    assert output.is_file()
    assert len(commands) == 1
    assert commands[0][commands[0].index("--patch-memory") + 1] == "12fd68,2,8,25782"
    manifest = json.loads(Path(f"{output}.json").read_text(encoding="utf-8"))
    assert "--patch-memory" in manifest["command"]
    assert manifest["provenance"]["input"]["sequence_sha256"] == hashlib.sha256(
        b"500:36d,510:36u"
    ).hexdigest()
    assert manifest["provenance"]["input"]["memory_patches"] == ["12fd68,2,8,25782"]
