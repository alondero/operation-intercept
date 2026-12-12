"""Replay a hashed scenario on original CODE and native secondary ticks."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess

from scenario_format import A5_SIZE, HEAP_SIZE, ROOT, FIELD_TYPES, field_value, integer, packet, sha256

HARNESS = ROOT / "tests/build/asm_diff.exe"


def first_difference(original, native, path="events"):
    if type(original) is not type(native):
        return {"field": path, "original": original, "native": native}
    if isinstance(original, dict):
        if original.keys() != native.keys():
            return {"field": path, "original": original, "native": native}
        for key in original:
            diff = first_difference(original[key], native[key], f"{path}.{key}")
            if diff:
                return diff
    elif isinstance(original, list):
        for index, (left, right) in enumerate(zip(original, native)):
            diff = first_difference(left, right, f"{path}[{index}]")
            if diff:
                return diff
        if len(original) != len(native):
            return {"field": f"{path}.length", "original": len(original), "native": len(native)}
    elif original != native:
        return {"field": path, "original": original, "native": native}
    return None


def compare(spec: dict, frames: list[dict]) -> dict | None:
    if len(frames) > len(spec["virtual_tick_count"]):
        return {"field": "trace length", "expected": len(spec["virtual_tick_count"]), "observed": len(frames)}
    expected = {row["step"]: row["fields"] for row in spec["expected"]}
    capture_expected = []
    if spec.get("keyboard_capture") == "sdl_scancode_fixture":
        pressed, cursor = set(), 0
        for step in range(len(spec["virtual_tick_count"])):
            while cursor < len(spec["inputs"]) and spec["inputs"][cursor]["at_step"] == step:
                event = spec["inputs"][cursor]
                if event["kind"] == "key_down": pressed.add(event["keycode"])
                elif event["kind"] == "key_up": pressed.discard(event["keycode"])
                cursor += 1
            keymap = [0] * 16
            for key in pressed: keymap[key // 8] |= 1 << (key & 7)
            capture_expected.append({"domain": "I", "kind": "K", "args": keymap})
    rng_cursor = 0
    for step, frame in enumerate(frames):
        context = {"step": step, "tick": spec["virtual_tick_count"][step]}
        if frame["step"] != step or frame["tick"] != context["tick"]:
            return {**context, "field": "trace chronology", "observed": [frame["step"], frame["tick"]]}
        if not frame["oracle_returned"] or not frame["stack_balanced"] or frame["unmodeled_traps"] or not frame.get("input_capture_ok", True):
            return {**context, "field": "oracle execution", "unsupported": True}
        left, right = frame["original"], frame["native"]
        if spec["version"] == 2:
            if frame.get("rng_exhausted") is not False:
                return {**context, "field": "RNG tape execution", "unsupported": True}
            calls = spec["rng"]["calls_per_step"][step]
            expected_rng = [{"domain": "R", "kind": "W", "args": [index, spec["rng"]["values"][index]]}
                            for index in range(rng_cursor, rng_cursor + calls)]
            rng_cursor += calls
            if frame.get("rng_calls") != [rng_cursor, rng_cursor]:
                return {**context, "field": "RNG consumption", "expected": [rng_cursor, rng_cursor],
                        "observed": frame.get("rng_calls")}
            for side in ("original", "native"):
                observed = [event for event in frame[side]["events"] if event["domain"] == "R"]
                if observed != expected_rng:
                    return {**context, "field": f"{side} RNG tape", "expected": expected_rng, "observed": observed}
        if capture_expected:
            if frame.get("input_capture_ok") is not True:
                return {**context, "field": "keyboard capture execution", "unsupported": True}
            for side in ("original", "native"):
                events = frame[side]["events"]
                observed = events[0] if events else None
                if observed != capture_expected[step]:
                    return {**context, "field": f"{side} keyboard capture", "expected": capture_expected[step],
                            "observed": observed}
        if spec["scope"] != "secondary_tick":
            routines = (0x1EF4, 0x22A2, 0x2076) if spec["scope"] == "spawn_pool_secondary_and_projectile_tick" else (0x1EF4, 0x22A2)
            expected_calls = [{"domain": "E", "kind": "F", "args": [routine]} for routine in routines]
            for side in ("original", "native"):
                calls = [event for event in frame[side]["events"] if event["domain"] == "E"]
                if calls != expected_calls:
                    return {**context, "field": f"{side} tick dispatch", "expected": expected_calls, "observed": calls}
        original, native = bytes.fromhex(left["a5"]), bytes.fromhex(right["a5"])
        if len(original) != A5_SIZE or len(native) != A5_SIZE:
            return {**context, "field": "A5 image length", "unsupported": True}
        if original != native:
            index = next(i for i, pair in enumerate(zip(original, native)) if pair[0] != pair[1])
            offset = index - A5_SIZE
            for name, field in spec["state_fields"].items():
                width, _ = FIELD_TYPES[field["type"]]
                if field["offset"] <= offset < field["offset"] + width:
                    return {**context, "field": name, "original": field_value(original, field),
                            "native": field_value(native, field)}
            return {**context, "field": f"A5[{offset:+d}]", "original": original[index], "native": native[index]}
        lheap, rheap = bytes.fromhex(left["heap"]), bytes.fromhex(right["heap"])
        if len(lheap) != HEAP_SIZE or len(rheap) != HEAP_SIZE:
            return {**context, "field": "heap image length", "unsupported": True}
        if lheap != rheap:
            index = next(i for i, pair in enumerate(zip(lheap, rheap)) if pair[0] != pair[1])
            return {**context, "field": f"heap[{index:#x}]", "original": lheap[index], "native": rheap[index]}
        diff = first_difference(left["events"], right["events"])
        if diff:
            return {**context, **diff}
        if any(event["domain"] == "S" for event in left["events"]):
            return {**context, "field": "sound_events", "expected": [], "observed": "unexpected sound"}
        for name, value in expected.get(step, {}).items():
            observed = field_value(original, spec["state_fields"][name])
            if observed != value:
                return {**context, "field": name, "expected": value, "original": observed, "native": observed}
    if len(frames) != len(spec["virtual_tick_count"]):
        return {"field": "trace length", "expected": len(spec["virtual_tick_count"]), "observed": len(frames)}
    return None


def run_scenario(path: Path, output: Path, repeats: int = 2) -> dict:
    integer(repeats, 1, 4, "repeat count")
    scenario_bytes = path.read_bytes()
    spec = json.loads(scenario_bytes)
    transport = packet(spec)  # Hash and contract validation precedes any execution.
    if not HARNESS.is_file():
        raise ValueError("Build the differential harness with python scripts/run_asm_diff.py")
    # Every compiled harness include participates in freshness and provenance.
    # A hand-maintained list previously omitted two newly added contracts.
    sources = sorted([*ROOT.glob("src/*.cpp"), *ROOT.glob("src/*.h"),
                      *ROOT.glob("src/*.inc"), ROOT / "tests/asm_diff.cpp",
                      *ROOT.glob("tests/*.inc")])
    if any(source.stat().st_mtime_ns > HARNESS.stat().st_mtime_ns for source in sources):
        raise ValueError("Replay harness is stale; run python scripts/run_asm_diff.py first")
    source_hashes = {source.relative_to(ROOT).as_posix(): sha256(source.read_bytes()) for source in sources}
    harness_hash = sha256(HARNESS.read_bytes())
    script_hashes = {"format": sha256((ROOT / "scripts/scenario_format.py").read_bytes()),
                     "runner": sha256(Path(__file__).read_bytes())}
    output.mkdir(parents=True, exist_ok=True)
    packet_path = output / "scenario.bin"
    packet_path.write_bytes(transport)
    env = dict(os.environ)
    if os.name == "nt":
        env["PATH"] = r"C:\msys64\mingw64\bin" + os.pathsep + env.get("PATH", "")
    reports, hashes, state_trace = [], [], []
    failure = None
    for run in range(repeats):
        trace_path = output / f"run-{run}.jsonl"
        trace_path.unlink(missing_ok=True)
        proc = subprocess.run([str(HARNESS), "--replay-secondary", str(packet_path.resolve()),
                               str(trace_path.resolve())], cwd=ROOT, env=env,
                              capture_output=True, text=True, timeout=60)
        if not trace_path.is_file():
            raise ValueError(f"Harness did not produce a trace: {proc.stderr or proc.stdout}")
        frames = [json.loads(line) for line in trace_path.read_text(encoding="utf-8").splitlines()]
        failure = compare(spec, frames)
        if proc.returncode != 2 and failure is None:
            failure = {"field": "harness exit", "observed": proc.returncode, "stderr": proc.stderr}
        digest = sha256(trace_path.read_bytes())
        hashes.append(digest)
        reports.append({"run": run, "trace": trace_path.name, "sha256": digest,
                        "ticks": len(frames), "exit_code": proc.returncode, "matched": failure is None})
        if run == 0:
            for frame in frames:
                a5 = bytes.fromhex(frame["original"]["a5"])
                state_trace.append({"step": frame["step"], "tick": frame["tick"],
                    "a5_sha256": sha256(a5), "fields": {name: field_value(a5, field)
                    for name, field in spec["state_fields"].items()}})
        if failure:
            break
    if failure is None and len(set(hashes)) != 1:
        failure = {"field": "repeated-run trace hash", "observed": hashes}
    if sha256(HARNESS.read_bytes()) != harness_hash or any(
            sha256((ROOT / name).read_bytes()) != digest for name, digest in source_hashes.items()):
        raise ValueError("Replay executable/source changed during collection")
    if (sha256((ROOT / "scripts/scenario_format.py").read_bytes()) != script_hashes["format"]
            or sha256(Path(__file__).read_bytes()) != script_hashes["runner"]):
        raise ValueError("Replay runner/format changed during collection")
    for name, digest in spec["resource_fixtures"].items():
        if sha256((ROOT / name).read_bytes()) != digest:
            raise ValueError(f"Resource changed during replay: {name}")
    report = {"version": 1, "scenario": spec["name"], "scope": spec["scope"],
        "local_parity": failure is None, "authenticity_eligible": False,
        "natural_navigation": False, "oracle": spec["oracle"],
        "keyboard_capture": spec.get("keyboard_capture", "direct_mac_keymap"),
        "evidence": {"state": "compared", "heap": "compared", "event_order": "compared",
                     "draw_intent": "modeled", "sound_events": "expected silent",
                     "spawn_pool": "compared" if spec["scope"] != "secondary_tick" else "not executed",
                     "main_projectiles": "compared" if spec["scope"] == "spawn_pool_secondary_and_projectile_tick" else "not executed",
                     "rng": "supplied WORD tape and consumption compared; seed/stream unverified" if spec["version"] == 2 else "empty tape; random paths unsupported", "mode_transitions": "unsupported",
                     "framebuffer": "unsupported", "audio_delivery": "unsupported", "persistence": "unsupported"},
        "scenario_sha256": sha256(scenario_bytes), "packet_sha256": sha256(transport),
        "harness_sha256": harness_hash, "resources": spec["resource_fixtures"],
        "fixture_sha256": spec["fixture"]["sha256"],
        "source_sha256": source_hashes,
        "format_sha256": script_hashes["format"],
        "runner_sha256": script_hashes["runner"],
        "runs": reports, "state_trace": state_trace, "first_difference": failure}
    (output / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "artifacts/replay/secondary")
    parser.add_argument("--repeats", type=int, default=2, choices=range(1, 5))
    args = parser.parse_args()
    try:
        report = run_scenario(args.scenario, args.output, args.repeats)
    except (OSError, ValueError, KeyError, TypeError, AttributeError, subprocess.TimeoutExpired) as exc:
        print(f"Replay rejected: {exc}")
        return 1
    print(json.dumps({key: report[key] for key in ("scenario", "local_parity", "authenticity_eligible", "first_difference")}, indent=2))
    print("RESULT: INCOMPLETE -- isolated secondary ticks; not natural release evidence")
    return 2 if report["local_parity"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
