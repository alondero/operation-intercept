#!/usr/bin/env python3
"""Extract CODE resources as raw binary files from a Mac resource fork."""
import sys
import os
import rsrcdump

def main():
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <rsrc_file> [output_dir]")
        sys.exit(1)

    rsrc_path = sys.argv[1]
    output_dir = sys.argv[2] if len(sys.argv) > 2 else "resources/code"
    os.makedirs(output_dir, exist_ok=True)

    rf = rsrcdump.load(rsrc_path)
    code_resources = rf[b'CODE']

    for res_id, res in sorted(code_resources.items()):
        filename = f"CODE_{res_id}.bin"
        filepath = os.path.join(output_dir, filename)
        with open(filepath, 'wb') as f:
            f.write(res.data)
        print(f"Extracted {filename}: {len(res.data)} bytes")

if __name__ == '__main__':
    main()
