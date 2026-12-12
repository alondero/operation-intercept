#!/usr/bin/env python3
"""Dump the CODE 1 startup resources from the original resource fork.

DATA 0 contains the non-zero words and ZERO 0 contains the run lengths used
to expand the original 12,808-byte A5 global image.
"""
import os
import struct
import sys

RSRC_PATH = 'extracted/Operation Intercept/Operation Intercept.rsrc'
OUT_PATH = 'assets/data_resource_0.bin'
ZERO_OUT_PATH = 'assets/zero_resource_0.bin'

APPLEDOUBLE_MAGIC = 0x00051607
APPLESINGLE_MAGIC = 0x00051600
ENTRY_RESOURCE_FORK = 2
A5_IMAGE_SIZE = 12808


def unwrap_appledouble(blob: bytes) -> bytes:
    magic, version = struct.unpack('>II', blob[:8])
    if magic not in (APPLEDOUBLE_MAGIC, APPLESINGLE_MAGIC):
        return blob  # already raw
    num_entries = struct.unpack('>H', blob[24:26])[0]
    for i in range(num_entries):
        e = 26 + i * 12
        eid, eoff, elen = struct.unpack('>III', blob[e:e + 12])
        if eid == ENTRY_RESOURCE_FORK:
            return blob[eoff:eoff + elen]
    sys.exit("AppleDouble file has no resource fork entry")


def parse_resource_fork(blob: bytes):
    data_off, map_off, data_len, map_len = struct.unpack('>IIII', blob[:16])
    type_list_off_rel = struct.unpack('>H', blob[map_off + 24:map_off + 26])[0]
    type_list_abs = map_off + type_list_off_rel
    num_types = struct.unpack('>H', blob[type_list_abs:type_list_abs + 2])[0] + 1
    types = {}
    for i in range(num_types):
        entry = type_list_abs + 2 + i * 8
        tag = blob[entry:entry + 4]
        n_minus_1, ref_off_rel = struct.unpack('>HH', blob[entry + 4:entry + 8])
        n = n_minus_1 + 1
        ref_abs = type_list_abs + ref_off_rel
        refs = []
        for j in range(n):
            r = ref_abs + j * 12
            res_id = struct.unpack('>h', blob[r:r + 2])[0]
            data_off_packed = struct.unpack('>I', b'\x00' + blob[r + 5:r + 8])[0]
            res_data_abs = data_off + data_off_packed
            res_len = struct.unpack('>I', blob[res_data_abs:res_data_abs + 4])[0]
            res_bytes = blob[res_data_abs + 4:res_data_abs + 4 + res_len]
            refs.append((res_id, res_bytes))
        types[tag] = refs
    return types


def expand_a5_image(data: bytes, zero: bytes) -> bytes:
    """Reproduce CODE 1's DATA/ZERO expansion into the A5 byte image."""
    if len(data) % 2 or len(zero) % 2:
        raise ValueError("DATA and ZERO must contain whole words")
    image = bytearray()
    zero_cursor = 0
    for source in range(0, len(data), 2):
        word = data[source:source + 2]
        image.extend(word)
        if word == b'\0\0':
            if zero_cursor + 2 > len(zero):
                raise ValueError("DATA contains more zero runs than ZERO")
            count = struct.unpack('>H', zero[zero_cursor:zero_cursor + 2])[0]
            zero_cursor += 2
            # The branch enters at DBRA, so a count of N emits N bytes, not
            # N+1. This is the subtle part of CODE 1 offsets 0x6E-0x76.
            image.extend(bytes(count))
    if zero_cursor != len(zero):
        raise ValueError("ZERO contains unused run counts")
    if len(image) != A5_IMAGE_SIZE:
        raise ValueError(f"expanded A5 image is {len(image)}, expected {A5_IMAGE_SIZE}")
    return bytes(image)


def main():
    if not os.path.exists(RSRC_PATH):
        sys.exit(f"missing: {RSRC_PATH}")
    with open(RSRC_PATH, 'rb') as f:
        wrapped = f.read()
    blob = unwrap_appledouble(wrapped)
    types = parse_resource_fork(blob)
    targets = (
        (b'DATA', OUT_PATH),
        (b'ZERO', ZERO_OUT_PATH),
    )
    for resource_type, output_path in targets:
        entries = types.get(resource_type, [])
        label = resource_type.decode('ascii')
        if not entries:
            sys.exit(f"no {label} resource found")
        for res_id, res_bytes in entries:
            print(f"{label} {res_id}: {len(res_bytes)} bytes")
        target = next((data for resource_id, data in entries if resource_id == 0), None)
        if target is None:
            sys.exit(f"{label} 0 not found")
        os.makedirs(os.path.dirname(output_path), exist_ok=True)
        with open(output_path, 'wb') as f:
            f.write(target)
        print(f"wrote {output_path} ({len(target)} bytes)")


if __name__ == '__main__':
    main()
