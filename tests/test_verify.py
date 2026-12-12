#!/usr/bin/env python3
"""Focused tests for native-resolution screenshot verification."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image


REPO_ROOT = Path(__file__).resolve().parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from scripts import verify  # noqa: E402


class NativeGeometryTests(unittest.TestCase):
    @staticmethod
    def _is_hud_yellow(pixel):
        red, green, blue = pixel[:3]
        return red > 180 and green > 140 and blue < 100 and red + green > 360

    def test_native_hud_and_toolbar_regions(self):
        self.assertEqual(verify.P1_REGION, (568, 0, 72, 162))
        self.assertEqual(verify.P2_REGION, (568, 318, 72, 162))
        self.assertEqual(verify.TITLE_TOOLBAR_REGION, (0, 448, 568, 32))

    def test_proportional_diff_is_rejected(self):
        image = [[(0, 0, 0, 255)] * 2 for _ in range(2)]
        with self.assertRaisesRegex(
            verify.VerificationError, "proportional.*disabled"
        ):
            verify.diff_score(
                image, image, 0, 0, 0, 0, 2, 2, ref_w=1, ref_h=2
            )

    def test_manifest_covers_every_state_and_declares_valid_rectangles(self):
        manifest = verify.load_reference_manifest()
        self.assertEqual(set(manifest["references"]), set(verify.ALL_STATES))
        for state, spec in manifest["references"].items():
            with self.subTest(state=state):
                with Image.open(verify.REFERENCE_DIR / spec["file"]) as image:
                    self.assertEqual(image.size, tuple(spec["image_size"]))
                self.assertEqual(
                    verify._sha256(verify.REFERENCE_DIR / spec["file"]),
                    spec["sha256"],
                )
                x, y, width, height = spec["content_rect"]
                self.assertLessEqual(x + width, spec["image_size"][0])
                self.assertLessEqual(y + height, spec["image_size"][1])
                self.assertEqual(
                    (width, height), tuple(spec["native_rect"][2:])
                )
                self.assertIn(
                    spec["comparison_status"],
                    {"authoritative-native", "diagnostic-native-crop", "diagnostic-partial"},
                )

    def test_manifest_alignment_matches_resource_hud_fingerprint(self):
        """Every declared origin preserves PICT 128's yellow HUD-border mask."""
        manifest = verify.load_reference_manifest()
        with Image.open(REPO_ROOT / "assets/images/128.4-bitpictures.png") as image:
            atlas = image.convert("RGB")
            yellow_points = [
                (x, y)
                for y in range(162)
                for x in range(72)
                if self._is_hud_yellow(atlas.getpixel((x, y)))
            ]

        self.assertGreater(len(yellow_points), 1000)
        for state, spec in manifest["references"].items():
            with self.subTest(state=state), Image.open(
                verify.REFERENCE_DIR / spec["file"]
            ) as image:
                reference = image.convert("RGB")
                ref_x, ref_y, _, _ = spec["content_rect"]
                native_x, native_y, native_w, native_h = spec["native_rect"]
                matched = compared = 0
                for panel_y in (0, 318):
                    for x, y in yellow_points:
                        screen_x = 568 + x
                        screen_y = panel_y + y
                        if not (
                            native_x <= screen_x < native_x + native_w
                            and native_y <= screen_y < native_y + native_h
                        ):
                            continue
                        compared += 1
                        pixel = reference.getpixel((
                            ref_x + screen_x - native_x,
                            ref_y + screen_y - native_y,
                        ))
                        matched += self._is_hud_yellow(pixel)
                self.assertGreater(compared, 1000)
                self.assertEqual(matched, compared)


class NativeComparisonTests(unittest.TestCase):
    @staticmethod
    def _write_image(path, size, color):
        Image.new("RGBA", size, color).save(path)

    def test_exact_custom_native_images_are_pixel_exact_but_not_authoritative(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            capture = directory / "capture.bmp"
            reference = directory / "custom.png"
            self._write_image(capture, (640, 480), (10, 20, 30, 255))
            self._write_image(reference, (640, 480), (10, 20, 30, 255))

            metrics = verify.verify_full_frame(capture, reference, state="custom")

            self.assertTrue(metrics["pixel_exact"])
            self.assertFalse(metrics["reference_authoritative"])
            self.assertFalse(metrics["capture_authenticity_eligible"])
            self.assertFalse(metrics["authenticity_ready"])
            self.assertEqual(metrics["diff_overall"], 0)
            self.assertEqual(metrics["different_pixels"], 0)
            self.assertEqual(metrics["coverage_fraction"], 1)

    def test_scaled_capture_fails_loudly(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            capture = directory / "capture.bmp"
            reference = directory / "custom.png"
            self._write_image(capture, (1024, 684), (0, 0, 0, 255))
            self._write_image(reference, (640, 480), (0, 0, 0, 255))

            with self.assertRaisesRegex(
                verify.VerificationError,
                r"must be exactly 640x480; got 1024x684",
            ):
                verify.verify_full_frame(capture, reference, state="custom")

    def test_manifest_removes_padding_without_resampling(self):
        with tempfile.TemporaryDirectory() as temp:
            capture = Path(temp) / "capture.bmp"
            # A native capture need not match to prove reference normalization.
            self._write_image(capture, (640, 480), (0, 0, 0, 255))

            prepared = verify._prepare_comparison(
                capture,
                verify.REFERENCE_DIR / "titlescreen.png",
                "title",
            )

            self.assertEqual(verify.image_size(prepared["reference"]), (640, 480))
            self.assertEqual(prepared["native_rect"], (0, 0, 640, 480))
            self.assertEqual(prepared["comparison_mode"], "native-full-frame")
            self.assertEqual(prepared["reference_status"], "diagnostic-native-crop")

    def test_partial_reference_skips_by_default_and_is_never_authentic(self):
        with tempfile.TemporaryDirectory() as temp:
            capture = Path(temp) / "capture.bmp"
            self._write_image(capture, (640, 480), (0, 0, 0, 255))
            reference = verify.REFERENCE_DIR / "shipselection3.png"

            with self.assertRaises(verify.DiagnosticReferenceSkipped):
                verify.verify_full_frame(
                    capture, reference, state="shipselection3"
                )

            metrics = verify.verify_full_frame(
                capture,
                reference,
                state="shipselection3",
                allow_diagnostic_reference=True,
            )
            self.assertEqual(metrics["compared_pixels"], 636 * 478)
            self.assertAlmostEqual(
                metrics["coverage_fraction"], (636 * 478) / (640 * 480)
            )
            self.assertFalse(metrics["authenticity_ready"])
            self.assertEqual(metrics["comparison_mode"], "diagnostic-intersection")


class CaptureSelectionTests(unittest.TestCase):
    @staticmethod
    def _write_capture(path, size=(640, 480), manifested=True):
        Image.new("RGB", size, (1, 2, 3)).save(path)
        if manifested:
            Path(f"{path}.json").write_text(json.dumps({
                "schema_version": 1,
                "capture_kind": "forced-state-diagnostic",
                "authenticity_eligible": False,
                "capture": {
                    "sha256": verify._sha256(path),
                    "width": size[0],
                    "height": size[1],
                },
            }), encoding="utf-8")

    def test_latest_capture_skips_unmanifested_scaled_legacy_files(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            current = directory / "title_current.bmp"
            legacy = directory / "title_legacy.bmp"
            self._write_capture(current)
            self._write_capture(legacy, (1024, 684), manifested=False)
            original = verify.SCREENSHOTS_DIR
            try:
                verify.SCREENSHOTS_DIR = directory
                self.assertEqual(verify.find_latest_capture("title"), current)
            finally:
                verify.SCREENSHOTS_DIR = original

    def test_latest_capture_is_absent_when_only_legacy_files_exist(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            self._write_capture(directory / "title_legacy.bmp", (1024, 684), manifested=False)
            original = verify.SCREENSHOTS_DIR
            try:
                verify.SCREENSHOTS_DIR = directory
                self.assertIsNone(verify.find_latest_capture("title"))
            finally:
                verify.SCREENSHOTS_DIR = original


class BaselineTruthfulnessTests(unittest.TestCase):
    def test_legacy_scaled_baselines_are_not_loaded(self):
        with tempfile.TemporaryDirectory() as temp:
            baseline_file = Path(temp) / "baselines.json"
            baseline_file.write_text('{"gameplay": 218.29}', encoding="utf-8")
            original = verify.BASELINE_FILE
            try:
                verify.BASELINE_FILE = baseline_file
                self.assertEqual(verify.load_baselines(), {})
            finally:
                verify.BASELINE_FILE = original

    def test_capture_manifest_hash_mismatch_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            capture = directory / "capture.bmp"
            reference = directory / "reference.png"
            Image.new("RGB", (640, 480), (1, 2, 3)).save(capture)
            Image.new("RGB", (640, 480), (1, 2, 3)).save(reference)
            Path(f"{capture}.json").write_text(
                json.dumps({
                    "schema_version": 1,
                    "capture_kind": "test",
                    "authenticity_eligible": False,
                    "capture": {
                        "sha256": "0" * 64,
                        "width": 640,
                        "height": 480,
                    },
                }),
                encoding="utf-8",
            )

            with self.assertRaisesRegex(
                verify.VerificationError, "manifested SHA-256"
            ):
                verify.verify_full_frame(capture, reference, state="custom")


class CliTruthfulnessTests(unittest.TestCase):
    def test_single_state_json_is_machine_parseable_and_not_authentic(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            capture = directory / "capture.bmp"
            reference = directory / "reference.png"
            Image.new("RGB", (640, 480), (1, 2, 3)).save(capture)
            Image.new("RGB", (640, 480), (1, 2, 3)).save(reference)

            result = subprocess.run(
                [
                    sys.executable,
                    str(REPO_ROOT / "scripts/verify.py"),
                    "--state", "title",
                    "--capture", str(capture),
                    "--reference", str(reference),
                    "--json",
                ],
                cwd=REPO_ROOT,
                capture_output=True,
                text=True,
            )

            self.assertEqual(result.returncode, 0, result.stderr)
            payload = json.loads(result.stdout)
            self.assertEqual(payload["status"], "PIXEL-EXACT")
            self.assertTrue(payload["metrics"]["pixel_exact"])
            self.assertFalse(payload["authenticity_ready"])

    def test_release_mode_rejects_unprovenanced_capture(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            capture = directory / "capture.bmp"
            reference = directory / "reference.png"
            Image.new("RGB", (640, 480), (1, 2, 3)).save(capture)
            Image.new("RGB", (640, 480), (1, 2, 3)).save(reference)

            result = subprocess.run(
                [
                    sys.executable,
                    str(REPO_ROOT / "scripts/verify.py"),
                    "--state", "title",
                    "--capture", str(capture),
                    "--reference", str(reference),
                    "--require-authenticity",
                    "--json",
                ],
                cwd=REPO_ROOT,
                capture_output=True,
                text=True,
            )

            self.assertEqual(result.returncode, 2)
            payload = json.loads(result.stdout)
            self.assertEqual(payload["status"], "INVALID")
            self.assertIn("provenance sidecar", payload["reason"])


if __name__ == "__main__":
    unittest.main()
