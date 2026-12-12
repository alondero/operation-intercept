#!/usr/bin/env python3
"""
asm_coverage.py -- Report what fraction of each CODE_X.asm is cited by our C++.

Walks every .cpp file in src/, collects citations of four shapes:

  // ASM-SRC: CODE_X.asm:NNN-MMM      (canonical -- line numbers)
  // ASM 0xNNNN-0xMMMM                (legacy   -- ASM byte offsets)
  // ASM offset 0xNNNN                (legacy   -- single offset, narrow range)
  // PLATFORM-ADAPT: 0xNNNN-0xNNNN -- <reason>  (no asm source can exist;
                            addresses an asm byte range via SDL2/Pomme/Win32)

For canonical citations we just take the line range. For legacy citations
we resolve the hex offsets to line numbers by indexing each annotated ASM
file's "  HEXADDR:" column once.

Reports per-CODE and overall source-trace coverage as
  cited_instruction_lines / total_instruction_lines.

The historical ``covered_instructions`` / ``pct`` result remains the union of
ASM-SRC/legacy markers and PLATFORM-ADAPT markers. It answers only "does some
C++ source marker claim this instruction range?" The report also separates:

  * ASM-backed citations (ASM-SRC and legacy ASM markers)
  * PLATFORM-ADAPT citations
  * ranges claimed by both marker classes
  * PLATFORM-ADAPT-only ranges, with no ASM-backed citation

None of these citation metrics is evidence of behavioral verification. That
requires comparison tests, capture/replay, or another independent oracle.

"Instruction line" = a line in the annotated ASM that starts with
  "  HHHHHH:" (six-hex-digit address followed by colon). This excludes blank
lines, the "// CODE_X.asm" header, and any pseudo-section comments.

Usage
-----
  python3 scripts/asm_coverage.py             # pretty report
  python3 scripts/asm_coverage.py --json      # machine-readable
  python3 scripts/asm_coverage.py --verbose   # list unresolved citations
"""

import argparse
import json
import re
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).parent.parent.resolve()
SRC_DIR = PROJECT_ROOT / "src"
ASM_DIR = PROJECT_ROOT / "disassembly" / "annotated"

ASM_FILES = ["CODE_1.asm", "CODE_2.asm", "CODE_4.asm",
             "CODE_5.asm", "CODE_7.asm", "CODE_8.asm"]

INSN_LINE_RE = re.compile(r"^\s*([0-9A-Fa-f]{4,8})\s*:")

# Canonical ASM-SRC citations cite EITHER decimal line numbers (the spec form,
# CODE_X.asm:NNN-MMM) OR hex ASM byte offsets (CODE_X.asm:0xNNNN-0xMMMM, the form
# the recent CODE_2/CODE_5 work and docs use). Hex offsets are resolved to line
# numbers via the segment's offset map, same as the legacy `// ASM 0x..` path.
CANONICAL_RE = re.compile(
    r"//\s*ASM-SRC\s*:\s*CODE_(\d+)\.asm\s*:\s*"
    r"(0x[0-9A-Fa-f]+|\d+)\s*[-–]\s*(0x[0-9A-Fa-f]+|\d+)")
LEGACY_RANGE_RE = re.compile(
    r"//\s*ASM\s+0x([0-9A-Fa-f]+)\s*[-–]\s*0x?([0-9A-Fa-f]+)")
LEGACY_SINGLE_RE = re.compile(
    r"//\s*ASM\s+offset\s+0x([0-9A-Fa-f]+)")
# PLATFORM-ADAPT markers claim a hex range that the C++ side covers via
# modern APIs (SDL2/Pomme/Win32). It remains part of historical union coverage,
# but is reported independently from ASM-backed citations below.
PLATFORM_ADAPT_RE = re.compile(
    r"//\s*PLATFORM-ADAPT\s*:\s*(0x[0-9A-Fa-f]+)\s*[-–]\s*(0x[0-9A-Fa-f]+)")

ASM_BACKED_KINDS = frozenset({
    "canonical", "canonical-hex", "legacy-range", "legacy-single",
})


def index_asm_file(path):
    """Return ({hex_offset_int: line_number}, total_instruction_lines)."""
    offset_to_line = {}
    insn_count = 0
    if not path.exists():
        return offset_to_line, 0
    for i, line in enumerate(path.read_text(encoding="utf-8",
                                            errors="replace").splitlines(), 1):
        m = INSN_LINE_RE.match(line)
        if m:
            insn_count += 1
            offset_to_line[int(m.group(1), 16)] = i
    return offset_to_line, insn_count


def file_for_seg(seg_num):
    """seg_num (int) -> 'CODE_N.asm' name string."""
    return f"CODE_{seg_num}.asm"


def closest_line(offset_to_line, target_offset):
    """Resolve a hex offset to a covered line number within 8 bytes.

    Legacy citations sometimes name an offset that is not the start of an
    instruction (mid-instruction or off by 2 from disassembly alignment).
    Walk backward first (delta=1..8); if that misses, walk forward
    (delta=1..8). The asymmetric walk is intentional: backward resolution
    covers the common case (cite within an instruction body or just before
    it), and forward resolution is needed for fall-through chunks whose
    `hi` end-of-range citation points just before the next named function
    (e.g. 0x13B3 → 0x13B4 in CODE_2), where the only direction that
    reaches the next instruction is forward.
    """
    if target_offset in offset_to_line:
        return offset_to_line[target_offset]
    for delta in range(1, 9):
        if target_offset - delta in offset_to_line:
            return offset_to_line[target_offset - delta]
    for delta in range(1, 9):
        if target_offset + delta in offset_to_line:
            return offset_to_line[target_offset + delta]
    return None


def collect_citations():
    citations = []  # (cpp_file, lineno, seg_num, asm_lo, asm_hi, kind)
    unresolved = []

    asm_index = {}  # seg_num -> (offset_map, total_insn)
    for fn in ASM_FILES:
        seg = int(fn.split("_")[1].split(".")[0])
        asm_index[seg] = index_asm_file(ASM_DIR / fn)

    for cpp_path in sorted(SRC_DIR.glob("*.cpp")):
        for i, line in enumerate(cpp_path.read_text(encoding="utf-8",
                                                    errors="replace")
                                 .splitlines(), 1):
            m = CANONICAL_RE.search(line)
            if m:
                seg = int(m.group(1))
                lo_s, hi_s = m.group(2), m.group(3)
                if lo_s.lower().startswith("0x") or hi_s.lower().startswith("0x"):
                    # Hex ASM byte offsets -> resolve to line numbers via the
                    # segment's offset map (the seg is taken from the citation).
                    offset_map, _ = asm_index.get(seg, ({}, 0))
                    lo_line = closest_line(offset_map, int(lo_s, 16))
                    hi_line = closest_line(offset_map, int(hi_s, 16))
                    if lo_line and hi_line:
                        citations.append((cpp_path.name, i, seg,
                                          min(lo_line, hi_line),
                                          max(lo_line, hi_line), "canonical-hex"))
                    else:
                        unresolved.append((cpp_path.name, i, line.strip()))
                else:
                    lo, hi = int(lo_s), int(hi_s)
                    citations.append((cpp_path.name, i, seg, lo, hi, "canonical"))
                continue
            m = LEGACY_RANGE_RE.search(line)
            if m:
                # Legacy ranges are scoped to the surrounding cpp segment file.
                seg = _guess_seg_from_cpp(cpp_path.name)
                if seg is None:
                    unresolved.append((cpp_path.name, i, line.strip()))
                    continue
                offset_map, _ = asm_index.get(seg, ({}, 0))
                lo_off = int(m.group(1), 16)
                hi_off = int(m.group(2), 16)
                lo_line = closest_line(offset_map, lo_off)
                hi_line = closest_line(offset_map, hi_off)
                if lo_line and hi_line:
                    citations.append((cpp_path.name, i, seg,
                                      min(lo_line, hi_line),
                                      max(lo_line, hi_line), "legacy-range"))
                else:
                    unresolved.append((cpp_path.name, i, line.strip()))
                continue
            m = LEGACY_SINGLE_RE.search(line)
            if m:
                seg = _guess_seg_from_cpp(cpp_path.name)
                if seg is None:
                    unresolved.append((cpp_path.name, i, line.strip()))
                    continue
                offset_map, _ = asm_index.get(seg, ({}, 0))
                off = int(m.group(1), 16)
                ln = closest_line(offset_map, off)
                if ln:
                    citations.append((cpp_path.name, i, seg, ln, ln,
                                      "legacy-single"))
                else:
                    unresolved.append((cpp_path.name, i, line.strip()))
                continue
            m = PLATFORM_ADAPT_RE.search(line)
            if m:
                # PLATFORM-ADAPT cites a hex range that the C++ side covers
                # via modern APIs. Scope to the surrounding cpp segment file
                # and resolve to line numbers.
                seg = _guess_seg_from_cpp(cpp_path.name)
                if seg is None:
                    unresolved.append((cpp_path.name, i, line.strip()))
                    continue
                offset_map, _ = asm_index.get(seg, ({}, 0))
                lo_off = int(m.group(1), 16)
                hi_off = int(m.group(2), 16)
                lo_line = closest_line(offset_map, lo_off)
                hi_line = closest_line(offset_map, hi_off)
                if lo_line and hi_line:
                    citations.append((cpp_path.name, i, seg,
                                      min(lo_line, hi_line),
                                      max(lo_line, hi_line), "platform-adapt"))
                else:
                    unresolved.append((cpp_path.name, i, line.strip()))
                continue

    return citations, unresolved, asm_index


def _guess_seg_from_cpp(name):
    m = re.match(r"seg(\d+)\.cpp$", name)
    return int(m.group(1)) if m else None


def _pct(count, total):
    return (count / total * 100) if total else 0.0


def _metric_row(total, asm_lines, adapt_lines, instruction_lines):
    """Build one segment's mutually consistent citation metrics."""
    asm_instructions = asm_lines & instruction_lines
    adapt_instructions = adapt_lines & instruction_lines
    overlap_instructions = asm_instructions & adapt_instructions
    platform_adapt_only = adapt_instructions - asm_instructions
    cited_instructions = asm_instructions | adapt_instructions

    return {
        # Backward-compatible historical union. This is citation/trace
        # coverage, not translation fidelity or behavioral verification.
        "total_instructions": total,
        "covered_instructions": len(cited_instructions),
        "pct": _pct(len(cited_instructions), total),
        "asm_backed_instructions": len(asm_instructions),
        "asm_backed_pct": _pct(len(asm_instructions), total),
        "platform_adapt_instructions": len(adapt_instructions),
        "platform_adapt_pct": _pct(len(adapt_instructions), total),
        "overlap_instructions": len(overlap_instructions),
        "overlap_pct": _pct(len(overlap_instructions), total),
        "platform_adapt_only_instructions": len(platform_adapt_only),
        "platform_adapt_only_pct": _pct(len(platform_adapt_only), total),
    }


def _validate_metric_row(row):
    """Reject internally inconsistent reports before they reach dashboards."""
    total = row["total_instructions"]
    count_keys = (
        "covered_instructions",
        "asm_backed_instructions",
        "platform_adapt_instructions",
        "overlap_instructions",
        "platform_adapt_only_instructions",
    )
    if any(not 0 <= row[key] <= total for key in count_keys):
        raise ValueError(f"citation count outside 0..{total}: {row}")
    if (row["platform_adapt_instructions"] !=
            row["overlap_instructions"] +
            row["platform_adapt_only_instructions"]):
        raise ValueError(f"PLATFORM-ADAPT partition is inconsistent: {row}")
    if (row["covered_instructions"] !=
            row["asm_backed_instructions"] +
            row["platform_adapt_only_instructions"]):
        raise ValueError(f"citation union is inconsistent: {row}")


def coverage_report(citations, asm_index):
    """Return union and marker-class citation coverage per segment/overall."""
    asm_by_seg = {}
    adapt_by_seg = {}
    for (_, _, seg, lo, hi, kind) in citations:
        if kind in ASM_BACKED_KINDS:
            target = asm_by_seg
        elif kind == "platform-adapt":
            target = adapt_by_seg
        else:
            raise ValueError(f"unknown citation kind: {kind}")
        target.setdefault(seg, set()).update(range(lo, hi + 1))

    rows = []
    overall_counts = {
        "total_instructions": 0,
        "covered_instructions": 0,
        "asm_backed_instructions": 0,
        "platform_adapt_instructions": 0,
        "overlap_instructions": 0,
        "platform_adapt_only_instructions": 0,
    }
    for seg in sorted(asm_index.keys()):
        offset_map, insn = asm_index[seg]
        row = {
            "seg": seg,
            **_metric_row(
                insn,
                asm_by_seg.get(seg, set()),
                adapt_by_seg.get(seg, set()),
                set(offset_map.values()),
            ),
        }
        _validate_metric_row(row)
        rows.append(row)
        for key in overall_counts:
            overall_counts[key] += row[key]

    total_insn = overall_counts["total_instructions"]
    overall = {
        **overall_counts,
        "pct": _pct(overall_counts["covered_instructions"], total_insn),
        "asm_backed_pct": _pct(overall_counts["asm_backed_instructions"], total_insn),
        "platform_adapt_pct": _pct(
            overall_counts["platform_adapt_instructions"], total_insn),
        "overlap_pct": _pct(overall_counts["overlap_instructions"], total_insn),
        "platform_adapt_only_pct": _pct(
            overall_counts["platform_adapt_only_instructions"], total_insn),
    }
    _validate_metric_row(overall)
    return rows, overall


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--json", action="store_true")
    p.add_argument("--verbose", action="store_true",
                   help="Print unresolved citations and per-citation breakdown")
    args = p.parse_args()

    citations, unresolved, asm_index = collect_citations()
    rows, overall = coverage_report(citations, asm_index)

    if args.json:
        asm_citations = sum(c[-1] in ASM_BACKED_KINDS for c in citations)
        adapt_citations = sum(c[-1] == "platform-adapt" for c in citations)
        print(json.dumps({
            "per_segment": rows,
            "overall": overall,
            "citations_total": len(citations),
            "asm_backed_citations_total": asm_citations,
            "platform_adapt_citations_total": adapt_citations,
            "unresolved_total": len(unresolved),
        }, indent=2))
        return

    def cell(row, count_key, pct_key):
        return f"{row[count_key]:5d}/{row[pct_key]:6.2f}%"

    print("\nInstruction citation/trace coverage (source markers only):")
    print(f"{'Segment':<9} {'Total':>6} {'Cited/trace':>14} {'ASM-backed':>14} "
          f"{'PLATFORM-ADAPT':>14} {'Overlap':>14} {'ADAPT-only':>14}")
    print("-" * 94)
    for r in rows:
        print(f"CODE_{r['seg']:<4} {r['total_instructions']:6d} "
              f"{cell(r, 'covered_instructions', 'pct'):>14} "
              f"{cell(r, 'asm_backed_instructions', 'asm_backed_pct'):>14} "
              f"{cell(r, 'platform_adapt_instructions', 'platform_adapt_pct'):>14} "
              f"{cell(r, 'overlap_instructions', 'overlap_pct'):>14} "
              f"{cell(r, 'platform_adapt_only_instructions', 'platform_adapt_only_pct'):>14}")
    print("-" * 94)
    print(f"{'OVERALL':<9} {overall['total_instructions']:6d} "
          f"{cell(overall, 'covered_instructions', 'pct'):>14} "
          f"{cell(overall, 'asm_backed_instructions', 'asm_backed_pct'):>14} "
          f"{cell(overall, 'platform_adapt_instructions', 'platform_adapt_pct'):>14} "
          f"{cell(overall, 'overlap_instructions', 'overlap_pct'):>14} "
          f"{cell(overall, 'platform_adapt_only_instructions', 'platform_adapt_only_pct'):>14}")
    print("\nCited/trace is ASM-backed union PLATFORM-ADAPT; ADAPT-only has no "
          "ASM-backed citation.")
    print("100% cited/trace means every instruction line is claimed by a source "
          "marker; it does NOT mean behavior, UI, or gameplay is verified.")
    print(f"Citations parsed: {len(citations)} "
          f"(ASM-backed: {sum(c[-1] in ASM_BACKED_KINDS for c in citations)}, "
          f"PLATFORM-ADAPT: {sum(c[-1] == 'platform-adapt' for c in citations)}, "
          f"unresolved: {len(unresolved)})")

    if args.verbose and unresolved:
        print("\nUnresolved citations:")
        for (f, ln, txt) in unresolved:
            print(f"  {f}:{ln}  {txt}")


if __name__ == "__main__":
    main()
