#!/usr/bin/env python3
"""Byte-level denominator audit for the original CODE resources.

`disassembly/functions.json` covers executable function extents, but several
byte ranges in a classic Mac CODE resource are deliberately not functions:
PC-relative literals, inline data, and compiler jump tables. This audit
proves those ranges with machine-checkable evidence instead of leaving them
as an undocumented hole in the translation denominator.

The audit is byte-exact: for every segment, function extents plus these
audited non-code ranges must cover the segment exactly once. A regression
therefore fails either because a new gap appeared or because a hand-written
proof no longer matches the binary.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CODE_DIR = ROOT / "resources" / "code"
DISASSEMBLY = ROOT / "disassembly"
ARTIFACTS = ROOT / "artifacts"
CODE_HEADER_SIZE = 4
SEGMENTS = (1, 2, 4, 5, 7, 8)


def hx(value):
    return f"0x{value:04X}"


def s16(value):
    return value - 0x10000 if value & 0x8000 else value


def u16be(data, offset):
    return int.from_bytes(data[offset:offset + 2], "big")


def pc_relative_target(data, offset):
    """Target of a 68000 word PC-relative effective address at `offset`."""
    extension_base = offset + 2
    return extension_base + s16(u16be(data, extension_base))


# Every range outside function extents must appear here exactly once. The
# validation below does not trust the prose: each record is checked against
# the original bytes, the referencing instructions, and dispatch targets.
NONCODE_RANGES = [
    {
        "segment": 1,
        "start": 0x0000,
        "end": 0x0008,
        "kind": "literal-pool",
        "owner": "func_jt000 startup bootstrap",
        "proof": "two big-endian long literals loaded through PC-relative move.l instructions at 0x0028 and 0x0038",
    },
    {
        "segment": 4,
        "start": 0x0152,
        "end": 0x0158,
        "kind": "inline-data",
        "owner": "func_jt049 resource-positioning loop",
        "proof": "PC-relative pea instructions at 0x00FC and 0x010A pass addresses in this range to Pack4; the preceding instruction is rts",
    },
    {
        "segment": 4,
        "start": 0x240C,
        "end": 0x250A,
        "kind": "dispatch-table",
        "owner": "func_seg4_0x1E84 keyed copy dispatcher",
        "owner_start": 0x1E84,
        "owner_end": 0x240C,
        "entries": 127,
        "max_index": 0x7E,
        "references": [{"at": 0x1E9A, "base": 0x240C}],
        "proof": "127 signed word displacements referenced by the keyed-copy dispatcher at 0x1E9A",
    },
    {
        "segment": 4,
        "start": 0x35B8,
        "end": 0x36B6,
        "kind": "dispatch-table",
        "owner": "func_seg4_0x250A sprite-coordinate dispatcher, kAnimDir 0",
        "owner_start": 0x250A,
        "owner_end": 0x35B8,
        "entries": 127,
        "max_index": 0x7E,
        "references": [{"at": 0x3090, "base": 0x35B8}],
        "proof": "first of three contiguous 127-entry sprite-coordinate dispatch tables",
    },
    {
        "segment": 4,
        "start": 0x36B6,
        "end": 0x37B4,
        "kind": "dispatch-table",
        "owner": "func_seg4_0x250A sprite-coordinate dispatcher, kAnimDir 1",
        "owner_start": 0x250A,
        "owner_end": 0x35B8,
        "entries": 127,
        "max_index": 0x7E,
        "references": [{"at": 0x2A78, "base": 0x36B6}],
        "proof": "second of three contiguous 127-entry sprite-coordinate dispatch tables",
    },
    {
        "segment": 4,
        "start": 0x37B4,
        "end": 0x38B2,
        "kind": "dispatch-table",
        "owner": "func_seg4_0x250A sprite-coordinate dispatcher, kAnimDir 2",
        "owner_start": 0x250A,
        "owner_end": 0x35B8,
        "entries": 127,
        "max_index": 0x7E,
        "references": [{"at": 0x2544, "base": 0x37B4}],
        "proof": "third of three contiguous 127-entry sprite-coordinate dispatch tables",
    },
    {
        "segment": 4,
        "start": 0x3DF2,
        "end": 0x3E02,
        "kind": "dispatch-table",
        "owner": "func_seg4_0x3CB0 eight-way copy dispatcher",
        "owner_start": 0x3CB0,
        "owner_end": 0x3DF2,
        "entries": 8,
        "max_index": 0x07,
        "references": [{"at": 0x3CD8, "base": 0x3DF2}],
        "proof": "eight signed word displacements referenced by the copy dispatcher at 0x3CD8",
    },
    {
        "segment": 5,
        "start": 0x0512,
        "end": 0x0522,
        "kind": "dispatch-table",
        "owner": "func_jt067 toolbar/mouse dispatcher",
        "owner_start": 0x03E0,
        "owner_end": 0x0512,
        "entries": 8,
        "max_index": 0x07,
        "references": [{"at": 0x0484, "base": 0x0512}],
        "proof": "eight signed word displacements referenced by the toolbar dispatcher at 0x0484",
    },
    {
        "segment": 5,
        "start": 0x2B10,
        "end": 0x2B2E,
        "kind": "dispatch-table",
        "owner": "func_jt055 menu/mask state machine",
        "owner_start": 0x2992,
        "owner_end": 0x2B10,
        "entries": 15,
        "max_index": 0x0E,
        "references": [{"at": 0x2A82, "base": 0x2B10}],
        "proof": "fifteen signed word displacements referenced by the mask dispatcher at 0x2A82",
    },
    {
        "segment": 5,
        "start": 0x632A,
        "end": 0x639E,
        "kind": "dispatch-table",
        "owner": "func_seg5_0x610E shifted-keycode translator",
        "owner_start": 0x610E,
        "owner_end": 0x632A,
        "entries": 58,
        "max_index": 0x39,
        "references": [{"at": 0x62C4, "base": 0x632A}],
        "proof": "58 signed word displacements for punctuation keycodes after the 0x27 bias",
    },
    {
        "segment": 5,
        "start": 0x639E,
        "end": 0x649C,
        "kind": "dispatch-table",
        "owner": "func_seg5_0x610E unshifted-keycode translator",
        "owner_start": 0x610E,
        "owner_end": 0x632A,
        "entries": 127,
        "max_index": 0x7E,
        "references": [{"at": 0x6120, "base": 0x639E}],
        "proof": "127 signed word displacements for virtual keycodes 0x00 through 0x7E",
    },
    {
        "segment": 8,
        "start": 0x3B2A,
        "end": 0x3B3A,
        "kind": "dispatch-table",
        "owner": "func_seg8_0x3694 main gameplay orchestrator",
        "owner_start": 0x3694,
        "owner_end": 0x3B2A,
        "entries": 8,
        "max_index": 0x07,
        "references": [{"at": 0x3A52, "base": 0x3B2A}],
        "proof": "eight signed word displacements referenced by the gameplay orchestrator at 0x3A52",
    },
]


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def read_code(segment):
    return (CODE_DIR / f"CODE_{segment}.bin").read_bytes()[CODE_HEADER_SIZE:]


def add_check(checks, ok, name, detail, range_row=None):
    row = {"ok": bool(ok), "check": name, "detail": detail}
    if range_row is not None:
        row.update({
            "segment": range_row["segment"],
            "start": range_row["start"],
            "end": range_row["end"],
            "kind": range_row["kind"],
        })
    checks.append(row)
    return ok


def validate_literal_pool(row, code, checks):
    data = code[row["segment"]]
    ok = data[0x0000:0x0008] == bytes.fromhex("0000028200000000")
    add_check(checks, ok, "code1-literal-bytes",
              "CODE 1 bytes 0x0000-0x0007 are the two startup long literals", row)
    for at, opcode, target, label in (
        (0x0028, 0x223A, 0x0000, "move.l first startup literal"),
        (0x0038, 0x223A, 0x0004, "move.l second startup literal"),
    ):
        actual_target = pc_relative_target(data, at)
        ok = u16be(data, at) == opcode and actual_target == target
        add_check(checks, ok, label,
                  f"instruction at {hx(at)} targets {hx(actual_target)}", row)


def validate_inline_data(row, code, checks):
    data = code[row["segment"]]
    ok = u16be(data, 0x0150) == 0x4E75
    add_check(checks, ok, "inline-data-after-rts",
              "the instruction immediately before CODE 4 0x0152 is rts", row)
    for at, target in ((0x00FC, 0x0154), (0x010A, 0x0152)):
        actual_target = pc_relative_target(data, at)
        ok = u16be(data, at) == 0x487A and actual_target == target
        add_check(checks, ok, "inline-data-pea-reference",
                  f"pea at {hx(at)} targets {hx(actual_target)}", row)


def validate_dispatch_table(row, code, instruction_offsets, checks):
    seg = row["segment"]
    data = code[seg]
    start, end = row["start"], row["end"]
    entries = row["entries"]
    length_ok = end - start == entries * 2
    add_check(checks, length_ok, "dispatch-table-byte-length",
              f"{hx(start)}-{hx(end)} is {end - start} bytes for {entries} word entries", row)
    index_ok = entries == row["max_index"] + 1
    add_check(checks, index_ok, "dispatch-table-index-domain",
              f"entries {entries} cover indices 0 through {hx(row['max_index'])}", row)

    for reference in row["references"]:
        at = reference["at"]
        base = reference["base"]
        opcode_ok = u16be(data, at) == 0x43FA
        target = pc_relative_target(data, at)
        sequence_ok = (
            u16be(data, at + 4) == 0xD040 and
            u16be(data, at + 6) == 0xD2F1 and
            u16be(data, at + 8) == 0x0000 and
            u16be(data, at + 10) == 0x4ED1
        )
        ok = opcode_ok and target == base and sequence_ok
        add_check(checks, ok, "dispatch-table-reference",
                  f"lea/double/index/jmp sequence at {hx(at)} references table base {hx(target)}", row)

        compare = bytes((0x0C, 0x40)) + row["max_index"].to_bytes(2, "big")
        window = data[max(0, at - 24):at]
        bound_ok = compare in window
        add_check(checks, bound_ok, "dispatch-table-bounds-check",
                  f"cmpi.w #{hx(row['max_index'])},d0 appears within 24 bytes before {hx(at)}", row)

    aligned_bad = []
    owner_bad = []
    targets = []
    for index in range(entries):
        raw = u16be(data, start + index * 2)
        target = start + s16(raw)
        targets.append(target)
        if (seg, target) not in instruction_offsets:
            aligned_bad.append((index, target))
        if not row["owner_start"] <= target < row["owner_end"]:
            owner_bad.append((index, target))
    add_check(checks, not aligned_bad, "dispatch-targets-instruction-aligned",
              f"{entries} targets; unaligned: {aligned_bad[:4]}", row)
    add_check(checks, not owner_bad, "dispatch-targets-inside-owner",
              f"{entries} targets stay inside {hx(row['owner_start'])}-{hx(row['owner_end'])}; outside: {owner_bad[:4]}", row)
    row["target_count"] = len(targets)
    row["unique_target_count"] = len(set(targets))


def validate_noncode_ranges(code, instruction_offsets):
    checks = []
    rows = []
    for original in NONCODE_RANGES:
        row = dict(original)
        if row["kind"] == "literal-pool":
            validate_literal_pool(row, code, checks)
        elif row["kind"] == "inline-data":
            validate_inline_data(row, code, checks)
        elif row["kind"] == "dispatch-table":
            validate_dispatch_table(row, code, instruction_offsets, checks)
        rows.append(row)
    return rows, checks


def ranges_overlap(a_start, a_end, b_start, b_end):
    return a_start < b_end and b_start < a_end


def complement_gaps(size, functions):
    gaps = []
    pos = 0
    for function in functions:
        start, end = function["start_offset"], function["end_offset"]
        if start > pos:
            gaps.append((pos, start))
        pos = max(pos, end)
    if pos < size:
        gaps.append((pos, size))
    return gaps


def collapse_ranges(ranges):
    if not ranges:
        return []
    result = []
    for start, end in sorted(ranges):
        if result and start <= result[-1][1]:
            result[-1] = (result[-1][0], max(result[-1][1], end))
        else:
            result.append((start, end))
    return result


def range_list_bytes(ranges):
    return sum(end - start for start, end in ranges)


def build_audit():
    functions = load_json(DISASSEMBLY / "functions.json")
    instructions = load_json(DISASSEMBLY / "instructions.json")
    instruction_offsets = {
        (row["segment"], row["offset"]) for row in instructions
    }
    code = {segment: read_code(segment) for segment in SEGMENTS}
    noncode_rows, checks = validate_noncode_ranges(code, instruction_offsets)

    errors = []
    segments = {}
    total = {
        "segment_bytes": 0,
        "function_extent_bytes": 0,
        "audited_noncode_bytes": 0,
        "unaccounted_bytes": 0,
        "overlapping_bytes": 0,
    }

    for segment in SEGMENTS:
        size = len(code[segment])
        segment_functions = sorted(
            (row for row in functions if row["segment"] == segment),
            key=lambda row: row["start_offset"],
        )
        segment_noncode = sorted(
            (row for row in noncode_rows if row["segment"] == segment),
            key=lambda row: row["start"],
        )

        structural_errors = []
        previous_end = 0
        for function in segment_functions:
            if function["start_offset"] < previous_end:
                structural_errors.append(
                    f"function overlap at {hx(function['start_offset'])}")
            if function["end_offset"] <= function["start_offset"] or function["end_offset"] > size:
                structural_errors.append(
                    f"bad function extent {hx(function['start_offset'])}-{hx(function['end_offset'])}")
            previous_end = max(previous_end, function["end_offset"])

        for row_index, row in enumerate(segment_noncode):
            if row["start"] < 0 or row["end"] <= row["start"] or row["end"] > size:
                structural_errors.append(
                    f"bad noncode extent {hx(row['start'])}-{hx(row['end'])}")
            for function in segment_functions:
                if ranges_overlap(row["start"], row["end"], function["start_offset"], function["end_offset"]):
                    structural_errors.append(
                        f"noncode {hx(row['start'])}-{hx(row['end'])} overlaps function {hx(function['start_offset'])}")
            for other_index in range(row_index + 1, len(segment_noncode)):
                other = segment_noncode[other_index]
                if ranges_overlap(row["start"], row["end"], other["start"], other["end"]):
                    structural_errors.append(
                        f"noncode overlap {hx(row['start'])}-{hx(row['end'])} with {hx(other['start'])}-{hx(other['end'])}")

        gaps = complement_gaps(size, segment_functions)
        unaccounted = []
        for gap_start, gap_end in gaps:
            cursor = gap_start
            for row in segment_noncode:
                if row["end"] <= cursor or row["start"] >= gap_end:
                    continue
                if row["start"] > cursor:
                    unaccounted.append((cursor, min(row["start"], gap_end)))
                cursor = max(cursor, row["end"])
            if cursor < gap_end:
                unaccounted.append((cursor, gap_end))

        extra_noncode = []
        for row in segment_noncode:
            if not any(start <= row["start"] and row["end"] <= end for start, end in gaps):
                extra_noncode.append((row["start"], row["end"]))

        function_bytes = sum(row["size_bytes"] for row in segment_functions)
        noncode_bytes = sum(row["end"] - row["start"] for row in segment_noncode)
        unaccounted_bytes = range_list_bytes(collapse_ranges(unaccounted))
        overlap_bytes = max(0, function_bytes + noncode_bytes + unaccounted_bytes - size)
        row_summary = {
            "segment_bytes": size,
            "function_extent_bytes": function_bytes,
            "audited_noncode_bytes": noncode_bytes,
            "unaccounted_bytes": unaccounted_bytes,
            "overlapping_bytes": overlap_bytes,
            "function_gaps": [
                {"start": start, "end": end} for start, end in gaps
            ],
            "unaccounted_ranges": [
                {"start": start, "end": end} for start, end in unaccounted
            ],
            "extra_noncode_ranges": [
                {"start": start, "end": end} for start, end in extra_noncode
            ],
            "structural_errors": structural_errors,
        }
        segments[str(segment)] = row_summary
        errors.extend(f"CODE_{segment}: {error}" for error in structural_errors)
        if unaccounted:
            errors.append(
                f"CODE_{segment}: unaccounted byte ranges " +
                ", ".join(f"{hx(start)}-{hx(end)}" for start, end in unaccounted))
        if extra_noncode:
            errors.append(
                f"CODE_{segment}: audited noncode outside function gaps " +
                ", ".join(f"{hx(start)}-{hx(end)}" for start, end in extra_noncode))

        total["segment_bytes"] += size
        total["function_extent_bytes"] += function_bytes
        total["audited_noncode_bytes"] += noncode_bytes
        total["unaccounted_bytes"] += unaccounted_bytes
        total["overlapping_bytes"] += overlap_bytes

    failed_checks = [check for check in checks if not check["ok"]]
    errors.extend(
        f"failed check {check['check']} at segment {check.get('segment')} "
        f"{hx(check.get('start', 0))}: {check['detail']}"
        for check in failed_checks
    )
    total["unaccounted_ranges"] = [
        {"segment": int(segment), **range_row}
        for segment, row in segments.items()
        for range_row in row["unaccounted_ranges"]
    ]

    return {
        "schema": 1,
        "purpose": "byte-exact denominator audit for original CODE resources",
        "summary": total,
        "segments": segments,
        "functions": functions,
        "noncode_ranges": noncode_rows,
        "checks": checks,
        "errors": errors,
    }


def print_summary(audit):
    summary = audit["summary"]
    print("CODE byte denominator audit")
    for segment, row in sorted(audit["segments"].items(), key=lambda item: int(item[0])):
        accounted = row["function_extent_bytes"] + row["audited_noncode_bytes"]
        print(
            f"  CODE_{segment}: {accounted}/{row['segment_bytes']} bytes accounted "
            f"({row['function_extent_bytes']} function, "
            f"{row['audited_noncode_bytes']} audited non-code, "
            f"{row['unaccounted_bytes']} unaccounted)"
        )
    accounted = summary["function_extent_bytes"] + summary["audited_noncode_bytes"]
    print(
        f"  TOTAL: {accounted}/{summary['segment_bytes']} bytes accounted; "
        f"unaccounted={summary['unaccounted_bytes']}; "
        f"checks={sum(1 for c in audit['checks'] if c['ok'])}/{len(audit['checks'])}"
    )
    if audit["errors"]:
        print("errors:")
        for error in audit["errors"]:
            print(f"  {error}")


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--json", action="store_true", help="print full JSON")
    parser.add_argument("--write", action="store_true", help="write artifacts/denominator_audit.json")
    args = parser.parse_args(argv)

    audit = build_audit()
    if args.write:
        ARTIFACTS.mkdir(exist_ok=True)
        output = ARTIFACTS / "denominator_audit.json"
        output.write_text(json.dumps(audit, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        print(f"wrote {output.relative_to(ROOT)}")
    if args.json:
        print(json.dumps(audit, indent=2, sort_keys=True))
    else:
        print_summary(audit)
    return 1 if audit["errors"] else 0


if __name__ == "__main__":
    sys.exit(main())
