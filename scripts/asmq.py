#!/usr/bin/env python3
"""
asmq.py -- token-efficient query CLI over the disassembly artifacts.

Answers the questions agents otherwise answer by reading 300KB+ .asm files
or hand-decoding hex (the main source of transcription bugs). All output is
compact and deterministic. Addresses are ASM-FRAME offsets (post 4-byte
CODE header), same convention as the .asm listings and the diff harness.

USAGE
  python scripts/asmq.py fn <target>              print a function's asm listing
  python scripts/asmq.py range <seg> <lo> <hi>    print asm for [lo,hi) in a segment
  python scripts/asmq.py classify <target>        leaf? traps? args? stores summary
  python scripts/asmq.py stores <target>          every A5/pointer store (probe source)
  python scripts/asmq.py reads <target>           every A5 read (fuzz-input source)
  python scripts/asmq.py probes <target>          emit C++ probe-table skeleton
  python scripts/asmq.py table <seg> <off> <n> [--width b|w|l] [--signed] [--cpp NAME]
                                                  dump literal data from CODE_N.bin
  python scripts/asmq.py jt <value>               resolve JT: a5-disp (e.g. 0x232),
                                                  index (e.g. 66), or function offset
  python scripts/asmq.py leaves [--seg N]         classify every function; list leaves
  python scripts/asmq.py calls <target>           outgoing calls (from call_graph.json)
  python scripts/asmq.py callers <target>         incoming calls
  python scripts/asmq.py find <regex> [--seg N]   grep instructions (mnemonic + ops)

  <target> forms: func_seg5_0x3B00 | func_jt066 | jt66 | 5:0x3B00 | 5:3B00
  All hex accepted with or without 0x.

EXAMPLES
  python scripts/asmq.py classify func_jt066
  python scripts/asmq.py table 5 0x6210 127 --width w --signed --cpp kKeyTable1
  python scripts/asmq.py jt 0x232          -> JT#66 -> seg5 0x3B00
  python scripts/asmq.py find "movep" --seg 8
"""

import argparse
import json
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIS = os.path.join(ROOT, "disassembly")
BIN_DIR = os.path.join(ROOT, "resources", "code")

# ---------------------------------------------------------------- loading

_cache = {}


def load(name):
    if name not in _cache:
        with open(os.path.join(DIS, name), encoding="utf-8") as f:
            _cache[name] = json.load(f)
    return _cache[name]


def instructions(seg=None):
    ins = load("instructions.json")
    if seg is None:
        return ins
    return [i for i in ins if i["segment"] == seg]


def functions():
    return load("functions.json")


def jumptable():
    path = os.path.join(BIN_DIR, "CODE_0_jumptable.json")
    if "jt" not in _cache:
        with open(path, encoding="utf-8") as f:
            _cache["jt"] = json.load(f)
    return _cache["jt"]


# ---------------------------------------------------------------- targets


def parse_int(s):
    s = s.strip().lower().lstrip("$")
    return int(s, 16) if (s.startswith("0x") or re.search(r"[a-f]", s)) else int(s, 0)


def parse_hex(s):
    s = s.strip().lower().lstrip("$")
    if s.startswith("0x"):
        s = s[2:]
    return int(s, 16)


def resolve_target(target):
    """Return (segment, start_offset, end_offset, label)."""
    t = target.strip()
    m = re.match(r"^(?:func_)?seg(\d+)[_:](?:0x)?([0-9a-fA-F]+)$", t)
    if not m:
        m = re.match(r"^(\d+):(?:0x)?([0-9a-fA-F]+)$", t)
    if m:
        seg, off = int(m.group(1)), int(m.group(2), 16)
        return locate(seg, off)
    m = re.match(r"^(?:func_)?jt0*(\d+)$", t)
    if m:
        idx = int(m.group(1))
        for e in jumptable()["entries"]:
            if e["index"] == idx:
                return locate(e["segment"], e["offset"])
        die(f"JT index {idx} not in CODE_0_jumptable.json")
    die(f"cannot parse target '{target}' (try func_seg5_0x3B00, func_jt066, or 5:0x3B00)")


def locate(seg, off):
    """Find the function containing (seg, off) in functions.json."""
    best = None
    for f in functions():
        if f["segment"] == seg and f["start_offset"] <= off < f["end_offset"]:
            best = f
            break
    if best is None:
        die(f"no function contains seg{seg} offset 0x{off:04X} (check functions.json)")
    label = f"func_seg{seg}_0x{best['start_offset']:04X}"
    if best.get("jt_index") is not None and best.get("in_jump_table"):
        label += f" (= func_jt{best['jt_index']:03d})"
    if off != best["start_offset"]:
        label += f"  [note: 0x{off:04X} is INSIDE this function, not its entry]"
    return best["segment"], best["start_offset"], best["end_offset"], label


def die(msg):
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(2)


# ---------------------------------------------------------------- asm slicing


def ins_in_range(seg, lo, hi):
    return [i for i in instructions(seg) if lo <= i["offset"] < hi]


def fmt_ins(i):
    trap = f"   ; {i['trap_name']}" if i.get("is_trap") and i.get("trap_name") else ""
    note = moveq_note(i)
    return f"  {i['offset']:06X}:  {i['bytes']:<12}  {i['mnemonic']} {i.get('op_str','')}{trap}{note}"


def moveq_note(i):
    """Annotate moveq #$NN with NN >= 0x80 -- the classic sign-extension trap."""
    if i["mnemonic"] != "moveq":
        return ""
    m = re.match(r"#\$([0-9a-f]+),", i.get("op_str", ""))
    if m:
        v = int(m.group(1), 16)
        if v >= 0x80:
            return f"   ; SIGNED: moveq #$%x = %d (0xFFFFFF%02X) -- NOT +%d" % (v, v - 0x100, v, v)
    return ""


# ---------------------------------------------------------------- EA analysis

# a5-relative EA forms produced by the disassembler:
#   -$30be(a5)   $6c(a5)   (a5)   (a5, d1.w)   -$2c3c(a5, d0.w)
A5_EA = re.compile(
    r"^(?:(-?\$[0-9a-f]+))?\(a5(?:,\s*([ad]\d\.[wl]))?\)$"
)
PTR_EA = re.compile(
    r"^(?:(-?\$[0-9a-f]+))?\((a[0-4])(?:,\s*([ad]\d\.[wl]))?\)([+]?)$|^-\((a[0-4])\)$"
)

WRITE_MNEMONICS = {"move", "movea", "movem", "clr", "st", "sf", "sne", "seq", "sgt", "slt",
                   "sge", "sle", "shi", "sls", "scc", "scs", "spl", "smi", "svc", "svs"}
RMW_MNEMONICS = {"add", "addi", "addq", "sub", "subi", "subq", "and", "andi",
                 "or", "ori", "eor", "eori", "not", "neg", "negx", "bset",
                 "bclr", "bchg", "asl", "asr", "lsl", "lsr", "rol", "ror",
                 "roxl", "roxr", "addx", "subx", "tas"}


def base_mnemonic(m):
    return m.split(".")[0]


def width_of(m):
    return {"b": 1, "w": 2, "l": 4}.get(m.split(".")[-1] if "." in m else "", None)


def split_ops(op_str):
    """Split operands on top-level commas (commas inside parens belong to EAs)."""
    ops, depth, cur = [], 0, ""
    for ch in op_str:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            ops.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        ops.append(cur.strip())
    return ops


def disp_value(disp_str):
    if not disp_str:
        return 0
    neg = disp_str.startswith("-")
    v = int(disp_str.lstrip("-").lstrip("$"), 16)
    return -v if neg else v


def classify_access(ins, want_writes):
    """Yield dicts describing A5 / pointer accesses in one instruction."""
    base = base_mnemonic(ins["mnemonic"])
    ops = split_ops(ins.get("op_str", ""))
    if not ops:
        return
    width = width_of(ins["mnemonic"])
    is_write = base in WRITE_MNEMONICS or base in RMW_MNEMONICS
    rmw = base in RMW_MNEMONICS
    # destination = last operand; sources = the rest
    for pos, op in enumerate(ops):
        is_dest = (pos == len(ops) - 1) and len(ops) > 1
        if len(ops) == 1:
            is_dest = is_write  # single-operand write like clr/not/neg/st
        m5 = A5_EA.match(op)
        if m5:
            disp, index = disp_value(m5.group(1)), m5.group(2)
            acc_is_write = is_dest and is_write
            if want_writes and acc_is_write:
                yield {"kind": "a5", "disp": disp, "index": index, "width": width,
                       "rmw": rmw, "ins": ins}
            if not want_writes and (not acc_is_write or rmw):
                yield {"kind": "a5", "disp": disp, "index": index, "width": width,
                       "rmw": rmw, "ins": ins}
            continue
        mp = PTR_EA.match(op)
        if mp and is_dest and is_write and want_writes:
            yield {"kind": "ptr", "reg": mp.group(2) or mp.group(5),
                   "disp": disp_value(mp.group(1)), "width": width, "rmw": rmw,
                   "ins": ins}


def a5_leas(body):
    """Find `lea $disp(a5), aN` / `movea.l #imm-free a5 EA, aN` in a body.
    Returns [(offset, disp, reg)]."""
    out = []
    for i in body:
        if base_mnemonic(i["mnemonic"]) not in ("lea", "movea"):
            continue
        ops = split_ops(i.get("op_str", ""))
        if len(ops) != 2:
            continue
        m5 = A5_EA.match(ops[0])
        m_reg = re.match(r"^(a[0-4])$", ops[1])
        if m5 and m_reg and base_mnemonic(i["mnemonic"]) == "lea":
            out.append((i["offset"], disp_value(m5.group(1)), m_reg.group(1)))
    return out


def collect(seg, lo, hi, want_writes):
    out = []
    for i in ins_in_range(seg, lo, hi):
        out.extend(classify_access(i, want_writes))
    return out


# ---------------------------------------------------------------- commands


def cmd_fn(args):
    seg, lo, hi, label = resolve_target(args.target)
    print(f"; {label}  CODE_{seg}  0x{lo:04X}-0x{hi:04X}  ({hi - lo} bytes)")
    for i in ins_in_range(seg, lo, hi):
        print(fmt_ins(i))


def cmd_range(args):
    seg, lo, hi = args.seg, parse_hex(args.lo), parse_hex(args.hi)
    print(f"; CODE_{seg}  0x{lo:04X}-0x{hi:04X}")
    for i in ins_in_range(seg, lo, hi):
        print(fmt_ins(i))


def jt_from_disp(disp):
    """jsr $XX(a5) -> JT index via (XX - 0x22) / 8."""
    if disp < 0x22 or (disp - 0x22) % 8:
        return None
    return (disp - 0x22) // 8


def cmd_classify(args):
    seg, lo, hi, label = resolve_target(args.target)
    body = ins_in_range(seg, lo, hi)
    print(f"{label}  CODE_{seg} 0x{lo:04X}-0x{hi:04X}  {hi-lo} bytes, {len(body)} instructions")

    # leaf check
    calls, traps = [], []
    for i in body:
        b = base_mnemonic(i["mnemonic"])
        if b in ("jsr", "bsr"):
            tgt = i.get("op_str", "")
            m = re.match(r"^\$([0-9a-f]+)\(a5\)$", tgt)
            if m:
                idx = jt_from_disp(int(m.group(1), 16))
                tgt += f"  -> JT#{idx}" if idx is not None else ""
            calls.append((i["offset"], i["mnemonic"], tgt))
        if i.get("is_trap"):
            traps.append((i["offset"], i.get("trap_name", i.get("op_str"))))
    leaf = not calls and not traps
    print(f"  leaf: {'YES' if leaf else 'NO'}")
    for off, mn, tgt in calls:
        print(f"    call  {off:06X}: {mn} {tgt}")
    for off, name in traps:
        print(f"    trap  {off:06X}: {name}")

    # prologue / arg ABI
    print("  prologue:")
    for i in body[:6]:
        print(f"    {fmt_ins(i).strip()}")
    arg_reads = sorted({m.group(0) for i in body
                        for m in [re.search(r"\$([8-9a-f]|[0-9a-f]{2})\(a6\)", i.get("op_str", ""))]
                        if m})
    if arg_reads:
        print(f"  stacked-arg reads (a6-relative >= $8): {', '.join(arg_reads)}")
    else:
        print("  stacked-arg reads: none found")

    # return value: does anything write d0 near the end?
    tail = body[-8:]
    d0w = [i for i in tail if re.search(r",\s*d0$", i.get("op_str", "")) or
           (i["mnemonic"] == "moveq" and i.get("op_str", "").endswith("d0"))]
    print(f"  d0 written in last 8 insns: {'yes -- possible value-returner' if d0w else 'no'}")

    # store surface
    a5w = collect(seg, lo, hi, True)
    direct = sorted({w["disp"] for w in a5w if w["kind"] == "a5" and not w["index"]})
    indexed = sorted({w["disp"] for w in a5w if w["kind"] == "a5" and w["index"]})
    ptr = [w for w in a5w if w["kind"] == "ptr"]
    print(f"  A5 direct stores: {len(direct)} distinct offsets")
    print(f"  A5 indexed stores (base+reg -- array writes): {len(indexed)} distinct bases")
    if ptr:
        regs = sorted({w["reg"] for w in ptr})
        leas = a5_leas(body)
        print(f"  POINTER stores through {', '.join(regs)}: {len(ptr)}")
        for reg in regs:
            srcs = [l for l in leas if l[2] == reg]
            if srcs:
                for off, disp, _ in srcs:
                    sign = "-" if disp < 0 else "+"
                    print(f"    {reg} <- lea A5{sign}0x{abs(disp):04X} @ {off:06X}"
                          f"  -- A5-VISIBLE: probe base {disp:#x} (find stride/index in asm)")
            else:
                print(f"    {reg} <- NOT from an A5 lea in this range -- caller pointer "
                      f"or handle; field-wise A5 diff CANNOT see these writes")
    lea_regs = {l[2] for l in a5_leas(body)}
    opaque_ptr = [w for w in ptr if w["reg"] not in lea_regs]
    if not leaf:
        print("  verdict: NOT coverable yet (non-leaf; needs trap stubs/co-emulation)")
    elif (direct or indexed or (ptr and not opaque_ptr)):
        extra = " (pointer stores are all lea-backed = A5-visible)" if ptr and not opaque_ptr else ""
        print(f"  verdict: HARNESS-COVERABLE (leaf, A5-visible writes){extra}")
    elif d0w and not opaque_ptr:
        print("  verdict: value-returner -- cover via the d0 return-diff path")
    else:
        print("  verdict: inspect manually (opaque pointer writes or no visible surface)")


def access_lines(accs):
    seen = {}
    for w in accs:
        key = (w["kind"], w.get("disp"), w.get("index"), w.get("reg"), w["width"])
        seen.setdefault(key, []).append(w["ins"])
    for (kind, disp, index, reg, width), inss in sorted(
            seen.items(), key=lambda kv: (kv[0][0], kv[0][1] if kv[0][1] is not None else 0)):
        wname = {1: ".b", 2: ".w", 4: ".l", None: ".?"}[width]
        offs = ",".join(f"{i['offset']:06X}" for i in inss[:6])
        more = f" (+{len(inss)-6} more)" if len(inss) > 6 else ""
        if kind == "a5":
            idx = f" + {index}" if index else ""
            sign = "-" if disp < 0 else ""
            yield f"  A5{sign}0x{abs(disp):04X}{idx}{wname}  @ {offs}{more}   ; {inss[0]['mnemonic']} {inss[0].get('op_str','')}"
        else:
            d = ("" if not disp else
                 f"+0x{disp:X}" if disp > 0 else f"-0x{-disp:X}")
            yield f"  ({reg}){d}{wname}  PTR  @ {offs}{more}"


def cmd_stores(args):
    seg, lo, hi, label = resolve_target(args.target)
    print(f"; stores in {label}")
    for line in access_lines(collect(seg, lo, hi, True)):
        print(line)


def cmd_reads(args):
    seg, lo, hi, label = resolve_target(args.target)
    print(f"; A5 reads in {label} (fuzz-input candidates)")
    for line in access_lines(collect(seg, lo, hi, False)):
        print(line)


def cmd_probes(args):
    seg, lo, hi, label = resolve_target(args.target)
    accs = collect(seg, lo, hi, True)
    direct = sorted({(w["disp"], w["width"]) for w in accs if w["kind"] == "a5" and not w["index"]})
    indexed = sorted({(w["disp"], w["width"], w["index"]) for w in accs if w["kind"] == "a5" and w["index"]})
    name = re.sub(r"\W", "_", label.split()[0])
    print(f"// probes for {label} -- generated by asmq.py; VERIFY against the asm,")
    print(f"// then prove each probe bites by injection (first-try 0/N is a red flag)")
    print(f"static std::vector<Probe> probes_{name}() {{")
    print("    std::vector<Probe> p;")
    for disp, width in direct:
        w = {1: 1, 2: 2, 4: 4, None: 2}[width]
        print(f"    p.push_back({{ {disp:#x}, {w} }});  // direct store")
    for disp, width, index in indexed:
        w = {1: 1, 2: 2, 4: 4, None: 2}[width]
        print(f"    // INDEXED base {disp:#x} + {index} (width {w}): expand over the")
        print(f"    //   full slot range -- find the stride and count in the asm loop")
    print("    return p;")
    print("}")
    ptr = [w for w in accs if w["kind"] == "ptr"]
    if ptr:
        print("// WARNING: pointer stores exist (see `asmq stores`); if the pointer is")
        print("// an A5 lea the probes above are INCOMPLETE -- trace each lea manually.")


def cmd_table(args):
    path = os.path.join(BIN_DIR, f"CODE_{args.seg}.bin")
    with open(path, "rb") as f:
        data = f.read()
    off = parse_hex(args.off) + 4  # asm frame -> file byte (4-byte CODE header)
    wmap = {"b": (1, "B", "b"), "w": (2, "H", "h"), "l": (4, "I", "i")}
    size, ufmt, sfmt = wmap[args.width]
    fmt = ">" + (sfmt if args.signed else ufmt)
    vals = [struct.unpack_from(fmt, data, off + k * size)[0] for k in range(args.n)]
    ctype = {"b": "int8_t" if args.signed else "uint8_t",
             "w": "int16_t" if args.signed else "uint16_t",
             "l": "int32_t" if args.signed else "uint32_t"}[args.width]
    print(f"// CODE_{args.seg} asm-offset 0x{off-4:04X}, {args.n} x .{args.width}"
          f" ({'signed' if args.signed else 'unsigned'}, big-endian)")
    if args.cpp:
        print(f"static const {ctype} {args.cpp}[{args.n}] = {{")
        for k in range(0, args.n, 8):
            row = ", ".join(f"{v:#x}" if not args.signed else str(v) for v in vals[k:k+8])
            print(f"    {row},")
        print("};")
    else:
        for k in range(0, args.n, 8):
            row = "  ".join((f"{v:#06x}" if args.width == "w" else
                             f"{v:#04x}" if args.width == "b" else f"{v:#010x}")
                            if not args.signed else f"{v:6d}" for v in vals[k:k+8])
            print(f"  +{k*size:04X}: {row}")


def cmd_jt(args):
    v = parse_int(args.value)
    entries = jumptable()["entries"]
    # try as a5 displacement first (jsr $XX(a5))
    idx = jt_from_disp(v)
    rows = []
    if idx is not None and any(e["index"] == idx for e in entries):
        rows.append((idx, f"as a5-disp $%X" % v))
    if any(e["index"] == v for e in entries):
        rows.append((v, "as JT index"))
    if not rows:
        die(f"{args.value}: neither a valid a5 displacement nor a JT index")
    for idx, how in rows:
        e = next(e for e in entries if e["index"] == idx)
        disp = idx * 8 + 0x22
        print(f"JT#{idx:03d} ({how}): jsr ${disp:X}(a5) -> CODE_{e['segment']} "
              f"0x{e['offset']:04X} = func_seg{e['segment']}_0x{e['offset']:04X}"
              f"{' [INVALID entry]' if not e.get('valid') else ''}")


def cmd_leaves(args):
    rows = []
    for f in functions():
        if args.seg and f["segment"] != args.seg:
            continue
        seg, lo, hi = f["segment"], f["start_offset"], f["end_offset"]
        body = ins_in_range(seg, lo, hi)
        if not body:
            continue
        has_call = any(base_mnemonic(i["mnemonic"]) in ("jsr", "bsr") for i in body)
        has_trap = any(i.get("is_trap") for i in body)
        if has_call or has_trap:
            continue
        a5w = collect(seg, lo, hi, True)
        nd = len({w["disp"] for w in a5w if w["kind"] == "a5" and not w["index"]})
        ni = len({w["disp"] for w in a5w if w["kind"] == "a5" and w["index"]})
        lea_regs = {l[2] for l in a5_leas(body)}
        ptr_writes = [w for w in a5w if w["kind"] == "ptr"]
        nl = len([w for w in ptr_writes if w["reg"] in lea_regs])
        np_ = len(ptr_writes) - nl
        ni += 1 if nl else 0  # lea-backed records are a5-visible like indexed stores
        d0w = any(re.search(r",\s*d0$", i.get("op_str", "")) or
                  (i["mnemonic"] == "moveq" and i.get("op_str", "").endswith("d0"))
                  for i in body[-8:])
        rows.append((seg, lo, hi, nd, ni, np_, d0w,
                     f.get("jt_index") if f.get("in_jump_table") else None))
    print("seg  start   end     a5dir a5idx ptrW  d0tail  jt    name")
    for seg, lo, hi, nd, ni, np_, d0w, jt in sorted(rows):
        jts = f"jt{jt:03d}" if jt is not None else "-"
        print(f"  {seg}  0x{lo:04X}  0x{hi:04X}  {nd:4d}  {ni:4d}  {np_:4d}  "
              f"{'yes' if d0w else ' no'}   {jts:6s}func_seg{seg}_0x{lo:04X}")
    print(f"{len(rows)} leaf functions (no jsr/bsr/A-traps).")
    print("coverable now: ptrW==0 and (a5dir+a5idx>0 -> footprint diff | d0tail -> return diff)")


def cmd_calls(args):
    seg, lo, hi, label = resolve_target(args.target)
    g = load("call_graph.json")["functions"]
    key = None
    for k, v in g.items():
        if v["segment"] == seg and v["start_offset"] == lo:
            key = k
            break
    if key is None:
        die(f"{label} not in call_graph.json")
    f = g[key]
    which = "called_by" if args.mode == "callers" else "calls_made"
    items = f.get(which, [])
    print(f"{label}: {len(items)} {which}")
    for c in items:
        if isinstance(c, dict):
            print(f"  {c.get('type','?'):14s} {c.get('to') or c.get('from','?')}")
        else:
            print(f"  {c}")


def cmd_find(args):
    rx = re.compile(args.regex, re.IGNORECASE)
    n = 0
    for i in instructions(args.seg):
        text = f"{i['mnemonic']} {i.get('op_str','')}"
        if rx.search(text) or (i.get("trap_name") and rx.search(i["trap_name"])):
            seg, lo, hi, label = (None, None, None, None)
            try:
                seg, lo, hi, label = locate(i["segment"], i["offset"])
                fn = f"func_seg{seg}_0x{lo:04X}"
            except SystemExit:
                fn = "(no function)"
            print(f"  seg{i['segment']} {i['offset']:06X}  {fn:24s} {text.strip()}"
                  f"{'  ; ' + i['trap_name'] if i.get('trap_name') else ''}")
            n += 1
            if n >= args.limit:
                print(f"  ... limit {args.limit} reached (use --limit)")
                break
    print(f"{n} matches")


# ---------------------------------------------------------------- main


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("fn"); s.add_argument("target"); s.set_defaults(f=cmd_fn)
    s = sub.add_parser("range")
    s.add_argument("seg", type=int); s.add_argument("lo"); s.add_argument("hi")
    s.set_defaults(f=cmd_range)
    s = sub.add_parser("classify"); s.add_argument("target"); s.set_defaults(f=cmd_classify)
    s = sub.add_parser("stores"); s.add_argument("target"); s.set_defaults(f=cmd_stores)
    s = sub.add_parser("reads"); s.add_argument("target"); s.set_defaults(f=cmd_reads)
    s = sub.add_parser("probes"); s.add_argument("target"); s.set_defaults(f=cmd_probes)
    s = sub.add_parser("table")
    s.add_argument("seg", type=int); s.add_argument("off"); s.add_argument("n", type=int)
    s.add_argument("--width", choices=["b", "w", "l"], default="w")
    s.add_argument("--signed", action="store_true")
    s.add_argument("--cpp", help="emit as C++ array with this name")
    s.set_defaults(f=cmd_table)
    s = sub.add_parser("jt"); s.add_argument("value"); s.set_defaults(f=cmd_jt)
    s = sub.add_parser("leaves"); s.add_argument("--seg", type=int); s.set_defaults(f=cmd_leaves)
    s = sub.add_parser("calls"); s.add_argument("target")
    s.set_defaults(f=cmd_calls, mode="calls")
    s = sub.add_parser("callers"); s.add_argument("target")
    s.set_defaults(f=cmd_calls, mode="callers")
    s = sub.add_parser("find"); s.add_argument("regex")
    s.add_argument("--seg", type=int); s.add_argument("--limit", type=int, default=100)
    s.set_defaults(f=cmd_find)

    args = p.parse_args()
    args.f(args)


if __name__ == "__main__":
    main()
