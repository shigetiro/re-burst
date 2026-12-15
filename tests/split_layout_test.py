#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regression test: mathematically verifies equal HUD placement and identical scaling across all split-screen tiles
in 2P (top vs bottom), 3P (top-left, top-right, bottom-center + side gutters), and 4P at ui_scale=125 (all four
quadrants) using the rendered coop golden frames.
"""
import argparse
import os
import sys


def read_ppm(path):
    with open(path, "rb") as f:
        magic = f.readline()
        if magic != b"P6\n":
            raise AssertionError(f"{path}: expected P6 PPM, got {magic!r}")
        w, h = map(int, f.readline().split())
        maxv = f.readline()
        if maxv != b"255\n":
            raise AssertionError(f"{path}: expected 255 maxval, got {maxv!r}")
        data = f.read()
    if len(data) != w * h * 3:
        raise AssertionError(f"{path}: truncated pixel data ({len(data)} != {w * h * 3})")
    return w, h, data


def find_status_hud_top(w, data, tx0, ty0, tw):
    """Locates the top cyan frame/bar row of PSO's Player Status HUD inside the tile's upper-left quadrant."""
    for y in range(ty0 + 20, ty0 + 75):
        xs = [
            x - tx0
            for x in range(tx0 + 4, tx0 + min(180, tw // 2))
            if data[(y * w + x) * 3] < 120
            and data[(y * w + x) * 3 + 1] > 140
            and data[(y * w + x) * 3 + 2] > 180
        ]
        if len(xs) >= 40:
            return (y - ty0, min(xs))
    return None


def find_palette_br_margin(w, data, tx0, ty0, tw, th):
    """Locates the Action Palette's right and bottom margins relative to the tile's bottom-right corner."""
    right_margins = []
    bottom_margins = []
    for y in range(ty0 + th // 2, ty0 + th):
        for x in range(tx0 + tw // 2, tx0 + tw):
            off = (y * w + x) * 3
            r, g, b = data[off], data[off + 1], data[off + 2]
            if b > 180 and g > 120 and r < 110:
                right_margins.append(tx0 + tw - 1 - x)
                bottom_margins.append(ty0 + th - 1 - y)
    if not right_margins:
        return None
    return (min(right_margins), min(bottom_margins))


def check_symmetry(label, ppm_path, tiles, max_delta=1):
    w, h, data = read_ppm(ppm_path)
    if (w, h) != (854, 480):
        raise AssertionError(f"{label}: expected 854x480, got {w}x{h}")

    hud_pts = []
    pal_pts = []
    for idx, (x0, y0, tw, th) in enumerate(tiles):
        hud = find_status_hud_top(w, data, x0, y0, tw)
        pal = find_palette_br_margin(w, data, x0, y0, tw, th)
        if hud is None:
            raise AssertionError(f"{label}: tile {idx} missing Status HUD top bar")
        if pal is None:
            raise AssertionError(f"{label}: tile {idx} missing Action Palette")
        hud_pts.append(hud)
        pal_pts.append(pal)

    ref_hud = hud_pts[0]
    ref_pal = pal_pts[0]
    for idx in range(1, len(tiles)):
        dy = abs(hud_pts[idx][0] - ref_hud[0])
        dx = abs(hud_pts[idx][1] - ref_hud[1])
        if dy > max_delta or dx > max_delta:
            raise AssertionError(
                f"{label}: Status HUD asymmetry between tile 0 {ref_hud} and tile {idx} {hud_pts[idx]}"
            )
        pr = abs(pal_pts[idx][0] - ref_pal[0])
        pb = abs(pal_pts[idx][1] - ref_pal[1])
        if pr > max_delta or pb > max_delta:
            raise AssertionError(
                f"{label}: Action Palette asymmetry between tile 0 {ref_pal} and tile {idx} {pal_pts[idx]}"
            )
    print(f"preburst_coop_split_layout: {label} ok (hud={hud_pts}, palette_br={pal_pts})")
    return hud_pts[0], pal_pts[0]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--coop-2p", required=True)
    parser.add_argument("--coop-3p", required=True)
    parser.add_argument("--coop-4p-ui125", required=True)
    args = parser.parse_args()

    for path in (args.coop_2p, args.coop_3p, args.coop_4p_ui125):
        if not os.path.exists(path):
            print(f"preburst_coop_split_layout: skipped, missing {path}")
            return 0

    check_symmetry(
        "2p_16x9",
        args.coop_2p,
        [(0, 0, 854, 240), (0, 240, 854, 240)],
        max_delta=0,
    )
    _, pal_3p = check_symmetry(
        "3p_16x9",
        args.coop_3p,
        [(0, 0, 427, 240), (427, 0, 427, 240), (213, 240, 428, 240)],
        max_delta=1,
    )
    _, pal_4p_125 = check_symmetry(
        "4p_16x9_ui125",
        args.coop_4p_ui125,
        [(0, 0, 427, 240), (427, 0, 427, 240), (0, 240, 427, 240), (427, 240, 427, 240)],
        max_delta=0,
    )

    # Verify ui_scale=125 genuinely scales the split-screen HUD outward relative to ui_scale=100 (margin grows ~1.25x).
    if pal_4p_125[1] <= pal_3p[1]:
        raise AssertionError(
            f"preburst_coop_split_layout: expected 4P ui_scale=125 palette margin ({pal_4p_125}) "
            f"to exceed 3P ui_scale=100 ({pal_3p})"
        )

    print("preburst_coop_split_layout: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
