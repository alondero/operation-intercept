#!/usr/bin/env python3
"""
Analyze call relationships between functions in Operation Intercept CODE segments.

Detects:
  - BSR: PC-relative intra-segment calls → resolve to known function
  - JSR offset(A5): inter-segment calls via jump table → resolve JT index
  - A-Trap usage per function
  - Global variable accesses: signed-negative A5-relative offsets (below A5 = globals)

Jump table A5 layout (from CODE_0_jumptable.json):
  JT offset from A5: +32 (above A5)
  Each JT entry: 8 bytes → entry N is at A5 + 32 + N*8
  JSR d(A5) where d = jt_offset + N*8 → call to JT entry N

Output:
  disassembly/call_graph.json  -- full call/callee data per function
  disassembly/call_graph.dot   -- Graphviz DOT format

Usage:
  python3 scripts/analyze_calls.py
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


def load_functions(path: str) -> dict:
    """Load functions.json into {(seg, start_offset): func_dict}."""
    with open(path) as f:
        funcs = json.load(f)
    index = {}
    for f in funcs:
        key = (f['segment'], f['start_offset'])
        index[key] = f
    return index


def load_jumptable(path: str) -> dict:
    """Return JT header and per-JT-index entry info."""
    with open(path) as f:
        jt = json.load(f)
    return jt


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


def find_function_at(func_index: dict, seg: int, offset: int):
    """Find the function containing the given offset in a segment."""
    # Try exact match first
    key = (seg, offset)
    if key in func_index:
        return func_index[key]
    # Find enclosing function
    best = None
    for (s, start), f in func_index.items():
        if s == seg and start <= offset < f['end_offset']:
            if best is None or start > best['start_offset']:
                best = f
    return best


def analyze_segment_calls(seg_num: int, code_dir: str, func_index: dict,
                           jt_header: dict, jt_entries: list) -> list[dict]:
    """
    Analyze all calls originating from functions in this segment.
    Returns list of call records.
    """
    words, code_size = read_code_words(code_dir, seg_num)
    jt_offset_from_a5 = jt_header['jt_offset']  # = 32

    # Build JT offset → JT index mapping
    # Entry N starts at A5 + jt_offset_from_a5 + N * 8
    # When code does JSR d(A5): d = jt_offset_from_a5 + N * 8 → N = (d - jt_offset_from_a5) / 8
    jt_a5_offset_to_index = {}
    for entry in jt_entries:
        if entry.get('valid', True):
            a5_d = jt_offset_from_a5 + entry['index'] * 8
            jt_a5_offset_to_index[a5_d] = entry['index']

    calls = []

    for i, word in enumerate(words):
        pc = i * 2  # byte offset of this instruction

        # Find which function this instruction belongs to
        caller_func = find_function_at(func_index, seg_num, pc)
        if caller_func is None:
            continue

        high = (word >> 8) & 0xFF
        low = word & 0xFF

        # ── BSR (Branch to Subroutine) ──────────────────────────────────────
        if high == 0x61:  # BSR
            if low != 0x00 and low != 0xFF:
                # BSR.b: 8-bit displacement
                disp = signed8(low)
                target = pc + 2 + disp
            elif low == 0x00 and i + 1 < len(words):
                # BSR.w: 16-bit displacement in next word
                disp = signed16(words[i + 1])
                target = pc + 2 + disp
            else:
                continue
            callee_func = find_function_at(func_index, seg_num, target)
            calls.append({
                'call_site': pc,
                'caller_seg': seg_num,
                'caller_start': caller_func['start_offset'],
                'caller_jt': caller_func.get('jt_index'),
                'call_type': 'BSR',
                'callee_seg': seg_num,
                'callee_offset': target,
                'callee_jt': callee_func.get('jt_index') if callee_func else None,
            })

        # ── JSR with various addressing modes ─────────────────────────────
        elif word == 0x4EBA:
            # JSR d(PC) — PC-relative call (common in Mac code)
            if i + 1 < len(words):
                disp = signed16(words[i + 1])
                target = pc + 2 + disp
                callee_func = find_function_at(func_index, seg_num, target)
                calls.append({
                    'call_site': pc,
                    'caller_seg': seg_num,
                    'caller_start': caller_func['start_offset'],
                    'caller_jt': caller_func.get('jt_index'),
                    'call_type': 'JSR_PC_REL',
                    'callee_seg': seg_num,
                    'callee_offset': target,
                    'callee_jt': callee_func.get('jt_index') if callee_func else None,
                })

        elif word == 0x4EB5:
            # JSR d(A5) — jump table call (inter-segment)
            # Next word is the 16-bit displacement from A5
            if i + 1 < len(words):
                d = signed16(words[i + 1])
                jt_idx = jt_a5_offset_to_index.get(d)
                # Find callee: look for the JT entry
                callee_jt = jt_idx
                calls.append({
                    'call_site': pc,
                    'caller_seg': seg_num,
                    'caller_start': caller_func['start_offset'],
                    'caller_jt': caller_func.get('jt_index'),
                    'call_type': 'JSR_A5',
                    'a5_displacement': d,
                    'callee_seg': None,  # resolved via JT
                    'callee_offset': None,
                    'callee_jt': callee_jt,
                })

        # ── A-Trap calls ────────────────────────────────────────────────────
        elif is_trap(word):
            trap_name = resolve_trap(word)
            calls.append({
                'call_site': pc,
                'caller_seg': seg_num,
                'caller_start': caller_func['start_offset'],
                'caller_jt': caller_func.get('jt_index'),
                'call_type': 'A_TRAP',
                'trap_opcode': f"0x{word:04X}",
                'trap_name': trap_name,
                'callee_seg': None,
                'callee_offset': None,
                'callee_jt': None,
            })

    # ── Global variable accesses (A5-relative negative offsets) ──────────
    # Pattern: MOVE.x d(A5) or MOVE.x -(A5) where d is negative
    # Look for word 0x2x6D (MOVE.L d(A5),...) and 0x3x6D (MOVE.W d(A5),...)
    global_accesses = []
    for i, word in enumerate(words):
        pc = i * 2
        caller_func = find_function_at(func_index, seg_num, pc)
        if caller_func is None:
            continue

        # Detect A5-relative addressing: effective address = d(A5)
        # These are encoded as word with EA mode 101 (d16,An) with An=A5 (reg=5)
        # In the extension word following the opcode. We check the EA field.
        # For MOVE instructions: opcode bits 5-3 = 101 (d16,An), bits 2-0 = 101 (A5)
        ea_field = word & 0x003F
        if ea_field == 0x002D:  # EA = d16(A5)
            if i + 1 < len(words):
                d = signed16(words[i + 1])
                if d < 0:  # below A5 = global variable
                    global_accesses.append({
                        'offset': pc,
                        'caller_seg': seg_num,
                        'caller_start': caller_func['start_offset'],
                        'caller_jt': caller_func.get('jt_index'),
                        'a5_disp': d,
                        'global_byte_offset': -d,  # how far below A5
                    })

    return calls, global_accesses


def build_function_graph(all_calls: list[dict], func_index: dict,
                         jt_entries: list) -> dict:
    """
    Build per-function call/trap/global summaries.
    Returns {func_key: {calls_made, called_by, traps, globals, ...}}
    """
    # Index JT entries by index
    jt_by_index = {e['index']: e for e in jt_entries}

    def func_label(seg, start, jt_idx):
        if jt_idx is not None:
            return f"JT{jt_idx:03d}_seg{seg}_0x{start:04X}" if start is not None else f"JT{jt_idx:03d}"
        return f"seg{seg}_0x{start:04X}"

    graph = {}
    # Initialize all functions
    for (seg, start), f in func_index.items():
        key = func_label(seg, start, f.get('jt_index'))
        graph[key] = {
            'label': key,
            'segment': seg,
            'start_offset': start,
            'end_offset': f['end_offset'],
            'size_bytes': f['size_bytes'],
            'jt_index': f.get('jt_index'),
            'in_jump_table': f['in_jump_table'],
            'discovered_by': f['discovered_by'],
            'calls_made': [],
            'called_by': [],
            'traps_used': [],
            'globals_read_written': [],
        }

    # Fill in calls
    for call in all_calls:
        call_type = call['call_type']
        caller_key = func_label(call['caller_seg'], call['caller_start'], call.get('caller_jt'))

        if call_type == 'A_TRAP':
            if caller_key in graph:
                trap = call['trap_name']
                if trap not in graph[caller_key]['traps_used']:
                    graph[caller_key]['traps_used'].append(trap)
        else:
            # Regular function call
            if call.get('callee_jt') is not None:
                jt_e = jt_by_index.get(call['callee_jt'])
                if jt_e:
                    callee_seg = jt_e['segment']
                    # Find callee function by JT index
                    callee_key = None
                    for (s, st), f in func_index.items():
                        if f.get('jt_index') == call['callee_jt']:
                            callee_key = func_label(s, st, call['callee_jt'])
                            break
                    if callee_key is None:
                        callee_key = f"JT{call['callee_jt']:03d}"
            elif call.get('callee_seg') is not None and call.get('callee_offset') is not None:
                callee_func = func_index.get((call['callee_seg'], call['callee_offset']))
                if callee_func:
                    callee_key = func_label(call['callee_seg'], call['callee_offset'],
                                            callee_func.get('jt_index'))
                else:
                    callee_key = f"seg{call['callee_seg']}_0x{call['callee_offset']:04X}"
            else:
                continue

            if caller_key in graph:
                edge = {'to': callee_key, 'type': call_type, 'at': f"0x{call['call_site']:04X}"}
                if edge not in graph[caller_key]['calls_made']:
                    graph[caller_key]['calls_made'].append(edge)
            if callee_key in graph:
                ref = {'from': caller_key, 'type': call_type}
                if ref not in graph[callee_key]['called_by']:
                    graph[callee_key]['called_by'].append(ref)

    return graph


def generate_dot(graph: dict) -> str:
    """Generate Graphviz DOT format call graph."""
    lines = ['digraph OperationIntercept {']
    lines.append('  rankdir=LR;')
    lines.append('  node [shape=box, fontsize=10];')
    lines.append('')

    # Color by segment
    seg_colors = {1: 'lightblue', 2: 'lightgreen', 4: 'lightyellow',
                  5: 'lightsalmon', 7: 'lightpink', 8: 'lavender'}

    for key, f in graph.items():
        color = seg_colors.get(f['segment'], 'white')
        traps_str = ', '.join(f['traps_used'][:3])
        if len(f['traps_used']) > 3:
            traps_str += f' +{len(f["traps_used"]) - 3}'
        label = f"{key}\\n{f['size_bytes']}b"
        if traps_str:
            label += f"\\n{traps_str}"
        lines.append(f'  "{key}" [label="{label}", style=filled, fillcolor={color}];')

    lines.append('')
    for key, f in graph.items():
        for edge in f['calls_made']:
            style = 'dashed' if edge['type'] == 'JSR_A5' else 'solid'
            lines.append(f'  "{key}" -> "{edge["to"]}" [style={style}];')

    lines.append('}')
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description="Build call graph for CODE segments")
    parser.add_argument('--code-dir', default='resources/code')
    parser.add_argument('--jump-table', default='resources/code/CODE_0_jumptable.json')
    parser.add_argument('--functions', default='disassembly/functions.json')
    parser.add_argument('--out-json', default='disassembly/call_graph.json')
    parser.add_argument('--out-dot', default='disassembly/call_graph.dot')
    args = parser.parse_args()

    # Load data
    func_index = load_functions(args.functions)
    jt_data = load_jumptable(args.jump_table)
    jt_header = jt_data['header']
    jt_entries = jt_data['entries']

    print(f"Analyzing {len(func_index)} functions across {len(SEGMENTS)} segments...")

    all_calls = []
    all_globals = []

    for seg_num in SEGMENTS:
        bin_path = os.path.join(args.code_dir, f"CODE_{seg_num}.bin")
        if not os.path.exists(bin_path):
            continue
        calls, globals_acc = analyze_segment_calls(
            seg_num, args.code_dir, func_index, jt_header, jt_entries)
        all_calls.extend(calls)
        all_globals.extend(globals_acc)

        trap_calls = sum(1 for c in calls if c['call_type'] == 'A_TRAP')
        func_calls = len(calls) - trap_calls
        print(f"  CODE {seg_num}: {func_calls} function calls, {trap_calls} A-Trap calls, "
              f"{len(globals_acc)} global accesses")

    # Build graph
    graph = build_function_graph(all_calls, func_index, jt_entries)

    # Stats
    funcs_with_calls = sum(1 for f in graph.values() if f['calls_made'])
    funcs_called = sum(1 for f in graph.values() if f['called_by'])
    unique_traps = set()
    for f in graph.values():
        unique_traps.update(f['traps_used'])

    print(f"\nCall graph summary:")
    print(f"  Functions that make calls: {funcs_with_calls}")
    print(f"  Functions that are called: {funcs_called}")
    print(f"  Unique A-Traps used: {len(unique_traps)}")
    print(f"  Total A-Trap calls: {sum(1 for c in all_calls if c['call_type'] == 'A_TRAP')}")
    print(f"  Total function calls: {sum(1 for c in all_calls if c['call_type'] != 'A_TRAP')}")
    print(f"  Global variable accesses: {len(all_globals)}")

    # Write outputs
    output = {
        'functions': graph,
        'all_calls': all_calls,
        'global_accesses': all_globals,
        'stats': {
            'total_functions': len(graph),
            'total_calls': len(all_calls),
            'unique_traps': sorted(unique_traps),
            'global_accesses': len(all_globals),
        }
    }
    os.makedirs(os.path.dirname(args.out_json) or '.', exist_ok=True)
    with open(args.out_json, 'w') as f:
        json.dump(output, f, indent=2)
    print(f"\nCall graph JSON: {args.out_json}")

    dot = generate_dot(graph)
    with open(args.out_dot, 'w') as f:
        f.write(dot)
    print(f"Call graph DOT:  {args.out_dot}")

    # Top callers / most-called
    top_callers = sorted(graph.values(), key=lambda f: len(f['calls_made']), reverse=True)[:5]
    top_called = sorted(graph.values(), key=lambda f: len(f['called_by']), reverse=True)[:5]
    print(f"\nTop 5 callers (most outgoing calls):")
    for f in top_callers:
        print(f"  {f['label']:<40} {len(f['calls_made'])} calls, traps: {', '.join(f['traps_used'][:4])}")
    print(f"\nTop 5 most-called functions:")
    for f in top_called:
        print(f"  {f['label']:<40} called by {len(f['called_by'])} functions")


if __name__ == '__main__':
    main()
