#!/usr/bin/env python3
"""
check_asm_src.py — Enforce ASM-SRC traceability on translated functions.

Every function in src/seg{1,2,4,5,7,8}.cpp must carry one of:

  // ASM-SRC: CODE_X.asm:NNN-MMM
      Canonical citation for a faithful translation. Points to the line range
      in disassembly/annotated/CODE_X.asm the C++ was translated from.

  // PLATFORM-ADAPT: <category> -- <one-line reason>
      Code that has no direct ASM source because it bridges to SDL2 / Pomme /
      Win32 / the modern build. Examples: keyboard mapping, audio mixer setup,
      texture upload. Must be obvious from context why ASM cannot exist.

  // FABRICATION: F-NN
      A known fabrication tracked in docs/falsification-catalog.md. The F-NN
      must reference a live catalog entry. New fabrications are NOT allowed
      under the strict-freeze rule -- this marker exists only so the
      existing catalog entries can compile while we work them off.

  // STUB
      A function that intentionally does nothing yet. Body must be empty or
      a single TODO. Used for forward declarations and unimplemented JT slots.

Legacy fallback (accepted, but warned):
  // ASM 0xNNNN-0xNNNN or // ASM offset 0xNNNN
      Older inline citation style used in seg4.cpp wave dispatch. Counts as
      a citation if found anywhere in the 50 lines above the function.

Usage
-----
  python3 scripts/check_asm_src.py                  # report all functions
  python3 scripts/check_asm_src.py --strict         # exit 1 on any missing
  python3 scripts/check_asm_src.py --new-only       # only flag functions
                                                    # added after baseline
  python3 scripts/check_asm_src.py --json           # machine-readable
  python3 scripts/check_asm_src.py --baseline       # snapshot current state
                                                    # as the legacy baseline

Strict mode is what CI should run once we have a baseline of accepted
legacy functions. Until then, use the default report to see where we stand.
"""

import argparse
import json
import re
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).parent.parent.resolve()
SRC_DIR = PROJECT_ROOT / "src"
ARTIFACTS_DIR = PROJECT_ROOT / "artifacts"
BASELINE_FILE = ARTIFACTS_DIR / "asm_src_baseline.json"

# Files we enforce on. Platform layer files (mac_compat, main, texture_manager)
# are excluded because they are PLATFORM-ADAPT by nature -- enforcing line by
# line would just add ceremony.
ENFORCED_FILES = [
    "seg1.cpp", "seg2.cpp", "seg4.cpp", "seg5.cpp", "seg7.cpp", "seg8.cpp",
    "added_mechanics.cpp",
]

# How many lines above a function definition to scan for a marker.
LOOKBACK = 60

# Function-definition pattern. We deliberately match permissively: the goal
# is to find every C++ function in segment files. False positives (e.g. a
# struct method) are fine -- they would just demand a citation too.
FUNC_DEF_RE = re.compile(
    r"^(?:static\s+|inline\s+)*"
    r"(?:void|int8_t|int16_t|int32_t|int64_t|uint8_t|uint16_t|uint32_t|uint64_t|"
    r"bool|char|int|long|short|float|double|size_t|intptr_t|Handle|RgnHandle|"
    r"WindowPtr|DialogPtr|GrafPtr|Ptr|OSErr|OSType|Boolean|SInt\d*|UInt\d*)"
    r"\s+"
    r"([A-Za-z_][A-Za-z0-9_:]*)\s*"
    r"\([^;]*\)\s*"
    r"\{?\s*$"
)

# Marker patterns. Each returns the kind and a brief "what was matched".
MARKERS = [
    ("ASM-SRC",       re.compile(r"//\s*ASM-SRC\s*:\s*CODE_\d+\.asm:")),
    ("PLATFORM-ADAPT",re.compile(r"//\s*PLATFORM-ADAPT\s*:")),
    ("FABRICATION",   re.compile(r"//\s*FABRICATION\s*:\s*F-\d+")),
    ("STUB",          re.compile(r"//\s*STUB\b")),
    ("LEGACY-ASM",    re.compile(r"//\s*ASM\s+(?:offset\s+)?0x[0-9A-Fa-f]")),
]


def find_functions(path: Path):
    """Yield (lineno, fn_name, marker_kind_or_none) for each function in file."""
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    for i, line in enumerate(lines):
        # Skip lines inside obvious noise: declarations ending in ;, comments
        stripped = line.strip()
        if stripped.startswith("//") or stripped.startswith("*"):
            continue
        if stripped.endswith(";"):
            continue
        m = FUNC_DEF_RE.match(line)
        if not m:
            continue
        # Heuristic: skip if the next non-blank line is a single semicolon
        # (i.e. a declaration that just happened to wrap)
        j = i + 1
        while j < len(lines) and not lines[j].strip():
            j += 1
        if j < len(lines) and lines[j].strip() == ";":
            continue

        fn_name = m.group(1)
        marker = find_marker(lines, i)
        yield (i + 1, fn_name, marker)


def find_marker(lines, fn_lineno):
    """Look back LOOKBACK lines from fn_lineno for any accepted marker."""
    start = max(0, fn_lineno - LOOKBACK)
    for j in range(fn_lineno - 1, start - 1, -1):
        line = lines[j]
        # Stop scanning if we hit the previous function definition
        if j < fn_lineno - 1 and FUNC_DEF_RE.match(line):
            break
        for kind, regex in MARKERS:
            if regex.search(line):
                return kind
    return None


def scan_all():
    results = {}
    for fname in ENFORCED_FILES:
        path = SRC_DIR / fname
        if not path.exists():
            continue
        results[fname] = list(find_functions(path))
    return results


def load_baseline():
    if BASELINE_FILE.exists():
        return json.loads(BASELINE_FILE.read_text())
    return None


def save_baseline(scan):
    ARTIFACTS_DIR.mkdir(parents=True, exist_ok=True)
    baseline = {fname: sorted({fn for (_, fn, _) in entries})
                for fname, entries in scan.items()}
    BASELINE_FILE.write_text(json.dumps(baseline, indent=2, sort_keys=True))
    print(f"Baseline written to {BASELINE_FILE}")
    total = sum(len(v) for v in baseline.values())
    print(f"  Recorded {total} functions across {len(baseline)} files.")


def report(scan, strict=False, new_only=False, as_json=False):
    baseline = load_baseline() if new_only else None
    if new_only and baseline is None:
        print("ERROR: --new-only requires a baseline. Run with --baseline first.",
              file=sys.stderr)
        sys.exit(2)

    rows = []
    total_missing = 0
    total = 0
    by_kind = {}

    for fname, entries in sorted(scan.items()):
        baseline_set = set(baseline.get(fname, [])) if baseline else None
        for lineno, fn_name, marker in entries:
            is_new = (baseline_set is None) or (fn_name not in baseline_set)
            if new_only and not is_new:
                continue
            total += 1
            by_kind[marker or "MISSING"] = by_kind.get(marker or "MISSING", 0) + 1
            if marker is None:
                total_missing += 1
            rows.append({
                "file": fname,
                "line": lineno,
                "function": fn_name,
                "marker": marker or "MISSING",
                "new": is_new,
            })

    if as_json:
        print(json.dumps({
            "total": total,
            "missing": total_missing,
            "by_kind": by_kind,
            "rows": rows,
        }, indent=2))
    else:
        print(f"\n{'File':<22} {'Line':>6}  {'Marker':<16} Function")
        print("-" * 80)
        for r in rows:
            tag = "*" if r["new"] and baseline else " "
            print(f"{r['file']:<22} {r['line']:>6}  {r['marker']:<16}{tag}{r['function']}")
        print("-" * 80)
        print(f"Total: {total}    Missing: {total_missing}")
        print(f"By kind: {by_kind}")
        if baseline:
            print("'*' = new since baseline.")

    if strict and total_missing > 0:
        sys.exit(1)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--strict", action="store_true",
                   help="Exit 1 if any function is missing a marker.")
    p.add_argument("--new-only", action="store_true",
                   help="Only check functions added since --baseline snapshot.")
    p.add_argument("--baseline", action="store_true",
                   help="Snapshot current functions as the legacy baseline, then exit.")
    p.add_argument("--json", action="store_true", help="Output JSON.")
    args = p.parse_args()

    scan = scan_all()
    if args.baseline:
        save_baseline(scan)
        return
    report(scan, strict=args.strict, new_only=args.new_only, as_json=args.json)


if __name__ == "__main__":
    main()
