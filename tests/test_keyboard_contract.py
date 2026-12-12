"""The native keyboard adapter must preserve original Mac key bytes."""
from pathlib import Path
import subprocess
import unittest

ROOT=Path(__file__).resolve().parents[1]
HARNESS=ROOT/"tests/build/asm_diff.exe"

class KeyboardContractTests(unittest.TestCase):
    def test_original_capture_and_poll_match_native_adapter(self):
        if not HARNESS.is_file():
            self.skipTest("Build the differential harness first")
        result=subprocess.run([str(HARNESS),"--diagnose-keyboard"],cwd=ROOT,
                              capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode,2,result.stderr+result.stdout)
        self.assertIn("Keyboard byte contract: 2304 polls, 18 capture fixtures, 0 failures",result.stdout)
        self.assertIn("host event delivery unverified",result.stdout)
        self.assertNotIn("DIFF",result.stdout)

if __name__=="__main__":
    unittest.main()
