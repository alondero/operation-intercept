#!/usr/bin/env python3
"""Collect bounded startup SANE numeric evidence; matches remain exit 2."""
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
                             native_dependencies, object_freshness, oracle_dependencies, stale_inputs)
from prepare_mac_resources import FORKS, prepare_oracle

SUMMARY = "Numeric colour startup: 32 cases, 32 returned, 0 original error boundaries, 0 failures"
NUMERIC = "SANE startup arithmetic: 65536 WORD pipelines, 2160 edge pipelines, 44 direct rounding cases, 68 exponent-boundary cases, 338701 operations, 53 guarded inputs, 0 failures"
FAULTS = "SANE fault sensitivity: 12/12 meaningful divergences detected"
INTERMEDIATES = "Startup SANE intermediates: 4160 ordered calls with complete ten-byte values and environments"
PIXELS = "Startup colour pixels: 256 draws after 32 original startup returns, 0 failures"
FAULT_FIELDS = {
    30: "checkpoint[0x400FC].sane[0].output.byte[9]",
    31: "checkpoint[0x4010A].sane[1].output.byte[1]",
    32: "checkpoint[0x40118].sane[2].output.byte[2]",
    33: "checkpoint[0x40122].sane[3].output.byte[2]",
    34: "checkpoint[0x40130].sane[4].output.byte[1]",
    35: "checkpoint[0x40118].sane[2].environment.after",
}


def parse_run(code: int, stdout: str, stderr: str) -> dict:
    faults = [{"fault": int(kind), "first_difference": field} for kind, field in
              re.findall(r"^STARTUP_FAULT (\d+) first=(.+)$", stdout, re.M)]
    first = re.search(r"^DIFF (.+)$", stdout, re.M)
    paint = re.search(r"^Startup owned PaintRect: (\d+) calls, (\d+) ordered byte writes, (\d+) failures$", stdout, re.M)
    matched = (code == 2 and all(signature in stdout for signature in
                               (SUMMARY, NUMERIC, FAULTS, INTERMEDIATES, PIXELS, "RESULT: INCOMPLETE"))
               and not first and not stderr and len(faults) == 12
               and all(sum(row["fault"] == n for row in faults) == 2 for n in range(30, 36))
               and all(row["first_difference"] == FAULT_FIELDS[row["fault"]] for row in faults)
               and paint is not None and int(paint[1]) == 32 and int(paint[2]) > 0 and int(paint[3]) == 0)
    return {"returncode": code, "matched": bool(matched), "stderr": stderr,
            "sha256": hashlib.sha256(stdout.encode()).hexdigest(), "faults": faults,
            "paint": {"calls": int(paint[1]), "byte_writes": int(paint[2])} if paint else None,
            "first_difference": {"field": first[1]} if first else None}


def collect(path: Path) -> dict:
    report = {"schema_version": 1, "created_utc": datetime.now(timezone.utc).isoformat(),
              "scope": "bounded_mc68000_sane_startup_arithmetic",
              "status": "INCOMPLETE", "authenticity_eligible": False,
              "natural_navigation": False, "local_parity": False,
              "first_difference": None, "runs": [],
              "cases": {"startup_returns": 32, "exhaustive_word_pipelines": 65536,
                        "edge_pipelines": 2160, "direct_rounding": 44,
                        "exponent_boundaries": 68, "numeric_operations": 338701, "guarded_inputs": 53,
                        "startup_sane_calls": 4160, "injected_divergences": 12},
              "compared_surfaces": ["all ten big-endian extended bytes after each startup SANE trap",
                                    "signed WORD and single source operands, integer destination and sticky environment",
                                    "four MC68000 rounding directions at extended precision",
                                    "independent integer identity trunc(signed_WORD / 242)",
                                    "complete A5, 2-MiB heap, lowmem, cursors and owned resources/ports at controller checkpoints",
                                    "ordered Toolbox calls/draw intent and numeric journals through startup return",
                                    "original preserved-register ABI, live caller records and 256 explicit PIC4 draws"],
              "known_limits": ["Original CODE executes in Musashi; declared SANE traps use vendored SoftFloat, not Macintosh SANE/ROM code",
                               "Native numeric implementation uses integer arithmetic independently of SoftFloat",
                               "Only observed selectors, normal finite/signed-zero operands, power-of-two single factors, signed WORD divisors, extended precision and disabled halts supported",
                               "Unsupported inputs reject before output/environment commit; this is a guard policy, not SANE exception/halt behavior",
                               "Environment is a supplied logical WORD; physical Macintosh storage, trap D0/CCR/volatile side effects and halt stack remain unproved",
                               "Numeric checkpoints compare live inputs/results/environment and ordered traps; complete A5/heap/lowmem comparisons remain at controller and port checkpoints",
                               "Conversion destination prior bytes are overwritten dead-frame contents and excluded; all ten resulting live bytes are checked",
                               "Memory Manager, InitGraf/GDevice/Window Manager, private port fields, palette activation, sound/timing and persistence remain declared boundaries",
                               "Explicit post-startup draws do not establish natural boot/navigation or display RGB parity"]}
    try:
        oracle = prepare_oracle()
        sources = compiled_inputs()
        native_deps = native_dependencies()
        oracle_deps = oracle_dependencies()
        deps = native_deps | oracle_deps
        stale = stale_inputs(HARNESS, sources) + object_freshness(HARNESS, deps)
        inputs = sources + [Path(__file__), ROOT / "scripts/compare_startup.py",
                            ROOT / "scripts/prepare_mac_resources.py", ROOT / "scripts/dump_data_resource.py",
                            oracle, ROOT / "artifacts/startup-resource-a5.bin",
                            ROOT / "resources/code/CODE_0_jumptable.json"]
        inputs += [ROOT / f"resources/code/CODE_{n}.bin" for n in (0, 1, 2, 4, 5, 7)]
        inputs += [ROOT / f"assets/mac/{name}.rsrc" for _, name in FORKS]
        inputs += [source for rows in deps.values() for source in rows
                   if source.is_relative_to(ROOT) and source.is_file()]
        report["provenance"] = {"harness_sha256": digest(HARNESS), "stale_inputs": stale,
                                "inputs": {p.relative_to(ROOT).as_posix(): digest(p) for p in sorted(set(inputs))},
                                "native_objects": {obj.relative_to(ROOT).as_posix(): {
                                    "sha256": digest(obj), "dependencies": [str(p) for p in rows]}
                                    for obj, rows in native_deps.items()},
                                "oracle_objects": {obj.relative_to(ROOT).as_posix(): {
                                    "sha256": digest(obj), "dependencies": [str(p) for p in rows]}
                                    for obj, rows in oracle_deps.items()}}
        if stale:
            raise ValueError("Stale native/harness inputs; rebuild through scripts/run_asm_diff.py")
        env = dict(os.environ)
        env["PATH"] = r"C:\msys64\mingw64\bin" + os.pathsep + env.get("PATH", "")
        for index in range(2):
            result = subprocess.run([str(HARNESS), "--diagnose-startup-sane"], cwd=ROOT, env=env,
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
    parser.add_argument("--report", type=Path, default=ROOT / "artifacts/startup-sane-comparison.json")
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
