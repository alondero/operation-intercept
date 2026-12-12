#!/usr/bin/env python3
"""Audit shipped PICT v2 opcode streams.

This is a format-walking audit, not a byte scan. It follows the opcode stream
and skips pixel rows using the same packed-row length rules as the renderer,
so opcode-looking bytes inside compressed image data are not false positives.
"""

from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RSRC = ROOT / "assets/mac" / "Operation Intercept.rsrc"


def be16(data, offset):
    return int.from_bytes(data[offset:offset + 2], "big")


def be32(data, offset):
    return int.from_bytes(data[offset:offset + 4], "big")


def rect(data, offset):
    return tuple(be16(data, offset + i) for i in (0, 2, 4, 6))


def pict_resources(path=RSRC):
    fork = Path(path).read_bytes()
    data_offset = be32(fork, 0)
    map_offset = be32(fork, 4)
    types = map_offset + be16(fork, map_offset + 24)
    out = {}
    for type_index in range(be16(fork, types) + 1):
        entry = types + 2 + 8 * type_index
        if fork[entry:entry + 4] != b"PICT":
            continue
        refs = types + be16(fork, entry + 6)
        for ref_index in range(be16(fork, entry + 4) + 1):
            ref = refs + 12 * ref_index
            resource_id = int.from_bytes(fork[ref:ref + 2], "big", signed=True)
            offset = data_offset + (int.from_bytes(fork[ref + 4:ref + 8], "big") & 0xFFFFFF)
            size = be32(fork, offset)
            out[resource_id] = fork[offset + 4:offset + 4 + size]
    return out


@dataclass
class PictAudit:
    resource_id: int
    size: int
    opcodes: list
    end_offset: int | None
    final_pos: int
    stop: str

    @property
    def reached_end(self):
        return self.end_offset is not None and self.final_pos == self.size


def skip_rows(data, pos, rowbytes, height, packed):
    for row in range(height):
        if packed and rowbytes >= 8:
            if rowbytes > 250:
                if pos + 2 > len(data):
                    return None, f"row {row} length word overruns resource"
                length = be16(data, pos)
                pos += 2
            else:
                if pos + 1 > len(data):
                    return None, f"row {row} length byte overruns resource"
                length = data[pos]
                pos += 1
            pos += length
        else:
            pos += rowbytes
        if pos > len(data):
            return None, f"row {row} data overruns resource"
    return pos, None


def parse_bits_header(data, pos):
    raw_rowbytes = be16(data, pos)
    pos += 2
    rowbytes = raw_rowbytes & 0x7FFF
    bounds = rect(data, pos)
    pos += 8
    if raw_rowbytes & 0x8000:
        pos += 36
        color_count = be16(data, pos + 6) + 1
        pos += 8 + color_count * 8
    pos += 8  # srcRect
    pos += 8  # dstRect
    pos += 2  # mode
    return pos, rowbytes, bounds


def audit_pict(resource_id, data):
    size = len(data)
    if size < 14:
        return PictAudit(resource_id, size, [], None, size, "short resource")
    pos = 2 + 8
    if be16(data, pos) != 0x0011 or data[pos + 2:pos + 4] != b"\x02\xff":
        return PictAudit(resource_id, size, [], None, pos, "not a PICT v2 header")
    pos += 4
    opcodes = []
    while pos + 2 <= size:
        if pos & 1:
            pos += 1
        if pos + 2 > size:
            break
        at = pos
        opcode = be16(data, pos)
        pos += 2
        opcodes.append((at, opcode))
        if opcode in (0x00FF, 0xFFFF):
            return PictAudit(resource_id, size, opcodes, at, pos, "end")
        if 0x0100 <= opcode <= 0x7FFF:
            pos += (opcode >> 7) & 0xFF
        elif opcode in (0x0000, 0x001E, 0x0048):
            pass
        elif opcode == 0x001F:
            pos += 6
        elif opcode == 0x0001:
            length = be16(data, pos)
            pos += 2
            if length < 2:
                return PictAudit(resource_id, size, opcodes, None, pos, f"bad clip length {length} after offset {at}")
            pos += length - 2
        elif opcode == 0x00A0:
            pos += 2
        elif opcode == 0x00A1:
            pos += 2
            length = be16(data, pos)
            pos += 2 + length
        elif opcode in (0x0090, 0x0091, 0x0098, 0x0099):
            packed = opcode in (0x0098, 0x0099)
            has_region = opcode in (0x0091, 0x0099)
            pos, rowbytes, bounds = parse_bits_header(data, pos)
            if has_region:
                region_size = be16(data, pos)
                pos += region_size
            pos, error = skip_rows(data, pos, rowbytes, bounds[2] - bounds[0], packed)
            if error:
                return PictAudit(resource_id, size, opcodes, None, size, f"opcode {opcode:04x} at {at}: {error}")
        else:
            return PictAudit(resource_id, size, opcodes, None, pos, f"unknown opcode {opcode:04x} at offset {at}")
        if pos > size:
            return PictAudit(resource_id, size, opcodes, None, pos, f"opcode {opcode:04x} at offset {at} overruns resource")
    return PictAudit(resource_id, size, opcodes, None, pos, "no end opcode")


def audit_all(path=RSRC):
    return {resource_id: audit_pict(resource_id, data) for resource_id, data in sorted(pict_resources(path).items())}


def main():
    audits = audit_all()
    failures = []
    for resource_id, audit in audits.items():
        state = "end" if audit.reached_end else audit.stop
        print(f"PICT {resource_id}: {state}; {len(audit.opcodes)} opcodes; final {audit.final_pos}/{audit.size}")
        if not audit.reached_end:
            failures.append(resource_id)
    if failures:
        raise SystemExit("PICT opcode audit failed for: " + ",".join(map(str, failures)))
    print(f"PICT opcode audit: {len(audits)} resources reach 0x00ff")


if __name__ == "__main__":
    main()
