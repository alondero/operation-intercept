#!/usr/bin/env python3
"""Focused truthfulness tests for scripts/progress.py."""

import tempfile
import unittest
from pathlib import Path

from scripts import progress


class HarnessCountTests(unittest.TestCase):
    def test_repeated_drive_calls_are_not_collapsed_into_invocation_count(self):
        source = """
bad += drive_alpha();
bad += drive_alpha();
bad += drive_beta();
"""
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "asm_diff.cpp"
            path.write_text(source, encoding="utf-8")
            metrics = progress.collect_harness(path)

        self.assertEqual(metrics["enabled_drive_calls"], 3)
        self.assertEqual(metrics["live_drives"], 2)


class HistoryDedupeTests(unittest.TestCase):
    def test_record_replaces_same_key_and_collapses_legacy_duplicates(self):
        with tempfile.TemporaryDirectory() as temp:
            original = progress.HISTORY
            progress.HISTORY = Path(temp) / "history.jsonl"
            try:
                history = [
                    {"key": "old", "value": 1},
                    {"key": "same", "value": 1},
                    {"key": "same", "value": 2},
                ]
                result = progress.record(
                    {"key": "same", "value": 3}, history
                )
            finally:
                progress.HISTORY = original

        self.assertEqual(result, [
            {"key": "old", "value": 1},
            {"key": "same", "value": 3},
        ])

    def test_clean_append_preserves_existing_bytes_and_uses_lf(self):
        with tempfile.TemporaryDirectory() as temp:
            original = progress.HISTORY
            progress.HISTORY = Path(temp) / "history.jsonl"
            existing = (
                b'{"key":"old","value":1}\r\n'
                b'{"key":"older","value":0}\n'
            )
            try:
                progress.HISTORY.write_bytes(existing)
                history = [
                    {"key": "old", "value": 1},
                    {"key": "older", "value": 0},
                ]
                snapshot = {"key": "new", "value": 2}
                progress.record(snapshot, history)
                data = progress.HISTORY.read_bytes()
            finally:
                progress.HISTORY = original

        self.assertTrue(data.startswith(existing))
        self.assertEqual(data, existing + b'{"key": "new", "value": 2}\n')

    def test_same_key_replacement_preserves_unaffected_bytes(self):
        with tempfile.TemporaryDirectory() as temp:
            original = progress.HISTORY
            progress.HISTORY = Path(temp) / "history.jsonl"
            crlf = bytes([13, 10])
            lf = bytes([10])
            existing = (
                b'{"key":"old","value":1}' + crlf +
                b'{"key":"same","value":1}' + crlf +
                b'{"key":"other","value":3}' + lf
            )
            try:
                progress.HISTORY.write_bytes(existing)
                history = [
                    {"key": "old", "value": 1},
                    {"key": "same", "value": 1},
                    {"key": "other", "value": 3},
                ]
                progress.record({"key": "same", "value": 2}, history)
                data = progress.HISTORY.read_bytes()
            finally:
                progress.HISTORY = original

        self.assertEqual(
            data,
            b'{"key":"old","value":1}' + crlf +
            b'{"key": "same", "value": 2}' + lf +
            b'{"key":"other","value":3}' + lf,
        )

    def test_new_key_append_preserves_bytes_even_with_legacy_duplicates(self):
        with tempfile.TemporaryDirectory() as temp:
            original = progress.HISTORY
            progress.HISTORY = Path(temp) / "history.jsonl"
            existing = (
                b'{"key":"dup","value":1}\r\n'
                b'{"key":"dup","value":2}\n'
            )
            try:
                progress.HISTORY.write_bytes(existing)
                history = [
                    {"key": "dup", "value": 1},
                    {"key": "dup", "value": 2},
                ]
                snapshot = {"key": "new", "value": 3}
                progress.record(snapshot, history)
                data = progress.HISTORY.read_bytes()
            finally:
                progress.HISTORY = original

        self.assertEqual(data, existing + b'{"key": "new", "value": 3}\n')


if __name__ == "__main__":
    unittest.main()
