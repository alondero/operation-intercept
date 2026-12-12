"""Collision evidence includes active sound events; audible output remains unproved."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests" / "build" / "asm_diff.exe"

class CollisionOracleTests(unittest.TestCase):
    def test_collision_state_matches_original(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run([str(HARNESS), "--diagnose-collision"], cwd=ROOT,
                                capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertRegex(result.stdout,
            r"collision local contract: \d+ scenarios, 0 failures, 9/9 branches")
        self.assertIn("collision span fuzz: 2000 trials, 0 failures", result.stdout)
        self.assertNotIn("RESULT: INCOMPLETE", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

if __name__ == "__main__":
    unittest.main()
