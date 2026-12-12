"""Original random scaling must preserve raw trap values and remain quarantined."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests/build/asm_diff.exe"

class RandomContractTests(unittest.TestCase):
    def test_original_scaling_matches_raw_word_samples(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run([str(HARNESS), "--diagnose-jt084"], cwd=ROOT,
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2, result.stderr + result.stdout)
        self.assertIn("JT084 raw-WORD contract: 3200 scenarios, 0 failures", result.stdout)
        self.assertIn("099E Random caller: 4403 scenarios, 0 failures", result.stdout)
        self.assertIn("seed/stream unverified", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

if __name__ == "__main__":
    unittest.main()
