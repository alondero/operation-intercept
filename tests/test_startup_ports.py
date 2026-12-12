"""Public colour-port/paint evidence cannot stand in for a live Toolbox."""
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from compare_startup_ports import collect, parse_run, SUMMARY, OWNERSHIP, FAULTS, PIXELS


class StartupPortTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not (ROOT / "tests/build/asm_diff.exe").is_file():
            raise unittest.SkipTest("Build through scripts/run_asm_diff.py first")
        with tempfile.TemporaryDirectory() as directory:
            cls.report = collect(Path(directory) / "ports.json")

    def test_owned_public_fields_paint_and_controller_return(self):
        self.assertTrue(self.report["local_parity"], self.report)
        self.assertIsNone(self.report["first_difference"])
        self.assertEqual(self.report["cases"], {"startup_returns": 32, "ownership": 2496,
                                               "injected_divergences": 16, "startup_paint_calls": 32,
                                               "explicit_post_startup_draws": 256})
        self.assertTrue(all(run["paint"]["byte_writes"] > 0 for run in self.report["runs"]))

    def test_defaults_faults_bite_before_caller_overwrites_them(self):
        names = {22: "PixMap.hRes", 23: "PixMap.pmTable", 24: "visRgn.bounds",
                 25: "GrafVars.rgbHiliteColor", 26: "CGrafPort.pnLocHFrac", 27: "PixPat.pat1Data"}
        for run in self.report["runs"]:
            for number, name in names.items():
                rows = [r for r in run["faults"] if r["fault"] == number]
                self.assertEqual(len(rows), 2)
                self.assertTrue(all("checkpoint[0x4019C]" in r["first_difference"] and
                                    name in r["first_difference"] for r in rows), rows)

    def test_pixel_and_omitted_write_faults_are_independently_detected(self):
        for run in self.report["runs"]:
            for number, name in ((28, "framebuffer.pixelByte"), (29, "paint.byte_write_count")):
                rows = [r for r in run["faults"] if r["fault"] == number]
                self.assertEqual(len(rows), 2)
                self.assertTrue(all("checkpoint[0x4019C]" in r["first_difference"] and
                                    name in r["first_difference"] for r in rows), rows)

    def test_determinism_original_input_and_compiled_source_provenance(self):
        self.assertEqual(self.report["runs"][0]["sha256"], self.report["runs"][1]["sha256"])
        self.assertFalse(self.report["provenance"]["stale_inputs"])
        for source in ("src/mac_colour_port.h", "tests/startup_ports.inc", "scripts/dump_data_resource.py",
                       "resources/code/CODE_4.bin", "assets/mac/Operation Intercept.rsrc"):
            self.assertIn(source, self.report["provenance"]["inputs"])

    def test_model_matching_remains_ineligible_and_limits_explicit(self):
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual(self.report["status"], "INCOMPLETE")
        for limit in ("cache", "current-port", "Memory Manager", "ROM", "ordered", "volatile"):
            self.assertTrue(any(limit in text or limit.capitalize() in text
                                for text in self.report["known_limits"]), limit)

    def test_parser_rejects_omitted_boundary_fault_or_pixel_evidence(self):
        faults = "".join(f"STARTUP_FAULT {n} first=checkpoint[0x4019C].field\n"
                         for _ in range(2) for n in range(22, 30))
        paint = "Startup owned PaintRect: 32 calls, 123456 ordered byte writes, 0 failures"
        output = "\n".join((SUMMARY, OWNERSHIP, FAULTS, PIXELS, paint, "RESULT: INCOMPLETE", faults))
        self.assertTrue(parse_run(2, output, "")["matched"])
        for omitted in (SUMMARY, OWNERSHIP, PIXELS, paint, "STARTUP_FAULT 29 first=checkpoint[0x4019C].field"):
            self.assertFalse(parse_run(2, output.replace(omitted, "", 1), "")["matched"])
        self.assertFalse(parse_run(0, output, "")["matched"])
        self.assertFalse(parse_run(2, output, "unexpected exception")["matched"])
        self.assertFalse(parse_run(2, output.replace("first=checkpoint[0x4019C].field", "first=UNDETECTED", 1), "")["matched"])
        row = parse_run(2, output + "DIFF startup first=framebuffer.pixelByte\n", "")
        self.assertFalse(row["matched"])
        self.assertIn("framebuffer.pixelByte", row["first_difference"]["field"])


if __name__ == "__main__":
    unittest.main()
