"""Sets the names of the generic officers in the narrow lettering the game has only for its 42 characters.

Usage: python -I build_names.py <Xtreme Legends .iso> <LINKDATA.IDX> <SLUS elf> <output names.bin> [preview .ppm]

The disc image is only read. The names of the characters are pictures: a large one on the versus screen (archive 10, one of 160x64 each) and
a small one in the rankings (part 10 of archive 0xB4, two columns of 92x32). The letters are cut out of the large ones; the few that do
not occur in them, or never without touching another, are drawn here (MISSING). The result holds a picture of
both sizes for every name from 42 on; host/dw4ce_officer_names.cpp puts them in their places. It is made of the game's pictures: never give
it away.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import SECTOR, Picture, linkdata_start  # noqa: E402

MAGIC, VERSION = 0x4E344544, 1  # "DE4N"; dw4ce_officer_names.cpp knows them too
CHARACTERS, NAMES, POINTERS = 42, 286, 0x3345B0
VERSUS, RANKING, RANKING_PART = 10, 0xB4, 10
W, H = 160, 64  # on the versus screen
CELL_W, CELL_H = 92, 32  # in the rankings
TOP, FOOT = 17, 56  # the rows of the large pictures letters have a part in
SPACE, GAP = 8, 1

# From row 17 on, one digit a pixel, 0 to F
MISSING = {
    'F': '''
000000000000000000
4BEFFFFFFFFFFFFFF2
002EFFFFA99ACFFFF2
000BFFFF200002BFF2
000AFFFF2000000CF2
0009FFFF20000004F2
0009FFFF20000000D2
0009FFFF20000000A2
0009FFFF2000140082
0009FFFF2000360020
0009FFFF2000660000
0009FFFF2000A60000
0009FFFF2002E60000
0009FFFF200BF60000
0009FFFF88DFF60000
0009FFFFFFFFF60000
0009FFFF44BFF60000
0009FFFF2009F60000
0009FFFF2001E60000
0009FFFF2000960000
0009FFFF2000660000
0009FFFF2000360000
0009FFFF2000250000
0009FFFF2000000000
0009FFFF2000000000
0009FFFF2000000000
000AFFFF2000000000
000BFFFF3000000000
003FFFFFA000000000
4CFFFFFFFDA0000000
''',
    'E': '''
0000000000000000000
5CFFFFFFFFFFFFFF500
004FFFFE999BEFFF500
000DFFFB000018FF500
000CFFFB000000AF500
000BFFFB0000002F500
000BFFFB0000000B500
000BFFFB00011008500
000BFFFB00054005500
000BFFFB00064002200
000BFFFB00094000000
000BFFFB000C4000000
000BFFFB002F4000000
000BFFFB00BF4000000
000BFFFD8DFF4000000
000BFFFFFFFF4000000
000BFFFC27FF4000000
000BFFFB007F4000000
000BFFFB001F4000000
000BFFFB000B4000000
000BFFFB00084000020
000BFFFB00054000090
000BFFFB00034000380
000BFFFB00000000870
000BFFFB00000000D50
000CFFFB00000006F40
000CFFFC0000002EF30
000DFFFE100005EFF10
004FFFFFD99ADFFFF00
5CFFFFFFFFFFFFFFD00
''',
    'K': '''
00000000000000000000000
4BEFFFFFFC30006DFFFFFC0
002EFFFF800000009FFE400
000BFFFF200000006FF4000
000AFFFF00000000AF60000
0009FFFF00000004F900000
0009FFFF0000002EB000000
0009FFFF000001CD1000000
0009FFFF00000AE30000000
0009FFFF00007F400000000
0009FFFF0005F7000000000
0009FFFF003EA0000000000
0009FFFF01DF50000000000
0009FFFF0BFFD0000000000
0009FFFF9FFFF6000000000
0009FFFFFFFFFD000000000
0009FFFF9FFFFF700000000
0009FFFF09FFFFE10000000
0009FFFF02FFFFF80000000
0009FFFF008FFFFE1000000
0009FFFF001EFFFF9000000
0009FFFF0007FFFFF200000
0009FFFF0001EFFFF900000
0009FFFF00006FFFFF30000
0009FFFF00000DFFFFB0000
0009FFFF000006FFFFF4000
000AFFFF000001EFFFFC000
000BFFFF200000AFFFFF700
003FFFFF800000BFFFFFF60
4CFFFFFFFD401DFFFFFFFFD
''',
    'A': '''
000000000040000000000
0000000000D1000000000
0000000003F5000000000
0000000007FA000000000
000000000CFE000000000
000000001FFF300000000
000000006FFF800000000
00000000AFFFC00000000
00000000EFFFF10000000
00000004FFFFF60000000
00000008CFFFFA0000000
0000000D5DFFFE0000000
0000002F19FFFF4000000
0000007B05FFFF8000000
000000B701FFFFD000000
000001F200BFFFF200000
000005D0007FFFF700000
00000A90002FFFFB00000
00000E40000DFFFF10000
00003E000009FFFF50000
00008FDDDDDEFFFF90000
0000CCBBBBBBEFFFD0000
0002F1000000AFFFF3000
0006C00000006FFFF7000
000B700000002FFFFC000
001F400000000DFFFF100
006F2000000009FFFF600
00DF2000000006FFFFC00
09FF9000000009FFFFF60
BFFFFE800008DFFFFFFF9
''',
    'j': '''
00003A5000
0001EFF300
0005FFF800
0007FFFA00
0006FFF900
0002FFF400
00005D8000
0000000000
0000000000
0000000000
00AFFFF800
0009FFF800
0005FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0004FFF800
0003FFF700
2712FFF600
BF62FFF500
EF71FFF200
EF70FFD000
AFA3FF6000
2DFFF90000
''',
    'r': '''
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000002850
0CFFFF803EFF4
00CFFF81DFFF8
008FFF87FFFF8
007FFF9EAEFF6
007FFFE905FE1
007FFFF300220
007FFFE000000
007FFFB000000
007FFFA000000
007FFF9000000
007FFF8000000
007FFF8000000
007FFF8000000
007FFF8000000
007FFF8000000
007FFF8000000
007FFF8000000
008FFF9000000
00CFFFD100000
0CFFFFFE40000
''',
    'f': '''
00000049A830
00001BFBDFF4
0000AFE07FFC
0004FFD08FFF
000AFFD07FFC
000EFFD01BB3
001FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
1FFFFFFFD000
1FFFFFFFD000
023FFFE21000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFD00000
002FFFE00000
002FFFE00000
007FFFF40000
1DFFFFFFA000
''',
    'k': '''
0000000000000000
1EFFFF3000000000
01EFFF3000000000
00BFFF3000000000
00AFFF3000000000
00AFFF3000000000
00AFFF3000000000
00AFFF3000000000
00AFFF3000000000
00AFFF3000000000
00AFFF300DFFFFB0
00AFFF3000AFF500
00AFFF30007F7000
00AFFF3000AB0000
00AFFF3003E20000
00AFFF300C700000
00AFFF307C000000
00AFFF32ED000000
00AFFF3BFF500000
00AFFF8FFFB00000
00AFFFFFFFF30000
00AFFF9AFFFA0000
00AFFF34FFFF1000
00AFFF30CFFF8000
00AFFF305FFFE100
00AFFF300DFFF600
00AFFF3007FFFD00
00BFFF4001FFFF50
01EFFF8000DFFFD1
1EFFFFF809FFFFFD
''',
    'y': '''
00000000000000
00000000000000
00000000000000
00000000000000
00000000000000
00000000000000
00000000000000
00000000000000
00000000000000
00000000000000
BFFFFFD007FFFA
1DFFFE10004FC0
06FFFD00000F50
01FFFF10001F10
00BFFF40004B00
007FFF80007800
003FFFC000A400
000EFFF200E100
0009FFF603C000
0005FFFA068000
0001FFFE0A4000
0000CFFF3D1000
00008FFFAC0000
00003FFFF80000
00000EFFF40000
00000AFFF10000
000006FFC00000
000002FF800000
000000CF400000
0000008F100000
0000004C000000
00000058000000
00000095000000
06E500C1000000
1EFD02B0000000
3FFF0670000000
3FFF1D20000000
0EFFEB00000000
06FFE200000000
''',
    'l': '''
00000000
5EFFFF20
02FFFF20
00EFFF20
00DFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00CFFF20
00DFFF20
00EFFF30
03FFFF70
5FFFFFF9
''',
    'z': '''
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0BFFFFFFFFFF7
0BFB655AFFFF2
0BB0000CFFFB0
0B50003FFFF50
0B10009FFFE00
070001EFFF800
000007FFFF200
00000DFFFB000
00004FFFF5000
0000AFFFE0000
0001FFFF80000
0007FFFF20000
000DFFFB00000
004FFFF500024
00AFFFD000064
02FFFF70000B3
07FFFF20003F2
0DFFFA0002DF1
4FFFF967AFFF0
AFFFFFFFFFFE0
''',
    'c': '''
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000000000000
0000037972000
00008FEFFE500
0006FE15FFE20
002EF800FFF90
009FF400DFFD0
01EFF100CFFE0
04FFF0009FFC0
08FFF0002EF50
0AFFF00000100
0CFFF00000000
0DFFF10000000
0DFFF30000000
0DFFF60000000
0BFFF90000000
09FFFD0000000
06FFFF4000000
02FFFFB000093
00CFFFF8006D0
005FFFFFEEF50
000AFFFFFFA00
0001BFFFFA100
0000058840000
''',
    't': '''
0000000000
0000000000
0000012000
0000057000
00000C7000
00004F7000
0000CF7000
0006FF7000
002EFF7000
00CFFF7000
0AFFFFFFFB
6FFFFFFFFB
12AFFF8221
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
00AFFF7000
009FFF7001
008FFF8029
005FFFD4C4
000CFFFFB0
0002DFFC10
0000033000
''',
    's': '''
00000000000
00000000000
00000000000
00000000000
00000000000
00000000000
00000000000
00000000000
00000000000
00038830410
005FFFF9D20
01EF718FF30
06FF000AF30
0AFF1002F40
0CFF8000A40
0DFFF400650
0CFFFE30120
0AFFFFE3000
05FFFFFD100
00DFFFFFA00
003FFFFFF40
0006FFFFFA0
00008FFFFD0
050009FFFF0
0A1000BFFF0
0A60003FFD0
09C0000FFA0
09F6001FF60
08FF618FD10
08ACFFFE300
04004872000
''',
}


def names(elf):
    """All names as text, by number."""
    entry_count = struct.unpack_from('<H', elf, 44)[0]
    table = struct.unpack_from('<I', elf, 28)[0]
    loads = [struct.unpack_from('<IIIIII', elf, table + 32 * k) for k in range(entry_count)]

    def at(address):
        for kind, offset, start, _, size, _ in loads:
            if kind == 1 and start <= address < start + size:
                return offset + address - start
        raise SystemExit('nothing at %X' % address)
    out = []
    for n in range(NAMES):
        p = at(struct.unpack_from('<I', elf, at(POINTERS + 4 * n))[0])
        out.append(elf[p:elf.index(b'\0', p)].decode('latin-1'))
    return out


def archive(iso_path, idx_path, number):
    sector, count = struct.unpack_from('<II', open(idx_path, 'rb').read(), (number + 1) * 16)
    with open(iso_path, 'rb') as iso:
        iso.seek((linkdata_start(iso) + sector) * SECTOR)
        return iso.read(count * SECTOR)


def ink_of(pic, width, height, left=0, top=0):
    """How much of a letter each pixel is, 0 to 1: the outline is black."""
    full = max(c[0] for c in pic.palette)
    return [[pic.palette[pic.at(left + x, top + y)][0] / full if pic.palette[pic.at(left + x, top + y)][0] >= 40 else 0.0
             for x in range(width)] for y in range(height)]


# ---------------------------------------------------------------- the letters

def box(part):
    return min(x for x, _ in part), min(y for _, y in part), max(x for x, _ in part), max(y for _, y in part)


def parts(ink, least):
    """What hangs together in a picture, from left to right; the dot of an i belongs to the stem under it."""
    seen, found = set(), []
    for x in range(W):
        for y in range(H):
            if ink[y][x] < least or (x, y) in seen:
                continue
            todo, part = [(x, y)], []
            seen.add((x, y))
            while todo:
                a, b = todo.pop()
                part.append((a, b))
                for p in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                    if 0 <= p[0] < W and 0 <= p[1] < H and p not in seen and ink[p[1]][p[0]] >= least:
                        seen.add(p)
                        todo.append(p)
            if len(part) > 3:
                found.append(part)
    dots = [p for p in found if box(p)[3] < 27]
    rest = [p for p in found if box(p)[3] >= 27]
    for dot in dots:
        middle = (box(dot)[0] + box(dot)[2]) / 2
        under = [p for p in rest if box(p)[1] > box(dot)[3]]
        if under:
            min(under, key=lambda p: abs((box(p)[0] + box(p)[2]) / 2 - middle)).extend(dot)
    return sorted(rest, key=lambda p: box(p)[0])


def letters(pictures, texts):
    """The letters, each a list of rows, and how far apart two of them stand."""
    cuts = []
    for pic, text in zip(pictures, texts):
        ink, plain = ink_of(pic, W, H), text.replace(' ', '')
        for least in (0.2, 0.3, 0.45, 0.6, 0.7):
            found = parts(ink, least)
            if len(found) == len(plain):
                cuts.append((least, text, ink, dict(zip((i for i, c in enumerate(text) if c != ' '), found))))
                break
    wide = lambda part: box(part)[2] - box(part)[0]
    usual = {}
    for _, text, _, found in cuts:
        for i, part in found.items():
            usual.setdefault(text[i], []).append(wide(part))
    usual = {c: sorted(v)[len(v) // 2] for c, v in usual.items()}
    alphabet, gaps = {}, {}
    for least, text, ink, found in cuts:
        if any(abs(wide(part) - usual[text[i]]) > 3 for i, part in found.items()):
            continue  # as many pieces as letters, but not the letters: two hang together and another is broken
        for i, part in found.items():
            left, _, right, _ = box(part)
            if text[i] not in alphabet or least < alphabet[text[i]][0]:
                own = set(part)
                near = lambda x, y: any((x + a, y + b) in own for a in (-1, 0, 1) for b in (-1, 0, 1))
                alphabet[text[i]] = least, [[ink[y][x] if near(x, y) else 0.0 for x in range(left, right + 1)] for y in range(TOP, FOOT)]
            if i + 1 in found:
                gaps.setdefault(text[i:i + 2], []).append(box(found[i + 1])[0] - right - 1)
    alphabet = {c: rows for c, (_, rows) in alphabet.items()}
    for c, art in MISSING.items():
        rows = [[int(v, 16) / 15 for v in line] for line in art.split()]
        alphabet[c] = rows + [[0.0] * len(rows[0])] * (FOOT - TOP - len(rows))
    return alphabet, {pair: sorted(v)[len(v) // 2] for pair, v in gaps.items()}


def written(text, alphabet, gaps):
    """The name in the letters of the large pictures, on rows TOP to FOOT."""
    rows = [[] for _ in range(FOOT - TOP)]
    for i, c in enumerate(text):
        letter = alphabet.get(c)
        if letter is None:
            blank = SPACE if c == ' ' else 0
            if c != ' ':
                print('no letter for %r in %r' % (c, text))
            for row in rows:
                row += [0.0] * blank
            continue
        apart = 0 if not i or text[i - 1] == ' ' else gaps.get(text[i - 1] + c, GAP)
        for row, line in zip(rows, letter):
            if apart < 0:
                for k in range(-apart):
                    row[len(row) + apart + k] = max(row[len(row) + apart + k], line[k])
                row += line[-apart:]
            else:
                row += [0.0] * apart + line
    return rows


def resized(rows, wide, high):
    """The picture in another size; every pixel is the mean of what it covers."""
    def line(values, n):
        out, step = [], len(values) / n
        for i in range(n):
            a, b, total = i * step, (i + 1) * step, 0.0
            k = int(a)
            while k < b and k < len(values):
                total += values[k] * (min(b, k + 1) - max(a, k))
                k += 1
            out.append(total / step)
        return out
    across = [line(row, wide) for row in rows]
    return [list(v) for v in zip(*[line(list(column), high) for column in zip(*across)])]


# ---------------------------------------------------------------- the outline

def spread(ink, reach):
    """The ink run out over the pixels around it, as the outline is."""
    weights = [2.718 ** (-(k * k) / (2 * reach * reach)) for k in range(-4, 5)]
    total = sum(weights)
    width, height = len(ink[0]), len(ink)
    across = [[sum(weights[k + 4] * row[x + k] for k in range(-4, 5) if 0 <= x + k < width) / total for x in range(width)] for row in ink]
    return [[sum(weights[k + 4] * across[y + k][x] for k in range(-4, 5) if 0 <= y + k < height) / total for x in range(width)] for y in range(height)]


class Style:
    """How the letters of one of the two sizes are coloured, learnt from the game's own names in that size."""

    STEPS = 64

    def __init__(self, palette, samples, reach):
        # samples: (ink, alpha) of whole pictures
        self.palette, self.reach = palette, reach
        sums = [[0.0, 0] for _ in range(self.STEPS + 1)]
        height = len(samples[0][0])
        self.gain = [0.0] * height
        for ink, alpha in samples:
            for y, row in enumerate(spread(ink, reach)):
                self.gain[y] = max(self.gain[y], max(ink[y]))
                for x, v in enumerate(row):
                    if ink[y][x] == 0:
                        s = sums[min(self.STEPS, int(v * 2 * self.STEPS))]
                        s[0] += alpha[y][x]
                        s[1] += 1
        self.alpha, last = [], 0.0
        for total, count in sums:
            last = max(last, total / count) if count > 3 else last
            self.alpha.append(last)
        self.alpha[0] = 0.0
        self.full = max(c[0] for c in palette)

    def coloured(self, ink):
        black = [k for k, c in enumerate(self.palette) if c[0] < 20]
        light = [k for k, c in enumerate(self.palette) if c[3] >= 128]
        out = []
        for y, row in enumerate(spread(ink, self.reach)):
            for x, v in enumerate(row):
                want = ink[y][x] * (self.gain[y] or 1) * self.full
                if want >= 20:
                    out.append(min(light, key=lambda k: abs(self.palette[k][0] - want)))
                else:
                    alpha = self.alpha[min(self.STEPS, int(v * 2 * self.STEPS))]
                    out.append(min(black, key=lambda k: abs(self.palette[k][3] - alpha)))
        return out


def rows_with_ink(ink):
    used = [y for y, row in enumerate(ink) if max(row) > 0.5]
    return used[0], used[-1]


def packed(index):
    return bytes(index[i] | index[i + 1] << 4 for i in range(0, len(index), 2))


def main():
    iso, idx, elf_path, out_path = sys.argv[1:5]
    texts = names(open(elf_path, 'rb').read())
    large = archive(iso, idx, VERSUS)
    pictures = [Picture(large, 3 * SECTOR * n) for n in range(CHARACTERS)]
    if (pictures[0].w, pictures[0].h) != (W, H):
        raise SystemExit('the names of the versus screen are not where they are expected')
    data = archive(iso, idx, RANKING)
    number = struct.unpack_from('<I', data)[0]
    sizes = struct.unpack_from('<%dI' % number, data, 4)
    small = Picture(data, (4 + 4 * number + 15) // 16 * 16 + sum(sizes[:RANKING_PART]) * 16)
    if (small.w, small.h) != (2 * CELL_W, CHARACTERS // 2 * CELL_H):
        raise SystemExit('the names of the rankings are not where they are expected')

    alphabet, gaps = letters(pictures, texts)
    alpha_of = lambda pic, w, h, left=0, top=0: [[pic.palette[pic.at(left + x, top + y)][3] for x in range(w)] for y in range(h)]
    cells = [(n // (CHARACTERS // 2) * CELL_W, n % (CHARACTERS // 2) * CELL_H) for n in range(CHARACTERS)]
    small_ink = [ink_of(small, CELL_W, CELL_H, *c) for c in cells]
    styles = (Style(pictures[0].palette, [(ink_of(p, W, H), alpha_of(p, W, H)) for p in pictures], 1.5),
              Style(small.palette, [(ink, alpha_of(small, CELL_W, CELL_H, *c)) for ink, c in zip(small_ink, cells)], 1.2))

    # where the letters stand in the small pictures, from a name with neither a deep letter nor a long line: Zhao Yun
    model = written(texts[0], alphabet, gaps)
    a, b = rows_with_ink(model)
    top, foot = rows_with_ink(small_ink[0])
    left = min(x for row in small_ink[0] for x, v in enumerate(row) if v > 0.5)
    right = max(x for row in small_ink[0] for x, v in enumerate(row) if v > 0.5)
    down, across = (foot - top + 1) / (b - a + 1), (right - left + 1) / len(model[0])
    high = round((FOOT - TOP) * down)
    start = round(top - a * down)

    def both(text):
        line = written(text, alphabet, gaps)
        wide = min(len(line[0]), W - 10)
        fit = resized(line, wide, FOOT - TOP) if wide < len(line[0]) else line
        margin = (W - wide) // 2
        big = [[0.0] * W for _ in range(H)]
        for y, row in enumerate(fit):
            big[TOP + y][margin:margin + wide] = row
        wide = min(round(len(line[0]) * across), CELL_W - left - 2)
        little = [[0.0] * CELL_W for _ in range(CELL_H)]
        for y, row in enumerate(resized(line, wide, high)):
            if 0 <= start + y < CELL_H:
                little[start + y][left:left + wide] = [min(1.0, v * 1.12) for v in row]
        return styles[0].coloured(big), styles[1].coloured(little)

    made = [both(text) for text in texts[CHARACTERS:]]
    with open(out_path, 'wb') as out:
        out.write(struct.pack('<4I', MAGIC, VERSION, CHARACTERS, len(made)))
        for big, little in made:
            out.write(packed(big) + packed(little))
    print('names: %d in the narrow lettering, %d KB' % (len(made), os.path.getsize(out_path) // 1024))
    if len(sys.argv) > 5:
        preview(sys.argv[5], pictures, small, cells, both(texts[0]), both('Sun Shang Xiang'), made, texts)


def preview(path, pictures, small, cells, zhao, sun, made, texts):
    """The game's own Zhao Yun and Sun Shang Xiang beside those set here, then officers."""
    own = lambda n: (pictures[n].index, [small.at(cells[n][0] + x, cells[n][1] + y) for y in range(CELL_H) for x in range(CELL_W)])
    pick = [texts.index(t) - CHARACTERS for t in ('Fu Shi Ren', 'Fa Zheng', 'Kong Xiu', 'Deng Ai', 'Hu Che Er', 'Jinhuan Sanjie', 'Dailai Dongzhu', 'Sha Moke',
                                                  'Xiahou En', 'Mang Yachang', 'Ling Tong', 'Huangfu Song', 'Kuai Liang', 'Huang Cheng Yuan', 'Merchant', 'Yong Kai')]
    show = [own(0), zhao, own(13), sun] + [made[k] for k in pick]
    columns, rows = 4, (len(show) + 3) // 4
    width, height = columns * (W + CELL_W), rows * H
    image = [(70, 60, 50)] * (width * height)
    for i, (big, little) in enumerate(show):
        x0, y0 = i % columns * (W + CELL_W), i // columns * H
        for w, h, dx, dy, index, palette in ((W, H, 0, 0, big, pictures[0].palette), (CELL_W, CELL_H, W, 16, little, small.palette)):
            for k, v in enumerate(index):
                r, g, b, a = palette[v]
                a = min(1.0, a / 128)
                at = (y0 + dy + k // w) * width + x0 + dx + k % w
                image[at] = tuple(int(c * a + d * (1 - a)) for c, d in zip((r, g, b), image[at]))
    with open(path, 'wb') as f:
        f.write(b'P6 %d %d 255\n' % (width, height) + bytes(v for p in image for v in p))


if __name__ == '__main__':
    main()
