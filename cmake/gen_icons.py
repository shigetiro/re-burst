#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generates pre:burst runtime and platform icons from assets/icon.png using Python stdlib only."""

import argparse
import os
import struct
import zlib
from pathlib import Path

PNG_SIG = b"\x89PNG\r\n\x1a\n"


def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_rgba_png(path: Path) -> tuple[int, int, bytearray]:
    data = path.read_bytes()
    if not data.startswith(PNG_SIG):
        raise ValueError(f"{path} is not a PNG file")
    pos = len(PNG_SIG)
    width = height = bit_depth = color_type = interlace = 0
    idat = bytearray()
    while pos + 8 <= len(data):
        length, ctype = struct.unpack(">I4s", data[pos : pos + 8])
        chunk = data[pos + 8 : pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            width, height, bit_depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", chunk)
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    if bit_depth != 8 or interlace != 0 or color_type not in (2, 6):
        raise ValueError(
            f"{path}: expected 8-bit non-interlaced RGB/RGBA PNG (got depth={bit_depth}, type={color_type}, interlace={interlace})"
        )
    bpp = 4 if color_type == 6 else 3
    raw = zlib.decompress(bytes(idat))
    stride = width * bpp
    rgba = bytearray(width * height * 4)
    prev = bytearray(stride)
    in_pos = 0
    for y in range(height):
        ftype = raw[in_pos]
        in_pos += 1
        row = bytearray(raw[in_pos : in_pos + stride])
        in_pos += stride
        if ftype == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif ftype == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif ftype == 3:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif ftype == 4:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + _paeth(a, b, c)) & 0xFF
        elif ftype != 0:
            raise ValueError(f"{path}: unsupported PNG filter {ftype}")
        prev = row
        out_off = y * width * 4
        if bpp == 4:
            rgba[out_off : out_off + width * 4] = row
        else:
            for x in range(width):
                s = x * 3
                d = out_off + x * 4
                rgba[d : d + 4] = bytes((row[s], row[s + 1], row[s + 2], 255))
    return width, height, rgba


def resize_area(src_w: int, src_h: int, src: bytearray, dst_w: int, dst_h: int) -> bytearray:
    """Fast area-averaged downsampler for RGBA8 images (with premultiplied alpha)."""
    if src_w == dst_w and src_h == dst_h:
        return bytearray(src)
    # Use integer block averaging when src is an exact multiple of dst (common for 2048 -> 1024..16).
    if src_w % dst_w == 0 and src_h % dst_h == 0:
        fx = src_w // dst_w
        fy = src_h // dst_h
        area = fx * fy
        dst = bytearray(dst_w * dst_h * 4)
        for dy in range(dst_h):
            sy0 = dy * fy
            for dx in range(dst_w):
                sx0 = dx * fx
                sr = sg = sb = sa = 0
                for oy in range(fy):
                    row_off = ((sy0 + oy) * src_w + sx0) * 4
                    for ox in range(fx):
                        p = row_off + ox * 4
                        a = src[p + 3]
                        sr += src[p] * a
                        sg += src[p + 1] * a
                        sb += src[p + 2] * a
                        sa += a
                dp = (dy * dst_w + dx) * 4
                out_a = (sa + area // 2) // area
                if sa > 0:
                    dst[dp] = min(255, (sr + sa // 2) // sa)
                    dst[dp + 1] = min(255, (sg + sa // 2) // sa)
                    dst[dp + 2] = min(255, (sb + sa // 2) // sa)
                dst[dp + 3] = out_a
        return dst

    dst = bytearray(dst_w * dst_h * 4)
    scale_x = src_w / dst_w
    scale_y = src_h / dst_h
    for dy in range(dst_h):
        y0 = dy * scale_y
        y1 = (dy + 1) * scale_y
        iy0 = int(y0)
        iy1 = min(src_h - 1, int(y1))
        for dx in range(dst_w):
            x0 = dx * scale_x
            x1 = (dx + 1) * scale_x
            ix0 = int(x0)
            ix1 = min(src_w - 1, int(x1))
            wr = wg = wb = wa = wsum = 0.0
            for sy in range(iy0, iy1 + 1):
                wy = min(float(sy + 1), y1) - max(float(sy), y0)
                if wy <= 0.0:
                    continue
                row_off = sy * src_w * 4
                for sx in range(ix0, ix1 + 1):
                    wx = min(float(sx + 1), x1) - max(float(sx), x0)
                    if wx <= 0.0:
                        continue
                    w = wx * wy
                    p = row_off + sx * 4
                    a = src[p + 3]
                    aw = w * a
                    wr += src[p] * aw
                    wg += src[p + 1] * aw
                    wb += src[p + 2] * aw
                    wa += aw
                    wsum += w
            dp = (dy * dst_w + dx) * 4
            out_a = int(round(wa / wsum)) if wsum > 0.0 else 0
            if wa > 0.0:
                dst[dp] = min(255, int(round(wr / wa)))
                dst[dp + 1] = min(255, int(round(wg / wa)))
                dst[dp + 2] = min(255, int(round(wb / wa)))
            dst[dp + 3] = min(255, out_a)
    return dst


def encode_png(w: int, h: int, rgba: bytearray) -> bytes:
    def chunk(ctype: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + ctype + body + struct.pack(">I", zlib.crc32(ctype + body) & 0xFFFFFFFF)

    stride = w * 4
    scanlines = bytearray((stride + 1) * h)
    for y in range(h):
        in_off = y * stride
        out_off = y * (stride + 1)
        scanlines[out_off] = 0
        scanlines[out_off + 1 : out_off + 1 + stride] = rgba[in_off : in_off + stride]
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(scanlines), level=9)
    return PNG_SIG + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def write_if_changed(path: Path, content: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and path.read_bytes() == content:
        return
    path.write_bytes(content)


def build_ico(frames: list[tuple[int, bytes]]) -> bytes:
    header = struct.pack("<HHH", 0, 1, len(frames))
    offset = 6 + 16 * len(frames)
    entries = bytearray()
    payload = bytearray()
    for size, png_bytes in frames:
        dim = 0 if size >= 256 else size
        entries.extend(struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(png_bytes), offset))
        payload.extend(png_bytes)
        offset += len(png_bytes)
    return header + bytes(entries) + bytes(payload)


def build_icns(entries: list[tuple[bytes, bytes]]) -> bytes:
    body = bytearray()
    for tag, png_bytes in entries:
        body.extend(tag)
        body.extend(struct.pack(">I", 8 + len(png_bytes)))
        body.extend(png_bytes)
    return b"icns" + struct.pack(">I", 8 + len(body)) + bytes(body)


def build_header(w: int, h: int, rgba: bytearray) -> bytes:
    lines = [
        "// Generated from assets/icon.png by cmake/gen_icons.py.",
        "#pragma once",
        "#include <stdint.h>",
        f"#define PREBURST_ICON_WIDTH {w}u",
        f"#define PREBURST_ICON_HEIGHT {h}u",
        "static const uint8_t preburst_icon_rgba[] = {",
    ]
    for i in range(0, len(rgba), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in rgba[i : i + 16])
        lines.append(f"    {chunk},")
    lines.append("};")
    return ("\n".join(lines) + "\n").encode("utf-8")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--app-id", default="io.github.zeroz41.reburst")
    args = parser.parse_args()

    src_w, src_h, src_rgba = read_rgba_png(args.input)
    sizes = [1024, 512, 256, 128, 48, 32, 16]
    scaled: dict[int, bytearray] = {}
    pngs: dict[int, bytes] = {}
    # Step down sequentially from largest power-of-2 size for speed and clean anti-aliasing.
    cur_w, cur_h, cur_rgba = src_w, src_h, src_rgba
    for s in sizes:
        rgba = resize_area(cur_w, cur_h, cur_rgba, s, s)
        scaled[s] = rgba
        pngs[s] = encode_png(s, s, rgba)
        if s in (1024, 512, 256, 128):
            cur_w, cur_h, cur_rgba = s, s, rgba

    write_if_changed(args.out_dir / "preburst_icon.h", build_header(128, 128, scaled[128]))
    write_if_changed(
        args.out_dir / "preburst.ico",
        build_ico([(16, pngs[16]), (32, pngs[32]), (48, pngs[48]), (256, pngs[256])]),
    )
    write_if_changed(
        args.out_dir / "preburst.rc",
        b'// Generated by cmake/gen_icons.py\n1 ICON "preburst.ico"\n',
    )
    write_if_changed(
        args.out_dir / "preburst.icns",
        build_icns([(b"ic07", pngs[128]), (b"ic08", pngs[256]), (b"ic09", pngs[512]), (b"ic10", pngs[1024])]),
    )
    for s in (16, 32, 48, 128, 256, 512):
        icon_path = args.out_dir / "icons" / "hicolor" / f"{s}x{s}" / "apps" / f"{args.app_id}.png"
        write_if_changed(icon_path, pngs[s])


if __name__ == "__main__":
    main()
