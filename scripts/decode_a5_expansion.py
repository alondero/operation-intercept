#!/usr/bin/env python3
"""Decode the compressed initial A5-world image from the ZERO/DATA resources.

CODE 1 0x0008 (func_jt000) expands the initial below-A5 application globals
at startup using a simple zero-run compression:

  loop:
    w = next big-endian word from DATA stream
    store w at destination; destination += 2
    if w == 0:
      count = next big-endian word from ZERO stream
      write count zero bytes; destination += count
      (the bra at 0x70 jumps into the dbra test, so the body executes
      exactly count times -- not the count+1 of a naive dbra reading)
  until destination == a5   (no input-end check in the original)

The authored streams exhaust exactly together (1902/1902 DATA words,
11/11 ZERO words) after emitting 12,808 bytes, matching the CODE_0 jump-table header
below_a5 field (0x3208) independently, and proving the image exactly
fills [a5 - 0x3208, a5).  The harness can therefore make the expansion
self-consistent without knowing what lowmem $908 means in production:
store A5_BASE - 0x3208 at lowmem $908 and the oracle terminates exactly
at a5 = A5_BASE with both streams fully consumed.

Usage:
  python scripts/decode_a5_expansion.py            # summary statistics
  python scripts/decode_a5_expansion.py --write    # artifacts/a5_expansion_image.bin
  python scripts/decode_a5_expansion.py --at -0x13c8 4   # hex dump at A5-relative offset
"""

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ZERO_FILE = ROOT / "assets" / "zero_resource_0.bin"
DATA_FILE = ROOT / "assets" / "data_resource_0.bin"
OUT_FILE = ROOT / "artifacts" / "a5_expansion_image.bin"

EXPANDED_SIZE = 0x3208  # 12,808 bytes; matches CODE_0 header below_a5 exactly


def expand(zero, data):
    """Replicate the exact expansion loop. Returns (image_bytes, stats)."""
    out = bytearray()
    di = zi = 0
    data_words = zero_words = nonzero_words = 0
    while di + 2 <= len(data):
        w = (data[di] << 8) | data[di + 1]
        di += 2
        data_words += 1
        out += bytes([data[di - 2], data[di - 1]])
        if w == 0:
            if zi + 2 > len(zero):
                raise ValueError("ZERO stream exhausted before DATA stream")
            count = (zero[zi] << 8) | zero[zi + 1]
            zi += 2
            zero_words += 1
            out += b"\x00" * count
        else:
            nonzero_words += 1
    stats = {
        "data_words": data_words,
        "zero_words": zero_words,
        "nonzero_words": nonzero_words,
        "data_fully_consumed": di == len(data),
        "zero_fully_consumed": zi == len(zero),
        "expanded_size": len(out),
    }
    return bytes(out), stats


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--write", action="store_true",
                        help="write artifacts/a5_expansion_image.bin")
    parser.add_argument("--at", type=str, default=None, metavar="A5OFFSET",
                        help="A5-relative offset like -0x13c8")
    parser.add_argument("--len", type=int, default=16,
                        help="bytes to dump with --at")
    args = parser.parse_args(argv)

    zero = ZERO_FILE.read_bytes()
    data = DATA_FILE.read_bytes()
    image, stats = expand(zero, data)

    print(f"expanded size       : {stats['expanded_size']} bytes "
          f"(0x{stats['expanded_size']:x})")
    print(f"data words consumed : {stats['data_words']}")
    print(f"zero words consumed : {stats['zero_words']}")
    print(f"nonzero data words  : {stats['nonzero_words']}")
    print(f"data fully consumed : {stats['data_fully_consumed']}")
    print(f"zero fully consumed : {stats['zero_fully_consumed']}")
    if stats["expanded_size"] != EXPANDED_SIZE:
        print(f"WARNING: expected 0x{EXPANDED_SIZE:x}", file=sys.stderr)
        return 1
    if not (stats["data_fully_consumed"] and stats["zero_fully_consumed"]):
        print("WARNING: streams do not exhaust together", file=sys.stderr)
        return 1

    if args.write:
        OUT_FILE.parent.mkdir(exist_ok=True)
        OUT_FILE.write_bytes(image)
        print(f"wrote {OUT_FILE.relative_to(ROOT)}")

    if args.at is not None:
        rel = int(args.at, 0)  # negative A5-relative offset
        index = len(image) + rel
        if not 0 <= index < len(image):
            print(f"offset {args.at} outside image range "
                  f"[-0x{len(image):x}, 0)", file=sys.stderr)
            return 1
        chunk = image[index:index + args.len]
        print(f"a5{rel:+#x} (image+0x{index:x}): {chunk.hex()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
