#!/usr/bin/env python3
"""Machine-lifted end-to-end integration validation gate.

The gate combines the static, differential, Python, rendering, sound, timing,
persistence, explicit frame-pacing, interactive SDL delivery, and release
packaging evidence. The heavy project gates run once; the scripted end-to-end
gameplay slice is repeated so a one-off tracer success cannot satisfy the gate.

This is a narrow regression contract, not an authenticity oracle. In
particular, ``--pace-frames 60`` proves that the machine-lifted host has an
explicit configurable scheduler/cap at the application's main-loop boundary;
it does not prove original Macintosh frame timing. Interactive SDL delivery
is integration evidence, not proof of original Macintosh video, input, sound,
or typography fidelity.

Usage:
    python scripts/end_to_end_gate.py
    python scripts/end_to_end_gate.py --repeat 3 --report artifacts/e2e.json
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from datetime import datetime, timezone
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_REPORT = ROOT / "artifacts" / "end-to-end-gate.json"

SCENARIO_TESTS = (
    "test_scripted_input_passes_ship_configuration_and_fires",
    "test_scripted_collision_destroys_enemy_and_scores",
    "test_scripted_sound_playback_writes_ordered_events_and_wav",
    "test_input_latency_trace_measures_keydown_to_player_velocity",
    "test_explicit_frame_pacing_caps_main_loop_without_changing_state",
    "test_changed_preference_is_written_and_reloaded_across_processes",
)
SCENARIO_SELECTION = " or ".join(SCENARIO_TESTS)


@dataclass(frozen=True)
class Step:
    label: str
    command: tuple[str, ...]
    timeout_seconds: int


def plan_steps(repeat: int) -> list[Step]:
    if repeat < 1:
        raise ValueError("repeat must be at least 1")
    py = sys.executable
    steps = [
        Step("build", (py, "scripts/build.py"), 600),
        Step("strict-freeze source markers", (py, "scripts/check_asm_src.py", "--new-only", "--strict"), 180),
        Step("stub audit", (py, "scripts/stub_audit.py", "--strict"), 180),
        Step("host seam audit", (py, "scripts/host_seam_audit.py"), 180),
        Step("asm differential suite", (py, "scripts/run_asm_diff.py"), 3600),
        Step("machine-lifted differential suite", (py, "scripts/lift_diff.py", "--quiet"), 1800),
        Step("repository Python tests", (py, "-m", "pytest", "-q"), 3600),
        Step("scene rendering matrix", (py, "scripts/scene_matrix.py", "check"), 1800),
        Step("release package and smoke", (py, "scripts/package_release.py", "--out", "build/release/end-to-end-package", "--force"), 600),
    ]
    scenario_command = (
        py, "-m", "pytest", "-q", "tests/test_lift68k.py", "-k", SCENARIO_SELECTION,
    )
    steps.extend(
        Step(f"end-to-end scenario slice {index}/{repeat}", scenario_command, 900)
        for index in range(1, repeat + 1)
    )
    return steps


def bounded(text: str) -> str:
    if len(text) <= 12000:
        return text
    return "[output truncated to final 12000 characters]\n" + text[-12000:]


def run_step(step: Step) -> dict:
    try:
        proc = subprocess.run(
            list(step.command), cwd=ROOT, capture_output=True, text=True,
            timeout=step.timeout_seconds,
        )
        stdout = bounded(proc.stdout or "")
        stderr = bounded(proc.stderr or "")
        return {
            "label": step.label,
            "command": list(step.command),
            "timeout_seconds": step.timeout_seconds,
            "returncode": proc.returncode,
            "passed": proc.returncode == 0,
            "stdout": stdout,
            "stderr": stderr,
            "output": "\n".join(part for part in (stdout, stderr) if part),
        }
    except (OSError, subprocess.TimeoutExpired) as exc:
        return {
            "label": step.label,
            "command": list(step.command),
            "timeout_seconds": step.timeout_seconds,
            "returncode": None,
            "passed": False,
            "stdout": "",
            "stderr": "",
            "output": str(exc),
        }


def git_identity() -> dict:
    def git(*args: str):
        try:
            proc = subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True)
        except OSError:
            return None
        return proc.stdout.strip() if proc.returncode == 0 else None

    status = git("status", "--porcelain=v1")
    return {
        "head": git("rev-parse", "HEAD"),
        "short_head": git("rev-parse", "--short", "HEAD"),
        "dirty": None if status is None else bool(status),
    }


def base_report(repeat: int) -> dict:
    return {
        "schema_version": 1,
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "gate_kind": "machine-lifted-end-to-end-integration",
        "authenticity_eligible": False,
        "repeat": repeat,
        "source": git_identity(),
        "steps": [],
        "integration_passed": False,
        "evidence_chain": {
            "static": {"passed": False},
            "differential": {"passed": False},
            "python": {"passed": False},
            "rendering": {"passed": False},
            "end_to_end_scenarios": {
                "passed": False,
                "repeat": repeat,
                "tests": list(SCENARIO_TESTS),
            },
            "frame_pacing": {
                "host_scheduler": "--pace-frames 60",
                "boundary": "CODE 8 0x36b8 application main-loop poll",
                "interactive_wall_clock_delivery": True,
            },
            "release_packaging": {"passed": False},
        },
        "known_limits": [
            "the frame cap is an explicit machine-lifted host scheduler, not proof of original Macintosh frame timing",
            "scene references are current-output regression references, not authoritative original-game references",
            "interactive audio is host-mixed SDL playback; original Sound Manager asynchronous timing remains unproven",
            "text uses a Geneva-like replacement strike rather than authenticated original Macintosh font rasterization",
        ],
    }


def complete_report(report: dict) -> None:
    steps = report["steps"]
    by_label = {step["label"]: step for step in steps}

    def passed(*labels):
        return all(by_label[label]["passed"] for label in labels)

    report["evidence_chain"]["static"]["passed"] = passed(
        "build", "strict-freeze source markers", "stub audit", "host seam audit",
    )
    report["evidence_chain"]["differential"]["passed"] = passed(
        "asm differential suite", "machine-lifted differential suite",
    )
    report["evidence_chain"]["python"]["passed"] = passed("repository Python tests")
    report["evidence_chain"]["rendering"]["passed"] = passed("scene rendering matrix")
    report["evidence_chain"]["release_packaging"]["passed"] = passed("release package and smoke")
    scenario_labels = [
        step["label"] for step in steps if step["label"].startswith("end-to-end scenario slice ")
    ]
    report["evidence_chain"]["end_to_end_scenarios"]["passed"] = passed(*scenario_labels)
    report["integration_passed"] = bool(steps) and all(step["passed"] for step in steps)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--repeat", type=int, default=2,
                        help="consecutive repetitions of the scripted end-to-end scenario slice (default: 2)")
    parser.add_argument("--report", type=Path, default=DEFAULT_REPORT,
                        help="JSON report path (default: artifacts/end-to-end-gate.json)")
    args = parser.parse_args()

    try:
        steps = plan_steps(args.repeat)
    except ValueError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2

    report = base_report(args.repeat)
    for step in steps:
        print(f"[gate] {step.label} ...", flush=True)
        result = run_step(step)
        report["steps"].append(result)
        print(f"[gate] {step.label}: {'PASS' if result['passed'] else 'FAIL'}", flush=True)

    complete_report(report)
    report_path = args.report if args.report.is_absolute() else ROOT / args.report
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    failed = [step["label"] for step in report["steps"] if not step["passed"]]
    print(json.dumps({
        "report": str(report_path),
        "integration_passed": report["integration_passed"],
        "authenticity_eligible": report["authenticity_eligible"],
        "repeat": args.repeat,
        "failed_steps": failed,
    }, indent=2))
    return 0 if report["integration_passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
