"""Colour port allocation and startup-chain contracts remain diagnostic."""
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests/build/asm_diff.exe"

class ColourPortTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")

    def test_original_colour_port_and_startup_chain_match(self):
        result = subprocess.run([str(HARNESS), "--diagnose-colour-port"],
                                cwd=ROOT, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("Colour port contract: 690 cases, 315 returned, 375 JT063 boundaries, 0 failures", result.stdout)
        self.assertIn("Colour startup chain: 315 cases, 0 failures", result.stdout)
        self.assertIn("Toolbox ownership unverified", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

    def test_full_size_owned_ports_and_tables_match(self):
        result = subprocess.run([str(HARNESS), "--diagnose-colour-port"],
                                cwd=ROOT, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("Owned colour ports: 64 creations, 32 consecutive pairs, 1-MiB independent heaps, 0 failures", result.stdout)
        self.assertIn("Owned colour startup: 32 full-dimension table chains, 0 failures", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

    def test_original_offscreen_caller_matches_to_picture_entry(self):
        result = subprocess.run([str(HARNESS), "--diagnose-colour-port"],
                                cwd=ROOT, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("Offscreen colour caller: 64 cases, 0 failures; original JT048 entry only", result.stdout)
        self.assertNotIn("DIFF", result.stdout)

    def test_offscreen_missing_runtime_modes_fail_loudly(self):
        for flag, code, message in (("missing", 3, "requires explicit port and QuickDraw runtimes"),
                                    ("monochrome", 3, "requires explicit port and QuickDraw runtimes"),
                                    ("unmapped", 2, "requires mapped port/local Rect records")):
            with self.subTest(flag=flag):
                result = subprocess.run([str(HARNESS), f"--probe-diagnostic-offscreen-{flag}"],
                                        cwd=ROOT, capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, code, result.stdout + result.stderr)
                self.assertIn(message, result.stderr)
                self.assertIn("Offscreen rejected before state mutation", result.stderr)

    def test_owned_arena_rejects_unowned_ranges_and_failed_allocations(self):
        result = subprocess.run([str(HARNESS), "--probe-owned-arena"],
                                cwd=ROOT, capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("Owned arena bounds/clear/failure contract: PASS", result.stdout)

    def test_unmapped_rectangles_fail_loudly(self):
        for kind in ("null", "wrapped", "end"):
            with self.subTest(kind=kind):
                result = subprocess.run([str(HARNESS), "--probe-diagnostic-jt044-invalid", kind],
                    cwd=ROOT, capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertIn("requires mapped Macintosh records", result.stderr)

    def test_missing_runtime_fails_before_memory_access(self):
        for flag in ("--probe-diagnostic-jt044", "--probe-diagnostic-jt044-incomplete-map"):
            with self.subTest(flag=flag):
                result = subprocess.run([str(HARNESS), flag], cwd=ROOT,
                                        capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 3, result.stdout + result.stderr)
                self.assertIn("requires an explicit colour-port runtime", result.stderr)

if __name__ == "__main__":
    unittest.main()
