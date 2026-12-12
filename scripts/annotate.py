#!/usr/bin/env python3
"""
Produce annotated assembly listings for Operation Intercept CODE segments.

Combines:
  - Raw disassembly (from disassemble.py)
  - Function boundaries (from find_functions.py)
  - Call graph + trap usage (from analyze_calls.py)

Each function gets a header comment block showing:
  - Jump table index (if any)
  - Size in bytes
  - A-Traps used
  - Outgoing calls
  - Called by
  - Global variables accessed

Output:
  disassembly/annotated/CODE_N.asm  -- one annotated file per segment

Usage:
  python3 scripts/annotate.py
"""

import argparse
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
from atrap_table import resolve_trap, is_trap

CODE_HEADER_SIZE = 4
SEGMENTS = [1, 2, 4, 5, 7, 8]


def load_json(path: str):
    with open(path) as f:
        return json.load(f)


def read_code_words(code_dir: str, seg_num: int) -> tuple[list[int], int]:
    path = os.path.join(code_dir, f"CODE_{seg_num}.bin")
    with open(path, 'rb') as f:
        data = f.read()
    code = data[CODE_HEADER_SIZE:]
    n = len(code) // 2
    words = list(struct.unpack(f'>{n}H', code[:n * 2]))
    return words, len(code)


def signed16(v: int) -> int:
    return v if v < 0x8000 else v - 0x10000


def signed8(v: int) -> int:
    return v if v < 0x80 else v - 0x100


def build_label_map(functions: list[dict], graph: dict) -> dict[tuple, str]:
    """Build {(seg, offset) → label} for all known function entry points."""
    label_map = {}
    for f in functions:
        seg = f['segment']
        start = f['start_offset']
        jt = f.get('jt_index')
        if jt is not None:
            label = f"func_jt{jt:03d}"
        else:
            label = f"func_seg{seg}_0x{start:04X}"
        label_map[(seg, start)] = label
    return label_map


def disassemble_function(words: list[int], start: int, end: int,
                         seg_num: int, label_map: dict) -> list[str]:
    """
    Produce assembly lines for a function's byte range [start, end).
    Uses a simple internal disassembler that handles the most common 68k patterns
    and A-Traps. Falls back to raw hex for unknown patterns.
    """
    import capstone
    from capstone import Cs
    md = Cs(capstone.CS_ARCH_M68K, capstone.CS_MODE_M68K_000)
    md.detail = False
    md.skipdata = True

    code_bytes = b''.join(struct.pack('>H', w) for w in words)
    segment_bytes = code_bytes[start:end]

    lines = []
    capstone_offsets = set()

    # First pass: Capstone
    insn_list = list(md.disasm(segment_bytes, start))
    for insn in insn_list:
        off = insn.address
        raw_hex = insn.bytes.hex().upper()
        byte_count = len(insn.bytes)
        for b in range(byte_count):
            capstone_offsets.add(off + b)

        mnem = insn.mnemonic
        ops = insn.op_str

        # Resolve A-Trap opcodes that Capstone decoded as dc.w
        if mnem == 'dc.w' and ops.startswith('$'):
            try:
                val = int(ops[1:], 16)
                if is_trap(val):
                    mnem = resolve_trap(val)
                    ops = f"; {val:04X}"
            except ValueError:
                pass

        # Check if it's a jump/call target we can label
        elif mnem in ('bsr', 'bsr.b', 'bsr.w', 'jsr') and ops:
            try:
                target = int(ops.replace('$', ''), 16)
                lbl = label_map.get((seg_num, target))
                if lbl:
                    ops = lbl
            except ValueError:
                pass

        lines.append((off, raw_hex, f"{mnem} {ops}".strip()))

    # Second pass: scan for A-Traps Capstone skipped
    for i in range(0, len(segment_bytes) - 1, 2):
        abs_off = start + i
        if abs_off in capstone_offsets:
            continue
        word_val = struct.unpack_from('>H', segment_bytes, i)[0]
        if is_trap(word_val):
            trap_name = resolve_trap(word_val)
            lines.append((abs_off, f"{word_val:04X}", f"{trap_name}"))
        elif abs_off not in capstone_offsets:
            # Unknown word: show as data
            lines.append((abs_off, f"{word_val:04X}", f"dc.w  ${word_val:04X}"))

    lines.sort(key=lambda x: x[0])
    return lines


def format_function_block(func: dict, graph_node: dict | None,
                           disasm_lines: list, label: str) -> list[str]:
    """Format a full annotated function block."""
    seg = func['segment']
    start = func['start_offset']
    end = func['end_offset']
    size = func['size_bytes']
    jt = func.get('jt_index')

    lines = []
    lines.append(f"")
    lines.append(f"; {'=' * 68}")
    if jt is not None:
        lines.append(f"; Jump Table Entry #{jt}  |  CODE {seg}  |  offset 0x{start:04X}  |  {size} bytes")
    else:
        lines.append(f"; [unlisted]  CODE {seg}  offset 0x{start:04X}  |  {size} bytes  (discovered: {func['discovered_by']})")
    lines.append(f"; {'=' * 68}")

    if graph_node:
        # Traps used
        traps = graph_node.get('traps_used', [])
        if traps:
            lines.append(f"; Toolbox calls: {', '.join(traps)}")

        # Calls made (non-trap)
        calls_made = graph_node.get('calls_made', [])
        if calls_made:
            targets = [f"{c['to']} ({c['type']})" for c in calls_made[:8]]
            if len(calls_made) > 8:
                targets.append(f"... +{len(calls_made) - 8} more")
            lines.append(f"; Calls:        {', '.join(targets)}")

        # Called by
        called_by = graph_node.get('called_by', [])
        if called_by:
            callers = [c['from'] for c in called_by[:6]]
            if len(called_by) > 6:
                callers.append(f"... +{len(called_by) - 6} more")
            lines.append(f"; Called by:    {', '.join(callers)}")

        if not traps and not calls_made and not called_by:
            lines.append(f"; (no detected calls or toolbox usage)")

    lines.append(f";")
    lines.append(f"{label}:")

    # Assembly lines
    for (off, raw_hex, text) in disasm_lines:
        lines.append(f"  {off:06X}:  {raw_hex:<12}  {text}")

    return lines


def annotate_segment(seg_num: int, code_dir: str, functions: list[dict],
                     graph: dict, label_map: dict) -> str:
    """Produce the full annotated listing for one segment."""
    words, code_size = read_code_words(code_dir, seg_num)

    seg_functions = [f for f in functions if f['segment'] == seg_num]
    seg_functions.sort(key=lambda f: f['start_offset'])

    # Header
    out_lines = []
    out_lines.append(f"; {'=' * 70}")
    out_lines.append(f"; CODE {seg_num} — Operation Intercept (68000 / Classic Mac)")
    out_lines.append(f"; {len(seg_functions)} functions  |  {code_size} bytes  |  Annotated listing")
    out_lines.append(f"; {'=' * 70}")
    out_lines.append(f"; Generated by annotate.py")
    out_lines.append(f";")
    out_lines.append(f"; Register conventions (Think C / MPW C):")
    out_lines.append(f";   A5 = global base pointer (globals below A5, jump table above)")
    out_lines.append(f";   A6 = frame pointer (LINK A6, #-N / UNLK A6)")
    out_lines.append(f";   A7 = stack pointer")
    out_lines.append(f";   D0/A0 = return value (int / pointer)")
    out_lines.append(f"; {'=' * 70}")

    for func in seg_functions:
        start = func['start_offset']
        end = func['end_offset']
        jt = func.get('jt_index')
        label = label_map.get((seg_num, start), f"func_seg{seg_num}_0x{start:04X}")

        # Find graph node
        graph_node = None
        for gkey, gval in graph.items():
            if gval['segment'] == seg_num and gval['start_offset'] == start:
                graph_node = gval
                break

        # Disassemble this function's bytes
        disasm_lines = disassemble_function(words, start, end, seg_num, label_map)

        block = format_function_block(func, graph_node, disasm_lines, label)
        out_lines.extend(block)

    return "\n".join(out_lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Generate annotated assembly listings")
    parser.add_argument('--code-dir', default='resources/code')
    parser.add_argument('--functions', default='disassembly/functions.json')
    parser.add_argument('--call-graph', default='disassembly/call_graph.json')
    parser.add_argument('--out-dir', default='disassembly/annotated')
    args = parser.parse_args()

    functions = load_json(args.functions)
    cg_data = load_json(args.call_graph)
    graph = cg_data['functions']

    os.makedirs(args.out_dir, exist_ok=True)
    label_map = build_label_map(functions, graph)

    total_funcs = 0
    for seg_num in SEGMENTS:
        bin_path = os.path.join(args.code_dir, f"CODE_{seg_num}.bin")
        if not os.path.exists(bin_path):
            continue
        listing = annotate_segment(seg_num, args.code_dir, functions, graph, label_map)
        out_path = os.path.join(args.out_dir, f"CODE_{seg_num}.asm")
        with open(out_path, 'w', encoding='utf-8', newline=chr(10)) as f:
            f.write(listing)
        seg_funcs = [f for f in functions if f['segment'] == seg_num]
        print(f"CODE {seg_num}: {len(seg_funcs)} functions -> {out_path}")
        total_funcs += len(seg_funcs)

    print(f"\nTotal: {total_funcs} annotated functions in {args.out_dir}/")


if __name__ == '__main__':
    main()
