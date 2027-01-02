#!/usr/bin/env python3
"""Makes the eight stages of Dynasty Warriors 2 as Xtreme Legends keeps its own, from the player's own two discs.

  python -I mods/build_dw2.py <Dynasty Warriors 2 disc (.bin or .iso)> <Xtreme Legends disc (.iso)> <out> [stage number ...]

What a file of either game looks like stands in docs/06_DW2_MODE.md. DW2: x and z from 0 to 80,000, up is -y, squares of 500, the same as here.
Ours: a map is two files, its pictures and an archive of sixteen parts; its ways are three more; a battle is one.
"""
import array, math, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_dw2_armies import Ways, battle
from build_dw2_brief import brief, middle, model
from build_menu import linkdata_start
U = struct.unpack_from

# ---------------------------------------------------------------- the discs
STAGES = 8
TABLES = dict(stg=0x3D91C0, obj=0x3D9240, tis=0x3D90C0, ob2=0x3D92C0, van=0x3D9340, ob3=0x3D93C0, lgt=0x3CC210)  # {sector, sectors} for each stage
FILES = dict(gob=3512160, fob=3512384, lb=3512512, ulb=3512640, seb=3512768, ab=3512896, cob=3571024)            # the same, other tables
ALGO, MAPS = 3415048, 3473904                                                                                     # five and one for each stage


def files_of(read):
    """The names in a disc's first folder: {name: (sector, bytes)}. read(sector, how many)"""
    root = read(16, 1)[156:190]
    records = read(U('<I', root, 2)[0], (U('<I', root, 10)[0] + 2047) // 2048)
    names, at = {}, 0
    while at < len(records):
        n = records[at]
        if not n:
            at = (at // 2048 + 1) * 2048
            continue
        names[bytes(records[at + 33:at + 33 + records[at + 32]]).split(b';')[0].decode('latin1')] = U('<I', records, at + 2)[0], U('<I', records, at + 10)[0]
        at += n
    return names


class Dw2:
    """The disc of Dynasty Warriors 2: its program and its files."""
    def __init__(s, path):
        s.f = open(path, 'rb')
        head = s.f.read(16)
        s.raw, s.head = (2352, 24 if head[15] == 2 else 16) if head[:12] == b'\0' + b'\xff' * 10 + b'\0' else (2048, 0)
        names = files_of(s.sectors)
        if 'SLUS_200.79' not in names or 'LINKDATA.BNS' not in names:
            raise SystemExit('This is not the disc of Dynasty Warriors 2 (USA)')
        a, n = names['SLUS_200.79']
        s.elf = s.sectors(a, (n + 2047) // 2048)[:n]
        s.data = names['LINKDATA.BNS'][0]
        p, k = U('<I', s.elf, 28)[0], U('<H', s.elf, 44)[0]
        s.parts = [U('<5I', s.elf, p + 32 * i) for i in range(k)]

    def sectors(s, first, count):
        s.f.seek(first * s.raw)
        b = s.f.read(count * s.raw)
        return b if s.raw == 2048 else b''.join(b[i * 2352 + s.head:i * 2352 + s.head + 2048] for i in range(count))

    def ram(s, a, n):
        for t, o, v, _, size in s.parts:
            if t == 1 and v <= a < v + size:
                return s.elf[o + a - v:o + a - v + n]

    def at(s, table, row):
        a, n = U('<2I', s.ram(table + 16 * row, 8))
        return s.sectors(s.data + a, n) if n else b''

    def read(s, stage, kind):
        if kind in TABLES:
            return s.at(TABLES[kind], stage)
        if kind in FILES:
            return s.at(FILES[kind], stage)
        return s.at(MAPS, stage) if kind == 'map' else s.at(ALGO, 5 * stage + ('bb', 'sb', 'ub0', 'ub1', 'pb').index(kind))


class Xl:
    """The disc of Xtreme Legends: its files, by the number the program uses."""
    def __init__(s, path):
        s.f = open(path, 'rb')
        s.start = linkdata_start(s.f)
        a, n = files_of(s.sectors)['LINKDATA.IDX']
        s.index = s.sectors(a, (n + 2047) // 2048)[:n]

    def sectors(s, first, count):
        s.f.seek(first * 2048)
        return s.f.read(count * 2048)

    def read(s, n):
        a, c, size = U('<3I', s.index, (n + 1) * 16)
        return s.sectors(s.start + a, c)[:size]


# ---------------------------------------------------------------- pictures
def blocks_of(w, h, bits):
    """How many blocks of 256 bytes a picture takes in the card's memory, with the holes its order leaves."""
    if bits == 8:       # blocks of 16 x 16, 8 x 4 in a page: x0 y0 x1 y1 x2
        bw, bh, pw, ph = 16, 16, 8, 4
        key = lambda x, y: (x & 1) | (y & 1) << 1 | (x >> 1 & 1) << 2 | (y >> 1 & 1) << 3 | (x >> 2) << 4
    else:               # 32 x 16, 4 x 8: y0 x0 y1 x1 y2
        bw, bh, pw, ph = 32, 16, 4, 8
        key = lambda x, y: (y & 1) | (x & 1) << 1 | (y >> 1 & 1) << 2 | (x >> 1 & 1) << 3 | (y >> 2) << 4
    across = max(1, (w + bw * pw - 1) // (bw * pw))
    return 1 + max(32 * (y // ph * across + x // pw) + key(x % pw, y % ph) for y in range((h + bh - 1) // bh) for x in range((w + bw - 1) // bw))


def tim(b, o):
    """A picture of the older console: width, height, bits, dots, colours of 16 bits"""
    _, fl = U('<2I', b, o)
    p, pal = o + 8, []
    if fl & 8:
        n, _, _, w, h = U('<I4H', b, p)
        pal = list(U('<%dH' % (w * h), b, p + 12))
        p += n
    _, _, _, w, h = U('<I4H', b, p)
    bits = {0: 4, 1: 8}[fl & 7]
    return w * 16 // bits, h, bits, b[p + 12:p + 12 + w * 2 * h], pal


def colours(pal, bits):
    """-> 32 bits each, in the card's order. DW2: the top bit of a colour = see-through."""
    c = [bytes(((v >> s & 31) << 3 | (v >> s & 31) >> 2) for s in (0, 5, 10)) + (b'\0' if v >> 15 else b'\x80') for v in pal]
    if bits == 8:
        c += [bytes(4)] * (256 - len(c))
        c = [c[(i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1] for i in range(256)]
    return b''.join(c[:256 if bits == 8 else 16])


def tim2(w, h, bits, dots, clut):
    dots += bytes(-len(dots) % 16)
    n = len(clut) // 4
    lg = lambda v: v.bit_length() - 1
    tex0 = (0x13 if bits == 8 else 0x14) << 20 | lg(w) << 26 | lg(h) << 30 | 1 << 34
    size = len(dots) + len(clut) + 48
    return struct.pack('<4sBBH8x', b'TIM2', 4, 0, 1) + struct.pack('<3I2H4B2H2Q2I', size, len(clut), len(dots), 48, n, 0, 1, 3, 5 if bits == 8 else 4, w, h, tex0, 0x260, 0, 0) + dots + clut


def tim2_read(b, o):
    """One of theirs that is TIM2 already -> width, height, bits, dots, colours of 16 bits, by number"""
    p = o + (128 if b[o + 5] else 16)
    _, _, size, head, n, _, _, form, kind, w, h = U('<3I2H4B2H', b, p)
    bits, c = {4: 4, 5: 8}[kind], p + head + size
    if form & 31 == 3:
        pal = [(b[c + 4 * i] >> 3) | (b[c + 4 * i + 1] >> 3) << 5 | (b[c + 4 * i + 2] >> 3) << 10 | (0x8000 if b[c + 4 * i + 3] == 0 else 0) for i in range(n)]
    elif form & 31 == 1:
        pal = list(U('<%dH' % n, b, c))
    else:
        raise SystemExit('colours of an unknown form: %02X' % form)
    if bits == 8 and not form & 128:        # (in the card's order)
        pal = [pal[(i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1] for i in range(n)]
    return w, h, bits, b[p + head:p + head + size], pal


def pictures(b):
    """DW2's .tis -> the map's pictures; which have a half-size copy. Rows of 20 bytes: size, place, number, kind, -, place in the card, its colours.
    A picture's number is its row here; a copy says whose it is. So the pictures come first, by number, then the copies."""
    n, = U('<I', b, 0)
    order = sorted(range(n), key=lambda i: (U('<H', b, 4 + 16 * i + 12)[0] == 5, U('<H', b, 4 + 16 * i + 8)[0]))
    rows, mips, room, cluts, slots = [], set(), 0, {}, 0
    for row, i in enumerate(order):
        _, o, num, _, kind, _ = U('<2I4H', b, 4 + 16 * i)
        if kind != 5 and num != row:
            raise SystemExit('picture %d is missing' % row)
        w, h, bits, dots, pal = (tim2_read if kind == 6 else tim)(b, o)
        clut = colours(pal, bits)
        if kind == 5:
            mips.add(num)
        if clut not in cluts:
            cluts[clut] = slots
            slots += 4 if bits == 8 else 1
        rows.append((tim2(w, h, bits, dots, clut), num, {5: 3, 4: 0x1002}.get(kind, 1), room, cluts[clut]))
        room += blocks_of(w, h, bits)
    base = (4 + 20 * len(rows) + 15) // 16 * 16
    head, body = struct.pack('<I', len(rows)), b''
    for t, num, k, place, clut in rows:
        t += bytes(-len(t) % 16)
        head += struct.pack('<3I4H', len(t), base + len(body), num, k, 4, place, clut)
        body += t
    return head.ljust(base, b'\0') + body, mips, (room, slots)


class Materials:
    def __init__(s, mips):
        s.list, s.mips = {}, mips

    def get(s, tex, clamp=0):
        return s.list.setdefault((tex, clamp), len(s.list))

    def file(s):
        rows = [bytearray(struct.pack('<8Q', 0, 0x34, 0xF6600000164 if t in s.mips else 0x60, 0x14, c, 8, t, 6)) for t, c in s.list]
        struct.pack_into('<I', rows[-1], 12, 0xFFFF)
        return b''.join(rows)


# ---------------------------------------------------------------- DW2's packets, and ours
def strips(b, off, count):
    """count packets of DW2 -> strips {tex, clamp, prim, pos, nrm, col, uv}, each list flat"""
    out = []
    for _ in range(count):
        end = off + 16 + U('<I', b, off)[0] * 16
        p, tex, clamp, n, prim, vec = off + 24, -1, 0, 0, 0, None
        while p + 4 <= end:
            c, = U('<I', b, p)
            p += 4
            cmd, num = c >> 24 & 0x7F, c >> 16 & 0xFF
            if cmd == 0x6C:
                i = 0
                while i < num:
                    r = U('<4I', b, p + 16 * i)
                    i += 1
                    if r[2] == 0xE and r[1] == 0x10000000:
                        for _ in range(r[0] & 0x7FFF):
                            v, _, reg, _ = U('<4I', b, p + 16 * i)
                            if reg == 9:
                                clamp, = U('<Q', b, p + 16 * i)
                            elif reg == 7:
                                tex = v
                            i += 1
                    elif r[2] == 0x412 and r[1] >> 28 in (2, 3):
                        n, prim = r[0] & 0x7FFF, r[1] >> 15 & 0x7FF
                p += 16 * num
            elif cmd == 0x68:
                vec = U('<%df' % (3 * num), b, p)
                p += 12 * num
            elif cmd == 0x64:
                out.append(dict(tex=tex, clamp=clamp, prim=prim, pos=vec[:3 * n], nrm=vec[3 * n:6 * n], col=vec[6 * n:], uv=U('<%df' % (2 * num), b, p)))
                p += 8 * num
        off = end
    return out


def packets(L, world):
    """strips of one material -> packets. In the world: colours of three numbers, the memory from 5 on, 110 at most. A model: of four, from 0, 230."""
    base, most = (5, 110) if world else (0, 230)
    out, cur, at = [], [], base + 1

    def close():
        b, a = b'', base + 1
        for i, s in enumerate(cur):
            k = len(s['pos']) // 3
            prim = s['prim'] & 0x3F | (0 if world else 0x40)       # (DW2 draws with the card's second set of registers, this game with the first)
            tag = struct.pack('<4I', k | (0x8000 if i == len(cur) - 1 else 0), 0x30000000 | prim << 15 | 0x4000, 0x412, 2 if prim & 7 == 3 else 0)
            b += (struct.pack('<I', 0x6C028000 | base) + bytes(16) if i == 0 else struct.pack('<I', 0x6C018000 | a)) + tag
            a += 1
            if world:
                b += struct.pack('<I%df' % (6 * k), 0x68008000 | 2 * k << 16 | a, *s['pos'], *s['col'])
            else:
                c = s['col']
                b += struct.pack('<I%df' % (3 * k), 0x68008000 | k << 16 | a, *s['pos'])
                b += struct.pack('<I%df' % (4 * k), 0x6C008000 | k << 16 | a + k, *[x for j in range(k) for x in (*c[3 * j:3 * j + 3], 128.)])
            b += struct.pack('<I%df' % (2 * k), 0x64008000 | k << 16 | a + 2 * k, *s['uv'])
            a += 3 * k
        n = (len(b) + 4 + 15) // 16 * 16
        b = b.ljust(n - 4, b'\0') + struct.pack('<I', 0x14000100)
        out.append(b[:4] + struct.pack('<4I', len(cur), 0, 0, n // 16) + b[20:])
    for s in L:
        k = len(s['pos']) // 3
        if cur and (at + 1 + 3 * k > most or len(cur) >= 15):
            close()
            cur, at = [], base + 1
        cur.append(s)
        at += 1 + 3 * k
    if cur:
        close()
    return b''.join(out), len(out)


def short(s, most):
    """A strip in pieces: they share two points and begin at an even one, so each triangle keeps its side"""
    n = len(s['pos']) // 3
    if n <= most:
        return [s]
    step, more = (most // 3 * 3, 0) if s['prim'] & 7 == 3 else (most // 2 * 2 - 2, 2)
    return [dict(s, pos=s['pos'][3 * i:3 * (i + step + more)], col=s['col'][3 * i:3 * (i + step + more)], uv=s['uv'][2 * i:2 * (i + step + more)])
            for i in range(0, max(n - more, 1), step)]


def chain(L, mat, world):
    by = {}
    for s in L:
        by.setdefault(mat.get(s['tex'], s['clamp']), []).extend(short(s, 33 if world else 60))
    parts = [(m,) + packets(v, world) for m, v in by.items()] or [(0, b'', 0)]
    return b''.join(struct.pack('<iIIi', -1 if i == len(parts) - 1 else 16 + len(p), m, n, 0) + p for i, (m, p, n) in enumerate(parts))


# ---------------------------------------------------------------- turning, and DW2's light
def turn(r):
    """The matrix of three turns, rows of three: about z, then y, then x"""
    (sx, sy, sz), (cx, cy, cz) = map(math.sin, r), map(math.cos, r)
    X, Y, Z = ((1, 0, 0), (0, cx, sx), (0, -sx, cx)), ((cy, 0, -sy), (0, 1, 0), (sy, 0, cy)), ((cz, sz, 0), (-sz, cz, 0), (0, 0, 1))
    mul = lambda A, B: tuple(tuple(sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)) for i in range(3))
    return mul(mul(Z, Y), X)


def moved(p, R, t):
    return [sum(p[k] * R[k][j] for k in range(3)) + t[j] for j in range(3)]


class Lamp:
    """How DW2 lights a thing (0x228748, 0x2141D0): by its corners' directions, three tenths of that in the shade, and by the torch it belongs to.
    Xtreme Legends has fixed colours: a thing's light goes into them, one shape for each way it is lit."""
    def __init__(s, game, stage):
        b = game.read(stage, 'lgt')
        v = [U('<3f', b, 16 * i) for i in range(len(b) // 16)]
        f = U('<12f', game.ram(0x33B040 + 0x30 * stage, 0x30))
        n = math.sqrt(sum(x * x for x in v[0]))
        s.dir, s.things, s.ground = [-x / n for x in v[0]], f[3:6], f[6:9]
        s.main, s.shade, s.torches = [a * b for a, b in zip(v[1], s.things)], [a * b for a, b in zip(v[2], s.things)], v[4:]

    def key(s, g):
        if not g['flags'] & 8:
            return None
        n = g['light'] >> 1
        return tuple(round(x / math.radians(10)) for x in g['rot']), g['light'] & 1, (n, *map(round, g['pos'])) if n else 0

    def lit(s, L, key):
        if key is None:
            return L
        way, dark, torch = key
        R = turn([math.radians(10) * x for x in way])
        seen = lambda v: [sum(R[i][j] * v[j] for j in range(3)) for i in range(3)]      # a direction as the thing sees it
        d, glow, e = seen(s.dir), (0, 0, 0), (0, 0, 0)
        if torch and 4 * torch[0] - 1 <= len(s.torches):
            at, col, size = s.torches[4 * torch[0] - 4:4 * torch[0] - 1]
            t = [a - b for a, b in zip(at, torch[1:])]
            far = math.sqrt(sum(x * x for x in t))
            if far < size[0]:
                glow, e = [min(max(c * (size[0] - far) / size[0], 0), 2) for c in col], seen([x / max(far, 1) for x in t])
        main, out = [x * (.3 if dark else 1) for x in s.main], []
        for q in L:
            n, c, new = q['nrm'], q['col'], []
            for k in range(0, len(c), 3):
                a = max(n[k] * d[0] + n[k + 1] * d[1] + n[k + 2] * d[2], 0)
                b = max(n[k] * e[0] + n[k + 1] * e[1] + n[k + 2] * e[2], 0)
                new += [min(c[k + j] * (s.shade[j] + a * main[j] + b * glow[j]), 255.) for j in range(3)]
            out.append(dict(q, col=new))
        return out


def fog_of(game, stage):
    return [min(int(c * k), 255) for c, k in zip(game.ram(0x370E30 + 4 * stage, 3), U('<3f', game.ram(0x33B040 + 0x30 * stage + 36, 12)))]


def light(game, stage):
    """Part 4: where the light comes from, its colour, the shade's: for people, then for things; how bright the ground is and things with fixed colours are;
    then the colour of the fog and of a veil over the picture (none). DW2: .lgt, 0x33B040 (people, things, ground, sky), 0x370E30"""
    v = [U('<3f', game.read(stage, 'lgt'), 16 * i) for i in range(3)]
    f = U('<12f', game.ram(0x33B040 + 0x30 * stage, 0x30))
    way = v[0][0], max(abs(v[0][1]), 3.), v[0][2]       # (from above always: shadows fall by it here)
    out = b''
    for k in (0, 3):
        for r in (way, [a * b for a, b in zip(v[1], f[k:k + 3])], [a * b for a, b in zip(v[2], f[k:k + 3])]):
            out += struct.pack('<4f', *r, 1.)
    out += struct.pack('<8f', *f[6:9], 1., 1., 1., 1., 1.)
    fog = fog_of(game, stage)
    return (out + struct.pack('<8I', *fog, 0, 0, 0, 0, 0)).ljust(3136, b'\0')


# ---------------------------------------------------------------- the page where the stage is chosen
PAINTED = 65521, 65662, 65803, 66226, 66367, 66790, 66649, 67354        # DW2's paintings, 320 x 224: their sectors in LINKDATA.BNS
SMALL_MAPS = 0xC3                                                        # this game's own small maps, one for each land
LETTERED, MENU, SHAFT = (26, 35, 22, 56, 45, 15, 9, 13), 0x12, 5        # the names of the eight battles as this game letters them, in the pictures of its main menu; the halberd there


def unpacked(b):
    if b[:4] != b'LZP2':
        return b
    o, i = bytearray(), 16
    while b[i]:
        c = b[i]
        if not c & 0x80 and not c & 0x40:
            o += b[i + 1:i + 1 + c]
            i += 1 + c
        elif not c & 0x80:
            o += bytes([b[i + 2]]) * ((c & 63) * 256 + b[i + 1] + 4)
            i += 3
        else:
            back = ((c & 7) << 8 | b[i + 1]) + 1
            for _ in range(((c & 0x78) >> 3) + 3):
                o.append(o[-back])
            i += 2
    return bytes(o)


def page(game, xl, stage):
    """The painting, the name, and with the first one the halberd: how many, how large each (in 16 bytes), then the pictures"""
    b = unpacked(xl.read(MENU))
    n, = U('<I', b, 0)
    size = [16 * v for v in U('<%dI' % n, b, 4)]
    first = (4 + 4 * n + 15) & ~15
    theirs = lambda k: b[first + sum(size[:k]):first + sum(size[:k + 1])]
    t = game.sectors(game.data + PAINTED[stage], 141)
    head = 128 if t[5] else 16
    form, w, h = t[head + 19], *U('<2H', t, head + 20)
    if t[:4] != b'TIM2' or form != 3 or (w, h) != (320, 224):
        raise SystemExit('the painting of stage %d is not where it should be' % stage)
    at = head + U('<H', t, head + 12)[0]
    dots, pal = few([(t[i] & 252, t[i + 1] & 252, t[i + 2] & 252) for i in range(at, at + 4 * w * h, 4)])
    # (their colours reach 255; the card draws a picture brighter than it is above 128, so they stay as they are)
    all_ = [tim2(w, h, 8, dots, in_order(pal)), theirs(LETTERED[stage])] + ([theirs(SHAFT)] if not stage else [])
    all_ = [p + bytes(-len(p) % 16) for p in all_]
    return struct.pack('<4I', len(all_), *[len(p) // 16 for p in all_] + [0] * (3 - len(all_))) + b''.join(all_)


# ---------------------------------------------------------------- the sky
STARS, MOON = {6: 0, 7: 1}, {6: 1, 7: 0}        # which picture of their skies is that; the others have two halves of clouds
SKIES = {0: 9, 1: 9, 2: 4, 3: 9, 4: 4, 5: 9, 6: 4, 7: 4}        # whose sun or moon of this game's


def few(dots, most=256):
    """Colours (r, g, b) -> at most so many, and which each is"""
    count = {}
    for d in dots:
        count[d] = count.get(d, 0) + 1
    size = lambda b: max(max(c[k] for c in b) - min(c[k] for c in b) for k in range(3)) * len(b) if len(b) > 1 else 0
    boxes = [list(count)]
    sizes = [size(boxes[0])]
    while len(boxes) < most:
        at = max(range(len(boxes)), key=sizes.__getitem__)
        if not sizes[at]:
            break
        wide = boxes[at]
        del boxes[at], sizes[at]
        k = max(range(3), key=lambda k: max(c[k] for c in wide) - min(c[k] for c in wide))
        wide.sort(key=lambda c: c[k])
        for b in (wide[:len(wide) // 2], wide[len(wide) // 2:]):
            boxes.append(b)
            sizes.append(size(b))
    pal, which = [], {}
    for i, b in enumerate(boxes):
        n = sum(count[c] for c in b)
        pal.append(tuple(sum(c[k] * count[c] for c in b) // n for k in range(3)))
        which.update((c, i) for c in b)
    return bytes(which[d] for d in dots), pal


def in_order(pal, alpha=128):
    c = [bytes(p) + bytes([alpha]) for p in pal] + [bytes(4)] * (256 - len(pal))
    return b''.join(c[(i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1] for i in range(256))


def sky(game, xl, stage):
    """One sheet of 512 x 256. On the left, 376 wide, the band over the horizon in two rows of 128 (its first line the colour higher up); at the right sun or moon,
    128 x 128, below it stars. Five sets of colours: 0 and 1 the band in fair and in bad weather, 2 clouds before it, 3 sun, moon and stars, 4 their light"""
    own = bytearray(xl.read(0xA15)[SKIES[stage] * 0x43 * 2048:][:0x43 * 2048])
    size, = U('<I', own, 24)
    at = 16 + U('<H', own, 28)[0]
    b, bright = game.at(0x3D2980, stage), U('<3f', game.ram(0x33B040 + 0x30 * stage + 36, 12))
    halves = []
    for i in range(U('<I', b, 0)[0]):
        o, kind = U('<I', b, 8 + 16 * i)[0], U('<H', b, 4 + 16 * i + 12)[0]
        w, h, bits, dots, pal = (tim2_read if kind == 6 else tim)(b, o)
        rgb = [tuple(min(int(((c >> s & 31) << 3 | (c >> s & 31) >> 2) * k), 255) for s, k in zip((0, 5, 10), bright)) for c in pal]
        halves.append((w, h, [rgb[d] for d in dots[:w * h]] if bits == 8 else [rgb[d >> s & 15] for d in dots[:w * h // 2] for s in (0, 4)]))
    night = stage in STARS
    k = [STARS[stage]] * 4 if night else [0, 1]     # (four times around: the stars are points then and not lumps)
    band = []
    for y in range(128):
        line = [c for n in k for c in halves[n][2][256 * y:256 * y + 256]]
        for x in range(376):        # 512 -> 376
            a, z = x * len(line) // 376, max((x + 1) * len(line) // 376, x * len(line) // 376 + 1)
            band.append(max(line[a:z], key=sum) if night else tuple(sum(c[j] for c in line[a:z]) // (z - a) for j in range(3)))
    band[:376] = [tuple(min(int(c * k), 255) for c, k in zip(game.ram(0x370E50 + 4 * stage, 3), bright))] * 376
    fog = fog_of(game, stage)       # what is far away has the fog's colour; toward the horizon the sky takes it on, or far hills would stand before it as pale shapes
    for y in range(72, 128):
        t = min((y - 72) / 44, 1.)
        band[376 * y:376 * y + 376] = [tuple(int(a + (b - a) * t) for a, b in zip(c, fog)) for c in band[376 * y:376 * y + 376]]
    dots, pal = few(band)
    for y in range(256):
        own[at + 512 * y:at + 512 * y + 376] = dots[376 * (y % 128):376 * (y % 128) + 376]
    for n, c in ((0, in_order(pal)), (1, in_order(pal)), (2, bytes(1024))):
        own[at + size + 1024 * n:at + size + 1024 * n + 1024] = c
    if stage in MOON:       # theirs in the place of this game's, in its colours
        w, h, p = halves[MOON[stage]]
        c = own[at + size + 3072:at + size + 4096]
        have, near = [tuple(c[4 * ((i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1) + j] for j in range(3)) for i in range(256)], {}
        for y in range(128):
            for x in range(128):
                d = p[w * (y * h // 128) + x * w // 128] if (x - 63.5) ** 2 + (y - 63.5) ** 2 < 3844 else (0, 0, 0)
                if d not in near:
                    near[d] = min(range(256), key=lambda i: sum((a - e) ** 2 for a, e in zip(have[i], d)))
                own[at + 512 * y + 384 + x] = near[d]
    return bytes(own)


# ---------------------------------------------------------------- the parts of a map
def ground(b, mat, flows=()):
    """.stg -> part 0. Points of 24 bytes: height, picture (7 bits; 0x800 = its corners as they are; 0x400 changes where the next square's does not run
    on), corners, kind (bit 0: it is drawn), colour (top bit: one can stand here), strength of a second layer. Behind it, for each kind of water, how far it flows in a picture and how strong it is"""
    n = 161 * 161
    P = [U('<4f4B2H', b, 24 * i) for i in range(n)]
    top = max(p[8] for p in P if p[9] & 7) + 1
    tiles = [U('<2IQ8f', b, 24 * n + 48 * i) for i in range(top)]
    tex = [mat.get(t[0], t[2]) for t in tiles]
    rows = sorted(set(tex))
    at = {m: i for i, m in enumerate(rows)}
    out = [struct.pack('<4I2H2I', 160, 160, 0, 0, len(rows), top, (1 << len(flows)) - 1, 0)]
    for z in range(161):
        run, last = 0, None
        for p in P[161 * z:161 * z + 161]:
            t = p[8] if p[8] < top else 0
            uv = tiles[t][3:]
            if last and any(abs(a - c) > .02 for a, c in zip(last[4:], uv[:4])):
                run ^= 0x400
            last = uv
            out.append(struct.pack('<f3I8B', p[3], at[tex[t]] | 0x800 | run, t, int(p[9] & 7 != 0), p[4], p[5], p[6], 0x80 if p[9] & 7 else 0, 128, 128, 128, 128))
    out += [struct.pack('<2i4i2i2f', m, 9, 0, 0, 1, 1, 16, 16, 1., -1.) for m in rows]
    out += [struct.pack('<8f', *t[3:]) for t in tiles] + [struct.pack('<3f', *f) for f in flows]
    return b''.join(out)


def normal(P):
    u, v = [P[1][i] - P[0][i] for i in range(3)], [P[2][i] - P[0][i] for i in range(3)]
    n = u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]
    size = math.sqrt(sum(x * x for x in n))
    return [x / size for x in n] if size > 1e-3 else None


def shape(polys):
    """Faces -> a solid: its box, faces {plane, 1 = four corners, how much it falls (1 / upwards)}, corners (each face its own). A face looks to where the cross product points."""
    faces, points = [], []
    for P in polys:
        for q in [P] if len(P) in (3, 4) else [(P[0], P[i], P[i + 1]) for i in range(1, len(P) - 1)]:
            n = normal(q)
            if n:
                faces.append(struct.pack('<4f2IfI', *n, 1., int(len(q) == 4), 0, 1 / n[1] if abs(n[1]) > 1e-3 else 0., 0))
                points += q
    if not faces:
        return None
    lo, hi = [min(p[i] for p in points) for i in range(3)], [max(p[i] for p in points) for i in range(3)]
    return struct.pack('<8f4I', *lo, 1., *hi, 1., len(faces), len(points), 0, 0) + b''.join(faces) + b''.join(struct.pack('<4f', *p, 1.) for p in points)


def crossed(o, d, P):
    """Does the ray from o along d go through the face P"""
    for i in range(1, len(P) - 1):
        a, b, c = P[0], P[i], P[i + 1]
        e, f, s = [b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)], [o[k] - a[k] for k in range(3)]
        h = d[1] * f[2] - d[2] * f[1], d[2] * f[0] - d[0] * f[2], d[0] * f[1] - d[1] * f[0]
        det = sum(e[k] * h[k] for k in range(3))
        if abs(det) < 1e-9:
            continue
        q = s[1] * e[2] - s[2] * e[1], s[2] * e[0] - s[0] * e[2], s[0] * e[1] - s[1] * e[0]
        u, v = sum(s[k] * h[k] for k in range(3)) / det, sum(d[k] * q[k] for k in range(3)) / det
        if u >= 0 and v >= 0 and u + v <= 1 and sum(f[k] * q[k] for k in range(3)) / det > 1e-3:
            return True
    return False


def outward(polys):
    """A face holds only from the side it looks to, and DW2's faces look to the right one, each of them (compared with rays, all eight stages: where the two differ, in the passages of the gates,
    the rays are wrong, for a wall is open where the next one begins). So they stay as they are. By the middle of the whole (1.23) one fell through walks along a wall; by rays (up to 1.25)
    the sides of a gate's passage held only from within the wall. And no face on both sides: the game pushes people out along whichever it meets, also into the wall"""
    return [p for p in polys if len(p) >= 3]


END = bytes(0x30)


def by_place(boxes, size=3200, n=50):
    """Who lies in which square: n x n lists of places in the file, x first, each closed by the top bit"""
    L = [[] for _ in range(n * n)]
    for at, (x0, z0, x1, z1) in boxes:
        for x in range(max(0, int(x0 // size)), min(n - 1, int(x1 // size)) + 1):
            for z in range(max(0, int(z0 // size)), min(n - 1, int(z1 // size)) + 1):
                L[x * n + z].append(at)
    return b''.join(struct.pack('<%dI' % (len(l) + 1), *l, 0x80000000) for l in L)


def land(b):
    """.fob -> part 6: the ground where the squares have none, kept together by the square of 1,000 it lies in"""
    count, = U('<I', b, 12)
    p, near = 16, {}
    for _ in range(count):
        nv, = U('<I', b, p + 12)
        V = [U('<3f', b, p + 16 + 12 * i) for i in range(nv)]
        p += 16 + 12 * nv
        lists, = U('<I', b, p)
        p += 4
        for _ in range(lists):
            k, = U('<H', b, p)
            p += 4
            for _ in range(k):
                c, *ix = U('<I4H', b, p)
                p += 28
                P = tuple(V[i] for i in ix[:c])
                n = normal(P)
                if n:
                    near.setdefault((int(sum(q[0] for q in P) / c // 1000), int(sum(q[2] for q in P) / c // 1000)), []).append(P if n[1] <= 0 else P[::-1])
    out, boxes, at = [], [], 0
    for L in near.values():
        s = shape(L)
        x0, _, z0, _, x1, _, z1 = U('<7f', s, 0)
        boxes.append((at, (x0, z0, x1, z1)))
        out.append(s)
        at += len(s)
    return b''.join(out) + END + by_place(boxes), len(out)


def walls(b):
    """.lb -> part 9: lines nobody gets over: 16 x 16 squares of 10,000, x first, pairs of points, closed by 9999. (A line stops who comes from its left: the walls stand here both ways.)"""
    p, near = 16, [[] for _ in range(256)]
    for _ in range(U('<I', b, 12)[0]):
        k, = U('<I', b, p)
        p += 4
        pts, i, following, kind = [], 0, 0, 0
        while i < k:
            if i == following or not i:
                h = U('<6H', b, p)
                p += 12
                following = i + h[2] if i else h[2]
                if not i:
                    pts.append((U('<3f', b, p), h[3]))
                    p += 12
                    i = 1
                kind = h[3]
                if i == following and i < k:        # (a stretch of one point)
                    continue
            pts.append((U('<3f', b, p), kind))
            p += 12
            i += 1
        for (a, _), (c, kind) in zip(pts, pts[1:]):
            # Whom a line stops (DW2's 0x24F598 and who calls it): 0 everybody, 1 the player alone, on foot and on a horse, 2 riders. 1 lies across every way reinforcements come in by, 5,000 before the
            # edge, and holds only who goes out (0x250460). Left out up to 1.29.1: he could walk off the land. Riders are not asked for here
            if kind < 2 and (a[0], a[2]) != (c[0], c[2]):
                line = struct.pack('<8f', a[0], -1000, a[2], 1, c[0], -1000, c[2], 1)
                if kind == 0:
                    line += struct.pack('<8f', c[0], -1000, c[2], 1, a[0], -1000, a[2], 1)
                for x in range(int(min(a[0], c[0]) // 10000), int(max(a[0], c[0]) // 10000) + 1):
                    for z in range(int(min(a[2], c[2]) // 10000), int(max(a[2], c[2]) // 10000) + 1):
                        if 0 <= x < 16 and 0 <= z < 16:
                            near[16 * x + z].append(line)
    if p > len(b):
        raise SystemExit('the lines end behind their file')
    return b''.join(b''.join(l) + struct.pack('<4f', 9999, 9999, 9999, 9999) for l in near)


def cells(scenery, places, sea=(), size=2500, n=32):
    """Part 1: for each square of 2,500 {pieces of scenery, things, water}; a thing is named by {its part, itself} in part 7"""
    body, refs, L = [], [], [([], [], []) for _ in range(n * n)]

    def put(lo, hi, which, number):
        for x in range(max(0, int(lo[0] // size)), min(n - 1, int(hi[0] // size)) + 1):
            for z in range(max(0, int(lo[2] // size)), min(n - 1, int(hi[2] // size)) + 1):
                L[z * n + x][which].append(number)
    for kind, S, b in [(0, *q) for q in scenery] + list(sea):
        lo, hi = [min(min(s['pos'][k::3]) for s in S) for k in range(3)], [max(max(s['pos'][k::3]) for s in S) for k in range(3)]
        put(lo, hi, 2 if kind else 0, len(body))
        body.append(struct.pack('<4I8f', 0, kind, 0xFFFFFFFF, 0xFFFFFFFF, *lo, 1., *hi, 1.) + b)
    for part, thing, lo, hi in places:
        put(lo, hi, 1, len(refs))
        refs.append(struct.pack('<4I', part, thing, 0, 0xFFFFFFFF))
    used = [i for i, l in enumerate(L) if any(l)]
    first = at = (4 * n * n + 12 * len(used) + 15) // 16 * 16
    off = []
    for b in body:
        off.append(at)
        at += len(b)
    ref0, at = at, at + 16 * len(refs)
    head, rec, lists = [0] * (n * n), b'', b''
    for k, i in enumerate(used):
        head[i], r = 4 * n * n + 12 * k, [0, 0, 0]
        for j in (0, 1):
            if L[i][j]:
                r[j] = at + len(lists)
                lists += struct.pack('<%dI' % (len(L[i][j]) + 1), len(L[i][j]), *[off[q] if j == 0 else ref0 + 16 * q for q in L[i][j]])
        if L[i][2]:
            r[2] = at + len(lists)
            lists += struct.pack('<%dI' % (len(L[i][2]) + 3), r[2] + 8, 0, len(L[i][2]), *[off[q] for q in L[i][2]])
        rec += struct.pack('<3I', *r)
    return (struct.pack('<%dI' % (n * n), *head) + rec).ljust(first, b'\0') + b''.join(body) + b''.join(refs) + lists


def water(game, stage, mat):
    """.ob3: surfaces of up to three layers: the solid bed (0) and the water twice over it (1, 2), each with its own way of flowing (0x350280)
    -> the beds, the pieces of water {kind, strips, chain}, how each kind flows"""
    b = game.read(stage, 'ob3')
    v = U('<9f', game.ram(0x350280 + 36 * stage, 36))
    beds, pieces = [], []
    for i in range(U('<I', b, 0)[0] if b else 0):
        for k in range(3):
            at, n = U('<2I', b, 0x64 + 0x60 * i + 0x20 * k + 0x18)
            if n:
                L = strips(b, at, n & 255)
                if k == 0:
                    beds.append((L, chain(L, mat, True)))
                else:
                    pieces.append((k, L, chain(L, mat, False)))
    return beds, pieces, [(v[3 * k], v[3 * k + 1], v[3 * k + 2] / 128) for k in (1, 2)] if pieces else []


def objects(b):
    """.gob: what stands in the land. type 0 fixed, 1 moves (sub: 0, 1 the leaves of a gate, 4 a drawbridge ...), 2 breaks, 3, 4, 6 hidden at first; b17 its number"""
    names = 'model sid group pid cob flags b14 b15 b16 b17 type sub light'.split()
    out = []
    for i in range(U('<I', b, 12)[0]):
        o = 16 + 96 * i
        m, sid, _, group, pid, cob, flags = U('<HhHhhHH', b, o)
        out.append(dict(zip(names, (m, sid, group, pid, cob, flags, *b[o + 14:o + 21])), pos=U('<3f', b, o + 24), rot=U('<3f', b, o + 36)))
    return out


def solids(b):
    p, out = 16, []
    for _ in range(U('<H', b, 12)[0]):
        k, ident, flags, _, _, moving, u10, u11 = U('<4H4B', b, p)
        f = U('<6f', b, p + 12)
        p += 36
        polys = []
        for _ in range(k):
            nv, = U('<I', b, p)
            polys.append(tuple(U('<3f', b, p + 4 + 12 * i) for i in range(nv)))
            p += 4 + 12 * nv
        out.append(dict(ident=ident, flags=flags, moving=moving, u10=u10, u11=u11, pos=f[:3], rot=f[3:], polys=polys))
    return out


def models(b):
    out = []
    for m in range(U('<I', b, 0)[0]):
        o, = U('<I', b, 4 + 4 * m)
        L = []
        for k in range(U('<i', b, o)[0]):
            at, fl = U('<2I', b, o + 4 + 8 * k)
            if not fl & 0x30000000:
                L += strips(b, o + at, fl & 255)
        out.append(L)
    return out


def corner(game, stage, side):
    """The map in the corner of the screen: 256 x 256, one dot for each square of 500 (DW2's: 160 x 160, a dot about 506 wide and one off; Yi Ling has one for
    each side), sixteen colours, sixteen times the same ones"""
    w, h, bits, dots, pal = tim(game.at(MAPS, 8 if stage == 6 and side == 0 else stage), 0)
    from_ = lambda i: min(int(i * .9875 + 1.5), 159)
    px = lambda x, y: dots[(y * w + x) // 2] >> 4 * (x & 1) & 15
    rows = [[px(from_(x), from_(y)) for x in range(160)] + [0] * 96 for y in range(160)] + [[0] * 256] * 96
    clut = colours([0x8000] + [c & 0x7FFF for c in pal[1:16]], 4)
    return tim2(256, 256, 4, bytes(r[i] | r[i + 1] << 4 for r in rows for i in range(0, 256, 2)), clut * 16)


def cloths(b):
    """.van: the cloths of flags, the n-th for the n-th thing with 0x10 in its marks: strips, and where it hangs on that thing"""
    out = []
    for i in range(U('<I', b, 0)[0] if b else 0):
        o, = U('<I', b, 4 + 4 * i)
        _, n, at = U('<2HI', b, o)
        out.append((strips(b, o + at, n), U('<3f', b, o + 0x34)))
    return out


SOLID, THING, NOBODY = 0x800000, 0x01000400, 0xFFFFFFFF
IN_THE_WAY = 0x6000000      # whoever walks asks for these two whether something stands between him and where he wants to go (0x133E00), and goes round it then


def standing(q, pos, rot):
    """The steep faces of a solid from above, as lines: what stops who walks. Not what is lower than a step or small enough to slip past (trees, posts), nor what begins above his head
    (the beam over a gateway)"""
    R, L = turn(rot), []
    F = [[moved(v, R, pos) for v in f] for f in q['polys']]
    all_ = [v for P in F for v in P]
    foot = max((v[1] for v in all_), default=0)
    for P in F:
        n = normal(P[:3]) if len(P) > 2 else None
        if n and abs(n[1]) < .5 and max(v[1] for v in P) - min(v[1] for v in P) >= 200 and max(v[1] for v in P) > foot - 250:
            a, b = min(P, key=lambda v: (v[0], v[2])), max(P, key=lambda v: (v[0], v[2]))
            if math.dist((a[0], a[2]), (b[0], b[2])) >= 100:
                L.append((a[0], a[2], b[0], b[2]))
    small = not all_ or max(max(v[k] for v in all_) - min(v[k] for v in all_) for k in (0, 2)) < 400
    return [] if small else L


def joined(L):
    """Lines along x or z that lie on one another or follow one another become one; those aslant fall into pieces of 400 (the game asks for the box around a piece, not for the line)"""
    rows, out = {}, []
    for x0, z0, x1, z1 in L:
        if abs(x1 - x0) < 30 or abs(z1 - z0) < 30:
            up = abs(x1 - x0) < 30
            rows.setdefault((up, round((x0 + x1 if up else z0 + z1) / 40)), []).append(tuple(sorted((z0, z1) if up else (x0, x1))))
        else:
            n = max(1, math.ceil(math.dist((x0, z0), (x1, z1)) / 400))
            for i in range(n):
                a, b = [(x0 + (x1 - x0) * k / n, z0 + (z1 - z0) * k / n) for k in (i, i + 1)]
                out.append((min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])))
    for (up, at), spans in rows.items():
        spans.sort()
        run = list(spans[0])
        for a, b in spans[1:] + [(1e9, 1e9)]:
            if a <= run[1] + 30:
                run[1] = max(run[1], b)
                continue
            out.append((20 * at - 5, run[0], 20 * at + 5, run[1]) if up else (run[0], 20 * at - 5, run[1], 20 * at + 5))
            run = [a, b]
    return sorted(set(out))


class Things:
    """Parts 3, 5 and 7: shapes, solids, and what stands where. A thing is one or more pieces, each with its shape, its solid and its place."""
    def __init__(s):
        s.rows, s.data, s.room = [], [], 0          # shapes
        s.solids, s.solid_at, s.solid_box, s.solid_room = [], {}, {}, 0
        s.things, s.boxes, s.places, s.at = [], [], [], 0

    def model(s, chain, box):
        s.rows.append((s.room, box))
        s.data.append(chain)
        s.room += len(chain)
        return len(s.rows) - 1

    def solid(s, q):
        if q is None or not q['flags'] & 1:
            return NOBODY
        key = tuple(q['polys'])
        if key not in s.solid_at:
            b = shape(outward(q['polys']))
            s.solid_at[key] = s.solid_room if b else NOBODY
            if b:
                s.solid_box[s.solid_room] = U('<3f', b, 0) + U('<3f', b, 16)
                s.solids.append(b)
                s.solid_room += len(b)
        return s.solid_at[key]

    def piece(s, model, pos, rot, q, ident=0, state=0):
        R, at, flags, P = turn(rot), s.solid(q), THING, []
        for box in (s.rows[model][1], s.solid_box.get(at)):
            if box:
                P += [moved([box[3 * (i >> k & 1) + k] for k in range(3)], R, pos) for i in range(8)]
        if at != NOBODY:    # the camera: 4 = it always stops there, 0x20 = never; everything else is looked through when it is in the way
            flags |= SOLID | (0x200000 if q['flags'] & 4 else 0x400000 if q['flags'] & 0x20 else 0) | (IN_THE_WAY if ident in (2, 3, 4) else 0)
        lo, hi = [min(p[k] for p in P) for k in range(3)], [max(p[k] for p in P) for k in range(3)]
        m = [x for r in R for x in (*r, 0.)]
        return lo, hi, struct.pack('<8f12f4f8f3I2BH', *lo, 1., *hi, 1., *m, *pos, 1., *pos, 1., *rot, 0., at, model, flags, 128, 128, ident << 10 | state)

    def barriers(s, L, empty):
        """Boxes nobody sees and nobody runs against (their solid is a splinter deep below), only for the question whether a wall is in the way; those of a square of 3,200 are one thing"""
        near, deep = {}, s.solid(dict(flags=1, polys=[((0., 0., 0.), (0., 10., 0.), (10., 10., 0.))]))
        for b in L:
            near.setdefault((int((b[0] + b[2]) // 6400), int((b[1] + b[3]) // 6400)), []).append(b)
        for _, Q in sorted(near.items()):
            for i in range(0, len(Q), 60):
                P = []
                for x0, z0, x1, z1 in Q[i:i + 60]:
                    lo, hi, at = (x0, -100., z0), (x1, 100., z1), ((x0 + x1) / 2, 30000., (z0 + z1) / 2)
                    P.append((lo, hi, struct.pack('<8f12f4f8f3I2BH', *lo, 1., *hi, 1., 1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1., 0., *at, 1., *at, 1., 0., 0., 0., 0.,
                                                  deep, empty, THING | SOLID | 0x400000 | IN_THE_WAY, 128, 128, 0)))
                there = len(s.places)
                s.thing(0, P)
                del s.places[there:]        # (nothing to draw)

    def thing(s, kind, L, marks=0):
        lo, hi = [min(p[0][k] for p in L) for k in range(3)], [max(p[1][k] for p in L) for k in range(3)]
        s.things.append(struct.pack('<8f4I', *lo, 1., *hi, 1., len(L), kind, marks, 0) + b''.join(p[2] for p in L))
        s.boxes.append((s.at, (lo[0], lo[2], hi[0], hi[2])))
        s.places += [(s.at + 0x30 + 0x90 * i, s.at, p[0], p[1]) for i, p in enumerate(L)]
        s.at += len(s.things[-1])
        return len(s.things) - 1

    def parts(s):
        table = 48 * len(s.rows)
        return (b''.join(struct.pack('<4I8f', table + at, 0, 0x21000, 0, *box[:3], 1., *box[3:], 1.) for at, box in s.rows) + b''.join(s.data),
                b''.join(s.solids) + END, b''.join(s.things) + END + by_place(s.boxes))


# DW2's weather by squares of 5,000 (.ab): 1 snow, 2 rain, 3 heavy rain, 4 and 5 haze, 6 wind, 7 where the fire attack burns, which is one of its scenes and not
# here. This game has it by the same squares, 32 a line, each a row of a table of kinds of air (0x31BEF0): 1 clear, 2 snow, 4 and 5 rain by day, 9 and 10 by night, 15 haze
WEATHER = {1: (2, 2), 2: (4, 9), 3: (5, 10), 4: (15, 1), 5: (15, 1)}
NIGHTS = 2, 6, 7


def weather(game, stage):
    b = game.read(stage, 'ab')
    grid = bytes(WEATHER.get(b[16 * z + x], (1, 1))[stage in NIGHTS] if x < 16 and z < 16 else 1 for z in range(32) for x in range(32))
    return grid * 8


def build(game, xl, stage, donor):
    pics, mips, room = pictures(game.read(stage, 'tis'))
    mat, parts, T = Materials(mips), [b''] * 16, Things()
    beds, sea, flows = water(game, stage, mat)
    parts[0] = ground(game.read(stage, 'stg'), mat, flows)
    b, fob, scenery = game.read(stage, 'obj'), game.read(stage, 'fob'), []
    for i in range(U('<I', fob, 12)[0]):        # the hills, one piece for each of .fob
        at, n = U('<IB', b, 8 * i)
        if n:
            L = strips(b, at, n)
            scenery.append((L, chain(L, mat, True)))
    lamp, M, S = Lamp(game, stage), models(game.read(stage, 'ob2')), solids(game.read(stage, 'cob'))
    by_ident, look, used, gates = {}, {}, set(), {}
    for q in S:
        by_ident.setdefault(q['ident'], q)
    empty = T.model(chain([], mat, False), None)
    flags, bridges, blockers = iter(cloths(game.read(stage, 'van'))), {}, {}
    way = []        # what stands in the way of who walks

    def shape_of(key, L):
        if key not in look:
            P = [s['pos'] for s in L]
            look[key] = T.model(chain(lamp.lit(L, key[1]), mat, False), [min(min(p[k::3]) for p in P) for k in range(3)] + [max(max(p[k::3]) for p in P) for k in range(3)])
        return look[key]
    for g in objects(game.read(stage, 'gob')):
        if g['sid'] != -1 or g['pid'] != -1 or g['flags'] & 1:
            continue
        cloth = next(flags) if g['flags'] & 16 else None
        used.add(g['cob'])
        if g['type'] in (3, 4, 6) or g['type'] == 1 and g['sub'] == 5 or g['type'] == 2 and g['b17'] not in (0, 100) or not M[g['model']]:
            continue        # not there at the beginning
        leaf = g['type'] == 1 and g['sub'] in (0, 1) and g['b17']
        bridge = g['type'] == 1 and g['sub'] == 4       # it stands upright until somebody lets it down
        model, rot = shape_of((g['model'], lamp.key(g)), M[g['model']]), (g['rot'][0] + math.pi / 2, *g['rot'][1:]) if bridge else g['rot']
        p = T.piece(model, g['pos'], rot, by_ident.get(g['cob']), 2 + g['sub'] if leaf else 10 if bridge else 0, int(bridge))
        if leaf:
            gates.setdefault(g['b17'], []).append(p)
        elif bridge:
            bridges[g['b17']] = T.thing(2, [p])
        elif g['type'] == 2:        # a box (42 here) or a pot (1) that breaks, and what is in it: the same numbers up to 14; 24 is DW2's way of saving
            T.thing(1 if g['sub'] else 42, [p], (g['b16'] if g['b16'] < 15 else 1 if g['b16'] == 24 else 55) << 2)
        else:
            if g['cob'] in by_ident and T.solid(by_ident[g['cob']]) != NOBODY:
                way += standing(by_ident[g['cob']], g['pos'], g['rot'])
            T.thing(0, [p] + ([T.piece(shape_of((('cloth', id(cloth)), lamp.key(g)), cloth[0]), moved(cloth[1], turn(g['rot']), g['pos']), g['rot'], None)] if cloth and cloth[0] else []))
    for q in S:         # solids without a picture: walls nobody sees, and what blocks a gate
        if q['ident'] in used or T.solid(q) == NOBODY or q['moving'] in (3, 5, 6):
            continue
        blocks = q['moving'] == 1 and q['u11'] == 10
        p = T.piece(empty, q['pos'], q['rot'], q, 4 if blocks else 0)
        if blocks and q['u10'] in gates:
            gates[q['u10']].append(p)
        elif blocks and q['u10'] - 10 in bridges:
            blockers.setdefault(q['u10'] - 10, []).append(p)
        elif not blocks:
            way += standing(q, q['pos'], q['rot'])
            T.thing(0, [p])
    blocked = {f: T.thing(2, L) for f, L in blockers.items()}
    way = joined(way)
    T.barriers(way, empty)
    # what can happen to the map: for each gate it opens, it closes, it stands open. (A leaf: 4, 5, 6. A bridge is raised, that is 'open' to the game, 0xB, and 0xC lets it down.)
    named = {f: [(T.thing(2, L), (4, 5, 6))] for f, L in gates.items()}
    named.update((f, [(t, (12, 11, 12)), (blocked[f], (4, 5, 6))] if f in blocked else [(t, (12, 11, 12))]) for f, t in bridges.items())
    E = [[(t, a[k]) for t, a in named[f]] for f in sorted(named) for k in range(3)]
    T.rows[empty] = T.rows[empty][0], (-1, -1, -1, 1, 1, 1)
    parts[3], parts[5], parts[7] = T.parts()
    parts[6], hills = land(fob)
    parts[1] = cells(scenery + beds, T.places, sea)
    parts[2] = mat.file()
    parts[9] = walls(game.read(stage, 'lb'))
    parts[10] = weather(game, stage)
    d = xl.read(donor)
    o = U('<16I', d, 0) + (len(d),)
    parts[4] = light(game, stage)
    for i in (12, 14):       # small effects and the list of what a thing can do, for now those of a map of its own
        parts[i] = d[o[i]:min(x for x in o if x > o[i])]
    parts[11] = b'BRK_001\0' + struct.pack('<3I', 0, 0, len(T.rows)) + b'\xff' * (2 * len(T.rows) + 16)
    parts[13] = b'OOF__001' + struct.pack('<3I', 81, 0, 20 + 81 * 28) + b'\xff' * (81 * 28)      # plants that bend under people: none
    first = [sum(len(e) + 1 for e in E[:i]) for i in range(len(E) + 1)]
    parts[15] = (b'SML__002' + struct.pack('<5H', len(E) + 1, first[-1] + 1, 0, 0xFFFF, 0xFFFF) + struct.pack('<%dH' % len(first), *first)
                 + b''.join(struct.pack('<2H', 2 * t, a) for e in E for t, a in e + [(0, 0)]) + bytes(4) + b'\xff\xff')
    head, body = [], b''
    for q in parts:
        head.append(0x40 + len(body) if q else 0)
        body += q + bytes(-len(q) % 16)
    info = dict(pictures=room, materials=len(mat.list), shapes=len(T.rows), things=len(T.things), scenery=len(scenery), solids=len(T.solids), hills=hills,
                in_the_way=len(way), way=way, gates=named, flags=next(flags, 'all hung'), sizes=[len(q) for q in parts], total=len(body) + 0x40)
    return pics, struct.pack('<16I', *head) + body, info


def small_map(game, xl, stage):
    """The map in relief of the briefing: 256 x 256 dots of the land itself"""
    b, tones = game.read(stage, 'tis'), {}
    for i in range(U('<I', b, 0)[0]):
        _, o, num, _, kind, _ = U('<2I4H', b, 4 + 16 * i)
        if kind != 5:
            tones[num] = middle(*(tim2_read if kind == 6 else tim)(b, o))
    g = game.read(stage, 'stg')
    P = [U('<4f4B2H', g, 24 * i) for i in range(161 * 161)]
    top = max(p[8] for p in P if p[9] & 7) + 1
    tiles = [U('<I', g, 24 * len(P) + 48 * i)[0] for i in range(top)]
    b, fob, hills = game.read(stage, 'obj'), game.read(stage, 'fob'), []
    for i in range(U('<I', fob, 12)[0]):
        at, n = U('<IB', b, 8 * i)
        if n:
            hills += strips(b, at, n)
    M, stand = models(game.read(stage, 'ob2')), []
    for q in objects(game.read(stage, 'gob')):
        if q['sid'] != -1 or q['pid'] != -1 or q['flags'] & 1 or q['type'] not in (0, 1) or not M[q['model']]:
            continue
        L = M[q['model']]
        xs, zs = [[v for s in L for v in s['pos'][k::3]] for k in (0, 2)]
        if max(max(xs) - min(xs), max(zs) - min(zs)) < 3000:
            continue        # what is small would only be a speck
        R = turn(q['rot'])
        stand.append((L, lambda p, R=R, t=q['pos']: moved(p, R, t)))
    sea = [L for _, L, _ in water(game, stage, Materials(set()))[1]]
    colour, Y = brief(tones, P, tiles, hills, stand, sea)
    dots, pal = few([tuple(int(v) & 252 for v in c) for row in colour for c in row])
    big, small = tim2(256, 256, 8, dots, in_order(pal)), tim2(128, 128, 8, bytes(128 * 128), in_order(pal))
    rows = struct.pack('<I', 2) + struct.pack('<4I2H', len(big), 48, 0, 0x50001, 0, 0) + struct.pack('<4I2H', len(small), 48 + len(big), 0, 0x50001, 0x100, 4)
    d = xl.read(SMALL_MAPS)
    at, = U('<I', d, 8)
    return model(Y, d[at:at + 48], rows.ljust(48, b'\0') + big + small, struct.pack('<16I', 0, 0, 0x34, 0xFFFF, 0x60, 0, 0x14, 0, 0, 0, 8, 0, 0, 0, 6, 0))


KINDS = 'pics', 'map', 'ways', 'roads', 'corner', 'battle', 'sky', 'ways2', 'corner2', 'battle2', 'page', 'brief'


def files(game, xl, s):
    pics, archive, info = build(game, xl, s, 1055)
    print(s, {k: v for k, v in info.items() if k != 'way'}, flush=True)
    ways = Ways(game, s, info['way'])
    print(s, 'walled edges', len(ways.walled), sorted(ways.walled), flush=True)
    return dict(pics=pics, map=archive, sky=sky(game, xl, s), ways=ways.heads(0), ways2=ways.heads(1), roads=ways.roads(), corner=corner(game, s, 0), corner2=corner(game, s, 1),
                battle=battle(game, xl, s, 0, 342), battle2=battle(game, xl, s, 1, 342), page=page(game, xl, s), brief=small_map(game, xl, s))


def packed(get):
    """dw2.bin: "DW2M", its version, how many stages, how many files each; for each file its sector in here and its size; then they"""
    table, body = b'', b''
    for s in range(STAGES):
        for b in get(s):
            table += struct.pack('<2I', 1 + len(body) // 2048 if b else 0, len(b))
            body += b + bytes(-len(b) % 2048)
    return (struct.pack('<4I', 0x4D325744, 1, STAGES, len(KINDS)) + table).ljust(2048, b'\0') + body


if __name__ == '__main__':
    # <out>: a file that ends in .bin is dw2.bin, whole; else the beginning of the names of single files (for tests)
    game, xl, out = Dw2(sys.argv[1]), Xl(sys.argv[2]), sys.argv[3]
    if out.endswith('.bin'):
        def get(s):
            d = files(game, xl, s)
            return [d[k] for k in KINDS]
        whole = packed(get)
        with open(out + '.part', 'wb') as f:
            f.write(whole)
        os.replace(out + '.part', out)
        print('dw2.bin: %d stages, %.0f MB' % (STAGES, len(whole) / 1e6))
        sys.exit()
    for s in map(int, sys.argv[4:] or range(STAGES)):
        for name, data in files(game, xl, s).items():
            open('%s_%d_%s.bin' % (out, s, name), 'wb').write(data)
