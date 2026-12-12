#!/usr/bin/env python3
"""Decode func_seg4_0_250A case bodies using ground-truth dispatch targets.

Reads /tmp/dispatch_targets.txt (probe output), then for each
(kAnimDir, pict_index) target, walks the ASM at that address using
patterns of move.w/move.b/bra.w to extract dst_x/dst_y/mode/char.

Writes a structured Python table that the C++ regeneration step can consume.
"""
import re, sys, os
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ASM_FILE = REPO / "disassembly" / "CODE_4.asm"

# ── Parse the dispatch_targets.txt ───────────────────────────────────
TARGETS = {}   # TARGETS[(kAnimDir, pict_index)] = asm_offset_hex
import os
_dispatch_path = os.environ.get("DISPATCH_TARGETS", "dispatch_targets.txt")
with open(_dispatch_path) as f:
    for line in f:
        m = re.search(r"kAnimDir=(\d+) pict_index=(\d+): target=0x[0-9A-Fa-f]+ \(asm 0x([0-9A-Fa-f]+)\)", line)
        if m:
            kd, pi, off = int(m.group(1)), int(m.group(2)), int(m.group(3), 16)
            TARGETS[(kd, pi)] = off

# Sentinel offsets that mean "no case body — falls through to exit":
EXIT_OFFSETS = {0x2A64, 0x307E, 0x35B0}

# ── Build {asm_offset: src_line} for the function's case-body region ──
# Cases live in 0x2550..0x35B0. Index every instruction in that range.
SRC = {}        # asm_offset -> "move.w #$N, (aN)" string
with open(ASM_FILE) as f:
    for line in f:
        m = re.match(r"\s*([0-9A-Fa-f]+):\s+[0-9A-Fa-f]+\s+(\S.*)", line)
        if m:
            off = int(m.group(1), 16)
            insn = m.group(2).strip()
            if 0x2550 <= off < 0x35B0:
                SRC[off] = insn

# ── Decode each case body ───────────────────────────────────────────
# Each body writes (in some order, variable presence):
#   move.w #$xxxx, (a2)   → dst_x
#   move.w #$yyyy, (a3)   → dst_y
#   move.b #$zz,   (a4)   → char
#   movea.l d7, a0 + move.w #$ww, (a0) → mode (pre-set 1 stays if absent)
#   bra.w $...             → end
def decode_body(start):
    out = {"dst_x": None, "dst_y": None, "mode": None, "char": None, "end": None}
    pc = start
    while pc < start + 32:    # case bodies are <32 bytes
        insn = SRC.get(pc)
        if insn is None:
            break
        # move.w #$imm, (aN) for N=2 (dst_x), N=3 (dst_y), or N=0 after movea
        m = re.match(r'move\.w\s+#\$([0-9a-f]+),\s*\(a(\d)\)', insn)
        if m:
            v = int(m.group(1), 16)
            r = int(m.group(2))
            if r == 2: out["dst_x"] = v
            elif r == 3: out["dst_y"] = v
            elif r == 0: out["mode"] = v
            pc += 4; continue
        m = re.match(r'move\.b\s+#\$([0-9a-f]+),\s*\(a(\d)\)', insn)
        if m:
            v = int(m.group(1), 16)
            r = int(m.group(2))
            if r == 4: out["char"] = v
            pc += 4; continue
        if insn.startswith("movea.l d7, a0"):
            pc += 2; continue
        if insn.startswith("bra.w") or insn.startswith("bra.b"):
            m = re.match(r'bra\.[wb]\s+\$([0-9a-f]+)', insn)
            if m:
                out["end"] = int(m.group(1), 16)
            break
        pc += 2  # default
    return out

# ── Build the full table ─────────────────────────────────────────────
TABLES = {0: [], 1: [], 2: []}
for kd in (0, 1, 2):
    for pi in range(127):
        if (kd, pi) not in TARGETS:
            continue
        target = TARGETS[(kd, pi)]
        if target in EXIT_OFFSETS:
            # pict_index that routes to the exit: no case body executed.
            TABLES[kd].append({
                "pict_index": pi,
                "target": f"0x{target:04X}",
                "exit": True,
            })
            continue
        body = decode_body(target)
        TABLES[kd].append({
            "pict_index": pi,
            "target": f"0x{target:04X}",
            "dst_x": body["dst_x"],
            "dst_y": body["dst_y"],
            "mode":  body["mode"],
            "char":  body["char"],
        })

# ── Print table summary ──────────────────────────────────────────────
print("# func_seg4_0_250A decoded case bodies")
print("# (kAnimDir, pict_index) -> (dst_x, dst_y, mode, char)")
print("# 'exit' marker = case body is just bra.w (no writes; pre-set values kept).")
print()
for kd in (0, 1, 2):
    print(f"## Table kAnimDir=={kd} ({len(TABLES[kd])} entries):")
    for c in TABLES[kd]:
        if c.get("exit"):
            print(f"  case {c['pict_index']:3d} @ {c['target']}: <exit>")
            continue
        dx = f"0x{c['dst_x']:04X}" if c['dst_x'] is not None else "    -"
        dy = f"0x{c['dst_y']:04X}" if c['dst_y'] is not None else "    -"
        md = f"0x{c['mode']:04X}"  if c['mode']  is not None else "    -"
        ch = f"0x{c['char']:02X}"  if c['char']  is not None else "  -"
        print(f"  case {c['pict_index']:3d} @ {c['target']}: x={dx} y={dy} mode={md} char={ch}")
    print()

# Sanity: case 10 in all 3 tables should be <exit>
for kd in (0, 1, 2):
    c10 = next(c for c in TABLES[kd] if c["pict_index"] == 10)
    assert c10.get("exit"), f"kAnimDir={kd} case 10 should be exit! got {c10}"
print("# Sanity: case 10 in all tables routes to exit OK")

# Output a structured Python literal that the C++ regeneration can read
import json
with open(os.environ.get("DECODED_OUT", "decoded_250A.json"), "w") as f:
    json.dump(TABLES, f, indent=2)
print(f"# Wrote JSON: {os.environ.get('DECODED_OUT')}")
