"""JT051 draw intent is compared separately from unverified framebuffer output."""

from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests" / "build" / "asm_diff.exe"


class CopyBitsOracleTests(unittest.TestCase):
    def test_jt051_commands_match_original(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run(
            [str(HARNESS), "--diagnose-jt051"], cwd=ROOT, capture_output=True,
            text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("JT051 draw-command contract: 272 scenarios, 0 failures", result.stdout)
        self.assertIn("original CopyBits branches colour=132 mono=140", result.stdout)
        self.assertIn("RESULT: INCOMPLETE", result.stdout)
        self.assertNotIn("DIFF", result.stdout)


if __name__ == "__main__":
    unittest.main()
