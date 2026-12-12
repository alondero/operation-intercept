#!/usr/bin/env python3
"""Per-function inventory for the complete-static-translation plan.

`asm_coverage.py` measures line-level citation unions. That is useful evidence,
but it cannot answer the release question: which original function has been
translated, which is only a host seam, and which is still unclassified?

This report joins four existing sources of truth:

* disassembly/functions.json -- discovered original function extents
* disassembly/instructions.json -- instruction rows inside those extents
* src/ strict-freeze citations -- ASM-backed vs PLATFORM-ADAPT claims
* tests/asm_diff.cpp -- functions referenced by the differential harness

The resulting `evidence_state` is deliberately not a proof of faithfulness. It
is a triage signal. `completion_class` is the stricter contract field. Until a
function has been audited and recorded in `disassembly/function_classification.json`,
it remains UNCLASSIFIED even when its citation evidence looks complete.

Usage:
  python scripts/translation_inventory.py           # summary
  python scripts/translation_inventory.py --write   # write artifacts/translation_inventory.json
  python scripts/translation_inventory.py --json    # full JSON on stdout
"""

import argparse
import json
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

try:
    from scripts import asm_coverage, denominator_audit
except ImportError:  # direct execution as scripts/translation_inventory.py
    import asm_coverage
    import denominator_audit

ROOT = Path(__file__).resolve().parent.parent
DISASSEMBLY = ROOT / "disassembly"
SRC = ROOT / "src"
ARTIFACTS = ROOT / "artifacts"
CLASSIFICATION_FILE = DISASSEMBLY / "function_classification.json"
ASM_DIFF = ROOT / "tests" / "asm_diff.cpp"

COMPLETION_CLASSES = {"TRANSLATED", "HOST-SEAM", "EXCLUDED", "UNCLASSIFIED"}


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def function_key(function):
    return function["segment"], function["start_offset"]


def function_label(function):
    label = f"func_seg{function['segment']}_0x{function['start_offset']:04X}"
    if function.get("in_jump_table") and function.get("jt_index") is not None:
        label += f" (= func_jt{function['jt_index']:03d})"
    return label


def load_line_maps():
    """Return segment -> (offset-to-line, line-to-offset)."""
    result = {}
    for filename in asm_coverage.ASM_FILES:
        seg = int(filename.split("_")[1].split(".")[0])
        offset_to_line, _ = asm_coverage.index_asm_file(
            asm_coverage.ASM_DIR / filename
        )
        line_to_offset = {line: off for off, line in offset_to_line.items()}
        result[seg] = (offset_to_line, line_to_offset)
    return result


def group_instructions(instructions):
    by_segment = defaultdict(list)
    for row in instructions:
        by_segment[row["segment"]].append(row)
    for rows in by_segment.values():
        rows.sort(key=lambda row: row["offset"])
    return by_segment


def instructions_for_function(function, instructions_by_segment):
    return [
        row for row in instructions_by_segment[function["segment"]]
        if function["start_offset"] <= row["offset"] < function["end_offset"]
    ]


def build_line_to_function(functions, instructions_by_segment, line_maps):
    """Map (segment, asm line) -> function key for assigned instruction rows."""
    result = {}
    for function in functions:
        offset_to_line, _ = line_maps[function["segment"]]
        key = function_key(function)
        for insn in instructions_for_function(function, instructions_by_segment):
            line = offset_to_line.get(insn["offset"])
            if line is not None:
                result[(function["segment"], line)] = key
    return result


def collect_source_citations():
    """Collect citations without losing byte-range endpoint information.

    `asm_coverage.py` intentionally resolves every citation to inclusive ASM
    line ranges because it only computes unions. That is fine for coverage, but
    it makes a half-open function extent such as 0x22A2-0x25E0 appear to cite
    the first instruction of the next function. The inventory keeps units:

    * canonical decimal citations: inclusive ASM line ranges
    * canonical hex and PLATFORM-ADAPT citations: half-open byte ranges
    * legacy hex ranges: inclusive byte ranges (historical inline-note style)
    """
    entries = []
    unresolved = []
    for cpp_path in sorted(SRC.glob("*.cpp")):
        guessed_seg = None
        match = re.match(r"seg(\d+)\.cpp$", cpp_path.name)
        if match:
            guessed_seg = int(match.group(1))
        for line_number, line in enumerate(
            cpp_path.read_text(encoding="utf-8", errors="replace").splitlines(), 1
        ):
            canonical = asm_coverage.CANONICAL_RE.search(line)
            if canonical:
                seg = int(canonical.group(1))
                lo_text, hi_text = canonical.group(2), canonical.group(3)
                if lo_text.lower().startswith("0x") or hi_text.lower().startswith("0x"):
                    lo, hi = int(lo_text, 16), int(hi_text, 16)
                    entries.append({
                        "file": cpp_path.name,
                        "line": line_number,
                        "segment": seg,
                        "kind": "canonical-hex",
                        "units": "bytes-half-open",
                        "lo": min(lo, hi),
                        "hi": max(lo, hi),
                    })
                else:
                    lo, hi = int(lo_text), int(hi_text)
                    entries.append({
                        "file": cpp_path.name,
                        "line": line_number,
                        "segment": seg,
                        "kind": "canonical",
                        "units": "lines-inclusive",
                        "lo": min(lo, hi),
                        "hi": max(lo, hi),
                    })
                continue

            legacy_range = asm_coverage.LEGACY_RANGE_RE.search(line)
            if legacy_range:
                if guessed_seg is None:
                    unresolved.append((cpp_path.name, line_number, line.strip()))
                    continue
                lo, hi = int(legacy_range.group(1), 16), int(legacy_range.group(2), 16)
                entries.append({
                    "file": cpp_path.name,
                    "line": line_number,
                    "segment": guessed_seg,
                    "kind": "legacy-range",
                    "units": "bytes-inclusive",
                    "lo": min(lo, hi),
                    "hi": max(lo, hi),
                })
                continue

            legacy_single = asm_coverage.LEGACY_SINGLE_RE.search(line)
            if legacy_single:
                if guessed_seg is None:
                    unresolved.append((cpp_path.name, line_number, line.strip()))
                    continue
                offset = int(legacy_single.group(1), 16)
                entries.append({
                    "file": cpp_path.name,
                    "line": line_number,
                    "segment": guessed_seg,
                    "kind": "legacy-single",
                    "units": "bytes-inclusive",
                    "lo": offset,
                    "hi": offset,
                })
                continue

            platform = asm_coverage.PLATFORM_ADAPT_RE.search(line)
            if platform:
                if guessed_seg is None:
                    unresolved.append((cpp_path.name, line_number, line.strip()))
                    continue
                lo, hi = int(platform.group(1), 16), int(platform.group(2), 16)
                entries.append({
                    "file": cpp_path.name,
                    "line": line_number,
                    "segment": guessed_seg,
                    "kind": "platform-adapt",
                    "units": "bytes-half-open",
                    "lo": min(lo, hi),
                    "hi": max(lo, hi),
                })
    return entries, unresolved


def collect_function_claims(functions, instructions_by_segment, line_maps):
    """Return per-function instruction-line sets claimed by source citations."""
    citations, unresolved = collect_source_citations()
    claims = {
        function_key(function): {
            "asm": set(),
            "adapt": set(),
            "citations": [],
        }
        for function in functions
    }

    functions_by_segment = defaultdict(list)
    instruction_cache = {}
    for function in functions:
        key = function_key(function)
        functions_by_segment[function["segment"]].append(function)
        offset_to_line, _ = line_maps[function["segment"]]
        instruction_cache[key] = [
            (insn["offset"], offset_to_line.get(insn["offset"]))
            for insn in instructions_for_function(function, instructions_by_segment)
            if insn["offset"] in offset_to_line
        ]

    for citation in citations:
        for function in functions_by_segment.get(citation["segment"], []):
            key = function_key(function)
            matched_lines = []
            for offset, line in instruction_cache[key]:
                if citation["units"] == "lines-inclusive":
                    matched = citation["lo"] <= line <= citation["hi"]
                elif citation["units"] == "bytes-half-open":
                    matched = citation["lo"] <= offset < citation["hi"]
                else:
                    matched = citation["lo"] <= offset <= citation["hi"]
                if matched:
                    matched_lines.append(line)
            if not matched_lines:
                continue
            if citation["kind"] in asm_coverage.ASM_BACKED_KINDS:
                claims[key]["asm"].update(matched_lines)
            elif citation["kind"] == "platform-adapt":
                claims[key]["adapt"].update(matched_lines)
            citation_row = {
                "file": citation["file"],
                "line": citation["line"],
                "kind": citation["kind"],
                "units": citation["units"],
                "range": [citation["lo"], citation["hi"]],
                "instruction_lines_in_function": len(matched_lines),
            }
            claims[key]["citations"].append(citation_row)
    return claims, unresolved


def classify_evidence(total, asm_count, adapt_count):
    if total == 0:
        return "no-instructions"
    if asm_count == total and adapt_count == 0:
        return "full-asm-claim"
    if asm_count > 0 and adapt_count > 0:
        return "mixed-claim"
    if asm_count > 0:
        return "partial-asm-claim"
    if adapt_count > 0:
        return "adapt-only-claim"
    return "no-source-claim"


def candidate_cpp_symbols(function):
    seg = function["segment"]
    start = function["start_offset"]
    symbols = [
        f"func_seg{seg}_0x{start:04X}",
        f"func_seg{seg}_0x{start:04x}",
        f"func_seg{seg}_0_{start:04X}",
        f"func_seg{seg}_0_{start:04x}",
    ]
    if function.get("in_jump_table") and function.get("jt_index") is not None:
        idx = function["jt_index"]
        symbols.extend([
            f"func_jt{idx:03d}",
            f"dispatch_jt{idx:03d}",
        ])
    return list(dict.fromkeys(symbols))


def scan_cpp_symbols(functions):
    """Conservative source-presence scan. Presence is evidence, not proof."""
    token_keys = defaultdict(set)
    canonical_tokens = {}
    key_symbols = defaultdict(list)
    for function in functions:
        key = function_key(function)
        for symbol in candidate_cpp_symbols(function):
            token = symbol.lower()
            token_keys[token].add(key)
            canonical_tokens[token] = symbol
            if symbol not in key_symbols[key]:
                key_symbols[key].append(symbol)

    if not token_keys:
        return {}
    combined = re.compile(
        r"\b(" + "|".join(
            re.escape(token) for token in sorted(token_keys, key=len, reverse=True)
        ) + r")\b",
        re.IGNORECASE,
    )

    found_tokens = defaultdict(list)
    for path in sorted(SRC.glob("*.cpp")):
        text = path.read_text(encoding="utf-8", errors="replace")
        line_starts = [0]
        for match in re.finditer("\n", text):
            line_starts.append(match.end())
        for match in combined.finditer(text):
            token = match.group(1).lower()
            # bisect is imported lazily to keep the common path compact.
            import bisect
            line = bisect.bisect_right(line_starts, match.start())
            found_tokens[token].append({
                "symbol": canonical_tokens[token],
                "file": path.name,
                "line": line,
            })

    result = {}
    for function in functions:
        key = function_key(function)
        matches = []
        symbols = []
        for symbol in key_symbols[key]:
            token_matches = found_tokens.get(symbol.lower(), [])
            if token_matches:
                symbols.append(symbol)
                matches.extend(token_matches)
        matches.sort(key=lambda match: (match["file"], match["line"], match["symbol"]))
        result[key] = {
            "symbols": symbols,
            "references": matches[:12],
            "reference_count": len(matches),
        }
    return result


def locate_function(functions, segment, offset):
    exact = None
    containing = None
    for function in functions:
        if function["segment"] != segment:
            continue
        if function["start_offset"] == offset:
            exact = function
            break
        if function["start_offset"] <= offset < function["end_offset"]:
            containing = function
    return exact or containing


def collect_harness_references(functions):
    """Map harness references to functions using explicit records plus names.

    This is a conservative triage heuristic. It answers "does the harness mention
    or drive this target?", not "is every path behaviorally verified?".
    """
    if not ASM_DIFF.exists():
        return {}
    text = ASM_DIFF.read_text(encoding="utf-8", errors="replace")
    references = defaultdict(set)

    base_segments = {
        "CODE_BASE": 8,
        "CODE_BASE_1": 1,
        "CODE_BASE_2": 2,
        "CODE_BASE_4": 4,
        "CODE_BASE_5": 5,
        "CODE_BASE_7": 7,
    }
    fn_record = re.compile(
        r"const\s+Fn\s+(\w+)\s*\{\s*\"([^\"]+)\"\s*,\s*"
        r"(CODE_BASE(?:_\d+)?)\s*,\s*0x([0-9A-Fa-f]+)"
    )
    for match in fn_record.finditer(text):
        record, _name, base, offset_text = match.groups()
        segment = base_segments.get(base)
        if segment is None:
            continue
        target = locate_function(functions, segment, int(offset_text, 16))
        if target is not None:
            references[function_key(target)].add(f"fn-record:{record}")

    # Explicit drive_jtNNN invocations. This excludes func_jtNNN mentions.
    for match in re.finditer(r"\bdrive_jt(\d{3})\s*\(", text):
        index = int(match.group(1))
        for function in functions:
            if function.get("jt_index") == index and function.get("in_jump_table"):
                references[function_key(function)].add(f"drive_jt{index:03d}")
                break

    # Explicit segment-qualified drive names: drive_seg8_0454,
    # drive_seg5_0_2902, drive_seg5_0x2B9A and close variants.
    seg_drive = re.compile(
        r"\bdrive_seg(\d+)_0(?:x|_)?([0-9A-Fa-f]{3,5})\b"
    )
    for match in seg_drive.finditer(text):
        segment = int(match.group(1))
        offset = int(match.group(2), 16)
        target = locate_function(functions, segment, offset)
        if target is not None:
            references[function_key(target)].add(match.group(0))

    # Bare hexadecimal drive names. Accept them only when exactly one discovered
    # function starts at that offset across all segments; otherwise the segment
    # would be a guess.
    bare_drive = re.compile(r"\bdrive_(0x)?([0-9A-Fa-f]{4})\s*\(")
    for match in bare_drive.finditer(text):
        offset = int(match.group(2), 16)
        targets = [
            function for function in functions
            if function["start_offset"] == offset
        ]
        if len(targets) == 1:
            references[function_key(targets[0])].add(match.group(0).split("(")[0])
    return references


def load_completion_overrides():
    if not CLASSIFICATION_FILE.exists():
        return {}
    data = load_json(CLASSIFICATION_FILE)
    rows = data.get("functions", data if isinstance(data, list) else [])
    result = {}
    for row in rows:
        key = (int(row["segment"]), int(row["start_offset"]))
        completion_class = row.get("completion_class", "UNCLASSIFIED")
        if completion_class not in COMPLETION_CLASSES:
            raise ValueError(
                f"invalid completion_class {completion_class!r} for {key}"
            )
        result[key] = row
    return result


def discovery_summary(functions, instructions_by_segment):
    rows = {}
    byte_audit = denominator_audit.build_audit()
    noncode_by_segment = defaultdict(list)
    for range_row in byte_audit["noncode_ranges"]:
        noncode_by_segment[range_row["segment"]].append(
            (range_row["start"], range_row["end"])
        )

    for segment, segment_instructions in sorted(instructions_by_segment.items()):
        assigned_offsets = set()
        for function in functions:
            if function["segment"] != segment:
                continue
            for insn in instructions_for_function(function, instructions_by_segment):
                assigned_offsets.add(insn["offset"])
        unassigned = [
            insn for insn in segment_instructions
            if insn["offset"] not in assigned_offsets
        ]
        data_like = sum(
            1 for insn in unassigned
            if insn["mnemonic"] in {".byte", "dc.w", "dc.b", "dc.l"}
        )
        audited_noncode_rows = sum(
            1 for insn in unassigned
            if any(
                start <= insn["offset"] < end
                for start, end in noncode_by_segment[segment]
            )
        )
        byte_row = byte_audit["segments"].get(str(segment), {})
        rows[str(segment)] = {
            "instruction_rows": len(segment_instructions),
            "assigned_to_discovered_functions": len(assigned_offsets),
            "unassigned_instruction_rows": len(unassigned),
            "unassigned_data_like_rows": data_like,
            "audited_noncode_instruction_rows": audited_noncode_rows,
            "unaccounted_unassigned_instruction_rows": len(unassigned) - audited_noncode_rows,
            "segment_bytes": byte_row.get("segment_bytes", 0),
            "function_extent_bytes": byte_row.get("function_extent_bytes", 0),
            "audited_noncode_bytes": byte_row.get("audited_noncode_bytes", 0),
            "unaccounted_unassigned_bytes": byte_row.get("unaccounted_bytes", 0),
        }
    return rows


def build_inventory():
    functions = load_json(DISASSEMBLY / "functions.json")
    instructions = load_json(DISASSEMBLY / "instructions.json")
    instructions_by_segment = group_instructions(instructions)
    line_maps = load_line_maps()
    claims, unresolved = collect_function_claims(
        functions, instructions_by_segment, line_maps
    )
    cpp_scan = scan_cpp_symbols(functions)
    harness_refs = collect_harness_references(functions)
    overrides = load_completion_overrides()

    rows = []
    for function in sorted(functions, key=lambda f: (f["segment"], f["start_offset"])):
        key = function_key(function)
        segment = function["segment"]
        offset_to_line, _ = line_maps[segment]
        function_instructions = instructions_for_function(
            function, instructions_by_segment
        )
        instruction_lines = {
            offset_to_line[insn["offset"]]
            for insn in function_instructions
            if insn["offset"] in offset_to_line
        }
        asm_lines = claims[key]["asm"] & instruction_lines
        adapt_lines = claims[key]["adapt"] & instruction_lines
        overlap = asm_lines & adapt_lines
        cited = asm_lines | adapt_lines
        total = len(instruction_lines)
        asm_count = len(asm_lines)
        adapt_count = len(adapt_lines)
        evidence_state = classify_evidence(total, asm_count, adapt_count)
        override = overrides.get(key, {})
        completion_class = override.get("completion_class", "UNCLASSIFIED")
        row = {
            "label": function_label(function),
            "segment": segment,
            "start_offset": function["start_offset"],
            "end_offset": function["end_offset"],
            "size_bytes": function["size_bytes"],
            "jt_index": function.get("jt_index"),
            "in_jump_table": function.get("in_jump_table", False),
            "discovered_by": function.get("discovered_by"),
            "instruction_count": total,
            "asm_backed_instructions": asm_count,
            "platform_adapt_instructions": adapt_count,
            "overlap_instructions": len(overlap),
            "cited_instructions": len(cited),
            "uncited_instructions": total - len(cited),
            "evidence_state": evidence_state,
            "completion_class": completion_class,
            "completion_note": override.get("note", ""),
            "cpp_symbols": cpp_scan[key]["symbols"],
            "cpp_reference_count": cpp_scan[key]["reference_count"],
            "cpp_references": cpp_scan[key]["references"],
            "harness_referenced": key in harness_refs,
            "harness_references": sorted(harness_refs.get(key, set())),
            "citations": sorted(
                claims[key]["citations"],
                key=lambda citation: (citation["file"], citation["line"], citation["kind"]),
            ),
        }
        rows.append(row)

    evidence_counts = Counter(row["evidence_state"] for row in rows)
    completion_counts = Counter(row["completion_class"] for row in rows)
    segment_rows = defaultdict(list)
    for row in rows:
        segment_rows[str(row["segment"])].append(row)
    segment_summary = {}
    for segment, segment_functions in sorted(segment_rows.items()):
        segment_summary[segment] = {
            "functions": len(segment_functions),
            "jump_table_functions": sum(
                1 for row in segment_functions if row["in_jump_table"]
            ),
            "instruction_rows_in_functions": sum(
                row["instruction_count"] for row in segment_functions
            ),
            "evidence_states": dict(Counter(
                row["evidence_state"] for row in segment_functions
            )),
            "harness_referenced": sum(
                1 for row in segment_functions if row["harness_referenced"]
            ),
        }

    summary = {
        "total_functions": len(rows),
        "jump_table_functions": sum(1 for row in rows if row["in_jump_table"]),
        "non_jump_table_functions": sum(1 for row in rows if not row["in_jump_table"]),
        "evidence_states": dict(evidence_counts),
        "completion_classes": dict(completion_counts),
        "unclassified_functions": completion_counts.get("UNCLASSIFIED", 0),
        "harness_referenced_functions": sum(
            1 for row in rows if row["harness_referenced"]
        ),
        "functions_with_cpp_symbol": sum(1 for row in rows if row["cpp_symbols"]),
        "unresolved_citations": len(unresolved),
    }
    return {
        "schema": 1,
        "purpose": "complete-static-translation inventory; evidence_state is triage, not proof",
        "completion_contract": [
            "TRANSLATED: faithful C++ for original game logic",
            "HOST-SEAM: narrow operating-system/hardware service seam",
            "EXCLUDED: proven dead/unreachable/non-v1 code",
            "UNCLASSIFIED: not yet audited under the contract",
        ],
        "summary": summary,
        "segments": segment_summary,
        "discovery_coverage": discovery_summary(functions, instructions_by_segment),
        "functions": rows,
    }


def print_summary(inventory):
    summary = inventory["summary"]
    print("Translation inventory")
    print(f"  functions: {summary['total_functions']} "
          f"({summary['jump_table_functions']} jump-table, "
          f"{summary['non_jump_table_functions']} non-jump-table)")
    print("  evidence states:")
    for state, count in sorted(summary["evidence_states"].items()):
        print(f"    {state}: {count}")
    print("  completion classes:")
    for state, count in sorted(summary["completion_classes"].items()):
        print(f"    {state}: {count}")
    print(f"  harness-referenced: {summary['harness_referenced_functions']}")
    print(f"  with C++ symbol: {summary['functions_with_cpp_symbol']}")
    print(f"  unresolved citations: {summary['unresolved_citations']}")
    print("  discovery coverage:")
    for segment, row in inventory["discovery_coverage"].items():
        print(f"    CODE_{segment}: {row['assigned_to_discovered_functions']}/"
              f"{row['instruction_rows']} rows assigned; "
              f"{row['unassigned_instruction_rows']} unassigned "
              f"({row['unassigned_data_like_rows']} data-like, "
              f"{row['unaccounted_unassigned_instruction_rows']} unaccounted); "
              f"{row['unaccounted_unassigned_bytes']} unaccounted bytes")


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--json", action="store_true", help="print full JSON")
    parser.add_argument("--write", action="store_true", help="write artifacts/translation_inventory.json")
    args = parser.parse_args(argv)

    inventory = build_inventory()
    if args.write:
        ARTIFACTS.mkdir(exist_ok=True)
        output = ARTIFACTS / "translation_inventory.json"
        output.write_text(
            json.dumps(inventory, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
        print(f"wrote {output.relative_to(ROOT)}")
    if args.json:
        print(json.dumps(inventory, indent=2, sort_keys=True))
    elif not args.write:
        print_summary(inventory)
    elif args.write:
        print_summary(inventory)
    return 0


if __name__ == "__main__":
    sys.exit(main())
