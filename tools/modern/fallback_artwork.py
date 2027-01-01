# SPDX-License-Identifier: MIT
"""Original, deterministic Windows artwork for builds without game files."""
import struct

from import_artwork import CURSOR, ICON, GROUP_CURSOR, GROUP_ICON


def bitmap(size, pixel):
    """Windows icon DIB, bottom-up BGRA followed by the 1-bit AND mask."""
    stride = ((size + 31) // 32) * 4
    pixels = bytearray()
    mask = bytearray(size * stride)
    for row in range(size):
        for x in range(size):
            color = pixel(x, size - 1 - row)
            if color is None:
                pixels.extend(bytes(4))
                mask[row * stride + x // 8] |= 0x80 >> (x % 8)
            else:
                red, green, blue = color
                pixels.extend((blue, green, red, 255))
    header = struct.pack('<IiiHHIIiiii', 40, size, 2 * size, 1, 32, 0,
                         len(pixels) + len(mask), 0, 0, 0, 0)
    return header + pixels + mask


def badge(size, expansion):
    # A bevelled red "2" or purple "Y", drawn from the same 16-unit grid.
    def pixel(x, y):
        u, v = 16 * (x + .5) / size, 16 * (y + .5) / size
        edge = min(u, v, 16 - u, 16 - v, min(u, 16 - u) + min(v, 16 - v) - 2)
        if edge < 0:
            return None
        if edge < 1:
            return (35, 28, 45)
        if expansion:
            ink = (3 <= v < 9 and abs(abs(u - 8) - (9 - v) * .62) < 1.45
                   or 8 <= v < 13 and 6.6 <= u < 9.4)
        else:
            ink = (4 <= u < 12 and (3 <= v < 5 or 7 <= v < 9 or 11 <= v < 13)
                   or 9.5 <= u < 12 and 5 <= v < 7 or 4 <= u < 6.5 and 9 <= v < 11)
        if ink:
            return (255, 249, 226)
        light = int(4 * (16 - v))
        return (86 + light, 23 + light, 134 + light) if expansion else (154 + light, 18 + light, 24)

    return bitmap(size, pixel)


def checkbox(state):
    def pixel(x, y):
        if not (1 <= x < 15 and 1 <= y < 15):
            return None
        if min(x, y, 15 - x, 15 - y) < 3:
            return (35, 40, 45)
        if state == 162:
            return (150, 150, 150)
        if state == 160 and 3 <= x <= 12 and abs(y - 10 + abs(x - 6)) <= 1:
            return (10, 80, 48)
        return (245, 245, 245)

    return bitmap(16, pixel)


def arrow(x, y):
    def inside(a, b):
        return (0 <= a <= b * .8 and b < 19 and (a <= 14 - b / 2 or b <= 14)
                or 12 <= b <= 21 and 0 <= a - b / 2 <= 3)

    if inside(x, y):
        if all(inside(x + dx, y + dy) for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1))):
            return (255, 255, 255)
        return (0, 0, 0)
    return None


def artwork(expansion):
    resources = {}

    def icons(ordinal, images):
        group = bytearray(struct.pack('<HHH', 0, 1, len(images)))
        for size, image in images:
            child = len(resources) + 1
            resources[ICON, child] = image
            group.extend(struct.pack('<BBBBHHIH', size % 256, size % 256, 0, 0, 1, 32,
                                     len(image), child))
        resources[GROUP_ICON, ordinal] = bytes(group)

    icons(93, [(size, badge(size, expansion)) for size in (16, 24, 32, 48, 64, 128, 256)])
    for state in (160, 161, 162):
        icons(state, [(16, checkbox(state))])
    pointer = struct.pack('<HH', 0, 0) + bitmap(32, arrow)
    resources[CURSOR, 1] = pointer
    resources[GROUP_CURSOR, 104] = struct.pack('<7HIH', 0, 2, 1, 32, 64, 1, 32, len(pointer), 1)
    return resources
