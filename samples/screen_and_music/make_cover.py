#!/usr/bin/env python3
"""Makes data/ui/images/cover.png, the picture on the screen of the sample.

    python3 make_cover.py data/ui/images/cover.png

It needs no other package. The same code gives the same pixels.
"""

import math
import random
import struct
import sys
import zlib

SIZE = 512
HORIZON = 330
SAMPLES = (0.25, 0.75)


def mix(first, second, part):
    return tuple(a + (b - a) * part for a, b in zip(first, second))


def make_buildings():
    """Gives (left, right, top, windows) for each building on the horizon."""
    numbers = random.Random(8)
    buildings = []
    left = 0
    while left < SIZE:
        width = numbers.randrange(24, 52, 4)
        height = numbers.randrange(24, 96)
        # The city is low in the middle, so that the sun shows.
        middle = abs(left + width / 2 - SIZE / 2) / (SIZE / 2)
        top = HORIZON - height * (0.25 + middle)
        windows = {
            (column, row)
            for column in range(width // 8)
            for row in range(16)
            if numbers.random() < 0.35
        }
        buildings.append((left, left + width, top, windows))
        left += width
    return buildings


def make_stars():
    numbers = random.Random(3)
    return [
        (numbers.uniform(0, SIZE), numbers.uniform(0, 190), numbers.uniform(0.7, 1.6))
        for _ in range(70)
    ]


def sky(x, y, stars):
    color = mix((18, 10, 48), (92, 22, 110), min(y / 220, 1))
    if y > 220:
        color = mix(color, (255, 92, 138), ((y - 220) / (HORIZON - 220)) ** 1.5)
    # The sun, with gaps that become larger to the bottom.
    distance = math.hypot(x - SIZE / 2, y - 236)
    if distance < 118:
        gap = (y - 210) / 14
        if gap < 0 or gap % 1 > 0.12 + 0.07 * gap:
            return mix((255, 224, 102), (255, 62, 142), min(max((y - 118) / 212, 0), 1))
    color = mix(color, (255, 120, 170), 0.55 * math.exp(-max(distance - 118, 0) / 26))
    for star_x, star_y, radius in stars:
        if abs(x - star_x) < 2 and math.hypot(x - star_x, y - star_y) < radius:
            return (255, 240, 255)
    return color


def city(x, y, buildings):
    """Gives the color of the building at a point, or None."""
    for left, right, top, windows in buildings:
        if left <= x < right:
            if y < top:
                return None
            column, across = divmod(x - left, 8)
            row, down = divmod(y - top - 6, 9)
            is_window = 2.5 < across < 5.5 and 0 <= down < 4 and (int(column), int(row)) in windows
            return (70, 240, 226) if is_window else (20, 10, 44)
    return None


def ground(x, y):
    """The road and the grid, as seen from a car."""
    depth = 40 / (y - HORIZON + 1.5)
    across = (x - SIZE / 2) * depth / 40
    near = min((y - HORIZON) / 120, 1)
    color = mix((58, 14, 82), (16, 8, 38), near)
    if abs(across) < 1.0:
        color = mix((40, 14, 62), (12, 8, 26), near)
        if abs(across) > 0.93:
            return (255, 79, 163)
        if abs(across) < 0.035 and (depth * 6) % 1 < 0.55:
            return (255, 210, 63)
        return color
    lines = max(
        1 - abs((across + 0.5) % 1 - 0.5) * 34 / max(depth, 0.3),
        1 - abs((depth * 5) % 1 - 0.5) * 9 / max(depth * 2, 0.4),
        0,
    )
    return mix(color, (47, 243, 224), 0.75 * min(lines, 1))


def pixel(x, y, buildings, stars):
    total = [0.0, 0.0, 0.0]
    for down in SAMPLES:
        for right in SAMPLES:
            point_x = x + right
            point_y = y + down
            if point_y >= HORIZON:
                color = ground(point_x, point_y)
            else:
                color = city(point_x, point_y, buildings) or sky(point_x, point_y, stars)
            for index, value in enumerate(color):
                total[index] += value
    return bytes(min(round(value / len(SAMPLES) ** 2), 255) for value in total)


def chunk(name, data):
    checksum = zlib.crc32(name + data)
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", checksum)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    buildings = make_buildings()
    stars = make_stars()
    rows = []
    above = bytes(SIZE * 3)
    for y in range(SIZE):
        row = b"".join(pixel(x, y, buildings, stars) for x in range(SIZE))
        # PNG filter 2: the difference to the row above, which packs better.
        rows.append(b"\x02" + bytes((a - b) & 255 for a, b in zip(row, above)))
        above = row
    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0)
    with open(sys.argv[1], "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n")
        file.write(chunk(b"IHDR", header))
        file.write(chunk(b"IDAT", zlib.compress(b"".join(rows), 9)))
        file.write(chunk(b"IEND", b""))


if __name__ == "__main__":
    main()
