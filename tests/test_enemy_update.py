"""Enemy bounds and movement must match the unchanged original loop."""
from pathlib import Path
import subprocess
import unittest
ROOT=Path(__file__).resolve().parents[1]
HARNESS=ROOT/"tests/build/asm_diff.exe"
class EnemyUpdateTests(unittest.TestCase):
    def test_original_enemy_update_matches(self):
        if not HARNESS.is_file(): self.skipTest("Build the differential harness first")
        result=subprocess.run([str(HARNESS),"--diagnose-enemy"],cwd=ROOT,
                              capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode,2,result.stderr+result.stdout)
        self.assertIn("Enemy update contract: 1956 scenarios, 0 failures",result.stdout)
        self.assertNotIn("DIFF",result.stdout)
        self.assertIn("active collision/drawing unverified",result.stdout)
if __name__=="__main__": unittest.main()
