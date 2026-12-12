#!/usr/bin/env python3
"""Shipped PICT opcode-stream audit contract."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from scripts.audit_pict_streams import audit_all  # noqa: E402


def test_all_shipped_pict_v2_streams_reach_end_opcode():
    audits = audit_all()
    assert sorted(audits) == list(range(128, 146)) + list(range(1128, 1146))
    incomplete = {
        resource_id: audit.stop
        for resource_id, audit in audits.items()
        if not audit.reached_end
    }
    assert incomplete == {}
    assert all(audit.opcodes[-1][1] == 0x00FF for audit in audits.values())


def test_pict_audit_uses_real_drawing_opcodes_not_byte_scan_false_positives():
    audits = audit_all()
    opcode_sets = {resource_id: {opcode for _, opcode in audit.opcodes} for resource_id, audit in audits.items()}
    assert opcode_sets[1136] == {0x0C00, 0x00A0, 0x001E, 0x0001, 0x0090, 0x00FF}
    assert 0x0098 in opcode_sets[128]
    assert 0x0099 in opcode_sets[143]
    assert sum(1 for _, opcode in audits[143].opcodes if opcode == 0x0099) == 2
