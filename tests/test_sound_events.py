"""Sound call/state evidence must remain separate from audible output parity."""

from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests" / "build" / "asm_diff.exe"


class SoundEventOracleTests(unittest.TestCase):
    def test_jt078_sound_calls_match_original(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run(
            [str(HARNESS), "--diagnose-jt078"], cwd=ROOT, capture_output=True,
            text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("JT078 sound-event contract: 334 scenarios, 0 failures", result.stdout)
        self.assertIn("RESULT: INCOMPLETE", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

    def test_jt077_sound_calls_match_original(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run(
            [str(HARNESS), "--diagnose-jt077"], cwd=ROOT, capture_output=True,
            text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("JT077 sound-event contract: 366 scenarios, 0 failures", result.stdout)
        self.assertIn("RESULT: INCOMPLETE", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

    def test_authentic_profile_rejects_partial_sound_paths(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        for flag in ("--probe-authentic-jt077", "--probe-authentic-jt079", "--probe-authentic-sound-cleanup"):
            with self.subTest(flag=flag):
                result = subprocess.run([str(HARNESS), flag], cwd=ROOT,
                                        capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 3, result.stderr)
                self.assertIn("Authentic profile blocked", result.stderr)


if __name__ == "__main__":
    unittest.main()
