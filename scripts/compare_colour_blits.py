#!/usr/bin/env python3
"""Collect bounded original/native colour-pixel evidence; matching exits 2."""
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

CPU = "68000 ADDA conformance: 256 cases, 0 failures"
SUMMARY = "Owned colour blitters: 332 cases, 76 original PIC4 records, 0 failures"
FAULTS = "Colour blitter fault sensitivity: 12/12 meaningful divergences detected"
BOUNDARIES = "Colour blitter storage boundaries: 12 rejected before mutation, 0 failures"
COMPOSITION = "Startup colour pixels: 256 draws after 32 original startup returns, 0 failures"


def parse_run(code: int, stdout: str, stderr: str) -> dict:
    faults = [{"fault": int(kind), "first_difference": field} for kind, field in
              re.findall(r"^COLOUR_BLIT_FAULT (\d+) first=(.+)$", stdout, re.M)]
    first = re.search(r"^DIFF (.+)$", stdout, re.M)
    matched = (code == 2 and all(signature in stdout for signature in
                               (CPU, SUMMARY, FAULTS, BOUNDARIES, COMPOSITION, "RESULT: INCOMPLETE"))
               and not first and len(faults) == 12
               and all(sum(row["fault"] == n for row in faults) == 2 for n in range(1, 7))
               and all(row["first_difference"] != "UNDETECTED" for row in faults))
    return {"returncode": code, "matched": matched, "stderr": stderr,
            "sha256": hashlib.sha256(stdout.encode()).hexdigest(), "faults": faults,
            "first_difference": {"field": first[1]} if first else None}


def collect(path: Path) -> dict:
    report = {"schema_version": 1, "created_utc": datetime.now(timezone.utc).isoformat(),
              "scope": "owned_colour_JT033_JT034_and_startup_framebuffers",
              "status": "INCOMPLETE", "authenticity_eligible": False,
              "natural_navigation": False, "local_parity": False,
              "first_difference": None, "runs": [],
              "cases": {"cpu_conformance": 256, "compared": 332, "original_PIC4": 76,
                        "storage_rejections": 12, "injected_divergences": 12,
                        "startup_returns": 32, "composed_draws": 256},
              "compared_surfaces": ["all A5 bytes", "entire independent owned heaps/pixel bytes",
                                    "ordered LONG write address/before/value, including intermediate stores",
                                    "source aliasing, WORD addressing and full LONG operands",
                                    "original preserved-register ABI and Pascal argument/caller stack",
                                    "resource master pointer/owner and allocation cursor",
                                    "startup-created screen/offscreen row tables and pitches"],
              "known_limits": ["Startup device/Toolbox/QuickDraw defaults remain declared fixtures",
                               "PIC4 movers produce exact packed four-bit bytes; palettes and display presentation unproved",
                               "Post-startup mover calls are explicit bounded probes, not natural UI dispatch",
                               "Native CPU register/SR/dead-stack parity and address-error delivery unproved",
                               "Resource addresses use noncompacting host allocation policy",
                               "Natural boot/navigation, sound/timing and disk/restart evidence remain absent"]}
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
            result = subprocess.run([str(HARNESS), "--diagnose-colour-blits"], cwd=ROOT, env=env,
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
    parser.add_argument("--report", type=Path, default=ROOT / "artifacts/startup-blit-comparison.json")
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
