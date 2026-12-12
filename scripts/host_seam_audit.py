#!/usr/bin/env python3
"""Machine audit of hand-written host seams and exception markers.

The audit does not claim that every legacy adaptation is authentic. It pins the
complete exception inventory, requires every marker to carry a justification,
and requires every active fabrication ID to be both catalogued and explicitly
classified as archived or diagnostic-only.
"""

import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "docs" / "falsification-catalog.md"

ARCHIVED_FABRICATIONS = {"F-4", "F-5"}
DIAGNOSTIC_FABRICATIONS = {"F-22", "F-24", "F-32", "F-33", "F-35", "F-36"}
MARKER_RE = re.compile(r"//\s*(PLATFORM-ADAPT|FABRICATION|STUB)\b(?P<tail>[^\n]*)")


def iter_source_lines():
    for suffix in ("*.cpp", "*.h"):
        for path in sorted((ROOT / "src").rglob(suffix)):
            if "lifted" in path.parts:
                continue
            for line_number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                yield path, line_number, line


def marker_exceptions():
    rows = []
    for path, line_number, line in iter_source_lines():
        for match in MARKER_RE.finditer(line):
            rows.append({
                "kind": match.group(1),
                "file": str(path.relative_to(ROOT)),
                "line": line_number,
                "tail": match.group("tail").strip(),
                "text": line.strip(),
            })
    return rows


def empty_justifications(rows):
    empty = []
    for row in rows:
        tail = row["tail"]
        if row["kind"] == "FABRICATION":
            # The catalog ID is not itself a justification, but the catalog is
            # validated separately; a missing ID is reported there instead.
            continue
        justification = re.sub(r"^[:\u2014\- ]*", "", tail).strip()
        if row["kind"] == "STUB" and len(justification) < 8:
            path = ROOT / row["file"]
            lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
            nearby = " ".join(lines[row["line"]:min(len(lines), row["line"] + 5)])
            nearby = re.sub(r"//", "", nearby).strip()
            justification = nearby
        if len(justification) < 8:
            empty.append({"file": row["file"], "line": row["line"], "text": row["text"]})
    return empty


def fabrication_report(rows):
    catalog_text = CATALOG.read_text(encoding="utf-8", errors="replace")
    catalogued = set(re.findall(r"^## (F-\d+)", catalog_text, re.MULTILINE))
    used = set()
    missing = []
    for row in rows:
        if row["kind"] != "FABRICATION":
            continue
        match = re.search(r"FABRICATION:\s*(F-\d+)", row["text"])
        if not match:
            missing.append({"file": row["file"], "line": row["line"], "id": None})
            continue
        fabrication_id = match.group(1)
        used.add(fabrication_id)
        if fabrication_id not in catalogued:
            missing.append({"file": row["file"], "line": row["line"], "id": fabrication_id})
    classified = ARCHIVED_FABRICATIONS | DIAGNOSTIC_FABRICATIONS
    return {
        "used_ids": sorted(used, key=lambda item: int(item[2:])),
        "catalogued_ids": sorted(catalogued, key=lambda item: int(item[2:])),
        "missing_catalog_entries": missing,
        "archived_ids": sorted(used & ARCHIVED_FABRICATIONS),
        "diagnostic_ids": sorted(used & DIAGNOSTIC_FABRICATIONS, key=lambda item: int(item[2:])),
        "unclassified_ids": sorted(used - classified, key=lambda item: int(item[2:])),
    }


def temporary_probe_report():
    harness_source = (ROOT / "tests" / "asm_diff.cpp").read_text(encoding="utf-8", errors="replace")
    scanned_sources = [
        ROOT / "tests" / "asm_diff.cpp",
        ROOT / "src" / "seg5.cpp",
        ROOT / "src" / "globals.h",
        ROOT / "src" / "mac_compat.cpp",
    ]

    def drive_body(start_marker, end_marker):
        start = harness_source.index(start_marker)
        end = harness_source.index(end_marker, start)
        return harness_source[start:end]

    def retired_probe(drive_start, drive_end, callee_offset, mode_name):
        body = drive_body(drive_start, drive_end)
        install_present = f"m68k_write_memory_16(CODE_BASE_5 + 0x{callee_offset:04X}" in body
        mode_referenced = any(
            mode_name in path.read_text(encoding="utf-8", errors="replace")
            for path in scanned_sources
        )
        retired = not install_present and not mode_referenced
        return {
            "bounded": False,
            "retired": retired,
            "blocker": None if retired else f"callee probe 0x{callee_offset:04X} or {mode_name} is still present",
        }

    return {
        "jt054_3134": retired_probe(
            "static int drive_jt054(const Fn& fn)",
            "static int drive_3134",
            0x3134,
            "g_seg5_3134_probe_mode",
        ),
        "seg5_3260_overflow_boundary": retired_probe(
            "static int drive_2b9a(const Fn& fn)",
            "static int drive_jt057",
            0x3260,
            "g_seg5_3260_probe_mode",
        ),
    }


def legacy_drive_hardening_report():
    source = (ROOT / "tests" / "asm_diff.cpp").read_text(encoding="utf-8", errors="replace")

    def drive_body(name):
        start = source.index(f"static int {name}(")
        end = source.index("\n// ──", start)
        return source[start:end]

    report = {}
    for name in ("drive_2cbe", "drive_2e4c", "drive_2b9a"):
        body = drive_body(name)
        report[name] = {
            "complete_a5": "Complete A5 comparison" in body,
            "complete_scratch": "Complete scratch comparison" in body,
        }
    return report


def audit():
    rows = marker_exceptions()
    totals = {
        "platform_adapt": sum(row["kind"] == "PLATFORM-ADAPT" for row in rows),
        "fabrication_markers": sum(row["kind"] == "FABRICATION" for row in rows),
        "stub": sum(row["kind"] == "STUB" for row in rows),
    }
    return {
        "schema_version": 1,
        "scope": "hand-written src tree excluding the machine-lifted host implementation",
        "totals": totals,
        "empty_justifications": empty_justifications(rows),
        "fabrication": fabrication_report(rows),
        "temporary_probes": temporary_probe_report(),
        "legacy_drive_hardening": legacy_drive_hardening_report(),
    }


def main():
    report = audit()
    print(json.dumps(report, indent=2))
    failures = (
        bool(report["empty_justifications"])
        or bool(report["fabrication"]["missing_catalog_entries"])
        or bool(report["fabrication"]["unclassified_ids"])
        or not all(probe["bounded"] or probe["retired"] for probe in report["temporary_probes"].values())
        or not all(drive["complete_a5"] and drive["complete_scratch"] for drive in report["legacy_drive_hardening"].values())
    )
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
