#!/usr/bin/env python3
"""
test_automation.py — Run full automation pipeline for all states.

Usage:
  python3 scripts/test_automation.py
  python3 scripts/test_automation.py --state gameplay
  python3 scripts/test_automation.py --verbose --json

Exit codes:
  0 = all passed
  1 = one or more failed
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).parent.parent.resolve()
SCRIPTS_DIR = PROJECT_ROOT / "scripts"
ARTIFACTS_DIR = PROJECT_ROOT / "artifacts"

ALL_STATES = ["title", "gameplay", "shipselection", "highscores"]


def run_command(cmd, description):
    """Run a command, return (success, output)."""
    print(f"\n{'='*60}")
    print(f"{description}")
    print(f"{'='*60}")
    result = subprocess.run(cmd, capture_output=True, text=True, cwd=PROJECT_ROOT)
    print(result.stdout)
    if result.stderr:
        print(result.stderr, file=sys.stderr)
    return result.returncode == 0


def main():
    parser = argparse.ArgumentParser(description="Run full automation test suite")
    parser.add_argument("--state", choices=ALL_STATES,
                        help="Run only this state (default: all)")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--json", action="store_true",
                        help="Output JSON results for CI")

    args = parser.parse_args()
    states = [args.state] if args.state else ALL_STATES

    results = {}

    for state in states:
        print(f"\n\n{'#'*60}")
        print(f"# State: {state}")
        print(f"{'#'*60}")

        # Step 1: Capture screenshot
        capture_cmd = [
            "python3", str(SCRIPTS_DIR / "game_runner.py"),
            "--state", state,
            "--output", str(ARTIFACTS_DIR / "screenshots"),
        ]
        if args.verbose:
            capture_cmd.append("--verbose")

        ok_capture = run_command(capture_cmd, f"Capturing {state}")

        # Step 2: Verify screenshot
        verify_cmd = [
            "python3", str(SCRIPTS_DIR / "verify.py"),
            "--state", state,
        ]
        if args.verbose:
            verify_cmd.append("--verbose")
        if args.json:
            verify_cmd.append("--json")

        ok_verify = run_command(verify_cmd, f"Verifying {state}")

        results[state] = {
            "capture_ok": ok_capture,
            "verify_ok": ok_verify,
        }

    # Summary
    print(f"\n\n{'='*60}")
    print("SUMMARY")
    print(f"{'='*60}")
    all_passed = True
    for state, result in results.items():
        status = "✅ PASS" if result["capture_ok"] and result["verify_ok"] else "❌ FAIL"
        print(f"  {state}: capture={'✅' if result['capture_ok'] else '❌'}, verify={'✅' if result['verify_ok'] else '❌'}")
        if not (result["capture_ok"] and result["verify_ok"]):
            all_passed = False

    if args.json:
        output = {
            "all_passed": all_passed,
            "results": results,
        }
        print(json.dumps(output, indent=2))

    if all_passed:
        print("\n✅ All states passed!")
        sys.exit(0)
    else:
        print("\n❌ One or more states failed!")
        sys.exit(1)


if __name__ == "__main__":
    main()