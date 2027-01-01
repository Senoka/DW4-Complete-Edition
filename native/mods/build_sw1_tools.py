"""What build_sw1.py needs beside the characters themselves: the files on both discs, pictures (read, made smaller, brought to 256 colours), the picture and the models of a weapon,
a bank of cries, names in the narrow letters. Plain Python: the setup on a player's PC has nothing else. The discs are only read."""

import collections
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import discs  # noqa: E402
from build_menu import linkdata_start  # noqa: E402

SECTOR = 2048
word = lambda d, a: struct.unpack_from('<I', d, a)[0]
rows = lambda d, n=16: [bytes(d[i:i + n]) for i in range(0, len(d), n)]


class Samurai:
    """The disc of Samurai Warriors: Xtreme Legends (USA). Its main archive: eight bytes a file in the program at 0x338EF0, the first sector and how many."""
    INDEX, ARCHIVE, SOUNDS, BASE = 0x338EF0, 31712, 543784, 0x100000 - 0x800

    def __init__(self, path):
        self.disc = discs.opened(path)
        self.elf = discs.program_of(self.disc, 'SLUS_210.80')
        if not self.elf:
            raise SystemExit('this is not the disc of Samurai Warriors: Xtreme Legends (USA)')

    def mem(self, a, n):
        return self.elf[a - self.BASE:a - self.BASE + n]

    def at(self, sector, size):
        self.disc.seek(sector * SECTOR)
        return self.disc.read(size)

    def file(self, i):
        s, n = struct.unpack('<2I', self.mem(self.INDEX + 8 * i, 8))
        return self.at(self.ARCHIVE + s, n * SECTOR)

    def sounds(self, at, size):
        return self.at(self.SOUNDS + at // SECTOR, at % SECTOR + size)[at % SECTOR:]


class Legends:
    """The disc of Dynasty Warriors 4: Xtreme Legends; files by the number its program counts, one less than in the index."""

    def __init__(self, path, index, elf):
        self.path, self.index_path, self.elf_path = path, index, elf
        self.disc, self.index, self.elf = discs.opened(path), open(index, 'rb').read(), open(elf, 'rb').read()
        self.start = linkdata_start(self.disc)

    def file(self, n):
        a, c, z = struct.unpack_from('<III', self.index, (n + 1) * 16)
        self.disc.seek((self.start + a) * SECTOR)
        return self.disc.read(c * SECTOR)[:z]


# ---------------------------------------------------------------- motions and models

def parts(d):
    n = word(d, 0)
    sizes, o, out = struct.unpack_from('<%dI' % n, d, 4), (4 + 4 * n + 15) & ~15, []
    for z in sizes:
        out.append(d[o:o + z])
        o += z
    return out


def motion(m, joint):
    """A motion with other numbers for its joints."""
    if len(m) < 16:
        return m
    m, o = bytearray(m), 12
    while o + 4 <= len(m) and word(m, o):
        w = word(m, o)
        n, kind = w >> 16, w >> 12 & 15
        m[o] = joint[w & 0xFF]
        o += 4 + 4 * (n // 4 * 5 if kind == 0xA else n // 4)
    return bytes(m)


def often(values):
    v, n = collections.Counter(values).most_common(1)[0]
    return v, n / len(values)


def packets(d):
    """The strips of a model: for each of its corners where it is and on how many bones it hangs."""
    groups, p = word(d, 0), 16
    for _ in range(groups):
        end = p + word(d, p + 8) * 16
        q, p = p + 16, end
        while q + 4 <= end:
            code = word(d, q)
            if code == 0:
                q += 4
                continue
            if code >> 24 != 0x6C:
                break
            k = q + 4
            q = k + 16 * ((code >> 16 & 255) or 256)
            count, corners = word(d, k + 48) & 0x7FFF, []
            k += 64
            for _ in range(count):
                corners.append((k, word(d, k + 12)))
                k += 16 + 32 * corners[-1][1]
            yield corners
            while q + 4 <= end and d[q:q + 4] == b'\0\0\0\0':
                q += 4
            q += 4


# ---------------------------------------------------------------- the picture of a weapon
# One picture has all weapons there, 256 dots wide. What those of one level take of it is put into a picture of their own, with two dots of what was round each piece, because a picture is read
# a little beyond its edge
SIDE, EDGE, SHEET = 128, 2, 512
turned_over = lambda i: (i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1  # where a colour stands in video memory


def pieces(boxes):
    boxes, done = [list(b) for b in boxes], False
    room = lambda b: (b[2] - b[0] + 2 * EDGE) * (b[3] - b[1] + 2 * EDGE)
    while not done:
        done = True
        for i in range(len(boxes)):
            for j in range(i):
                a, b = boxes[i], boxes[j]
                n = [min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])]
                if room(n) <= room(a) + room(b):
                    boxes[j] = n
                    boxes.pop(i)
                    done = False
                    break
            if not done:
                break
    return boxes


def packed(sizes):
    """Where each of some rectangles goes in a square of SIDE: the lowest free place, one after the other, in the first order in which all of them fit."""
    for order in (lambda s: (-s[1], -s[0]), lambda s: (-s[0], -s[1]), lambda s: (-s[0] * s[1], -s[1]), lambda s: (-max(s), -min(s))):
        lines, places = [0] * SIDE, {}  # each line of dots as one number, a bit for each dot
        for i in sorted(range(len(sizes)), key=lambda i: order(sizes[i])):
            w, h = sizes[i]
            for y in range(SIDE - h + 1):
                taken = 0
                for line in lines[y:y + h]:
                    taken |= line
                x = next((x for x in range(SIDE - w + 1) if not taken >> x & (1 << w) - 1), None)
                if x is not None:
                    places[i] = (x, y)
                    for yy in range(y, y + h):
                        lines[yy] |= (1 << w) - 1 << x
                    break
            else:
                break
        if len(places) == len(sizes):
            return places
    return None


def shares(m, n):
    """n new dots out of m old ones: for each which old ones and how much of each."""
    out = []
    for i in range(n):
        a, b = i * m / n, (i + 1) * m / n
        out.append([(k, (min(b, k + 1) - max(a, k)) * n / m) for k in range(int(a), min(m, math.ceil(b))) if min(b, k + 1) > max(a, k)])
    return out


def smaller(dots, w, colours, box, size):
    """A piece of the picture made smaller: each new dot is the colour nearest to the middle of those it takes the place of."""
    pal = [(c[0], c[1], c[2], c[3] * 2) for c in (colours[turned_over(k) * 4:][:4] for k in range(256))]
    h, clamp = len(dots) // w, lambda v, most: min(max(v, 0), most)
    lines = [[pal[dots[clamp(y, h - 1) * w + clamp(x, w - 1)]] for x in range(box[0], box[2])] for y in range(box[1], box[3])]
    lines = [[tuple(sum(line[k][c] * v for k, v in s) for c in range(4)) for s in shares(box[2] - box[0], size[0])] for line in lines]
    near, out = {}, []
    for s in shares(box[3] - box[1], size[1]):
        line = bytearray()
        for x in range(size[0]):
            r, g, b, a = (sum(lines[k][x][c] * v for k, v in s) for c in range(4))
            key = round(r * 4), round(g * 4), round(b * 4), round(a * 4)
            if key not in near:
                near[key] = min(range(256), key=lambda i: (pal[i][0] - r) ** 2 + (pal[i][1] - g) ** 2 + (pal[i][2] - b) ** 2 + (pal[i][3] - a) ** 2)
            line.append(near[key])
        out.append(bytes(line))
    return out


def weapon(models, t, spot=None):
    """The models of one level (right, left), and the picture of both. t: the picture of all weapons; the file has 1,024 rows, but the game takes the first SHEET as the whole (0x156A60 sets
    the height), and only those are there when it draws. (1.27 counted all of them, so every weapon had the wrong piece of it on.) spot: a colour that a little square of the picture is to have, for a cord; then the
    middle of that square comes as well."""
    size, head, w = word(t, 0x18), struct.unpack_from('<H', t, 0x1C)[0], struct.unpack_from('<H', t, 0x24)[0]
    dots, colours = t[0x10 + head:][:w * SHEET], t[0x10 + head + size:][:1024]
    models = [bytearray(m) for m in models]
    strips = []
    for m in models:
        mesh = word(m, 8)
        for strip in packets(m[mesh:]):
            if strip:
                places = [mesh + k for k, _ in strip]
                strips.append((m, places, [(s * w, v * SHEET) for s, v in (struct.unpack_from('<2f', m, a) for a in places)]))
    box = lambda p: (int(min(x for x, _ in p)), int(min(y for _, y in p)), int(max(x for x, _ in p)) + 1, int(max(y for _, y in p)) + 1)
    takes = pieces(sorted({box(p) for _, _, p in strips}))
    sizes = [(b[2] - b[0] + 2 * EDGE, b[3] - b[1] + 2 * EDGE) for b in takes]
    extra = [(4, 4)] if spot else []
    goes, out, full, shrink = packed(sizes + extra), bytearray(SIDE * SIDE), sizes, 1.0
    while goes is None:  # blades are up to 226 long: those are pressed together, and if it has to be all of them
        sizes = [(max(4, round(x * shrink)), max(4, round(min(y, SIDE) * shrink))) for x, y in full]
        goes, shrink = packed(sizes + extra), shrink * 0.94
    for k, b in enumerate(takes):
        if sizes[k] != full[k]:
            for line, piece in enumerate(smaller(dots, w, colours, (b[0] - EDGE, b[1] - EDGE, b[2] + EDGE, b[3] + EDGE), sizes[k])):
                at = (goes[k][1] + line) * SIDE + goes[k][0]
                out[at:at + sizes[k][0]] = piece
            continue
        for line in range(sizes[k][1]):
            for i in range(sizes[k][0]):
                x, y = min(max(b[0] - EDGE + i, 0), w - 1), min(max(b[1] - EDGE + line, 0), len(dots) // w - 1)
                out[(goes[k][1] + line) * SIDE + goes[k][0] + i] = dots[y * w + x]
    for m, places, p in strips:
        n = box(p)
        k = next(k for k, b in enumerate(takes) if b[0] <= n[0] and b[1] <= n[1] and b[2] >= n[2] and b[3] >= n[3])
        for a, (x, y) in zip(places, p):
            fx, fy = sizes[k][0] / full[k][0], sizes[k][1] / full[k][1]
            struct.pack_into('<2f', m, a, ((x - takes[k][0] + EDGE) * fx + goes[k][0]) / SIDE, ((y - takes[k][1] + EDGE) * fy + goes[k][1]) / SIDE)
    h = bytearray(t[:0x10 + head])
    struct.pack_into('<IIIHH', h, 0x10, head + len(out) + 1024, 1024, len(out), head, 256)
    struct.pack_into('<2H', h, 0x24, SIDE, SIDE)
    if spot:
        free, (x, y), colours = next(i for i in range(255, -1, -1) if i not in out), goes[len(sizes)], bytearray(colours)
        for line in range(4):
            at = (y + line) * SIDE + x
            out[at:at + 4] = bytes([free]) * 4
        colours[turned_over(free) * 4:][:4]
        colours[turned_over(free) * 4:turned_over(free) * 4 + 4] = bytes([*spot, 0x80])
        return [bytes(m) for m in models], bytes(h) + bytes(out) + bytes(colours), ((x + 2) / SIDE, (y + 2) / SIDE)
    return [bytes(m) for m in models], bytes(h) + bytes(out) + colours


# ---------------------------------------------------------------- a bank of sounds

def cries(d, sounds, order, own=()):
    """d, sounds: a bank and its recordings. order: which of its cries stand where. own: more sounds, programs 1, 2, ...: (program, for each of its splits: sample row, end of the Vagi row,
    recording)."""
    chunks, p = {}, 0
    while d[p:p + 4] == b'IECS':
        chunks[d[p + 4:p + 8][::-1]] = d[p:p + word(d, p + 8)]
        p += word(d, p + 8)
    place = lambda c, i: word(c, 16 + 4 * i)

    def chunk(name, rows_):  # a table of places, then the rows
        inside, places = b'', []
        for r in rows_:
            places.append(16 + 4 * len(rows_) + len(inside))
            inside += r
        c = struct.pack('<%dI' % (len(rows_) + 1), len(rows_) - 1, *places) + inside
        c += b'\0' * (-(12 + len(c)) % 16)
        return b'IECS' + name[::-1] + struct.pack('<I', 12 + len(c)) + c

    prog, smpl, sset = chunks[b'Prog'], chunks[b'Smpl'], chunks[b'Sset']
    samples, sets, splits = [], [], []
    for k, cry in enumerate(order):
        if not prog[place(prog, cry) + 4]:  # nothing in it: the one before it in the bank
            cry -= 1
        split = bytearray(prog[place(prog, cry) + word(prog, place(prog, cry)):][:20])
        which, = struct.unpack_from('<H', sset, place(sset, split[0]) + 4)
        one = bytearray(smpl[place(smpl, which):][:42])
        one[0x0B], one[0x29] = 0x3C + k, 0x3F  # the note on which it sounds as it is (0x0C is the fine tuning); the last as XL's have it
        samples.append(bytes(one)), sets.append(b'\x00\x01\x7f\x01' + struct.pack('<H', k))
        split[0], split[2], split[4], split[5] = k, 0x3C + k, 0x3C + k, k
        splits.append(bytes(split))
    vagi, more = chunks[b'Vagi'], []
    for one_program, parts_ in own:
        one_program = bytearray(one_program)
        for i, (one, end, data) in enumerate(parts_):
            old = [vagi[place(vagi, j):][:8] for j in range(word(vagi, 12) + 1)]
            vagi, sounds = chunk(b'Vagi', old + [struct.pack('<I', len(sounds)) + end]), sounds + data
            struct.pack_into('<H', one_program, 36 + 20 * i, len(sets))
            samples.append(struct.pack('<H', len(old)) + one[2:]), sets.append(b'\x00\x01\x7f\x01' + struct.pack('<H', len(samples) - 1))
        more.append(bytes(one_program))
    program = bytearray(prog[place(prog, 0):][:36])
    program[4], program[6] = len(splits), 0x6E
    new = {b'Vagi': vagi, b'Smpl': chunk(b'Smpl', samples), b'Sset': chunk(b'Sset', sets), b'Prog': chunk(b'Prog', [bytes(program) + b''.join(splits)] + more)}
    where, out = {}, chunks[b'Vers'] + chunks[b'Head']
    for name in (b'Vagi', b'Smpl', b'Sset', b'Prog'):
        where[name] = len(out)
        out += new[name]
    head = bytearray(chunks[b'Head'])
    struct.pack_into('<6I', head, 12, len(out), len(sounds), where[b'Prog'], where[b'Sset'], where[b'Smpl'], where[b'Vagi'])
    return chunks[b'Vers'] + bytes(head) + out[len(chunks[b'Vers']) + len(head):], sounds


# ---------------------------------------------------------------- pictures

def pictures_in(d):
    """Every TIM2 picture in a file: where its head is, how wide and high, which kind, how large head, dots and colours are."""
    out, p = [], d.find(b'TIM2')
    while p >= 0:
        q = p + (0x80 if d[p + 5] else 0x10)
        for _ in range(min(struct.unpack_from('<H', d, p + 6)[0], 512)):
            if q + 48 > len(d):
                break
            total, colours, dots, head, _ = struct.unpack_from('<IIIHH', d, q)
            _, _, ct, kind = d[q + 16:q + 20]
            w, h = struct.unpack_from('<HH', d, q + 20)
            if not total or w > 1024 or h > 1024:
                break
            out.append((q, w, h, kind, head, dots, colours, ct))
            q += total
        p = d.find(b'TIM2', max(q, p + 16))
    return out


class Image:
    """w x h dots of four bytes: red, green, blue, and how thick (0 to 255)."""

    def __init__(self, w, h, dots=None):
        self.w, self.h, self.dots = w, h, bytearray(4 * w * h) if dots is None else dots

    @staticmethod
    def read(d, p):
        q, w, h, kind, head, size, colours, ct = p
        px, pal, n = d[q + head:q + head + size], d[q + head + size:q + head + size + colours], 256 if kind == 5 else 16
        assert kind in (4, 5) and ct & 0x3F in (1, 3)
        c = []
        for i in range(n):
            k = turned_over(i) if n == 256 and not ct & 0x80 else i
            if ct & 0x3F == 3:
                c.append(bytes(pal[k * 4:k * 4 + 3]) + bytes([min(pal[k * 4 + 3] * 2, 255)]))
            else:
                v, = struct.unpack_from('<H', pal, k * 2)
                c.append(bytes([(v & 31) * 8, (v >> 5 & 31) * 8, (v >> 10 & 31) * 8, 255]))
        index = px[:w * h] if kind == 5 else bytes(v for b in px[:w * h // 2] for v in (b & 15, b >> 4))
        return Image(w, h, bytearray(b''.join([c[i] for i in index])))

    def cut(self, x0, y0, x1, y1):
        return Image(x1 - x0, y1 - y0, bytearray(b''.join(self.dots[4 * (y * self.w + x0):4 * (y * self.w + x1)] for y in range(y0, y1))))

    def on(self, colour):
        """On a ground of one colour."""
        d = self.dots
        for i in range(0, len(d), 4):
            a = d[i + 3]
            if a < 255:
                for k in range(3):
                    d[i + k] = (d[i + k] * a + colour[k] * (255 - a) + 127) // 255
                d[i + 3] = 255
        return self


def weights(size, new):
    """Lanczos: for each new dot the first old one and what each counts, in 1 / 2^22"""
    scale, out = size / new, []
    wide = max(scale, 1.0)
    reach = 3.0 * wide

    def curve(x):
        if not -3.0 <= x < 3.0:
            return 0.0
        if x == 0:
            return 1.0
        p, q = x * math.pi, x / 3.0 * math.pi
        return math.sin(p) / p * (math.sin(q) / q)
    for i in range(new):
        centre = (i + 0.5) * scale
        first, last = max(0, int(centre - reach + 0.5)), min(size, int(centre + reach + 0.5))
        k = [curve((x - centre + 0.5) / wide) for x in range(first, last)]
        total = sum(k)
        out.append((first, [int(v / total * (1 << 22) + (0.5 if v >= 0 else -0.5)) for v in k]))
    return out


def resized(planes, w, h, new_w, new_h):
    """Each of some planes of bytes in another size, first the lines, then the columns."""
    across, down, out = weights(w, new_w), weights(h, new_h), []
    clip = lambda v: 0 if v < 0 else 255 if v > 255 << 22 else v >> 22
    for plane in planes:
        lines = []
        for y in range(h):
            line = plane[y * w:(y + 1) * w]
            lines.append([clip(sum(map(int.__mul__, k, line[first:first + len(k)])) + (1 << 21)) for first, k in across] if w != new_w else line)
        if h == new_h:
            out.append(b''.join(bytes(line) for line in lines))
            continue
        done = bytearray()
        for first, k in down:
            total = [1 << 21] * new_w
            for v, line in zip(k, lines[first:first + len(k)]):
                total = [t + v * d for t, d in zip(total, line)]
            done += bytes(map(clip, total))
        out.append(bytes(done))
    return out


def scaled(im, w, h):
    """A picture in another size; what is thin counts less for the colour."""
    d = im.dots
    a = bytes(d[3::4])
    solid = min(a) == 255
    if solid:
        planes = [bytes(d[k::4]) for k in range(3)]
    else:
        by = [[(v * t + 128 + (v * t + 128 >> 8)) >> 8 for v in range(256)] for t in range(256)]
        planes = [bytes([by[t][v] for v, t in zip(d[k::4], a)]) for k in range(3)]
    planes = resized(planes + ([] if solid else [a]), im.w, im.h, w, h)
    out = Image(w, h)
    if solid:
        planes.append(b'\xff' * (w * h))
    a = planes[3]
    for k in range(3):
        out.dots[k::4] = planes[k] if solid else bytes([v if t in (0, 255) else min(255, 255 * v // t) for v, t in zip(planes[k], a)])
    out.dots[3::4] = a
    return out


def numbers(im, most=255):
    """At most so many colours, in the order of video memory, and which each dot has; what a dot is off goes on to its neighbours."""
    d = im.dots
    dots = [d[i:i + 4] for i in range(0, len(d), 4)]
    dots = [bytes(4) if v[3] == 0 else bytes(v) for v in dots]
    count = collections.Counter(dots)

    def size(b):  # how far apart its colours are, and how many dots have them
        spread = [max(c[k] for c in b) - min(c[k] for c in b) for k in range(4)]
        return (max(spread) * math.sqrt(sum(count[c] for c in b)) if len(b) > 1 else 0), spread.index(max(spread))
    boxes = [list(count)]
    sizes = [size(boxes[0])]
    while len(boxes) < most:
        at = max(range(len(boxes)), key=lambda i: sizes[i][0])
        if not sizes[at][0]:
            break
        wide, (_, k) = boxes[at], sizes[at]
        wide.sort(key=lambda c: c[k])
        half, so_far, cut = sum(count[c] for c in wide) / 2, 0, 1
        for i, c in enumerate(wide[:-1]):
            so_far += count[c]
            cut = i + 1
            if so_far >= half:
                break
        boxes[at:at + 1] = [wide[:cut], wide[cut:]]
        sizes[at:at + 1] = [size(wide[:cut]), size(wide[cut:])]
    pal = []
    for b in boxes:
        n = sum(count[c] for c in b)
        pal.append(tuple(sum(c[k] * count[c] for c in b) // n for k in range(4)))
    grid = collections.defaultdict(dict)
    w, out, below = im.w, bytearray(), [[0, 0, 0, 0] for _ in range(im.w + 2)]
    clip = lambda v: 0 if v < 0 else 255 if v > 255 else v
    for y in range(im.h):
        here, below = below, [[0, 0, 0, 0] for _ in range(w + 2)]
        r = g = b = a = 0
        for x in range(w):
            dot, off = dots[y * w + x], here[x + 1]
            if not dot[3]:  # nothing there stays nothing
                want = dot
                r = g = b = a = 0
            else:
                want = clip(dot[0] + (r + off[0]) // 16), clip(dot[1] + (g + off[1]) // 16), clip(dot[2] + (b + off[2]) // 16), clip(dot[3] + (a + off[3]) // 16)
            key = want[0] >> 2, want[1] >> 2, want[2] >> 2, want[3] >> 2
            i = grid.get(key)
            if i is None or not dot[3]:
                i = min(range(len(pal)), key=lambda i: (pal[i][0] - want[0]) ** 2 + (pal[i][1] - want[1]) ** 2 + (pal[i][2] - want[2]) ** 2 + (pal[i][3] - want[3]) ** 2)
                if dot[3]:
                    grid[key] = i
            out.append(i)
            if dot[3]:
                c = pal[i]
                e = want[0] - c[0], want[1] - c[1], want[2] - c[2], want[3] - c[3]
                r, g, b, a = e[0] * 7, e[1] * 7, e[2] * 7, e[3] * 7
                for place, much in ((below[x], 3), (below[x + 1], 5), (below[x + 2], 1)):
                    place[0] += e[0] * much
                    place[1] += e[1] * much
                    place[2] += e[2] * much
                    place[3] += e[3] * much
    colours = bytearray(1024)
    for i, c in enumerate(pal):
        k = turned_over(i) * 4
        colours[k:k + 4] = bytes([c[0], c[1], c[2], (c[3] + 1) // 2])
    return bytes(colours), bytes(out)


# ---------------------------------------------------------------- names

def narrow_names(legends, texts):
    """Names as the versus screen and the rankings have those of the 42: build_names.py cuts the letters out of the game's pictures, ours are more in its list. No b, d, I and O occurs in
    those 42: they are put together from parts of h, o, a, L and C."""
    import contextlib
    import io
    import tempfile
    import build_names as bn
    cut, game, before = bn.letters, bn.names, sys.argv

    def letters(pictures, all_):
        have, gaps = cut(pictures, all_)
        n = len(have['h'])

        def put(wide, *pieces_):  # each: a letter, its columns, its rows, where the first of these columns goes, turned half round or not (about rows 0 to 31)
            out = [[0.0] * wide for _ in range(n)]
            for c, columns, lines, x, turned in pieces_:
                for y in lines:
                    for k in columns:
                        v = have[c][31 - y if turned else y][k]
                        at = x - (k - columns[0]) if turned else x + (k - columns[0])
                        out[y][at] = max(out[y][at], v)
            return out
        have['d'] = put(16, ('o', range(9), range(n), 0, 0), ('h', range(6), range(27), 8, 0), ('a', range(7, 15), range(27, 32), 8, 0))
        have['b'] = put(15, ('h', range(6), range(28), 0, 0), ('o', range(3, 14), range(28), 4, 0), ('o', range(14), range(28, 32), 1, 0))
        have['O'] = put(23, ('C', range(12), range(32), 0, 0), ('C', range(11), range(32), 22, 1))
        have['I'] = put(10, ('L', range(10), range(17), 0, 0), ('L', range(10), range(17, 32), 9, 1))
        return have, gaps
    size = 160 * 64 // 2 + 92 * 32 // 2
    with tempfile.TemporaryDirectory() as folder:
        out = os.path.join(folder, 'names.bin')
        bn.letters, bn.names = letters, lambda elf: game(elf)[:bn.CHARACTERS] + texts
        sys.argv = ['', legends.path, legends.index_path, legends.elf_path, out]
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                bn.main()
        finally:
            bn.letters, bn.names, sys.argv = cut, game, before
        made = open(out, 'rb').read()[16:]
    assert len(made) == size * len(texts)
    return rows(made, size)
