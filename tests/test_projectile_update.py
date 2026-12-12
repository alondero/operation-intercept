"""Projectile dispatch compares real callees and Random consumption."""
from pathlib import Path
import subprocess
import unittest
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
import generate_projectile_tables
ROOT=Path(__file__).resolve().parents[1]
HARNESS=ROOT/"tests/build/asm_diff.exe"
class ProjectileUpdateTests(unittest.TestCase):
    def test_original_dispatch_and_random_consumption_match(self):
        if not HARNESS.is_file(): self.skipTest("Build the differential harness first")
        result=subprocess.run([str(HARNESS),"--diagnose-projectiles"],cwd=ROOT,
                              capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode,2,result.stderr+result.stdout)
        self.assertIn("Projectile update contract: 4840 scenarios, 0 failures",result.stdout)
        self.assertNotIn("DIFF",result.stdout)
        self.assertIn("Projectile tables contract: 178 initializers, 1104 animation cases, 1104 dispatcher cases, 0 failures",result.stdout)
        self.assertIn("runtime unverified",result.stdout)
    def test_initializer_data_matches_byte_checked_original(self):
        self.assertEqual((ROOT/"src/projectile_tables.inc").read_text(),generate_projectile_tables.generate())

if __name__=="__main__": unittest.main()
