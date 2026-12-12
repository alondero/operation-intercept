#!/usr/bin/env python3
"""
Detect function boundaries in Operation Intercept CODE segments.

Strategy:
  1. Known entry points from CODE_0 jump table (88 functions)
  2. Discover unlisted functions: BSR targets and LINK prologues not at known entries
  3. Determine function end: next known entry, or last RTS/JMP before it

Output:
  disassembly/functions.json -- all functions with boundaries, sizes, segment info

Usage:
  python3 scripts/find_functions.py [--code-dir resources/code]
                                    [--jump-table resources/code/CODE_0_jumptable.json]
                                    [--instructions disassembly/instructions.json]
                                    [--out disassembly/functions.json]
"""

import argparse
import json
import os
import re
import struct
import sys

CODE_HEADER_SIZE = 4
SEGMENTS = [1, 2, 4, 5, 7, 8]

# Hand-audited entry points that the instruction/prologue heuristics cannot
# discover. The CODE 8 split records two real entries inside one startup
# prologue extent. CODE 5 0x5A80 is dead/unreferenced code after jt060's rts;
# keeping it as a separate row prevents the dead bytes from being absorbed
# into jt060 while still requiring an explicit completion classification.
MANUAL_ENTRY_POINTS = {
    (8, 0x0000): "link_prologue_manual_split",
    (8, 0x00B6): "manual_split_multiple_entry",
    (5, 0x0E5E): "manual_split_multiple_entry",
    (5, 0x0EA0): "manual_split_multiple_entry",
    (5, 0x100E): "manual_split_multiple_entry",
    (5, 0x1090): "manual_split_multiple_entry",
    (5, 0x13E8): "manual_split_multiple_entry",
    (5, 0x1BB2): "manual_split_multiple_entry",
    (5, 0x1D4A): "manual_split_multiple_entry",
    (5, 0x027A): "manual_split_multiple_entry",
    (5, 0x2902): "manual_split_multiple_entry",
    (5, 0x2946): "manual_split_multiple_entry",
    (5, 0x2986): "manual_split_dead_code",
    (5, 0x5A80): "manual_split_dead_code",
}

# Hand-audited extents where the last RTS before the next entry is not the
# function boundary because a branch target continues after that RTS.
# CODE 1 jt008 branches to the division-fixup sequence at 0x0238 from
# 0x022E/0x0232. CODE 2 jt026 branches to the SysEnvirons compatibility
# fallback at 0x1272 from 0x124E/0x1260. Keeping these bytes outside the
# function row makes the static-translation denominator falsely incomplete.
MANUAL_END_OVERRIDES = {
    (1, 0x0182): 0x023C,
    (2, 0x124A): 0x13B4,
}

# 68k opcodes of interest
RTS = 0x4E75
RTD = 0x4E74  # Return and Deallocate (rare on 68000, but handle it)
RTE = 0x4E73
JMP_ABS = 0x4EF9  # JMP absolute
JMP_INDIRECT = 0x4ED0  # JMP (An) family prefix
LINK_W = 0x4E50  # LINK An, #imm16 (upper byte 0x4E, lower 0x50-0x57)
LINK_W_MASK = 0xFFF8
BSR_B = 0x6100  # BSR.b (if low byte != 0)
BSR_W = 0x6100  # BSR.w (if low byte == 0) -- same opcode, check size
BRA_B = 0x6000


def load_jumptable(path: str) -> dict:
    """Load CODE_0_jumptable.json and return {seg_num: [(offset, jt_index), ...]} sorted."""
    with open(path) as f:
        jt = json.load(f)
    # header
    header = jt['header']
    # Build per-segment sorted list of (offset, jt_index)
    seg_entries: dict[int, list[tuple[int, int]]] = {}
    for entry in jt['entries']:
        if not entry.get('valid', True):
            continue
        seg = entry['segment']
        offset = entry['offset']
        idx = entry['index']
        seg_entries.setdefault(seg, []).append((offset, idx))
    # Sort each segment's entries by offset
    for seg in seg_entries:
        seg_entries[seg].sort(key=lambda x: x[0])
    return {
        'header': header,
        'by_segment': seg_entries,
        'all_entries': {e['index']: e for e in jt['entries']},
    }


def read_code_words(code_dir: str, seg_num: int) -> tuple[list[int], int]:
    """
    Read CODE_N.bin as list of 16-bit big-endian words.
    Returns (words, code_size_bytes).
    """
    path = os.path.join(code_dir, f"CODE_{seg_num}.bin")
    with open(path, 'rb') as f:
        data = f.read()
    # Skip 4-byte resource header
    code = data[CODE_HEADER_SIZE:]
    n = len(code) // 2
    words = list(struct.unpack(f'>{n}H', code[:n * 2]))
    return words, len(code)


def load_instructions(path: str) -> list[dict]:
    """Load the instruction-aligned disassembly rows."""
    with open(path) as f:
        return json.load(f)


def instruction_size(row: dict) -> int:
    """Return the byte length of one disassembled instruction row."""
    return len(bytes.fromhex(row["bytes"]))


def find_bsr_targets(instructions: list[dict], seg_num: int, code_size: int) -> set[int]:
    """
    Find BSR targets using instruction-aligned disassembly rows.

    The original implementation scanned every aligned word in the binary. That
    mistakes immediate data for BSR opcodes; in CODE 5 the immediate text bytes
    in move.l #'Stat' decode as a fake BSR to 0x5998. instructions.json knows
    real instruction boundaries, so only rows disassembled as BSR are used here.
    """
    targets = set()
    for row in instructions:
        if row["segment"] != seg_num or not row["mnemonic"].startswith("bsr"):
            continue
        match = re.search(r"\$([0-9a-fA-F]+)", row["op_str"])
        if not match:
            continue
        target = int(match.group(1), 16)
        if 0 <= target < code_size:
            targets.add(target)
    return targets


def find_link_prologues(instructions: list[dict], seg_num: int) -> set[int]:
    """Find byte offsets of instruction-aligned LINK prologues."""
    return {
        row["offset"]
        for row in instructions
        if row["segment"] == seg_num and row["mnemonic"].startswith("link")
    }


def compute_function_end(
    instructions: list[dict],
    seg_num: int,
    start_offset: int,
    next_entry_offset: int,
) -> int:
    """
    Find the byte offset just past the last instruction of the function.

    Like BSR/LINK discovery, terminator detection must use instruction-aligned
    rows rather than every aligned word. Otherwise immediate data can manufacture
    false rts/link/bsr opcodes and split or extend function extents incorrectly.
    """
    override = MANUAL_END_OVERRIDES.get((seg_num, start_offset))
    if override is not None:
        return override
    terminators = [
        row
        for row in instructions
        if row["segment"] == seg_num
        and start_offset <= row["offset"] < next_entry_offset
        and row["mnemonic"] in {"rts", "rtd", "rte"}
    ]
    if terminators:
        last = terminators[-1]
        return last["offset"] + instruction_size(last)
    return next_entry_offset


def analyze_segment(
    seg_num: int,
    code_dir: str,
    jt_entries: list[tuple[int, int]],
    instructions: list[dict],
) -> list[dict]:
    """
    Detect all functions in a single CODE segment.
    Returns list of function dicts.
    """
    _words, code_size = read_code_words(code_dir, seg_num)

    # Known entry points from jump table
    known_entries = {offset: jt_idx for offset, jt_idx in jt_entries}
    sorted_offsets = sorted(known_entries.keys())

    # Discover additional functions via instruction-aligned BSR targets and
    # LINK prologues. Raw-word scanning is not sufficient: immediate data can
    # look exactly like those opcodes when read at the wrong boundary.
    bsr_targets = find_bsr_targets(instructions, seg_num, code_size)
    link_prologues = find_link_prologues(instructions, seg_num)
    manual_entries = {
        start for (segment, start), _kind in MANUAL_ENTRY_POINTS.items()
        if segment == seg_num
    }

    # Unlisted = BSR targets, LINK prologues, or manual entries not at known entries
    unlisted = set()
    for target in bsr_targets | link_prologues | manual_entries:
        if target not in known_entries:
            unlisted.add(target)

    # All entry points (known + unlisted)
    all_entries = sorted(set(sorted_offsets) | unlisted)

    functions = []
    for i, start in enumerate(all_entries):
        next_start = all_entries[i + 1] if i + 1 < len(all_entries) else code_size
        end = compute_function_end(instructions, seg_num, start, next_start)
        size = end - start

        jt_idx = known_entries.get(start)
        manual_kind = MANUAL_ENTRY_POINTS.get((seg_num, start))
        func = {
            'segment': seg_num,
            'start_offset': start,
            'end_offset': end,
            'size_bytes': size,
            'jt_index': jt_idx,
            'in_jump_table': jt_idx is not None,
            'discovered_by': 'jump_table' if jt_idx is not None else (
                manual_kind or ('bsr_target' if start in bsr_targets else 'link_prologue')
            ),
        }
        functions.append(func)

    return functions


def main():
    parser = argparse.ArgumentParser(description="Detect function boundaries in CODE segments")
    parser.add_argument('--code-dir', default='resources/code')
    parser.add_argument('--jump-table', default='resources/code/CODE_0_jumptable.json')
    parser.add_argument('--instructions', default='disassembly/instructions.json')
    parser.add_argument('--out', default='disassembly/functions.json')
    args = parser.parse_args()

    jt = load_jumptable(args.jump_table)
    instructions = load_instructions(args.instructions)
    header = jt['header']
    by_segment = jt['by_segment']

    print(f"Jump table: {sum(len(v) for v in by_segment.values())} known entries across {len(by_segment)} segments")
    print(f"A5 World: {header['below_a5']} bytes below A5 (globals), JT offset = {header['jt_offset']}")
    print()

    all_functions = []
    for seg_num in SEGMENTS:
        entries = by_segment.get(seg_num, [])
        bin_path = os.path.join(args.code_dir, f"CODE_{seg_num}.bin")
        if not os.path.exists(bin_path):
            print(f"  CODE {seg_num}: not found, skipping")
            continue

        funcs = analyze_segment(seg_num, args.code_dir, entries, instructions)
        known = sum(1 for f in funcs if f['in_jump_table'])
        discovered = sum(1 for f in funcs if not f['in_jump_table'])
        total_size = sum(f['size_bytes'] for f in funcs)

        print(f"CODE {seg_num}: {known} JT functions + {discovered} discovered = {len(funcs)} total ({total_size} bytes covered)")

        all_functions.extend(funcs)

    os.makedirs(os.path.dirname(args.out) or '.', exist_ok=True)
    with open(args.out, 'w', newline='\n') as f:
        json.dump(all_functions, f, indent=2)
    print(f"\nTotal functions: {len(all_functions)}")
    print(f"  Jump table: {sum(1 for f in all_functions if f['in_jump_table'])}")
    print(f"  Discovered: {sum(1 for f in all_functions if not f['in_jump_table'])}")
    print(f"\nOutput: {args.out}")

    # Print function size distribution
    sizes = [f['size_bytes'] for f in all_functions]
    if sizes:
        print(f"\nFunction size stats:")
        print(f"  Min: {min(sizes)} bytes")
        print(f"  Max: {max(sizes)} bytes")
        print(f"  Avg: {sum(sizes) // len(sizes)} bytes")


if __name__ == '__main__':
    main()
