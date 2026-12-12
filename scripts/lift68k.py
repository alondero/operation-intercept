#!/usr/bin/env python3
"""Mechanical 68000 -> C++ lifter for the Operation Intercept CODE resources.

Every function in disassembly/functions.json is translated instruction by
instruction into C++ that runs against src/lifted/m68k_rt.h. Nothing is
interpreted at run time: branches become `goto`, calls become C++ calls,
A-traps become m68k_trap() calls. The output is checked against the Musashi
emulator by scripts/lift_diff.py, with no per-function test code.

    python scripts/lift68k.py show 5:0x36DC      # lifted C++ for one function
    python scripts/lift68k.py show func_jt059
    python scripts/lift68k.py gen --out build/lifted [--full-flags]
    python scripts/lift68k.py report             # units, entries, known gaps

`--full-flags` computes every condition code after every instruction (used by
the strict differential run). Without it, flag updates that no later
instruction can observe are dropped, which is what makes the output readable.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from trap_signatures import SIGNATURES
try:
    from atrap_table import resolve_trap
except Exception:  # pragma: no cover - names are cosmetic
    def resolve_trap(op):
        return "_Trap%04X" % op

X, N, Z, V, C = 16, 8, 4, 2, 1
ALL = 31
NZVC = N | Z | V | C
TYPES = {1: "uint8_t", 2: "uint16_t", 4: "uint32_t"}
SIGNED = {1: "int8_t", 2: "int16_t", 4: "int32_t"}
CONDS = [
    ("t", "true", 0), ("f", "false", 0),
    ("hi", "(!c.c && !c.z)", C | Z), ("ls", "(c.c || c.z)", C | Z),
    ("cc", "(!c.c)", C), ("cs", "(c.c)", C),
    ("ne", "(!c.z)", Z), ("eq", "(c.z)", Z),
    ("vc", "(!c.v)", V), ("vs", "(c.v)", V),
    ("pl", "(!c.n)", N), ("mi", "(c.n)", N),
    ("ge", "(c.n == c.v)", N | V), ("lt", "(c.n != c.v)", N | V),
    ("gt", "(!c.z && c.n == c.v)", N | Z | V), ("le", "(c.z || c.n != c.v)", N | Z | V),
]


class Unsupported(Exception):
    pass


def s8(v):
    return v - 0x100 if v & 0x80 else v


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def hexs(v):
    """Signed displacement as `+ 0x10` / `- 0x10`."""
    return ("- 0x%x" % -v) if v < 0 else ("+ 0x%x" % v)


class EA:
    """One decoded effective address."""

    def __init__(self, kind, reg=0, disp=0, idx=None, value=0, target=None):
        self.kind = kind      # dn an ind pi pd d16 idx absw absl pcd pcidx imm
        self.reg = reg
        self.disp = disp
        self.idx = idx        # (is_address_reg, reg, is_long)
        self.value = value    # immediate value or absolute address
        self.target = target  # segment offset for pc-relative modes

    @property
    def is_mem(self):
        return self.kind not in ("dn", "an", "imm")


class Stream:
    def __init__(self, data, offset):
        self.words = [int.from_bytes(data[i:i + 2], "big") for i in range(0, len(data) - 1, 2)]
        self.pos = 0
        self.offset = offset

    def word(self):
        if self.pos >= len(self.words):
            raise Unsupported("truncated")
        w = self.words[self.pos]
        self.pos += 1
        return w

    @property
    def here(self):
        return self.offset + self.pos * 2


def decode_ea(st, mode, reg, size):
    if mode == 0:
        return EA("dn", reg)
    if mode == 1:
        return EA("an", reg)
    if mode == 2:
        return EA("ind", reg)
    if mode == 3:
        return EA("pi", reg)
    if mode == 4:
        return EA("pd", reg)
    if mode == 5:
        return EA("d16", reg, s16(st.word()))
    if mode == 6:
        ext = st.word()
        if ext & 0x0100:
            raise Unsupported("68020 full extension word")
        return EA("idx", reg, s8(ext & 0xFF), idx=(bool(ext & 0x8000), (ext >> 12) & 7, bool(ext & 0x0800)))
    if reg == 0:
        return EA("absw", value=s16(st.word()) & 0xFFFFFFFF)
    if reg == 1:
        hi = st.word()
        return EA("absl", value=(hi << 16) | st.word())
    if reg == 2:
        base = st.here
        return EA("pcd", target=base + s16(st.word()))
    if reg == 3:
        base = st.here
        ext = st.word()
        if ext & 0x0100:
            raise Unsupported("68020 full extension word")
        return EA("pcidx", target=base + s8(ext & 0xFF),
                  idx=(bool(ext & 0x8000), (ext >> 12) & 7, bool(ext & 0x0800)))
    if reg == 4:
        if size == 1:
            return EA("imm", value=st.word() & 0xFF)
        if size == 2:
            return EA("imm", value=st.word())
        hi = st.word()
        return EA("imm", value=(hi << 16) | st.word())
    raise Unsupported("bad effective address")


SIZE_BITS = {0: 1, 1: 2, 2: 4}


def decode(data, offset):
    """Decode one instruction. Returns a dict; raises Unsupported."""
    st = Stream(data, offset)
    op = st.word()
    mode, reg = (op >> 3) & 7, op & 7
    r9 = (op >> 9) & 7
    top = op >> 12
    ins = None

    def ea(size, m=mode, r=reg):
        return decode_ea(st, m, r, size)

    if top in (0xA, 0xF):
        ins = dict(op="trap", word=op)
    elif top == 0:
        if op & 0x0100:
            if mode == 1:
                raise Unsupported("movep")
            kind = ["btst", "bchg", "bclr", "bset"][(op >> 6) & 3]
            ins = dict(op=kind, bit=EA("dn", r9), dst=ea(1))
        else:
            sel = r9
            if sel == 4:
                kind = ["btst", "bchg", "bclr", "bset"][(op >> 6) & 3]
                bit = EA("imm", value=st.word() & 0xFF)
                ins = dict(op=kind, bit=bit, dst=ea(1))
            elif sel == 7:
                raise Unsupported("moves")
            else:
                kind = ["or", "and", "sub", "add", None, "eor", "cmp"][sel]
                szb = (op >> 6) & 3
                if szb == 3:
                    raise Unsupported("bad immediate size")
                size = SIZE_BITS[szb]
                if mode == 7 and reg == 4:
                    if kind not in ("or", "and", "eor") or size != 1:
                        raise Unsupported("status register")
                    ins = dict(op="ccr_" + kind, value=st.word() & 0xFF)
                else:
                    src = decode_ea(st, 7, 4, size)
                    ins = dict(op=kind, size=size, src=src, dst=ea(size))
    elif top in (1, 2, 3):
        size = {1: 1, 3: 2, 2: 4}[top]
        src = ea(size)
        dmode = (op >> 6) & 7
        if dmode == 1:
            ins = dict(op="movea", size=size, src=src, reg=r9)
        else:
            ins = dict(op="move", size=size, src=src, dst=decode_ea(st, dmode, r9, size))
    elif top == 4:
        if op == 0x4E71:
            ins = dict(op="nop")
        elif op == 0x4E75:
            ins = dict(op="rts")
        elif op == 0x4E77:
            ins = dict(op="rtr")
        elif op in (0x4E70, 0x4E72, 0x4E73, 0x4E76, 0x4AFC):
            raise Unsupported("privileged or trapping opcode")
        elif (op & 0xFFF0) == 0x4E40:
            raise Unsupported("trap #n")
        elif (op & 0xFFF8) == 0x4E50:
            ins = dict(op="link", reg=reg, disp=s16(st.word()))
        elif (op & 0xFFF8) == 0x4E58:
            ins = dict(op="unlk", reg=reg)
        elif (op & 0xFFF0) == 0x4E60:
            raise Unsupported("move usp")
        elif (op & 0xFFC0) == 0x4E80:
            ins = dict(op="jsr", dst=ea(4))
        elif (op & 0xFFC0) == 0x4EC0:
            ins = dict(op="jmp", dst=ea(4))
        elif (op & 0xF1C0) == 0x41C0:
            ins = dict(op="lea", reg=r9, src=ea(4))
        elif (op & 0xF1C0) == 0x4180:
            raise Unsupported("chk")
        elif (op & 0xFFF8) == 0x4840:
            ins = dict(op="swap", reg=reg)
        elif (op & 0xFFC0) == 0x4840:
            ins = dict(op="pea", src=ea(4))
        elif (op & 0xFFB8) == 0x4880:
            ins = dict(op="ext", size=4 if op & 0x40 else 2, reg=reg)
        elif (op & 0xFB80) == 0x4880:
            size = 4 if op & 0x40 else 2
            mask = st.word()
            ins = dict(op="movem", size=size, mask=mask, to_reg=bool(op & 0x0400), ea=ea(size))
        else:
            szb = (op >> 6) & 3
            sel = (op >> 8) & 0xF
            if szb == 3:
                if sel == 0x4:
                    ins = dict(op="to_ccr", src=ea(2))
                elif sel == 0xA:
                    ins = dict(op="tas", dst=ea(1))
                else:
                    raise Unsupported("status register")
            else:
                size = SIZE_BITS[szb]
                kind = {0x0: "negx", 0x2: "clr", 0x4: "neg", 0x6: "not", 0xA: "tst"}.get(sel)
                if kind is None:
                    raise Unsupported("nbcd or unknown 0x4xxx")
                ins = dict(op=kind, size=size, dst=ea(size))
    elif top == 5:
        szb = (op >> 6) & 3
        if szb == 3:
            cc = (op >> 8) & 0xF
            if mode == 1:
                base = st.here
                ins = dict(op="dbcc", cc=cc, reg=reg, target=base + s16(st.word()))
            else:
                ins = dict(op="scc", cc=cc, dst=ea(1))
        else:
            size = SIZE_BITS[szb]
            ins = dict(op="subq" if op & 0x0100 else "addq", size=size, value=r9 or 8, dst=ea(size))
    elif top == 6:
        cc = (op >> 8) & 0xF
        base = st.here
        disp = s8(op & 0xFF)
        if disp == 0:
            disp = s16(st.word())
        elif disp == -1:
            raise Unsupported("32-bit branch")
        kind = "bra" if cc == 0 else "bsr" if cc == 1 else "bcc"
        ins = dict(op=kind, cc=cc, target=base + disp)
    elif top == 7:
        if op & 0x0100:
            raise Unsupported("bad moveq")
        ins = dict(op="moveq", reg=r9, value=s8(op & 0xFF) & 0xFFFFFFFF)
    elif top in (8, 9, 0xB, 0xC, 0xD):
        opmode = (op >> 6) & 7
        base = {8: "or", 9: "sub", 0xB: "cmp", 0xC: "and", 0xD: "add"}[top]
        if top in (8, 0xC) and opmode in (3, 7):
            kind = {(8, 3): "divu", (8, 7): "divs", (0xC, 3): "mulu", (0xC, 7): "muls"}[(top, opmode)]
            ins = dict(op=kind, reg=r9, src=ea(2))
        elif top in (9, 0xB, 0xD) and opmode in (3, 7):
            size = 2 if opmode == 3 else 4
            ins = dict(op=base + "a", size=size, reg=r9, src=ea(size))
        elif top == 0xC and (op & 0xF1F8) in (0xC140, 0xC148, 0xC188):
            ins = dict(op="exg", form=(op >> 3) & 0x1F, rx=r9, ry=reg)
        elif top in (8, 0xC) and (op & 0x01F0) == 0x0100:
            raise Unsupported("bcd")
        elif top == 0xB and opmode >= 4:
            size = SIZE_BITS[opmode - 4]
            if mode == 1:
                ins = dict(op="cmpm", size=size, rx=r9, ry=reg)
            else:
                ins = dict(op="eor", size=size, src=EA("dn", r9), dst=ea(size))
        elif top in (9, 0xD) and opmode >= 4 and mode in (0, 1):
            size = SIZE_BITS[opmode - 4]
            ins = dict(op=base + "x", size=size, rx=r9, ry=reg, mem=(mode == 1))
        elif opmode < 3:
            size = SIZE_BITS[opmode]
            ins = dict(op=base, size=size, src=ea(size), dst=EA("dn", r9))
        else:
            size = SIZE_BITS[opmode - 4]
            ins = dict(op=base, size=size, src=EA("dn", r9), dst=ea(size))
    elif top == 0xE:
        names = ["as", "ls", "rox", "ro"]
        left = bool(op & 0x0100)
        if ((op >> 6) & 3) == 3:
            if op & 0x0800:
                raise Unsupported("bitfield")
            kind = names[(op >> 9) & 3] + ("l" if left else "r")
            ins = dict(op="shift", kind=kind, size=2, count=EA("imm", value=1), dst=ea(2))
        else:
            size = SIZE_BITS[(op >> 6) & 3]
            kind = names[(op >> 3) & 3] + ("l" if left else "r")
            count = EA("dn", r9) if op & 0x20 else EA("imm", value=r9 or 8)
            ins = dict(op="shift", kind=kind, size=size, count=count, dst=EA("dn", reg))
    if ins is None:
        raise Unsupported("unknown opcode %04x" % op)
    if st.pos * 2 != len(data):
        raise Unsupported("length mismatch")
    return ins


# ---------------------------------------------------------------------------
# Program model
# ---------------------------------------------------------------------------
class Program:
    def __init__(self):
        rows = json.loads((ROOT / "disassembly/instructions.json").read_text())
        self.functions = json.loads((ROOT / "disassembly/functions.json").read_text())
        jt = json.loads((ROOT / "resources/code/CODE_0_jumptable.json").read_text())
        self.jt_header = jt["header"]
        self.jt = {e["index"]: (e["segment"], e["offset"]) for e in jt["entries"] if e.get("valid", True)}
        self.rows = defaultdict(dict)          # seg -> offset -> disassembly row (comments only)
        for r in rows:
            self.rows[r["segment"]][r["offset"]] = r
        # Raw code, without the 4-byte CODE resource header. Instruction
        # boundaries come from our own decoder, swept from each function
        # start, so a misaligned row in instructions.json cannot mislead us.
        self.code = {}
        for seg in sorted({f["segment"] for f in self.functions}):
            self.code[seg] = (ROOT / ("resources/code/CODE_%d.bin" % seg)).read_bytes()[4:]
        self.fn_of = {}                        # (seg, offset) -> function index
        self.fn_insns = []
        self.sweep = {}                        # (seg, offset) -> (length, decoded or None, reason)
        for i, f in enumerate(self.functions):
            seg, off, offs = f["segment"], f["start_offset"], []
            end = min(f["end_offset"], len(self.code[seg]))
            while off + 2 <= end:
                length, ins, why = self._decode_at(seg, off, end)
                self.sweep[(seg, off)] = (length, ins, why)
                self.fn_of[(seg, off)] = i
                offs.append(off)
                off += length
            self.fn_insns.append(offs)
        self.decoded = {}
        self.issues = []
        self.entries = {(f["segment"], f["start_offset"]) for f in self.functions}
        self._build_units()

    # -- decoding ---------------------------------------------------------
    def _decode_at(self, seg, off, end):
        code = self.code[seg]
        word = int.from_bytes(code[off:off + 2], "big")
        # Longest 68000 instruction is 10 bytes; the decoder reports how many
        # it consumed through the length check, so try each legal length.
        for length in (2, 4, 6, 8, 10):
            if off + length > end:
                break
            try:
                return length, decode(code[off:off + length], off), ""
            except Unsupported as e:
                why = str(e)
                if why not in ("truncated", "length mismatch"):
                    return 2, None, why
        return 2, None, "does not decode (opcode %04x)" % word

    def insn(self, seg, off):
        key = (seg, off)
        if key not in self.decoded:
            length, ins, why = self.sweep[key]
            ins = dict(ins) if ins else dict(op="unsupported", why=why)
            ins["seg"], ins["off"], ins["len"] = seg, off, length
            row = self.rows[seg].get(off)
            if row and len(row["bytes"]) == 2 * length:
                ins["text"] = (row["mnemonic"] + " " + row["op_str"]).strip()
            else:
                ins["text"] = "(bytes %s)" % self.code[seg][off:off + length].hex()
            self.decoded[key] = ins
        return self.decoded[key]

    def jt_target(self, disp):
        """`d16(a5)` -> (seg, offset) of the jump-table entry, or None."""
        rel = disp - self.jt_header["jt_offset"] - 2
        if rel >= 0 and rel % 8 == 0:
            return self.jt.get(rel // 8)
        return None

    @staticmethod
    def falls_through(ins):
        return ins["op"] not in ("rts", "rtr", "bra", "jmp", "unsupported")

    def static_target(self, ins):
        """Segment offset this instruction may branch to (not calls)."""
        if ins["op"] in ("bra", "bcc", "dbcc"):
            return ins["target"]
        if ins["op"] == "jmp" and ins["dst"].kind == "pcd":
            return ins["dst"].target
        return None

    def call_target(self, ins):
        if ins["op"] == "bsr":
            return (ins["seg"], ins["target"])
        if ins["op"] in ("jsr", "jmp"):
            d = ins["dst"]
            if d.kind == "pcd" and ins["op"] == "jsr":
                return (ins["seg"], d.target)
            if d.kind == "d16" and d.reg == 5:
                return self.jt_target(d.disp)
        return None

    # -- units --------------------------------------------------------------
    def _build_units(self):
        parent = list(range(len(self.functions)))

        def find(i):
            while parent[i] != i:
                parent[i] = parent[parent[i]]
                i = parent[i]
            return i

        for i, f in enumerate(self.functions):
            seg = f["segment"]
            offs = self.fn_insns[i]
            for o in offs:
                ins = self.insn(seg, o)
                t = self.static_target(ins)
                if t is not None and (seg, t) in self.fn_of:
                    parent[find(i)] = find(self.fn_of[(seg, t)])
                ct = self.call_target(ins)
                if ct is not None and ct in self.fn_of and ct not in self.entries:
                    self.entries.add(ct)   # call into the middle of a function
            if offs:
                last = self.insn(seg, offs[-1])
                nxt = (seg, last["off"] + last["len"])
                if self.falls_through(last) and nxt in self.fn_of:
                    parent[find(i)] = find(self.fn_of[nxt])
        groups = defaultdict(list)
        for i in range(len(self.functions)):
            groups[find(i)].append(i)
        self.units = []
        self.unit_of_fn = {}
        for members in groups.values():
            members.sort(key=lambda i: self.functions[i]["start_offset"])
            seg = self.functions[members[0]]["segment"]
            offs = sorted(o for m in members for o in self.fn_insns[m])
            unit = dict(seg=seg, members=members, offs=offs, start=offs[0] if offs else 0)
            unit["entries"] = sorted(o for o in offs if (seg, o) in self.entries)
            self.units.append(unit)
            for m in members:
                self.unit_of_fn[m] = unit
        self.units.sort(key=lambda u: (u["seg"], u["start"]))

    def name(self, seg, off):
        return "lifted_seg%d_0x%04x" % (seg, off)

    def jt_names(self, seg, off):
        return ["jt%03d" % i for i, t in sorted(self.jt.items()) if t == (seg, off)]

    # -- flag liveness ----------------------------------------------------
    def flag_effect(self, ins, entry_live):
        """(use, may_define, must_define, exits) for one instruction."""
        op = ins["op"]
        if op in ("move", "moveq", "tst", "and", "or", "eor", "not", "ext", "swap", "clr",
                  "mulu", "muls", "tas"):
            return 0, NZVC, NZVC
        if op in ("add", "sub", "neg", "addq", "subq"):
            if op in ("addq", "subq") and ins["dst"].kind == "an":
                return 0, 0, 0
            return 0, ALL, ALL
        if op in ("cmp", "cmpa", "cmpm"):
            return 0, NZVC, NZVC
        if op in ("addx", "subx", "negx"):
            return X | Z, ALL, X | N | V | C
        if op in ("btst", "bchg", "bclr", "bset"):
            return 0, Z, Z
        if op in ("divu", "divs"):
            return 0, NZVC, V
        if op == "shift":
            use = X if ins["kind"].startswith("rox") else 0
            if ins["kind"].startswith("ro"):
                return use, NZVC, NZVC
            return use, ALL, ALL if ins["count"].kind == "imm" else NZVC
        if op in ("bcc", "scc", "dbcc"):
            return CONDS[ins["cc"]][2], 0, 0
        if op in ("ccr_or", "ccr_and", "ccr_eor"):
            return ALL, ALL, ALL
        if op == "to_ccr":
            return 0, ALL, ALL
        if op in ("jsr", "bsr"):
            ct = self.call_target(ins)
            return (entry_live.get(ct, ALL) if ct in self.entries else ALL), 0, 0
        if op == "jmp":
            return ALL, 0, 0
        return 0, 0, 0

    def liveness(self, unit, entry_live):
        seg, offs = unit["seg"], unit["offs"]
        index = {o: i for i, o in enumerate(offs)}
        live_in = [0] * len(offs)
        live_out = [0] * len(offs)
        changed = True
        while changed:
            changed = False
            for i in range(len(offs) - 1, -1, -1):
                ins = self.insn(seg, offs[i])
                out = 0
                if ins["op"] in ("rts", "rtr", "jmp", "unsupported"):
                    out = ALL
                if self.falls_through(ins):
                    nxt = ins["off"] + ins["len"]
                    out |= live_in[index[nxt]] if nxt in index else ALL
                t = self.static_target(ins)
                if t is not None:
                    out |= live_in[index[t]] if t in index else ALL
                use, _may, must = self.flag_effect(ins, entry_live)
                new_in = use | (out & ~must)
                if out != live_out[i] or new_in != live_in[i]:
                    live_out[i], live_in[i] = out, new_in
                    changed = True
        return index, live_in, live_out

    def solve_entry_liveness(self):
        entry_live = {e: 0 for e in self.entries}
        changed = True
        while changed:
            changed = False
            for unit in self.units:
                index, live_in, _ = self.liveness(unit, entry_live)
                for o in unit["entries"]:
                    v = live_in[index[o]]
                    if entry_live[(unit["seg"], o)] != v:
                        entry_live[(unit["seg"], o)] = v
                        changed = True
        return entry_live


# ---------------------------------------------------------------------------
# C++ emission
# ---------------------------------------------------------------------------
class Emitter:
    # Deliberate mis-translations, used only to prove that the differential
    # harness notices a wrong lifter (`lift_diff.py --self-test`).
    MUTATIONS = ("sub-swap", "cond-ge", "ext-zero", "asr-lsr", "movea-nosext")

    def __init__(self, prog, full_flags=False, mutate=None):
        self.p = prog
        self.full = full_flags
        self.mutate = mutate
        self.entry_live = {} if full_flags else prog.solve_entry_liveness()

    # -- operand helpers ------------------------------------------------
    @staticmethod
    def idx_expr(idx):
        is_a, r, is_long = idx
        reg = "c.%s[%d]" % ("a" if is_a else "d", r)
        return reg if is_long else "(uint32_t)(int32_t)(int16_t)%s" % reg

    def addr(self, out, ea, size, name):
        """Emit the address computation of a memory operand into `name`."""
        k, r = ea.kind, ea.reg
        step = 2 if (size == 1 and r == 7) else size
        if k == "ind":
            out.append("uint32_t %s = c.a[%d];" % (name, r))
        elif k == "pi":
            out.append("uint32_t %s = c.a[%d]; c.a[%d] += %d;" % (name, r, r, step))
        elif k == "pd":
            out.append("c.a[%d] -= %d; uint32_t %s = c.a[%d];" % (r, step, name, r))
        elif k == "d16":
            out.append("uint32_t %s = c.a[%d] %s;" % (name, r, hexs(ea.disp)))
        elif k == "idx":
            out.append("uint32_t %s = c.a[%d] %s + %s;" % (name, r, hexs(ea.disp), self.idx_expr(ea.idx)))
        elif k in ("absw", "absl"):
            out.append("uint32_t %s = 0x%xu;" % (name, ea.value))
        elif k == "pcd":
            out.append("uint32_t %s = PC(0x%x);" % (name, ea.target))
        elif k == "pcidx":
            out.append("uint32_t %s = PC(0x%x) + %s;" % (name, ea.target, self.idx_expr(ea.idx)))
        else:
            raise Unsupported("address of " + k)

    def read(self, out, ea, size, name, addr_name=None):
        """Declare `name` holding the operand value. Returns the address name."""
        t = TYPES[size]
        if ea.kind == "dn":
            out.append("%s %s = (%s)c.d[%d];" % (t, name, t, ea.reg))
        elif ea.kind == "an":
            out.append("%s %s = (%s)c.a[%d];" % (t, name, t, ea.reg))
        elif ea.kind == "imm":
            out.append("%s %s = 0x%x;" % (t, name, ea.value & ((1 << (size * 8)) - 1)))
        else:
            addr_name = addr_name or name + "_ea"
            self.addr(out, ea, size, addr_name)
            out.append("%s %s = m68k_rd<%s>(%s);" % (t, name, t, addr_name))
            return addr_name
        return None

    @staticmethod
    def write(out, ea, size, addr_name, value):
        t = TYPES[size]
        if ea.kind == "dn":
            out.append("m68k_set<%s>(c.d[%d], %s);" % (t, ea.reg, value))
        elif ea.kind == "an":
            out.append("m68k_set<%s>(c.a[%d], %s);" % (t, ea.reg, value))
        else:
            out.append("m68k_wr<%s>(%s, %s);" % (t, addr_name, value))

    # -- one instruction --------------------------------------------------
    def emit(self, ins, unit_index, need, entry_guard):
        """Return C++ statements for one instruction."""
        p = self.p
        op = ins["op"]
        seg, off = ins["seg"], ins["off"]
        nxt = off + ins["len"]
        out = []
        size = ins.get("size", 0)
        t = TYPES.get(size)
        here = "PC(0x%x)" % off

        def goto(target):
            if target in unit_index:
                return "goto L_%04x;" % target
            return "m68k_wild(c, PC(0x%x), %s);" % (target, here)

        def call(target):
            if target in p.entries:
                return "m68k_push32(c, PC(0x%x)); %s(c);" % (nxt, p.name(*target))
            p.issues.append("%d:0x%04x calls undiscovered code at %s" % (seg, off, target))
            return "m68k_wild(c, M68K_SEG_BASE(%d) + 0x%x, %s);" % (target[0], target[1], here)

        def binary(kind, d, s):
            sym = {"add": "+", "sub": "-", "and": "&", "or": "|", "eor": "^"}[kind]
            if kind == "sub" and self.mutate == "sub-swap":
                d, s = s, d
            if kind in ("add", "sub"):
                if need:
                    return "m68k_%s<%s>(c, %s, %s)" % (kind, t, d, s)
                return "(%s)(%s %s %s)" % (t, d, sym, s)
            return "(%s)(%s %s %s)" % (t, d, sym, s)

        if op == "unsupported":
            out.append("m68k_unsupported(c, %s);" % here)
        elif op == "nop":
            pass
        elif op == "trap":
            out.append("m68k_trap(c, 0x%04X, %s); // %s" % (ins["word"], here, resolve_trap(ins["word"])))
        elif op == "move":
            self.read(out, ins["src"], size, "s")
            dst = ins["dst"]
            if dst.is_mem:
                self.addr(out, dst, size, "ea")
            self.write(out, dst, size, "ea", "s")
            if need:
                out.append("m68k_logic<%s>(c, s);" % t)
        elif op == "movea":
            self.read(out, ins["src"], size, "s")
            sext = "s" if size == 4 or self.mutate == "movea-nosext" else "(uint32_t)(int32_t)(int16_t)s"
            out.append("c.a[%d] = %s;" % (ins["reg"], sext))
        elif op == "moveq":
            out.append("c.d[%d] = 0x%xu;" % (ins["reg"], ins["value"]))
            if need:
                out.append("m68k_logic<uint32_t>(c, c.d[%d]);" % ins["reg"])
        elif op in ("add", "sub", "and", "or", "eor", "cmp", "addq", "subq"):
            kind = op[:3] if op in ("addq", "subq") else op
            dst = ins["dst"]
            if op in ("addq", "subq") and dst.kind == "an":
                out.append("c.a[%d] %s= %d;" % (dst.reg, "+" if kind == "add" else "-", ins["value"]))
            else:
                if op in ("addq", "subq"):
                    out.append("%s s = %d;" % (t, ins["value"]))
                else:
                    self.read(out, ins["src"], size, "s")
                ea_name = self.read(out, dst, size, "d", "ea")
                if kind in ("cmp", "sub") and op != "subq":
                    out.append("M68K_HINT(%d, d, s);" % size)
                if kind == "cmp":
                    if need:
                        out.append("m68k_cmp<%s>(c, d, s);" % t)
                    else:
                        out.append("(void)d; (void)s;")
                else:
                    out.append("%s r = %s;" % (t, binary(kind, "d", "s")))
                    self.write(out, dst, size, ea_name, "r")
                    if need and kind in ("and", "or", "eor"):
                        out.append("m68k_logic<%s>(c, r);" % t)
        elif op in ("adda", "suba", "cmpa"):
            self.read(out, ins["src"], size, "s")
            wide = "s" if size == 4 else "(uint32_t)(int32_t)(int16_t)s"
            if op == "cmpa":
                out.append("M68K_HINT(%d, c.a[%d], s);" % (size, ins["reg"]))
                if need:
                    out.append("m68k_cmp<uint32_t>(c, c.a[%d], %s);" % (ins["reg"], wide))
                else:
                    out.append("(void)s;")
            else:
                out.append("c.a[%d] %s= %s;" % (ins["reg"], "+" if op == "adda" else "-", wide))
        elif op == "cmpm":
            self.read(out, EA("pi", ins["ry"]), size, "s")
            self.read(out, EA("pi", ins["rx"]), size, "d")
            out.append("m68k_cmp<%s>(c, d, s);" % t if need else "(void)d; (void)s;")
        elif op in ("addx", "subx"):
            if ins["mem"]:
                self.read(out, EA("pd", ins["ry"]), size, "s")
                self.read(out, EA("pd", ins["rx"]), size, "d", "ea")
                out.append("m68k_wr<%s>(ea, m68k_%s<%s>(c, d, s));" % (t, op, t))
            else:
                out.append("m68k_set<%s>(c.d[%d], m68k_%s<%s>(c, (%s)c.d[%d], (%s)c.d[%d]));"
                           % (t, ins["rx"], op, t, t, ins["rx"], t, ins["ry"]))
        elif op in ("neg", "not", "negx", "clr", "tst"):
            dst = ins["dst"]
            ea_name = self.read(out, dst, size, "d", "ea")
            if op == "tst":
                out.append("M68K_HINT(%d, d, d ? 0 : 1);" % size)
                out.append("m68k_logic<%s>(c, d);" % t if need else "(void)d;")
            else:
                if op == "neg":
                    expr = "m68k_neg<%s>(c, d)" % t if need else "(%s)(0 - d)" % t
                elif op == "negx":
                    expr = "m68k_subx<%s>(c, 0, d)" % t
                elif op == "not":
                    expr = "(%s)~d" % t
                else:
                    expr = "0"
                    out.append("(void)d;")
                out.append("%s r = %s;" % (t, expr))
                self.write(out, dst, size, ea_name, "r")
                if need and op in ("not", "clr"):
                    out.append("m68k_logic<%s>(c, r);" % t)
        elif op == "tas":
            ea_name = self.read(out, ins["dst"], 1, "d", "ea")
            out.append("m68k_logic<uint8_t>(c, d);")
            self.write(out, ins["dst"], 1, ea_name, "(uint8_t)(d | 0x80)")
        elif op in ("btst", "bchg", "bclr", "bset"):
            dst = ins["dst"]
            self.read(out, ins["bit"], 1 if ins["bit"].kind == "imm" else 4, "n")
            if dst.kind == "dn":
                out.append("uint32_t m = 1u << (n & 31); uint32_t d = c.d[%d];" % dst.reg)
            else:
                ea_name = self.read(out, dst, 1, "d", "ea")
                out.append("uint8_t m = (uint8_t)(1u << (n & 7));")
            out.append("c.z = (d & m) == 0;")
            if op != "btst":
                expr = {"bchg": "d ^ m", "bclr": "d & ~m", "bset": "d | m"}[op]
                if dst.kind == "dn":
                    out.append("c.d[%d] = %s;" % (dst.reg, expr))
                else:
                    out.append("m68k_wr<uint8_t>(%s, (uint8_t)(%s));" % (ea_name, expr))
        elif op == "ext":
            if size == 2:
                out.append("m68k_set<uint16_t>(c.d[%d], (uint16_t)(int16_t)(int8_t)c.d[%d]);" % (ins["reg"], ins["reg"]))
            else:
                cast = "(uint32_t)(uint16_t)" if self.mutate == "ext-zero" else "(uint32_t)(int32_t)(int16_t)"
                out.append("c.d[%d] = %sc.d[%d];" % (ins["reg"], cast, ins["reg"]))
            if need:
                out.append("m68k_logic<%s>(c, (%s)c.d[%d]);" % (t, t, ins["reg"]))
        elif op == "swap":
            r = ins["reg"]
            out.append("c.d[%d] = (c.d[%d] >> 16) | (c.d[%d] << 16);" % (r, r, r))
            if need:
                out.append("m68k_logic<uint32_t>(c, c.d[%d]);" % r)
        elif op == "exg":
            form, rx, ry = ins["form"], ins["rx"], ins["ry"]
            a = "c.%s[%d]" % ("a" if form == 0x09 else "d", rx)
            b = "c.%s[%d]" % ("d" if form == 0x08 else "a", ry)
            out.append("uint32_t tmp = %s; %s = %s; %s = tmp;" % (a, a, b, b))
        elif op == "lea":
            self.addr(out, ins["src"], 4, "ea")
            out.append("c.a[%d] = ea;" % ins["reg"])
        elif op == "pea":
            self.addr(out, ins["src"], 4, "ea")
            out.append("m68k_push32(c, ea);")
        elif op == "link":
            r = ins["reg"]
            out.append("m68k_push32(c, c.a[%d]); c.a[%d] = c.a[7]; c.a[7] = c.a[7] %s;" % (r, r, hexs(ins["disp"])))
        elif op == "unlk":
            r = ins["reg"]
            out.append("c.a[7] = c.a[%d]; c.a[%d] = m68k_pop32(c);" % (r, r))
        elif op == "movem":
            ea, mask = ins["ea"], ins["mask"]
            regs = ["c.d[%d]" % i for i in range(8)] + ["c.a[%d]" % i for i in range(8)]
            if not ins["to_reg"]:
                if ea.kind == "pd":
                    out.append("uint32_t ea = c.a[%d];" % ea.reg)
                    for bit in range(16):
                        if mask & (1 << bit):
                            out.append("ea -= %d; m68k_wr<%s>(ea, (%s)%s);" % (size, t, t, regs[15 - bit]))
                    out.append("c.a[%d] = ea;" % ea.reg)
                else:
                    self.addr(out, ea, size, "ea")
                    for bit in range(16):
                        if mask & (1 << bit):
                            out.append("m68k_wr<%s>(ea, (%s)%s); ea += %d;" % (t, t, regs[bit], size))
            else:
                if ea.kind == "pi":
                    out.append("uint32_t ea = c.a[%d];" % ea.reg)
                else:
                    self.addr(out, ea, size, "ea")
                for bit in range(16):
                    if mask & (1 << bit):
                        val = "m68k_rd<uint32_t>(ea)" if size == 4 else "(uint32_t)(int32_t)(int16_t)m68k_rd<uint16_t>(ea)"
                        out.append("%s = %s; ea += %d;" % (regs[bit], val, size))
                if ea.kind == "pi":
                    out.append("c.a[%d] = ea;" % ea.reg)
        elif op in ("mulu", "muls"):
            self.read(out, ins["src"], 2, "s")
            out.append("c.d[%d] = m68k_%s(c, (uint16_t)c.d[%d], s);" % (ins["reg"], op, ins["reg"]))
        elif op in ("divu", "divs"):
            self.read(out, ins["src"], 2, "s")
            out.append("m68k_%s(c, c.d[%d], s, %s);" % (op, ins["reg"], here))
        elif op == "shift":
            dst = ins["dst"]
            cnt = "%d" % ins["count"].value if ins["count"].kind == "imm" else "(c.d[%d] & 63)" % ins["count"].reg
            ea_name = self.read(out, dst, size, "d", "ea")
            kind = "lsr" if (ins["kind"] == "asr" and self.mutate == "asr-lsr") else ins["kind"]
            self.write(out, dst, size, ea_name, "m68k_%s<%s>(c, d, %s)" % (kind, t, cnt))
        elif op == "scc":
            dst = ins["dst"]
            if dst.is_mem:
                self.addr(out, dst, 1, "ea")
            self.write(out, dst, 1, "ea", "(uint8_t)(%s ? 0xFF : 0x00)" % CONDS[ins["cc"]][1])
        elif op == "dbcc":
            r = ins["reg"]
            body = ("uint16_t n = (uint16_t)(c.d[%d] - 1); m68k_set<uint16_t>(c.d[%d], n); "
                    "if (n != 0xFFFF) %s" % (r, r, goto(ins["target"])))
            if ins["cc"] == 1:
                out.append(body)
            elif ins["cc"] != 0:
                out.append("if (!%s) { %s }" % (CONDS[ins["cc"]][1], body))
        elif op == "bcc":
            cc = 14 if (ins["cc"] == 12 and self.mutate == "cond-ge") else ins["cc"]
            out.append("if %s %s" % (CONDS[cc][1], goto(ins["target"])))
        elif op == "bra":
            out.append(goto(ins["target"]))
        elif op == "bsr":
            out.append(call((seg, ins["target"])))
        elif op in ("jsr", "jmp"):
            dst = ins["dst"]
            target = p.call_target(ins)
            if op == "jmp" and dst.kind == "pcd":
                out.append(goto(dst.target))
            elif target is not None and op == "jsr":
                out.append(call(target))
            elif target is not None:
                # jump-table tail call: the callee returns to our caller
                if target in p.entries:
                    out.append("%s(c); return;" % p.name(*target))
                else:
                    out.append("m68k_wild(c, M68K_SEG_BASE(%d) + 0x%x, %s);" % (target[0], target[1], here))
            else:
                self.addr(out, dst, 4, "ea")
                if op == "jsr":
                    out.append("m68k_push32(c, PC(0x%x));" % nxt)
                    out.append("if (!m68k_dispatch(c, ea)) m68k_wild(c, ea, %s);" % here)
                else:
                    out.append("if (ea == ret_addr) return;")
                    out.append("pc = ea; goto indirect;")
        elif op in ("rts", "rtr"):
            if op == "rtr":
                out.append("m68k_set_ccr(c, (uint8_t)m68k_r16(c.a[7])); c.a[7] += 2;")
            out.append("uint32_t r = m68k_pop32(c);")
            out.append("if (r != ret_addr) m68k_wild(c, r, %s);" % here)
            out.append("return;")
        elif op in ("ccr_or", "ccr_and", "ccr_eor"):
            sym = {"ccr_or": "|", "ccr_and": "&", "ccr_eor": "^"}[op]
            out.append("m68k_set_ccr(c, (uint8_t)(m68k_get_ccr(c) %s 0x%02x));" % (sym, ins["value"]))
        elif op == "to_ccr":
            self.read(out, ins["src"], 2, "s")
            out.append("m68k_set_ccr(c, (uint8_t)s);")
        else:
            raise Unsupported("no emitter for " + op)
        return out

    # -- one unit -----------------------------------------------------------
    def unit_source(self, unit):
        p = self.p
        seg, offs = unit["seg"], unit["offs"]
        index, _live_in, live_out = p.liveness(unit, self.entry_live)
        entries = unit["entries"]
        single = len(entries) == 1 and entries[0] == unit["start"]
        labels = set() if single else set(entries)
        has_indirect = False
        for o in offs:
            ins = p.insn(seg, o)
            tgt = p.static_target(ins)
            if tgt is not None and tgt in index:
                labels.add(tgt)
            if ins["op"] == "jmp" and p.call_target(ins) is None and ins["dst"].kind != "pcd":
                has_indirect = True
        if has_indirect:
            labels.update(offs)
        body_name = "unit_seg%d_0x%04x" % (seg, unit["start"])
        lines = []
        if single:
            lines.append("void %s(M68k& c) {" % p.name(seg, entries[0]))
        else:
            lines.append("static void %s(M68k& c, int entry) {" % body_name)
        lines.append("    const uint32_t ret_addr = m68k_r32(c.a[7]);")
        if has_indirect:
            lines.append("    uint32_t pc = 0;")
        if not single:
            lines.append("    switch (entry) {")
            for k, o in enumerate(entries):
                lines.append("    case %d: goto L_%04x;" % (k, o))
            lines.append("    default: m68k_wild(c, 0, 0);")
            lines.append("    }")
        for i, o in enumerate(offs):
            ins = p.insn(seg, o)
            if (seg, o) in p.entries:
                names = p.jt_names(seg, o)
                lines.append("    // ---- entry %d:0x%04x%s" % (seg, o, " (" + ", ".join(names) + ")" if names else ""))
            if o in labels:
                lines.append("L_%04x:" % o)
            _use, may, _must = p.flag_effect(ins, self.entry_live)
            need = self.full or bool(may & live_out[i])
            try:
                stmts = self.emit(ins, index, need, None)
            except Unsupported as e:
                p.issues.append("%d:0x%04x %s: %s" % (seg, o, ins["text"], e))
                stmts = ["m68k_unsupported(c, PC(0x%x));" % o]
            lines.append("    M68K_TICK(c, PC(0x%x)); // %s" % (o, ins["text"]))
            if len(stmts) == 1 and "//" not in stmts[0]:
                lines.append("    { %s }" % stmts[0])
            elif stmts:
                lines.append("    {")
                lines.extend("        " + s for s in stmts)
                lines.append("    }")
            nxt = o + ins["len"]
            if p.falls_through(ins) and nxt not in index:
                lines.append("    m68k_wild(c, PC(0x%x), PC(0x%x)); // runs off the end of the function" % (nxt, o))
        if has_indirect:
            lines.append("indirect:")
            lines.append("    switch (pc - PC(0)) {")
            for o in offs:
                lines.append("    case 0x%x: goto L_%04x;" % (o, o))
            lines.append("    }")
            lines.append("    if (m68k_dispatch(c, pc)) return;")
            lines.append("    m68k_wild(c, pc, 0);")
        lines.append("}")
        if not single:
            for k, o in enumerate(entries):
                lines.append("void %s(M68k& c) { %s(c, %d); }" % (p.name(seg, o), body_name, k))
        return "\n".join(lines) + "\n"

    def segment_source(self, seg):
        parts = [
            "// GENERATED by scripts/lift68k.py -- do not edit.",
            '#include "lifted.h"',
            "#undef PC",
            "#define PC(off) (M68K_SEG_BASE(%d) + (uint32_t)(off))" % seg,
            "",
        ]
        for unit in self.p.units:
            if unit["seg"] == seg and unit["offs"]:
                parts.append(self.unit_source(unit))
        return "\n".join(parts)

    def header_source(self):
        lines = ["// GENERATED by scripts/lift68k.py -- do not edit.", "#pragma once", '#include "m68k_rt.h"', ""]
        for seg, off in sorted(self.p.entries):
            names = self.p.jt_names(seg, off)
            lines.append("void %s(M68k& c);%s" % (self.p.name(seg, off), "  // " + ", ".join(names) if names else ""))
        return "\n".join(lines) + "\n"

    def dispatch_source(self):
        p = self.p
        jt_off = p.jt_header["jt_offset"] + 2
        lines = ["// GENERATED by scripts/lift68k.py -- do not edit.", '#include "lifted.h"', "",
                 "bool m68k_dispatch(M68k& c, uint32_t addr) {",
                 "    uint32_t slot = addr - c.a[5] - 0x%x;" % jt_off,
                 "    if (slot < %du && (slot & 7) == 0) {" % (8 * (max(p.jt) + 1)),
                 "        switch (slot >> 3) {"]
        for i, target in sorted(p.jt.items()):
            if target in p.entries:
                lines.append("        case %d: %s(c); return true;" % (i, p.name(*target)))
        lines += ["        }", "        return false;", "    }", "    switch (addr) {"]
        for seg, off in sorted(p.entries):
            lines.append("    case M68K_SEG_BASE(%d) + 0x%x: %s(c); return true;" % (seg, off, p.name(seg, off)))
        lines += ["    }", "    return false;", "}", ""]
        return "\n".join(lines)

    def table_source(self):
        """Function and jump-table lists consumed by tests/lift_diff.cpp."""
        p = self.p
        lines = ["// GENERATED by scripts/lift68k.py -- do not edit."]
        rows = []
        for i, f in enumerate(p.functions):
            seg, start = f["segment"], f["start_offset"]
            if not p.fn_insns[i]:
                continue
            # Constants the function compares against or stores: the fuzzer
            # plants these in the memory the function reads.
            consts = set()
            for o in p.fn_insns[i]:
                ins = p.insn(seg, o)
                for key in ("src", "dst", "bit"):
                    ea = ins.get(key)
                    if isinstance(ea, EA) and ea.kind == "imm":
                        consts.add(ea.value & 0xFFFFFFFF)
                if ins["op"] == "moveq":
                    consts.add(ins["value"])
            consts = sorted(consts)[:96]
            lines.append("static const uint32_t kConsts%d[] = {%s};" % (i, ", ".join("0x%xu" % v for v in consts) or "0"))
            rows.append("    {%d, 0x%x, 0x%x, %d, %s, kConsts%d, %d}," % (
                seg, start, f["end_offset"], len(p.fn_insns[i]), p.name(seg, start), i, len(consts)))
        lines.append("static const LiftFn kLiftFns[] = {")
        lines.extend(rows)
        lines.append("};")
        words = sorted({ins["word"] for (_l, ins, _w) in p.sweep.values() if ins and ins["op"] == "trap"})
        lines.append("// Toolbox trap word -> {argument bytes popped, result bytes}; see scripts/trap_signatures.py")
        lines.append("static const uint16_t kTrapSignatures[][3] = {")
        for w in words:
            sig = SIGNATURES.get(resolve_trap(w))
            if sig and (w & 0xF800) == 0xA800:
                lines.append("    {0x%04X, %d, %d}, // %s" % (w, sig[0], sig[1], resolve_trap(w)))
        lines.append("    {0, 0, 0}")
        lines.append("};")
        lines.append("static const uint32_t kJumpTable[][2] = {")
        for i in range(max(p.jt) + 1):
            seg, off = p.jt.get(i, (0, 0))
            lines.append("    {%d, 0x%x}," % (seg, off))
        lines.append("};")
        lines.append("static const uint32_t kJtOffset = %d, kBelowA5 = %d, kAboveA5 = %d;"
                     % (p.jt_header["jt_offset"], p.jt_header["below_a5"], p.jt_header["above_a5"]))
        return "\n".join(lines) + "\n"

    def manifest(self):
        p = self.p
        fns = []
        for i, f in enumerate(p.functions):
            seg = f["segment"]
            offs = p.fn_insns[i]
            unit = p.unit_of_fn[i]
            fns.append(dict(
                segment=seg, start=f["start_offset"], end=f["end_offset"],
                name=p.name(seg, f["start_offset"]), jt=p.jt_names(seg, f["start_offset"]),
                instructions=offs,
                unsupported=[o for o in offs if p.insn(seg, o)["op"] == "unsupported"],
                traps=sorted({"%04X" % p.insn(seg, o)["word"] for o in offs if p.insn(seg, o)["op"] == "trap"}),
                unit_start=unit["start"], unit_functions=len(unit["members"])))
        return dict(functions=fns, issues=sorted(set(p.issues)),
                    jt_offset=p.jt_header["jt_offset"], jt_entries={str(i): list(t) for i, t in p.jt.items()},
                    below_a5=p.jt_header["below_a5"], above_a5=p.jt_header["above_a5"])


def resolve_function(prog, spec):
    """`5:0x36DC` | `func_seg5_0x36DC` | `func_jt059` | `jt59` -> (seg, offset)."""
    m = re.fullmatch(r"(?:func_)?jt_?(\d+)", spec, re.I)
    if m:
        return prog.jt[int(m.group(1))]
    m = re.fullmatch(r"(?:func_seg|lifted_seg)?(\d+)(?::|_0?_?)(?:0x)?([0-9a-f]+)", spec, re.I)
    if m:
        return int(m.group(1)), int(m.group(2), 16)
    raise SystemExit("cannot parse function spec %r (use 5:0x36DC or func_jt059)" % spec)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("gen", help="write lifted C++ for every segment")
    g.add_argument("--out", default="build/lifted")
    g.add_argument("--full-flags", action="store_true")
    g.add_argument("--mutate", choices=Emitter.MUTATIONS, help="emit a deliberately wrong lifter (harness self-test)")
    s = sub.add_parser("show", help="print the lifted C++ of one function")
    s.add_argument("function")
    s.add_argument("--full-flags", action="store_true")
    sub.add_parser("report", help="summarise units and known gaps")
    tp = sub.add_parser("traps", help="every A-trap the game calls: the host-layer worklist")
    tp.add_argument("--json", action="store_true")
    args = ap.parse_args()

    prog = Program()
    if args.cmd == "gen":
        em = Emitter(prog, args.full_flags, args.mutate)
        out = ROOT / args.out
        out.mkdir(parents=True, exist_ok=True)
        segs = sorted({u["seg"] for u in prog.units})
        for seg in segs:
            (out / ("lifted_seg%d.cpp" % seg)).write_text(em.segment_source(seg), newline="\n")
        (out / "lifted.h").write_text(em.header_source(), newline="\n")
        (out / "lifted_dispatch.cpp").write_text(em.dispatch_source(), newline="\n")
        (out / "lifted_table.inc").write_text(em.table_source(), newline="\n")
        (out / "manifest.json").write_text(json.dumps(em.manifest(), indent=1), newline="\n")
        print("lifted %d functions in %d units across segments %s -> %s"
              % (len(prog.functions), len(prog.units), segs, out))
        print("issues: %d" % len(set(prog.issues)))
    elif args.cmd == "show":
        em = Emitter(prog, args.full_flags)
        seg, off = resolve_function(prog, args.function)
        if (seg, off) not in prog.fn_of:
            raise SystemExit("no function contains %d:0x%x" % (seg, off))
        unit = prog.unit_of_fn[prog.fn_of[(seg, off)]]
        if len(unit["members"]) > 1:
            print("// NOTE: lifted together with %d other function(s) that share code with it."
                  % (len(unit["members"]) - 1))
        print("#define PC(off) (M68K_SEG_BASE(%d) + (uint32_t)(off))" % seg)
        sys.stdout.write(em.unit_source(unit))
    elif args.cmd == "traps":
        sites = defaultdict(list)
        for (seg, off), (_len, ins, _why) in sorted(prog.sweep.items()):
            if ins and ins["op"] == "trap":
                f = prog.functions[prog.fn_of[(seg, off)]]
                sites[ins["word"]].append("%d:0x%04x" % (seg, f["start_offset"]))
        rows = [dict(word="%04X" % w, name=resolve_trap(w), sites=len(v), functions=sorted(set(v)))
                for w, v in sorted(sites.items(), key=lambda kv: (-len(kv[1]), kv[0]))]
        if args.json:
            print(json.dumps(rows, indent=1))
        else:
            print("%d distinct trap words, %d call sites" % (len(rows), sum(r["sites"] for r in rows)))
            for r in rows:
                print("  %s %-24s %4d sites in %3d functions" % (r["word"], r["name"], r["sites"], len(r["functions"])))
    else:
        em = Emitter(prog, False)
        for seg in sorted({u["seg"] for u in prog.units}):
            em.segment_source(seg)
        man = em.manifest()
        multi = [u for u in prog.units if len(u["members"]) > 1]
        unsup = sum(len(f["unsupported"]) for f in man["functions"])
        traps = sorted({t for f in man["functions"] for t in f["traps"]})
        print("functions: %d   units: %d (%d merged groups)" % (len(prog.functions), len(prog.units), len(multi)))
        print("entry points: %d   instructions: %d   untranslated opcodes: %d"
              % (len(prog.entries), sum(len(x) for x in prog.fn_insns), unsup))
        print("distinct trap words: %d" % len(traps))
        for u in multi:
            print("  merged unit seg%d: %s" % (u["seg"], ", ".join("0x%04x" % prog.functions[m]["start_offset"] for m in u["members"])))
        for issue in man["issues"]:
            print("  issue:", issue)


if __name__ == "__main__":
    main()
