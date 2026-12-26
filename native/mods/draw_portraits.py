"""Portraits of the man and the woman of Xtreme Legends' own officer editor, drawn from their models.

Empires has a portrait for each of its six figures; for these two there is only an outline in either game. So their own models are taken from the player's disc, as they stand there: the body,
one of three heads, one of three chests, in one of six colours. A camera in front of the face draws them the way the portraits of Empires look: 64 x 80 dots, turned a little, the light from the
left. Nothing but Python's own library is needed; all 108 take some ten seconds.

A model ("PS2 "): joints (the parent of each, how it is turned, where it sits), then groups of triangles as the vector unit gets them: corners with a place in the texture, and for each bone they
hang on the normal and the place, both times its share. A texture ("tm3 "): width, height, the numbers of the dots, six palettes of 256 colours."""
import math
import struct

WIDE, HIGH, FINE = 64, 80, 3  # FINE x FINE samples for a dot
HEADS = CHESTS = 3
COLOURS = 6
BODY, SKIN, PARTS = 1382, 1383, 1944  # the files of the man; those of the woman are 3 and 24 further on
HEAD_JOINT, UPPER_ARMS = 68, ((12, -1.2), (13, 1.2))  # the models stand with their arms stretched out: here they hang
DISTANCE = 230.0


def mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def turn(axis, angle):
    m = [[float(i == j) for j in range(4)] for i in range(4)]
    a, b = ((1, 2), (2, 0), (0, 1))[axis]
    c, s = math.cos(angle), math.sin(angle)
    m[a][a], m[a][b], m[b][a], m[b][b] = c, s, -s, c
    return m


def joints(data):
    """The place of every joint in the world."""
    count = struct.unpack_from('<H', data, 0x10)[0]
    if data[:4] != b'PS2 ' or not 60 < count < 200:
        raise ValueError('no model')
    parents = struct.unpack_from('<%di' % count, data, 0x14)
    turned = dict(UPPER_ARMS)
    done = {}

    def world(i):
        if i not in done:
            v = struct.unpack_from('<9f', data, 0x14 + 8 * count + 36 * i)
            m = mul(mul(turn(0, v[0]), turn(1, v[1])), turn(2, v[2] + turned.get(i, 0.0)))
            m[3][:3] = v[6:9]
            done[i] = mul(m, world(parents[i])) if parents[i] >= 0 else m
        return done[i]

    return [world(i) for i in range(count)]


def triangles(data, places):
    """Every triangle: three times (place, normal, s, t)."""
    out = []
    at = struct.unpack_from('<I', data, 8)[0]
    groups = struct.unpack_from('<I', data, at)[0]
    at += 16
    for _ in range(groups):
        if at + 16 > len(data):
            break
        end = at + struct.unpack_from('<I', data, at + 8)[0] * 16
        p = at + 16
        at = end
        while p + 4 <= end:
            code = struct.unpack_from('<I', data, p)[0]
            if code == 0:
                p += 4
                continue
            if code >> 24 != 0x6C:
                break
            q = p + 4
            p = q + 16 * ((code >> 16 & 255) or 256)
            count, kind = struct.unpack_from('<2I', data, q + 48)
            q += 64
            row = []
            for _ in range(count & 0x7FFF):
                s, t, no_end, bones = struct.unpack_from('<2f2I', data, q)
                q += 16
                place, normal = [0.0] * 3, [0.0] * 3
                for _ in range(bones):
                    nx, ny, nz, bone, x, y, z, w = struct.unpack_from('<3fI4f', data, q)
                    q += 32
                    m = places[bone // 4]
                    for k in range(3):
                        place[k] += x * m[0][k] + y * m[1][k] + z * m[2][k] + w * m[3][k]
                        normal[k] += nx * m[0][k] + ny * m[1][k] + nz * m[2][k]
                row.append((place, normal, s, t, not no_end & 0x8000))
            if kind >> 15 & 7 == 4:
                out += [(row[i - 1], row[i - 2], row[i]) if i % 2 else (row[i - 2], row[i - 1], row[i]) for i in range(2, len(row)) if row[i][4]]
            else:
                out += [tuple(row[i - 2:i + 1]) for i in range(2, len(row), 3)]
            while p + 4 <= end and data[p:p + 4] == b'\0\0\0\0':
                p += 4
            p += 4  # MSCAL
    return out


class Camera:
    def __init__(self, height, size, turned=0.24, tilted=-0.03, light=(-0.5, -0.4, -0.85), least=0.46):
        self.height, self.near = height, HIGH * FINE / size * DISTANCE
        self.turn, self.tilt = (math.cos(turned), math.sin(turned)), (math.cos(tilted), math.sin(tilted))
        length = math.sqrt(sum(v * v for v in light))
        self.light, self.least = [v / length for v in light], least

    def seen(self, x, y, z):
        c, s = self.turn
        x, z = x * c + z * s, z * c - x * s
        c, s = self.tilt
        return x, y * c - z * s, y * s + z * c

    def draw(self, shapes, wide, high):
        """What is seen of them: for each sample nothing, or (depth, column, row, brightness) in a texture of that size."""
        W, H = WIDE * FINE, HIGH * FINE
        samples = [None] * (W * H)
        floor, ceil = math.floor, math.ceil
        for shape in shapes:
            p = []
            for place, normal, s, t, _ in shape:
                x, y, z = self.seen(place[0], place[1] - self.height, place[2])
                k = 1.0 / (z + DISTANCE)
                n = self.seen(*normal)
                p.append((W / 2 + x * self.near * k, H / 2 + y * self.near * k, k, s * k, t * k, n))
            (ax, ay, ak, as_, at, an), (bx, by, bk, bs, bt, bn), (cx, cy, ck, cs, ct, cn) = p
            d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
            left, right = max(0, floor(min(ax, bx, cx) - 0.5)), min(W - 1, ceil(max(ax, bx, cx) - 0.5))
            top, low = max(0, floor(min(ay, by, cy) - 0.5)), min(H - 1, ceil(max(ay, by, cy) - 0.5))
            if abs(d) < 1e-9 or left > right or top > low:
                continue
            a_x, a_y, b_x, b_y = (by - cy) / d, (cx - bx) / d, (cy - ay) / d, (ax - cx) / d
            for y in range(top, low + 1):
                fy = y + 0.5 - cy
                line = y * W
                for x in range(left, right + 1):
                    fx = x + 0.5 - cx
                    a = a_x * fx + a_y * fy
                    if a < -1e-4:
                        continue
                    b = b_x * fx + b_y * fy
                    c = 1.0 - a - b
                    if b < -1e-4 or c < -1e-4:
                        continue
                    k = a * ak + b * bk + c * ck  # one through the depth
                    there = samples[line + x]
                    if there and there[0] >= k:
                        continue
                    nx, ny, nz = (a * an[i] + b * bn[i] + c * cn[i] for i in (0, 1, 2))
                    length = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
                    facing = (nx * self.light[0] + ny * self.light[1] + nz * self.light[2]) / length
                    samples[line + x] = (k, (a * as_ + b * bs + c * cs) / k * wide - 0.5, (a * at + b * bt + c * ct) / k * high - 0.5,
                                         self.least + (1.0 - self.least) * max(0.0, facing))
        return samples


class Texture:
    def __init__(self, data):
        if data[:4] != b'tm3 ':
            raise ValueError('no texture')
        self.wide, self.high = struct.unpack_from('<2I', data, 4)
        self.dots = data[0xA0:0xA0 + self.wide * self.high]
        first = 0xA0 + self.wide * self.high + 0x70
        order = [(i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1 for i in range(256)]
        self.palettes = []
        for n in range(COLOURS):
            p = data[first + n * 0x470:][:1024]
            self.palettes.append([p[i * 4:i * 4 + 4] for i in order])

    def shade(self, samples, colour):
        """The samples' colours, packed so that several can be added: red, green, blue (21 bits each) and how many there are."""
        palette, dots, wide, right, low = self.palettes[colour], self.dots, self.wide, self.wide - 1, self.high - 1
        out = [0] * len(samples)
        for i, sample in enumerate(samples):
            if not sample:
                continue
            _, u, v, light = sample
            x, y = math.floor(u), math.floor(v)
            fx, fy = u - x, v - y
            x0, x1, y0, y1 = min(max(x, 0), right), min(max(x + 1, 0), right), min(max(y, 0), low) * wide, min(max(y + 1, 0), low) * wide
            a, b, c, d = palette[dots[y0 + x0]], palette[dots[y0 + x1]], palette[dots[y1 + x0]], palette[dots[y1 + x1]]
            wa, wb, wc, wd = (1 - fx) * (1 - fy) * light, fx * (1 - fy) * light, (1 - fx) * fy * light, fx * fy * light
            out[i] = (int(a[0] * wa + b[0] * wb + c[0] * wc + d[0] * wd) | int(a[1] * wa + b[1] * wb + c[1] * wc + d[1] * wd) << 21 |
                      int(a[2] * wa + b[2] * wb + c[2] * wc + d[2] * wd) << 42 | 1 << 63)
        return out


def fewer(colours, most):
    """At most so many colours (red, green, blue, alpha) for these, each with how often it is there: what each of them becomes."""
    boxes = [list(colours.items())]

    def spread(box):
        best = max(((max(c[0][k] for c in box) - min(c[0][k] for c in box)) * (1.0, 1.3, 0.8, 1.0)[k], k) for k in range(4))
        return best[0] * sum(n for _, n in box) ** 0.4, best[1]

    sizes = [spread(boxes[0])]
    while len(boxes) < most:
        i = max(range(len(boxes)), key=lambda j: sizes[j][0])
        if sizes[i][0] <= 0:
            break
        box = sorted(boxes[i], key=lambda c: c[0][sizes[i][1]])
        half, so_far, cut = sum(n for _, n in box) / 2, 0, 1
        for cut in range(1, len(box)):
            so_far += box[cut - 1][1]
            if so_far >= half:
                break
        boxes[i], new = box[:cut], box[cut:]
        boxes.append(new)
        sizes[i] = spread(boxes[i])
        sizes.append(spread(new))
    table, becomes = [], {}
    for box in boxes:
        n = sum(c for _, c in box)
        for colour, _ in box:
            becomes[colour] = len(table)
        table.append(tuple((sum(colour[k] * c for colour, c in box) + n // 2) // n for k in range(4)))
    return table, becomes


def picture(sums):
    """256 colours in the order of video memory, and the number of every dot. The colours are times their alpha (0 to 128), as those of Empires."""
    each = FINE * FINE
    dots = []
    for s in sums:
        n = s >> 63
        dots.append(((s & 0x1FFFFF) // each, (s >> 21 & 0x1FFFFF) // each, (s >> 42 & 0x1FFFFF) // each, n * 128 // each) if n else None)
    count = {}
    for dot in dots:
        if dot:
            count[dot] = count.get(dot, 0) + 1
    table, becomes = fewer(count, 255)
    table = [(0, 0, 0, 0)] + table + [(0, 0, 0, 0)] * (255 - len(table))
    order = [(i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1 for i in range(256)]
    return b''.join(bytes(table[i]) for i in order), bytes(becomes[dot] + 1 if dot else 0 for dot in dots)


def portraits(file):
    """All of them: the man's, then the woman's, colour * 9 + head * 3 + chest in each. `file` reads one by the number the program has for it."""
    out = []
    for sex in (0, 1):
        body, skin = file(BODY + sex * 3), Texture(file(SKIN + sex * 3))
        places = joints(body)
        camera = Camera(places[HEAD_JOINT][3][1] + (1.0, 1.2)[sex], (33.0, 30.0)[sex])
        layers = [(camera.draw(triangles(body, places), skin.wide, skin.high), skin)]
        for part in range(6):  # heads, then chests
            texture = Texture(file(PARTS + 12 + sex * 24 + part))
            layers.append((camera.draw(triangles(file(PARTS + sex * 24 + part), places), texture.wide, texture.high), texture))
        shaded = [[texture.shade(samples, colour) for colour in range(COLOURS)] for samples, texture in layers]
        nearest = {}
        for head in range(HEADS):
            for chest in range(CHESTS):
                three = (0, 1 + head, 4 + chest)
                a, b, c = (layers[i][0] for i in three)
                front = []
                for i in range(len(a)):
                    best, who = 0.0, -1
                    for k, s in ((three[0], a[i]), (three[1], b[i]), (three[2], c[i])):
                        if s and s[0] > best:
                            best, who = s[0], k
                    if who >= 0:
                        front.append((i, who, i // (WIDE * FINE) // FINE * WIDE + i % (WIDE * FINE) // FINE))
                nearest[head, chest] = front
        for colour in range(COLOURS):
            for head in range(HEADS):
                for chest in range(CHESTS):
                    sums = [0] * (WIDE * HIGH)
                    for i, who, dot in nearest[head, chest]:
                        sums[dot] += shaded[who][colour][i]
                    out.append(picture(sums))
    return out
