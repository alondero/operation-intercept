#!/usr/bin/env python3
import json
import sys
import os

def decode_pascal_string(data, offset):
    """Decode Pascal string starting at offset in data (bytes).
    Returns (string, length_in_bytes)"""
    if offset >= len(data):
        return None, 0
    length = data[offset]
    if offset + 1 + length > len(data):
        return None, 0
    # Pascal strings are length-prefixed, no null terminator
    # MacRoman encoding; for simplicity assume ASCII compatible
    s = data[offset+1:offset+1+length].decode('mac_roman', errors='replace')
    return s, 1 + length

def main():
    json_path = 'resources/all_resources'
    if not os.path.exists(json_path):
        print(f"File not found: {json_path}")
        sys.exit(1)
    
    with open(json_path, 'r') as f:
        all_res = json.load(f)
    
    data_obj = all_res.get('DATA', {}).get('0', {})
    if not data_obj:
        print("DATA resource 0 not found")
        sys.exit(1)
    
    hex_data = data_obj.get('data', '')
    if not hex_data:
        print("No data field")
        sys.exit(1)
    
    # Convert hex string to bytes
    raw = bytes.fromhex(hex_data)
    print(f"DATA resource size: {len(raw)} bytes")
    
    offset = 0
    string_index = 0
    while offset < len(raw):
        # skip zeros? but assume contiguous Pascal strings
        s, consumed = decode_pascal_string(raw, offset)
        if consumed == 0:
            break
        print(f"{string_index:3d} offset 0x{offset:04X}: {repr(s)}")
        offset += consumed
        string_index += 1
    
    # Also try to find known menu strings
    print("\n--- Searching for menu strings ---")
    menu_strings = [
        "Overview.",
        "View or change settings.",
        "Key definitions.",
        "Highscores.",
        "Title screen.",
        "Start a new game.",
    ]
    offset = 0
    while offset < len(raw):
        s, consumed = decode_pascal_string(raw, offset)
        if consumed == 0:
            break
        if s in menu_strings:
            print(f"Found '{s}' at offset 0x{offset:04X}")
        offset += consumed

if __name__ == '__main__':
    main()