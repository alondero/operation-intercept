"""HUD state and ordered commands are separate from original font/pixel parity."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests" / "build" / "asm_diff.exe"

class HudOracleTests(unittest.TestCase):
    def test_hud_commands_match_original(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run([str(HARNESS), "--diagnose-hud"], cwd=ROOT,
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("HUD local contract: 688 scenarios, 0 failures", result.stdout)
        self.assertIn("RESULT: INCOMPLETE", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

if __name__ == "__main__":
    unittest.main()
