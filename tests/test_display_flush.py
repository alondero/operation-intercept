"""Display intent requires the two original port switches around CopyBits."""
from pathlib import Path
import subprocess
import unittest

ROOT=Path(__file__).resolve().parents[1]
HARNESS=ROOT/"tests/build/asm_diff.exe"

class DisplayFlushTests(unittest.TestCase):
    def test_original_port_copy_sequence_matches(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result=subprocess.run([str(HARNESS),"--diagnose-0454"],cwd=ROOT,
                              capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode,2,result.stderr+result.stdout)
        self.assertIn("0454 port/copy contract: 657 scenarios, 0 failures",result.stdout)
        self.assertIn("pixels/host ports unverified",result.stdout)
        self.assertNotIn("DIFF",result.stdout)

    def test_original_rectangle_sequence_matches(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result=subprocess.run([str(HARNESS),"--diagnose-04c4"],cwd=ROOT,
                              capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode,2,result.stderr+result.stdout)
        self.assertIn("04C4 rectangle contract: 2101 scenarios, 0 failures",result.stdout)
        self.assertNotIn("DIFF",result.stdout)

    def test_absent_rectangle_runtime_fails_loudly(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result=subprocess.run([str(HARNESS),"--probe-diagnostic-04c4"],cwd=ROOT,
                              capture_output=True,text=True,timeout=10)
        self.assertEqual(result.returncode,3,result.stderr)
        self.assertIn("Diagnostic rectangle paint blocked",result.stderr)

if __name__=="__main__":
    unittest.main()
