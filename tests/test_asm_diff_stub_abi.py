#!/usr/bin/env python3
"""Regression guards for asm-diff oracle stub stack discipline."""

import json
import re
import unittest
from pathlib import Path


class AsmDiffStubAbiTests(unittest.TestCase):
    def test_jt084_deterministic_stub_is_caller_clean_only(self):
        source = Path("tests/asm_diff.cpp").read_text(encoding="utf-8", errors="replace")
        legacy_calls = re.findall(r"\binstall_jt084_deterministic_stub\s*\(", source)
        self.assertEqual(
            legacy_calls,
            [],
            "JT084 ends in a bare rts and its callers remove stacked arguments; "
            "use install_jt084_caller_clean_deterministic_stub instead",
        )
        helper = re.search(
            r"static void install_jt084_caller_clean_deterministic_stub\(\)\s*\{(?P<body>.*?)\n\}",
            source,
            re.DOTALL,
        )
        self.assertIsNotNone(helper)
        body = helper.group("body")
        self.assertIn("0x302F", body, "move.w $4(a7),d0 reads the low argument")
        self.assertIn("0x0004", body, "the low argument is the first word after the return address")
        self.assertIn("0x4E75", body, "the stub returns with a bare rts")
        self.assertNotIn("0x205F", body, "the stub must not pop the caller's arguments")

    def test_jt054_uses_real_translated_3134_callee_not_probe_double(self):
        source = Path("tests/asm_diff.cpp").read_text(encoding="utf-8", errors="replace")
        start = source.index("static int drive_jt054(const Fn& fn)")
        end = source.index("static int drive_3134", start)
        body = source[start:end]
        self.assertNotIn("m68k_write_memory_16(CODE_BASE_5 + 0x3134", body)
        self.assertNotIn("g_seg5_3134_probe_mode", body)

    def test_2b9a_uses_real_translated_3260_callee_not_probe_double(self):
        source = Path("tests/asm_diff.cpp").read_text(encoding="utf-8", errors="replace")
        start = source.index("static int drive_2b9a(const Fn& fn)")
        end = source.index("static int drive_jt057", start)
        body = source[start:end]
        self.assertNotIn("m68k_write_memory_16(CODE_BASE_5 + 0x3260", body)
        self.assertNotIn("g_seg5_3260_probe_mode", body)

    def test_jt084_pc_relative_calls_enter_at_the_function_start(self):
        graph = json.loads(Path("disassembly/call_graph.json").read_text(encoding="utf-8"))
        calls = graph["all_calls"]
        jt084_calls = [
            row for row in calls
            if row.get("call_type") == "JSR_PC_REL" and row.get("callee_jt") == 84
        ]
        self.assertTrue(jt084_calls)
        self.assertTrue(
            all(row.get("callee_offset") == 0x1FDE for row in jt084_calls),
            "every JT084 PC-relative call must enter the exact function start",
        )
        plus_two_calls = [
            row for row in calls
            if row.get("call_type") == "JSR_PC_REL"
            and row.get("callee_seg") == 8
            and row.get("callee_offset") == 0x1FE0
        ]
        self.assertEqual(
            plus_two_calls,
            [],
            "the historical +2-entry concern is not an actual call target",
        )


if __name__ == "__main__":
    unittest.main()
