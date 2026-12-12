#!/usr/bin/env python3
"""Tests for the per-function static-translation inventory."""

import json
import unittest
from pathlib import Path

from scripts import translation_inventory


EVIDENCE_STATES = {
    "full-asm-claim",
    "partial-asm-claim",
    "mixed-claim",
    "adapt-only-claim",
    "no-source-claim",
    "no-instructions",
}


class TranslationInventoryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.inventory = translation_inventory.build_inventory()

    def test_inventory_has_one_row_per_discovered_function(self):
        functions = json.loads(
            Path("disassembly/functions.json").read_text(encoding="utf-8")
        )
        rows = self.inventory["functions"]
        self.assertEqual(len(rows), len(functions))
        self.assertEqual(
            {(r["segment"], r["start_offset"]) for r in rows},
            {(f["segment"], f["start_offset"]) for f in functions},
        )

    def test_rows_have_consistent_instruction_partition(self):
        for row in self.inventory["functions"]:
            with self.subTest(row=row["label"]):
                total = row["instruction_count"]
                self.assertGreaterEqual(total, 0)
                self.assertLessEqual(row["asm_backed_instructions"], total)
                self.assertLessEqual(row["platform_adapt_instructions"], total)
                self.assertLessEqual(row["overlap_instructions"], total)
                self.assertLessEqual(row["uncited_instructions"], total)
                self.assertIn(row["evidence_state"], EVIDENCE_STATES)
                self.assertIn(
                    row["completion_class"],
                    {"TRANSLATED", "HOST-SEAM", "EXCLUDED", "UNCLASSIFIED"},
                )
                self.assertIsInstance(row["harness_referenced"], bool)
                self.assertIsInstance(row["cpp_symbols"], list)

    def test_summary_counts_match_function_rows(self):
        rows = self.inventory["functions"]
        summary = self.inventory["summary"]
        self.assertEqual(summary["total_functions"], len(rows))
        self.assertEqual(
            sum(summary["evidence_states"].values()), len(rows)
        )
        self.assertEqual(
            summary["harness_referenced_functions"],
            sum(1 for row in rows if row["harness_referenced"]),
        )
        self.assertEqual(
            summary["unclassified_functions"],
            sum(1 for row in rows if row["completion_class"] == "UNCLASSIFIED"),
        )

    def test_half_open_function_extents_do_not_bleed_into_next_function(self):
        rows = {
            (row["segment"], row["start_offset"]): row
            for row in self.inventory["functions"]
        }
        self.assertEqual(rows[(8, 0x22A2)]["platform_adapt_instructions"], 284)
        self.assertEqual(rows[(8, 0x25E0)]["platform_adapt_instructions"], 0)
        self.assertEqual(rows[(8, 0x2022)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x2022)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x2022)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x0656)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x0656)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x17BA)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x17BA)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x17BA)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x0D36)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x0D36)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x0D36)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x0526)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x0526)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x0526)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x04C4)]["end_offset"], 0x0526)
        self.assertEqual(rows[(8, 0x04C4)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(8, 0x04C4)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x04C4)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x1E60)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x1E60)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x1E60)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x2076)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x2076)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x2076)]["completion_class"], "TRANSLATED")
        for key in ((1, 0x023C), (1, 0x00A6), (1, 0x00BA), (1, 0x00CE), (1, 0x00EA), (7, 0x0000)):
            self.assertEqual(rows[key]["evidence_state"], "full-asm-claim")
            self.assertEqual(rows[key]["uncited_instructions"], 0)
            self.assertEqual(rows[key]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x0A7C)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(8, 0x0A7C)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x0A7C)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x0000)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(8, 0x0000)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x0000)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(8, 0x00B6)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(8, 0x00B6)]["uncited_instructions"], 0)
        self.assertEqual(rows[(8, 0x00B6)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x08DE)]["end_offset"], 0x0972)
        self.assertEqual(rows[(5, 0x08DE)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x08DE)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x08DE)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(5, 0x08DE)]["harness_referenced"])
        self.assertEqual(rows[(5, 0x0EEA)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x0EEA)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x0EEA)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(7, 0x001C)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(7, 0x001C)]["uncited_instructions"], 0)
        self.assertEqual(rows[(7, 0x001C)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x5956)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x5956)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x5956)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(7, 0x0B3E)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(7, 0x0B3E)]["uncited_instructions"], 0)
        self.assertEqual(rows[(7, 0x0B3E)]["completion_class"], "TRANSLATED")
        self.assertNotIn((5, 0x26CE), rows)
        self.assertNotIn((5, 0x5916), rows)
        self.assertNotIn((5, 0x5998), rows)
        self.assertEqual(rows[(5, 0x244E)]["end_offset"], 0x28D8)
        self.assertEqual(rows[(5, 0x58AE)]["end_offset"], 0x5956)
        self.assertEqual(rows[(5, 0x58AE)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x58AE)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x58AE)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(5, 0x58AE)]["harness_referenced"])
        self.assertEqual(rows[(5, 0x5956)]["end_offset"], 0x5A80)
        self.assertEqual(rows[(5, 0x5A80)]["end_offset"], 0x5AAC)
        self.assertTrue(rows[(5, 0x5A80)]["harness_referenced"])
        self.assertEqual(rows[(5, 0x5A80)]["completion_class"], "EXCLUDED")
        self.assertEqual(rows[(2, 0x14C2)]["completion_class"], "EXCLUDED")
        self.assertEqual(rows[(2, 0x14D5)]["completion_class"], "EXCLUDED")
        self.assertEqual(rows[(5, 0x2B2E)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x2B2E)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x2B2E)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x3058)]["end_offset"], 0x30D0)
        self.assertEqual(rows[(5, 0x3058)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x3058)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x3058)]["completion_class"], "TRANSLATED")
        for key in ((5, 0x30D0), (5, 0x3102)):
            self.assertEqual(rows[key]["evidence_state"], "full-asm-claim")
            self.assertEqual(rows[key]["uncited_instructions"], 0)
            self.assertEqual(rows[key]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(4, 0x1E2E)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(4, 0x1E2E)]["uncited_instructions"], 0)
        self.assertEqual(rows[(4, 0x1E2E)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(4, 0x0180)]["end_offset"], 0x0210)
        self.assertEqual(rows[(4, 0x0180)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(4, 0x0180)]["uncited_instructions"], 0)
        self.assertEqual(rows[(4, 0x0180)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(4, 0x0180)]["harness_referenced"])
        self.assertEqual(rows[(4, 0x022C)]["end_offset"], 0x02C2)
        self.assertEqual(rows[(4, 0x022C)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(4, 0x022C)]["uncited_instructions"], 0)
        self.assertEqual(rows[(4, 0x022C)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(4, 0x022C)]["harness_referenced"])
        self.assertEqual(rows[(4, 0x0092)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(4, 0x0092)]["harness_referenced"])
        self.assertEqual(rows[(4, 0x0092)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x343A)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(5, 0x343A)]["harness_referenced"])
        self.assertEqual(rows[(1, 0x0008)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(1, 0x0008)]["harness_referenced"])
        self.assertEqual(rows[(1, 0x0008)]["uncited_instructions"], 0)
        self.assertEqual(rows[(4, 0x0210)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(4, 0x0210)]["uncited_instructions"], 0)
        self.assertEqual(rows[(4, 0x0210)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(4, 0x02C2)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(4, 0x02C2)]["uncited_instructions"], 0)
        self.assertEqual(rows[(4, 0x02C2)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x5790)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x5790)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x5790)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x57BA)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x57BA)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x57BA)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x5820)]["end_offset"], 0x58AE)
        self.assertEqual(rows[(5, 0x5820)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x5820)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x5820)]["completion_class"], "TRANSLATED")
        self.assertTrue(rows[(5, 0x5820)]["harness_referenced"])
        self.assertEqual(rows[(5, 0x55FE)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x55FE)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x55FE)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x3400)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x3400)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x3400)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x33BE)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x33BE)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x33BE)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x001E)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x001E)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x001E)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x2960)]["end_offset"], 0x2986)
        self.assertEqual(rows[(5, 0x2960)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x2960)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x2960)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x2986)]["end_offset"], 0x2992)
        self.assertEqual(rows[(5, 0x2986)]["instruction_count"], 4)
        self.assertEqual(rows[(5, 0x2986)]["discovered_by"], "manual_split_dead_code")
        self.assertEqual(rows[(5, 0x2986)]["completion_class"], "EXCLUDED")
        self.assertEqual(rows[(5, 0x3B00)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x3B00)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x3B00)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x0000)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x0000)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x0000)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x28D8)]["end_offset"], 0x2902)
        self.assertEqual(rows[(5, 0x28D8)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x28D8)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x28D8)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x2902)]["end_offset"], 0x2946)
        self.assertEqual(rows[(5, 0x2902)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x2902)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x2902)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x2946)]["end_offset"], 0x2960)
        self.assertEqual(rows[(5, 0x2946)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x2946)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x2946)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x610E)]["end_offset"], 0x632A)
        self.assertEqual(rows[(5, 0x610E)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x610E)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x610E)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x13E8)]["end_offset"], 0x142C)
        self.assertEqual(rows[(5, 0x13E8)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x13E8)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x13E8)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x1D4A)]["end_offset"], 0x1DD0)
        self.assertEqual(rows[(5, 0x1D4A)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x1D4A)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x1D4A)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x1BB2)]["end_offset"], 0x1BF8)
        self.assertEqual(rows[(5, 0x1BB2)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x1BB2)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x1BB2)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x0E5E)]["end_offset"], 0x0EA0)
        self.assertEqual(rows[(5, 0x0E5E)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x0E5E)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x0E5E)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x0EA0)]["end_offset"], 0x0EEA)
        self.assertEqual(rows[(5, 0x0EA0)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x0EA0)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x0EA0)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x019C)]["end_offset"], 0x027A)
        self.assertEqual(rows[(5, 0x019C)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(5, 0x019C)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x019C)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x027A)]["end_offset"], 0x02D4)
        self.assertEqual(rows[(5, 0x027A)]["discovered_by"], "manual_split_multiple_entry")
        self.assertEqual(rows[(5, 0x027A)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(5, 0x027A)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x027A)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x00E0)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(5, 0x00E0)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x00E0)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x0088)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(5, 0x0088)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x0088)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x00B4)]["evidence_state"], "mixed-claim")
        self.assertEqual(rows[(5, 0x00B4)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x00B4)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x100E)]["end_offset"], 0x1090)
        self.assertEqual(rows[(5, 0x100E)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x100E)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x100E)]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(5, 0x1090)]["end_offset"], 0x10CE)
        self.assertEqual(rows[(5, 0x1090)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(5, 0x1090)]["uncited_instructions"], 0)
        self.assertEqual(rows[(5, 0x1090)]["completion_class"], "TRANSLATED")
        for key in ((1, 0x0120), (1, 0x0140), (1, 0x0162), (1, 0x0182)):
            self.assertEqual(rows[key]["evidence_state"], "full-asm-claim")
            self.assertEqual(rows[key]["uncited_instructions"], 0)
            self.assertEqual(rows[key]["completion_class"], "TRANSLATED")
        self.assertEqual(rows[(2, 0x15C2)]["evidence_state"], "full-asm-claim")
        self.assertEqual(rows[(2, 0x15C2)]["uncited_instructions"], 0)
        self.assertEqual(rows[(2, 0x15C2)]["completion_class"], "TRANSLATED")
        for key in (
            (2, 0x0000), (2, 0x0052), (2, 0x00B0), (2, 0x01A4),
            (2, 0x02E0), (2, 0x0332), (2, 0x0390), (2, 0x0490),
            (2, 0x05DA), (2, 0x0696), (2, 0x0740), (2, 0x08CE),
            (2, 0x0B24), (2, 0x0BE0), (2, 0x0CAE), (2, 0x0EF8),
            (2, 0x1602), (2, 0x1684), (2, 0x1730), (2, 0x19B0),
            (2, 0x1D08), (2, 0x1D6C), (2, 0x1DEC), (2, 0x20E4),
        ):
            self.assertEqual(rows[key]["evidence_state"], "full-asm-claim")
            self.assertEqual(rows[key]["uncited_instructions"], 0)
            self.assertEqual(rows[key]["completion_class"], "TRANSLATED")

    def test_phase_b_machine_lifted_rows_are_classified(self):
        rows = {
            (row["segment"], row["start_offset"]): row
            for row in self.inventory["functions"]
        }
        for key in (
            (5, 0x02D4), (5, 0x03E0), (5, 0x0834), (5, 0x0522),
            (5, 0x0972), (5, 0x0C1C), (5, 0x0D52), (5, 0x0F70),
            (5, 0x10CE), (5, 0x2CBE), (5, 0x2E4C), (5, 0x142C),
            (5, 0x2054), (5, 0x36DC), (5, 0x3C1C), (5, 0x3FE6),
            (5, 0x5AAC), (5, 0x18A8), (5, 0x1BF8), (5, 0x2992),
            (5, 0x2B9A), (2, 0x13B4),
        ):
            with self.subTest(row=key):
                self.assertEqual(rows[key]["completion_class"], "TRANSLATED")

    def test_phase_c_machine_lifted_rows_are_classified(self):
        rows = {
            (row["segment"], row["start_offset"]): row
            for row in self.inventory["functions"]
        }
        for key in (
            (4, 0x03A6), (4, 0x15C8), (4, 0x1E84), (4, 0x250A),
            (4, 0x38B2), (4, 0x3CB0), (4, 0x3E02), (4, 0x4216),
        ):
            with self.subTest(row=key):
                self.assertEqual(rows[key]["completion_class"], "TRANSLATED")


    def test_phase_d_machine_lifted_rows_are_classified(self):
        rows = {
            (row["segment"], row["start_offset"]): row
            for row in self.inventory["functions"]
        }
        for key in (
            (8, 0x00F0), (8, 0x0E70), (8, 0x22A2), (8, 0x25E0),
            (8, 0x2D86), (8, 0x3694), (7, 0x011C),
        ):
            with self.subTest(row=key):
                self.assertEqual(rows[key]["completion_class"], "TRANSLATED")


if __name__ == "__main__":
    unittest.main()
