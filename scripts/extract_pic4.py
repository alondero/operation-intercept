#!/usr/bin/env python3
"""Extract PIC4/PIC1 in-game sprite resources to PNG.

PIC4 / PIC1 are NOT standard QuickDraw PICT — they are raw mask+color
buffers consumed directly by the game's CODE 2 transparent blitters
(jt#33 et al). Format per row:
    16 bytes of mask  (4 longs, each long = 8 pixels at 4bpp)
    16 bytes of color (4 longs, each long = 8 pixels at 4bpp)
Total: 32 bytes per row, 32 pixels per row.

Mask nibbles: 0x0 = opaque, 0xF = transparent.
Color nibbles index a 16-entry palette (clut 129 for PIC4, hardcoded B&W for PIC1).
"""
import os
import struct
import sys
import rsrcdump

try:
    from PIL import Image
except ImportError:
    sys.stderr.write("Pillow (PIL) is required: pip install pillow\n")
    sys.exit(1)


ROW_BYTES = 32          # 16 mask + 16 color — enemies/items (jt#33), 32×32
PIXELS_PER_ROW = 32     # 4 longs × 8 nibbles per long

# Wider row format for player ships (jt#34 blitter family).
# All 1760-byte sprites: 40 bytes per row = 5 mask longs + 5 color longs = 40×44.
WIDE_ROW_BYTES = 40
WIDE_PIXELS = 40

# Smaller row format for projectiles (jt#10 / jt#11 blitter family).
# Player shot = 88 bytes = 11 rows × 8 bytes (1 mask long + 1 color long = 8 px).
SMALL_ROW_BYTES = 8
SMALL_PIXELS = 8


def load_clut(rf, clut_id=129):
    """Decode a Mac clut resource into a list of (R, G, B) tuples."""
    clut = rf.tree[b'clut'][clut_id].data
    _seed, _flags, n_minus_1 = struct.unpack('>IHH', clut[:8])
    palette = []
    for i in range(n_minus_1 + 1):
        off = 8 + i * 8
        _value, r, g, b = struct.unpack('>HHHH', clut[off:off + 8])
        # Convert 16-bit channels to 8-bit (high byte is the canonical one)
        palette.append((r >> 8, g >> 8, b >> 8))
    return palette


def _decode_rgba(data, palette, row_bytes, pixels_per_row):
    rows = len(data) // row_bytes
    mask_bytes_per_row = row_bytes // 2
    img = Image.new('RGBA', (pixels_per_row, rows), (0, 0, 0, 0))
    pixels = img.load()
    for y in range(rows):
        row = data[y * row_bytes : (y + 1) * row_bytes]
        mask_bytes = row[:mask_bytes_per_row]
        color_bytes = row[mask_bytes_per_row:]
        for x_byte in range(mask_bytes_per_row):
            mask_b = mask_bytes[x_byte]
            color_b = color_bytes[x_byte]
            for nib in range(2):
                mask_nib = (mask_b >> (4 - nib * 4)) & 0xF
                color_nib = (color_b >> (4 - nib * 4)) & 0xF
                px = x_byte * 2 + nib
                if mask_nib == 0:
                    r, g, b = palette[color_nib]
                    pixels[px, y] = (r, g, b, 255)
    return img


def _select_format(data_len):
    """Return (row_bytes, pixels_per_row) for a PIC4/PIC1 resource by byte length.

    1760 bytes → 40-byte rows (jt#34 player ships, 40×44)
    1024 bytes → 32-byte rows (jt#33 enemies/items, 32×32)
      88 bytes →  8-byte rows (jt#10/11 projectiles, 8×11)
    """
    if data_len % WIDE_ROW_BYTES == 0 and data_len // WIDE_ROW_BYTES == 44:
        return WIDE_ROW_BYTES, WIDE_PIXELS
    if data_len % ROW_BYTES == 0:
        return ROW_BYTES, PIXELS_PER_ROW
    if data_len % SMALL_ROW_BYTES == 0:
        return SMALL_ROW_BYTES, SMALL_PIXELS
    return None


def decode_pic4(data, palette):
    fmt = _select_format(len(data))
    if not fmt:
        raise ValueError(f"PIC4 length {len(data)} not divisible by 40/32/8")
    return _decode_rgba(data, palette, *fmt)


def decode_pic1(data):
    bw_palette = [(255, 255, 255)] * 16
    bw_palette[15] = (0, 0, 0)
    fmt = _select_format(len(data))
    if not fmt:
        raise ValueError(f"PIC1 length {len(data)} not divisible by 40/32/8")
    return _decode_rgba(data, bw_palette, *fmt)


def sanitize_name(name):
    """Turn a Mac resource name into a safe filename component."""
    return ''.join(c if c.isalnum() else '_' for c in name).strip('_')


def main():
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <rsrc_file> [output_dir]")
        sys.exit(1)
    rsrc_path = sys.argv[1]
    output_dir = sys.argv[2] if len(sys.argv) > 2 else "assets/images/sprites"
    os.makedirs(output_dir, exist_ok=True)

    rf = rsrcdump.load(rsrc_path)
    palette = load_clut(rf, 129)

    for type_tag, decoder in [(b'PIC4', lambda d: decode_pic4(d, palette)),
                              (b'PIC1', decode_pic1)]:
        if type_tag not in rf.tree:
            continue
        type_name = type_tag.decode('ascii')
        for res_id in sorted(rf.tree[type_tag].keys()):
            res = rf.tree[type_tag][res_id]
            name = sanitize_name(res.name_str) if res.name_str else f'id{res_id}'
            out_name = f"{type_name}_{res_id:03d}_{name}.png"
            out_path = os.path.join(output_dir, out_name)
            try:
                img = decoder(res.data)
                img.save(out_path)
                print(f"  {out_name}: {img.width}x{img.height}")
            except Exception as e:
                print(f"  {out_name}: FAILED — {e}")


if __name__ == '__main__':
    main()
