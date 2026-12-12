#!/usr/bin/env python3
"""
stub_audit.py -- detect stubs masquerading as translations (and mislabeled stubs).

Three failure modes this project has hit repeatedly, each costing a session:
  1. ASM-SRC-marked function whose body is far too small for the cited asm
     range (0x1ABA: a ~250-instruction spawn body reduced to a comment).
  2. Suspicious prose inside a "translated" body ("simplified", "for now",
     "handled natively", ...).
  3. STUB / PLATFORM-ADAPT functions whose name maps to real, sizable asm --
     the label says "nothing to translate" but hundreds of bytes exist
     (0x3B00 "menu tick handler", 0x2B2E "region helper", 0x610E "handled
     natively in SDL2" -- all were real game logic).

Usage:
  python scripts/stub_audit.py            # report all findings
  python scripts/stub_audit.py --strict   # exit 1 if any HIGH finding

Heuristic, not proof: every finding means "read the asm before trusting the
label" (use scripts/asmq.py fn/classify), not "this is definitely wrong".
"""

import argparse
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")
DIS = os.path.join(ROOT, "disassembly")
ENFORCED = ["seg1.cpp", "seg2.cpp", "seg4.cpp", "seg5.cpp", "seg7.cpp",
            "seg8.cpp", "added_mechanics.cpp"]

FUNC_DEF_RE = re.compile(
    r"^(?:static\s+|inline\s+)*"
    r"(?:void|int8_t|int16_t|int32_t|int64_t|uint8_t|uint16_t|uint32_t|uint64_t|"
    r"bool|char|int|long|short|float|double|size_t|intptr_t|Handle|RgnHandle|"
    r"WindowPtr|DialogPtr|GrafPtr|Ptr|OSErr|OSType|Boolean|SInt\d*|UInt\d*)"
    r"\s+([A-Za-z_][A-Za-z0-9_:]*)\s*\([^;]*\)\s*\{?\s*$")

ASM_SRC_RE = re.compile(
    r"//\s*ASM-SRC\s*:\s*CODE_(\d+)\.asm:(?:0x([0-9A-Fa-f]+)-0x([0-9A-Fa-f]+)|(\d+)-(\d+))")
MARKER_ANY_RE = re.compile(
    r"//\s*(ASM-SRC|PLATFORM-ADAPT|FABRICATION|STUB)\b")

SUSPECT_PROSE = re.compile(
    r"simplif|for now|handled natively|placeholder|approximat|not implement|"
    r"\bTODO\b|\bFIXME\b|omitted|skipping|partial(?:ly)? translat", re.IGNORECASE)

LOOKBACK = 60


def load_instruction_counts():
    """{(seg, asm_offset_lo, asm_offset_hi) coverage via a sorted per-seg offset list}"""
    with open(os.path.join(DIS, "instructions.json"), encoding="utf-8") as f:
        ins = json.load(f)
    per_seg = {}
    for i in ins:
        per_seg.setdefault(i["segment"], []).append(i["offset"])
    for v in per_seg.values():
        v.sort()
    return per_seg


def insn_count(per_seg, seg, lo, hi):
    import bisect
    offs = per_seg.get(seg, [])
    return bisect.bisect_left(offs, hi) - bisect.bisect_left(offs, lo)


def load_functions_index():
    """name fragments -> (seg, start, end). Covers func_segN_0xXXXX and func_jtNNN."""
    with open(os.path.join(DIS, "functions.json"), encoding="utf-8") as f:
        funcs = json.load(f)
    idx = {}
    for f in funcs:
        seg, lo, hi = f["segment"], f["start_offset"], f["end_offset"]
        idx[f"func_seg{seg}_0x{lo:04X}".lower()] = (seg, lo, hi)
        if f.get("in_jump_table") and f.get("jt_index") is not None:
            idx[f"func_jt{f['jt_index']:03d}"] = (seg, lo, hi)
    return idx


def extract_body(lines, def_idx):
    """Return (body_lines, code_line_count) by brace counting from the def line."""
    depth, started, body = 0, False, []
    for j in range(def_idx, len(lines)):
        line = lines[j]
        depth += line.count("{") - line.count("}")
        if "{" in line:
            started = True
        if started:
            body.append(line)
        if started and depth <= 0:
            break
    code = [l for l in body
            if l.strip() and not l.strip().startswith("//") and l.strip() not in "{}"]
    return body, len(code)


def find_marker_lines(lines, def_idx):
    out = []
    start = max(0, def_idx - LOOKBACK)
    for j in range(def_idx - 1, start - 1, -1):
        # stop at the previous function (its def line or its closing brace)
        if j < def_idx - 1 and (FUNC_DEF_RE.match(lines[j]) or
                                re.match(r"^\}\s*$", lines[j])):
            break
        if MARKER_ANY_RE.search(lines[j]):
            out.append(lines[j].strip())
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--strict", action="store_true", help="exit 1 on HIGH findings")
    ap.add_argument("--min-ratio", type=float, default=4.0,
                    help="flag when asm_insns / cpp_code_lines exceeds this (default 4)")
    ap.add_argument("--min-asm-bytes", type=int, default=96,
                    help="STUB/ADAPT with at least this much real asm gets flagged")
    args = ap.parse_args()

    per_seg = load_instruction_counts()
    fn_index = load_functions_index()
    findings = []  # (severity, file, line, name, message)

    for fname in ENFORCED:
        path = os.path.join(SRC, fname)
        if not os.path.exists(path):
            continue
        with open(path, encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()
        for i, line in enumerate(lines):
            s = line.strip()
            if s.startswith("//") or s.endswith(";"):
                continue
            m = FUNC_DEF_RE.match(line)
            if not m:
                continue
            name = m.group(1)
            markers = find_marker_lines(lines, i)
            marker_text = " | ".join(markers)
            body, ncode = extract_body(lines, i)
            body_text = "\n".join(body)

            # explicit suppression: `// stub-audit: ok <reason>` near the marker
            # or in the body silences findings for this function
            if "stub-audit: ok" in marker_text or "stub-audit: ok" in body_text or \
               any("stub-audit: ok" in lines[j] for j in range(max(0, i - LOOKBACK), i)):
                continue

            asm_m = ASM_SRC_RE.search(marker_text)
            if asm_m:
                seg = int(asm_m.group(1))
                if asm_m.group(2):  # hex address range
                    lo, hi = int(asm_m.group(2), 16), int(asm_m.group(3), 16)
                    n_ins = insn_count(per_seg, seg, lo, hi)
                else:               # line range in the .asm listing: ~1 insn/line
                    n_ins = int(asm_m.group(5)) - int(asm_m.group(4))
                if ncode > 0 and n_ins > 30 and n_ins / ncode > args.min_ratio:
                    findings.append(("HIGH", fname, i + 1, name,
                        f"ASM-SRC cites ~{n_ins} asm instructions but body has only "
                        f"{ncode} code lines (ratio {n_ins/ncode:.1f}) -- possible "
                        f"stub-as-translation; read the asm (asmq fn)"))
                sus = SUSPECT_PROSE.search(body_text)
                if sus:
                    findings.append(("HIGH", fname, i + 1, name,
                        f"ASM-SRC body contains suspect prose '{sus.group(0)}' -- "
                        f"verify the cited range is fully translated"))
            elif re.search(r"//\s*(STUB|PLATFORM-ADAPT)", marker_text):
                key = name.lower() if name.lower().startswith("func_seg") else name
                loc = fn_index.get(key) or fn_index.get(name)
                if loc:
                    seg, lo, hi = loc
                    size = hi - lo
                    if size >= args.min_asm_bytes:
                        findings.append(("HIGH" if "STUB" in marker_text else "MED",
                            fname, i + 1, name,
                            f"marked {'STUB' if 'STUB' in marker_text else 'PLATFORM-ADAPT'} "
                            f"but CODE_{seg} 0x{lo:04X}-0x{hi:04X} has {size} bytes of real "
                            f"asm -- mislabeled-stub candidate (3 prior cases: 0x3B00, "
                            f"0x2B2E, 0x610E); run asmq classify before trusting the label"))
            elif not markers:
                pass  # check_asm_src.py owns unmarked-function enforcement

    sev_rank = {"HIGH": 0, "MED": 1}
    findings.sort(key=lambda x: (sev_rank[x[0]], x[1], x[2]))
    for sev, fname, ln, name, msg in findings:
        print(f"[{sev}] {fname}:{ln} {name}\n       {msg}")
    high = sum(1 for f in findings if f[0] == "HIGH")
    print(f"\n{len(findings)} findings ({high} HIGH). "
          f"Each means 'read the asm before trusting the label', not 'definitely wrong'.")
    if args.strict and high:
        sys.exit(1)


if __name__ == "__main__":
    main()
