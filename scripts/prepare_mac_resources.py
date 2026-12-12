#!/usr/bin/env python3
"""Package unchanged original forks and an independent oracle resource bank."""
from __future__ import annotations
import hashlib
import json
from pathlib import Path
import struct
from dump_data_resource import unwrap_appledouble, parse_resource_fork, expand_a5_image

ROOT = Path(__file__).resolve().parents[1]
FORKS = ((17, "Operation Intercept"), (7, "Sounds"))
EXPECTED = {"Operation Intercept": "9ca63da3c6d39158fe15ba1cdd6497320c2aac7ec1dfcb06ab24d45587c7a740",
            "Sounds": "be512e3c69b49bcc19e689d07baf122803113a195095f26dadec42628e43b82a"}


def metadata(blob: bytes) -> dict:
    data, resource_map, _, _ = struct.unpack_from(">IIII", blob)
    types = resource_map + struct.unpack_from(">H", blob, resource_map + 24)[0]
    names = resource_map + struct.unpack_from(">H", blob, resource_map + 26)[0]
    rows = {}
    for i in range(struct.unpack_from(">H", blob, types)[0] + 1):
        type_pos = types + 2 + i * 8
        tag, count, offset = struct.unpack_from(">4sHH", blob, type_pos)
        for j in range(count + 1):
            ref = types + offset + j * 12
            ident, name_offset, attributes = struct.unpack_from(">hHB", blob, ref)
            if name_offset == 65535:
                name = b""
            else:
                name_pos = names + name_offset
                name = blob[name_pos + 1:name_pos + 1 + blob[name_pos]]
            rows[(tag, ident)] = (attributes, name)
    return rows


def bank(forks: list[tuple[int, bytes]]) -> bytes:
    packet = bytearray(b"OIR1" + struct.pack(">I", len(forks)))
    for reference, raw in forks:
        info = metadata(raw)
        entries = {(tag, ident): data for tag, rows in parse_resource_fork(raw).items()
                   for ident, data in rows}
        packet.extend(struct.pack(">hI", reference, len(entries)))
        for (tag, ident), data in sorted(entries.items()):
            attributes, name = info[(tag, ident)]
            packet.extend(struct.pack(">4shBBI", tag, ident, attributes, len(name), len(data)))
            packet.extend(name)
            packet.extend(data)
    return bytes(packet)


def prepare() -> dict:
    target = ROOT / "assets/mac"
    target.mkdir(parents=True, exist_ok=True)
    rows, forks = [], []
    for reference, name in FORKS:
        source = ROOT / "extracted/Operation Intercept" / f"{name}.rsrc"
        raw = unwrap_appledouble(source.read_bytes())
        if hashlib.sha256(raw).hexdigest() != EXPECTED[name]:
            raise ValueError(f"Original fork fingerprint differs: {name}")
        destination = target / source.name
        destination.write_bytes(raw)
        forks.append((reference, raw))
        rows.append({"path": destination.relative_to(ROOT).as_posix(), "bytes": len(raw),
                     "sha256": hashlib.sha256(raw).hexdigest(),
                     "wrapped_source_sha256": hashlib.sha256(source.read_bytes()).hexdigest()})
    oracle = prepare_oracle()
    manifest = {"schema_version": 1, "conversion": "none; AppleDouble envelope removed only",
                "forks": rows, "oracle_bank_sha256": hashlib.sha256(oracle.read_bytes()).hexdigest()}
    (target / "manifest.json").write_bytes((json.dumps(manifest, indent=2) + "\n").encode())
    return manifest


def prepare_oracle() -> Path:
    """Regenerate evidence from shipped forks without requiring extracted files."""
    forks = []
    for reference, name in FORKS:
        raw = (ROOT / "assets/mac" / f"{name}.rsrc").read_bytes()
        if hashlib.sha256(raw).hexdigest() != EXPECTED[name]:
            raise ValueError(f"Shipped fork fingerprint differs: {name}")
        forks.append((reference, raw))
    oracle = ROOT / "artifacts/startup-resource-oracle.bin"
    oracle.parent.mkdir(parents=True, exist_ok=True)
    oracle.write_bytes(bank(forks))
    app = parse_resource_fork(forks[0][1])
    a5 = expand_a5_image(dict(app[b"DATA"])[0], dict(app[b"ZERO"])[0])
    (ROOT / "artifacts/startup-resource-a5.bin").write_bytes(a5)
    return oracle


if __name__ == "__main__":
    print(json.dumps(prepare(), indent=2))
