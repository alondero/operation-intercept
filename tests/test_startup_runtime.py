"""Full colour startup stays bounded by its explicitly declared oracle effects."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from compare_startup import collect, object_freshness, parse_run, stale_inputs
from generate_startup_motion import startup_motion

HARNESS = ROOT / "tests/build/asm_diff.exe"


class StartupRuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")
        with tempfile.TemporaryDirectory() as folder:
            cls.report = collect(Path(folder) / "startup.json")

    def test_complete_controller_returns_and_failure_entries(self):
        self.assertTrue(self.report["local_parity"], self.report)
        self.assertIsNone(self.report["first_difference"])
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual(self.report["cases"]["returning"], 128)
        self.assertEqual(self.report["cases"]["error_boundaries"], 48)

    def test_repeat_determinism_and_meaningful_fault_sensitivity(self):
        runs = self.report["runs"]
        self.assertEqual(len(runs), 2, self.report)
        self.assertEqual(runs[0]["sha256"], runs[1]["sha256"])
        for run in runs:
            faults = run["faults"]
            self.assertEqual(len(faults), 18)
            for fault in range(1, 10):
                rows = [row for row in faults if row["fault"] == fault]
                self.assertEqual(len(rows), 2)
                self.assertTrue(all(row["first_difference"] != "UNDETECTED" for row in rows))
                if fault == 9:
                    self.assertTrue(all("toolbox" in row["first_difference"] for row in rows))

    def test_authentic_and_incomplete_dependencies_reject_before_effects(self):
        for flag, code in (("--probe-authentic-startup-owned", 3),
                           ("--probe-diagnostic-startup-incomplete", 3),
                           ("--probe-diagnostic-startup-dependencies", 3),
                           ("--probe-diagnostic-startup-constants", 2),
                           ("--probe-diagnostic-startup-unmapped", 2)):
            with self.subTest(flag=flag):
                result = subprocess.run([str(HARNESS), flag], cwd=ROOT,
                                        capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, code, result.stdout + result.stderr)
                self.assertIn("Startup rejected before state mutation or Toolbox callbacks", result.stderr)

    def test_generated_movement_writes_still_match_original_code_bytes(self):
        self.assertEqual((ROOT / "src/startup_motion_tables.inc").read_bytes(),
                         startup_motion().encode("utf-8"))

    def test_missing_completion_and_hidden_divergence_cannot_pass(self):
        summary = "Colour startup contract: 176 cases, 128 returned, 48 original error boundaries, 0 failures\n"
        incomplete = summary + "RESULT: INCOMPLETE\n"
        self.assertFalse(parse_run(2, incomplete, "")["matched"])
        fault_output = "".join(f"STARTUP_FAULT {n} first=toolbox[4].arguments\n"
                               for _ in range(2) for n in range(1, 10))
        output = incomplete + fault_output + "Startup fault sensitivity: 18/18 meaningful divergences detected\n"
        self.assertTrue(parse_run(2, output, "")["matched"])
        self.assertFalse(parse_run(2, output.replace("toolbox[4].arguments", "UNDETECTED", 1), "")["matched"])
        damaged = "DIFF startup case=7 first=A5[-0x135E] original_PC=00102816 original_SP=00BFFE00\n"
        result = parse_run(1, output + damaged, "")
        self.assertFalse(result["matched"])
        self.assertEqual(result["first_difference"], {"case": 7, "field": "A5[-0x135E]"})

    def test_newer_source_or_missing_harness_rejects_stale_evidence(self):
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / "harness.exe"
            source = Path(folder) / "source.cpp"
            binary.write_bytes(b"binary")
            source.write_bytes(b"source")
            os.utime(binary, (100, 100))
            os.utime(source, (200, 200))
            self.assertEqual(stale_inputs(binary, [source]), [str(source)])
            os.utime(binary, (300, 300))
            self.assertEqual(stale_inputs(binary, [source]), [])
            self.assertTrue(stale_inputs(Path(folder) / "absent.exe", [source]))

    def test_relinked_harness_cannot_hide_old_native_object(self):
        with tempfile.TemporaryDirectory() as folder:
            binary, obj, header = (Path(folder) / name for name in ("harness.exe", "seg5.obj", "startup.inc"))
            for path in (binary, obj, header):
                path.write_bytes(b"fixture")
            os.utime(obj, (100, 100))
            os.utime(header, (200, 200))
            os.utime(binary, (300, 300))  # --no-rebuild relink after header edit
            self.assertEqual(stale_inputs(binary, [header]), [])
            self.assertTrue(object_freshness(binary, {obj: [header]}))
            os.utime(obj, (250, 250))
            self.assertEqual(object_freshness(binary, {obj: [header]}), [])
            os.utime(obj, (350, 350))
            self.assertTrue(object_freshness(binary, {obj: [header]}))


if __name__ == "__main__":
    unittest.main()
