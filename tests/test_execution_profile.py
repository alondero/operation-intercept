"""Exercise the native profile boundary before any host/game initialization."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import game_runner


class ExecutionProfileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.binary = game_runner.resolve_binary()
        if cls.binary is None:
            raise unittest.SkipTest("Build the native executable first")

    def run_blocked(self, flags, expected_code, message):
        with tempfile.TemporaryDirectory() as temp:
            dump = Path(temp) / "startup.bin"
            capture = Path(temp) / "capture.bmp"
            env = os.environ.copy()
            # Reaching SDL would fail differently. Reaching startup would
            # write the requested A5 dump; neither may happen in this profile.
            env["SDL_VIDEODRIVER"] = "invalid-profile-test-driver"
            result = subprocess.run(
                [str(self.binary), *flags, "--dump-a5", str(dump),
                 "--screenshot", str(capture)],
                cwd=temp, env=env, capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(result.returncode, expected_code, result.stderr)
            self.assertIn(message, result.stderr)
            self.assertFalse(dump.exists())
            self.assertFalse(capture.exists())

    def test_authentic_profile_blocks_before_startup(self):
        for flags in ([], ["--profile=authentic"], ["--profile", "authentic"],
                      ["--profile=diagnostic", "--profile=authentic"]):
            with self.subTest(flags=flags):
                self.run_blocked(flags, 3, "Authentic profile blocked")

    def test_default_natural_launch_is_blocked(self):
        result = subprocess.run(
            [str(self.binary)], capture_output=True, text=True, timeout=10,
        )
        self.assertEqual(result.returncode, 3, result.stderr)
        self.assertIn("Authentic profile blocked", result.stderr)

    def test_forced_states_cannot_bypass_authentic_profile(self):
        for flags in (["--force-gameplay"], ["--force-state=gameplay"],
                      ["--force-state", "title"], ["--debug-state"]):
            with self.subTest(flags=flags):
                self.run_blocked(flags, 3, "Authentic profile blocked")

    def test_invalid_profile_fails_closed(self):
        for flags in (["--profile=unknown"], ["--profile="],
                      ["--profile", "unknown"]):
            with self.subTest(flags=flags):
                self.run_blocked(flags, 2, "--profile requires")

    def test_missing_profile_value_is_rejected(self):
        result = subprocess.run(
            [str(self.binary), "--profile"], capture_output=True,
            text=True, timeout=10,
        )
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("--profile requires", result.stderr)

    def test_monochrome_port_blocks_before_memory_mutation(self):
        harness = ROOT / "tests" / "build" / "asm_diff.exe"
        if not harness.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run(
            [str(harness), "--probe-authentic-jt046"], capture_output=True,
            text=True, timeout=10,
        )
        self.assertEqual(result.returncode, 3, result.stdout + result.stderr)
        self.assertIn("Authentic profile blocked: JT046", result.stderr)
        self.assertIn("JT046 blocked before memory mutation", result.stderr)

    def test_mapped_colour_blits_block_before_provider_access(self):
        harness = ROOT / "tests/build/asm_diff.exe"
        if not harness.is_file():
            self.skipTest("Build the differential harness first")
        for entry in ("jt033", "jt034"):
            result = subprocess.run([str(harness), f"--probe-authentic-mapped-{entry}"],
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 3, result.stderr)
            self.assertIn("Mapped colour blitter blocked before mapping or mutation", result.stderr)

    def test_palette_model_blocks_before_owner_or_heap_mutation(self):
        harness = ROOT / "tests/build/asm_diff.exe"
        if not harness.is_file():
            self.skipTest("Build the differential harness first")
        for operation in ("copy", "new", "set", "dispose"):
            result = subprocess.run([str(harness), f"--probe-authentic-palette-{operation}"],
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 3, result.stderr)
            self.assertIn("Palette model blocked before ownership or memory mutation", result.stderr)

    def test_owned_colour_port_blocks_before_owner_or_heap_mutation(self):
        harness = ROOT / "tests/build/asm_diff.exe"
        if not harness.is_file():
            self.skipTest("Build the differential harness first")
        for operation in ("open", "region", "clip", "fore", "paint"):
            result = subprocess.run([str(harness), f"--probe-authentic-owned-port-{operation}"],
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 3, result.stderr)
            self.assertIn("Colour-port model blocked before ownership or memory mutation", result.stderr)

    def test_colour_window_blocks_before_owner_or_heap_mutation(self):
        harness = ROOT / "tests/build/asm_diff.exe"
        if not harness.is_file():
            self.skipTest("Build the differential harness first")
        for operation in ("decode", "create", "legacy"):
            result = subprocess.run([str(harness), f"--probe-authentic-window-{operation}"],
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 3, result.stderr)
            self.assertIn("Colour-window model blocked before ownership or memory mutation", result.stderr)

    def test_startup_sane_blocks_before_operand_mutation(self):
        harness = ROOT / "tests/build/asm_diff.exe"
        if not harness.is_file():
            self.skipTest("Build the differential harness first")
        result = subprocess.run([str(harness), "--probe-authentic-sane"],
                                capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 3, result.stderr)
        self.assertIn("SANE startup math blocked before operand mutation", result.stderr)

    def test_partial_gameplay_direct_entries_are_blocked(self):
        harness = ROOT / "tests" / "build" / "asm_diff.exe"
        if not harness.is_file():
            self.skipTest("Build the differential harness first")
        for entry, message in (("jt087", "JT087"), ("22a2", "CODE 8 0x22A2"),
                               ("pause", "CODE 8 0x0000"), ("jt051", "JT051"), ("jt078", "JT078"), ("hud", "0x0A7C"), ("collision", "0x180A"), ("jt066", "JT066"), ("jt084", "JT084"), ("099e", "0x099E"), ("0454", "0x0454"), ("04c4", "0x04C4"), ("keyboard", "GetKeys"), ("enemy", "0x1EF4"), ("projectiles", "0x2076"), ("jt082", "JT082"), ("jt017", "JT017"), ("jt020", "JT020"), ("jt021", "JT021"), ("jt033", "JT033"), ("jt034", "JT034"), ("jt044", "JT044"), ("jt048", "JT048"), ("colour-tables", "CODE 5 colour startup tables"), ("offscreen-init", "CODE 5 0x1EAA"), ("startup", "CODE 5 0x244E"), ("startup-tables", "CODE 5 startup address tables"), ("jt076", "JT076"), ("startup-tail", "CODE 5 startup continuation"), ("vbl", "CODE 5 0x2902"), ("jt083", "JT083"), ("table-alloc", "CODE 7 0x001C"), ("diagnostic-audio", "diagnostic WAV playback"), ("diagnostic-picture", "diagnostic picture substitution"),
                               ("button", "gameplay Button"), ("port", "gameplay SetPort"),
                               ("mouse", "gameplay GetMouse")):
            with self.subTest(entry=entry):
                result = subprocess.run(
                    [str(harness), f"--probe-authentic-{entry}"], capture_output=True,
                    text=True, timeout=10,
                )
                self.assertEqual(result.returncode, 3, result.stderr)
                self.assertIn(f"Authentic profile blocked: {message}", result.stderr)


if __name__ == "__main__":
    unittest.main()
