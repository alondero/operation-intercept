"""Original PIC4 pixels, independent startup heaps and evidence rejection."""
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from compare_colour_blits import collect, parse_run, CPU, SUMMARY, FAULTS, BOUNDARIES, COMPOSITION


class ColourBlitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not (ROOT / "tests/build/asm_diff.exe").is_file():
            raise unittest.SkipTest("Build through scripts/run_asm_diff.py first")
        with tempfile.TemporaryDirectory() as directory:
            cls.report = collect(Path(directory) / "blits.json")

    def test_owned_pixels_and_startup_composition(self):
        self.assertTrue(self.report["local_parity"], self.report)
        self.assertIsNone(self.report["first_difference"])
        self.assertEqual(self.report["cases"]["original_PIC4"], 76)
        self.assertEqual(self.report["cases"]["composed_draws"], 256)

    def test_all_faults_detected_twice(self):
        self.assertEqual(len(self.report["runs"]), 2, self.report)
        for run in self.report["runs"]:
            self.assertEqual(len(run["faults"]), 12)
            self.assertTrue(all(row["first_difference"] != "UNDETECTED" for row in run["faults"]))
            self.assertTrue(any(row["first_difference"].startswith("writes[") for row in run["faults"]
                                if row["fault"] == 5))

    def test_provenance_and_output_are_deterministic(self):
        self.assertFalse(self.report["provenance"]["stale_inputs"])
        self.assertEqual(self.report["runs"][0]["sha256"], self.report["runs"][1]["sha256"])
        self.assertIn("tests/vendor/musashi/m68k_in.c", self.report["provenance"]["inputs"])
        self.assertIn("scripts/dump_data_resource.py", self.report["provenance"]["inputs"])
        self.assertIn("assets/mac/Operation Intercept.rsrc", self.report["provenance"]["inputs"])

    def test_matching_pixels_cannot_establish_authenticity(self):
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual(self.report["status"], "INCOMPLETE")

    def test_missing_cases_faults_or_cpu_check_cannot_pass(self):
        faults = "".join(f"COLOUR_BLIT_FAULT {n} first=heap[0x020000]\n"
                         for _ in range(2) for n in range(1, 7))
        output = "\n".join((CPU, SUMMARY, FAULTS, BOUNDARIES, COMPOSITION, "RESULT: INCOMPLETE", faults))
        self.assertTrue(parse_run(2, output, "")["matched"])
        for omitted in (CPU, BOUNDARIES, COMPOSITION, "COLOUR_BLIT_FAULT 4 first=heap[0x020000]"):
            self.assertFalse(parse_run(2, output.replace(omitted, "", 1), "")["matched"])
        self.assertFalse(parse_run(0, output, "")["matched"])
        self.assertFalse(parse_run(2, output.replace("heap[0x020000]", "UNDETECTED", 1), "")["matched"])

    def test_first_state_or_cpu_difference_is_retained(self):
        for difference in ("colour blit case=0 first=heap[0x030000] original=00 native=10",
                           "CPU ADDA case=129 first=register.A0 actual=FFFF8000 expected=00018000"):
            row = parse_run(2, "DIFF " + difference + "\n", "")
            self.assertFalse(row["matched"])
            self.assertEqual(row["first_difference"]["field"], difference)


if __name__ == "__main__":
    unittest.main()
