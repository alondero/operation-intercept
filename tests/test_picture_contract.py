"""Picture lifecycle and composition evidence is bounded by modeled Toolbox traps."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests/build/asm_diff.exe"

class PictureContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")

    def test_picture_matrix_and_completed_offscreen_caller(self):
        result = subprocess.run([str(HARNESS), "--diagnose-colour-port"], cwd=ROOT,
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("JT048 picture contract: 2020 cases, 16 JT063 boundaries, 0 failures; branches=501/501/501/501", result.stdout)
        self.assertIn("Offscreen picture composition: 64 completed callers, 0 failures", result.stdout)
        self.assertIn("QuickDraw/resource/pixel effects unverified", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

    def test_missing_dependencies_reject_before_callbacks(self):
        for kind in ("missing", "incomplete"):
            with self.subTest(kind=kind):
                result = subprocess.run([str(HARNESS), "--probe-diagnostic-picture-" + kind],
                    cwd=ROOT, capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 3, result.stdout + result.stderr)
                self.assertIn("requires an explicit picture runtime", result.stderr)
                self.assertIn("Picture rejected before callbacks", result.stderr)

    def test_unmapped_master_and_frame_fail_loudly(self):
        for kind in ("master", "frame"):
            with self.subTest(kind=kind):
                result = subprocess.run([str(HARNESS), "--probe-diagnostic-picture-" + kind],
                    cwd=ROOT, capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertIn("requires mapped picture records", result.stderr)

if __name__ == "__main__":
    unittest.main()
