from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import compare_startup_windows as evidence


class WindowEvidenceTest(unittest.TestCase):
    def output(self):
        lines = [evidence.SUMMARY, evidence.OWNERSHIP, evidence.FAULTS,
                 evidence.INTERMEDIATES, evidence.PIXELS, "RESULT: INCOMPLETE",
                 "Startup owned PaintRect: 32 calls, 4902806 ordered byte writes, 0 failures"]
        for _ in range(2):
            lines += [f"STARTUP_FAULT {kind} first={field}" for kind, field in evidence.FAULT_FIELDS.items()]
        return "\n".join(lines) + "\n"

    def test_requires_each_fault_twice_and_the_first_field(self):
        output = self.output()
        self.assertTrue(evidence.parse_run(2, output, "")["matched"])
        for field in evidence.FAULT_FIELDS.values():
            self.assertFalse(evidence.parse_run(2, output.replace(field, "UNDETECTED", 1), "")["matched"])
        self.assertFalse(evidence.parse_run(0, output, "")["matched"])

    def test_rejects_omissions_live_divergence_and_stderr(self):
        output = self.output()
        for signature in (evidence.SUMMARY, evidence.OWNERSHIP, evidence.INTERMEDIATES, evidence.PIXELS):
            self.assertFalse(evidence.parse_run(2, output.replace(signature, ""), "")["matched"])
        self.assertFalse(evidence.parse_run(2, output + "DIFF startup first=window.refCon\n", "")["matched"])
        self.assertFalse(evidence.parse_run(2, output, "unexpected trap")["matched"])


if __name__ == "__main__":
    unittest.main()
