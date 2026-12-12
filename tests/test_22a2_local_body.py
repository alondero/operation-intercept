"""The original CODE bytes must match the native tick's local state matrix."""

from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests" / "build" / "asm_diff.exe"


class SecondaryTickOracleTests(unittest.TestCase):
    def test_local_state_matrix_matches_without_claiming_live_parity(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run(
            [str(HARNESS), "--diagnose-22a2"], cwd=ROOT, capture_output=True,
            text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("RESULT: INCOMPLETE", result.stdout)
        self.assertIn("0 total field divergences", result.stdout)
        self.assertIn("call-site coverage: 12/12", result.stdout)
        self.assertEqual(result.stdout.count("full A5 image: 0 differing bytes"), 217)
        self.assertIn("tick matrix: 217 cases; 106 with sound events", result.stdout)
        chronology = re.findall(r"ordered tick events: (\d+) original / (\d+) native", result.stdout)
        self.assertEqual(len(chronology), 217)
        self.assertTrue(all(original == native for original, native in chronology))
        sound = re.findall(r"sound events: (\d+) / (\d+)", result.stdout)
        self.assertEqual(len(sound), 217)
        self.assertTrue(all(original == native for original, native in sound))
        self.assertEqual(sum(int(original) for original, _ in sound), 766)
        self.assertNotIn("DIFF ", result.stdout)
        self.assertNotIn("RUNAWAY", result.stderr)


if __name__ == "__main__":
    unittest.main()
