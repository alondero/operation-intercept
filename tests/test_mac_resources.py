"""Original-fork bytes, native ownership, parser rejection and composed startup."""
from pathlib import Path
import hashlib
import os
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from compare_startup_resources import collect, first_byte, parse_run, SUMMARY, OWNERSHIP, FAULTS
from prepare_mac_resources import bank, EXPECTED, FORKS

GAME = ROOT / "build/OperationIntercept.exe"
HARNESS = ROOT / "tests/build/asm_diff.exe"


def minimal_fork() -> bytes:
    data = struct.pack(">I", 3) + b"abc"
    header = struct.pack(">IIII", 256, 256 + len(data), len(data), 54)
    resource_map = (header + bytes(8) + struct.pack(">HH", 28, 50)
                    + struct.pack(">H4sHH", 0, b"TEST", 0, 10)
                    + struct.pack(">hHB", -3, 0, 16) + bytes(7) + b"\x03\x80Ab")
    return header + bytes(240) + data + resource_map


def edited(raw: bytes, offset: int, value: int, width: int) -> bytes:
    result = bytearray(raw)
    result[offset:offset + width] = value.to_bytes(width, "big")
    return bytes(result)


class MacResourceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not GAME.is_file() or not HARNESS.is_file():
            raise unittest.SkipTest("Build through scripts/run_asm_diff.py first")
        with tempfile.TemporaryDirectory() as folder:
            cls.report = collect(Path(folder) / "resources.json")

    def test_all_original_bytes_metadata_and_names(self):
        report = self.report
        self.assertTrue(report["local_parity"], report.get("failure_reason"))
        self.assertIsNone(report["first_difference"])
        export = report["resource_export"]
        self.assertTrue(export["matched"])
        self.assertEqual(export["records"], 242)
        self.assertEqual(export["bytes"], 797573)
        self.assertEqual(export["original_sha256"], export["native_sha256"])
        self.assertEqual(export["original_sha256"], "1298dec5bb5d99acb23264582b70934bce77bd288de0a262446bc37f8c3a4674")
        for _, name in FORKS:
            raw = (ROOT / "assets/mac" / f"{name}.rsrc").read_bytes()
            self.assertEqual(hashlib.sha256(raw).hexdigest(), EXPECTED[name])

    def test_startup_return_errors_lifecycle_and_repeat_faults(self):
        report = self.report
        self.assertFalse(report["authenticity_eligible"])
        self.assertFalse(report["natural_navigation"])
        self.assertEqual(report["cases"], {"compared": 48, "returning": 32, "error_boundaries": 16,
                                         "injected_divergences": 12, "ownership": 143})
        self.assertEqual(len(report["runs"]), 2)
        self.assertEqual(report["runs"][0]["sha256"], report["runs"][1]["sha256"])
        for row in report["runs"]:
            self.assertTrue(row["matched"])
            for number in range(10, 16):
                fields = [r["first_difference"] for r in row["faults"] if r["fault"] == number]
                self.assertEqual(len(fields), 2)
                self.assertTrue(all("checkpoint" in field for field in fields))

    def run_export(self, app: bytes, sound: bytes | None = None, profile="diagnostic"):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            assets = root / "assets/mac"
            assets.mkdir(parents=True)
            (assets / "Operation Intercept.rsrc").write_bytes(app)
            (assets / "Sounds.rsrc").write_bytes(app if sound is None else sound)
            output = root / "bank.bin"
            env = dict(os.environ, SDL_VIDEODRIVER="invalid-resource-test-driver")
            result = subprocess.run([str(GAME), f"--profile={profile}", "--dump-resource-bank", str(output)],
                                    cwd=root, env=env, capture_output=True, text=True, timeout=10)
            return result, output.read_bytes() if output.is_file() else None

    def test_signed_id_macroman_name_attributes_raw_and_wrapped(self):
        raw = minimal_fork()
        expected = bank([(17, raw), (7, raw)])
        for magic in (0x00051607, 0x00051600):
            wrapper = struct.pack(">II16sHIII", magic, 0x20000, bytes(16), 1, 2, 38, len(raw)) + raw
            result, output = self.run_export(raw, wrapper)
            self.assertEqual(result.returncode, 2, result.stderr)
            self.assertEqual(output, expected)

    def test_authentic_rejects_before_resource_io(self):
        result, output = self.run_export(b"invalid", profile="authentic")
        self.assertEqual(result.returncode, 3, result.stderr)
        self.assertIn("Authentic profile blocked", result.stderr)
        self.assertIsNone(output)

    def test_malformed_forks_reject_before_output(self):
        raw = minimal_fork()
        resource_map = 263
        mutations = {
            "header_truncation": raw[:15],
            "data_inside_header": edited(raw, 0, 0, 4),
            "overlapping_sections": edited(raw, 4, 256, 4),
            "short_map": edited(raw, 12, 27, 4),
            "type_inside_map_header": edited(raw, resource_map + 24, 26, 2),
            "name_outside_map": edited(raw, resource_map + 26, 1000, 2),
            "type_overlaps_names": edited(raw, resource_map + 26, 30, 2),
            "refs_inside_types": edited(raw, resource_map + 36, 2, 2),
            "refs_outside_map": edited(raw, resource_map + 36, 1000, 2),
            "payload_truncation": edited(raw, 256, 1000, 4),
            "payload_offset_truncation": edited(raw, resource_map + 43, 0xffff00, 3),
            "name_offset_truncation": edited(raw, resource_map + 40, 0xfffe, 2),
            "pascal_name_truncation": edited(raw, resource_map + 50, 255, 1),
            "wrapper_version": struct.pack(">II16sH", 0x51607, 0x10000, bytes(16), 0),
            "wrapper_missing_fork": struct.pack(">II16sH", 0x51607, 0x20000, bytes(16), 0),
            "wrapper_truncated_descriptors": struct.pack(">II16sH", 0x51607, 0x20000, bytes(16), 1),
            "wrapper_duplicate_fork": (struct.pack(">II16sH", 0x51607, 0x20000, bytes(16), 2)
                                       + struct.pack(">III", 2, 50, len(raw)) * 2 + raw),
        }
        # Two identical IDs in an otherwise well-bounded reference list.
        duplicate = bytearray(raw[:resource_map + 50] + raw[resource_map + 38:resource_map + 50] + raw[resource_map + 50:])
        duplicate = edited(duplicate, 12, 66, 4)
        duplicate = edited(duplicate, resource_map + 26, 62, 2)
        mutations["duplicate_type_id"] = edited(duplicate, resource_map + 34, 1, 2)
        for label, damaged in mutations.items():
            with self.subTest(label=label):
                result, output = self.run_export(damaged, raw)
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIsNone(output)

    def test_omitted_fault_or_hidden_difference_cannot_pass(self):
        faults = "".join(f"STARTUP_FAULT {n} first=checkpoint[0x2816].heap[4]\n"
                         for _ in range(2) for n in range(10, 16))
        output = "\n".join((SUMMARY, OWNERSHIP, FAULTS, "RESULT: INCOMPLETE", faults))
        self.assertTrue(parse_run(2, output, "")["matched"])
        self.assertFalse(parse_run(2, output.replace(OWNERSHIP, ""), "")["matched"])
        self.assertFalse(parse_run(2, output.replace("checkpoint[0x2816].heap[4]", "UNDETECTED", 1), "")["matched"])
        self.assertFalse(parse_run(2, output + "DIFF resource ownership first=allocation.cursor\n", "")["matched"])
        self.assertEqual(first_byte(b"abc", b"abd"), {"field": "resource_bank.byte[0x2]", "original": 99, "native": 100})
        self.assertEqual(first_byte(b"abc", b"ab")["native"], None)


if __name__ == "__main__":
    unittest.main()
