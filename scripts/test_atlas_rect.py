#!/usr/bin/env python3
"""
test_atlas_rect.py — Test atlas rect rendering without running the game.

Usage:
  # Test P1 panel at current rect
  python3 scripts/test_atlas_rect.py --p1

  # Test P2 panel at current rect
  python3 scripts/test_atlas_rect.py --p2

  # Test custom rect
  python3 scripts/test_atlas_rect.py --src-x 0 --src-y 0 --src-w 26 --src-h 245 --dst-w 82 --dst-h 245

Output:
  test_output/P1_panel_test.png — rendered test panel
  Console metrics: visible width, color distribution, edge positions
"""

import os
import sys
import argparse
from PIL import Image

ATLAS_PATH = 'assets/images/128.4-bitpictures.png'
OUTPUT_DIR = 'test_output'

# Current working rects from sprite_defs.h (updated 2026-04-13)
# PICT128_PANEL_P1_HUD = { 7, 0, 43, 158 }
# PICT128_PANEL_P2_HUD = { 7, 0, 43, 158 }
DEFAULT_P1 = (7, 0, 43, 158, 82, 158)   # src_x, src_y, src_w, src_h, dst_w, dst_h
DEFAULT_P2 = (7, 0, 43, 158, 82, 158)


def load_atlas():
    """Load atlas 128 as PIL Image."""
    if not os.path.exists(ATLAS_PATH):
        raise FileNotFoundError(f"Atlas not found: {ATLAS_PATH}")
    return Image.open(ATLAS_PATH).convert('RGBA')


def render_rect(atlas, src_x, src_y, src_w, src_h, dst_w, dst_h):
    """
    Extract source rect from atlas, scale to destination size.
    Simulates SDL_RenderCopy(renderer, tex, &src, &dst).
    Uses NEAREST to mimic pixel-art scaling.
    """
    src_region = atlas.crop((src_x, src_y, src_x + src_w, src_y + src_h))
    scaled = src_region.resize((dst_w, dst_h), Image.NEAREST)
    return scaled


def analyze_panel(pil_image):
    """
    Compute metrics for a rendered panel image.
    Returns dict with: visible_width, left_edge, color_dominance.
    """
    pixels = list(pil_image.getdata())
    w, h = pil_image.size

    # Convert to 2D list
    rows = []
    for y in range(h):
        row = []
        for x in range(w):
            row.append(pixels[y * w + x])
        rows.append(row)

    # Rightmost non-black column per row (scan from right)
    rightmost = []
    leftmost = []
    for row in rows:
        # Find rightmost: scan from right side
        rx_found = False
        for x in range(len(row) - 1, -1, -1):
            r, g, b, a = row[x]
            if max(r, g, b) > 10:
                rightmost.append(x)
                rx_found = True
                break
        if not rx_found:
            rightmost.append(-1)

        # Find leftmost: scan from left side
        lx_found = False
        for x in range(len(row)):
            r, g, b, a = row[x]
            if max(r, g, b) > 10:
                leftmost.append(x)
                lx_found = True
                break
        if not lx_found:
            leftmost.append(-1)

    # Filter -1 entries
    rightmost_valid = [x for x in rightmost if x >= 0]
    leftmost_valid = [x for x in leftmost if x >= 0]

    rightmost_valid.sort()
    leftmost_valid.sort()

    visible_width = 0
    if rightmost_valid and leftmost_valid:
        max_right = rightmost_valid[int(len(rightmost_valid) * 0.9)]
        min_left = leftmost_valid[int(len(leftmost_valid) * 0.1)]
        visible_width = max_right - min_left

    avg_left = sum(leftmost_valid) / max(len(leftmost_valid), 1) if leftmost_valid else 0

    # Color dominance
    from collections import Counter
    colors = Counter()
    for row in rows:
        for px in row:
            r, g, b, a = px
            if max(r, g, b) > 10:
                if r > 150 and g < 50 and b < 50:
                    colors['red'] += 1
                elif g > 100 and r < 100 and b < 100:
                    colors['green'] += 1
                elif r > 200 and g > 200 and b < 50:
                    colors['yellow'] += 1
                elif r > 150 and g > 150 and b > 150:
                    colors['white'] += 1
                elif r > 100 and g > 50 and b < 50:
                    colors['orange'] += 1

    return {
        'visible_width': visible_width,
        'left_edge': avg_left,
        'rightmost_90th': rightmost_valid[int(len(rightmost_valid) * 0.9)] if rightmost_valid else 0,
        'leftmost_10th': leftmost_valid[int(len(leftmost_valid) * 0.1)] if leftmost_valid else 0,
        'color_dominance': dict(colors.most_common(5)),
        'rows_with_content': len(rightmost_valid),
        'total_rows': h
    }


def main():
    parser = argparse.ArgumentParser(description='Test atlas rect rendering')
    parser.add_argument('--p1', action='store_true', help='Test P1 panel at current rect')
    parser.add_argument('--p2', action='store_true', help='Test P2 panel at current rect')
    parser.add_argument('--src-x', type=int, default=0)
    parser.add_argument('--src-y', type=int, default=0)
    parser.add_argument('--src-w', type=int, default=26)
    parser.add_argument('--src-h', type=int, default=245)
    parser.add_argument('--dst-w', type=int, default=82)
    parser.add_argument('--dst-h', type=int, default=245)
    parser.add_argument('--output', type=str, default=None)

    args = parser.parse_args()

    os.makedirs(OUTPUT_DIR, exist_ok=True)
    atlas = load_atlas()

    if args.p1:
        src = DEFAULT_P1
        output_name = 'P1_panel_test.png'
    elif args.p2:
        src = DEFAULT_P2
        output_name = 'P2_panel_test.png'
    else:
        src = (args.src_x, args.src_y, args.src_w, args.src_h, args.dst_w, args.dst_h)
        output_name = 'custom_panel_test.png'

    rendered = render_rect(atlas, *src)
    metrics = analyze_panel(rendered)

    output_path = os.path.join(OUTPUT_DIR, args.output or output_name)
    rendered.save(output_path)

    print(f"Saved: {output_path}")
    print(f"Source rect: ({src[0]}, {src[1]}, {src[2]}x{src[3]})")
    print(f"Dest size: {src[4]}x{src[5]})")
    print(f"Metrics:")
    print(f"  Visible width: {metrics['visible_width']} px")
    print(f"  Left edge (10th pct): {metrics['left_edge']:.1f}")
    print(f"  Rightmost (90th pct): {metrics['rightmost_90th']}")
    print(f"  Rows with content: {metrics['rows_with_content']}/{metrics['total_rows']}")
    print(f"  Color dominance: {metrics['color_dominance']}")


if __name__ == '__main__':
    main()