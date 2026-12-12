#!/usr/bin/env python3
"""Collect bounded owned palette/public-field evidence; matching exits 2."""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from compare_startup import (ROOT, HARNESS, compiled_inputs, digest,
                             native_dependencies, object_freshness, stale_inputs)
from prepare_mac_resources import FORKS, prepare_oracle

SUMMARY = "Owned-palette colour startup: 32 cases, 32 returned, 0 original error boundaries, 0 failures"
OWNERSHIP = "Palette ownership: 552 cases, 0 failures; public fields plus explicit opaque/host policies"
FAULTS = "Palette fault sensitivity: 12/12 meaningful divergences detected"


def parse_run(code: int, stdout: str, stderr: str) -> dict:
    faults = [{"fault": int(kind), "first_difference": field} for kind, field in
              re.findall(r"^STARTUP_FAULT (\d+) first=(.+)$", stdout, re.M)]
    first = re.search(r"^DIFF (.+)$", stdout, re.M)
    matched = (code == 2 and all(signature in stdout for signature in
                               (SUMMARY, OWNERSHIP, FAULTS, "RESULT: INCOMPLETE"))
               and not first and len(faults) == 12
               and all(sum(row["fault"] == n for row in faults) == 2 for n in range(16, 22))
               and all(row["first_difference"] != "UNDETECTED" for row in faults))
    return {"returncode": code, "matched": matched, "stderr": stderr,
            "sha256": hashlib.sha256(stdout.encode()).hexdigest(), "faults": faults,
            "first_difference": {"field": first[1]} if first else None}


def collect(path: Path) -> dict:
    report = {"schema_version": 1, "created_utc": datetime.now(timezone.utc).isoformat(),
              "scope": "owned_clut_palette_public_fields_and_colour_startup_return",
              "status": "INCOMPLETE", "authenticity_eligible": False,
              "natural_navigation": False, "local_parity": False,
              "first_difference": None, "runs": [],
              "cases": {"startup_returns": 32, "ownership": 552, "injected_divergences": 12},
              "compared_surfaces": ["all A5/heap/low-memory bytes and allocation cursors/calls",
                                    "original clut payload and fresh colour-table master pointers",
                                    "palette RGB/usage/tolerance and explicit opaque private bytes",
                                    "window/port palette associations at controller checkpoints",
                                    "ordered Toolbox calls/results/draw intent through startup return",
                                    "original preserved-register ABI and live caller stack"],
              "known_limits": ["Palette private bytes are heap poison, not established Macintosh values",
                               "GetCTable source seed retention is modeled; original seed normalization unproved",
                               "SetPalette implicit activation and ActivatePalette device CLUT/update effects are supplied fixtures",
                               "Window/device/OpenCPort/region defaults, SANE and sound remain supplied fixtures",
                               "Handles use explicit noncompacting host ownership policy",
                               "System/ROM resource maps, native CPU/SR/dead-stack parity and natural navigation remain unproved",
                               "Display RGB, live sound/timing and disk/restart evidence remain absent"]}
    try:
        oracle = prepare_oracle()
        sources = compiled_inputs()
        deps = native_dependencies()
        stale = stale_inputs(HARNESS, sources) + object_freshness(HARNESS, deps)
        inputs = sources + [Path(__file__), ROOT / "scripts/compare_startup.py",
                            ROOT / "scripts/prepare_mac_resources.py",
                            ROOT / "scripts/dump_data_resource.py", oracle,
                            ROOT / "artifacts/startup-resource-a5.bin",
                            ROOT / "resources/code/CODE_0_jumptable.json"]
        inputs += [ROOT / f"resources/code/CODE_{n}.bin" for n in (0, 1, 2, 4, 5, 7)]
        inputs += [ROOT / f"assets/mac/{name}.rsrc" for _, name in FORKS]
        inputs += [source for rows in deps.values() for source in rows
                   if source.is_relative_to(ROOT) and source.is_file()]
        report["provenance"] = {"harness_sha256": digest(HARNESS), "stale_inputs": stale,
                                "inputs": {p.relative_to(ROOT).as_posix(): digest(p) for p in sorted(set(inputs))},
                                "native_objects": {obj.relative_to(ROOT).as_posix(): {
                                    "sha256": digest(obj), "dependencies": [str(p) for p in rows]}
                                    for obj, rows in deps.items()}}
        if stale:
            raise ValueError("Stale native/harness inputs; rebuild through scripts/run_asm_diff.py")
        env = dict(os.environ)
        env["PATH"] = r"C:\msys64\mingw64\bin" + os.pathsep + env.get("PATH", "")
        for index in range(2):
            result = subprocess.run([str(HARNESS), "--diagnose-startup-palettes"], cwd=ROOT, env=env,
                                    capture_output=True, text=True, timeout=180)
            row = parse_run(result.returncode, result.stdout, result.stderr)
            log = path.with_name(f"{path.stem}-run-{index + 1}.log")
            log.write_bytes((result.stdout + result.stderr).encode())
            row["log"] = str(log)
            report["runs"].append(row)
        report["first_difference"] = next((row["first_difference"] for row in report["runs"]
                                           if row["first_difference"]), None)
        report["local_parity"] = (all(row["matched"] for row in report["runs"])
                                  and report["runs"][0]["sha256"] == report["runs"][1]["sha256"])
        if not report["local_parity"]:
            report["failure_reason"] = "Divergence, omitted case/fault/boundary or nondeterministic output"
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        report["failure_reason"] = str(exc)
        report["provenance"] = report.get("provenance", {"stale_inputs": [str(exc)]})
    path.write_bytes((json.dumps(report, indent=2) + "\n").encode())
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, default=ROOT / "artifacts/startup-palette-comparison.json")
    args = parser.parse_args()
    path = args.report.resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    report = collect(path)
    print(json.dumps({"report": str(path), "local_parity": report["local_parity"],
                      "first_difference": report["first_difference"],
                      "status": "INCOMPLETE", "authenticity_eligible": False}, indent=2))
    return 2 if report["local_parity"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
