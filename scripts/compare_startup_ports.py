#!/usr/bin/env python3
"""Collect guarded public colour-port/startup-paint evidence; matches exit 2."""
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

SUMMARY = "Owned-port colour startup: 32 cases, 32 returned, 0 original error boundaries, 0 failures"
OWNERSHIP = "Colour-port public ownership: 2496 cases, 0 failures; private patterns and heap policy explicit"
FAULTS = "Port fault sensitivity: 16/16 meaningful divergences detected"
PIXELS = "Startup colour pixels: 256 draws after 32 original startup returns, 0 failures"


def parse_run(code: int, stdout: str, stderr: str) -> dict:
    faults = [{"fault": int(kind), "first_difference": field} for kind, field in
              re.findall(r"^STARTUP_FAULT (\d+) first=(.+)$", stdout, re.M)]
    first = re.search(r"^DIFF (.+)$", stdout, re.M)
    paint = re.search(r"^Startup owned PaintRect: (\d+) calls, (\d+) ordered byte writes, (\d+) failures$", stdout, re.M)
    matched = (code == 2 and all(signature in stdout for signature in
                               (SUMMARY, OWNERSHIP, FAULTS, PIXELS, "RESULT: INCOMPLETE"))
               and not first and not stderr and len(faults) == 16
               and all(sum(row["fault"] == n for row in faults) == 2 for n in range(22, 30))
               and all(row["first_difference"] != "UNDETECTED" for row in faults)
               and paint is not None and int(paint[1]) == 32 and int(paint[2]) > 0 and int(paint[3]) == 0)
    return {"returncode": code, "matched": bool(matched), "stderr": stderr,
            "sha256": hashlib.sha256(stdout.encode()).hexdigest(), "faults": faults,
            "paint": {"calls": int(paint[1]), "byte_writes": int(paint[2])} if paint else None,
            "first_difference": {"field": first[1]} if first else None}


def collect(path: Path) -> dict:
    report = {"schema_version": 1, "created_utc": datetime.now(timezone.utc).isoformat(),
              "scope": "owned_colour_port_public_defaults_and_bounded_startup_paint",
              "status": "INCOMPLETE", "authenticity_eligible": False,
              "natural_navigation": False, "local_parity": False,
              "first_difference": None, "runs": [],
              "cases": {"startup_returns": 32, "ownership": 2496, "injected_divergences": 16,
                        "startup_paint_calls": 32, "explicit_post_startup_draws": 256},
              "compared_surfaces": ["complete A5, 2-MiB heaps, lowmem, cursors and allocation calls",
                                    "CGrafPort/PixMap/GrafVars/region/pattern public defaults and owner links",
                                    "shared current-device CLUT handle, supplied screen and highlight inputs",
                                    "early OpenCPort checkpoint before JT044/offscreen overwrite defaults",
                                    "rectangular ClipRect/RectRgn and exact black/white foreground matching",
                                    "solid four-bit PaintRect bytes plus ordered address/before/after writes",
                                    "ordered Toolbox calls/results/draw intent through controller return",
                                    "original preserved-register ABI and live caller stack",
                                    "explicit PIC4 movers on owned startup buffers after return"],
              "known_limits": ["Public initialization model follows Apple documentation; no Macintosh Toolbox/ROM code executes",
                               "PixPat private/cache fields and Style padding are opaque heap poison; cache allocations/effects unproved",
                               "OpenCPort current-port selection remains a supplied fixture; explicit later SetPort is observed",
                               "Allocation order/placement and atomic rejection are host policies, not original Memory Manager failure effects",
                               "GDevice/InitGraf/screen/highlight and Window Manager/system region/PICT drawing inputs/effects remain fixtures",
                               "Palette activation, System/ROM lookup, seed normalization, SANE, sound/timing and disk/restart remain unproved",
                               "Solid patCopy with rectangular regions and exact black/white CLUT matches only; general QuickDraw unproved",
                               "Ordered byte writes are declared model evidence, not original QuickDraw store-width/order evidence",
                               "Original preserved ABI is checked; native volatile registers/SR/dead stack and error-callee returns unproved",
                               "Explicit post-startup movers do not establish natural boot/navigation or display RGB parity"]}
    try:
        oracle = prepare_oracle()
        sources = compiled_inputs()
        deps = native_dependencies()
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
                                    for obj, rows in deps.items()}}
        if stale:
            raise ValueError("Stale native/harness inputs; rebuild through scripts/run_asm_diff.py")
        env = dict(os.environ)
        env["PATH"] = r"C:\msys64\mingw64\bin" + os.pathsep + env.get("PATH", "")
        for index in range(2):
            result = subprocess.run([str(HARNESS), "--diagnose-startup-ports"], cwd=ROOT, env=env,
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
    parser.add_argument("--report", type=Path, default=ROOT / "artifacts/startup-port-comparison.json")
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
