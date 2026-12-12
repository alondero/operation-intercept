#!/usr/bin/env python3
"""Parse CODE 0 resource: extract A5 World header + jump table entries."""
import struct
import sys
import json

def parse_code0(filepath):
    with open(filepath, 'rb') as f:
        data = f.read()

    if len(data) < 16:
        print(f"ERROR: CODE 0 too small ({len(data)} bytes)")
        sys.exit(1)

    above_a5, below_a5, jt_size, jt_offset = struct.unpack('>IIII', data[:16])

    print(f"=== CODE 0 HEADER (A5 World) ===")
    print(f"  Above A5:     {above_a5} bytes (0x{above_a5:08X})")
    print(f"  Below A5:     {below_a5} bytes (0x{below_a5:08X}) [globals]")
    print(f"  JT size:      {jt_size} bytes")
    print(f"  JT offset:    {jt_offset} from A5")
    print(f"  Total size:   {len(data)} bytes")

    # Parse 8-byte jump table entries
    entries = []
    num_entries = (len(data) - 16) // 8
    print(f"\n=== JUMP TABLE ({num_entries} entries) ===")
    print(f"{'#':>4}  {'Offset':>8}  {'Push':>6}  {'Seg#':>5}  {'Trap':>6}  Status")
    print("-" * 55)

    seg_counts = {}
    for i in range(num_entries):
        base = 16 + i * 8
        if base + 8 > len(data):
            break
        offset, push, seg, trap = struct.unpack('>HHHH', data[base:base+8])
        is_valid = (push == 0x3F3C and trap == 0xA9F0)
        status = "OK" if is_valid else "???"
        entries.append({
            'index': i, 'offset': offset, 'push': f"0x{push:04X}",
            'segment': seg, 'trap': f"0x{trap:04X}", 'valid': is_valid
        })
        seg_counts[seg] = seg_counts.get(seg, 0) + 1
        print(f"{i:>4}  0x{offset:04X}    0x{push:04X}  {seg:>5}  0x{trap:04X}  {status}")

    print(f"\n=== SEGMENT SUMMARY ===")
    for seg in sorted(seg_counts):
        print(f"  CODE {seg}: {seg_counts[seg]} functions")
    print(f"  Total segments: {len(seg_counts)}")
    print(f"  Total functions: {len(entries)}")

    return {
        'header': {'above_a5': above_a5, 'below_a5': below_a5,
                    'jt_size': jt_size, 'jt_offset': jt_offset},
        'entries': entries,
        'segments': {str(k): v for k, v in sorted(seg_counts.items())}
    }

if __name__ == '__main__':
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <CODE_0.bin> [output.json]")
        sys.exit(1)
    code0 = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else code0.replace('.bin', '_jumptable.json')
    manifest = parse_code0(code0)
    with open(out, 'w', newline='\n') as f:
        json.dump(manifest, f, indent=2)
    print(f"\nManifest: {out}")
