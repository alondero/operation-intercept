#!/usr/bin/env python3
"""
Disassemble Operation Intercept CODE segments using Capstone (M68K).

For each CODE segment (1, 2, 4, 5, 7, 8):
  1. Strip the 4-byte resource header (near-model flag + first-entry count)
  2. Disassemble with Capstone CS_ARCH_M68K / CS_MODE_M68K_000
  3. Capstone skips A-Trap words (0xA000-0xAFFF) in SKIPDATA mode
  4. Post-process raw bytes to annotate A-Traps with Toolbox names
  5. Emit per-segment .asm files and a combined instructions.json

Output:
  disassembly/CODE_N.asm       -- human-readable assembly listing
  disassembly/instructions.json -- machine-readable list of all instructions

Usage:
  python3 scripts/disassemble.py [--code-dir resources/code] [--out-dir disassembly]
"""

import argparse
import json
import os
import struct
import sys

try:
    import capstone
    from capstone import Cs, CsInsn
    from capstone.m68k import *
except ImportError:
    print("ERROR: capstone not installed. Run: pip install capstone")
    sys.exit(1)

# Add scripts/ to path so we can import atrap_table
sys.path.insert(0, os.path.dirname(__file__))
from atrap_table import resolve_trap, is_trap

CODE_HEADER_SIZE = 4   # 2 bytes near-model flag + 2 bytes first-entry count

# Segments present in this game (not 0, 3, 6)
SEGMENTS = [1, 2, 4, 5, 7, 8]


def read_code_segment(path: str) -> tuple[bytes, dict]:
    """Read a CODE .bin file, strip 4-byte header, return (code_bytes, header_info)."""
    with open(path, 'rb') as f:
        data = f.read()
    if len(data) < CODE_HEADER_SIZE:
        raise ValueError(f"{path}: too small ({len(data)} bytes)")
    near_flag, first_entry = struct.unpack('>HH', data[:CODE_HEADER_SIZE])
    code = data[CODE_HEADER_SIZE:]
    header = {
        'near_model_flag': f"0x{near_flag:04X}",
        'first_entry_count': first_entry,
        'total_file_size': len(data),
        'code_size': len(code),
    }
    return code, header


def find_atraps_in_range(code: bytes, start: int, end: int) -> list[dict]:
    """
    Scan raw bytes for A-Trap opcodes (0xA000-0xAFFF) in code[start:end].
    Returns list of {offset, opcode, name} dicts.
    """
    traps = []
    i = start
    while i < end - 1:
        word = struct.unpack_from('>H', code, i)[0]
        if is_trap(word):
            traps.append({
                'offset': i,
                'opcode': f"0x{word:04X}",
                'name': resolve_trap(word),
            })
            i += 2
        else:
            i += 2
    return traps


def disassemble_segment(seg_num: int, code: bytes, header: dict) -> list[dict]:
    """
    Disassemble a CODE segment's bytes.
    Returns list of instruction dicts with offset, bytes, mnemonic, op_str, and optional trap info.
    """
    md = Cs(capstone.CS_ARCH_M68K, capstone.CS_MODE_M68K_000)
    md.detail = False
    md.skipdata = True  # Don't stop on unrecognized bytes (A-Traps, data)

    instructions = []
    offset = 0

    # Build an A-Trap map for this segment (offset → trap info)
    all_traps = find_atraps_in_range(code, 0, len(code))
    trap_map = {t['offset']: t for t in all_traps}

    # Capstone disassembly
    for insn in md.disasm(code, 0):
        instr_dict = {
            'segment': seg_num,
            'offset': insn.address,
            'bytes': insn.bytes.hex(),
            'mnemonic': insn.mnemonic,
            'op_str': insn.op_str,
            'is_trap': False,
        }
        instructions.append(instr_dict)

    # Now merge in A-Traps that Capstone skipped.
    # Build a set of offsets Capstone covered.
    capstone_offsets = set()
    for instr in instructions:
        off = instr['offset']
        byte_len = len(instr['bytes']) // 2
        for b in range(byte_len):
            capstone_offsets.add(off + b)

    # Insert A-Traps for any 2-byte words Capstone skipped
    for trap in all_traps:
        t_off = trap['offset']
        if t_off not in capstone_offsets:
            instructions.append({
                'segment': seg_num,
                'offset': t_off,
                'bytes': f"{struct.unpack_from('>H', code, t_off)[0]:04x}",
                'mnemonic': trap['name'],
                'op_str': f"; A-Trap 0x{struct.unpack_from('>H', code, t_off)[0]:04X}",
                'is_trap': True,
                'trap_name': trap['name'],
                'trap_opcode': trap['opcode'],
            })
        else:
            # Capstone decoded it (shouldn't happen for A-Traps, but annotate if so)
            for instr in instructions:
                if instr['offset'] == t_off:
                    instr['is_trap'] = True
                    instr['trap_name'] = trap['name']
                    instr['trap_opcode'] = trap['opcode']

    # Sort by offset
    instructions.sort(key=lambda x: x['offset'])
    return instructions


def format_asm_listing(seg_num: int, code: bytes, header: dict, instructions: list[dict]) -> str:
    """Format instructions as a human-readable .asm listing."""
    lines = []
    lines.append(f"; ============================================================")
    lines.append(f"; CODE {seg_num} — Operation Intercept (68000 assembly)")
    lines.append(f"; File size: {header['total_file_size']} bytes")
    lines.append(f"; Code size: {header['code_size']} bytes (after 4-byte header)")
    lines.append(f"; Header: near_model={header['near_model_flag']}, first_entry={header['first_entry_count']}")
    lines.append(f"; ============================================================")
    lines.append(f"")

    for instr in instructions:
        off = instr['offset']
        raw = instr['bytes'].upper()
        mnem = instr['mnemonic']
        ops = instr['op_str']

        if instr.get('is_trap'):
            trap_name = instr.get('trap_name', mnem)
            trap_op = instr.get('trap_opcode', '')
            line = f"  {off:06X}:  {raw:<12}  {trap_name:<30} ; {trap_op}"
        elif mnem in ('data', '.byte', 'db', 'dc.w'):
            line = f"  {off:06X}:  {raw:<12}  ; data"
        else:
            line = f"  {off:06X}:  {raw:<12}  {mnem} {ops}"

        lines.append(line)

    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Disassemble Operation Intercept CODE segments")
    parser.add_argument('--code-dir', default='resources/code',
                        help='Directory containing CODE_N.bin files')
    parser.add_argument('--out-dir', default='disassembly',
                        help='Output directory for .asm and .json files')
    parser.add_argument('--segment', type=int, default=None,
                        help='Disassemble only this segment number (for debugging)')
    args = parser.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)

    segments_to_process = [args.segment] if args.segment else SEGMENTS
    all_instructions = []

    for seg_num in segments_to_process:
        bin_path = os.path.join(args.code_dir, f"CODE_{seg_num}.bin")
        if not os.path.exists(bin_path):
            print(f"WARNING: {bin_path} not found, skipping")
            continue

        code, header = read_code_segment(bin_path)
        print(f"CODE {seg_num}: {header['code_size']} bytes of 68k code", end="")

        instructions = disassemble_segment(seg_num, code, header)
        all_instructions.extend(instructions)

        trap_count = sum(1 for i in instructions if i.get('is_trap'))
        print(f" -> {len(instructions)} instructions, {trap_count} A-Traps")

        # Write .asm file
        asm_path = os.path.join(args.out_dir, f"CODE_{seg_num}.asm")
        with open(asm_path, 'w', encoding='utf-8', newline='\n') as f:
            f.write(format_asm_listing(seg_num, code, header, instructions))
        print(f"  -> {asm_path}")

    # Write combined JSON
    json_path = os.path.join(args.out_dir, 'instructions.json')
    with open(json_path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(all_instructions, f, indent=2)
    print(f"\nAll instructions: {json_path} ({len(all_instructions)} total)")

    # Summary stats
    trap_names: dict[str, int] = {}
    for instr in all_instructions:
        if instr.get('is_trap'):
            name = instr.get('trap_name', 'unknown')
            trap_names[name] = trap_names.get(name, 0) + 1

    if trap_names:
        print(f"\nA-Trap usage summary ({len(trap_names)} unique traps):")
        for name, count in sorted(trap_names.items(), key=lambda x: -x[1])[:20]:
            print(f"  {name:<30} {count}x")


if __name__ == '__main__':
    main()
