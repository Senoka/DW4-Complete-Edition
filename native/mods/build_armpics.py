#!/usr/bin/env python3
"""Pictures of the bow, the crossbow and the bomb of the soldiers, for the page on which the squads of the bodyguard force are equipped.

Usage: python -I build_armpics.py <Xtreme Legends .iso> <LINKDATA.IDX> <SLUS_208.12> <output armpics.bin> [folder for preview .ppm files]

The game has a picture of 144 x 96 dots for every weapon of an officer (file 6 of the archive, 47 kinds with five each), but none of these three. They are drawn here from the
model the player's own disc has of each, on the background the pictures of the plain weapons have in common: the darker quarter of all of them, dot by dot (the weapon itself is brighter).

The file: 'DW4P', version, how many, bytes of each; then the pictures as the game has them (TIM2), 16,384 bytes each.
"""
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import linkdata_start

MAGIC, VERSION, SECTOR, EACH = 0x50345744, 1, 2048, 0x4000
MODEL_FILES, ALL_WEAPONS, PICTURES, KINDS, WIDE, HIGH = 0x319410, 2323, 6, 47, 144, 96
# model, turned about x, y and z in degrees (x to the right, y down, z away), how much of the picture it fills
SHOWN = [(164, (90, 0, -33), .86), (165, (62, 0, -28), .80), (204, (0, 25, 24), .74)]
FINE = 3  # so many dots across for one of the picture


def word(d, at):
    return struct.unpack_from('<I', d, at)[0]


def tim2(d):
    """(dots as numbers, colours in their order, where the dots begin)"""
    head, = struct.unpack_from('<H', d, 28)
    colours, size = word(d, 20), word(d, 24)
    wide, high = struct.unpack_from('<HH', d, 36)
    at = 16 + head
    swapped = lambda k: (k & ~0x18) | (k & 8) << 1 | (k & 16) >> 1
    return wide, high, d[at:at + wide * high], [tuple(d[at + size + 4 * swapped(k):][:4]) for k in range(colours // 4)], at, size


def triangles(d):
    at = word(d, 8)
    groups, at = word(d, at), at + 16
    for _ in range(groups):
        end, q = at + word(d, at + 8) * 16, at + 16
        while q + 4 <= end and word(d, q) >> 24 == 0x6C:
            k, n = q + 4, word(d, q + 52) & 0x7FFF
            c = [(struct.unpack_from('<2f', d, k + 64 + 16 * i), struct.unpack_from('<3f', d, k + 64 + 16 * n + 32 * i + 16)) for i in range(n)]
            yield from (c[i:i + 3] for i in range(n - 2))
            q += ((word(d, q) >> 16 & 255) or 256) * 16 + 8
        at = end


def turned(p, turn):
    x, y, z = p
    a, b, c = (math.radians(v) for v in turn)
    y, z = y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a)
    x, z = x * math.cos(b) + z * math.sin(b), z * math.cos(b) - x * math.sin(b)
    return x * math.cos(c) - y * math.sin(c), x * math.sin(c) + y * math.cos(c), z


def drawn(model, turn, fills, texture):
    """Dots of the picture, FINE times as many each way: (red, green, blue) or None"""
    wide, high, dots, colours = texture
    w, h = WIDE * FINE, HIGH * FINE
    all_ = [([uv for uv, _ in t], [turned(p, turn) for _, p in t]) for t in triangles(model)]
    xs, ys = [p[0] for _, t in all_ for p in t], [p[1] for _, t in all_ for p in t]
    size = min(w * fills / (max(xs) - min(xs)), h * fills / (max(ys) - min(ys)))
    mx, my = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    out, deep = [None] * (w * h), [1e9] * (w * h)
    for uv, t in all_:
        (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = [((p[0] - mx) * size + w / 2, (p[1] - my) * size + h / 2, p[2]) for p in t]
        det = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(det) < 1e-6:
            continue
        a, b = [t[1][k] - t[0][k] for k in range(3)], [t[2][k] - t[0][k] for k in range(3)]
        n = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
        long = math.sqrt(sum(v * v for v in n)) or 1
        light = .62 + .75 * abs(n[0] * .3 + n[1] * .45 + n[2] * .84) / long
        for y in range(max(int(min(y0, y1, y2)), 0), min(int(max(y0, y1, y2)) + 2, h)):
            for x in range(max(int(min(x0, x1, x2)), 0), min(int(max(x0, x1, x2)) + 2, w)):
                u = ((y1 - y2) * (x + .5 - x2) + (x2 - x1) * (y + .5 - y2)) / det
                v = ((y2 - y0) * (x + .5 - x2) + (x0 - x2) * (y + .5 - y2)) / det
                if u < -.002 or v < -.002 or u + v > 1.002:
                    continue
                z, o = u * z0 + v * z1 + (1 - u - v) * z2, y * w + x
                if z >= deep[o]:
                    continue
                s, r = (u * uv[0][i] + v * uv[1][i] + (1 - u - v) * uv[2][i] for i in (0, 1))
                c = colours[dots[min(max(int(r * 1024), 0), high - 1) * wide + min(max(int(s * 256), 0), wide - 1)]]
                if c[3] >= 0x20:
                    deep[o], out[o] = z, tuple(min(int(k * light * 1.25), 255) for k in c[:3])
    return out


def fewer(dots, most):
    """The colours of a picture cut down to `most`: the box with the longest side is halved, again and again."""
    boxes = [sorted(set(dots))]
    while len(boxes) < most:
        side = lambda b: max(max(c[k] for c in b) - min(c[k] for c in b) for k in range(3)) if len(b) > 1 else -1
        i = max(range(len(boxes)), key=lambda i: side(boxes[i]))
        b = boxes[i]
        if len(b) < 2:
            break
        k = max(range(3), key=lambda k: max(c[k] for c in b) - min(c[k] for c in b))
        b.sort(key=lambda c: c[k])
        boxes[i:i + 1] = [b[:len(b) // 2], b[len(b) // 2:]]
    middle = [tuple(sum(c[k] for c in b) // len(b) for k in range(3)) for b in boxes]
    return middle, {c: i for i, b in enumerate(boxes) for c in b}


def main(iso, idx, elf, out, preview=None):
    disc, index, program = open(iso, 'rb'), open(idx, 'rb').read(), open(elf, 'rb').read()
    start = linkdata_start(disc)
    offset, address0 = struct.unpack_from('<II', program, struct.unpack_from('<I', program, 28)[0] + 4)

    def file(number):  # (the program counts from one behind the index's first line)
        sector, count, size = struct.unpack_from('<III', index, (number + 1) * 16)
        disc.seek((start + sector) * SECTOR)
        return disc.read(count * SECTOR)[:size]

    pictures, plain = file(PICTURES), []
    if len(pictures) != KINDS * 5 * EACH or pictures[:4] != b'TIM2':
        sys.exit('the pictures of the weapons are not where they are in Xtreme Legends (USA)')
    for kind in range(KINDS):
        wide, high, dots, colours, at, size = tim2(pictures[kind * 5 * EACH:][:EACH])
        assert (wide, high) == (WIDE, HIGH)
        plain.append([colours[d][:3] for d in dots])
    ground = [tuple(sorted(p[i][k] for p in plain)[KINDS // 4] for k in range(3)) for i in range(WIDE * HIGH)]
    texture, made = tim2(file(ALL_WEAPONS))[:4], []
    for number, turn, fills in SHOWN:
        model = file(struct.unpack_from('<H', program, MODEL_FILES + 2 * number - address0 + offset)[0])
        if word(model, 0) != 0x20325350:
            sys.exit('weapon %d is not where it is in Xtreme Legends (USA)' % number)
        fine, dots = drawn(model, turn, fills, texture), []
        for y in range(HIGH):
            for x in range(WIDE):
                here = [fine[(y * FINE + j) * WIDE * FINE + x * FINE + i] or ground[y * WIDE + x] for j in range(FINE) for i in range(FINE)]
                dots.append(tuple(sum(c[k] for c in here) // len(here) for k in range(3)))
        colours, which = fewer(dots, 256)
        d = bytearray(pictures[:EACH])
        _, _, _, _, at, size = tim2(d)
        d[at:at + WIDE * HIGH] = bytes(which[c] for c in dots)
        for k in range(256):
            c = colours[k] if k < len(colours) else (0, 0, 0)
            o = at + size + 4 * ((k & ~0x18) | (k & 8) << 1 | (k & 16) >> 1)
            d[o:o + 4] = bytes(c) + b'\x80'
        made.append(bytes(d))
        if preview:
            with open(os.path.join(preview, 'armpic_%d.ppm' % number), 'wb') as f:
                f.write(b'P6 %d %d 255\n' % (WIDE, HIGH) + b''.join(bytes(c) for c in dots))
    with open(out, 'wb') as f:
        f.write(struct.pack('<4I', MAGIC, VERSION, len(made), EACH) + b''.join(made))
    print('armpics: %d pictures' % len(made))


if __name__ == '__main__':
    if len(sys.argv) not in (5, 6):
        sys.exit(__doc__)
    main(*sys.argv[1:])
