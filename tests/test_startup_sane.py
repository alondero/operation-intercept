"""Numeric evidence must include all live intermediates and meaningful faults."""
from pathlib import Path
import os
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from compare_startup_sane import (FAULT_FIELDS, FAULTS, INTERMEDIATES, NUMERIC,
                                 PIXELS, SUMMARY, collect, parse_run)
from compare_startup import HARNESS, object_freshness, oracle_dependencies


class StartupSaneEvidenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not (ROOT / "tests/build/asm_diff.exe").is_file():
            raise unittest.SkipTest("Build through scripts/run_asm_diff.py first")
        with tempfile.TemporaryDirectory() as directory:
            cls.report = collect(Path(directory) / "sane.json")

    def test_two_runs_cover_startup_returns_and_numeric_bytes(self):
        self.assertTrue(self.report["local_parity"])
        self.assertIsNone(self.report["first_difference"])
        self.assertEqual(self.report["cases"]["startup_returns"], 32)
        self.assertEqual(self.report["cases"]["startup_sane_calls"], 4160)
        self.assertEqual(self.report["cases"]["exhaustive_word_pipelines"], 65536)
        runs = self.report["runs"]
        self.assertEqual(len(runs), 2)
        self.assertTrue(all(row["matched"] and row["returncode"] == 2 for row in runs))
        self.assertEqual(runs[0]["sha256"], runs[1]["sha256"])
        self.assertFalse(self.report["provenance"]["stale_inputs"])
        for source in ("src/mac_sane.h", "tests/startup_sane.inc", "tests/sane_softfloat_oracle.c",
                       "tests/vendor/musashi/softfloat/softfloat.c",
                       "tests/vendor/musashi/softfloat/softfloat-macros",
                       "tests/vendor/musashi/softfloat/softfloat-specialize", "resources/code/CODE_4.bin"):
            self.assertIn(source, self.report["provenance"]["inputs"])
        self.assertEqual(len(self.report["provenance"]["oracle_objects"]), 6)
        self.assertIn("tests/build/sane_softfloat_oracle.o", self.report["provenance"]["oracle_objects"])

    def test_each_fault_reports_its_first_live_field(self):
        for row in self.report["runs"]:
            self.assertEqual(len(row["faults"]), 12)
            for fault, field in FAULT_FIELDS.items():
                found = [case for case in row["faults"] if case["fault"] == fault]
                self.assertEqual(len(found), 2)
                self.assertTrue(all(case["first_difference"] == field for case in found))

    def test_matches_remain_incomplete_with_declared_oracle_limits(self):
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual(self.report["status"], "INCOMPLETE")
        for limit in ("SoftFloat", "physical", "halt", "volatile", "controller", "dead-frame"):
            self.assertTrue(any(limit in text for text in self.report["known_limits"]), limit)


class StartupSaneParserTests(unittest.TestCase):
    def test_relinking_new_harness_cannot_hide_stale_adapter_object(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source, header, obj, binary = (root / name for name in ("adapter.c", "softfloat-specialize", "adapter.o", "harness.exe"))
            for path, stamp in ((obj, 10), (source, 20), (header, 25), (binary, 30)):
                path.write_bytes(b"fixture")
                os.utime(path, (stamp, stamp))
            errors = object_freshness(binary, {obj: [source, header]})
            self.assertEqual(len(errors), 2)
            self.assertTrue(any("adapter.c" in error for error in errors))
            self.assertTrue(any("softfloat-specialize" in error for error in errors))
            os.utime(obj, (28, 28))
            self.assertFalse(object_freshness(binary, {obj: [source, header]}))

    def test_actual_oracle_dependency_records_include_softfloat_sources(self):
        if not HARNESS.is_file():
            self.skipTest("Build through scripts/run_asm_diff.py first")
        deps = oracle_dependencies()
        self.assertEqual(len(deps), 6)
        self.assertFalse(object_freshness(HARNESS, deps))
        softfloat = deps[ROOT / "tests/build/softfloat.o"]
        for name in ("softfloat-macros", "softfloat-specialize"):
            self.assertIn((ROOT / "tests/vendor/musashi/softfloat" / name).resolve(), softfloat)

    def output(self):
        faults = "".join(f"STARTUP_FAULT {fault} first={field}\n"
                         for _ in range(2) for fault, field in FAULT_FIELDS.items())
        paint = "Startup owned PaintRect: 32 calls, 4902806 ordered byte writes, 0 failures"
        return "\n".join((SUMMARY, NUMERIC, FAULTS, INTERMEDIATES, PIXELS,
                          paint, "RESULT: INCOMPLETE", faults))

    def test_omissions_and_wrong_first_fields_fail(self):
        output = self.output()
        self.assertTrue(parse_run(2, output, "")["matched"])
        for omitted in (SUMMARY, NUMERIC, INTERMEDIATES, PIXELS,
                        "STARTUP_FAULT 35 first=" + FAULT_FIELDS[35]):
            self.assertFalse(parse_run(2, output.replace(omitted, "", 1), "")["matched"])
        for wrong in ("UNDETECTED", "checkpoint[0x400FC].unrelated_field"):
            self.assertFalse(parse_run(2, output.replace(FAULT_FIELDS[30], wrong, 1), "")["matched"])

    def test_unexpected_success_stderr_or_normal_divergence_fails(self):
        output = self.output()
        self.assertFalse(parse_run(0, output, "")["matched"])
        self.assertFalse(parse_run(2, output, "unexpected exception")["matched"])
        row = parse_run(2, output + "DIFF startup first=sane.output.byte[9]\n", "")
        self.assertFalse(row["matched"])
        self.assertIn("sane.output.byte[9]", row["first_difference"]["field"])


if __name__ == "__main__":
    unittest.main()
