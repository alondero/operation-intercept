#!/usr/bin/env python3
"""Collect two deterministic, bounded Musashi/native colour-startup comparisons.

Matching modeled traps never establishes a live Macintosh runtime. A matching
report deliberately exits 2; a regression, stale binary or missing case exits 1.
Build via run_asm_diff.py before invoking this collector.
"""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests/build/asm_diff.exe"
NATIVE_OBJECTS = [f"CMakeFiles/OperationIntercept.dir/{name}.cpp.obj" for name in
                  ("mac_compat", "seg1", "seg2", "seg4", "seg5", "seg7", "seg8", "texture_manager")]
SUMMARY = "Colour startup contract: 176 cases, 128 returned, 48 original error boundaries, 0 failures"
FAULT_SUMMARY = "Startup fault sensitivity: 18/18 meaningful divergences detected"
LIMITS = [
    "Toolbox, resources, SANE numerical results and allocation outcomes are supplied fixtures",
    "QuickDraw drawing, palette, region and sound effects record intent; live effects and pixels are unproved",
    "original preserved-register ABI is checked; native volatile registers, SR and dead stack are unproved",
    "error comparison stops at real error/warning callee entry; dialogs and subsequent returns are unproved",
    "MaxApplZone, JT076/JT087 and natural boot/navigation are outside this startup controller comparison",
    "PREF/HIGH/STaT initial mutations are compared; disk serialization and restart parity are unproved",
]


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def compiled_inputs() -> list[Path]:
    sources = [p for folder in (ROOT / "src", ROOT / "tests/vendor/musashi")
               for p in folder.rglob("*") if p.suffix in (".cpp", ".c", ".h", ".inc")]
    sources += [ROOT / "tests/vendor/musashi/softfloat" / name
                for name in ("softfloat-macros", "softfloat-specialize")]
    return sorted(set(sources + [ROOT / "tests/asm_diff.cpp", ROOT / "tests/sane_softfloat_oracle.c"]
                      + list((ROOT / "tests").glob("*.inc"))))


def stale_inputs(binary: Path, sources: list[Path]) -> list[str]:
    if not binary.is_file():
        return [str(binary)]
    stamp = binary.stat().st_mtime_ns
    return [str(p.relative_to(ROOT)) if p.is_relative_to(ROOT) else str(p)
            for p in sources if p.stat().st_mtime_ns > stamp]


def object_freshness(binary: Path, dependencies: dict[Path, list[Path]]) -> list[str]:
    """Relinking cannot make an object compiled before its headers current."""
    errors = []
    for obj, inputs in dependencies.items():
        if not obj.is_file() or not inputs or any(not source.is_file() for source in inputs):
            errors.append(f"missing object/dependency: {obj}")
            continue
        errors += [f"{obj.name} predates {source}" for source in stale_inputs(obj, inputs)]
        if not binary.is_file() or obj.stat().st_mtime_ns > binary.stat().st_mtime_ns:
            errors.append(f"harness predates linked object: {obj}")
    return errors


def oracle_dependencies() -> dict[Path, list[Path]]:
    """Read GCC's actual dependencies for every compiled harness/oracle object."""
    dependencies = {}
    for name in ("asm_diff", "m68kcpu", "m68kops", "m68kdasm", "softfloat", "sane_softfloat_oracle"):
        obj = ROOT / f"tests/build/{name}.o"
        record = ROOT / f"tests/build/{name}.d"
        text = record.read_text(encoding="utf-8").replace("\\\n", " ")
        target, separator, body = text.partition(": ")
        if not separator or (ROOT / target).resolve() != obj.resolve():
            raise ValueError(f"Invalid oracle compiler dependency target: {record}")
        tokens = re.split(r"(?<!\\)\s+", body.strip())
        inputs = [(ROOT / token.replace("\\ ", " ")).resolve() for token in tokens if token]
        if not inputs or any(not path.is_file() for path in inputs):
            raise ValueError(f"Missing/incomplete oracle compiler dependencies: {record}")
        dependencies[obj] = list(dict.fromkeys(inputs))
    return dependencies


def native_dependencies(objects: list[str] | None = None) -> dict[Path, list[Path]]:
    # Read Ninja's actual compiler dependency log via the supported wrapper;
    # no build or DLL staging occurs. Missing/incomplete logs reject evidence.
    objects = NATIVE_OBJECTS if objects is None else objects
    result = subprocess.run([sys.executable, str(ROOT / "scripts/build.py"),
                             "--no-dll-staging", "-t", "deps", *objects],
                            cwd=ROOT, capture_output=True, text=True, timeout=30)
    if result.returncode:
        raise ValueError("Cannot read native compiler dependencies: " + result.stderr)
    dependencies, counts = {}, {}
    current = None
    for line in result.stdout.splitlines():
        match = re.fullmatch(r"(.+\.cpp\.obj): #deps (\d+), deps mtime \d+ \(VALID\)", line)
        if match:
            current = ROOT / "build" / match[1]
            dependencies[current] = []
            counts[current] = int(match[2])
        elif line.startswith("    ") and current is not None:
            path = Path(line.strip())
            dependencies[current].append(path if path.is_absolute() else ROOT / "build" / path)
        elif line.strip():
            current = None
    expected = {ROOT / "build" / obj for obj in objects}
    if (set(dependencies) != expected or any(len(inputs) != counts[obj] or not inputs
                                            for obj, inputs in dependencies.items())):
        raise ValueError("Missing, stale or incomplete native compiler dependency records")
    return dependencies


def parse_run(returncode: int, stdout: str, stderr: str) -> dict:
    faults = [{"fault": int(match[0]), "first_difference": match[1]}
              for match in re.findall(r"^STARTUP_FAULT (\d+) first=(.+)$", stdout, re.M)]
    counts = {fault: sum(row["fault"] == fault for row in faults) for fault in range(1, 10)}
    first = re.search(r"^DIFF startup case=(\d+) first=(.+?) original_PC=", stdout, re.M)
    matched = (returncode == 2 and SUMMARY in stdout and FAULT_SUMMARY in stdout
               and "RESULT: INCOMPLETE" in stdout and "DIFF" not in stdout
               and len(faults) == 18 and all(count == 2 for count in counts.values())
               and all(row["first_difference"] != "UNDETECTED" for row in faults))
    return {"returncode": returncode, "matched": matched,
            "sha256": hashlib.sha256(stdout.encode("utf-8")).hexdigest(),
            "first_difference": ({"case": int(first[1]), "field": first[2]} if first else None),
            "faults": faults, "stderr": stderr}


def collect(report_path: Path) -> dict:
    report = {"schema_version": 1, "created_utc": datetime.now(timezone.utc).isoformat(),
              "scope": "colour_startup_244E_return_and_error_boundaries",
              "status": "INCOMPLETE", "authenticity_eligible": False,
              "natural_navigation": False, "local_parity": False,
              "first_difference": None, "runs": [], "known_limits": LIMITS,
              "cases": {"compared": 176, "returning": 128, "error_boundaries": 48,
                        "injected_divergences": 18},
              "compared_surfaces": ["all 12808 A5 bytes", "all 2-MiB heap bytes",
                                    "4096 low-memory bytes", "allocation cursor and call count",
                                    "ordered normalized Toolbox calls/results and draw intent",
                                    "SANE input bytes", "selected port", "live local records",
                                    "original preserved-register ABI and caller stack",
                                    "startup return or real error-callee entry/argument"],
              "excluded_surfaces": ["native CPU register/SR parity", "dead stack bytes",
                                    "live Toolbox", "rendered pixels", "sound delivery/timing",
                                    "disk persistence", "natural navigation"]}
    sources = compiled_inputs()
    stale = stale_inputs(HARNESS, sources)
    dependencies = {}
    try:
        dependencies = native_dependencies()
        stale += object_freshness(HARNESS, dependencies)
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        stale.append(str(exc))
    provenance = sources + [ROOT / "scripts/compare_startup.py",
                            ROOT / "scripts/generate_startup_motion.py",
                            ROOT / "scripts/generate_projectile_tables.py",
                            ROOT / "disassembly/instructions.json",
                            ROOT / "resources/code/CODE_0_jumptable.json"]
    provenance += [ROOT / f"resources/code/CODE_{n}.bin" for n in (0, 1, 2, 4, 5, 7)]
    # Bind native object hashes to their real project include closures, not
    # only to the subsequently linked executable's timestamp.
    provenance += [source for inputs in dependencies.values() for source in inputs
                   if source.is_relative_to(ROOT) and source.is_file()]
    report["provenance"] = {"harness_sha256": digest(HARNESS) if HARNESS.is_file() else None,
                            "stale_inputs": stale,
                            "inputs": {str(p.relative_to(ROOT)): digest(p) for p in sorted(set(provenance))},
                            "native_objects": {str(obj.relative_to(ROOT)): {
                                "sha256": digest(obj) if obj.is_file() else None,
                                "dependencies": [str(p) for p in inputs]}
                                for obj, inputs in dependencies.items()}}
    if stale:
        report["failure_reason"] = "Missing or stale harness; run scripts/run_asm_diff.py"
    else:
        env = dict(os.environ)
        env["PATH"] = r"C:\msys64\mingw64\bin" + os.pathsep + env.get("PATH", "")
        for index in range(2):
            try:
                result = subprocess.run([str(HARNESS), "--diagnose-startup"], cwd=ROOT,
                                        env=env, capture_output=True, text=True, timeout=120)
                stdout, stderr, code = result.stdout, result.stderr, result.returncode
            except (OSError, subprocess.TimeoutExpired) as exc:
                stdout, stderr, code = "", str(exc), 1
            row = parse_run(code, stdout, stderr)
            log = report_path.with_name(f"{report_path.stem}-run-{index + 1}.log")
            log.write_bytes((stdout + stderr).encode("utf-8"))
            row["log"] = str(log)
            report["runs"].append(row)
        report["local_parity"] = (all(row["matched"] for row in report["runs"])
                                  and report["runs"][0]["sha256"] == report["runs"][1]["sha256"])
        report["first_difference"] = next((row["first_difference"] for row in report["runs"]
                                           if row["first_difference"]), None)
        if not report["local_parity"]:
            report["failure_reason"] = "Comparison failed, omitted required cases or was nondeterministic"
    report_path.write_bytes((json.dumps(report, indent=2) + "\n").encode("utf-8"))
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, default=ROOT / "artifacts/startup-comparison.json")
    args = parser.parse_args()
    path = args.report.resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    report = collect(path)
    print(json.dumps({"report": str(path), "local_parity": report["local_parity"],
                      "first_difference": report["first_difference"],
                      "authenticity_eligible": False, "status": "INCOMPLETE"}, indent=2))
    return 2 if report["local_parity"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
