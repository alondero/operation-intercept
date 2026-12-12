"""JT066 may use a caller register; missing context must stay quarantined."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests" / "build" / "asm_diff.exe"

class RegisterContextTests(unittest.TestCase):
    def run_probe(self, flag):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        return subprocess.run([str(HARNESS),flag],cwd=ROOT,capture_output=True,text=True,timeout=30)

    def test_original_register_and_state_match(self):
        result=self.run_probe("--diagnose-jt066")
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertIn("JT066 register contract: 2048 scenarios, 0 failures",result.stdout)
        self.assertNotIn("DIFF",result.stdout)

    def test_authentic_explicit_register_context_is_preserved(self):
        result=self.run_probe("--probe-authentic-jt066-context")
        self.assertEqual(result.returncode,0,result.stderr)

if __name__ == "__main__":
    unittest.main()
