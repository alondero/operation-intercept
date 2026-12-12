#!/usr/bin/env python3
"""Project progress dashboard for the Operation Intercept decompilation.

Aggregates the project's health metrics into one report and records a
snapshot per commit so progress (or a stall) is visible over time:

  - per-segment / overall source-citation coverage (scripts/asm_coverage.py)
  - asm-diff harness configuration: enabled call sites and distinct drive functions
  - stub_audit findings (stubs masquerading as translations)
  - strict-freeze missing-marker count
  - trend over recorded snapshots + a stall warning

Usage:
  python scripts/progress.py            # full report, records a snapshot
  python scripts/progress.py --no-record
  python scripts/progress.py --json     # machine-readable current snapshot

Design notes (2026-07-09 review):
- Sub-scripts that already support --json are consumed via JSON, not regex
  scraping. stub_audit has no --json; we parse its final summary line, and
  a parse failure is recorded (high=None) instead of crashing.
- A snapshot is only RECORDED if every required metric parsed cleanly. A
  partial snapshot (overall_pct=null) is never written to history — that
  prevents one flaky run from poisoning subsequent reads.
- History dedupe is (head, working-tree-clean). A dirty tree gets a fresh
  'uncommitted:{sha}' key so exploratory runs don't overwrite the last
  committed snapshot. wrap-up should commit before re-running.
- 'live_drives' is retained as a historical key. It is the static count of
  distinct enabled drive_* function names after subtracting drives whose
  bodies print SKIPPED; it is not a harness run or a pass result. Repeated
  call sites are reported separately as 'enabled_drive_calls'.
"""

import argparse
import json
import math
import re
import subprocess
import sys
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HISTORY = ROOT / "artifacts" / "progress_history.jsonl"

STALL_WINDOW = 3
STALL_THRESHOLD_PP = 0.3

COVERAGE_COUNT_KEYS = (
    "total_instructions",
    "covered_instructions",
    "asm_backed_instructions",
    "platform_adapt_instructions",
    "overlap_instructions",
    "platform_adapt_only_instructions",
)
COVERAGE_PCT_KEYS = (
    "pct",
    "asm_backed_pct",
    "platform_adapt_pct",
    "overlap_pct",
    "platform_adapt_only_pct",
)
COVERAGE_PCT_TO_COUNT = {
    "pct": "covered_instructions",
    "asm_backed_pct": "asm_backed_instructions",
    "platform_adapt_pct": "platform_adapt_instructions",
    "overlap_pct": "overlap_instructions",
    "platform_adapt_only_pct": "platform_adapt_only_instructions",
}


def run(script_args):
    proc = subprocess.run(
        [sys.executable, *script_args], cwd=ROOT, capture_output=True, text=True,
    )
    return proc.returncode, proc.stdout, proc.stderr


def git(*args):
    proc = subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True)
    return proc.stdout.strip()


def git_tree_is_clean():
    return not subprocess.run(
        ["git", "status", "--porcelain"], cwd=ROOT, capture_output=True, text=True,
    ).stdout.strip()


def _parse_coverage_row(row):
    """Normalize and sanity-check one asm_coverage.py JSON metric row."""
    parsed = {key: int(row[key]) for key in COVERAGE_COUNT_KEYS}
    parsed.update({key: round(float(row[key]), 2) for key in COVERAGE_PCT_KEYS})

    total = parsed["total_instructions"]
    if total < 0 or any(
            not 0 <= parsed[key] <= total for key in COVERAGE_COUNT_KEYS[1:]):
        raise ValueError("coverage instruction count is outside its segment total")
    if (parsed["platform_adapt_instructions"] !=
            parsed["overlap_instructions"] +
            parsed["platform_adapt_only_instructions"]):
        raise ValueError("PLATFORM-ADAPT partition is inconsistent")
    if (parsed["covered_instructions"] !=
            parsed["asm_backed_instructions"] +
            parsed["platform_adapt_only_instructions"]):
        raise ValueError("citation union is inconsistent")
    for pct_key, count_key in COVERAGE_PCT_TO_COUNT.items():
        actual_pct = parsed[pct_key]
        expected_pct = round(
            parsed[count_key] / total * 100 if total else 0.0, 2)
        if not math.isfinite(actual_pct) or abs(actual_pct - expected_pct) > 0.01:
            raise ValueError(f"{pct_key} does not match {count_key}")

    # Preserve the private aliases used by the original pretty-printer. The
    # public JSON names above match asm_coverage.py exactly.
    parsed["covered"] = parsed["covered_instructions"]
    parsed["total"] = parsed["total_instructions"]
    return parsed


def collect_coverage():
    """Returns (per_seg dict, overall dict, ok bool). ok=False on parse failure."""
    rc, out, err = run(["scripts/asm_coverage.py", "--json"])
    if rc != 0 or not out.strip():
        return {}, None, False
    try:
        data = json.loads(out)
    except json.JSONDecodeError:
        return {}, None, False
    per_seg, overall = {}, None
    try:
        for row in data.get("per_segment", []):
            per_seg[f"CODE_{int(row['seg'])}"] = _parse_coverage_row(row)
        o = data.get("overall")
        if o:
            overall = _parse_coverage_row(o)
    except (KeyError, TypeError, ValueError):
        return {}, None, False
    if not per_seg or not overall:
        return {}, None, False
    if any(
            sum(row[key] for row in per_seg.values()) != overall[key]
            for key in COVERAGE_COUNT_KEYS):
        return {}, None, False
    return per_seg, overall, True


def collect_harness(asm_diff_path: Path):
    """Returns a harness dict.

    Uses a regex that classifies every harness invocation rather than
    counting uncommented 'bad += drive_*(' lines — the latter silently
    inflated the count with SKIPPED and infrastructure drives.
    """
    if not asm_diff_path.exists():
        return {"live_drives": 0, "enabled_drive_calls": 0,
                "commented_out": [], "skipped_runtime": [],
                "fuzz_25e0_trials": None}
    src = asm_diff_path.read_text(encoding="utf-8", errors="replace")
    live, commented = [], []
    for line in src.splitlines():
        m = re.match(r"\s*(//\s*)?bad \+= (drive_\w+)\(", line)
        if not m:
            continue
        (commented if m.group(1) else live).append(m.group(2))
    # Runtime-SKIPPED = a drive function whose body calls printf("=== <x>: SKIPPED").
    # Strip the "drive_"/"func_" prefix from the printed name so the subtraction
    # matches the live list by suffix (jt077, jt001, ...).
    def _strip_prefix(s):
        for p in ("drive_", "func_"):
            if s.startswith(p):
                return s[len(p):]
        return s
    raw_skipped = set(re.findall(r'printf\("=== (\w+): SKIPPED', src))
    skipped = sorted({_strip_prefix(s) for s in raw_skipped})
    # The 25E0 fuzz loop is gated by a local `trials = N` declaration.
    m = re.search(r"int\s+trials\s*=\s*(\d+)\s*,\s*fail\s*=\s*0\s*,\s*swap_fail", src)
    fuzz_25e0_trials = int(m.group(1)) if m else None
    # Keep invocation count distinct from unique function count. Three drive
    # functions are intentionally called more than once with different modes.
    live_effective_calls = [
        name for name in live if _strip_prefix(name) not in set(skipped)
    ]
    live_effective_functions = sorted({
        _strip_prefix(name) for name in live_effective_calls
    })
    return {
        "live_drives": len(live_effective_functions),
        "enabled_drive_calls": len(live_effective_calls),
        "commented_out": sorted(set(commented)),
        "skipped_runtime": skipped,
        "fuzz_25e0_trials": fuzz_25e0_trials,
    }


def collect_stub_audit():
    """Parse stub_audit's final summary line; high=None on parse failure."""
    rc, out, err = run(["scripts/stub_audit.py"])
    text = (out or "") + (err or "")
    m = re.search(r"(\d+)\s+findings?\s*\((\d+)\s+HIGH\)", text)
    if m:
        return {"high": int(m.group(2))}
    return {"high": None}


def collect_strict_freeze():
    rc, out, err = run(["scripts/check_asm_src.py", "--new-only", "--strict", "--json"])
    if rc != 0 or not out.strip():
        return {"missing": None}
    try:
        data = json.loads(out)
    except json.JSONDecodeError:
        return {"missing": None}
    return {"missing": data.get("missing")}


def collect_lifted():
    """Machine-lifted path: differential result and host-trap frontier.

    Reads the last scripts/lift_diff.py report and counts the A-traps
    implemented in src/lifted/lifted_host.cpp. Never fails the dashboard.
    """
    out = {"report": None, "host_traps": None, "host_traps_total": None}
    try:
        report = json.loads((ROOT / "artifacts" / "lift-diff-report.json").read_text())
        modes = report.get("modes", {})
        rows = modes.get("lean") or next(iter(modes.values()))
        strict = modes.get("strict", rows)
        out["report"] = {
            "trials": report.get("trials"),
            "functions": len(rows),
            "agreeing": sum(1 for k, v in rows.items() if not v["fail"] and not strict.get(k, v)["fail"]),
            "instructions": sum(v["insns"] for v in rows.values()),
            "exercised": sum(v["covered"] for v in rows.values() if not v["fail"]),
        }
    except Exception:
        pass
    try:
        host = (ROOT / "src" / "lifted" / "lifted_host.cpp").read_text()
        table = host.split("const TrapEntry kTraps[] = {", 1)[1].split("};", 1)[0]
        out["host_traps"] = len(set(re.findall(r"\{0x([0-9A-Fa-f]{4}),", table)))
        sys.path.insert(0, str(ROOT / "scripts"))
        import lift68k
        prog = lift68k.Program()
        out["host_traps_total"] = len({ins["word"] for (_l, ins, _w) in prog.sweep.values()
                                       if ins and ins["op"] == "trap" and (ins["word"] & 0xF000) == 0xA000})
    except Exception:
        pass
    return out


def load_history():
    if not HISTORY.exists():
        return []
    entries = []
    for line in HISTORY.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line:
            try:
                entries.append(json.loads(line))
            except json.JSONDecodeError:
                # Skip poisoned rows rather than crashing — keeps the dashboard
                # usable when a legacy hand-edited row is malformed.
                continue
    return entries


def record(snapshot, history):
    """Append (or replace on same key) the snapshot. Never overwrite a
    committed (clean-tree) row with a dirty-tree row — that loses the
    ground-truth metric for that commit."""
    key = snapshot["key"]
    keys = [entry.get("key") for entry in history if entry.get("key") is not None]
    clean_append = key not in keys
    HISTORY.parent.mkdir(parents=True, exist_ok=True)

    # Common case: a new snapshot. Append bytes so existing mixed line-ending
    # history is preserved exactly; rewriting the JSONL on Windows otherwise
    # converts every line to CRLF and makes git diff --check fail.
    if clean_append:
        raw = HISTORY.read_bytes() if HISTORY.exists() else b""
        separator = b"" if not raw or raw.endswith((b"\n", b"\r")) else b"\n"
        HISTORY.write_bytes(
            raw + separator + (json.dumps(snapshot) + "\n").encode("utf-8")
        )
        return [*history, snapshot]

    # Replacement/dedupe case: collapse legacy duplicate rows while retaining
    # the most recent value for each key. Entries without a key remain untouched.
    input_history = list(history)
    deduped = []
    keyed_index = {}
    for entry in history:
        entry_key = entry.get("key")
        if entry_key is None:
            deduped.append(entry)
        elif entry_key in keyed_index:
            deduped[keyed_index[entry_key]] = entry
        else:
            keyed_index[entry_key] = len(deduped)
            deduped.append(entry)
    if key in keyed_index:
        deduped[keyed_index[key]] = snapshot
    else:
        deduped.append(snapshot)
    history = deduped

    # When the file still matches the parsed history row-for-row, rewrite only
    # rows whose logical value changed. Unaffected rows keep their original
    # bytes and line endings. This matters for repeated dirty-tree snapshots:
    # replacing uncommitted:<sha> must not normalize the whole mixed-ending
    # history file on Windows.
    if HISTORY.exists():
        raw_lines = HISTORY.read_bytes().splitlines(keepends=True)
        parsed_lines = []
        exact_rows = len(raw_lines) == len(input_history)
        if exact_rows:
            for raw_line, input_entry in zip(raw_lines, input_history):
                try:
                    parsed = json.loads(raw_line.strip().decode("utf-8"))
                except (UnicodeDecodeError, json.JSONDecodeError):
                    exact_rows = False
                    break
                if parsed != input_entry:
                    exact_rows = False
                    break
                parsed_lines.append(parsed)
        if exact_rows:
            canonical_by_key = {
                entry.get("key"): entry
                for entry in history
                if entry.get("key") is not None
            }
            written_keys = set()
            output = []
            for raw_line, parsed in zip(raw_lines, parsed_lines):
                entry_key = parsed.get("key")
                if entry_key is None:
                    output.append(raw_line)
                    continue
                if entry_key in written_keys:
                    continue
                written_keys.add(entry_key)
                canonical = canonical_by_key[entry_key]
                if canonical == parsed:
                    output.append(raw_line)
                else:
                    output.append((json.dumps(canonical) + "\n").encode("utf-8"))
            HISTORY.write_bytes(b"".join(output))
            return history

    with HISTORY.open("w", encoding="utf-8", newline="\n") as f:
        for e in history:
            f.write(json.dumps(e) + "\n")
    return history


def _public_coverage_metrics(row):
    """Return coverage fields suitable for snapshots (without private aliases)."""
    return {key: row[key] for key in (*COVERAGE_COUNT_KEYS, *COVERAGE_PCT_KEYS)}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--json", action="store_true", help="print current snapshot as JSON")
    ap.add_argument("--no-record", action="store_true", help="don't append to history")
    args = ap.parse_args()

    per_seg, overall, cov_ok = collect_coverage()
    harness = collect_harness(ROOT / "tests" / "asm_diff.cpp")
    stub = collect_stub_audit()
    freeze = collect_strict_freeze()

    head = git("rev-parse", "--short", "HEAD") or "no-commits"
    branch = git("rev-parse", "--abbrev-ref", "HEAD") or "unknown"
    clean = git_tree_is_clean()
    # Dirty tree → key off an 'uncommitted' bucket so re-runs don't smash
    # the previous committed snapshot's row.
    key = head if clean else f"uncommitted:{head}"

    snapshot = {
        "date": date.today().isoformat(),
        "head": head,
        "branch": branch,
        "key": key,
        "clean_tree": clean,
        # Historical union keys retained unchanged. They describe source
        # citation/trace coverage, not executed or behaviorally verified code.
        "overall_pct": overall["pct"] if overall else None,
        "per_seg": {k: v["pct"] for k, v in per_seg.items()},
        # Truthful breakdown of the union by marker class.
        "total_instructions": overall["total_instructions"] if overall else None,
        "covered_instructions": overall["covered_instructions"] if overall else None,
        "asm_backed_instructions": (
            overall["asm_backed_instructions"] if overall else None),
        "asm_backed_pct": overall["asm_backed_pct"] if overall else None,
        "platform_adapt_instructions": (
            overall["platform_adapt_instructions"] if overall else None),
        "platform_adapt_pct": overall["platform_adapt_pct"] if overall else None,
        "overlap_instructions": overall["overlap_instructions"] if overall else None,
        "overlap_pct": overall["overlap_pct"] if overall else None,
        "platform_adapt_only_instructions": (
            overall["platform_adapt_only_instructions"] if overall else None),
        "platform_adapt_only_pct": (
            overall["platform_adapt_only_pct"] if overall else None),
        "coverage_by_segment": {
            name: _public_coverage_metrics(metrics)
            for name, metrics in per_seg.items()
        },
        "live_drives": harness["live_drives"],
        "enabled_drive_calls": harness["enabled_drive_calls"],
        "disabled_drives": len(harness["commented_out"]),
        "stub_findings_high": stub["high"],
        "strict_freeze_missing": freeze["missing"],
    }

    # Hard gate: never write a partial snapshot to history.
    required = (snapshot["overall_pct"], snapshot["stub_findings_high"],
                snapshot["strict_freeze_missing"])
    snapshot_ok = all(v is not None for v in required) and cov_ok

    if args.json:
        print(json.dumps({**snapshot, "harness": harness, "snapshot_ok": snapshot_ok}, indent=2))
        return 0 if snapshot_ok else 1

    history = load_history()
    record_msg = ""
    if snapshot_ok and not args.no_record:
        history = record(snapshot, history)
        record_msg = " (recorded)" if not args.no_record else ""
    elif not snapshot_ok:
        record_msg = " (NOT recorded — sub-script parse failed; metrics shown may be partial)"

    print("=" * 62)
    print(f"Operation Intercept — progress  ({snapshot['date']}, {snapshot['branch']}@{head}"
          f"{', dirty tree' if not clean else ''}){record_msg}")
    print("=" * 62)

    print("\nASM source citation/trace coverage (not behavioral verification):")
    if not per_seg:
        print("  (asm_coverage.py did not parse — see run output)")
    for name in sorted(per_seg):
        v = per_seg[name]
        print(f"  {name:8s} cited {v['covered_instructions']:5d}/"
              f"{v['total_instructions']:<5d} ({v['pct']:6.2f}%)  "
              f"ASM-backed {v['asm_backed_instructions']:5d} "
              f"({v['asm_backed_pct']:6.2f}%)  "
              f"ADAPT-only {v['platform_adapt_only_instructions']:5d} "
              f"({v['platform_adapt_only_pct']:6.2f}%)")
    if overall:
        print(f"  {'OVERALL':8s} cited {overall['covered_instructions']:5d}/"
              f"{overall['total_instructions']:<5d} ({overall['pct']:6.2f}%)  "
              f"ASM-backed {overall['asm_backed_instructions']:5d} "
              f"({overall['asm_backed_pct']:6.2f}%)  "
              f"ADAPT-only {overall['platform_adapt_only_instructions']:5d} "
              f"({overall['platform_adapt_only_pct']:6.2f}%)")
        print("  Cited = ASM-backed union PLATFORM-ADAPT. ADAPT-only ranges have no "
              "ASM-backed citation.")
        print("  Citation coverage does not establish gameplay, UI, timing, or "
              "rendering authenticity.")

    print("\nAsm-diff harness configuration (static; not a pass result):")
    print(f"  enabled call sites   : {harness['enabled_drive_calls']}"
          + (" (= calls to drive_* in main minus runtime-SKIPPED)"
             if harness['enabled_drive_calls'] else ""))
    print(f"  distinct drive funcs : {harness['live_drives']}")
    if harness["commented_out"]:
        print(f"  commented-out drives : {', '.join(harness['commented_out'])}")
    if harness["skipped_runtime"]:
        print(f"  runtime-SKIPPED      : {', '.join(harness['skipped_runtime'])}")
    if harness["fuzz_25e0_trials"] is not None:
        state = "ENABLED" if harness["fuzz_25e0_trials"] > 0 else "disabled"
        print(f"  drive_25E0 fuzz      : {state} (trials = {harness['fuzz_25e0_trials']})")

    print("\nGates:")
    print(f"  stub_audit HIGH findings   : {stub['high']}")
    print(f"  strict-freeze missing      : {freeze['missing']}")

    lifted = collect_lifted()
    print("\nMachine-lifted path (docs/lifted-recompilation.md):")
    if lifted["report"]:
        r = lifted["report"]
        print(f"  lifted functions agreeing with the original : {r['agreeing']}/{r['functions']}"
              f"  (last lift_diff run, {r['trials']} trials)")
        print(f"  instructions exercised and agreeing         : {r['exercised']}/{r['instructions']}"
              f" ({100.0 * r['exercised'] / max(r['instructions'], 1):.1f}%)")
    else:
        print("  no report yet: run  python scripts/lift_diff.py")
    if lifted["host_traps"] is not None and lifted["host_traps_total"]:
        print(f"  host A-traps implemented                    : {lifted['host_traps']}/{lifted['host_traps_total']}"
              "  (next one: python scripts/lifted_run.py)")

    if history:
        print("\nTrend (last 10 snapshots):")
        for e in history[-10:]:
            drives = f"  drives={e.get('live_drives')}" if e.get('live_drives') is not None else ""
            tree = " (dirty)" if not e.get("clean_tree", True) else ""
            pct = e.get("overall_pct")
            pct_s = f"{pct:6.2f}%" if isinstance(pct, (int, float)) else "   N/A"
            print(f"  {e['date']}  {e.get('head', '?'):9s} cited={pct_s}{drives}{tree}")

        # Once source citation trace is complete, a flat 100% is expected and
        # is not a progress stall. Show the independent harness-drive axis
        # without claiming that enabled drives passed.
        flat = [e for e in history[-STALL_WINDOW:] if isinstance(e.get("overall_pct"), (int, float))]
        citation_trace_complete = bool(
            overall and overall["total_instructions"] > 0 and
            overall["covered_instructions"] == overall["total_instructions"])
        if citation_trace_complete:
            drive_samples = [
                e.get("live_drives") for e in history[-STALL_WINDOW:]
                if isinstance(e.get("live_drives"), int)
            ]
            print("\n  Citation trace complete (100.00%); this is not a behavioral-"
                  "verification result.")
            if len(drive_samples) >= 2:
                drive_delta = drive_samples[-1] - drive_samples[0]
                print(f"  Distinct asm-diff drive functions moved {drive_delta:+d} over the "
                      f"last {len(drive_samples)} snapshots "
                      f"({drive_samples[0]} -> {drive_samples[-1]}).")
            else:
                print(f"  Distinct asm-diff drive functions: {harness['live_drives']} "
                      "(static configuration count).")
            print("  Remaining progress must be judged through passing comparisons, "
                  "UI/gameplay captures, timing, and platform-adaptation review.")
        elif len(flat) == STALL_WINDOW:
            delta = flat[-1]["overall_pct"] - flat[0]["overall_pct"]
            if abs(delta) < STALL_THRESHOLD_PP:
                print(f"\n  *** CITATION-TRACE STALL: citations moved only {delta:+.2f}pp over the "
                      f"last {STALL_WINDOW} snapshots. ***")
                print("  Likely cause: repeated harness-infrastructure or comparator work")
                print("  instead of new translation/coverage. Apply the plan-session skill's")
                print("  rabbit-hole rules: park the current investigation (write a memory")
                print("  file with a re-entry checklist) and pick a frontier item that moves")
                print("  coverage or the live-drive count this session.")
                # NOTE: the warning is INFORMATIONAL, not a hard gate. The plan-session")
                # skill forbids *continuing the previous session's investigation*, but")
                # it does not block handoff-listed priorities whose re-entry criteria")
                # are already met (see nextsessionprompt.md).

    if not snapshot_ok:
        print("\n  Snapshot NOT recorded — one or more sub-scripts failed to parse.")
        print("  Fix the upstream issue (or re-run with --no-record) before continuing.")
        return 1

    print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
