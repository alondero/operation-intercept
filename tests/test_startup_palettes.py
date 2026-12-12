"""Owned palette effects stay separate from live Macintosh activation evidence."""
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from compare_startup_palettes import collect, parse_run, SUMMARY, OWNERSHIP, FAULTS


class StartupPaletteTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not (ROOT / "tests/build/asm_diff.exe").is_file():
            raise unittest.SkipTest("Build through scripts/run_asm_diff.py first")
        with tempfile.TemporaryDirectory() as directory:
            cls.report = collect(Path(directory) / "palettes.json")

    def test_owned_public_fields_and_startup_return(self):
        self.assertTrue(self.report["local_parity"], self.report)
        self.assertIsNone(self.report["first_difference"])
        self.assertEqual(self.report["cases"], {"startup_returns": 32, "ownership": 552,
                                               "injected_divergences": 12})

    def test_each_fault_detects_its_meaningful_field_twice(self):
        names = {16: "ColorSpec", 17: "ciUsage", 18: "ciTolerance", 19: "ctSeed",
                 20: "cUpdates", 21: "missing"}
        for run in self.report["runs"]:
            self.assertTrue(run["matched"], run)
            for number, name in names.items():
                rows = [r for r in run["faults"] if r["fault"] == number]
                self.assertEqual(len(rows), 2)
                self.assertTrue(all("checkpoint[0x25E6]" in r["first_difference"] and
                                    name in r["first_difference"] for r in rows), rows)

    def test_repeated_output_and_original_inputs_have_provenance(self):
        self.assertEqual(self.report["runs"][0]["sha256"], self.report["runs"][1]["sha256"])
        self.assertFalse(self.report["provenance"]["stale_inputs"])
        for source in ("src/mac_palette.h", "tests/startup_palettes.inc",
                       "scripts/dump_data_resource.py", "assets/mac/Operation Intercept.rsrc"):
            self.assertIn(source, self.report["provenance"]["inputs"])

    def test_matching_model_cannot_establish_release_authenticity(self):
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual(self.report["status"], "INCOMPLETE")
        self.assertTrue(any("private" in text for text in self.report["known_limits"]))
        self.assertTrue(any("ctSeed" in text or "seed" in text for text in self.report["known_limits"]))
        self.assertTrue(any("ActivatePalette" in text for text in self.report["known_limits"]))

    def test_missing_case_fault_or_hidden_difference_cannot_pass(self):
        faults = "".join(f"STARTUP_FAULT {n} first=checkpoint[0x25E6].palette\n"
                         for _ in range(2) for n in range(16, 22))
        output = "\n".join((SUMMARY, OWNERSHIP, FAULTS, "RESULT: INCOMPLETE", faults))
        self.assertTrue(parse_run(2, output, "")["matched"])
        for omitted in (OWNERSHIP, SUMMARY, "STARTUP_FAULT 20 first=checkpoint[0x25E6].palette"):
            self.assertFalse(parse_run(2, output.replace(omitted, "", 1), "")["matched"])
        self.assertFalse(parse_run(0, output, "")["matched"])
        self.assertFalse(parse_run(2, output.replace("checkpoint[0x25E6].palette", "UNDETECTED", 1), "")["matched"])
        row = parse_run(2, output + "DIFF startup case=7 first=palette.window[0x00C01000].handle\n", "")
        self.assertFalse(row["matched"])
        self.assertIn("palette.window", row["first_difference"]["field"])


if __name__ == "__main__":
    unittest.main()
