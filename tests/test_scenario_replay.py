"""Stateful replay must reject missing evidence and report the first divergence."""
import os
import hashlib
from unittest import mock
import copy
import json
from pathlib import Path
import sys
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import scenario_format
import replay_scenario

SCENARIO = ROOT / "tests/scenarios/secondary_idle_move_fire.json"


class ScenarioContractTests(unittest.TestCase):
    def setUp(self):
        self.spec = json.loads(SCENARIO.read_text(encoding="utf-8"))

    def test_changed_preferences_cannot_reuse_fixture_hash(self):
        self.spec["fixture"]["preferences"]["bindings"]["fire"] = 7
        with self.assertRaisesRegex(ValueError, "fixture hash mismatch"):
            scenario_format.packet(self.spec)

    def test_changed_original_code_hash_is_rejected(self):
        for name in ("resources/code/CODE_8.bin", "resources/code/CODE_0_jumptable.json"):
            with self.subTest(resource=name):
                spec = copy.deepcopy(self.spec)
                spec["resource_fixtures"][name] = "0" * 64
                with self.assertRaisesRegex(ValueError, "Resource fixture hash mismatch"):
                    scenario_format.packet(spec)

    def test_input_timestamp_must_match_clock_step(self):
        self.spec["inputs"][0]["at_tick"] += 1
        with self.assertRaisesRegex(ValueError, "virtual tick timestamp"):
            scenario_format.packet(self.spec)

    def test_unimplemented_evidence_cannot_be_silently_accepted(self):
        for key, value in (("rng", {"kind": "tape", "values": [1]}),
                           ("framebuffer_checkpoints", [{"step": 0}]),
                           ("persistence_mutations", [{"resource": "PREF"}])):
            with self.subTest(key=key):
                spec = copy.deepcopy(self.spec)
                spec[key] = value
                with self.assertRaises(ValueError):
                    scenario_format.packet(spec)


class TapeFormatTests(unittest.TestCase):
    def test_tape_words_and_call_checkpoints_are_bounded(self):
        original = json.loads((ROOT / "tests/scenarios/projectile_tape_scancode_idle_move_fire.json").read_text())
        for key, values in (("values", [-1] * 21), ("values", [65536] * 21),
                            ("calls_per_step", [1] * 20), ("calls_per_step", [2] * 21)):
            with self.subTest(key=key, values=values):
                spec = copy.deepcopy(original)
                spec["rng"][key] = values
                with self.assertRaises(ValueError): scenario_format.packet(spec)

    def test_heap_fixture_changes_require_new_hash(self):
        spec = json.loads((ROOT / "tests/scenarios/projectile_tape_scancode_idle_move_fire.json").read_text())
        spec["fixture"]["heap_seeds"][0]["value"] -= 1
        with self.assertRaisesRegex(ValueError, "heap fixture hash mismatch"):
            scenario_format.packet(spec)


class StatefulReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not replay_scenario.HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.report = replay_scenario.run_scenario(SCENARIO, Path(cls.temp.name), repeats=2)
        cls.frames = [json.loads(line) for line in (Path(cls.temp.name) / "run-0.jsonl").read_text().splitlines()]
        cls.spec = json.loads(SCENARIO.read_text())

    def test_independent_ticks_match_and_repeat_identically(self):
        self.assertTrue(self.report["local_parity"], self.report["first_difference"])
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual([row["ticks"] for row in self.report["runs"]], [13, 13])
        self.assertEqual(self.report["runs"][0]["sha256"], self.report["runs"][1]["sha256"])
        fields = self.report["state_trace"][5]["fields"]
        self.assertEqual(fields["player.x"], 98)
        self.assertEqual(fields["shot20.active"], 1)
        self.assertEqual(fields["player.fire_counter"], 0)

    def test_new_compiled_contracts_are_hashed(self):
        for name in ("tests/startup_tables_contract.inc", "tests/colour_port_contract.inc"):
            with self.subTest(source=name):
                self.assertEqual(self.report["source_sha256"].get(name),
                    hashlib.sha256((ROOT / name).read_bytes()).hexdigest())

    def test_each_changed_compiled_contract_rejects_stale_harness(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "tests").mkdir()
            harness = root / "asm_diff.exe"
            harness.write_bytes(b"stale harness must never execute")
            sources = [root / "tests/asm_diff.cpp"] + [
                root / source.relative_to(ROOT) for source in ROOT.glob("tests/*.inc")]
            before, built, changed = 1700000000000000000, 1700000001000000000, 1700000002000000000
            for source in sources:
                source.write_bytes(b"compiled source fixture")
                os.utime(source, ns=(before, before))
            os.utime(harness, ns=(built, built))
            for name in ("startup_tables_contract.inc", "colour_port_contract.inc"):
                source = root / "tests" / name
                os.utime(source, ns=(changed, changed))
                with self.subTest(source=name), mock.patch.object(replay_scenario, "ROOT", root), \
                     mock.patch.object(replay_scenario, "HARNESS", harness), \
                     mock.patch.object(replay_scenario.subprocess, "run") as execute:
                    with self.assertRaisesRegex(ValueError, "Replay harness is stale"):
                        replay_scenario.run_scenario(SCENARIO, root / "output", repeats=1)
                    execute.assert_not_called()
                os.utime(source, ns=(before, before))

    def test_first_changed_state_field_has_tick_and_name(self):
        frames = copy.deepcopy(self.frames)
        field = self.spec["state_fields"]["player.x"]
        image = bytearray.fromhex(frames[2]["native"]["a5"])
        start = scenario_format.A5_SIZE + field["offset"]
        image[start:start + 4] = (102).to_bytes(4, "big")
        frames[2]["native"]["a5"] = image.hex()
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff, {"step": 2, "tick": 1002, "field": "player.x", "original": 98, "native": 102})

    def test_shared_wrong_state_fails_expected_checkpoint(self):
        spec = copy.deepcopy(self.spec)
        spec["expected"][1]["fields"]["player.x"] = 999
        diff = replay_scenario.compare(spec, self.frames)
        self.assertEqual(diff["step"], 1)
        self.assertEqual(diff["expected"], 999)
        self.assertEqual(diff["original"], diff["native"])

    def test_legacy_clock_surrogate_is_rejected(self):
        spec = copy.deepcopy(self.spec)
        spec["inputs"] = [{"at_step": 0, "at_tick": 1000, "kind": "key_down", "keycode": 6}]
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "pause.json"
            path.write_text(json.dumps(spec))
            report = replay_scenario.run_scenario(path, Path(temp) / "output", repeats=1)
        self.assertFalse(report["local_parity"])
        self.assertTrue(report["first_difference"]["unsupported"])
        self.assertEqual(report["first_difference"]["step"], 0)


class ScancodeReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not replay_scenario.HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")
        cls.scenario = ROOT / "tests/scenarios/secondary_scancode_idle_move_fire.json"
        cls.spec = json.loads(cls.scenario.read_text())
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.report = replay_scenario.run_scenario(cls.scenario, Path(cls.temp.name), repeats=2)
        cls.frames = [json.loads(line) for line in (Path(cls.temp.name) / "run-0.jsonl").read_text().splitlines()]

    def test_native_scancode_capture_then_tick_matches(self):
        self.assertTrue(self.report["local_parity"], self.report["first_difference"])
        self.assertEqual(self.report["keyboard_capture"], "sdl_scancode_fixture")
        self.assertFalse(self.report["natural_navigation"])
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertEqual([run["ticks"] for run in self.report["runs"]], [13, 13])
        self.assertEqual(self.report["runs"][0]["sha256"], self.report["runs"][1]["sha256"])
        self.assertTrue(all(frame["input_capture_ok"] for frame in self.frames))
        self.assertEqual(self.report["state_trace"][5]["fields"]["player.x"], 98)
        self.assertEqual(self.report["state_trace"][5]["fields"]["shot20.active"], 1)
        self.assertEqual(self.frames[1]["native"]["events"][0]["args"][15], 1 << 4)

    def test_shared_wrong_capture_fails_input_checkpoint(self):
        frames = copy.deepcopy(self.frames)
        for side in ("original", "native"):
            frames[1][side]["events"][0]["args"][15] = 0
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff["field"], "original keyboard capture")
        self.assertEqual(diff["step"], 1)

    def test_direct_keymap_cannot_count_as_scancode_capture(self):
        frames = copy.deepcopy(self.frames)
        frames[0].pop("input_capture_ok")
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff["field"], "keyboard capture execution")
        self.assertTrue(diff["unsupported"])

    def test_transport_rejects_unsupported_capture_without_trace(self):
        for flags, key_bits in ((4, 0), (1, 1 << 2)):
            with self.subTest(flags=flags, key_bits=key_bits), tempfile.TemporaryDirectory() as temp:
                raw = bytearray(scenario_format.packet(self.spec))
                raw[22:24] = flags.to_bytes(2, "big")
                raw[24 + scenario_format.A5_SIZE + scenario_format.HEAP_SIZE + 4] |= key_bits
                packet, trace = Path(temp) / "packet.bin", Path(temp) / "trace.jsonl"
                packet.write_bytes(raw)
                result = subprocess.run([str(replay_scenario.HARNESS), "--replay-secondary",
                    str(packet), str(trace)], cwd=ROOT, capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertFalse(trace.exists())

    def test_unmapped_mac_key_is_rejected(self):
        spec = copy.deepcopy(self.spec)
        spec["inputs"][0]["keycode"] = 2
        with self.assertRaisesRegex(ValueError, "cannot represent"):
            scenario_format.packet(spec)


class SpawnPoolReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not replay_scenario.HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")
        cls.scenario = ROOT / "tests/scenarios/spawn_pool_scancode_idle_move_fire.json"
        cls.spec = json.loads(cls.scenario.read_text())
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.report = replay_scenario.run_scenario(cls.scenario, Path(cls.temp.name), repeats=2)
        cls.frames = [json.loads(line) for line in (Path(cls.temp.name) / "run-0.jsonl").read_text().splitlines()]

    def test_shot_moves_and_retires_with_repeatable_full_state(self):
        self.assertTrue(self.report["local_parity"], self.report["first_difference"])
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual(self.report["scope"], "spawn_pool_and_secondary_tick")
        self.assertEqual([run["ticks"] for run in self.report["runs"]], [21, 21])
        self.assertEqual(self.report["runs"][0]["sha256"], self.report["runs"][1]["sha256"])
        state = self.report["state_trace"]
        self.assertEqual(state[6]["fields"]["shot20.y"], 92)
        self.assertEqual(state[15]["fields"]["shot20.active"], 1)
        self.assertEqual(state[16]["fields"]["shot20.active"], 0)
        self.assertEqual(state[20]["fields"]["shot20.frame"], 11)

    def test_shared_wrong_dispatch_fails_order_checkpoint(self):
        frames = copy.deepcopy(self.frames)
        for side in ("original", "native"):
            events = frames[0][side]["events"]
            calls = [event for event in events if event["domain"] == "E"]
            calls[0]["args"], calls[1]["args"] = calls[1]["args"], calls[0]["args"]
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff["step"], 0)
        self.assertEqual(diff["field"], "original tick dispatch")

    def test_shared_wrong_retirement_fails_state_checkpoint(self):
        frames = copy.deepcopy(self.frames)
        offset = scenario_format.A5_SIZE + self.spec["state_fields"]["shot20.active"]["offset"]
        for side in ("original", "native"):
            image = bytearray.fromhex(frames[16][side]["a5"])
            image[offset] = 1
            frames[16][side]["a5"] = image.hex()
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff["step"], 16)
        self.assertEqual(diff["field"], "shot20.active")
        self.assertEqual(diff["expected"], 0)

    def test_unknown_tick_scope_rejects(self):
        spec = copy.deepcopy(self.spec)
        spec["scope"] = "full_game_loop"
        with self.assertRaisesRegex(ValueError, "Only version 1/2"):
            scenario_format.packet(spec)


class ProjectileTapeReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not replay_scenario.HARNESS.is_file():
            raise unittest.SkipTest("Build the differential harness first")
        cls.scenario = ROOT / "tests/scenarios/projectile_tape_scancode_idle_move_fire.json"
        cls.spec = json.loads(cls.scenario.read_text())
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.report = replay_scenario.run_scenario(cls.scenario, Path(cls.temp.name), repeats=2)
        cls.frames = [json.loads(line) for line in (Path(cls.temp.name) / "run-0.jsonl").read_text().splitlines()]

    def test_dispatch_movement_rng_and_spawn_repeat(self):
        self.assertTrue(self.report["local_parity"], self.report["first_difference"])
        self.assertFalse(self.report["authenticity_eligible"])
        self.assertFalse(self.report["natural_navigation"])
        self.assertEqual([run["ticks"] for run in self.report["runs"]], [21, 21])
        self.assertEqual(self.report["runs"][0]["sha256"], self.report["runs"][1]["sha256"])
        self.assertEqual(self.frames[-1]["rng_calls"], [21, 21])
        state = self.report["state_trace"]
        self.assertEqual(state[16]["fields"]["shot20.active"], 0)
        self.assertEqual(state[18]["fields"]["shot20.y"], 216)
        self.assertEqual(state[20]["fields"]["shot20.y"], 232)
        self.assertEqual(state[20]["fields"]["shot20.frame"], 13)

    def test_shared_wrong_rng_value_fails_tape_checkpoint(self):
        frames = copy.deepcopy(self.frames)
        for side in ("original", "native"):
            next(event for event in frames[18][side]["events"] if event["domain"] == "R")["args"][1] = 65535
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff["step"], 18)
        self.assertEqual(diff["field"], "original RNG tape")

    def test_shared_wrong_consumption_fails_call_checkpoint(self):
        frames = copy.deepcopy(self.frames)
        frames[2]["rng_calls"] = [2, 2]
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff["step"], 2)
        self.assertEqual(diff["field"], "RNG consumption")

    def test_missing_projectile_dispatch_cannot_count_as_coverage(self):
        frames = copy.deepcopy(self.frames)
        for side in ("original", "native"):
            frames[0][side]["events"] = [event for event in frames[0][side]["events"]
                if event != {"domain": "E", "kind": "F", "args": [0x2076]}]
        diff = replay_scenario.compare(self.spec, frames)
        self.assertEqual(diff["field"], "original tick dispatch")

    def test_exhausted_empty_and_unused_tapes_fail(self):
        for kind in ("short", "empty", "unused"):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory() as temp:
                spec = copy.deepcopy(self.spec)
                if kind == "short":
                    spec["rng"]["values"].pop()
                    spec["rng"]["calls_per_step"][-1] = 0
                elif kind == "empty":
                    spec["rng"]["values"] = []
                    spec["rng"]["calls_per_step"] = [0] * 21
                else:
                    spec["rng"]["values"].append(123)
                    spec["rng"]["calls_per_step"][-1] = 2
                path = Path(temp) / "scenario.json"
                path.write_text(json.dumps(spec))
                report = replay_scenario.run_scenario(path, Path(temp) / "out", repeats=1)
                self.assertFalse(report["local_parity"])
                self.assertIsNotNone(report["first_difference"])


if __name__ == "__main__":
    unittest.main()
