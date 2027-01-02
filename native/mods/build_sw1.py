"""The 19 characters of Samurai Warriors: Xtreme Legends for Dynasty Warriors 4: Xtreme Legends, from the player's own disc: everything of each in one file, converted.

Usage: python -I build_sw1.py <Samurai Warriors: Xtreme Legends> <Dynasty Warriors 4: Xtreme Legends> <its LINKDATA.IDX> <its program> <folder> [numbers]
0 Yukimura ... 18 Ina; sw1_00.bin ... sw1_18.bin in the folder, and sw1_row.bin, the picture of their row on the select screen. host/dw4ce_dw5.cpp reads them.

The discs are only read. The models, sheets and motions of Samurai Warriors are of the very kinds DW4 has, with other numbers in them:
  bones     BONE: its number -> XL's.  bodies: three parts, XL has four; the third stays empty.
  moves     rows 0 to 149 are XL's, of somebody with a weapon like theirs (like), with the motions of Samurai Warriors where it has the same (BASE). From 150 on they are the character's
            own, in another order, with one more level of the Musou and loops XL has not. PLAN says which goes where, the rest follows by "what comes next".
  attacks   the bytes in XL's order, the flags with the extra bit taken out.
The files are made of the games' data: never give them away.
"""

import collections
import concurrent.futures
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_sw1_tools as tools  # noqa: E402
from build_sw1_tools import SECTOR, Image, numbers, often, packets, parts, pictures_in, rows, scaled, word  # noqa: E402

DISCS = sys.argv[1:5]  # a helper process has the same words
if len(DISCS) < 4:
    sys.exit(__doc__)
sw, xl = tools.Samurai(DISCS[0]), tools.Legends(*DISCS[1:])
mem, gets, getx = sw.mem, sw.file, xl.file

MAGIC, VERSION, NOTHING = 0x4D355744, 13, 0xAC9  # "DW5M"
STYLE, MODEL = 67, 202  # the style is one of two places the game has empty (the engine gives it), the model of a weapon only a number that is there
FIRE, LIGHTNING = 0x2A, 0x25  # the sounds of the true Musou in XL and of the one two play together
HANDS = 8 + 12 + 256 * 4 + 4 * 5 * 4 + 16 + 8 + 256 + 20 * 12  # the end of the head: a third model, what is in the hands with which move, cords, what is on the back, joints, fingers
CORD_SIZE, COUNTS, ALL_TEXTS = 560, (19, 14, 14), 4096
XL_STYLES = 0x31CE50 - 0x100000 + 0x800
xl_style = lambda c: struct.unpack_from('<6h', xl.elf, XL_STYLES + 20 * c + 8)
XM = [rows(getx(xl_style(c)[2])) for c in range(42)]
XA = [rows(getx(xl_style(c)[3]), 32) for c in range(42)]

FIRST_K = 6  # behind the six of DW5
FIRST_BODY, FIRST_KIND, FIRST_FILE, MOST_FILES, NUMBERED = 78 + FIRST_K, 50 + FIRST_K, 0x7A40, 160, 64
FIRST_THROWN, MOST_THROWN = 0xA0, 32  # those of the first player; the engine adds 32 for the second's

Who = collections.namedtuple('Who', 'name like duel woman')
WHO = {0: Who('Yukimura', 0, 0, 0), 1: Who('Keiji', 1, 1, 0), 2: Who('Nobunaga', 11, 11, 0), 3: Who('Mitsuhide', 14, 14, 0), 4: Who('Goemon', 5, 5, 0), 5: Who('Kenshin', 16, 16, 0),
       6: Who('Oichi', 37, 37, 1), 7: Who('Okuni', 30, 30, 1), 8: Who('Kunoichi', 13, 13, 1), 9: Who('Magoichi', 19, 19, 0), 10: Who('Shingen', 10, 10, 0), 11: Who('Masamune', 18, 18, 0),
       12: Who('Noh', 29, 29, 1), 13: Who('Hanzo', 25, 25, 0), 14: Who('Ranmaru', 6, 6, 0), 15: Who('Hideyoshi', 26, 26, 0), 16: Who('Yoshimoto', 15, 15, 0), 17: Who('Tadakatsu', 2, 2, 0),
       18: Who('Ina', 21, 21, 1)}

BONE = {**{i: i for i in range(11)}, 11: 34, 12: 45, 13: 11, 14: 12, 15: 13, 16: 14, 17: 15, 18: 16, 19: 17, 20: 43, 21: 44, 22: 18, 23: 19, 24: 32, 25: 33, 26: 21, 27: 23, 28: 29, 29: 31, 30: 25,
        31: 27, 32: 20, 33: 22, 34: 28, 35: 30, 36: 24, 37: 26, 38: 35, 39: 37, 40: 39, 41: 41, 42: 36, 43: 38, 44: 40, 45: 42}
bone = lambda b: BONE.get(b, b)

# XL's motion of the base set <- (SW1's set, number): the rows that use them have the same flags in both games, and the motions are alike (sw1/motmatch.py)
B, H = 2, 5
BASE = {**{i: (B, i) for i in range(17)}, **{17 + i: (B, 19 + i) for i in range(6)}, 23: (B, 25), 24: (B, 32), 41: (B, 26), 40: (B, 27), 49: (B, 28), 51: (B, 28), 50: (B, 29), 25: (B, 30), 26: (B, 31),
        27: (B, 33), 28: (B, 34), 46: (B, 35), 47: (B, 36), 48: (B, 37), 29: (H, 0), 39: (H, 5), 30: (H, 6), 31: (H, 7), 32: (H, 8), 33: (H, 9), 34: (H, 10)}

# Two with their weapons locked: 179 pictures with everybody in XL. Keiji's and Mitsuhide's has 180 on this disc; the other was through one picture sooner then, and XL gives whoever is left the
# victory: these two could not lose (1.27 to 1.28.1)
LOCKED = 25

# What happens to somebody who is hit is a row everybody has: SW1's number -> XL's
HITS = {16: 16, 17: 16, 18: 16, 19: 17, 20: 19, 21: 18, 22: 20, 23: 22, 24: 21, 25: 22, 26: 23, 27: 24, 28: 25, 29: 26, 30: 27, 31: 28, 32: 29, 33: 30, 34: 31, 35: 32, 36: 51, 37: 33, 38: 34, 39: 138,
        40: 35, 42: 37, 41: 36, 43: 38, 44: 103, 45: 104, 46: 105, 47: 106, 48: 39, 49: 40, 50: 41, 51: 42, 52: 43, 53: 44, 54: 45, 55: 46, 56: 48, 57: 47, 60: 49, 61: 50, 62: 52, 63: 53, 64: 55,
        65: 54, 66: 56, 67: 57, 68: 58, 69: 61, 70: 62}

SOUND = {0x00: 0, 0x1E: 0x01, 0x20: 0x01, 0x21: 0x03, 0x22: 0x01, 0x23: 0x03, 0x24: 0x01, 0x25: 0x03, 0x49: 0x1A, 0x4A: 0x10, 0x4C: 0x1A, 0x4D: 0x1A, 0x4E: 0x13, 0x5F: 0x16, 0x61: 0x01}
EFFECT = {**{0x3D + i: 4 + i for i in range(8)}, 0x4F: 0x2E, 0x4C: 0x11, 0xFF: 0x00}  # +18: from light to heavy, eight in both games
# The disc has both voices, and its option for them is at 0x50131A: with English the cries are the banks from 76 on (0x1CD7A8), with Japanese those from 20 on. Up to 1.28 everybody
# cried out in Japanese here; what they say in a battle has always been English
JAPANESE, ENGLISH = 20, 76
# The cries: a bank for each of the 19 at the beginning of the disc's .ANS (the program's table 0x315748, 36 bytes a row), 15 in each: 0 to 3 short blows, 4 to 6 longer ones, 7 and 8 the
# Musou's, 9 to 11 hit, 12 falling, 13 and 14 for own moves. The number in an attack is the place in the bank. XL's own numbers come first (0 to 2 blows, 3 Musou, 4 true Musou, 5 to 7 hit,
# 8 falling, 9 and 10 the last rows), behind them what SW1 has more
CRIES = (0, 1, 2, 7, 8, 9, 10, 11, 12, 5, 6, 3, 4, 5, 6, 8, 13, 14)
CRY = {0: 0, 1: 1, 2: 2, 3: 11, 4: 12, 5: 13, 6: 14, 7: 3, 8: 15, 0x0D: 16, 0x0E: 17}
SHOUTS = {169: 3, 173: 4, 204: 4}  # where a Musou begins: in SW1 the program cries out there, in XL the attack


archive = sw.sounds


# The sounds of their weapons. The number in a move is a place in one of SW1's common banks (0x154040): up to 1F bank 1, then 2, 3 and 13 of the table at 0x315458 (0x24 bytes
# each); from 6A on banks that change with the stage, no move of theirs has those. None of the recordings is in DW4's. So each brings those of his own moves along, behind his
# cries: programs 1, 2, ... of his bank, and in the moves the numbers 0x101, 0x102, ... (dw4ce_dw5.cpp, `swing`). Two players' banks have to go into the 2 MB of the sound
# chip: 200 KB each. What does not fit any more stays one of DW4's (SOUND)
ROOM = 200 * 1024
COMMON = ((0x20, 1, 0), (0x50, 2, 0x20), (0x63, 3, 0x50), (0x6A, 13, 0x63))


def voice(who, wanted):
    """`wanted`: the sounds of his moves, the most frequent first. Gives his bank and which number each sound has got."""
    table = lambda k: struct.unpack('<9I', mem(0x315458 + 36 * k, 36))
    r = table(ENGLISH + who)
    d, sounds = archive((0x16 + r[5]) * SECTOR, r[6] * SECTOR), archive((1061 + r[7]) * SECTOR, r[8])
    own, numbers_, used, banks = [], {}, table(JAPANESE + who)[8], {}  # the sounds of his weapon are the same ones with either voice; the English cries are up to 62 KB larger
    for n in wanted:
        _, k, first = next(c for c in COMMON if n < c[0])
        r = table(k)
        if k not in banks:
            h, c, p = archive(r[3], 0x4000), {}, 0
            while h[p:p + 4] == b'IECS' and h[p + 4:p + 8][::-1] not in c:
                c[h[p + 4:p + 8][::-1]] = h[p:p + word(h, p + 8)]
                p += word(h, p + 8)
            assert word(c[b'Prog'], 12) + 1 == r[4], (k, r[4])
            banks[k] = c, archive((1061 + r[7]) * SECTOR, r[8])
        c, all_ = banks[k]
        row = lambda name, i, z: c[name][word(c[name], 16 + 4 * i):][:z]
        program = row(b'Prog', n - first, 36 + 20 * 8)
        assert program[:4] == b'\x24\0\0\0' and 1 <= program[4] <= 8 and program[5] == 20, (n, program[:6].hex())
        program, parts_ = program[:36 + 20 * program[4]], []
        for i in range(program[4]):
            set_ = row(b'Sset', struct.unpack_from('<H', program, 36 + 20 * i)[0], 6)
            assert set_[3] == 1, (n, set_.hex())
            one = row(b'Smpl', struct.unpack_from('<H', set_, 4)[0], 42)
            v, = struct.unpack_from('<H', one)
            start, last = word(row(b'Vagi', v, 8), 0), word(c[b'Vagi'], 12)
            parts_.append((one, row(b'Vagi', v, 8)[4:], all_[start:word(row(b'Vagi', v + 1, 8), 0) if v < last else len(all_)]))
        size = sum(len(x[2]) for x in parts_)
        if used + size > ROOM:
            continue
        own.append((program, parts_))
        numbers_[n], used = 0x100 + len(own), used + size
    return tools.cries(d, sounds, CRIES, own), numbers_


# How what they throw looks: one of DW4's
WAVE, BURST, CRACK, GREAT, ARROW, BALL, SPARK = 0x02, 0x01, 0x0B, 0x03, 0x24, 0x15, 0x08
LOOKS = {0x0E: GREAT, 0x10: GREAT, 0x12: GREAT, 0x0F: BURST, 0x11: BURST, 0x13: BURST, 0x8E: WAVE, 0x2A: CRACK, 0x2B: BURST, 0x16: BURST, 0x17: BURST, 0x18: BURST,
         **{u: BALL for u in (0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x4D, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98)},  # Goemon's and Kunoichi's bombs, Yoshimoto's ball
         **{u: WAVE for u in (0x1C, 0x1D, 0x1E, 0xA2, 0xA3, 0x26, 0x3F, 0x40, 0x41, 0xAC, 0xAD)}}  # what flies from a blade


def flags_of(f):
    """SW1 has one more level of the Musou (10), so everything from there on is one bit higher than in XL."""
    return f & 0xF | f >> 1 & ~0xF & 0x7FFFFFFF | (8 if f & 0x10 else 0)


# ---------------------------------------------------------------- bodies, weapons, motions

def body(d):
    d = bytearray(d)
    n, m = struct.unpack_from('<2H', d, 0x10)
    assert n == 98 + m - 63 and 63 <= m <= 67, (n, m)
    mesh = word(d, 8)
    parents, second = struct.unpack_from('<%di' % n, d, 0x14), struct.unpack_from('<%di' % n, d, 0x14 + 4 * n)
    out = [None] * n
    for i in range(n):
        out[bone(i)] = (bone(parents[i]) if parents[i] >= 0 else parents[i], second[i], bytes(d[0x14 + 8 * n + 36 * i:][:36]))
    head = struct.pack('<2H', n, m) + b''.join(struct.pack('<%di' % n, *[o[k] for o in out]) for k in (0, 1)) + b''.join(o[2] for o in out)
    start = (0x10 + len(head) + 15) & ~15
    struct.pack_into('<I', d, 8, start)
    mesh = bytearray(d[mesh:])
    for strip in packets(mesh):
        for k, bones in strip:
            for j in range(bones):
                b = word(mesh, k + 28 + 32 * j)
                assert not b & 3
                struct.pack_into('<I', mesh, k + 28 + 32 * j, bone(b // 4) * 4)
    assert word(mesh, 0) == 3
    p, ends = 16, []
    for _ in range(3):
        p += word(mesh, p + 8) * 16
        ends.append(p)
    mesh = struct.pack('<I', 4) + bytes(mesh[4:ends[1]]) + struct.pack('<4I', word(mesh, 16), 0, 1, 0) + bytes(mesh[ends[1]:])
    return bytes(d[:0x10]) + head + b'\0' * (start - 0x10 - len(head)) + mesh


def motion(m):
    return tools.motion(m, [bone(i) for i in range(256)])


# The thumbs (20 and 21) sit 80 degrees further round on the hands of Samurai Warriors' bodies than on XL's; all else of the two bodies is alike. So XL's own motions that go into
# their files get the thumbs turned back; those everybody shares (file 0x7C8) are done by the game's hook at 0x1D79B0 with the same two matrices.
THUMBS = {20: ((0.175613, -0.943182, 0.282080), (0.968584, 0.216787, 0.121858), (-0.176084, 0.251818, 0.951620)), 21: ((0.175613, -0.943182, -0.282080), (0.968584, 0.216787, -0.121858), (0.176084, -0.251818, 0.951620))}


def turned(t, by):
    (sx, sy, sz), (cx, cy, cz) = [math.sin(v) for v in t], [math.cos(v) for v in t]
    r = ((cy * cz, cy * sz, -sy), (sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy), (cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy))
    m = [[sum(r[i][k] * by[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    return math.atan2(m[1][2], m[2][2]), -math.asin(max(-1, min(1, m[0][2]))), math.atan2(m[0][1], m[0][0])


def thumbs(m, near=0.03):
    """One of XL's motions for a body of Samurai Warriors. A curve is 2: one value, or A: pieces of five numbers (where it ends, then the four of a cubic from 0 to 1). A thumb that
    moves gets new pieces, straight ones, as long as every picture stays near enough (one for every third picture was up to 147 degrees off where it is quick, one for each picture
    made the files more than twice as large)."""
    if len(m) < 16:
        return m
    curves, o = [], 12
    while o + 4 <= len(m) and word(m, o):
        w = word(m, o)
        size = (w >> 16) // 4 * (5 if w >> 12 & 15 == 0xA else 1)
        curves.append((w, struct.unpack_from('<%df' % size, m, o + 4), m[o + 4:o + 4 + 4 * size]))
        o += 4 + 4 * size
    rest = m[o:]

    def value(w, v, t):
        begin = 0
        for i in range(0, len(v), 5) if w >> 12 & 15 == 0xA else ():
            if t <= v[i] or i + 5 >= len(v):
                u = min(1, (t - begin) / (v[i] - begin)) if v[i] > begin else 0
                return ((v[i + 1] * u + v[i + 2]) * u + v[i + 3]) * u + v[i + 4]
            begin = v[i]
        return v[0]

    made = {}
    for joint, by in THUMBS.items():
        was = {w >> 8 & 15: (w, v) for w, v, _ in curves if w & 0xFF == joint}
        if not all(c in was for c in range(3)):
            continue
        ends = [v[i] for w, v in (was[c] for c in range(3)) if w >> 12 & 15 == 0xA for i in range(0, len(v), 5)]
        times = sorted({0.0, max(ends), *ends, *[float(t) for t in range(int(max(ends)))]}) if ends else [0.0]
        turns = []
        for t in times:
            new = list(turned([value(*was[c], t) for c in range(3)], by))
            if turns:  # the same turn can be said in two ways: the one nearer to the last
                other = [new[0] + math.pi, math.pi - new[1], new[2] + math.pi]
                new = min(([v + 2 * math.pi * round((l - v) / (2 * math.pi)) for v, l in zip(way, turns[-1])] for way in (new, other)), key=lambda way: sum(abs(v - l) for v, l in zip(way, turns[-1])))
            turns.append(new)
        keep, i = [0], 0
        while i < len(times) - 1:
            j = i + 1
            while j + 1 < len(times) and all(abs(turns[i][c] + (turns[j + 1][c] - turns[i][c]) * (times[k] - times[i]) / (times[j + 1] - times[i]) - turns[k][c]) < near for k in range(i + 1, j + 1) for c in range(3)):
                j += 1
            keep.append(j)
            i = j
        times, turns = [times[k] for k in keep], [turns[k] for k in keep]
        for c in range(3):
            if len(times) == 1:
                made[joint, c] = struct.pack('<If', 4 << 16 | 2 << 12 | c << 8 | joint, turns[0][c])
            else:
                made[joint, c] = struct.pack('<I', (len(times) - 1) * 4 << 16 | 0xA << 12 | c << 8 | joint) + b''.join(
                    struct.pack('<5f', times[i + 1], 0, 0, turns[i + 1][c] - turns[i][c], turns[i][c]) for i in range(len(times) - 1))
    out = m[:12] + b''.join(made.get((w & 0xFF, w >> 8 & 15)) or struct.pack('<I', w) + raw for w, _, raw in curves) + bytes(4)
    return out + b'\0' * (-len(out) % 16)


def packed(ms):
    head = struct.pack('<%dI' % (len(ms) + 1), len(ms), *[len(m) for m in ms])
    return head + b'\0' * (-len(head) % 16) + b''.join(ms)


# ---------------------------------------------------------------- the moves

# XL's row <- SW1's
PLAN = {**{i: i for i in range(150, 158)}, 158: 161, 159: 164, 160: 167, 161: 170, 165: 174, 166: 175, 167: 176, 168: 177, 209: 178, 210: 179, 211: 180,
        190: 181, 191: 182, 192: 183, 193: 184, 194: 185, 195: 186, 196: 187, 197: 188, 203: 189, 198: 190, 199: 191, 200: 192,
        169: 197, 170: 211, 171: 212, 172: 198, 173: 199, 174: 211, 175: 212, 176: 219, 177: 220, 178: 221, 181: 200, 182: 211, 183: 212, 184: 222, 185: 223, 186: 224, 189: 202,
        204: 193, 205: 181, 206: 182, 207: 194, 208: 194}
NORMAL, TRUE, TOGETHER, RIDING = range(169, 173), range(173, 182), range(182, 190), range(204, 209)
LAST_SCANNED = 246  # the game goes through the rows from here down to find what a button does (0x1C44A0)


class Moves:
    def __init__(self, who):
        self.who, self.like = who, WHO[who].like
        self.style = struct.unpack('<16H', mem(0x32A776 + 32 * who, 32))
        self.a, self.m = rows(gets(self.style[0]), 32), rows(gets(self.style[1]))
        self.a += [bytes(32)] * 106
        self.sets = {k: parts(gets(self.style[k])) for k in (2, 3, 4, 5)}
        self.own, self.numbers = [], {}
        there = lambda r: 150 <= r < len(self.m) and any(self.m[r][:12])
        self.there = there
        self.source, self.kind = {}, {}
        for x, s in PLAN.items():
            if there(s):
                self.source[x] = s
        free = [i for i in [*range(215, 247), 162, 163, 164, 179, 180, 187, 188, 201, 202, 213] if i not in self.source]
        behind = [*range(247, 256)]
        self.of = {}  # SW1's row -> XL's, for the moves on foot and horse outside the Musou
        for x, s in self.source.items():
            if not (x in NORMAL or x in TRUE or x in TOGETHER or x in RIDING):
                self.of[s] = x

        def place(s, pressed=True):
            take = free if pressed or not behind else behind
            if not take:
                take = free or behind
            assert take, 'no row left for %d of %s' % (s, WHO[who].name)
            x = take.pop(0)
            self.source[x] = s
            return x

        # The Musou of SW1 is a state (host/dw4ce_swmoves.cpp): after the start (197) and a stance (216) he may do whatever he likes while his gauge runs out, faster than usual; as long as the
        # button is held come the slashes of the Musou: 211, then 212 and 213 to and fro, each cut off behind its blow; and when the gauge is empty the end (198) comes by itself. So
        # all of them go on here as they do there. The one two players do together stays XL's: to and fro by themselves until the button is let go
        self.next, self.after = {}, {}  # of XL's rows: what comes next, whom it follows
        self.extra, self.held, self.ends = {}, {}, {}
        for name, (start, stance, one, two) in {'normal': (169, 216, 170, 171), 'true': (173, 217, 174, 175)}.items():
            self.extra[name + ' stance'] = place(stance)
            third = self.extra[name] = place(213)
            self.next.update({start: self.extra[name + ' stance'], self.extra[name + ' stance']: 0})
            self.ends[two] = third  # with the gauge empty the third comes, and then the end (0x27B5FC)
            mine, todo = {211: one, 212: two, 213: third}, [211, 212, 213]
            while todo:  # most have only these three; of two (Okuni, Yoshimoto) the second follows itself, one of them goes through others on the way
                s = todo.pop(0)
                n = self.m[s][12]
                if there(n) and n not in mine:
                    mine[n] = self.extra['%s %d' % (name, n)] = place(n)
                    todo.append(n)
                self.next[mine[s]] = mine.get(n, 0)
            for s in (211, 212, 213):
                if word(self.a[s - 150], 8) == 0xFFFFFFFC:  # while the button is held
                    self.held[mine[s]] = mine.get(self.a[s - 150][12], 0)  # what it follows
        third, again = place(213), place(self.source[184])
        self.extra.update({'together': third, 'together end': again})
        self.next.update({182: 183, 183: 183 if self.a[212 - 150][12] == 212 else third, third: 183})
        self.after[184], self.after[again], self.next[again] = 183, third, None
        self.extra['riding stance'] = place(214)
        self.next.update({172: 0, 176: 177, 177: 178, 178: 181, 181: 0, 184: 185, 185: 186, 186: 189, 189: 0})
        self.next[self.extra['together end']] = 185
        self.next.update({204: self.extra['riding stance'], self.extra['riding stance']: 78, 205: 206, 206: 205, 207: 78, 208: 78})
        # what the others go on in, and what follows them by a button
        todo = sorted(self.of)
        done = set(range(181, 225)) - {181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 192}
        while todo:
            s = todo.pop(0)
            n = self.m[s][12]
            if there(n) and n not in self.of and n not in done:
                self.of[n] = place(n, self.pressed(n))
                todo.append(n)
            for t in range(150, len(self.m)):
                if there(t) and t not in self.of and t not in done and self.pressed(t) and self.a[t - 150][12] == s:
                    self.of[t] = place(t)
                    todo.append(t)
        self.left = [t for t in range(150, len(self.m)) if there(t) and t not in self.of and t not in set(self.source.values())]
        self.free = free + behind
        # which row of XL's something belongs to, for what goes by the number there
        self.base = {x: x for x in range(150, 212)}
        for x in self.source:
            if x >= 213 or x in (162, 163, 164, 179, 180, 187, 188, 201, 202):
                self.base[x] = self.root(x)
        kinds = {'normal': 171, 'true': 175, 'together': 183, 'together end': 184, 'normal stance': 169, 'true stance': 173, 'riding stance': 204}
        for name, x in self.extra.items():
            self.base[x] = kinds.get(name) or kinds[name.split()[0]]
        self.level = {}
        for x in self.source:
            b = self.base[x]
            self.level[x] = 4 if b in NORMAL else 8 if b in TRUE else 0x400000 if b in TOGETHER else 0x404 if b in RIDING else 0
        self.used = sorted({self.a[s - 150][29] for x, s in self.source.items() if self.a[s - 150][29] != 0xFF})
        for u in self.used:
            n = self.thing(u)[0x2E]
            if word(self.thing(u), 0x20) & 0x400 and n and n not in self.used:
                self.used.append(n)
        assert len(self.used) <= MOST_THROWN, len(self.used)
        self.number = {u: FIRST_THROWN + k for k, u in enumerate(self.used)}

    def pressed(self, s):
        return word(self.a[s - 150], 8) != 0

    def root(self, x):
        """The row with a number of its own in XL that this one comes from."""
        s, seen = self.source[x], set()
        while s not in seen:
            seen.add(s)
            f = self.a[s - 150][12]
            before = f if self.pressed(s) and self.there(f) else next((t for t in range(150, len(self.m)) if self.there(t) and self.m[t][12] == s and t != s), None)
            if before is None:
                return x
            y = self.of.get(before)
            if y is not None and y in range(158, 162):
                return y
            s = before
        return x

    def motion_number(self, r):
        b, n = r[7], r[8]
        key = (H, n) if b & 0x20 else (3, n - 129) if n >= 129 else (4, n) if b & 0x80 else (B, n)
        if key not in self.numbers:
            self.numbers[key] = len(self.own)
            self.own.append(motion(self.sets[key[0]][key[1]]))
        return 129 + self.numbers[key]

    def kept(self, r):
        """A row of the officer of XL he is modelled on. Byte 15 says which file its motion is in: bit 0 the one of the weapon's kind ('own'), bit 2 the player's; without either a number
        from 129 on is in 'second', where his own are. So what such a row needs from there is put behind them."""
        if r[15] & 7 or r[4] < 129:
            return r
        key = 'XL', r[4]
        if key not in self.numbers:
            self.numbers[key] = len(self.own)
            self.own.append(thumbs(parts(getx(xl_style(self.like)[1]))[r[4] - 129]))
        return r[:4] + bytes([129 + self.numbers[key]]) + r[5:]

    def go(self, x, n):
        if x in self.next:
            return self.next[x] or 0
        if self.dashes(self.source[x]):
            return x  # he runs on until dw4ce_swmoves.cpp ends it
        if n == self.source[x] and self.source[x] not in (176, 179):
            return 0  # waits there for another button for ever; XL would never leave it
        if n < 150:
            return {13: 13, 87: 78}.get(n, 0)
        return self.of.get(n, 0)

    def move(self, x):
        if x < 150 or x in (212, 214) or x == 213 and x not in self.source:
            return self.kept(XM[self.like][x])
        if x not in self.source:
            return bytes(12) + b'\xff\xff\0\0'
        r = self.m[self.source[x]]
        f = word(r, 0)
        if x in (210, 211):  # (209, the charge in the air, keeps its own: the motion lifts him, XL's would give him a push)
            f = word(XM[self.like][x], 0)
        elif self.level[x] and x not in RIDING:
            f = word(XM[self.like][self.base[x]], 0)
        elif x in RIDING or x == self.extra['riding stance']:
            f = word(XM[self.like][self.base[x]], 0)
        sound = self.sounds.get(r[14], SOUND.get(r[14], 1))
        if self.level[x] == 8 and self.base[x] != 173:
            sound = FIRE
        elif self.level[x] == 0x400000:
            sound = LIGHTNING
        return struct.pack('<I', f) + bytes([self.motion_number(r), 0, 0, 0, self.go(x, r[12]), r[13] if x not in self.next else 0, sound & 0xFF, sound >> 8, r[15], 0, 0, 0])

    def dashes(self, s):
        return self.there(s) and word(self.m[s], 4) & 0x44 == 0x44

    def steps(self):
        """For each of XL's rows what SW1 knows of it and XL has no place for (dw4ce_swmoves.cpp), eight bytes: what it is (1 he runs forward, until the time is up or he strikes, 2 that time
        begins with it, 4 other attacks and the Musou may follow it, 8 comes while the button of the Musou is held, 10 and 20 the second and third slash, 40 always cut off behind its blow, 80 his
        stance behind the start, when the sign comes),
        how long he runs, what it follows, which row comes behind the running, and how fast the attack itself carries him forward (0x1EDC08): 1 as fast as he runs, 2 20, 3 as he runs and 3, at
        most 20; and 1 if the way of this move is not added when he goes on into its own next, which begins from there (0x14FFB0); what comes with the gauge
        empty, before the end."""
        out = b''
        for x in range(256):
            if x not in self.source:
                out += bytes(8)
                continue
            s = self.source[x]
            f0, f, g, h = word(self.m[s], 0), word(self.m[s], 4), word(self.a[s - 150], 0), word(self.a[s - 150], 4)
            what = (1 if self.dashes(s) else 0) | (2 if f & 0x100 else 0) | (4 if g & 0x400000 else 0) | (8 if x in self.held else 0)
            what |= (0x10 if s == 212 else 0x20 if s == 213 else 0) if self.base[x] in NORMAL or self.base[x] in TRUE else 0x40 if x in (182, 183, self.extra['together']) else 0
            what |= 0x80 if 214 <= s <= 218 else 0
            out += bytes([what, 90 if h & 0x800000 else 60 if h & 0x400000 else 30, self.held.get(x, 0), self.of.get(174, 0), (1 if h & 0x40 else 2 if h & 0x80 else 3 if h & 0x100 else 0) if f0 & 0x80 else 0, 1 if f & 0x8000 else 0, self.ends.get(x, 0), 0])
        return out

    def hands(self, t):
        """What is in his hands. SW1's table of the weapons has three pairs of models (left, right) and the bones they go to (0x23A800): the first is the usual one, the third for
        the moves with the bit 1 of byte 7: Mitsuhide's sheath in the hand instead of at his hip, Goemon's, Oichi's and Hanzo's weapon stretched, Yoshimoto's ball gone, Ina's
        arrow on the string. Only Noh has a model of her own beside them (0x144CF8: 48 + level, both hands): with bit 5 of byte 6, or in the attack from one picture to another.
        Gives for each of the three states and each hand (right, left) which model (0 none, 1 the right one, 2 the left one, 3 the third) and its bone; and for each move:
        1 the third pair, between which pictures Noh's blades, and what of the cord and the back piece is to be seen."""
        which = {0xFF: 0, t[1]: 1}
        if t[0] != 0xFF and t[0] != t[1]:
            which[t[0]] = 2
        place = lambda m, at: (which.get(m, 3), bone(at) if m != 0xFF else 0)
        states = [place(t[1], t[12]), (2, bone(t[11])) if t[0] != 0xFF else (0, 0), place(t[5], t[14]), place(t[4], t[13]), (3, 32), (3, 33)]
        if t[4] == t[0] != 0xFF:
            states[3] = 2, bone(t[13])
        out = b''.join(bytes(s) for s in states)
        for x in range(256):
            s = self.source.get(x, 0) if x >= 150 else 0  # standing, running: all alike
            r = self.m[s]
            a = self.a[r[9]]
            f = word(a, 4)
            blades = (0, a[0x11] if f >> 31 else 254) if r[6] & 0x20 else (a[0x10], a[0x11] if f >> 31 else 254) if f >> 30 & 1 else (255, 0)
            g = word(self.a[s - 150], 4) if s >= 150 else 0
            ring = 0 if not g >> 28 & 1 else 2 if g >> 22 & 1 else 3 if g >> 23 & 1 else 1  # the ring that closes round him (0x24BF60), how large
            out += bytes([r[7] >> 1 & 1, *blades, word(r, 4) >> 20 & 1 | (word(r, 4) >> 12 & 3) << 1 | ring << 4])  # 1 nothing on the back, 2 and 4 a cord (0x239B20), from 10 on the ring
        return out

    def joints(self):
        """Which motion his weapon makes with each move. Those everybody has are found by the motion of the body."""
        if self.who not in JOINTS:
            return bytes(256)
        number = [word(r, 8) for r in rows(gets(JOINTS[self.who][0]))]
        common = {}
        for s in range(150):
            r = self.m[s]
            if number[s] and not r[7] & 0x80:
                common[H if r[7] & 0x20 else B, r[8]] = number[s]
        out = bytearray(256)
        for x in range(256):
            if x in self.source:
                out[x] = number[self.source[x]]
            else:
                r = XM[self.like][x]
                if not r[15] & 7 and r[4] < 129:
                    out[x] = common.get(BASE.get(r[4]), 0)
        return bytes(out)

    # ------------------------------------------------------------ the attacks

    def usual(self, x, what, enough=0.6):
        b = self.base.get(x)
        if b is None:
            return None
        v, share = often([what(XA[c][b - 150]) for c in range(42) if any(XM[c][b][:4])] or [None])
        return v if share >= enough else None

    @staticmethod
    def blow(d):
        """What is the same for a blow and for a thing thrown."""
        r = bytearray(32)
        r[0x0C:0x18] = d[16:28]
        for k in (0x11, 0x15):
            r[k] = HITS.get(r[k], 17) if r[k] else 0
        r[0x0B], r[0x18] = d[15], EFFECT.get(d[28], 5)
        return r

    def attack(self, x):
        if x in (212, 214) or x == 213 and x not in self.source:
            return XA[self.like][x - 150]
        if x not in self.source:
            return bytes(9) + b'\xff' + bytes(3) + b'\xff\xff' + bytes(8) + b'\0\xff\xff\xff' + bytes(5)
        d = self.a[self.source[x] - 150]
        r = self.blow(d)
        flags = flags_of(word(d, 0))
        flags = flags & 0xFDE3 | self.level[x] | (self.usual(x, lambda a: word(a, 4) & 0x429080, 0.45) or 0)
        if word(d, 0) & 0x800000:  # it begins with the first picture of its blow and ends with the last (0x14E14C, 0x153AD8); XL knows that too, by the same bit (0x1C0190, 0x1C4F90)
            flags |= 0x800000
        if self.level[x] == 0x400000:
            flags |= 0x4000 | 0x200
            flags &= ~0xC
        button = word(d, 8)
        follows = d[12]
        r[8] = 0xFF if follows == 0xFF and button else self.of.get(follows, 0) if follows >= 150 else 0  # 0xFF: after none at all (the fifth of Okuni, whose string ends before it)
        if self.level[x] and x in self.after:
            button, r[8] = 0xFFFFFFFC, self.after[x]
        elif self.level[x]:
            button = 4 if x in (169, 173, 204) else 0  # what comes while the button is held, and the end, dw4ce_swmoves.cpp starts
        elif button == 0xFFFFFFFC:
            button = 0
        if x in (209, 210, 211):
            flags, button, r[8] = word(XA[self.like][x - 150], 4) | flags_of(word(d, 0)) & 0x800, word(XA[self.like][x - 150], 0), XA[self.like][x - 150][8]
        r[9] = d[13]
        thrown = d[29] != 0xFF
        r[0x0A] = half(d[14] & 15) | half(d[14] >> 4) << 4
        strong = self.usual(x, lambda a: a[0x0B])
        if strong:
            r[0x0B] = strong
        elif r[0x0B]:
            r[0x0B] += 2
        r[0x16] = SHOUTS.get(x, CRY.get(r[0x16], 1))
        r[0x1A], r[0x1B] = 0xFF, 0xFF
        if flags & 0x20000:
            r[0x1B] = self.usual(x, lambda a: a[0x1B]) or 0
        if thrown:
            r[0x1A] = self.number[d[29]]
            flags |= 0x40000
        struct.pack_into('<2I', r, 0, button, flags)
        return bytes(r)

    # ------------------------------------------------------------ what they throw: file 2191, 48 bytes each

    def thing(self, u):
        return THINGS[u * 48:][:48]

    def thrown(self):
        """XL's rows; in the four bytes it does not read stands how Samurai Warriors begins a thing (0x158B30): 1 along the bone, 2 out of the cannon on the back, how far away, turned how
        much, how steep."""
        out = []
        for u in self.used:
            d = self.thing(u)
            r = self.blow(d)
            f, g = word(d, 0), word(d, 0x20)
            hits = d[0x18 + 4] != 0xFF
            burns = d[30] if d[30] in (1, 2) and (f & 0x20018) else 0  # fire and lightning have the same numbers in both (0x15CDB0); 6 and 7 have nothing like them in XL
            r[0x1B] = burns
            struct.pack_into('<I', r, 4, f & 0xD8000000 | flags_of(f) & 0xC | (0x20000 if burns else 0))
            new = g & 0xF | (0x10 if g & 0x20 else 0) | (0x20 if g & 0x80 else 0) | (0x40 if hits else 0) | (0x80 if g & 0x1000 else 0) | (0x200 if g & 0x400 else 0) | (0x400 if g & 0x800 else 0)
            follow = self.number.get(d[0x2E], 0) if g & 0x400 else 0
            r += struct.pack('<I', new) + d[0x24:0x2A] + bytes([d[0x2B], follow]) + bytes([0x80 | (g >> 21 & 3), d[0xC], d[0x2A], d[0x2B]])
            out.append(bytes(r))
        return out

    def throws(self, x):
        d = self.a[self.source[x] - 150] if x in self.source else b'\xff' * 32
        if d[29] == 0xFF:
            return bytes(8)
        bones = []
        for side, h in enumerate((d[14] & 15, d[14] >> 4)):
            if h:
                bones.append(32 + side if h in (1, 8) else bone(PART[h - 2] + side) if h < 6 else bone(PART[h - 2]))
        assert bones
        return bytes([self.number[d[29]], len(bones)] + bones + [0] * (6 - len(bones)))


THINGS = gets(2191)
PART = mem(0x35CCF0, 7)  # which bone each of the numbers from 2 on means: hand, elbow, foot, knee, breast, head, weapon


def half(h):
    return 0 if not h else 1 if h in (1, 8) else min(h, 6)


# ---------------------------------------------------------------- how strong they are, what they have

def record(who, body_, kind):
    r = bytearray(rows(getx(0xC1)[4:], 24)[WHO[who].like])
    r[4], r[6], r[0x15] = body_, STYLE, kind
    return bytes(r)


# A cord on a weapon (0x2D2A00, for the moves whose row says so): 2 from the bone 24 to the bone 25, 3 (Hanzo) from one hand to both ends of his weapon; its colour, how wide it is
# (half), and how far from the bones it begins and ends (or where that stands for each level). All of them are round, without a picture
CORDS = {4: (2, (0x32, 0x24, 0x18), 1.5, (0x3338D4, 8), (0x3338D0, 8)), 6: (2, (0x40, 0x34, 0x37), 1.0, 16.0, 14.0), 13: (3, (0x28, 0x28, 0x32), 1.0, (0x333904, 8), (0x333900, 8)),
         15: (4, (0x39, 0x26, 0x39), 1.5, (0x333930, 4), 0.0)}
# Weapons with joints of their own, Okuni's umbrella and Hideyoshi's staff (0x23CB78): which motion they make with a move (256 rows, +8), and the motions, for each level of the weapon.
# 4 above is a cord from the end of each of the three pieces of the staff to the next
UMBRELLA = {7: 2982}  # its cloth has pictures of its own, one for each level
JOINTS = {7: (2473, [2472] * 6), 15: (2527, [2522, 2523, 2524, 2525, 2526, 2526])}
# What somebody carries on the back (0x237DA0): Goemon's cannon, and a piece each of Ranmaru and Ina. Six of each in the table at 0x32CA50 (model, picture)
BACKS = {4: 0, 14: 7, 18: 13}


def jointed(model, motions, at):
    """For dw4ce_dw5.cpp: how many joints and motions, where the joints begin, the bone they hang on, where each motion begins; then for each joint the one it hangs on, how it is turned
    and where it is."""
    n = word(model, 0x10) & 0xFFFF
    parents = struct.unpack_from('<%di' % n, model, 0x14)
    assert all(-1 <= p < n for p in parents) and parents[0] == -1 and n <= 20
    ms = [tools.motion(m, list(range(256))) for m in parts(motions)]
    first = (16 + 4 * len(ms) + 15) & ~15
    joints = b''.join(struct.pack('<i6f', p, *struct.unpack_from('<3f', model, 0x14 + 8 * n + 36 * i), *struct.unpack_from('<3f', model, 0x14 + 8 * n + 36 * i + 24)) for i, p in enumerate(parents))
    joints += b'\0' * (-len(joints) % 16)
    places, to = [], first + len(joints)
    for k, m in enumerate(ms):
        ms[k] = m + b'\0' * (-len(m) % 16)
        places.append(to + 4 if m else places[0])  # how many tracks, how long, the tracks
        to += len(ms[k])
    return struct.pack('<4I', n, len(ms), first, at) + struct.pack('<%dI' % len(ms), *places).ljust(first - 16, b'\0') + joints + b''.join(ms)


def fingers():
    """How the fingers (26 to 45, two joints each) rest in a motion that says nothing about them (0x23CB28), in the order of XL's: 20 to 31, 35 to 42."""
    hangs = {bone(26 + i): mem(0x3267F0 + 16 * i, 12) for i in range(20)}
    assert sorted(hangs) == [*range(20, 32), *range(35, 43)]
    return b''.join(hangs[i] for i in sorted(hangs))


def picture_of(d):
    """A picture of a body ("tm3 ") as one of the weapons."""
    w, h = struct.unpack_from('<2I', d, 4)
    dots, head = d[0xA0:0xA0 + w * h], bytearray(gets(2776)[:0x40])
    struct.pack_into('<IIIHH', head, 0x10, 0x30 + len(dots) + 1024, 1024, len(dots), 0x30, 256)
    struct.pack_into('<2H', head, 0x24, w, h)
    return bytes(head) + dots + d[0xA0 + w * h + 0x70:][:1024]


HEAD = 6892 + 4 + 48 + 4 * 560 + 16 * 49 + HANDS + 256 * 8 + 12 * 32  # as dw4ce_dw5.cpp has it
LEVELS = (0, 1, 3, 5)  # of SW1's six weapons, those that are one of our four


def items(who, table):
    x = getx(0x915)
    r = bytearray(x[WHO[who].like * 176:][:176])
    for level in range(11):
        t = table[who * 6 + LEVELS[min(level // 3, 3)]]
        r[level * 16], r[level * 16 + 1] = MODEL if t[0] != 0xFF else 0xFF, MODEL if t[1] != 0xFF else 0xFF
        r[level * 16 + 3] = 3 if t[0] != 0xFF and t[1] != 0xFF else 0
    return bytes(r)


# Where the face is in the bust of the select screen (files 4981 on, 320 x 448)
FACE = ((170, 205), (172, 195), (170, 195), (178, 195), (182, 195), (176, 215), (166, 190), (166, 190), (178, 205), (168, 190), (168, 200), (158, 190), (180, 190), (170, 185), (164, 215),
        (166, 215), (166, 200), (176, 200), (170, 195))


# What they say in a battle: file 10, second part, a list for each voice (the 19 come first), 36 occasions of which 0 to 17 are for everybody and the rest for a lord of their own.
# Which of XL's 47 occasions each belongs to goes by what is said. The last is the answer to a challenge. The recordings lie one behind the other in the .ANS, each from a sector of its own
# on, 22,050 Hz: line n is the (7989 + n)th that begins there with silence (sw1/vcorr.py: the lengths of texts and recordings go together for all of them)
SAYS = (2, 13, 15, 0, 10, 10, 11, 12, 14, 3, 9, 8, 5, 4, 15, 14, 6, 7, 4,
        17, 17, 17, 17, 11, 11, 11, 1, 12, 15, 0, 0, 15, None,
        16, 15, 16, 15, 15, 15, 15, 16, 15, 7, 1, 1, 15, 1,
        15)
FIRST_SECTOR = 216898  # of the recordings: where the first line begins
INSTEAD = {0: (6,), 1: (11,), 2: (13,), 4: (5,), 5: (4,), 15: (16, 11), 16: (15, 13, 11)}  # not all have all of them


def says(who):
    d = gets(10)
    part = word(d, 12)
    own = part + word(d, part + 8 * who)
    out = []
    for k, n in enumerate(SAYS):
        text = b''
        for m in (n,) + INSTEAD.get(n, ()) if n is not None else ():
            text = d[own + word(d, own + 4 + 4 * m):].split(b'\0')[0]
            if b'@' in text:
                break
        if b'@' not in text:
            out.append((b'', None))
            continue
        text, number = text[2:].rsplit(b'@', 1)
        if k < len(SAYS) - 1:
            text = b'54\x1bC%d%%s\x1bR "%s"' % (1 if k >= 33 else 3, text)
        out.append((text, int(number)))
    return out


def recording(number, starts=[], far=[FIRST_SECTOR]):
    """They lie one behind the other: each begins with 16 zero bytes and something behind them, on a sector of its own."""
    while len(starts) < number + 2:
        d = archive(far[0] * SECTOR, 2048 * SECTOR)
        starts += [far[0] + i for i in range(len(d) // SECTOR) if d[i * SECTOR:i * SECTOR + 16] == bytes(16) and d[i * SECTOR + 16:i * SECTOR + 32] != bytes(16)]
        far[0] += 2048
    a, b = starts[number], starts[number + 1]
    d, k = archive(a * SECTOR, (b - a) * SECTOR), 0
    while k + 32 < len(d) and not d[k + 1] & 1:
        k += 16
    return d[:k] + d[k:k + 1] + b'\1' + d[k + 2:k + 16] + b'\x00\x07' + b'\x77' * 14  # it ends as XL's and DW5's do: without the 1 the box with the words never goes


def face_of(who):
    faces = gets(9)
    face = Image.read(faces, pictures_in(faces)[who * 4])
    assert (face.w, face.h) == (64, 72)
    return face


def bust_of(who):
    """The bust of the select screen, to be put into a picture of any size: how wide and high that is, where the face shall be, over how many dots it fades out at the sides and below, how large"""
    d = gets(4981 + who)
    bust = Image.read(d, pictures_in(d)[0])
    assert (bust.w, bust.h) == (320, 448)
    thick = bytes([max(0, min(255, round((a - 90) * 255 / 165))) for a in range(256)])  # dark rays go out from everybody there, thinner than this: they belong to that screen
    bust.dots[3::4] = bytes(bust.dots[3::4]).translate(thick)
    fx, fy = FACE[who]

    def place(w, h, x, y, side, below, times):  # their heads are larger in these pictures than those of the 42
        im, big = scaled(bust, round(320 * times), round(448 * times)), Image(w, h)
        x0, y0 = round(x - fx * times), round(y - fy * times)
        first, last = max(0, x0), min(w, x0 + im.w)
        ramp = lambda d_, over: max(0.0, min(1.0, d_ / over))
        across = [ramp(k - first, side) * ramp(last - 1 - k, side) for k in range(first, last)]
        for line in range(max(0, y0), min(h, y0 + im.h)):
            at = 4 * ((line - y0) * im.w + first - x0)
            piece, down = im.dots[at:at + 4 * (last - first)], ramp(h - 1 - line, below)
            piece[3::4] = bytes([round(a * v * down) for a, v in zip(piece[3::4], across)])
            big.dots[4 * (line * w + first):4 * (line * w + last)] = piece
        return big
    return place


def pictures(who, name):
    """Dot for dot on 640 x 448, as XL has them: the portrait of the menus and of the life bar (file 9, 64 x 72, four expressions for each), the bust of the select screen for the painting there
    and for the one of the other screens, and the pictures of the weapons (file 27, six for each, 112 x 80)."""
    face, place = face_of(who), bust_of(who)
    small = b''.join(numbers(Image(64, 80, bytearray(4 * 64 * 6) + face.dots + bytearray(4 * 64 * 2)))) * 2
    big = place(448, 336, 235, 114, 24, 44, 0.82)
    a = bytes(big.dots[3::4])
    for k in range(3):
        big.dots[k::4] = bytes([(v * t + 127) // 255 for v, t in zip(big.dots[k::4], a)])
    small += bytes(big.dots) + name

    frame = getx(8)[:55 * SECTOR]  # XL's own of the same size, only the dots and the colours are other ones
    q, w, h, _, hs, size, cs, _ = pictures_in(frame)[0]
    assert (w, h, size, cs) == (288, 384, 288 * 384, 1024)
    colours, dots = numbers(place(288, 384, 144, 150, 20, 50, 0.86))
    large = frame[:q + hs] + dots + colours + frame[q + hs + size + cs:]

    d, frame, out, mine = gets(27), getx(6)[:8 * SECTOR], [], []
    for level in LEVELS:
        p = Image.read(d, pictures_in(d)[who * 6 + level])
        assert (p.w, p.h) == (112, 80)
        mine.append(p.on((11, 10, 9)).cut(0, 2, 112, 77))
    for p in mine:
        colours, dots = numbers(scaled(p, 144, 96))
        out.append(frame[:0x40] + dots + colours + frame[0x40 + len(dots) + len(colours):])
    pack = bytearray(getx(7)[:97 * SECTOR])
    shown = [numbers(scaled(p, 240, 160)) for p in mine]
    for k, p in enumerate(pictures_in(pack)):
        colours, dots = shown[min(k, 3)]
        assert p[1:3] == (240, 160)
        pack[p[0] + p[4]:p[0] + p[4] + len(dots) + 1024] = dots + colours
    return small, large, out + [bytes(pack)]


def weapon_names(who):
    names = []
    for level in LEVELS + LEVELS[-1:]:
        a = struct.unpack('<I', mem(0x3291E0 + (who * 6 + level) * 4, 4))[0]
        names.append(mem(a, 24).split(b'\0')[0].ljust(24, b'\0'))
    return b''.join(names)


def build(who, folder, lettering):
    w, j = WHO[who], who
    first_file, body_, kind = FIRST_FILE + NUMBERED * j, FIRST_BODY + j, FIRST_KIND + j
    files, numbers = [], {}

    def add(name, data):
        numbers[name] = first_file + len(files)
        files.append(data)
    n = lambda name: numbers[name]

    cloths, stands = [], None
    for c in (0, 1):
        r = struct.unpack('<8H', mem(0x32A2A0 + 16 * (19 * c + who), 16))
        d = gets(r[0])
        cloths.append(struct.unpack_from('<2H', d, 0x10)[1] - 63)
        add('body %d' % c, body(d)), add('sheet %d' % c, gets(r[2])), add('small %d' % c, gets(r[3]))
        stands = r[5]
    add('stands', gets(stands))  # how his face moves: its joints are counted from the first of the face (46), so they are not the ones of the body
    moves = Moves(who)
    count = collections.Counter(moves.m[s][14] for x, s in moves.source.items() if x >= 150 and moves.m[s][14])
    moves.voice, moves.sounds = voice(who, [n for n, _ in count.most_common()])
    add('moves', b''.join(moves.move(i) for i in range(256)))
    add('attacks', b''.join(moves.attack(i) for i in range(150, 256)))
    like = xl_style(w.like)
    base = [thumbs(m) for m in parts(getx(like[0]))]
    long = base[LOCKED][8:12]
    for x, (s, k) in BASE.items():
        if k < len(moves.sets[s]) and len(moves.sets[s][k]) > 16:
            base[x] = motion(moves.sets[s][k])
            if x == LOCKED:
                base[x] = base[x][:8] + long + base[x][12:]
    add('base', packed(base)), add('second', packed(moves.own)), add('own', packed([thumbs(m) for m in parts(getx(like[4]))])), add('player', packed([thumbs(m) for m in parts(getx(like[5]))]))
    assert len(moves.own) <= 126, len(moves.own)
    table, hulls = rows(gets(2777)), gets(2778)
    model = lambda m: gets(struct.unpack('<H', mem(0x310400 + 2 * m, 2))[0])
    right, left, picture, boxes, third, ends, backs, joints = [], [], [], [[], []], [], b'', [[], []], []
    for k, level in enumerate(LEVELS):
        t = table[who * 6 + level]
        both = [m for m in (t[1], t[0]) if m != 0xFF]
        more = [m for m in t[4:6] if m not in (t[0], t[1], 0xFF)][:1]
        if who in CORDS:
            _, colour, wide, *places = CORDS[who]
            converted, pic, spot = tools.weapon([model(m) for m in both + more], gets(2776), colour)
            ends += struct.pack('<5f', *[p if isinstance(p, float) else struct.unpack('<f', mem(p[0] + level * p[1], 4))[0] for p in places], wide, *spot)
        else:
            converted, pic = tools.weapon([model(m) for m in both + more], gets(2776))
            ends += bytes(20)
        if who in UMBRELLA:
            converted = [model(m) for m in both + more]
            add('back picture %d' % k, picture_of(gets(UMBRELLA[who] + level)))
        if who in JOINTS:
            assert t[0] == 0xFF
            add('joints %d' % k, jointed(model(t[1]), gets(JOINTS[who][1][level]), bone(0x19 if t[7] == 1 else 0x18)))
        joints.append(n('joints %d' % k) if who in JOINTS else 0)
        if who in BACKS:
            m, p = struct.unpack('<2H', mem(0x32CA50 + (BACKS[who] + level) * 4, 4))
            add('back %d' % k, gets(m)), add('back picture %d' % k, picture_of(gets(p)))
        for out, name in zip(backs, ('back %d', 'back picture %d')):
            out.append(n(name % k) if who in BACKS or who in UMBRELLA and out is backs[1] else 0)
        if more:
            add('weapon 2 %d' % k, converted.pop())
        third.append(n('weapon 2 %d' % k) if more else 0)
        converted = dict(zip([s for s, m in ((1, t[1]), (0, t[0])) if m != 0xFF], converted))
        for side, out in ((1, right), (0, left)):
            if side in converted:
                add('weapon %d %d' % (side, k), converted[side])
                out.append(n('weapon %d %d' % (side, k)))
            else:
                out.append(0)
        add('weapon picture %d' % k, pic)
        picture.append(n('weapon picture %d' % k))
        for side, m in ((0, t[1]), (1, t[0])):
            other = m if m != 0xFF else both[0]
            boxes[side].append(hulls[other * 48 + (24 if m == 0xFF or len(both) == 1 and side else 0):][:24].ljust(24, b'\0'))  # Mitsuhide's scabbard has none: it does not hit
    head_of_cries, sounds = moves.voice
    add('cries', head_of_cries), add('sounds', sounds)
    small, large, shown = pictures(who, lettering)
    for name, data in zip(('portrait', 'painting', 'weapon 0', 'weapon 1', 'weapon 2', 'weapon 3', 'weapons'), [small, large] + shown):
        add(name, data)
    texts, said = b'\0', b''
    for k, (text, number) in enumerate(says(who)):
        if number is None:
            said += bytes(4)
            continue
        if 'said %d' % number not in numbers:
            add('said %d' % number, recording(number))
        said += struct.pack('<2H', len(texts), n('said %d' % number))
        texts += text + b'@%04d\0' % k  # the number of the line comes when he speaks: it goes by the player (dw4ce_dw5.cpp)
    assert len(texts) <= ALL_TEXTS and len(files) <= NUMBERED, (len(texts), len(files))

    looks = [(n('sheet %d' % c), n('small %d' % c), NOTHING) for c in (0, 0, 1, 1, 0, 0)]  # a body has two looks in XL: the second costume is look 2
    row = struct.pack('<26H', *[v for c in (0, 1, 0) for v in (n('body %d' % c), NOTHING)], *[v for l in looks for v in l], n('stands'), 0)
    swings = b''
    for c in (0, 1):  # 160 bytes each in SW1, 144 in XL
        s = gets(2192)[160 * (19 * c + who):][:160]
        assert s[0x93] in (cloths[c], 0) and s[0x90:0x93] == b'\x00\x2e\x3f', s[0x80:].hex(' ')
        swings += s[:0x84] + s[0x8C:0x98]
    x = bytearray(xl.elf[XL_STYLES + 20 * w.like:][:20])
    x[0], x[3], x[4], x[5] = kind, body_, STYLE, STYLE
    struct.pack_into('<6h', x, 8, *[n(k) for k in ('base', 'second', 'moves', 'attacks', 'own', 'player')])

    thrown = moves.thrown()
    head = struct.pack('<4I', MAGIC, VERSION, first_file, len(files)) + w.name.encode().ljust(24, b'\0') + bytes([who, 0, w.duel, 62, w.woman, len(thrown), 2, 9])
    head += record(who, body_, kind) + row + swings + bytes(x) + items(who, table)
    head += struct.pack('<12H', *right, *left, *picture) + b''.join(boxes[0]) + b''.join(boxes[1])
    head += b''.join(thrown).ljust(MOST_THROWN * 48, b'\0') + bytes(LOOKS.get(u, ARROW if not word(moves.thing(u), 0x20) & 0x1008 else WAVE) for u in moves.used).ljust(MOST_THROWN, b'\xff')
    head += b''.join(moves.throws(i) for i in range(150, 256))
    head += struct.pack('<6H', n('cries'), n('sounds'), *COUNTS, 0) + said + texts.ljust(ALL_TEXTS, b'\0') + weapon_names(who)
    head += struct.pack('<8H', *[n(k) for k in ('portrait', 'painting', 'weapon 0', 'weapon 1', 'weapon 2', 'weapon 3', 'weapons')], 0)
    head += bytes([CORDS[who][0] if who in CORDS else 0]) + bytes(3 + 48 + 4 * CORD_SIZE) + struct.pack('<4H', *third) + moves.hands(table[who * 6]) + ends + struct.pack('<8H', *backs[0], *backs[1]) + struct.pack('<4H', *joints) + moves.joints() + fingers() + moves.steps() + gets(3073 + who)[:12 * 32]  # the last: where the camera goes in the scene of the true Musou (0x51BE80)
    assert len(head) == HEAD, (w.name, len(head))
    begin = (len(head) + len(files) * 8 + SECTOR - 1) // SECTOR
    places, data = b'', []
    at = begin
    for f in files:
        places += struct.pack('<2I', at, len(f))
        data.append(f + b'\0' * (-len(f) % SECTOR))
        at += len(data[-1]) // SECTOR
    head += places
    with open(os.path.join(folder, 'sw1_%02d.bin' % who), 'wb') as f:
        f.write(head + b'\0' * (-len(head) % SECTOR) + b''.join(data))
    return '%s: %d files, %.1f MB' % (w.name, len(files), at * SECTOR / 1e6)


def empires_pictures(who):
    """What Empires shows of an officer besides: beside the life bar (56 x 64, three sectors) and when he speaks on the map (192 x 256, 25 sectors)."""
    def file(im, sectors):
        colours, dots = numbers(im)
        head = b'TIM2' + struct.pack('<BBHQ', 4, 0, 1, 0) + struct.pack('<IIIHHBBBBHH', 48 + len(dots) + len(colours), len(colours), len(dots), 48, 256, 0, 1, 3, 5, im.w, im.h) + bytes(24)
        return (head + dots + colours).ljust(sectors * SECTOR, b'\0')
    face = face_of(who).cut(4, 3, 60, 67)
    for y in range(64):  # as theirs, it comes out of nothing at the sides
        for x in range(4):
            for at in (4 * (y * 56 + x) + 3, 4 * (y * 56 + 55 - x) + 3):
                face.dots[at] = face.dots[at] * (x + 1) // 5
    return file(face, 3) + file(bust_of(who)(192, 256, 98, 84, 14, 40, 0.58), 25)


# What they say in Empires when they lead an army (37 occasions there, block 5 of its file 83, and XL asks for none of them) and on the map (23). File 10 has nothing for most of these, but each of them says some hundred
# things in the stages: in files 455 to 639 (they begin with 5), command 1 of an event is (officer, text), and the text ends with the number of its recording, counted as those of file 10. Chosen by
# what is said, without names, places and events of Samurai Warriors, and only what the events give to one of them alone. Recording: (occasions).
LEADING = {
    0: {3375: (6, 17), 1827: (7, 25), 1065: (9, 16), 2817: (10, 13, 28), 2786: (11,), 2856: (19,), 2855: (20,), 4553: (23,), 2960: (24,), 2962: (26,), 2127: (29,), 1945: (34,), 18: (56,)},
    1: {1931: (6, 7), 526: (8, 37), 3328: (9, 16, 29), 1872: (10, 28), 620: (12,), 1636: (13,), 3929: (14,), 1336: (15,), 3562: (18,), 2474: (19,), 2421: (20,), 2625: (21, 44),
        1997: (22,), 1521: (23,), 3834: (24,), 1511: (26,), 619: (30,), 1344: (36,)},
    2: {745: (6, 17), 4091: (7, 25), 883: (8, 37), 1970: (10, 13, 28), 984: (11, 32), 723: (18,), 2181: (19,), 737: (20,), 863: (23,), 2520: (24,), 1009: (26,), 616: (30,), 4211: (31,),
        990: (34,), 2570: (36,), 3038: (44,)},
    3: {806: (6, 17), 687: (7, 25), 2636: (9, 16, 29), 2252: (10,), 2255: (13,), 2250: (14,), 904: (18,), 2243: (19,), 807: (20,), 4349: (23, 28), 2300: (24,), 4500: (30,), 2494: (35,)},
    4: {3161: (6,), 779: (7, 17), 781: (8, 12, 37, 44), 1517: (10, 28), 1497: (13,), 785: (16,), 3239: (18,), 1323: (19,), 3558: (20,), 2915: (23,), 1325: (30,), 778: (31, 34), 3293: (32,)},
    5: {1183: (6, 17), 2752: (7, 25), 1110: (8, 37), 1143: (10, 28), 2748: (19,), 2729: (20, 36), 2642: (23,), 1267: (24,), 1276: (26,), 2143: (30,), 1182: (31,), 2746: (34,),
        4129: (35,), 2626: (44,)},
    6: {2931: (8, 12, 37, 44), 2991: (10, 28, 34), 3048: (11, 32), 3051: (13,), 3120: (18,), 3053: (19,), 3055: (20,), 3082: (23,), 1661: (26,)},
    7: {1230: (15,), 1528: (36,), 780: (44,)},
    8: {4289: (6, 7, 17), 2424: (8, 37), 2768: (10,), 2887: (12,), 3436: (13,), 3287: (14,), 3529: (18,), 1832: (19,), 3528: (20,), 4681: (22,), 3435: (23, 28), 1830: (24,), 3364: (25,),
        3354: (26,), 4699: (30,), 4118: (31,), 3363: (32,), 1066: (44,), 1195: (56,)},
    9: {830: (6, 7, 17, 25), 868: (8, 37, 44), 1716: (9, 24, 29, 35), 3776: (10, 13), 893: (12,), 4421: (18,), 3128: (19,), 847: (20,), 867: (22,), 1708: (26,), 3115: (28,),
        3129: (30, 36), 3777: (31,), 2904: (34,), 3801: (56,)},
    10: {2737: (6, 17), 1051: (7, 25), 1072: (8, 12, 37), 1259: (9, 29), 3949: (10, 23), 1059: (13,), 1844: (15,), 1815: (18,), 2985: (19,), 1139: (20,), 1939: (24,), 2104: (26,),
        1802: (28,), 1311: (30,), 2412: (32,), 1250: (33,), 2131: (34,), 1160: (36,)},
    11: {3679: (6, 15), 1746: (18,), 977: (19,), 3681: (20,), 1738: (23, 28), 3677: (24, 34), 652: (30,), 4253: (31,)},
    12: {1767: (6, 7, 17), 1752: (8, 37), 3061: (10, 28), 3021: (18,), 3333: (19,), 3057: (20,), 2602: (30,), 1780: (36,), 3155: (44,)},
    13: {586: (3, 31), 3425: (6, 17), 1825: (7, 25), 579: (8, 14, 37, 44), 683: (9, 16, 29), 1034: (10, 13), 815: (15,), 3647: (18,), 2094: (19,), 3204: (20,), 763: (23,), 3646: (24, 26),
        3203: (28,), 3951: (30,), 2852: (34,), 1892: (36,)},
    14: {794: (6, 17), 1437: (7, 25), 1434: (9, 29), 797: (10, 13, 28), 3145: (16,), 835: (18,), 853: (20,), 1488: (24,), 1457: (26,), 1487: (35,)},
    15: {2254: (6,), 4370: (7, 17), 4489: (9, 29), 4348: (10, 13, 28), 4492: (11,), 3811: (15,), 4610: (16,), 2274: (18,), 2273: (20,), 3925: (23,), 4660: (24, 30), 1644: (25,),
        2246: (31,), 4603: (36,)},
    16: {1040: (4, 5), 4262: (6, 7, 17), 4254: (8, 37), 1015: (10, 13), 4134: (11, 32), 4136: (14, 21, 44), 4105: (19,), 976: (20,), 1024: (22,), 1021: (23, 28), 4221: (31,), 4145: (56,)},
    17: {3888: (6, 7, 17, 25), 4708: (8, 12, 37), 4319: (10, 13, 28, 34), 4082: (14, 44), 3821: (16,), 3955: (18,), 3875: (19,), 4413: (20,), 4560: (22,), 4060: (23,), 4164: (24,),
        4440: (26,), 3992: (30, 36)},
    18: {3884: (6, 7, 17, 25), 3851: (8, 12, 37), 3940: (9, 16, 29), 4018: (10, 13, 28), 4709: (14, 44), 3907: (18,), 3846: (19,), 3902: (20,), 4558: (24,), 4569: (26,), 4608: (36,)},
}
OCCASIONS = 37 + 23  # and what they say on the map, from 37 on


def stage_texts(wanted):
    out = {}
    for who in sorted(WHO):  # file 10 has some of them too
        out.update((n, text[text.find(b'"') + 1:].rstrip(b'"')) for text, n in says(who) if n in wanted)
    for f in range(455, 640):
        d = gets(f)
        if len(d) < 64 or word(d, 0) != 5 or word(d, 4) != 0x18:
            continue
        t = word(d, 16)
        for i in range(word(d, t)):
            p = t + word(d, t + 4 + 4 * i)
            text = d[p:d.index(b'\0', p)]
            number = text.rpartition(b'@')[2]
            if number.isdigit() and int(number) in wanted:
                out[int(number)] = b' '.join(text[2:].rpartition(b'@')[0].split())
    return out


def leading(first):
    """For each of the 19 and each occasion: the sector of the recording (counted from the beginning of the file, `first` is the first free one), its size and where the text is; then the texts and
    the recordings."""
    texts, table, pool, sounds, where = stage_texts({n for one in LEADING.values() for n in one}), [], b'\0', b'', {}
    for who in sorted(WHO):
        mine = {o: n for n, on in LEADING[who].items() for o in on}
        for o in range(OCCASIONS):
            n = mine.get(o)
            if n not in texts:
                table.append((0, 0, 0))
                continue
            if n not in where:
                d = recording(n)
                where[n] = len(sounds) // SECTOR, len(d), len(pool)
                sounds += d + bytes(-len(d) % SECTOR)
                pool += texts[n] + b'\0'
            table.append(where[n])
    size = 12 * len(table)
    sectors = -(-(size + len(pool)) // SECTOR)
    head = b''.join(struct.pack('<3I', s + first + sectors if n else 0, n, t + size if n else 0) for s, n, t in table)
    return (head + pool).ljust(sectors * SECTOR, b'\0') + sounds, sectors, len(where)


# ---------------------------------------------------------------- the picture of their row

def row_picture():
    """192 x 192 dots in 16 colours as those of the kingdoms: a brush sign of Samurai Warriors' own (4548) and the word out of the letters of the game's own words: S and u of Shu, a and m of
    Nanman, r of Other, i of Wei. Then the colours."""
    n, kingdoms = 192, getx(20)
    words = [p for p in pictures_in(kingdoms) if p[1:4] == (n, n, 4)]
    index = lambda k: [v for b in kingdoms[words[k][0] + words[k][4]:][:n * n // 2] for v in (b & 15, b >> 4)]

    def grown(m, much):  # everything nearer than this to what is there
        out, reach = [0.0] * (n * n), int(much) + 1
        by = [(dx, dy, max(0.0, min(1.0, much + 0.5 - math.hypot(dx, dy)))) for dy in range(-reach, reach + 1) for dx in range(-reach, reach + 1)]
        by = [b for b in by if b[2]]
        for at, v in enumerate(m):
            if v:
                for dx, dy, e in by:
                    x, y = at % n + dx, at // n + dy
                    if 0 <= x < n and 0 <= y < n and out[y * n + x] < v * e:
                        out[y * n + x] = v * e
        return out
    white = [0.0] * (n * n)
    letters = [(2, 99, 125), (7, 65, 85), (7, 106, 142), (2, 149, 174), (8, 165, 182), (7, 65, 85), (0, 162, 176)]
    x, known = 184 - sum(b - a for _, a, b in letters), {}
    for k, a, b in letters:
        if k not in known:
            v = index(k)
            near = grown([1.0 if c == 15 else 0.0 for c in v], 1.2)
            known[k] = [1.0 if c == 15 else (c - 2) / 8 if e > .4 and 3 <= c <= 9 else 0.0 for c, e in zip(v, near)]
        for y in range(100, 145):
            for i in range(b - a):
                white[y * n + x + i] = max(white[y * n + x + i], known[k][y * n + a + i])
        x += b - a
    dark = grown([1.0 if v > .5 else 0.0 for v in white], 4.2)
    d = gets(4548)
    g = Image.read(d, pictures_in(d)[0])
    a = bytes(g.dots[3::4])
    lines, columns = [y for y in range(g.h) if any(a[y * g.w:(y + 1) * g.w])], [x_ for x_ in range(g.w) if any(a[x_::g.w])]
    left, top, right, foot = columns[0], lines[0], columns[-1] + 1, lines[-1] + 1
    a, f = b''.join(a[y * g.w + left:y * g.w + right] for y in range(top, foot)), min(152 / (right - left), 156 / (foot - top))
    w, h = round((right - left) * f), round((foot - top) * f)
    a, = tools.resized([a], right - left, foot - top, w, h)
    sign, x, y = [0.0] * (n * n), max(4, (176 - w) // 2), (186 - h) // 2
    for line in range(h):
        sign[(y + line) * n + x:(y + line) * n + x + w] = [v / 255 for v in a[line * w:(line + 1) * w]]
    out = bytearray()
    for v, near, light in zip(sign, dark, white):
        c = (0, 10, 11, 12, 13, 14)[sum(v >= e for e in (.05, .22, .5, .7, .9))]
        c = 2 if near > .75 else 1 if near > .3 and c < 13 else c
        if light > .12:
            c = min(10, max(3, round(2 + light * 8)))
            c = 15 if c == 10 else c
        out.append(c)
    p = words[7]
    return bytes(out[i] | out[i + 1] << 4 for i in range(0, len(out), 2)) + kingdoms[p[0] + p[4] + p[5]:][:64]


def empires(folder, seen):
    """For Empires: a sector that says what this is, 28 with the pictures of each, then what they say: where that begins and how long its table and texts are stands in the first sector too"""
    first = 1 + len(seen) // SECTOR
    heard, sectors, n = leading(first)
    with open(os.path.join(folder, 'sw1_emp.bin'), 'wb') as f:
        f.write(struct.pack('<4s5I', b'SW1E', 2, len(WHO), first, sectors, OCCASIONS).ljust(SECTOR, b'\0') + seen + heard)
    print('samurai warriors: %d more lines for Empires, %.1f MB' % (n, len(heard) / 1e6), flush=True)


def main():
    folder, wanted = sys.argv[5], [int(a) for a in sys.argv[6:]] or sorted(WHO)
    names = tools.narrow_names(xl, [WHO[who].name for who in wanted])
    with concurrent.futures.ProcessPoolExecutor(max(1, min(6, (os.cpu_count() or 2) // 2))) as many:
        for said in many.map(build, wanted, [folder] * len(wanted), names):
            print('samurai warriors: ' + said, flush=True)
        empires(folder, b''.join(many.map(empires_pictures, sorted(WHO))))
    with open(os.path.join(folder, 'sw1_row.bin'), 'wb') as f:
        f.write(row_picture())


if __name__ == '__main__':
    main()
