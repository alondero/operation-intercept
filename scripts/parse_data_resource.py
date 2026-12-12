#!/usr/bin/env python3
import rsrcdump

rf = rsrcdump.load('extracted/Operation Intercept/Operation Intercept.rsrc')
data0 = rf.tree[b'DATA'][0].data
print(f"DATA 0 total size: {len(data0)} bytes")

# Parse Pascal strings
offset = 0
idx = 0
while offset < len(data0):
    # Skip null bytes
    if data0[offset] == 0:
        offset += 1
        continue
    length = data0[offset]
    if length > 100:  # sanity check
        print(f"  [{idx:3d}] offset 0x{offset:04X}: UNusual length byte 0x{length:02X}, skipping")
        offset += 1
        continue
    if offset + 1 + length > len(data0):
        print(f"  [{idx:3d}] offset 0x{offset:04X}: would exceed buffer, stopping")
        break
    s = data0[offset+1:offset+1+length].decode('mac_roman', errors='replace')
    print(f"  [{idx:3d}] offset 0x{offset:04X} len={length:3d}: {repr(s)}")
    offset += 1 + length
    idx += 1
    if idx > 200:
        print("... (truncated)")
        break
