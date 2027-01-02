"""The soldiers of Samurai Warriors: Xtreme Legends as squads of the player in Dynasty Warriors 4: Xtreme Legends, from the player's own disc: all of them in one file, converted.

Usage: python -I build_sw1_guards.py <Samurai Warriors: Xtreme Legends> <Dynasty Warriors 4: Xtreme Legends> <its LINKDATA.IDX> <its program> <folder>
Makes sw1_guards.bin in the folder; host/dw4ce_swguards.cpp reads it. The discs are only read. What the formats are stands in build_sw1.py, whose routines are used here.

A soldier is a body, a kind of moves and a weapon there as here. Their skeletons are the same, bone for bone, once the numbers are changed. The weapon is made a part of the body here, on the bone
of the hand, with its picture beside the body's in one sheet: so a hundred of them need nothing that the game does not do for its own soldiers.
The file is made of the games' data: never give it away.
"""

import collections
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_sw1 as s  # noqa: E402
import build_sw1_tools as tools  # noqa: E402
from build_sw1_tools import SECTOR, parts, rows, word  # noqa: E402

MAGIC, VERSION = 0x47315753, 1  # "SW1G"
FIRST_FILE, FIRST_BODY, FIRST_STYLE, NOTHING = 0x7600, 103, 69, 0xAC9
LEFT, RIGHT = 33, 32  # the bones of the hands; 0x19 and 0x18 there

# The moves: number of theirs -> which of DW4's the soldier is made after: moves he has none of himself, and what the computer does with him goes by it
SWORD, SWORD2, LADY, SPEAR, SPEAR2, PIKE, PIKE2, BOW, CROSSBOW = 46, 47, 49, 50, 51, 52, 53, 44, 45
STYLES = {0x1F: SWORD, 0x20: SWORD2, 0x22: LADY, 0x23: SPEAR, 0x24: SPEAR2, 0x27: PIKE, 0x28: PIKE, 0x29: BOW, 0x2A: BOW, 0x2B: CROSSBOW, 0x2C: CROSSBOW, 0x2D: SWORD, 0x2E: SWORD2,
          0x2F: SWORD, 0x30: SWORD, 0x31: SWORD, 0x21: SWORD2, 0x25: SPEAR2}
# The looks: body and weapon of theirs. The same body with another weapon is another body here
BODIES = [(0x2F, 0x13), (0x31, 0x13), (0x2F, 0x14), (0x31, 0x14), (0x2F, 0x1A), (0x34, 0x1A), (0x30, 0x1B), (0x35, 0x1B), (0x38, 0x14), (0x33, 0x13), (0x33, 0x15), (0x36, 0x16), (0x37, 0x16),
          (0x39, 0x15), (0x3A, 0x15), (0x39, 0x1B), (0x3A, 0x1B), (0x3B, 0x1C), (0x3C, 0x17), (0x3D, 0x18), (0x3F, 0x1C), (0x3E, 0x1A), (0x3E, 0x1B), (0x32, 0x13), (0x32, 0x14),
          # who leads: the officers without a story of their own, then the 19, with the third of their six weapons
          (0x2C, 0x13), (0x2C, 0x14), (0x2D, 0x13), (0x2D, 0x14), (0x2E, 0x13), (0x2E, 0x14), (0x29, 0x14), (0x2A, 0x14), (0x2B, 0x13), (0x26, 0x14), (0x27, 0x14), (0x28, 0x14),
          *((who, who) for who in range(19))]

# XL's row <- theirs, from 150 on: running, in the air. The blows keep their numbers (150 to 157), the charges go by after how many blows they come (158 to 161), and what follows any of these
# without a number of its own in XL gets one of the rows that are free there
PLAN = {165: 174, 166: 175, 167: 176, 168: 177, 209: 178, 210: 179, 211: 180}
FREE = [*range(215, 247), 162, 163, 164, 179, 180, 187, 188, 201, 202]
SQUARE, TRIANGLE, OTHER = 1, 2, 0x200  # the last is for the computer alone there: what the ninjas of the castles do from a distance
# How one shoots: XL's motion of the row's last file <- theirs of the fourth. As long as one another, one by one (23, 80, 20, 23 pictures); walking with the bow bent they do not know
SHOOTS = {19: 0, 0: 1, 1: 2, 2: 3, 7: 4, 8: 5, 9: 6}
BOMB = 0x0E  # what DW4's bombadiers throw


def weapon_row(kind, level=0):  # 0x1568D0
    return kind * 6 + level if kind < 22 else kind + 0x6E if kind < 28 else 138


class Sheet:
    """A picture of a body ("tm3 "): its dots and the six sets of colours, one for each army."""

    def __init__(self, d):
        self.w, self.h = struct.unpack_from('<2I', d, 4)
        self.sets, self.across, lines = struct.unpack_from('<3I', d, 16)
        assert d[:4] == b'tm3 ' and lines == 16 and (self.sets, self.across) in ((6, 16), (1, 32)), d[:32].hex()
        self.lines = [bytearray(d[0xA0 + y * self.w:][:self.w]) for y in range(self.h)]
        o = 0xA0 + self.w * self.h
        self.head, self.before = d[:0xA0], d[o:o + 0x70]
        self.colours = [bytearray(d[o + k * (0x70 + self.across * 64) + 0x70:][:self.across * 64]) for k in range(self.sets)]

    def at(self, i):  # where colour i stands in a set; of a set 32 wide the left half is meant, as in the head of a weapon's strips
        i = tools.turned_over(i)
        return (i // 16 * self.across + i % 16) * 4

    def free(self):
        used = set().union(*self.lines)
        return [i for i in range(256) if i not in used]

    def larger(self, w, h):
        self.lines = [line + bytes(w - self.w) for line in self.lines] + [bytearray(w) for _ in range(h - self.h)]
        self.w, self.h = w, h

    def half(self):
        """The simpler picture, for two players: every second line."""
        out = Sheet.__new__(Sheet)
        out.__dict__ = {**self.__dict__, 'lines': self.lines[::2], 'h': self.h // 2}
        return out

    def bytes(self):
        d, n = bytearray(self.head), self.w * self.h // 16
        struct.pack_into('<2I', d, 4, self.w, self.h)
        d[13] = self.h // 16 * self.w // 256
        struct.pack_into('<I', d, 44, 0x50000000 | n + 7)
        d[48 + 9 * 4 + 2] = self.w // 64  # how wide the picture is in video memory
        struct.pack_into('<2I', d, 112, self.w, self.h)
        struct.pack_into('<I', d, 144, 0x8000 | n)
        return bytes(d) + b''.join(map(bytes, self.lines)) + b''.join(self.before + bytes(c) for c in self.colours)


def resting(d):
    """How each joint of a model is turned and where it is when nothing moves it."""
    n, out = word(d, 0x10) & 0xFFFF, {}
    parents = struct.unpack_from('<%di' % n, d, 0x14)

    def of(i):
        if i not in out:
            v = struct.unpack_from('<9f', d, 0x14 + 8 * n + 36 * i)
            (sx, sy, sz), (cx, cy, cz) = [math.sin(x) for x in v[:3]], [math.cos(x) for x in v[:3]]
            m, at = ((cy * cz, cy * sz, -sy), (sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy), (cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy)), v[6:9]
            if parents[i] >= 0:
                up, move = of(parents[i])
                m = tuple(tuple(sum(row[k] * up[k][j] for k in range(3)) for j in range(3)) for row in m)
                at = tuple(sum(at[k] * up[k][j] for k in range(3)) + move[j] for j in range(3))
            out[i] = m, at
        return out[i]
    return [of(i) for i in range(n)]


def strips_of(model, bone, wide, high):
    """A weapon: for each strip the bone, in which group it is, its head, and the corners: place in the picture of all weapons, flag, normal, place."""
    mesh, out, joints = word(model, 8), [], word(model, 0x10) & 0xFFFF
    rest = resting(model) if joints > 1 else None
    q = mesh + 16
    for g in range(word(model, mesh)):
        end, i = q + word(model, q + 8) * 16, q + 16
        while i + 4 <= end:
            code = word(model, i)
            if code == 0 or code >> 24 == 0x14:
                i += 4
                continue
            assert code >> 24 == 0x6C, hex(code)
            n, k = word(model, i + 4 + 48) & 0x7FFF, i + 68
            corners = []
            for c in range(n) if word(model, k + 12) else ():  # Okuni's umbrella is built as a body is: each corner on some joints
                u, v, flag, hangs = *struct.unpack_from('<2f', model, k), *struct.unpack_from('<2I', model, k + 8)
                normal, at = [0.0] * 3, [0.0] * 3
                for h in range(hangs):
                    nx, ny, nz, joint, x, y, z, much = struct.unpack_from('<3fI4f', model, k + 16 + 32 * h)
                    turn, move = rest[joint // 4]
                    for j in range(3):
                        normal[j] += (nx * turn[0][j] + ny * turn[1][j] + nz * turn[2][j]) * (much if hangs > 1 else 1)
                        at[j] += x * turn[0][j] + y * turn[1][j] + z * turn[2][j] + move[j] * (much if hangs > 1 else 1)
                corners.append((u * wide, v * high, flag, normal, at))
                k += 16 + 32 * hangs
            for c in range(n) if not corners else ():
                u, v, _, flag = *struct.unpack_from('<2f', model, k + 16 * c), 0, word(model, k + 16 * c + 8)
                normal, at = struct.unpack_from('<3f', model, k + 16 * n + 32 * c), struct.unpack_from('<3f', model, k + 16 * n + 32 * c + 16)
                if rest:
                    turn, move = rest[word(model, k + 16 * n + 32 * c + 12) // 4]
                    normal = tuple(sum(normal[i] * turn[i][j] for i in range(3)) for j in range(3))
                    at = tuple(sum(at[i] * turn[i][j] for i in range(3)) + move[j] for j in range(3))
                corners.append((u * wide, v * high, flag, normal, at))
            out.append((bone, min(g, 1), model[i + 4:i + 68], corners))
            i += 4 + 16 * ((code >> 16 & 255) or 256)
        q = end
    return out


def joined(body, sheet, models, own=0):
    """One model and one sheet out of a body and what he holds: [(model, bone)]."""
    p = Sheet(sheet)
    was = p.w, p.h
    counts = lambda h: 512 if h > 256 else 256 if h > 128 else 128
    if not models:
        return body, p
    if own:
        t = s.gets(own)
        w, tall = struct.unpack_from('<2I', t, 4)
        dots, colours = t[0xA0:0xA0 + w * tall], t[0xA0 + w * tall + 0x70:][:1024]
    else:
        t, tall = s.gets(2776), tools.SHEET
        size, head, w = word(t, 0x18), struct.unpack_from('<H', t, 0x1C)[0], struct.unpack_from('<H', t, 0x24)[0]
        dots, colours = t[0x10 + head:][:w * tall], t[0x10 + head + size:][:1024]
    strips = [x for m, bone in models for x in strips_of(m, bone, w, tall)]
    box = lambda c: (int(min(x[0] for x in c)), int(min(x[1] for x in c)), int(max(x[0] for x in c)) + 1, int(max(x[1] for x in c)) + 1)
    takes, e = tools.pieces(sorted({box(c) for *_, c in strips})), tools.EDGE
    full = [(b[2] - b[0] + 2 * e, b[3] - b[1] + 2 * e) for b in takes]
    left, top, room_w, room_h = (128, 0, 128, p.h) if p.w == 128 else (0, p.h, 256, 128)
    p.larger(256, max(p.h, top + room_h))
    sizes, shrink = full, 1.0
    while True:  # in rows, the highest first; all of them smaller if they do not go in
        goes, x, y, high = {}, 0, 0, 0
        for i in sorted(range(len(sizes)), key=lambda i: -sizes[i][1]):
            a, b = sizes[i]
            if x + a > room_w:
                x, y, high = 0, y + high, 0
            if a > room_w or y + b > room_h:
                break
            goes[i], x, high = (left + x, top + y), x + a, max(high, b)
        else:
            break
        shrink *= 0.95
        sizes = [(max(4, round(a * shrink)), max(4, round(b * shrink))) for a, b in full]
    made = [tools.smaller(dots, w, colours, (b[0] - e, b[1] - e, b[2] + e, b[3] + e), sizes[k]) for k, b in enumerate(takes)]
    # Its colours: in places the body does not use, in all six sets; what has no place any more gets the nearest that is the same for every army
    count, free, of = collections.Counter(d for piece in made for line in piece for d in line), Sheet(sheet).free(), {}
    colour = lambda c, i: bytes(c[p.at(i):][:4])
    pal = [bytes(colours[tools.turned_over(i) * 4:][:4]) for i in range(256)]
    for d, _ in count.most_common(len(free)):
        of[d] = free.pop()
        for c in p.colours:
            c[p.at(of[d]):p.at(of[d]) + 4] = pal[d]
    same = [(i, colour(p.colours[0], i)) for i in range(256) if len({colour(c, i) for c in p.colours}) == 1]
    for d in count:
        if d not in of:
            a = pal[d]
            of[d] = min(same, key=lambda c: sum((x - y) ** 2 for x, y in zip(a, c[1])))[0]
    for k, piece in enumerate(made):
        for y, line in enumerate(piece):
            p.lines[goes[k][1] + y][goes[k][0]:goes[k][0] + len(line)] = bytes(of[d] for d in line)
    # The mesh: the body's corners to their new places, and the weapon's strips behind those of the first two groups
    d = bytearray(body)
    mesh = word(d, 8)
    # (whoever wears the emblem of a clan on the breast counts 512 lines: under the 256 of his picture comes that of the emblem there. An army without one has nothing there, and so have these)
    lines = 512 if was[0] == 128 and max(struct.unpack_from('<f', d, mesh + k + 4)[0] for strip in tools.packets(d[mesh:]) for k, _ in strip) < 0.65 else counts(was[1])
    for strip in tools.packets(d[mesh:]):
        flat = any(struct.unpack_from('<f', d, mesh + k + 4)[0] * lines > was[1] for k, _ in strip)
        for k, _ in strip:
            u, v = struct.unpack_from('<2f', d, mesh + k)
            struct.pack_into('<2f', d, mesh + k, u * was[0] / p.w, min(v * lines, was[1]) / counts(p.h))
            if flat:
                struct.pack_into('<I', d, mesh + k + 8, 0x8000)  # not drawn
    groups, q = [], mesh + 16
    for _ in range(word(d, mesh)):
        end = q + word(d, q + 8) * 16
        groups.append(bytearray(d[q:end]))
        q = end
    for bone, g, top_, corners in strips:
        n = box(corners)
        k = next(k for k, b in enumerate(takes) if b[0] <= n[0] and b[1] <= n[1] and b[2] >= n[2] and b[3] >= n[3])
        fx, fy = sizes[k][0] / full[k][0], sizes[k][1] / full[k][1]
        b = struct.pack('<I', 0x6C008000 | 4 + 3 * len(corners) << 16) + bytes(top_)
        for u, v, flag, normal, at in corners:
            b += struct.pack('<2fII', (goes[k][0] + (u - takes[k][0] + e) * fx) / p.w, (goes[k][1] + (v - takes[k][1] + e) * fy) / counts(p.h), flag, 1)
            b += struct.pack('<3fI4f', *normal, bone * 4, *at, 1.0)
        group = groups[g]
        end = len(group)  # the zeros behind the last strip only fill up to sixteen
        while end >= 4 and group[end - 4:end] == bytes(4):
            end -= 4
        group[end:] = b + struct.pack('<I', 0x14000002)
        group += bytes(-len(group) % 16)
    for g in groups:
        struct.pack_into('<2I', g, 4, len(g) // 16 - 1, len(g) // 16)
    return bytes(d[:mesh + 16]) + b''.join(map(bytes, groups)), p


def holds(kind):
    """What is in the hands: [(model, bone)], from the table of the weapons (2777). One of the 19 has his third weapon."""
    r, out = s.gets(2777)[16 * weapon_row(kind, 2 if kind < 19 else 0):][:16], []
    for m, at in ((r[0], r[11]), (r[1], r[12])):
        if kind != 0x1C and m != 0xFF:
            out.append((s.gets(struct.unpack('<H', s.mem(0x310400 + 2 * m, 2))[0]), s.bone(at)))
    return out


def reach(kind):
    """What a weapon covers in the right and in the left hand, six numbers each (2778): one that is in the right hand alone may have a second piece, which goes for the other."""
    r, d = s.gets(2777)[16 * weapon_row(kind, 2 if kind < 19 else 0):][:16], s.gets(2778)
    box = lambda m, second: d[48 * m + 24 * second:][:24].ljust(24, b'\0')
    if kind == 0x1C or r[0] == r[1] == 0xFF:
        return bytes(48)
    return (box(r[1], 0) if r[1] != 0xFF else bytes(24)) + (box(r[0], 0) if r[0] != 0xFF else box(r[1], 1))


def body(d):
    """As build_sw1.body, for a skeleton of any size: the numbers of the bones are the same in the soldiers' (79 of them)."""
    n, m = struct.unpack_from('<2H', d, 0x10)
    d, mesh = bytearray(d), word(d, 8)
    parents, second = struct.unpack_from('<%di' % n, d, 0x14), struct.unpack_from('<%di' % n, d, 0x14 + 4 * n)
    out = [None] * n
    for i in range(n):
        out[s.bone(i)] = s.bone(parents[i]) if parents[i] >= 0 else parents[i], second[i], bytes(d[0x14 + 8 * n + 36 * i:][:36])
    head = struct.pack('<2H', n, m) + b''.join(struct.pack('<%di' % n, *[o[k] for o in out]) for k in (0, 1)) + b''.join(o[2] for o in out)
    d[0x10:0x10 + len(head)] = head
    for strip in tools.packets(d[mesh:]):
        for k, bones in strip:
            for j in range(bones):
                at = mesh + k + 28 + 32 * j
                struct.pack_into('<I', d, at, s.bone(word(d, at) // 4) * 4)
    assert word(d, mesh) == 3  # three groups there, four here: the third stays empty
    p, ends = mesh + 16, []
    for _ in range(3):
        p += word(d, p + 8) * 16
        ends.append(p)
    return bytes(d[:mesh]) + struct.pack('<I', 4) + bytes(d[mesh + 4:ends[1]]) + struct.pack('<4I', word(d, mesh + 16), 0, 1, 0) + bytes(d[ends[1]:ends[2]])


# ---------------------------------------------------------------- the moves

class Moves:
    """The moves of one kind of soldier: XL's rows of the soldier he is made after, with his own motions and attacks wherever there is such a move there."""

    def __init__(self, style, like):
        self.row = struct.unpack('<6H', s.mem(0x32A776 + 32 * style, 12))
        get = lambda i: s.gets(self.row[i]) if self.row[i] != 5269 else b''
        self.a, self.m = rows(get(0), 32), rows(get(1))
        self.sets = {k: parts(get(k)) for k in (2, 3, 4, 5) if get(k)}
        self.files = struct.unpack_from('<6h', s.xl.elf, s.XL_STYLES + 20 * like + 8)
        file = lambda i: s.getx(self.files[i]) if self.files[i] != NOTHING else b''
        self.xm, self.xa = rows(file(2)), rows(file(3), 32)
        self.xl = {k: parts(file(k)) for k in (0, 1, 4, 5) if file(k)}
        self.own, self.numbers = [], {}
        self.shoots, self.bare, self.giant = like in (BOW, CROSSBOW), 0x2E <= style <= 0x31, style == 0x2E
        self.source = {} if self.shoots else self.plan()
        self.of = {q: x for x, q in self.source.items()}

    def plan(self):
        there = lambda q: 150 <= q < 150 + len(self.a) and any(self.m[q][:12])
        button = lambda q: word(self.a[q - 150], 8)
        plan = {x: q for x, q in PLAN.items() if there(q)}
        plan.update({q: q for q in range(150, 158) if there(q) and button(q) != TRIANGLE})
        self.special = {}
        for after in (0, 150, 151, 152):
            for which in (TRIANGLE, OTHER):
                x = 158 + (after - 149 if after else 0)
                q = next((q for q in range(150, 174) if there(q) and button(q) == which and self.a[q - 150][12] == after and q not in plan.values()), None)
                if q and which == OTHER:  # it is a charge of its own here: the first that is free
                    x = next((x for x in range(158, 162) if x not in plan), None)
                    self.special[x] = 0 if x == 158 else x - 9
                if q and x and x not in plan:
                    plan[x] = q
        free, todo = list(FREE), list(plan.values())
        while todo:  # what an attack goes on in, by itself or with a button
            q = todo.pop(0)
            for n in [self.m[q][12]] + [n for n in range(150, 197) if there(n) and self.a[n - 150][12] == q]:
                if there(n) and n not in plan.values():
                    plan[free.pop(0)] = n
                    todo.append(n)
        return plan

    def add(self, key, motion):
        if key not in self.numbers:
            self.numbers[key] = len(self.own)
            self.own.append(motion)
        assert self.numbers[key] < 126, 'too many motions'
        return 129 + self.numbers[key]

    def strange(self, x):
        """A blow or a charge only the soldier of DW4 has: he would make it with a weapon that is not in this one's hands."""
        if self.bare:  # giants and the ninjas of the castles: nothing of a swordsman's, no Musou, no horse
            return 150 <= x < 256 and x not in (212, 213, 214)
        return not self.shoots and (150 <= x < 165 or x in (179, 180, 187, 188, 201, 202) or 215 <= x < 247)

    def motion(self, r):
        b, n = r[7], r[8]
        key = (5, n) if b & 0x20 else (3, n - 129) if n >= 129 else (4, n) if b & 0x80 else (2, n)
        return self.add(key, s.motion(self.sets[key[0]][key[1]]))

    def move(self, x):
        if x not in self.source and self.strange(x):
            return bytes(12) + b'\xff\xff\0\0'
        if x not in self.source:
            r = self.xm[x] if x < len(self.xm) else bytes(16)
            if r[15] & 7 or r[4] < 129 or 1 not in self.xl:
                return r
            return r[:4] + bytes([self.add(('XL', r[4]), s.thumbs(self.xl[1][r[4] - 129]))]) + r[5:]
        r, like = self.m[self.source[x]], self.xm[x] if any(self.xm[x]) else self.xm[150]
        after = self.of.get(r[12], 0) if r[12] >= 150 else {13: 13, 87: 78}.get(r[12], 0)
        return struct.pack('<I', word(r, 0)) + bytes([self.motion(r), 0, 0, 0, after, r[13], *like[10:12], r[15], 0, 0, 0])

    def attack(self, x):
        if x not in self.source and self.strange(x):
            return bytes(9) + b'\xff' + bytes(3) + b'\xff\xff' + bytes(8) + b'\0\xff\xff\xff' + bytes(5)
        if x not in self.source:
            return self.xa[x - 150] if x - 150 < len(self.xa) else bytes(9) + b'\xff' + bytes(3) + b'\xff\xff' + bytes(8) + b'\0\xff\xff\xff' + bytes(5)
        d = self.a[self.source[x] - 150]
        r = s.Moves.blow(d)
        flags = s.flags_of(word(d, 0)) & 0xFDE3 | word(d, 0) & 0x800000
        r[8] = self.of.get(d[12], 0) if d[12] >= 150 else 0
        button = word(d, 8)
        if x in self.special:
            button, r[8] = TRIANGLE, self.special[x]
        r[9], r[0x0A] = d[13], s.half(d[14] & 15) | s.half(d[14] >> 4) << 4
        r[0x16] = self.xa[x - 150][0x16] if x - 150 < len(self.xa) else 0
        r[0x1A], r[0x1B] = 0xFF, 0xFF if x - 150 >= len(self.xa) else self.xa[x - 150][0x1B]
        if self.giant:  # his fists are as much larger as he is: XL makes what strikes twice as large with this bit (0x1BACC0)
            flags |= 0x800
            r[0x0A] = 0x22  # and both of them strike
        if d[29] != 0xFF:  # he throws something: a bomb
            r[0x1A], flags = BOMB, flags | 0x40000
        struct.pack_into('<2I', r, 0, button, flags)
        return bytes(r)

    def base(self):
        base = [s.thumbs(m) for m in self.xl[0]]
        long = base[s.LOCKED][8:12] if len(base) > s.LOCKED else b''
        for x, (k, n) in s.BASE.items():
            if x < len(base) and k in self.sets and n < len(self.sets[k]) and len(self.sets[k][n]) > 16:
                base[x] = s.motion(self.sets[k][n])
                if x == s.LOCKED:
                    base[x] = base[x][:8] + long + base[x][12:]
        return s.packed(base)

    def all(self):
        """The six files of a row of moves."""
        moves = b''.join(self.move(i) for i in range(256))
        attacks = b''.join(self.attack(i) for i in range(150, 256))
        return [self.base(), s.packed(self.own), moves, attacks] + [s.packed(self.last(k)) if k in self.xl else None for k in (4, 5)]

    def last(self, k):
        motions = [s.thumbs(m) for m in self.xl[k]]
        if k == 5 and self.shoots:
            for x, n in SHOOTS.items():
                motions[x] = s.motion(self.sets[4][n])
        return motions


class Hero(Moves):
    """One of the 19 as the leader of a squad: the moves build_sw1.py makes for him as a player's character, without what only a player's has: his own sounds and what he throws."""

    def __init__(self, who):
        self.m19 = s.Moves(who)
        self.m19.sounds = {}
        self.own, self.source, self.like = self.m19.own, self.m19.source, s.xl_style(s.WHO[who].like)

    def all(self):
        m = self.m19
        moves = b''.join(m.move(i) for i in range(256))
        attacks = []
        for i in range(150, 256):
            r = bytearray(m.attack(i))
            if i in m.source and word(r, 4) & 0x40000:
                r[0x1A] = 0xFF
                struct.pack_into('<I', r, 4, word(r, 4) & ~0x40000)
            attacks.append(bytes(r))
        base = [s.thumbs(x) for x in parts(s.getx(self.like[0]))]
        long = base[s.LOCKED][8:12]
        for x, (k, n) in s.BASE.items():
            if n < len(m.sets[k]) and len(m.sets[k][n]) > 16:
                base[x] = s.motion(m.sets[k][n])
                if x == s.LOCKED:
                    base[x] = base[x][:8] + long + base[x][12:]
        return [s.packed(base), s.packed(m.own), moves, b''.join(attacks)] + [s.packed([s.thumbs(x) for x in parts(s.getx(self.like[k]))]) for k in (4, 5)]


def swings(look):
    """How hair and clothes swing (file 2192, 160 bytes a row there, 144 here), of those who have any."""
    d = s.gets(2192)[160 * look:][:160]
    return d[:0x84] + d[0x8C:0x98]


def main():
    folder = sys.argv[5]
    files = []

    def add(data):
        files.append(data)
        return FIRST_FILE + len(files) - 1
    nothing = NOTHING
    bodies, done = b'', {}
    for look, kind in BODIES:
        r = struct.unpack('<8H', s.mem(0x32A2A0 + 16 * look, 16))
        model, sheet = joined(body(s.gets(r[0])), s.gets(r[2]), holds(kind), s.UMBRELLA[kind] + 2 if kind in s.UMBRELLA else 0)
        m, a, b = add(model), add(sheet.bytes()), add(sheet.half().bytes())
        stands = add(s.gets(r[5])) if r[5] != 5269 else nothing  # how the face moves
        loose = struct.unpack_from('<2H', model, 0x10)[1] > 46
        bodies += struct.pack('<26H', *[m, nothing] * 3, *[a, b, nothing] * 6, stands, loose) + (swings(look) if loose else bytes(144)) + reach(kind)
        print('samurai soldiers: body %02X with weapon %02X: %d x %d' % (look, kind, sheet.w, sheet.h), flush=True)
    styles = b''
    kinds = [(style, like, Moves(style, like)) for style, like in STYLES.items()] + [(who, s.WHO[who].like, Hero(who)) for who in range(19)]
    for k, (style, like, made) in enumerate(kinds):
        x = bytearray(s.xl.elf[s.XL_STYLES + 20 * like:][:20])
        x[4] = x[5] = FIRST_STYLE + k
        struct.pack_into('<6H', x, 8, *[add(f) if f is not None else nothing for f in made.all()])
        styles += bytes(x)
        print('samurai soldiers: moves %02X as %d: %d motions, %s' % (style, like, len(made.own), ' '.join('%d<%d' % p for p in sorted(made.source.items()))), flush=True)
    head = struct.pack('<8I', MAGIC, VERSION, FIRST_FILE, len(files), FIRST_BODY, len(BODIES), FIRST_STYLE, len(kinds)) + bodies + styles
    first = -(-(len(head) + 8 * len(files)) // SECTOR)
    at, places = first, b''
    for f in files:
        places += struct.pack('<2I', at, len(f))
        at += -(-len(f) // SECTOR)
    with open(os.path.join(folder, 'sw1_guards.bin'), 'wb') as out:
        out.write((head + places).ljust(first * SECTOR, b'\0') + b''.join(f + bytes(-len(f) % SECTOR) for f in files))
    print('samurai soldiers: %d files, %.1f MB' % (len(files), at * SECTOR / 1e6), flush=True)


if __name__ == '__main__':
    main()
