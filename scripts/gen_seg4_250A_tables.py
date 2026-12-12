#!/usr/bin/env python3
"""Generate the K_TBL_A and K_TBL_B C++ literals from the decoded JSON.

Reads decoded_250A.json and emits a code
block to paste into src/seg4.cpp. Each entry is:
  { int16_t x; int16_t y; uint8_t ch; bool writes_mode; int16_t mode; }
"""
import json, os, sys
with open("decoded_250A.json") as f:
    TABLES = json.load(f)

def emit_table(name, entries):
    print(f"static const CaseEntry {name}[127] = {{")
    for c in entries:
        pi = c["pict_index"]
        if c.get("exit"):
            # Sentinel: pre-set values stay. Use a recognizable pattern.
            print(f"    [{pi:3d}] = {{ 0, 0, 0x20, false, 0 }},   // <exit>")
        else:
            x = c.get("dst_x") if c.get("dst_x") is not None else 0
            y = c.get("dst_y") if c.get("dst_y") is not None else 0
            ch = c.get("char") if c.get("char") is not None else 0x20
            mode = c.get("mode")
            writes_mode = mode is not None
            mode_v = mode if mode is not None else 0
            print(f"    [{pi:3d}] = {{ 0x{x:04X}, 0x{y:04X}, 0x{ch:02X}, {str(writes_mode).lower()}, {mode_v} }},")
    print("};")

emit_table("K_TBL_A", TABLES["0"])  # kAnimDir == 0
emit_table("K_TBL_B", TABLES["1"])  # kAnimDir == 1
emit_table("K_TBL_C", TABLES["2"])  # kAnimDir == 2

# Sanity: TABLES["0"] and TABLES["2"] should be byte-identical (probe confirmed).
if TABLES["0"] != TABLES["2"]:
    print("// WARNING: kAnimDir==0 and kAnimDir==2 tables differ!", file=sys.stderr)
else:
    print("// (K_TBL_A == K_TBL_C, kAnimDir in {0, 2} share cases)")
