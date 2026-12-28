"""Create the embedded Shine Cactus Windows icon using only Python stdlib."""

import math
import struct
from pathlib import Path


SIZE = 256
SCALE = 3
HIGH = SIZE * SCALE


def sd_segment(px, py, x1, y1, x2, y2):
    """Exact distance from point (px, py) to line segment (x1, y1)-(x2, y2)."""
    dx, dy = x2 - x1, y2 - y1
    length2 = dx * dx + dy * dy
    if length2 == 0:
        return math.hypot(px - x1, py - y1)
    t = max(0.0, min(1.0, ((px - x1) * dx + (py - y1) * dy) / length2))
    return math.hypot(px - (x1 + t * dx), py - (y1 + t * dy))


def point_in_poly(px, py, poly):
    """Ray-casting point-in-polygon check."""
    inside = False
    j = len(poly) - 1
    for i in range(len(poly)):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if ((yi > py) != (yj > py)) and (
            px < (xj - xi) * (py - yi) / (yj - yi) + xi
        ):
            inside = not inside
        j = i
    return inside


def pixel(x, y):
    bg = (0, 0, 0, 255)
    white = (255, 255, 255, 255)

    # Mirror around center x = 128 for exact left-right symmetry.
    mx = 128.0 + abs(x - 128.0)

    # 1. Right center stem (open-top split down the middle)
    #    Beveled top sloping down-right from (139, 44) to (151, 56),
    #    continuing straight down to flat bottom at y = 212.
    center_stem = [
        (139.0, 44.0),
        (151.0, 56.0),
        (151.0, 212.0),
        (139.0, 212.0),
    ]
    if point_in_poly(mx, y, center_stem):
        return white

    # 2. Inner/upper arm branch (sharp mitered bend leaving the stem)
    #    Connects from right side of center stem up-right, then straight up to angled tip.
    inner_arm = [
        (151.0, 146.0),
        (178.0, 130.0),
        (178.0, 102.0),
        (206.0, 86.0),
        (206.0, 100.0),
        (190.0, 109.0),
        (190.0, 137.0),
        (151.0, 160.0),
    ]
    if point_in_poly(mx, y, inner_arm):
        return white

    # 3. Outer/lower arm branch (leaves stem lower down, sweeps into rounded outer elbow)
    lower_diag = [
        (151.0, 168.0),
        (191.0, 145.0),
        (197.0, 155.0),
        (151.0, 182.0),
    ]
    if point_in_poly(mx, y, lower_diag):
        return white

    # 4. Vertical outer wall of the arm rising to the sharp top-right point
    outer_vert = [
        (194.0, 134.0),
        (194.0, 93.0),
        (206.0, 86.0),
        (206.0, 134.0),
    ]
    if point_in_poly(mx, y, outer_vert):
        return white

    # 5. Rounded outer elbow arc (connects lower diagonal smoothly into outer vertical wall)
    elbow_cx, elbow_cy = 180.0, 134.0
    if mx >= elbow_cx and y >= elbow_cy:
        dist = math.hypot(mx - elbow_cx, y - elbow_cy)
        if 14.0 <= dist <= 26.0:
            return white

    return bg


def main():
    rgba = bytearray(HIGH * HIGH * 4)
    for y in range(HIGH):
        py = (y + 0.5) / SCALE
        row_offset = y * HIGH * 4
        for x in range(HIGH):
            px = (x + 0.5) / SCALE
            rgba[row_offset + x * 4:row_offset + (x + 1) * 4] = bytes(pixel(px, py))

    # Box-filter the supersampled RGBA image for smooth anti-aliased edges.
    pixels = bytearray(SIZE * SIZE * 4)
    samples = SCALE * SCALE
    for y in range(SIZE):
        for x in range(SIZE):
            totals = [0, 0, 0, 0]
            for sy in range(SCALE):
                base = ((y * SCALE + sy) * HIGH + x * SCALE) * 4
                for sx in range(SCALE):
                    idx = base + sx * 4
                    totals[0] += rgba[idx]
                    totals[1] += rgba[idx + 1]
                    totals[2] += rgba[idx + 2]
                    totals[3] += rgba[idx + 3]
            offset = (y * SIZE + x) * 4
            pixels[offset:offset + 4] = bytes(v // samples for v in totals)

    # ICO embeds a 32-bit bottom-up DIB followed by an AND transparency mask.
    bgra = bytearray()
    for y in reversed(range(SIZE)):
        row = y * SIZE * 4
        for x in range(SIZE):
            i = row + x * 4
            bgra.extend((pixels[i + 2], pixels[i + 1], pixels[i], pixels[i + 3]))

    mask = bytes(((SIZE + 31) // 32) * 4 * SIZE)
    dib = (
        struct.pack(
            "<IIIHHIIIIII",
            40, SIZE, SIZE * 2, 1, 32, 0, len(bgra), 0, 0, 0, 0
        )
        + bgra
        + mask
    )
    directory = struct.pack("<HHH", 0, 1, 1)
    entry = struct.pack("<BBBBHHII", 0, 0, 0, 0, 1, 32, len(dib), 22)

    output = Path(__file__).with_name("shine_cactus_app.ico")
    output.write_bytes(directory + entry + dib)
    print(f"Created {output}")


if __name__ == "__main__":
    main()