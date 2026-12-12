"""Pause sequence parity against the original CODE, without a live bridge claim."""

from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests" / "build" / "asm_diff.exe"


class PauseOracleTests(unittest.TestCase):
    def setUp(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")

    def test_pause_state_and_ordered_calls_match_original(self):
        result = subprocess.run(
            [str(HARNESS), "--diagnose-pause"], cwd=ROOT, capture_output=True,
            text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("pause local contract: 272 scenarios, 0 failures", result.stdout)
        self.assertEqual(result.stdout.count(" PASS"), 272)
        self.assertIn("RESULT: INCOMPLETE", result.stdout)
        self.assertNotIn("FAIL", result.stdout)

    def test_missing_host_pause_bridge_fails_loudly(self):
        result = subprocess.run(
            [str(HARNESS), "--probe-diagnostic-pause"], cwd=ROOT,
            capture_output=True, text=True, timeout=10,
        )
        self.assertEqual(result.returncode, 3, result.stderr)
        self.assertIn("Diagnostic pause blocked: no verified pause runtime bridge", result.stderr)


if __name__ == "__main__":
    unittest.main()
