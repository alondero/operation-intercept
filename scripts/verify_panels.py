#!/usr/bin/env python3
"""
verify_panels.py — Compare gameplay screenshot against reference.

Usage:
  python3 scripts/verify_panels.py /tmp/capture.bmp docs/reference-screens/gameplay.png

Reports:
  - P1 panel visible width (leftmost-rightmost non-black column per row, averaged)
  - P2 panel visible width
  - Fuel bar position (x, y, w, h) within P1 panel
  - Color histogram (R/G/B) for panel regions
  - Pixel-level diff score vs reference
"""

import sys
import struct

# Panel regions in 640x480 screenshot
P1_REGION = (558, 0, 82, 245)   # x, y, w, h
P2_REGION = (558, 330, 82, 150)
FUEL_BAR_REGION = (564, 230, 70, 10)  # within P1 panel


def load_bmp(filepath):
    """Load a BMP file into a 2D list of RGBA tuples (no numpy)."""
    with open(filepath, 'rb') as f:
        # Parse BMP header
        f.seek(10)
        data_offset = struct.unpack('<I', f.read(4))[0]

        f.seek(18)
        width = struct.unpack('<I', f.read(4))[0]
        height = struct.unpack('<I', f.read(4))[0]

        f.seek(28)
        bits_per_pixel = struct.unpack('<H', f.read(2))[0]

        f.seek(data_offset)

        pixels = []
        for y in range(height):
            row = []
            for x in range(width):
                b = f.read(1)[0]
                g = f.read(1)[0]
                r = f.read(1)[0]
                a = f.read(1)[0]
                row.append((r, g, b, a))
            pixels.append(row)

    # BMP is bottom-up; flip
    pixels.reverse()
    return pixels


def load_png_px(filepath):
    """Load PNG via Pillow, return 2D RGBA list."""
    from PIL import Image
    img = Image.open(filepath).convert('RGBA')
    w, h = img.size
    data = list(img.getdata())
    rows = []
    for y in range(h):
        row = []
        for x in range(w):
            row.append(data[y * w + x])
        rows.append(row)
    return rows, w, h


def get_region_pixels(pixels, x, y, w, h):
    """Extract a rectangular region as a 2D list of RGBA tuples."""
    region = []
    for ry in range(y, y + h):
        row = []
        for rx in range(x, x + w):
            row.append(pixels[ry][rx])
        region.append(row)
    return region


def compute_panel_width(region):
    """
    For each row in the region, find the rightmost non-black column.
    Return the 90th percentile of rightmost columns (ignoring sparse outliers).
    """
    rightmost_per_row = []
    for row in region:
        for col_idx in range(len(row) - 1, -1, -1):
            r, g, b, a = row[col_idx]
            if max(r, g, b) > 10:  # non-black threshold
                rightmost_per_row.append(col_idx)
                break

    if not rightmost_per_row:
        return 0

    rightmost_per_row.sort()
    return rightmost_per_row[int(len(rightmost_per_row) * 0.9)]


def compute_left_edge(region):
    """Find the leftmost non-black column (10th percentile)."""
    leftmost_per_row = []
    for row in region:
        for col_idx in range(len(row)):
            r, g, b, a = row[col_idx]
            if max(r, g, b) > 10:
                leftmost_per_row.append(col_idx)
                break

    if not leftmost_per_row:
        return 0

    leftmost_per_row.sort()
    return leftmost_per_row[int(len(leftmost_per_row) * 0.1)]


def detect_fuel_bar(region):
    """
    Scan for the fuel bar fill within the P1 panel.
    Returns (fill_start, fill_end) relative to region x=0.
    Fuel bar is at y=230 within P1 panel (region y=230 is row index 230 in P1's coordinate).
    """
    # Fuel bar region: y=230 to y=240, x starts at 6
    bar_y_start = 230
    bar_y_end = 240
    bar_x_start = 6

    fill_start = None
    fill_end = None

    for ry in range(bar_y_start, min(bar_y_end, len(region))):
        row = region[ry]
        for i in range(bar_x_start, len(row)):
            r, g, b, a = row[i]
            if max(r, g, b) > 30:  # not dark background
                if fill_start is None:
                    fill_start = i
                fill_end = i

    if fill_start is None:
        return None

    return (fill_start, fill_end - fill_start + 1)


def color_histogram(region):
    """Compute 16-bin histogram per channel for non-black pixels."""
    from collections import Counter
    r_bins = Counter()
    g_bins = Counter()
    b_bins = Counter()

    for row in region:
        for r, g, b, a in row:
            if max(r, g, b) > 10:
                r_bins[r // 16] += 1
                g_bins[g // 16] += 1
                b_bins[b // 16] += 1

    return dict(r_bins), dict(g_bins), dict(b_bins)


def diff_score(capture_px, ref_px, cap_x, cap_y, ref_x, ref_y, w, h):
    """
    Compute sum of absolute channel differences between two same-size regions.
    If dimensions differ, downsample reference to match.
    """
    total_diff = 0
    count = 0

    for ry in range(h):
        for rx in range(w):
            cy = cap_y + ry
            cx = cap_x + rx

            # Capture pixel
            cr, cg, cb, ca = capture_px[cy][cx]

            # Reference pixel — try to match scale
            ry_s = int(ry * len(ref_px) / h)
            rx_s = int(rx * (len(ref_px[0]) if ref_px else w) / w)
            ry_s = min(ry_s, len(ref_px) - 1)
            rx_s = min(rx_s, len(ref_px[0]) - 1 if ref_px else w - 1)
            rr, rg, rb, ra = ref_px[ry_s][rx_s]

            total_diff += abs(cr - rr) + abs(cg - rg) + abs(cb - rb)
            count += 1

    return total_diff / max(count, 1)


def main():
    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <capture.bmp> <reference.png>")
        sys.exit(1)

    capture_path = sys.argv[1]
    reference_path = sys.argv[2]

    # Load capture BMP
    print(f"Loading capture: {capture_path}")
    capture = load_bmp(capture_path)
    cap_h = len(capture)
    cap_w = len(capture[0]) if cap_h > 0 else 0
    print(f"  Capture size: {cap_w}x{cap_h}")

    # Load reference PNG
    print(f"Loading reference: {reference_path}")
    try:
        from PIL import Image
        ref_img = Image.open(reference_path).convert('RGBA')
        ref_w, ref_h = ref_img.size
        ref_data = list(ref_img.getdata())
        ref = []
        for y in range(ref_h):
            row = []
            for x in range(ref_w):
                row.append(ref_data[y * ref_w + x])
            ref.append(row)
        print(f"  Reference size: {ref_w}x{ref_h}")
    except ImportError:
        print("WARNING: Pillow not available, skipping reference comparison")
        ref = None

    # Extract regions
    p1_capture = get_region_pixels(capture, *P1_REGION)
    p2_capture = get_region_pixels(capture, *P2_REGION)

    print("\n=== P1 Panel Metrics ===")
    p1_width = compute_panel_width(p1_capture)
    p1_left = compute_left_edge(p1_capture)
    fuel_bar = detect_fuel_bar(p1_capture)
    hist_r, hist_g, hist_b = color_histogram(p1_capture)

    print(f"  Visible width: {p1_width} px")
    print(f"  Left edge (10th pct): {p1_left} px")
    print(f"  Fuel bar detected: start={fuel_bar[0] if fuel_bar else 'N/A'}, "
          f"width={fuel_bar[1] if fuel_bar else 'N/A'}")
    print(f"  R histogram (16 bins): {dict(sorted(hist_r.items())[:5])}...")
    print(f"  G histogram: {dict(sorted(hist_g.items())[:5])}...")
    print(f"  B histogram: {dict(sorted(hist_b.items())[:5])}...")

    print("\n=== P2 Panel Metrics ===")
    p2_width = compute_panel_width(p2_capture)
    p2_left = compute_left_edge(p2_capture)
    print(f"  Visible width: {p2_width} px")
    print(f"  Left edge (10th pct): {p2_left} px")

    # Diff vs reference
    if ref is not None:
        print("\n=== Reference Comparison ===")
        # Scale P1 region from reference
        # Reference is 643x483, capture is 640x480
        # P1 in capture: x=558, y=0, w=82, h=245
        # P1 in ref: approx x=558*643/640, y=0, w=82*643/640, h=245
        ref_p1_x = int(558 * ref_w / 640)
        ref_p1_y = 0
        ref_p1_w = int(82 * ref_w / 640)
        ref_p1_h = int(245 * ref_h / 480)

        d = diff_score(capture, ref, 558, 0, ref_p1_x, ref_p1_y, 82, 245)
        print(f"  P1 region diff score: {d:.2f} (lower is better, 0=identical)")
    else:
        print("\nInstall Pillow for reference comparison: pip install pillow")


if __name__ == '__main__':
    main()