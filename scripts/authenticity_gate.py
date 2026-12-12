#!/usr/bin/env python3
"""Run the repeatable integration checks for the native port.

This is an evidence collector, not an authenticity oracle.  A successful run
means that the current tree builds, the configured function differential suite
passes, source/stub audits are clean, and fresh native-size diagnostic captures
can be produced.  Captures made with ``--force-state`` are deliberately marked
``authenticity_eligible=false`` by :mod:`scripts.game_runner`.

Examples::

    python scripts/authenticity_gate.py
    python scripts/authenticity_gate.py --skip-build --states title gameplay

The report is written to ``artifacts/authenticity-gate.json`` (or ``--report``)
and is safe to archive with the capture sidecars.
"""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parent.parent
DEFAULT_REPORT = ROOT / "artifacts" / "authenticity-gate.json"
DEFAULT_STATES = ("title", "gameplay", "shipselection")
A5_STARTUP_SIZE = 12808
A5_STARTUP_SHA256 = (
    "52c0de2eaf5d26c34642a85299772664d52d243c240942313e8d13943deec9c7"
)

# When this file is launched directly, Python puts ``scripts/`` (rather than
# the repository root) on ``sys.path``.  Add the root explicitly so the gate
# can import the shared runner in both direct and module-style invocations.
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def run_step(label: str, command: list[str]) -> dict:
    """Run one repository command and retain bounded evidence in the report."""
    try:
        proc = subprocess.run(
            command,
            cwd=ROOT,
            capture_output=True,
            text=True,
            timeout=180,
        )
        rc = proc.returncode
        stdout = proc.stdout or ""
        stderr = proc.stderr or ""
    except (OSError, subprocess.TimeoutExpired) as exc:
        return {
            "label": label,
            "command": [str(part) for part in command],
            "returncode": None,
            "passed": False,
            "output": str(exc),
            "stdout": "",
            "stderr": "",
        }

    def bounded(value: str) -> str:
        # Keep the machine-readable report useful even when a compiler emits a
        # very large warning log. The complete output remains available by
        # rerunning the recorded command.
        if len(value) <= 12000:
            return value
        return "[output truncated to final 12000 characters]\n" + value[-12000:]

    bounded_stdout = bounded(stdout)
    bounded_stderr = bounded(stderr)
    combined = "\n".join(
        part for part in (bounded_stdout, bounded_stderr) if part
    )
    return {
        "label": label,
        "command": [str(part) for part in command],
        "returncode": rc,
        "passed": rc == 0,
        "output": combined,
        "stdout": bounded_stdout,
        "stderr": bounded_stderr,
    }


def run_json_step(label: str, command: list[str]) -> tuple[dict, dict | None]:
    """Run a JSON-producing command and return its parsed payload if valid."""
    result = run_step(label, command)
    if not result["passed"]:
        return result, None
    try:
        payload = json.loads(result.get("stdout", ""))
    except json.JSONDecodeError as exc:
        result["passed"] = False
        result["returncode"] = None
        result["output"] += f"\nJSON parse failed: {exc}"
        return result, None
    return result, payload


def git_identity() -> dict:
    def git(*args: str) -> str | None:
        try:
            proc = subprocess.run(
                ["git", *args], cwd=ROOT, capture_output=True, text=True
            )
        except OSError:
            return None
        return proc.stdout.strip() if proc.returncode == 0 else None

    status = git("status", "--porcelain=v1")
    return {
        "head": git("rev-parse", "HEAD"),
        "short_head": git("rev-parse", "--short", "HEAD"),
        "dirty": None if status is None else bool(status),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--report", type=Path, default=DEFAULT_REPORT,
        help="JSON report path (default: artifacts/authenticity-gate.json)",
    )
    parser.add_argument(
        "--states", nargs="+", choices=(
            "opening", "title", "gameplay", "shipselection",
            "shipselection2", "shipselection3", "highscores", "overview",
            "settings", "keybindings", "setkeybindings",
        ), default=list(DEFAULT_STATES),
        help="forced diagnostic states to capture",
    )
    parser.add_argument("--skip-build", action="store_true")
    parser.add_argument("--skip-diff", action="store_true")
    parser.add_argument("--skip-capture", action="store_true")
    args = parser.parse_args()

    report = {
        "schema_version": 1,
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "authenticity_eligible": False,
        "profile": "diagnostic-integration",
        "source": git_identity(),
        "steps": [],
        "captures": [],
        "visual_diagnostics": [],
        "coverage": None,
        "startup_comparison": None,
        "startup_resource_comparison": None,
        "colour_blit_comparison": None,
        "startup_palette_comparison": None,
        "startup_port_comparison": None,
        "startup_sane_comparison": None,
        "startup_window_comparison": None,
        "evidence_chain": {},
        "integration_passed": False,
        "known_limits": [
            "forced-state captures are not natural-navigation evidence",
            "function comparisons and bounded PIC4 pixels have separate evidence; complete rendering remains unproved",
            "the 0x22A2 diagnostic remains intentionally red and is excluded from the gate",
            "colour rendering still has adaptation-only font/starfield/HUD regions",
            "JT084 range arithmetic matches supplied WORDs; Random seed/stream parity is unproved",
            "startup-return parity uses declared device/QuickDraw/SANE fixtures; original resource bytes have separate bounded evidence",
            "startup checks original preserved-register ABI; native volatile registers/SR and dead stack remain unproved",
            "natural boot/navigation, sound/timing and byte-exact disk persistence release chains remain open",
        ],
    }

    def add_step(label: str, command: list[str]) -> dict:
        result = run_step(label, command)
        report["steps"].append(result)
        return result

    if not args.skip_build:
        build = add_step("build", [sys.executable, "scripts/build.py"])
        if not build["passed"]:
            args.skip_diff = True
    else:
        report["steps"].append({"label": "build", "skipped": True})

    coverage_step, coverage = run_json_step(
        "progress",
        [sys.executable, "scripts/progress.py", "--no-record", "--json"],
    )
    report["steps"].append(coverage_step)
    report["coverage"] = coverage

    add_step(
        "strict source markers",
        [sys.executable, "scripts/check_asm_src.py", "--strict", "--json"],
    )
    add_step("stub audit", [sys.executable, "scripts/stub_audit.py", "--strict"])


    if not args.skip_diff:
        add_step(
            "asm differential suite",
            [sys.executable, "scripts/run_asm_diff.py", "--no-rebuild"],
        )
        startup_path = ROOT / "artifacts/startup-comparison.json"
        startup_path.unlink(missing_ok=True)
        startup = run_step(
            "bounded colour startup through return",
            [sys.executable, "scripts/compare_startup.py", "--report", str(startup_path)],
        )
        startup.update(expected_failure=True, required_for_integration=True,
                       expected_returncode=2, signature="INCOMPLETE", passed=False)
        try:
            evidence = json.loads(startup_path.read_text(encoding="utf-8"))
            report["startup_comparison"] = evidence
            startup["metrics"] = {key: evidence[key] for key in (
                "scope", "local_parity", "first_difference", "cases", "known_limits")}
            startup["passed"] = (
                startup.get("returncode") == 2 and evidence["local_parity"]
                and evidence["status"] == "INCOMPLETE"
                and not evidence["authenticity_eligible"] and not evidence["natural_navigation"]
                and evidence["first_difference"] is None
                and len(evidence["runs"]) == 2
                and all(row["matched"] for row in evidence["runs"])
                and evidence["runs"][0]["sha256"] == evidence["runs"][1]["sha256"]
                and not evidence["provenance"]["stale_inputs"]
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            startup["metrics_error"] = str(exc)
        report["steps"].append(startup)
        resource_path = ROOT / "artifacts/startup-resource-comparison.json"
        resource_path.unlink(missing_ok=True)
        resources = run_step(
            "original resources and owned startup handles",
            [sys.executable, "scripts/compare_startup_resources.py", "--report", str(resource_path)],
        )
        resources.update(expected_failure=True, required_for_integration=True,
                         expected_returncode=2, signature="INCOMPLETE", passed=False)
        try:
            evidence = json.loads(resource_path.read_text(encoding="utf-8"))
            report["startup_resource_comparison"] = evidence
            resources["metrics"] = {key: evidence[key] for key in (
                "scope", "local_parity", "first_difference", "cases", "resource_export", "known_limits")}
            resources["passed"] = (
                resources.get("returncode") == 2 and evidence["local_parity"]
                and evidence["resource_export"]["matched"]
                and evidence["status"] == "INCOMPLETE"
                and not evidence["authenticity_eligible"] and not evidence["natural_navigation"]
                and evidence["first_difference"] is None and len(evidence["runs"]) == 2
                and all(row["matched"] for row in evidence["runs"])
                and evidence["runs"][0]["sha256"] == evidence["runs"][1]["sha256"]
                and not evidence["provenance"]["stale_inputs"]
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            resources["metrics_error"] = str(exc)
        report["steps"].append(resources)
        palette_path = ROOT / "artifacts/startup-palette-comparison.json"
        palette_path.unlink(missing_ok=True)
        palettes = run_step(
            "owned palette public fields through startup return",
            [sys.executable, "scripts/compare_startup_palettes.py", "--report", str(palette_path)],
        )
        palettes.update(expected_failure=True, required_for_integration=True,
                        expected_returncode=2, signature="INCOMPLETE", passed=False)
        try:
            evidence = json.loads(palette_path.read_text(encoding="utf-8"))
            report["startup_palette_comparison"] = evidence
            palettes["metrics"] = {key: evidence[key] for key in (
                "scope", "local_parity", "first_difference", "cases", "known_limits")}
            palettes["passed"] = (
                palettes.get("returncode") == 2 and evidence["local_parity"]
                and evidence["status"] == "INCOMPLETE" and not evidence["authenticity_eligible"]
                and not evidence["natural_navigation"] and evidence["first_difference"] is None
                and len(evidence["runs"]) == 2 and all(row["matched"] for row in evidence["runs"])
                and evidence["runs"][0]["sha256"] == evidence["runs"][1]["sha256"]
                and not evidence["provenance"]["stale_inputs"]
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            palettes["metrics_error"] = str(exc)
        report["steps"].append(palettes)
        port_path = ROOT / "artifacts/startup-port-comparison.json"
        port_path.unlink(missing_ok=True)
        ports = run_step(
            "owned colour-port public fields and bounded startup paint",
            [sys.executable, "scripts/compare_startup_ports.py", "--report", str(port_path)],
        )
        ports.update(expected_failure=True, required_for_integration=True,
                     expected_returncode=2, signature="INCOMPLETE", passed=False)
        try:
            evidence = json.loads(port_path.read_text(encoding="utf-8"))
            report["startup_port_comparison"] = evidence
            ports["metrics"] = {key: evidence[key] for key in (
                "scope", "local_parity", "first_difference", "cases", "known_limits")}
            ports["passed"] = (
                ports.get("returncode") == 2 and evidence["local_parity"]
                and evidence["status"] == "INCOMPLETE" and not evidence["authenticity_eligible"]
                and not evidence["natural_navigation"] and evidence["first_difference"] is None
                and len(evidence["runs"]) == 2 and all(row["matched"] for row in evidence["runs"])
                and evidence["runs"][0]["sha256"] == evidence["runs"][1]["sha256"]
                and not evidence["provenance"]["stale_inputs"]
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            ports["metrics_error"] = str(exc)
        report["steps"].append(ports)
        sane_path = ROOT / "artifacts/startup-sane-comparison.json"
        sane_path.unlink(missing_ok=True)
        sane = run_step(
            "bounded startup SANE arithmetic and intermediate states",
            [sys.executable, "scripts/compare_startup_sane.py", "--report", str(sane_path)],
        )
        sane.update(expected_failure=True, required_for_integration=True,
                    expected_returncode=2, signature="INCOMPLETE", passed=False)
        try:
            evidence = json.loads(sane_path.read_text(encoding="utf-8"))
            report["startup_sane_comparison"] = evidence
            sane["metrics"] = {key: evidence[key] for key in (
                "scope", "local_parity", "first_difference", "cases", "known_limits")}
            sane["passed"] = (
                sane.get("returncode") == 2 and evidence["local_parity"]
                and evidence["status"] == "INCOMPLETE" and not evidence["authenticity_eligible"]
                and not evidence["natural_navigation"] and evidence["first_difference"] is None
                and len(evidence["runs"]) == 2 and all(row["matched"] for row in evidence["runs"])
                and evidence["runs"][0]["sha256"] == evidence["runs"][1]["sha256"]
                and not evidence["provenance"]["stale_inputs"]
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            sane["metrics_error"] = str(exc)
        report["steps"].append(sane)
        window_path = ROOT / "artifacts/startup-window-comparison.json"
        window_path.unlink(missing_ok=True)
        window = run_step(
            "bounded startup colour-window public ownership",
            [sys.executable, "scripts/compare_startup_windows.py", "--report", str(window_path)],
        )
        window.update(expected_failure=True, required_for_integration=True,
                    expected_returncode=2, signature="INCOMPLETE", passed=False)
        try:
            evidence = json.loads(window_path.read_text(encoding="utf-8"))
            report["startup_window_comparison"] = evidence
            window["metrics"] = {key: evidence[key] for key in (
                "scope", "local_parity", "first_difference", "cases", "known_limits")}
            window["passed"] = (
                window.get("returncode") == 2 and evidence["local_parity"]
                and evidence["status"] == "INCOMPLETE" and not evidence["authenticity_eligible"]
                and not evidence["natural_navigation"] and evidence["first_difference"] is None
                and len(evidence["runs"]) == 2 and all(row["matched"] for row in evidence["runs"])
                and evidence["runs"][0]["sha256"] == evidence["runs"][1]["sha256"]
                and not evidence["provenance"]["stale_inputs"]
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            window["metrics_error"] = str(exc)
        report["steps"].append(window)
        blit_path = ROOT / "artifacts/startup-blit-comparison.json"
        blit_path.unlink(missing_ok=True)
        blits = run_step(
            "owned colour pixels after startup return",
            [sys.executable, "scripts/compare_colour_blits.py", "--report", str(blit_path)],
        )
        blits.update(expected_failure=True, required_for_integration=True,
                     expected_returncode=2, signature="INCOMPLETE", passed=False)
        try:
            evidence = json.loads(blit_path.read_text(encoding="utf-8"))
            report["colour_blit_comparison"] = evidence
            blits["metrics"] = {key: evidence[key] for key in (
                "scope", "local_parity", "first_difference", "cases", "known_limits")}
            blits["passed"] = (
                blits.get("returncode") == 2 and evidence["local_parity"]
                and evidence["status"] == "INCOMPLETE" and not evidence["authenticity_eligible"]
                and not evidence["natural_navigation"] and evidence["first_difference"] is None
                and len(evidence["runs"]) == 2 and all(row["matched"] for row in evidence["runs"])
                and evidence["runs"][0]["sha256"] == evidence["runs"][1]["sha256"]
                and not evidence["provenance"]["stale_inputs"]
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            blits["metrics_error"] = str(exc)
        report["steps"].append(blits)
        # Keep the deliberately failing 0x22A2 probe visible without turning
        # its known incompleteness into a false integration failure.  The
        # expected exit/status signature is itself guarded: if the diagnostic
        # disappears or unexpectedly turns green, the report calls that out.
        diagnostic = run_step(
            "expected-red 0x22A2 diagnostic",
            [str(ROOT / "tests" / "build" / "asm_diff.exe"), "--diagnose-22a2"],
        )
        diagnostic["expected_failure"] = True
        diagnostic["required_for_integration"] = False
        diagnostic["expected_returncode"] = 2
        diagnostic["signature"] = "RESULT: INCOMPLETE"
        diagnostic["passed"] = (
            diagnostic.get("returncode") == 2
            and "RESULT: INCOMPLETE" in diagnostic.get("output", "")
            and "0 total field divergences" in diagnostic.get("output", "")
            and "call-site coverage: 12/12" in diagnostic.get("output", "")
        )
        report["steps"].append(diagnostic)
        pause = run_step(
            "expected-red pause diagnostic",
            [str(ROOT / "tests" / "build" / "asm_diff.exe"), "--diagnose-pause"],
        )
        pause.update(expected_failure=True, required_for_integration=False,
                     expected_returncode=2, signature="RESULT: INCOMPLETE")
        pause["passed"] = (
            pause.get("returncode") == 2
            and "pause local contract: 272 scenarios, 0 failures" in pause.get("output", "")
            and "RESULT: INCOMPLETE" in pause.get("output", "")
        )
        report["steps"].append(pause)
        for scenario,folder,label,capture,scope,ticks in (
            ("tests/scenarios/secondary_idle_move_fire.json","gate-secondary",
             "expected-red persistent secondary replay","direct_mac_keymap","secondary_tick",13),
            ("tests/scenarios/secondary_scancode_idle_move_fire.json","gate-scancode",
             "expected-red persistent scancode replay","sdl_scancode_fixture","secondary_tick",13),
            ("tests/scenarios/spawn_pool_scancode_idle_move_fire.json","gate-spawn-pool",
             "expected-red persistent spawn-pool replay","sdl_scancode_fixture","spawn_pool_and_secondary_tick",21),
            ("tests/scenarios/projectile_tape_scancode_idle_move_fire.json","gate-projectile-tape",
             "expected-red persistent projectile-tape replay","sdl_scancode_fixture","spawn_pool_secondary_and_projectile_tick",21),
        ):
            replay_dir = ROOT / "artifacts/replay" / folder
            replay_report = replay_dir / "report.json"
            replay_report.unlink(missing_ok=True)
            replay = run_step(
                label,
                [sys.executable, "scripts/replay_scenario.py",
                 scenario, "--output", str(replay_dir)],
            )
            replay.update(expected_failure=True, required_for_integration=False,
                          expected_returncode=2, signature="RESULT: INCOMPLETE", passed=False)
            try:
                evidence = json.loads(replay_report.read_text(encoding="utf-8"))
                runs = evidence["runs"]
                replay["metrics"] = {"local_parity": evidence["local_parity"],
                    "scope": evidence["scope"], "natural_navigation": evidence["natural_navigation"],
                    "keyboard_capture": evidence["keyboard_capture"],
                    "authenticity_eligible": evidence["authenticity_eligible"], "runs": runs,
                    "first_difference": evidence["first_difference"]}
                replay["passed"] = (
                    replay.get("returncode") == 2 and "RESULT: INCOMPLETE" in replay.get("output", "")
                    and evidence["local_parity"] and evidence["scope"] == scope
                    and evidence["keyboard_capture"] == capture
                    and not evidence["authenticity_eligible"] and not evidence["natural_navigation"]
                    and len(runs) == 2 and all(row["matched"] and row["ticks"] == ticks for row in runs)
                    and runs[0]["sha256"] == runs[1]["sha256"]
                )
            except (OSError, ValueError, KeyError, TypeError) as exc:
                replay["metrics_error"] = str(exc)
            report["steps"].append(replay)

    else:
        report["steps"].append({"label": "asm differential suite", "skipped": True})

    # The harness-backed unit tests must execute the freshly linked harness.
    # Building it after these tests silently compares the previous translation.
    add_step(
        "repository unit tests",
        [sys.executable, "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py"],
    )

    if not args.skip_capture:
        capture_dir = ROOT / "artifacts" / "screenshots"
        startup_dump = ROOT / "artifacts" / "a5_startup_native.bin"
        # A stale dump is worse than a missing dump: it could make a failed
        # evidence run look like a successful startup check.
        startup_dump.unlink(missing_ok=True)
        # Import after the static checks so this script remains usable from a
        # source-only checkout that has no built executable yet.
        from scripts.game_runner import resolve_binary, run_game

        binary = resolve_binary()
        if binary is None:
            report["steps"].append({
                "label": "capture binary resolution",
                "passed": False,
                "output": "OperationIntercept executable not found",
            })
        else:
            for index, state in enumerate(args.states):
                target = capture_dir / f"authenticity_gate_{state}.bmp"
                captured = run_game(
                    state,
                    capture_dir,
                    screenshot_path=target,
                    binary_path=binary,
                    extra_flags=(
                        ["--dump-a5", str(startup_dump)] if index == 0 else None
                    ),
                )
                entry = {"state": state, "path": str(target), "passed": bool(captured)}
                sidecar = Path(f"{target}.json")
                if sidecar.is_file():
                    try:
                        entry["manifest"] = json.loads(sidecar.read_text(encoding="utf-8"))
                    except json.JSONDecodeError:
                        entry["manifest_error"] = "invalid JSON sidecar"
                        entry["passed"] = False
                else:
                    entry["manifest_error"] = "capture sidecar missing"
                    entry["passed"] = False
                report["captures"].append(entry)
                if entry.get("passed"):
                    # Legacy references are deliberately diagnostic, but their
                    # native-size comparison is still useful evidence. Keep a
                    # non-zero visual diff out of the integration gate while
                    # retaining its machine-readable metrics.
                    visual = run_step(
                        f"visual diagnostic: {state}",
                        [
                            sys.executable, "scripts/verify.py",
                            "--state", state,
                            "--capture", str(target),
                            "--allow-diagnostic-reference", "--json",
                        ],
                    )
                    visual["required_for_integration"] = False
                    try:
                        visual["metrics"] = json.loads(visual.get("stdout", ""))
                    except json.JSONDecodeError:
                        visual["metrics_error"] = "verifier did not emit JSON"
                    report["visual_diagnostics"].append(visual)
            startup_entry = {
                "label": "native A5 startup image",
                "path": str(startup_dump),
                "expected_size_bytes": A5_STARTUP_SIZE,
                "expected_sha256": A5_STARTUP_SHA256,
                "passed": False,
            }
            if startup_dump.is_file():
                startup_entry["size_bytes"] = startup_dump.stat().st_size
                startup_entry["sha256"] = sha256_file(startup_dump)
                startup_entry["passed"] = (
                    startup_entry["size_bytes"] == A5_STARTUP_SIZE
                    and startup_entry["sha256"] == A5_STARTUP_SHA256
                )
            else:
                startup_entry["error"] = "native executable did not write a dump"
            report["steps"].append(startup_entry)
    else:
        report["steps"].append({"label": "fresh captures", "skipped": True})

    executed = [step for step in report["steps"] if not step.get("skipped")]
    report["integration_passed"] = (
        all(step.get("passed", False) for step in executed)
        and bool(report["captures"])
        and all(capture.get("passed", False) for capture in report["captures"])
    )
    by_label = {step["label"]: step for step in report["steps"]}
    report["evidence_chain"] = {
        "citation": {"audit_passed": by_label["strict source markers"]["passed"],
                     "metrics": coverage, "release_evidence": False},
        "function_diff": {"selected_suite_passed": by_label["asm differential suite"].get("passed", False),
                          "startup_local_parity": bool(report["startup_comparison"] and
                                                       report["startup_comparison"]["local_parity"]),
                          "startup_original_resource_parity": bool(report["startup_resource_comparison"] and
                              report["startup_resource_comparison"]["local_parity"]),
                          "startup_palette_public_field_parity": bool(report["startup_palette_comparison"] and
                              report["startup_palette_comparison"]["local_parity"]),
                          "startup_port_public_field_parity": bool(report["startup_port_comparison"] and
                              report["startup_port_comparison"]["local_parity"]),
                          "startup_sane_numeric_parity": bool(report["startup_sane_comparison"] and
                              report["startup_sane_comparison"]["local_parity"]),
                          "startup_window_public_ownership_parity": bool(report["startup_window_comparison"] and
                              report["startup_window_comparison"]["local_parity"]),
                          "complete_release_coverage": False},
        "render": {"diagnostic_captures": len(report["captures"]),
                   "bounded_colour_blit_pixel_parity": bool(report["colour_blit_comparison"] and
                       report["colour_blit_comparison"]["local_parity"]),
                   "bounded_startup_solid_paint_model_parity": bool(report["startup_port_comparison"] and
                       report["startup_port_comparison"]["local_parity"]),
                   "natural_draw_pixel_parity": False},
        "end_to_end": {"natural_boot_title_new_game_ship_gameplay": False},
        "sound_timing": {"live_delivery_and_virtual_tick_parity": False},
        "persistence": {"byte_exact_disk_and_restart_parity": False},
    }

    report_path = args.report if args.report.is_absolute() else ROOT / args.report
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({
        "report": str(report_path),
        "integration_passed": report["integration_passed"],
        "authenticity_eligible": report["authenticity_eligible"],
        "captures": [capture["state"] for capture in report["captures"]],
    }, indent=2))
    return 0 if report["integration_passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
