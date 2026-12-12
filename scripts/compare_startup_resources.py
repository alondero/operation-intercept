#!/usr/bin/env python3
"""Compare original resource forks and two bounded startup runs; never release evidence."""
from __future__ import annotations
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from compare_startup import (ROOT, HARNESS, NATIVE_OBJECTS, LIMITS, compiled_inputs,
                             digest, native_dependencies, object_freshness, stale_inputs)
from prepare_mac_resources import prepare_oracle

GAME = ROOT / "build/OperationIntercept.exe"
SUMMARY = "Raw-resource colour startup: 48 cases, 32 returned, 16 original error boundaries, 0 failures"
OWNERSHIP = "Resource ownership: 143 cases, 0 failures; original payloads plus explicit noncompacting policy"
FAULTS = "Resource fault sensitivity: 12/12 meaningful divergences detected"


def parse_run(code: int, stdout: str, stderr: str) -> dict:
    faults = [{"fault": int(number), "first_difference": field}
              for number, field in re.findall(r"^STARTUP_FAULT (\d+) first=(.+)$", stdout, re.M)]
    first = re.search(r"^DIFF startup case=(\d+) first=(.+?) original_PC=", stdout, re.M)
    ownership = re.search(r"^DIFF resource ownership first=(.+)$", stdout, re.M)
    matched = (code == 2 and SUMMARY in stdout and OWNERSHIP in stdout and FAULTS in stdout
               and "RESULT: INCOMPLETE" in stdout and "DIFF" not in stdout
               and len(faults) == 12
               and all(sum(row["fault"] == n for row in faults) == 2 for n in range(10, 16))
               and all(row["first_difference"] != "UNDETECTED" for row in faults))
    return {"returncode": code, "matched": matched, "stderr": stderr,
            "sha256": hashlib.sha256(stdout.encode()).hexdigest(), "faults": faults,
            "first_difference": ({"case": int(first[1]), "field": first[2]} if first else
                                 {"field": ownership[1]} if ownership else None)}


def first_byte(original: bytes, native: bytes) -> dict | None:
    offset = next((i for i, (a, b) in enumerate(zip(original, native)) if a != b), None)
    if offset is None and len(original) != len(native):
        offset = min(len(original), len(native))
    if offset is None:
        return None
    return {"field": f"resource_bank.byte[0x{offset:X}]",
            "original": original[offset] if offset < len(original) else None,
            "native": native[offset] if offset < len(native) else None}


def collect(path: Path) -> dict:
    report = {"schema_version": 1, "created_utc": datetime.now(timezone.utc).isoformat(),
              "scope": "original_fork_owned_handles_and_colour_startup_return",
              "status": "INCOMPLETE", "authenticity_eligible": False,
              "natural_navigation": False, "local_parity": False,
              "first_difference": None, "runs": [], "resource_export": None,
              "cases": {"compared": 48, "returning": 32, "error_boundaries": 16,
                        "injected_divergences": 12, "ownership": 143},
              "known_limits": [
                  "Original resource bytes/metadata are exact; addresses use a noncompacting host arena",
                  "OpenResFile, preload, System/ROM maps, purging/compaction and disk writing are unproved",
                  "Missing PICT/sound cases inject declared trap failures; dialogs remain unproved",
                  "WIND/clut bytes are exported; owned palette public fields are modeled, window/private/activation effects unproved",
                  *LIMITS[1:]],
              "compared_surfaces": ["all original resource type/ID/attributes/name/payload bytes",
                                    "loaded home file/master pointers/locks/load count/current file",
                                    "all 12808 A5 bytes", "all 2-MiB heap bytes", "4096 low-memory bytes",
                                    "allocation cursor/calls", "ordered Toolbox calls/results/draw intent",
                                    "original preserved ABI/live stack", "return/error entry and argument"],
              "excluded_surfaces": ["full Macintosh Memory Manager/Resource Manager effects",
                                    "native CPU register/SR parity", "dead stack", "live Toolbox/pixels",
                                    "sound/timing", "disk persistence/restart", "natural navigation"]}
    try:
        oracle = prepare_oracle()
        sources = compiled_inputs()
        deps = native_dependencies()
        game_deps = native_dependencies([*NATIVE_OBJECTS, "CMakeFiles/OperationIntercept.dir/main.cpp.obj"])
        stale = (stale_inputs(HARNESS, sources) + object_freshness(HARNESS, deps)
                 + object_freshness(GAME, game_deps))
        inputs = sources + [ROOT / "scripts/compare_startup.py", Path(__file__),
                            ROOT / "scripts/prepare_mac_resources.py", ROOT / "scripts/dump_data_resource.py",
                            ROOT / "scripts/generate_startup_motion.py",
                            ROOT / "scripts/generate_projectile_tables.py",
                            ROOT / "disassembly/instructions.json",
                            ROOT / "resources/code/CODE_0_jumptable.json", oracle,
                            ROOT / "artifacts/startup-resource-a5.bin"]
        inputs += list((ROOT / "assets/mac").glob("*"))
        inputs += [ROOT / f"resources/code/CODE_{n}.bin" for n in (0, 1, 2, 4, 5, 7)]
        inputs += [p for closure in game_deps.values() for p in closure if p.is_relative_to(ROOT)]
        report["provenance"] = {"stale_inputs": stale,
                                "harness_sha256": digest(HARNESS), "game_sha256": digest(GAME),
                                "inputs": {str(p.relative_to(ROOT)): digest(p) for p in sorted(set(inputs))},
                                "native_objects": {str(obj.relative_to(ROOT)): digest(obj) for obj in game_deps}}
        if stale:
            raise ValueError("Stale native/harness objects; rebuild through scripts/run_asm_diff.py")
        env = dict(os.environ)
        env["PATH"] = r"C:\msys64\mingw64\bin" + os.pathsep + env.get("PATH", "")
        native = path.with_name(path.stem + "-native.bin")
        native.unlink(missing_ok=True)
        exported = subprocess.run([str(GAME), "--profile=diagnostic", "--dump-resource-bank", str(native)],
                                  cwd=ROOT, env=env, capture_output=True, text=True, timeout=20)
        expected = oracle.read_bytes()
        actual = native.read_bytes() if native.is_file() else b""
        difference = first_byte(expected, actual)
        report["resource_export"] = {"returncode": exported.returncode,
                                     "matched": exported.returncode == 2 and difference is None,
                                     "original_sha256": digest(oracle),
                                     "native_sha256": hashlib.sha256(actual).hexdigest(),
                                     "records": 242, "bytes": len(actual), "first_difference": difference}
        if not report["resource_export"]["matched"]:
            report["first_difference"] = difference
            raise ValueError("Native original-fork export differs: " + exported.stderr)
        for index in range(2):
            result = subprocess.run([str(HARNESS), "--diagnose-startup-resources"], cwd=ROOT,
                                    env=env, capture_output=True, text=True, timeout=120)
            row = parse_run(result.returncode, result.stdout, result.stderr)
            log = path.with_name(f"{path.stem}-run-{index + 1}.log")
            log.write_bytes((result.stdout + result.stderr).encode())
            row["log"] = str(log)
            report["runs"].append(row)
        report["first_difference"] = next((r["first_difference"] for r in report["runs"]
                                           if r["first_difference"]), None)
        report["local_parity"] = (all(r["matched"] for r in report["runs"])
                                  and report["runs"][0]["sha256"] == report["runs"][1]["sha256"])
        if not report["local_parity"]:
            raise ValueError("Startup/ownership comparison failed, omitted cases or was nondeterministic")
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        report["failure_reason"] = str(exc)
    path.write_bytes((json.dumps(report, indent=2) + "\n").encode())
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, default=ROOT / "artifacts/startup-resource-comparison.json")
    path = parser.parse_args().report.resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    report = collect(path)
    print(json.dumps({"report": str(path), "local_parity": report["local_parity"],
                      "first_difference": report["first_difference"], "authenticity_eligible": False,
                      "failure_reason": report.get("failure_reason"), "status": "INCOMPLETE"}, indent=2))
    return 2 if report["local_parity"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
