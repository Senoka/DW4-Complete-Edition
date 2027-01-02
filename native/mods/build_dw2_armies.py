"""The armies of Dynasty Warriors 2 and the ways they march, as Xtreme Legends keeps its own (build_dw2.py; docs/06_DW2_MODE.md)."""
import math, struct
U = struct.unpack_from


def sections(L):
    out = struct.pack('<4I', 0x10, 0, 0, 0)
    for b in L:
        b += bytes(-len(b) % 16)
        out += struct.pack('<4I', len(b), 0, 0, 0) + b
    return out + bytes(16)


# ---------------------------------------------------------------- the ways
STEP = ((0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1))       # the eight ways out of a block of 5,000, by number


def gates_of(game, stage):
    """0x36EB00: who keeps which gate: (his side, his number, the gate's number in the map, row and column of the edge in .sb)"""
    b = game.ram(0x36EB00 + stage * 0x110, 0x110)
    L = [b[0x1C + 6 * i:0x22 + 6 * i] for i in range(b[2])]
    G = [(s, captain, flag - 10, row, column) for s, captain, row, column, _, flag in L if flag]
    return G + ([(s, c, f, 10, 29) for s, c, f, _, _ in G if f == 1] if stage == 2 else [])      # Guan Du's first opens two


class Ways:
    """Blocks of 5,000, 16 x 16 of them, and which lead to which, for every state of the gates (one bit each)"""
    def __init__(s, game, stage, walls=()):
        s.sb, s.bb, s.pb = game.read(stage, 'sb'), game.read(stage, 'bb'), game.read(stage, 'pb')
        s.gates = gates_of(game, stage)
        s.flags = sorted({g[2] for g in s.gates})
        s.edges = {(row, column): f for _, _, f, row, column in s.gates}
        s.blocks = [(x, z) for x in range(16) for z in range(16) if s.at(2 * x + 1, 2 * z + 1) & 3 != 3]
        s.there, s.walled = set(s.blocks), set()
        s.wall_off(walls)

    def wall_off(s, walls):
        """An edge nobody gets across is shut, whatever .sb says: its 1 (against 2, a way) lies on the walls of the forts, and with those open the armies went for whoever stood behind the wall (up to
        1.26.1). walls: boxes from above (build_dw2.joined). Tried in 25 places, 1,200 to both sides; beside a 1 a gap of less than 1,200 is the wall's end. No block is cut off by it"""
        def meets(p, q, b):         # a way along x or z against a box
            return min(p[0], q[0]) <= b[2] and max(p[0], q[0]) >= b[0] and min(p[1], q[1]) <= b[3] and max(p[1], q[1]) >= b[1]

        def reached():
            left, L = set(s.blocks), []
            while left:
                new, one = [left.pop()], set()
                while new:
                    x, z = new.pop()
                    one.add((x, z))
                    for w in (0, 2, 4, 6):
                        q = x + STEP[w][0], z + STEP[w][1]
                        if q in left and s.open(x, z, w, -1):
                            left.discard(q)
                            new.append(q)
                L.append(one)
            return len(L)
        parts, narrow = reached(), []
        for x, z in s.blocks if walls else ():
            for w, dx, dz in (2, 1, 0), (4, 0, 1):
                edge = 2 * x + 1 + dx, 2 * z + 1 + dz
                if edge in s.edges or not s.open(x, z, w, -1):
                    continue
                X, Z = 5000 * (x + dx), 5000 * (z + dz)
                near = [b for b in walls if b[0] <= X + 5000 and b[2] >= X - 1200 and b[1] <= Z + 5000 and b[3] >= Z - 1200]
                free = sum(not any(meets((X - 1200, Z + t) if dx else (X + t, Z - 1200), (X + 1200, Z + t) if dx else (X + t, Z + 1200), b) for b in near) for t in range(100, 5000, 200))
                if free == 0 or free < 6 and s.at(*edge) & 3 == 1:
                    narrow.append((free, edge))
        for free, edge in sorted(narrow):
            s.walled.add(edge)
            if reached() > parts:
                s.walled.discard(edge)
                print('left open, or a block would be cut off:', edge)

    def at(s, row, column):
        return s.sb[33 * row + column]

    def open(s, x, z, way, mask):
        dx, dz = STEP[way]
        if (x + dx, z + dz) not in s.there:
            return False
        row, column = 2 * x + 1 + dx, 2 * z + 1 + dz
        v = s.at(row, column)
        if dx and dz:       # across a corner: only where all around it is open
            a, b = 4 if dz > 0 else 0, 2 if dx > 0 else 6
            return v & 7 == 0 and s.open(x, z, a, mask) and s.open(x, z, b, mask) and s.open(x + dx, z, a, mask) and s.open(x, z + dz, b, mask)
        if (row, column) in s.walled:
            return False
        f = s.edges.get((row, column))
        if f is not None:
            return bool(mask >> s.flags.index(f) & 1)
        return v & 12 == 0 and all((v | s.at(2 * i + 1, 2 * j + 1)) & 3 != 3 for i, j in ((x, z), (x + dx, z + dz)))

    def shut(s, mask):
        return bytes(sum(1 << w for w in range(8) if not s.open(x, z, w, mask)) for x, z in s.blocks)

    def points(s, x, z):
        first, n = U('<2H', s.pb, 4 * (16 * x + z))
        L = [s.pb[1024 + 4 * (first + i):1028 + 4 * (first + i)] for i in range(min(n, 200))]
        return [p for p in L if len(p) == 4] or [struct.pack('<2H', 50 * x + 25, 50 * z + 25)]

    def heads(s, side=0):
        """The first file: how many points a block has, which ways are walled, its squares of 1,000 (0x80 = no post), its marks (2 = way in from outside).
        Walled is not shut: gates belong in the second file only (+0x23 of a piece of land), as in the 30 maps of this game that have gates. Up to 1.29 they stood in here as well.
        0x10 and 0x20 say in DW2 whose the block is. Here they mean that nobody in it is seen on the map or can be attacked (0x167380): with them no squad ever
        fought another one out of the player's sight (1.23). None of this game's own maps has them."""
        count, squares, marks = bytearray(1024), bytearray(), bytearray()
        for x, z in s.blocks:
            count[32 * x + z] = len(s.points(x, z))
            for i in range(25):
                v = s.bb[80 * (5 * x + i // 5) + 5 * z + i % 5]
                squares.append(0x80 if v & 8 or v & 3 == 3 else 0)
            v = s.at(2 * x + 1, 2 * z + 1)
            marks.append(2 if v & 4 else 0)
        return sections([bytes(count), s.shut(-1), bytes(squares), bytes(marks)])

    def roads(s):
        """The second file: the points, then for every state of the gates which ways are shut and how to get from everywhere to everywhere.
        Its second word: the number of the last state (the game keeps that in a table of its own, 0x3048B0)"""
        L = [b''.join(p for q in s.blocks for p in s.points(*q))]
        for mask in range(1 << len(s.flags)):
            L += [s.shut(mask), s.network(mask)]
        b = sections(L)
        return b[:4] + struct.pack('<I', (1 << len(s.flags)) - 1) + b[8:]

    def network(s, mask):
        """Fields in which one simply walks towards the goal; the ways out of each into its neighbours; which neighbour comes next on the way to any other.
        A gate that is shut counts as a way, a very long one: there as in Dynasty Warriors 2 (0x219578, it only asks for walls) who wants to go in marches up to the gate and waits before it
        (dw4ce_dw2_pace.cpp lets nobody through). Without that nobody had a way at all up to 1.29: the armies ran to and fro where they began."""
        field, fields = {}, []
        free = {(x, z): [s.open(x, z, w, mask) for w in range(8)] for x, z in s.blocks}

        def whole(x, z, w, h):
            Q = [(x + i, z + j) for i in range(w) for j in range(h)]
            return all(q in s.there and q not in field for q in Q) and all(
                (i == x + w - 1 or free[i, j][2]) and (j == z + h - 1 or free[i, j][4]) and (i == x + w - 1 or j == z + h - 1 or free[i, j][3]) for i, j in Q)
        for x, z in s.blocks:       # rectangles in which everything is open
            if (x, z) in field:
                continue
            w = h = 1
            while True:
                if whole(x, z, w + 1, h):
                    w += 1
                elif whole(x, z, w, h + 1):
                    h += 1
                else:
                    break
            fields.append([(x + i, z + j) for i in range(w) for j in range(h)])
            for q in fields[-1]:
                field[q] = len(fields) - 1
        n = len(fields)
        if n > 126:
            raise SystemExit('too many fields: %d' % n)
        out = [{} for _ in fields]
        for x, z in s.blocks:
            for w, (dx, dz) in enumerate(STEP):
                if free[x, z][w] and field[x + dx, z + dz] != field[x, z]:
                    out[field[x, z]].setdefault(field[x + dx, z + dz], []).append(w << 13 | x << 5 | z)
        gates = set()
        for x, z in s.blocks:
            for w in (0, 2, 4, 6):
                if not free[x, z][w] and s.open(x, z, w, -1):
                    i, j = field[x, z], field[x + STEP[w][0], z + STEP[w][1]]
                    if i != j and (j not in out[i] or (i, j) in gates):
                        gates.add((i, j))
                        out[i].setdefault(j, []).append(w << 13 | x << 5 | z)
        mid = [(sum(q[0] for q in f) / len(f), sum(q[1] for q in f) / len(f)) for f in fields]
        far, nxt = [[1e9] * n for _ in range(n)], [[-1] * n for _ in range(n)]
        for i in range(n):
            far[i][i] = 0
            for j in out[i]:
                far[i][j], nxt[i][j] = math.dist(mid[i], mid[j]) + ((i, j) in gates) * 1000, j
        for k in range(n):
            for i in range(n):
                a, r, t = far[i][k], far[i], far[k]
                if a < 1e9:
                    for j in range(n):
                        if a + t[j] < r[j] - 1e-9:
                            r[j], nxt[i][j] = a + t[j], nxt[i][k]
        # In the file: n; for each field its blocks; for each its neighbours; for each neighbour the ways out to it; those; the blocks; the table; which field a
        # block belongs to. (The game finds the table by counting, 0x167EE0: behind all ways out and all blocks, two bytes each.)
        first = 4 + 16 * n
        rows = first + 8 * sum(map(len, out))
        A, B, C, ways, inside = b'', b'', b'', b'', b''
        for o in out:
            B += struct.pack('<2HI', len(o), 0, first + len(C))
            for j, l in o.items():
                C += struct.pack('<2HI', j, len(l), rows + len(ways))
                ways += struct.pack('<%dH' % len(l), *l)
        for f in fields:
            A += struct.pack('<2HI', len(f), 0, rows + len(ways) + len(inside))
            inside += struct.pack('<%dH' % len(f), *[x << 5 | z for x, z in f])
        return struct.pack('<I', n) + A + B + C + ways + inside + bytes(v & 0xFF for r in nxt for v in r) + bytes(field.get((x, z), 0xFF) for x in range(32) for z in range(32))


# ---------------------------------------------------------------- the armies
# Who leads in Dynasty Warriors 2 -> who that is here (numbers of both games' lists; the first 28 are the same people with the same numbers).
# Eight are not here, others of their side stand in for them: Huang Quan 62, Lu Zhi 83, Zhang Chao 85, Liu Yan 86 and 95, Zou Jing 87, Han Xun 102, Chen Dao 109
PEOPLE = {28: 39, 29: 187, 30: 31, 31: 82, 32: 170, 33: 174, 34: 172, 35: 199, 36: 151, 37: 87, 38: 211, 39: 29, 40: 108, 41: 74, 42: 136, 43: 264, 44: 235, 45: 232, 46: 60, 47: 62,
          48: 115, 49: 28, 50: 45, 51: 132, 52: 64, 53: 237, 54: 67, 55: 184, 56: 134, 57: 40, 58: 256, 59: 139, 60: 188, 61: 272, 62: 234, 63: 77, 64: 171, 65: 121, 66: 190, 67: 290,
          68: 33, 69: 202, 70: 79, 71: 51, 72: 48, 73: 50, 74: 156, 75: 112, 76: 166, 77: 89, 78: 205, 79: 55, 80: 239, 81: 73, 82: 126, 83: 57, 84: 111, 85: 163, 86: 247, 87: 162, 88: 185,
          89: 195, 90: 75, 91: 198, 92: 59, 93: 96, 94: 103, 95: 148, 96: 149, 97: 88, 99: 251, 100: 133, 101: 85, 102: 99, 103: 265, 104: 84, 105: 157, 106: 208, 107: 209, 108: 249, 109: 104,
          110: 252, 111: 241, 112: 155, 113: 152, 114: 125, 115: 127, 116: 135, 117: 192, 118: 204, 119: 95, 120: 118, 121: 230}
# The soldiers of a kingdom stand in a row here: plain with sword, spear, halberd; one more; majors with the three; guards; elite guards; bows; crossbows; gate
KINGDOMS = (321, 346, 371, 396, 418, 440)
LADIES = ((342, 343), (367, 368), (392, 393), (496, 497), (498, 499), (500, 501))


def person(game, unit):
    """The number here of the man `unit` of DW2"""
    if unit < 28:
        return unit
    if PEOPLE.get(unit):
        return PEOPLE[unit]
    name, _, body, colour, moves = game.ram(0x341E90 + 7 * unit, 7)[:5]
    name = game.ram(U('<I', game.ram(0x3686A0 + 4 * name, 4))[0], 48).split(b'\0')[0].decode('latin1')
    arm = 0 if moves <= 19 else 1 if moves <= 21 else 2        # sword, spear, halberd
    if body in (34, 35):    # the Yellow Turbans
        chief = body == 35 or name.startswith('First')
        return (469 if chief else 468) if moves in (14, 15) else 471 if name == 'Gate Captain' else 470 if name == 'Gate Guard' else (465 if chief else 462) + arm
    side = 5 if 12 <= colour <= 14 else 3 if colour >= 9 else colour // 3
    first = KINGDOMS[side]
    if body == 30:
        return LADIES[side]['Captain' in name or 'First' in name]
    if moves in (14, 15):
        return first + 11 + 2 * (moves == 15) + name.startswith('First')
    if name.startswith('Gate'):
        return first + 15 + (name == 'Gate Captain')
    if name == 'Guard Captain' or unit < 123:
        return first + (23 if side < 3 else 21)
    return first + (7 + (arm > 1) if name == 'Guard' else 4 + arm if name == 'Major' else arm)


# What the sixteen programs of DW2 (0x268270 on, one for each stage and side) do with the armies, without their scenes and words: when somebody has fallen, stands somewhere or so many seconds have
# passed, armies come that were not there, or those attack who held their places. A general: (0 ours, 1 theirs, his number)
COME, ATTACK, ALL = 0x0B, 0x14, None
START = 0x25        # a clock of its own begins: whom = its number
FREE = 'free'       # those of an army who wait until somebody says so set off, with the orders they have
GO = lambda *place: (0x16, place)               # an army goes to that piece of land first, whatever its orders; one (k, i): to where that one began. Captains stay at their gates


# Who is where: one of a side (number; ALL: anybody), on which pieces of land of 5,000; SQUARES: of 1,000; PLAYER: the player; GONE: nobody of them is there
IN = lambda k, i, *place: (0x12, k, i, place, 1)
SQUARES = lambda k, i, *place: (0x13, k, i, place, 1)
PLAYER = lambda *place: (0x12, 2, 0, place, 1)
GONE = lambda k, i, *place: (0x12, k, i, place, 0)
CLOCK_OF = lambda n, seconds: ('clock', n, seconds)     # a clock that was started has run so long
KEEPER = lambda k, x, z: ('keeper', k, x, z)            # the captain who holds that piece of land has fallen
BEATEN = lambda n: ('beaten', n)                        # so many has the player beaten
# A list: one of these is enough. A tuple: all of them.
# Up to 1.29 three things were ours and not DW2's: the garrisons of the Yellow Turbans marched after one, two and three minutes, whoever one fought for, and the inner ones behind them (nobody came out of the
# gates: their attackers had no way up to them, see Ways.network); reinforcements came by the clock where DW2 waits for somebody to reach a place; and at Yi Ling against Sun Quan it was one's own side they
# came to, not Zhou Yu and Lu Xun to theirs.
RULES = {
    (0, 0): [([SQUARES(0, ALL, 50, 55, 54, 55)], COME, [(1, 1)])],
    (0, 1): [([(0, 7)], ATTACK, [(0, 5)]), ([(0, 6)], ATTACK, [(0, 11)]), ([(0, 10)], ATTACK, [(0, 4)]), ([(0, 3)], ATTACK, [(0, ALL)]), (((0, 5), (0, 11), (0, 4)), ATTACK, [(0, ALL)])],
    (1, 0): [([SQUARES(0, ALL, 28, 46, 37, 46), PLAYER(5, 7, 7, 7)], COME, [(1, 2)]), ([IN(0, 0, 7, 10, 7, 10), (1, 8), 1500], COME, [(1, 0)])],
    (1, 1): [([0], GO(6, 8), [(0, 1)]), (((0, 9), (0, 10), (0, 12), (0, 11)), ATTACK, [(0, 200)])],
    (2, 0): [([300], FREE, [(1, 2)]), ([(1, 1), (0, 15)], FREE, [(1, 0)]), ([(1, 1), (0, 15)], START, 6), ([CLOCK_OF(6, 180)], COME, [(1, 0)]), ([(1, 6)], ATTACK, [(0, ALL)])],
    (2, 1): [([(0, 1), 600], FREE, [(0, 2)]), ([(0, 2), 1200], FREE, [(0, 0)]), ([(1, 1), (1, 2), (1, 4), (1, 15)], COME, [(1, 12)]), ([(0, 6)], ATTACK, [(1, ALL)])],
    (3, 0): [([IN(0, 0, 12, 6, 12, 6), 300], COME, [(1, 0), (1, 1), (1, 4), (1, 5), (1, 7)]), (((1, 2), (1, 3)), COME, [(1, 0), (1, 1), (1, 4), (1, 5), (1, 7)]), ([IN(0, 0, 12, 6, 12, 6), 300], GO(11, 14), [(0, ALL)]), ([900], COME, [(0, 13), (0, 0)])],
    (3, 1): [([IN(1, 0, 12, 6, 12, 6), (0, 2), (0, 3), 600], COME, [(0, 0), (0, 1), (0, 4), (0, 5), (0, 7)])],
    (4, 0): [([BEATEN(100), 900], COME, [(0, 2)]), ([(1, 6), 1500], COME, [(1, 8)]), ([1500], ATTACK, [(0, ALL)])],
    (4, 1): [([300], COME, [(1, 2)])],
    (5, 0): [([180], GO((0, 3)), [(0, 9)]), ([300], GO((0, 2)), [(0, 7)]), ([360], COME, [(1, 5)]), ([420], COME, [(0, 6)]), ([(1, 5), 900], COME, [(0, 0)]), ([(1, 5), 900], ATTACK, [(1, ALL)])],
    (5, 1): [([180], GO((1, 3)), [(1, 9)]), ([240], GO((1, 2)), [(1, 7)]), ([300], COME, [(0, 5)]), ([300], ATTACK, [(1, 7), (1, 9)]), ([600], COME, [(1, 0)]), ([600], ATTACK, [(1, ALL)]), ([660], COME, [(1, 6)])],
    (6, 0): [([180], COME, [(1, 2)]), ([(1, 2), 1500], COME, [(1, 0)])],
    (6, 1): [([30], COME, [(1, 1)]), ([90], COME, [(1, 2)]), ([1500], COME, [(0, 0)])],
    (7, 0): [([(0, 2)], ATTACK, [(1, 1)]), (((0, 1), (0, 5)), ATTACK, [(1, 1)]), ([IN(0, 3, 10, 11, 10, 11)], COME, [(1, 1)]), ([IN(0, 3, 10, 11, 10, 11)], ATTACK, [(1, 1)]),
             ((GONE(1, ALL, 9, 10, 9, 10),), ATTACK, [(0, 3)]), ([KEEPER(1, 0, 10)], ATTACK, [(0, 2)]), ([KEEPER(1, 0, 10)], START, 6), ([CLOCK_OF(6, 30)], COME, [(0, 7), (0, 8)])],
    (7, 1): [([180], GO(8, 1), [(1, 1)]), ([180], GO(6, 1), [(1, 6)]), ([(0, 4), 480], COME, [(1, 7), (1, 8)]), ([(0, 4), 480], ATTACK, [(1, 1), (1, 6)]), ([(0, 4), 480], GO(12, 6), [(1, 1)]),
             ([(0, 4), 480], GO(1, 10), [(1, 6)])],
}

TOGETHER, KEPT = 255, 7      # squads a side, in both games; how many of the player's side are kept for the players


def numbered(L):
    head, body = struct.pack('<I', len(L)), b''
    for q in L:
        head += struct.pack('<I', 4 + 4 * len(L) + len(body))
        body += q
    return head + body


CLOCK = 5       # one of 24 the game has


def event(kind, ifs, dos, any_=False):
    """What happens in a battle: marks, kind, how many conditions (the first says: all of the next n, or one of them) and commands"""
    row = lambda q, n: struct.pack('<%dH' % n, *(q + (0,) * n)[:n])
    return struct.pack('<4B', 0, kind, len(ifs) + 1, len(dos)) + row((0xFFFE if any_ else 0xFFFF, len(ifs)), 10) + b''.join(row(q, 10) for q in ifs) + b''.join(row(q, 8) for q in dos)


def battle(game, xl, stage, side, host):
    """The battle's file for who fights on DW2's side `side` (the player's is always the first one here). host: an ordinary battle of this game"""
    h = xl.read(host)
    o = U('<9I', h, 0) + (len(h),)
    parts = [h[o[i]:o[i + 1]] for i in range(1, 9)]
    army, number = [], []
    rules = RULES[stage, side]
    called = {who for _, what, L in rules if what == COME for who in L}
    for k, s in enumerate((side, 1 - side)):
        b = game.read(stage, 'ub%d' % s)
        L = [(i, b[32 * i:32 * i + 32]) for i in range(TOGETHER)]
        # (4: doubles, for one who changes sides; hidden ones nobody calls: with DW2's own story)
        L = [(i, r) for i, r in L if r[14] and U('<H', r, 8)[0] and r[19] != 4 and (r[19] not in (1, 2) or (k, r[15]) in called)][:TOGETHER - (0 if k else KEPT)]
        army.append(L)
        number.append({i: n for n, (i, _) in enumerate(L)})

    late = []

    def rows(k):
        plans, out = [], []
        for i, r in army[k]:
            x, z, facing, goal, home, _, life = U('<2H4BH', r, 0)
            role, kind, order, target = r[16:19] + r[21:22]
            soldiers = r[10] >= 123
            goal = goal or x // 50 << 4 | z // 50
            order = 1 if order == 6 else order
            wait = U('<H', r, 24)[0]
            if wait and order != 5:
                # He stands where he begins until so many seconds have passed (65535: until somebody says so), and fights whoever comes up to him. Who is to attack holds till then (order 2: until the enemy's
                # commander falls, whom all of them have for a target); who follows stays with the one he follows. Up to 1.29 they went to their first goals at once, and those who follow went after an enemy
                here = x // 50 << 4 | z // 50
                if order != 3:
                    late.append((wait, k, len(out), order, goal if goal != here else None))
                order, goal = 2 if order == 1 else order, here
            klass = role if role in (1, 2, 3, 4) else 6 if role == 5 else 7
            plan = struct.pack('<3H6B', life, person(game, r[10]), person(game, r[11]), min(r[14], 7), klass, min(max(kind, 1), 4), *((0, 0, 0) if soldiers else (1, 30, 45)))
            if plan not in plans:
                plans.append(plan)
            out.append(struct.pack('<2B2H10B', plans.index(plan), facing, x, z, goal >> 4, goal & 15, home >> 4, home & 15, number[k].get(r[15], 0), order, r[19] if r[19] in (1, 2) else 0,
                                   number[k if order == 3 else 1 - k].get(target, 0), 64, 0))
        if k == 0:      # the last seven are kept for the players: four places, two bodyguards, one who may join
            b, spare, last = game.read(stage, 'ub%d' % side), len(plans), len(out)
            spots = [b[32 * i:32 * i + 32] for i in range(251, 255)]
            plans += [struct.pack('<3H6B', 0, 541, 543, 0, 0, 1, 0, 0, 0)] * 4 + [struct.pack('<3H6B', 0, 543, 543, 0, 5, 1, 0, 0, 0)] * 2
            for i, r in enumerate(spots):
                x, z = U('<2H', r, 0)
                out.append(struct.pack('<2B2H10B', spare + i, r[4], x, z, x // 50, z // 50, x // 50, z // 50, 0, 0, 0, 0, 64, 0))
            for i in range(3):
                x, z = U('<2H', spots[0], 0)
                out.append(struct.pack('<2B2H10B', spare + 4 + min(i, 1), 0, x, z, x // 50, z // 50, x // 50, z // 50, 0, 3, 0, last, 64, 0))
        if len(plans) > 254:
            raise SystemExit('too many kinds of squads: %d' % len(plans))
        return struct.pack('<I', len(out)) + b''.join(out), struct.pack('<I', len(plans)) + b''.join(plans)
    L = rows(0) + rows(1)
    parts[0] = struct.pack('<5I', 4, *[20 + sum(map(len, L[:i])) for i in range(4)]) + b''.join(L)

    ways, doors, say, E = Ways(game, stage), b'', [], []
    E.append(event(1, [(0x1F,)], [(0x30, 0x0E), (0x2A, 100), (0x2B, 1), (0x2B, 0, 0x14), (0x25, CLOCK)]))      # the music, 100 minutes, what is to be done; a clock
    for i, f in enumerate(ways.flags):
        keepers, here = [g for g in ways.gates if g[2] == f], []
        for _, _, _, row, column in keepers:        # the edge as two blocks
            x, z = (row - 1) // 2, (column - 1) // 2
            here.append((0x20, len(doors) // 7, 0))
            doors += struct.pack('<7B', 3 * i, 3 * i + 1, 3 * i + 2, x, z, x + (row % 2 == 0), z + (column % 2 == 0))
        s, captain = keepers[0][:2]
        k = 0 if s == side else 1
        if captain in number[k]:
            say.append(b'11The gate has opened!\0')
            E.append(event(5, [(0x0C, k, number[k][captain], 2, 1)], here + [(0x1E, i, 1), (0x00, len(say) - 1)]))
    fell = lambda k, i: (0x0C, k, number[k][i], 2, 1)
    sets_off = lambda w, k, i, order, goal: [(ATTACK, 2, k, i, 2, 1)] * (order == 1) + ([(0x16, 2, k, i, goal >> 4, goal & 15)] if goal else [])      # somebody who waited (late)
    everybody = lambda k: sorted({number[k][r[15]] for _, r in army[k] if r[15] in number[k]})      # the leaders of a side

    def told(w):
        """A condition as the game has it: a list of them (one for each army when anybody of a side is asked for)"""
        if isinstance(w, int):
            return [(0, CLOCK, w, 3)]
        if w[0] == 'clock':
            return [(0, w[1], w[2], 3)]
        if w[0] == 'beaten':
            return [(0x0A, w[1], 3)]
        if w[0] == 'keeper':
            return [fell(w[1], i) for i, r in army[w[1]] if r[18] == 5 and r[6] == w[2] << 4 | w[3]]
        if len(w) == 5:
            kind, k, i, place, there = w
            return [(kind, 2, 2, 0, *place, there)] if k == 2 else [(kind, 0, k, n, *place, there) for n in everybody(k)] if i is ALL else [(kind, 2, k, number[k][i], *place, there)] if i in number[k] else []
        return [fell(*w)] if w[1] in number[w[0]] else []
    for when, what, whom in rules:
        every = isinstance(when, tuple)
        when = [q for w in when for q in told(w)]
        if what == START:
            if when:
                E.append(event(5, when, [(START, whom)], any_=not every))
            continue
        if isinstance(what, tuple):
            place = what[1]
            if len(place) == 1:
                (k, i), = place
                r = dict(army[k])[i]
                place = [v // 50 for v in U('<2H', r, 0)]
            # (one by one: not those who keep a post or a gate, they never walk in this game, nor armies that come later)
            dos = [(what[0], 2, k, n, *place) for k, a in whom for n, (i, r) in enumerate(army[k]) if (a is ALL or r[15] == a) and r[18] not in (4, 5) and r[19] not in (1, 2)]
            whom = []
        else:
            whom = [(k, number[k][i]) for k, n in whom for i in ({r[15] for _, r in army[k]} if n is ALL else (n,)) if i in number[k]]
            dos = [(COME, 0, k, i) for k, i in whom] if what == COME else [(ATTACK, 0, k, i, was, 1) for k, i in whom for was in (2, 7)] if what == ATTACK else []
        dos = [q for w in late if w[0] == 65535 and what in (ATTACK, FREE) and (w[1], number[w[1]].get(army[w[1]][w[2]][1][15])) in whom for q in sets_off(*w)] + dos
        if when and dos:
            E.append(event(5, when, dos[:250], any_=not every))
    for w in sorted({q[0] for q in late} - {65535}):
        dos = [q for v in late if v[0] == w for q in sets_off(*v)]
        if dos:
            E.append(event(5, [(0, CLOCK, w, 3)], dos))
    E.append(event(7, [(0x0F, 1, 0, 0, 2)], [(0x2C, 2)]))       # the enemy's commander has fallen
    E.append(event(8, [(0x0C, 0, 0, 2, 1)], [(0x2C, 3)]))       # ours has
    parts[1], parts[2], parts[3] = numbered(E), numbered(say or [b'60(dummy)\0']), numbered([b'60(dummy)\0'])
    parts[4], parts[5], parts[6] = bytes(4), doors + bytes(4 - len(doors) % 4), b'\xff' * 32
    head, body = [8], b''
    for q in parts:
        head.append(36 + len(body))
        body += q + bytes(-len(q) % 4)
    return struct.pack('<9I', *head) + body
