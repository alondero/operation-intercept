#!/usr/bin/env python3
"""Host-seam exception inventory contract."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))


def test_host_seam_audit_invents_no_uncatalogued_fabrication():
    from scripts import host_seam_audit

    report = host_seam_audit.audit()
    assert report["fabrication"]["missing_catalog_entries"] == []
    assert report["fabrication"]["unclassified_ids"] == []
    assert set(report["fabrication"]["archived_ids"]) == {"F-4", "F-5"}
    assert {"F-22", "F-24", "F-32", "F-33", "F-35", "F-36"} == set(
        report["fabrication"]["diagnostic_ids"]
    )


def test_host_seam_audit_has_no_empty_exception_justifications():
    from scripts import host_seam_audit

    report = host_seam_audit.audit()
    assert report["empty_justifications"] == []
    assert report["totals"]["platform_adapt"] > 100
    assert report["totals"]["stub"] > 0


def test_host_seam_audit_recognizes_retired_3134_probe():
    from scripts import host_seam_audit

    probe = host_seam_audit.audit()["temporary_probes"]["jt054_3134"]
    assert probe["retired"] is True


def test_legacy_entity_placement_drives_use_complete_memory_comparison():
    from scripts import host_seam_audit

    hardening = host_seam_audit.audit()["legacy_drive_hardening"]
    for drive in ("drive_2cbe", "drive_2e4c", "drive_2b9a"):
        assert hardening[drive]["complete_a5"] is True
        assert hardening[drive]["complete_scratch"] is True


def test_host_seam_audit_recognizes_retired_3260_overflow_probe():
    from scripts import host_seam_audit

    probe = host_seam_audit.audit()["temporary_probes"]["seg5_3260_overflow_boundary"]
    assert probe["retired"] is True
