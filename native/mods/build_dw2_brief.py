"""The small map in relief, of the briefing and the pause, made of a stage of Dynasty Warriors 2 itself: its ground, hills, water, walls and houses seen from
above, laid over their own heights (build_dw2.py; the file's form in docs/06_DW2_MODE.md)."""
import math, struct
DOTS, SQUARES, LAND = 256, 64, 80000.0      # the picture, the net under it, the size of the land; 100 of its steps are one here


def middle(w, h, bits, dots, pal):
    """The colour a picture has as a whole, and how much of it is solid: what one can see through does not count"""
    c = [((v & 31) << 3, (v >> 5 & 31) << 3, (v >> 10 & 31) << 3, 0 if v >> 15 else 1) for v in pal]
    c += [(0, 0, 0, 0)] * (256 - len(c))
    count = [0] * 256
    for d in dots:
        if bits == 8:
            count[d] += 1
        else:
            count[d & 15] += 1
            count[d >> 4] += 1
    n = sum(k * c[i][3] for i, k in enumerate(count))
    return tuple(sum(k * c[i][3] * c[i][j] for i, k in enumerate(count)) / max(n, 1) for j in range(3)), n / max(sum(count), 1)


class Above:
    """The land seen from above: the colour and the height of each dot"""
    def __init__(s):
        s.colour = [[(30., 26., 20.)] * DOTS for _ in range(DOTS)]
        s.high = [[1e9] * DOTS for _ in range(DOTS)]        # (up is less)

    def triangle(s, P, C, solid=True, part=1.):
        k = DOTS / LAND
        (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = [(p[0] * k, p[1], p[2] * k) for p in P]
        area = (x1 - x0) * (z2 - z0) - (x2 - x0) * (z1 - z0)
        if abs(area) < 1e-6:
            return
        for z in range(max(int(min(z0, z1, z2)), 0), min(int(max(z0, z1, z2)) + 1, DOTS)):
            for x in range(max(int(min(x0, x1, x2)), 0), min(int(max(x0, x1, x2)) + 1, DOTS)):
                px, pz = x + .5, z + .5
                a = ((x1 - px) * (z2 - pz) - (x2 - px) * (z1 - pz)) / area
                b = ((x2 - px) * (z0 - pz) - (x0 - px) * (z2 - pz)) / area
                c = 1 - a - b
                if min(a, b, c) < -.02:
                    continue
                y = a * y0 + b * y1 + c * y2
                if y > s.high[z][x] + (0 if solid else 40):
                    continue
                if solid or s.high[z][x] > 1e8:     # (a river between its banks, where there is no other ground)
                    s.high[z][x] = y
                s.colour[z][x] = tuple(o * (1 - part) + part * v for o, v in zip(s.colour[z][x], C))

    def close(s, rounds=5):
        """Dots nothing lies on, along the foot of the hills: like those beside them"""
        for _ in range(rounds):
            new = []
            for z in range(DOTS):
                for x in range(DOTS):
                    if s.high[z][x] > 1e8:
                        N = [(j, i) for j in range(max(z - 1, 0), min(z + 2, DOTS)) for i in range(max(x - 1, 0), min(x + 2, DOTS)) if s.high[j][i] < 1e8]
                        if len(N) > 2:
                            new.append((z, x, sum(s.high[j][i] for j, i in N) / len(N), tuple(sum(s.colour[j][i][k] for j, i in N) / len(N) for k in range(3))))
            for z, x, y, c in new:
                s.high[z][x], s.colour[z][x] = y, c

    def strips(s, L, tone, move=None, solid=True, part=1., dull=1.):
        for q in L:
            n = len(q['pos']) // 3
            t, full = tone(q['tex'])
            if full < .6 and solid:         # leaves and the like
                continue
            P = [q['pos'][3 * i:3 * i + 3] for i in range(n)]
            if move:
                P = [move(p) for p in P]
            c = q['col']
            for i in range(0, n - 2, 3 if q['prim'] & 7 == 3 else 1):
                s.triangle(P[i:i + 3], [sum(c[3 * (i + k) + j] for k in range(3)) / 384 * t[j] * dull for j in range(3)], solid, part)


def brief(tones, points, tiles, hills, things, water):
    """points: those of .stg; tiles: which picture each kind of square has; hills: strips of the land; things: (strips, how they stand in the land); water:
    strips -> the colour of each dot, the height at each corner of the net"""
    A = Above()
    # The land darkens single points: the shade of a tree or a tent, soft in the battle. From above, without the trees, those were black specks: each point is as
    # bright as the brighter ones of the 25 around it, and between the points it goes over from one to the other
    def bright(x, z):
        L = sorted((sum(q[4:7]), q[4:7]) for j in range(max(z - 2, 0), min(z + 3, 161)) for i in range(max(x - 2, 0), min(x + 3, 161)) for q in (points[161 * j + i],) if q[9] & 7)
        return L[len(L) * 4 // 5][1] if L else (128, 128, 128)
    shine = [[bright(x, z) for x in range(161)] for z in range(161)]
    tone = lambda t: tones.get(t, ((60, 55, 45), 1.))
    for z in range(DOTS):
        for x in range(DOTS):
            i, j = x * 160 // DOTS, z * 160 // DOTS
            p = points[161 * j + i]
            if p[8] >= len(tiles) or not p[9] & 7:
                continue
            q = points[161 * j + i + 1], points[161 * j + 161 + i], points[161 * j + 162 + i]
            fx, fz = x * 160 / DOTS - i, z * 160 / DOTS - j
            A.high[z][x] = (p[3] * (1 - fx) + q[0][3] * fx) * (1 - fz) + (q[1][3] * (1 - fx) + q[2][3] * fx) * fz
            light = [(shine[j][i][k] * (1 - fx) + shine[j][i + 1][k] * fx) * (1 - fz) + (shine[j + 1][i][k] * (1 - fx) + shine[j + 1][i + 1][k] * fx) * fz for k in range(3)]
            A.colour[z][x] = tuple(v * w / 128 for v, w in zip(tone(tiles[p[8]])[0], light))
    A.strips(hills, tone)
    for L, move in things:
        A.strips(L, tone, move, dull=.8)
    for L in water:
        A.strips(L, lambda t: ((44, 74, 104), 1.), solid=False, part=.55)
    A.close()
    known = sorted(y for row in A.high for y in row if y < 1e8)
    low, top = known[len(known) * 9 // 10], known[len(known) // 200]        # where nothing is, the land is flat
    H = [[y if y < 1e8 else low for y in row] for row in A.high]
    k = min(2., 70 * 100 / max(low - top, 1))       # the game's own maps are 80 to 90 high at most

    def height(gx, gz):
        x0, z0 = gx * DOTS // SQUARES, gz * DOTS // SQUARES
        near = sorted(H[min(max(z, 0), DOTS - 1)][min(max(x, 0), DOTS - 1)] for z in range(z0 - 2, z0 + 2) for x in range(x0 - 2, x0 + 2))
        return min(max((near[4] - low) * k / 100, -92.), 10.)
    Y = [[height(x, z) for x in range(SQUARES + 1)] for z in range(SQUARES + 1)]
    # what stands steep is darker or brighter, as if the light came from the north-west
    for z in range(DOTS):
        for x in range(DOTS):
            dx = H[z][min(x + 1, DOTS - 1)] - H[z][max(x - 1, 0)]
            dz = H[min(z + 1, DOTS - 1)][x] - H[max(z - 1, 0)][x]
            shade = min(max(1 + (dx + dz) / 2600, .5), 1.2)
            A.colour[z][x] = tuple(min(max(v * shade * 1.2, 0), 255) for v in A.colour[z][x])
    return A.colour, Y


def model(Y, light, pictures, material):
    """The file: its pictures, one material, the light, the net in strips, and the heights every 25 steps for what is drawn on it"""
    step, out = LAND / 100 / SQUARES, []

    def normal(x, z):
        a = (Y[z][min(x + 1, SQUARES)] - Y[z][max(x - 1, 0)]) / (2 * step)
        b = (Y[min(z + 1, SQUARES)][x] - Y[max(z - 1, 0)][x]) / (2 * step)
        r = math.sqrt(a * a + 1 + b * b)
        return a / r, -1 / r, b / r
    for z in range(SQUARES):
        P = [(x, zz) for x in range(SQUARES + 1) for zz in (z, z + 1)]
        for i in range(0, len(P) - 2, 54):
            q = P[i:i + 56]
            n = len(q)
            pos = [v for x, zz in q for v in (x * step, Y[zz][x], zz * step)]
            nrm = [v for x, zz in q for v in normal(x, zz)]
            uv = [v for x, zz in q for v in (x * .996 / SQUARES + .002, zz * .996 / SQUARES + .002)]
            b = struct.pack('<4I', 0x8000 | n, 0x300E4000, 0x412, 0)
            b += struct.pack('<I%df' % (9 * n), 0x68008002 | 3 * n << 16, *pos, *nrm, *[127.] * (3 * n)) + struct.pack('<I%df' % (2 * n), 0x64008002 + 3 * n | n << 16, *uv)
            size = (20 + len(b) + 4 + 15) // 16 * 16
            out.append((struct.pack('<5I', 0x6C028000, 1, 0, 0, size // 16) + b).ljust(size - 4, b'\0') + struct.pack('<I', 0x14000100))
    net = struct.pack('<4I', 0x10, 0x80000001, 0, 0) + struct.pack('<iIIi', -1, 0, len(out), 0) + b''.join(out)
    n = int(LAND / 2500)
    high = [Y[z * SQUARES // n][x * SQUARES // n] for z in range(n + 1) for x in range(n + 1)]
    parts = [pictures, material, light, net, b'', b'', struct.pack('<4i', n, n, 0, 0) + struct.pack('<%df' % len(high), *high), b'']
    head, body = [], b''
    for p in parts:
        head.append(0x30 + len(body) if p else 0)
        body += p + bytes(-len(p) % 16)
    return struct.pack('<12I', *head, 0, 0, 0, 0) + body
