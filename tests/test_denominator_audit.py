#!/usr/bin/env python3
"""Machine-checked byte-denominator audit for CODE resources."""

import unittest

from scripts import denominator_audit, translation_inventory


class DenominatorAuditTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = denominator_audit.build_audit()

    def test_positive_evidence_checks_pass(self):
        self.assertEqual(self.audit["errors"], [])
        self.assertTrue(self.audit["checks"])
        self.assertTrue(all(check["ok"] for check in self.audit["checks"]))

    def test_every_code_byte_is_function_extent_or_audited_noncode(self):
        summary = self.audit["summary"]
        self.assertEqual(summary["unaccounted_bytes"], 0)
        self.assertEqual(summary["unaccounted_ranges"], [])
        self.assertEqual(
            summary["function_extent_bytes"] + summary["audited_noncode_bytes"],
            summary["segment_bytes"],
        )
        for row in self.audit["segments"].values():
            self.assertEqual(row["unaccounted_bytes"], 0)
            self.assertEqual(row["overlapping_bytes"], 0)

    def test_branch_continuations_are_inside_their_function_rows(self):
        functions = {
            (row["segment"], row["start_offset"]): row
            for row in self.audit["functions"]
        }
        self.assertEqual(functions[(1, 0x0182)]["end_offset"], 0x023C)
        self.assertEqual(functions[(2, 0x124A)]["end_offset"], 0x13B4)

    def test_audited_noncode_partition_is_exact(self):
        ranges = {
            (row["segment"], row["start"], row["end"]): row
            for row in self.audit["noncode_ranges"]
        }
        expected = {
            (1, 0x0000, 0x0008): "literal-pool",
            (4, 0x0152, 0x0158): "inline-data",
            (4, 0x240C, 0x250A): "dispatch-table",
            (4, 0x35B8, 0x36B6): "dispatch-table",
            (4, 0x36B6, 0x37B4): "dispatch-table",
            (4, 0x37B4, 0x38B2): "dispatch-table",
            (4, 0x3DF2, 0x3E02): "dispatch-table",
            (5, 0x0512, 0x0522): "dispatch-table",
            (5, 0x2B10, 0x2B2E): "dispatch-table",
            (5, 0x632A, 0x639E): "dispatch-table",
            (5, 0x639E, 0x649C): "dispatch-table",
            (8, 0x3B2A, 0x3B3A): "dispatch-table",
        }
        self.assertEqual(set(ranges), set(expected))
        for key, kind in expected.items():
            self.assertEqual(ranges[key]["kind"], kind)

    def test_inventory_reports_no_unaccounted_unassigned_instruction_rows(self):
        inventory = translation_inventory.build_inventory()
        for segment, row in inventory["discovery_coverage"].items():
            with self.subTest(segment=segment):
                self.assertEqual(row["unaccounted_unassigned_instruction_rows"], 0)
                self.assertEqual(row["unaccounted_unassigned_bytes"], 0)
                self.assertEqual(
                    row["unassigned_instruction_rows"],
                    row["audited_noncode_instruction_rows"],
                )



if __name__ == "__main__":
    unittest.main()
