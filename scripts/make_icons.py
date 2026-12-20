#!/usr/bin/env python3
"""Generates resources/keytomouse.ico and resources/keytomouse_off.ico.

Pure Python (standard library only). The icon is a dark tile with a neon-green
mouse wearing a ninja mask (eye slits, headband tails). The "off" variant is grey.
Run:  python scripts/make_icons.py
"""
import math
import os
import struct
import zlib

SIZES = [16, 20, 24, 32, 40, 48, 64, 256]
SUPERSAMPLE = 4


def rounded_rect_sdf(px, py, cx, cy, hw, hh, r):
    qx = abs(px - cx) - (hw - r)
    qy = abs(py - cy) - (hh - r)
    ox, oy = max(qx, 0.0), max(qy, 0.0)
    return math.hypot(ox, oy) + min(max(qx, qy), 0.0) - r


def seg_dist(px, py, ax, ay, bx, by):
    """Distance from point to segment."""
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


def sample(u, v, pal):
    """Colour at (u, v) in 0..1 icon space, or None for transparent."""
    tile = rounded_rect_sdf(u, v, 0.5, 0.5, 0.47, 0.47, 0.18)
    if tile > 0:
        return None
    color = pal["tile"]
    if tile > -0.03:
        color = pal["ring"]  # neon edge
    # Headband tails fluttering to the right of the mask.
    if seg_dist(u, v, 0.66, 0.50, 0.90, 0.40) < 0.035 or seg_dist(u, v, 0.66, 0.53, 0.88, 0.66) < 0.033:
        color = pal["tail"]
    body = rounded_rect_sdf(u, v, 0.47, 0.54, 0.21, 0.32, 0.20)
    if body <= 0:
        color = pal["body"]
        if v < 0.40 and abs(u - 0.47) < 0.016:
            color = pal["tile"]  # button split
        if rounded_rect_sdf(u, v, 0.47, 0.31, 0.04, 0.065, 0.04) <= 0:
            color = pal["wheel"]
        # Ninja mask across the body with two glowing eye slits.
        if 0.45 < v < 0.60:
            color = pal["band"]
            for ex in (0.385, 0.555):
                if rounded_rect_sdf(u, v, ex, 0.525, 0.05, 0.022, 0.022) <= 0:
                    color = pal["eyes"]
    return color


def render(size, pal):
    """Returns a size*size list of (r, g, b, a) tuples."""
    s = SUPERSAMPLE
    n = size * s
    pixels = []
    for y in range(size):
        for x in range(size):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(s):
                for sx in range(s):
                    color = sample((x * s + sx + 0.5) / n, (y * s + sy + 0.5) / n, pal)
                    if color is not None:
                        acc[0] += color[0]
                        acc[1] += color[1]
                        acc[2] += color[2]
                        acc[3] += 1.0
            cover = acc[3] / (s * s)
            if acc[3] > 0:
                r, g, b = (acc[i] / acc[3] for i in range(3))
            else:
                r = g = b = 0
            pixels.append((int(r + 0.5), int(g + 0.5), int(b + 0.5), int(cover * 255 + 0.5)))
    return pixels


def bmp_entry(size, pixels):
    """32-bit BMP (DIB) icon image: header + BGRA bottom-up + AND mask."""
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    rows = []
    for y in range(size - 1, -1, -1):
        row = bytearray()
        for x in range(size):
            r, g, b, a = pixels[y * size + x]
            row += bytes((b, g, r, a))
        rows.append(bytes(row))
    mask_row_bytes = ((size + 31) // 32) * 4
    mask = bytes(mask_row_bytes * size)  # all zero: alpha channel decides
    return header + b"".join(rows) + mask


def png_entry(size, pixels):
    raw = bytearray()
    for y in range(size):
        raw.append(0)
        for x in range(size):
            raw += bytes(pixels[y * size + x])

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")


def write_ico(path, pal):
    images = []
    for size in SIZES:
        px = render(size, pal)
        images.append((size, png_entry(size, px) if size >= 256 else bmp_entry(size, px)))
    out = bytearray(struct.pack("<HHH", 0, 1, len(images)))
    offset = 6 + 16 * len(images)
    for size, data in images:
        dim = 0 if size >= 256 else size
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, data in images:
        out += data
    with open(path, "wb") as f:
        f.write(out)
    print("wrote", path, len(out), "bytes")


ARMED = {"tile": (8, 12, 10), "ring": (0, 200, 110), "body": (0, 255, 136),
         "wheel": (8, 12, 10), "band": (10, 16, 13), "eyes": (230, 255, 240), "tail": (255, 45, 85)}
DISARMED = {"tile": (14, 14, 14), "ring": (90, 90, 90), "body": (150, 150, 150),
            "wheel": (14, 14, 14), "band": (30, 30, 30), "eyes": (190, 190, 190), "tail": (110, 110, 110)}


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    res = os.path.join(here, "..", "resources")
    write_ico(os.path.join(res, "keytomouse.ico"), ARMED)
    write_ico(os.path.join(res, "keytomouse_off.ico"), DISARMED)


if __name__ == "__main__":
    main()
