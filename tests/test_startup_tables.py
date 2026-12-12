"""Original startup-table blocks, bounded-memory failure, and profile exclusion."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests/build/asm_diff.exe"

class StartupTablesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")

    def test_original_colour_and_refresh_blocks_match(self):
        result = subprocess.run([str(HARNESS), "--diagnose-startup-tables"],
                                cwd=ROOT, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("Startup address tables contract: 624 cases, 0 failures", result.stdout)
        self.assertIn("natural startup unverified", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

    def test_invalid_storage_fails_loudly(self):
        for kind in ("negative-row", "negative-column", "oversized", "unmapped",
                     "end-overflow", "wrap-address"):
            with self.subTest(kind=kind):
                result = subprocess.run([str(HARNESS),
                    "--probe-diagnostic-startup-tables-invalid", kind],
                    cwd=ROOT, capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertIn("require bounded mapped storage", result.stderr)

if __name__ == "__main__":
    unittest.main()
