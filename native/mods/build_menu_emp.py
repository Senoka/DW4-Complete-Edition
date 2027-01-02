"""Makes the lettering of the Graphics page and of the new rows of the other pages in Empires' OPTIONS out of the game's own pictures.

Usage: python -I build_menu_emp.py <Empires .iso> <LINKDATA.IDX> <output menu_emp.bin> [folder for preview .ppm files]

The disc image is only read. Empires' OPTIONS have a seventh entry that never shows: INSTALL, for the console's hard disk. GRAPHICS takes its
place: its word in the list, the large one behind the list and its icon are put together here, letter by letter, from the other entries. Only
Q, Z, the digits and the icon's landscape are drawn here. host/dw4ce_empires_menu.cpp puts the result where the game expects it. It holds pieces of
the game's pictures: never give it away.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import Picture, cross, from_art, k_of, linkdata_start, narrower, save, y_of

MAGIC, VERSION = 0x45344544, 28  # "DE4E"
ARCHIVE, SECTOR = 38, 2048
LABELS, WORDS, ICONS, ROWS, CHOICES = 10, 14, 15, 8, 22  # pictures of the archive: the list, the words behind it, its icons, the rows of the pages, their choices
ROW_W, ROW_H, CELL_W = 160, 24, 80
PICTURE_W = 192  # of the page's picture: the card keeps 160 as 192 anyway
ROW_KEPT = range(1, 23)  # of the 24 lines of a row of the page: the first and the last are empty
PAGE = ['VIEW DISTANCE', 'TROOP DISTANCE', ('SOLDIERS', 'ALLY BARS'), 'FIELD OF VIEW', 'CAMERA HEIGHT', ('TURN CAMERA', 'SCENE BARS'), 'CENTER CAMERA', 'ATTACK CAMERA', ('CPU POWER', 'HEALTH BARS'), ('FPS UNLOCK', 'FULL SCREEN'),  # kNames in dw4ce_empires_menu.cpp has the same order
        ('EFFECTS', 'EXCLUSIVE'), ('SHADOWS', 'NAMED'), 'AMBIENT OCCLUSION', ('LIGHTING', 'BATTLE FIXES'), ('SURFACES', 'MORALE'), ('GLOW', 'SHADOW DISTANCE'), ('SUNBEAMS', 'DETAIL'), 'DEPTH OF FIELD', ('COLORS', 'CLASH SHOCKWAVE'), 'ANTI-ALIASING',
        ('RESOLUTION', 'SYSTEM'), ('UPSCALING', 'CAMERA'), 'TEXTURE FILTER', 'SOLDIER DETAIL', 'SCENERY DETAIL', 'ASPECT RATIO', 'SOUND DISTANCE', ('FRAME SKIP', 'CLASH CAMERA'), ('RENDERER', 'TURN SPEED'), ('BUTTONS', 'VSYNC'),
        ('SQUAD SIZE', 'CLASH BAR'), ('MASS BATTLES', 'BODYGUARD FORCE'), 'UNIQUE OFFICERS', 'HORSE WHISTLE', 'NAMES AND LIFE', ('MUSOU PAUSE', 'GATE WALLS'), 'CHARGE REWARD', ('SMARTER CPU', 'MISCELLANEOUS'), 'SOUNDS AT ONCE']
HALVES = {'RESOLUTION': 90, 'SYSTEM': 70, 'UPSCALING': 88, 'CAMERA': 72, 'SUNBEAMS': 88, 'DETAIL': 72, 'RENDERER': 76, 'TURN SPEED': 84, 'GLOW': 42, 'SHADOW DISTANCE': 118, 'COLORS': 58, 'FULL SCREEN': 102, 'CPU POWER': 72, 'HEALTH BARS': 88, 'LIGHTING': 62, 'BATTLE FIXES': 98, 'TURN CAMERA': 100, 'SCENE BARS': 92, 'FPS UNLOCK': 90, 'CLASH SHOCKWAVE': 134,
          'FRAME SKIP': 84, 'CLASH CAMERA': 108, 'SQUAD SIZE': 96, 'CLASH BAR': 96, 'MASS BATTLES': 88, 'BODYGUARD FORCE': 104, 'MUSOU PAUSE': 98, 'GATE WALLS': 94, 'SMARTER CPU': 84, 'MISCELLANEOUS': 108}  # how wide those are that do not share their row evenly
CELLS = [['LARGE', 'HUGE'], ['4:3', '16:9'], ['DIRECTX', 'VULKAN'], ['INVERT', 'FSR'], ['PS2', 'XBOX'], ['L3', 'D-PAD'], ['SQUAD', 'DW2']]  # NORMAL, ON, OFF and RESET TO DEFAULT are in the game's pictures


def pictures(iso_path, idx_path):
    index = open(idx_path, 'rb').read()
    sector, count = struct.unpack_from('<II', index, ARCHIVE * 16)
    with open(iso_path, 'rb') as iso:
        iso.seek((linkdata_start(iso) + sector) * SECTOR)
        data = iso.read(count * SECTOR)
    number = struct.unpack_from('<I', data)[0]
    if number != 26:
        raise SystemExit("the archive of Empires' OPTIONS holds %d pictures, 26 expected" % number)
    out, at = {}, (4 + 4 * number + 15) & ~15
    for i, size in enumerate(struct.unpack_from('<%dI' % number, data, 4)):
        if i in (LABELS, WORDS, ICONS, ROWS, CHOICES):
            out[i] = Picture(data, at)
        at += size * 16
    for i, size in ((LABELS, (320, 224)), (WORDS, (256, 280)), (ICONS, (56, 336)), (ROWS, (160, 288)), (CHOICES, (80, 320))):
        if (out[i].w, out[i].h) != size:
            raise SystemExit('picture %d is %d x %d, %d x %d expected' % (i, out[i].w, out[i].h, *size))
    return out


# ---------------------------------------------------------------- the list: letters cut out of the other entries, their pixels as they are
class Sheet:
    """A picture of entries below one another; `ink` says how much of a letter a palette entry is."""

    def __init__(self, pic, row_h, ink, lean, base, fades=False):
        self.pic, self.row_h, self.ink, self.lean, self.base = pic, row_h, [ink(c) for c in pic.palette], lean, base
        self.clear = min(range(len(pic.palette)), key=lambda k: (pic.palette[k][3], self.ink[k]))
        self.found = {}
        # how much ink a full line has, line by line: the large words fade away towards their foot
        rows = range(pic.h // row_h)
        self.full = [max(self.ink[pic.at(x, r * row_h + y)] for r in rows for x in range(pic.w)) if fades else 1.0 for y in range(row_h)]

    def solid(self, k, y):
        return self.full[y] > 0.05 and self.ink[k] >= 0.5 * self.full[y]

    def letters(self, row):
        """The letters of an entry from left to right, each {(x, y): palette entry} with the shadow around it."""
        if row in self.found:
            return self.found[row]
        w, h, pic = self.pic.w, self.row_h, self.pic
        at = lambda x, y: pic.at(x, row * h + y)
        solid = {(x, y) for y in range(h) for x in range(w) if self.solid(at(x, y), y)}
        parts = []
        while solid:
            todo, part = [solid.pop()], set()
            while todo:
                x, y = todo.pop()
                part.add((x, y))
                for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1), (x + 1, y + 1), (x - 1, y - 1), (x + 1, y - 1), (x - 1, y + 1)):
                    if n in solid:
                        solid.remove(n)
                        todo.append(n)
            if len(part) > 12:
                parts.append(part)
        parts.sort(key=lambda p: min(x + (y - self.base) * self.lean for x, y in p))
        owner = {}
        near = sorted((dx * dx + dy * dy, dx, dy) for dx in range(-6, 7) for dy in range(-6, 7) if dx * dx + dy * dy <= 36)
        lookup = {q: i for i, p in enumerate(parts) for q in p}
        out = [{} for _ in parts]
        for y in range(h):
            for x in range(w):
                if at(x, y) == self.clear:
                    continue
                i = next((lookup[(x + dx, y + dy)] for _, dx, dy in near if (x + dx, y + dy) in lookup), None)
                if i is not None:
                    out[i][(x, y)] = at(x, y)
        self.found[row] = out
        return out

    def edge(self, letter, side):
        """The first or last column of a letter's ink, measured along its lean."""
        us = [x + (y - self.base) * self.lean for (x, y), k in letter.items() if self.solid(k, y)]
        return min(us) if side < 0 else max(us)

    def compose(self, letters, gaps, left=None, right=None):
        """{(x, y): entry}: the letters next to one another; where two overlap the one with more ink shows."""
        places, x = [], 0.0
        for i, letter in enumerate(letters):
            if i:
                x += gaps[i - 1]
            places.append(x - self.edge(letter, -1))
            x = places[-1] + self.edge(letter, 1)
        shift = left if left is not None else right - x
        out = {}
        weight = lambda k: (self.ink[k], self.pic.palette[k][3])
        for letter, move in zip(letters, places):
            d = round(move + shift)
            for (px, y), k in letter.items():
                q = (px + d, y)
                if q not in out or weight(k) > weight(out[q]):
                    out[q] = k
        return out

    def h(self, stem, bar_from, bar_x, bar_rows, width):
        """H, which none of the entries has: the I twice and the middle bar of an E between."""
        out = dict(stem)
        weight = lambda k: (self.ink[k], self.pic.palette[k][3])
        for (x, y), k in stem.items():
            q = (x + width, y)
            if q not in out or weight(k) > weight(out[q]):
                out[q] = k
        for y in range(*bar_rows):
            k = self.pic.at(bar_x, bar_from * self.row_h + y)
            inside = [x for (x, yy), kk in stem.items() if yy == y and self.solid(kk, y)]
            if not inside:
                continue
            for x in range(min(inside), min(inside) + width + 1):
                if (x, y) not in out or weight(k) > weight(out[(x, y)]):
                    out[(x, y)] = k
        return out

    def row(self, pixels):
        out = [self.clear] * (self.pic.w * self.row_h)
        for (x, y), k in pixels.items():
            if 0 <= x < self.pic.w and 0 <= y < self.row_h:
                out[y * self.pic.w + x] = k
        return out


def list_label(pic):
    s = Sheet(pic, 32, lambda c: c[0] / 255 if c[3] > 80 else 0.0, 0.2, 25)
    game, controls, screen, previews, install = s.letters(0), s.letters(1), s.letters(3), s.letters(5), s.letters(6)
    stem = install[0]
    h = s.h(stem, 0, 83, (11, 21), 16)
    word = [game[0], controls[4], screen[6], previews[4], h, stem, controls[0], controls[7]]  # G R A P H I C S
    return s.row(s.compose(word, [3, 1, 2, 2, 4, 2, 2], left=10))


def back_word(pic):
    s = Sheet(pic, 40, lambda c: c[3] / 118, 0.26, 34, True)
    setting, controls, save_load, previews = s.letters(0), s.letters(1), s.letters(4), s.letters(5)
    stem = setting[4]
    word = [setting[6], previews[1], save_load[1], previews[0], s.h(stem, 0, 75, (13, 24), 22), stem, controls[0], controls[7]]  # G R A P H I C S
    return s.row(s.compose(word, [3, 1, 1, 3, 4, 2, 1], right=247))


# ---------------------------------------------------------------- the page: the serif letters of the rows
# picture ROWS: which row, the columns of the bright part
SOURCES = {
    'V': (2, 36, 46), 'I': (2, 47, 51), 'E': (1, 15, 22), 'W': (3, 42, 57), 'D': (1, 84, 93), 'S': (5, 49, 57), 'T': (4, 41, 49), 'A': (2, 73, 82), 'N': (3, 85, 95),
    'C': (3, 62, 71), 'R': (2, 62, 71), 'O': (3, 73, 83), 'P': (4, 129, 138), 'L': (3, 128, 137), 'U': (4, 30, 39), 'M': (5, 95, 108), 'B': (4, 20, 28), 'H': (0, 20, 29), 'G': (0, 118, 127), 'F': (1, 105, 113),
}
CLOSER = {'AT': 1, 'TA': 1, 'AV': 1, 'TT': 0, 'LU': 0, 'OW': 1, 'WE': 1, 'QU': 1, 'RO': 0}
Z_ART = '''
CEEEEEEEE
C97..8EEB
B...8EEE7
...8EEE8.
...CEEB..
..9EEE7..
.8EEEA...
.BEEE8..8
8EEE9...B
CEEB..79C
EEEEEEEEC
CCCCCCCCC
'''
Q_TAIL = '''
..BEEB......
...9EEEB79B.
.....8BCB8..
'''

DIGITS = {  # none of the pictures has any in these letters
    '2': '''
..9CEEB.
.9EB.CEE
.77...EE
......EE
.....CEC
....9EE9
....DEB.
...CEB..
..BEB...
.AEB...7
9EEEEEEC
CEEEEEEB
''',
    '-': '\n'.join(['.....'] * 5 + ['BEEEB'] + ['.....'] * 4),
    '1': '''
...AD..
7BEED..
7.CED..
..BED..
..BED..
..BED..
..BED..
..BED..
..BED..
..BED..
..BED..
79DEEA8
''',
    '3': '''
..BEED9.
.BBBEEE.
88..AEE7
....8ED.
....BD7.
..7BEEC.
...8DEEA
.....DEC
.....9EB
78...8E8
CEA..AB.
9DEDB9..
''',
    '4': '''
.....BC.
....9EC.
...7EEC.
...CCEC.
..B8BEC.
.9A.BEC.
7C..BEC.
CAAACED9
DEEEEEED
9999CED9
....BEC.
....BEC.
''',
    '6': '''
....ACA7
..8DC...
.8ED....
.DE9....
9EEABB7.
BED8BEE7
CEC..DEB
DEC..CEC
CED..BEC
9EE..BEA
.CE9.DD7
..BDBC7.
''',
    '9': '''
.8DADC7.
8EC.8ED.
BEB..EE9
DEB..DEC
DEC..DEC
BED..DEC
7DEBAEEA
..AA9EE8
....AEC.
...7ED7.
..8DC7..
8AB8....
''',
    ':': '''
...
...
...
9B9
EEE
CEC
...
...
...
9B9
EEE
CEC
''',
}


def grey(pic, k):
    r, _, _, a = pic.palette[k]
    return max(0.0, (r - 26) / 178) if a > 120 else 0.0


def serif(pic):
    out = {}
    for c, (row, x0, x1) in SOURCES.items():
        out[c] = [[grey(pic, pic.at(x, row * ROW_H + y)) for x in range(x0, x1 + 1)] for y in range(ROW_H)]
    blank = lambda w: [[0.0] * w for _ in range(ROW_H)]
    z = from_art(Z_ART)
    out['Z'] = blank(len(z[0]))
    for y, line in enumerate(z):
        out['Z'][7 + y] = list(line)
    for c, art in DIGITS.items():
        fill = from_art(art)
        out[c] = blank(len(fill[0]))
        for y, line in enumerate(fill):
            out[c][7 + y] = list(line)
    out['X'] = blank(len(out['V'][0]))
    for y, line in enumerate(cross(out['V'])):
        out['X'][7 + y] = line
    y_ = y_of(out['I'], out['V'])
    out['Y'] = blank(len(y_[0]))
    for y, line in enumerate(y_):
        out['Y'][7 + y] = line
    out['K'] = blank(1)
    k = k_of(out['I'], out['V'])
    out['K'] = blank(len(k[0]))
    for y, line in enumerate(k):
        out['K'][7 + y] = line
    tail = from_art(Q_TAIL)
    width = max(len(out['O'][0]), len(tail[0]))
    out['Q'] = [r + [0.0] * (width - len(r)) for r in out['O']]
    for y, line in enumerate(tail):
        for x, b in enumerate(line):
            out['Q'][18 + y][x] = max(out['Q'][18 + y][x], b)
    for c in out:  # no empty columns at the sides
        used = [x for x in range(len(out[c][0])) if max(r[x] for r in out[c]) > 0.3]
        out[c] = [r[used[0]:used[-1] + 1] for r in out[c]]
    return out


def line_of(alphabet, text, width, gap=1, space=5):
    """The bright part of a text in the middle of `width` columns."""
    places, x, before = [], 0, ''
    for c in text:
        if c == ' ':
            x += space - gap
            before = ''
            continue
        x -= CLOSER.get(before + c, 0)
        places.append((c, x))
        x += len(alphabet[c][0]) + gap
        before = c
    left = (width - (x - gap)) // 2
    if left < 2:  # too long: drawn at its own width and then together
        full = line_of(alphabet, text, x - gap + 4, gap, space)
        return [[0.0] * 3 + narrower(r, 0, len(r), width - 6) + [0.0] * 3 for r in full]
    out = [[0.0] * width for _ in range(ROW_H)]
    for c, at in places:
        for y, r in enumerate(alphabet[c]):
            for dx, b in enumerate(r):
                out[y][left + at + dx] = max(out[y][left + at + dx], b)
    return out


def painted(fill, palette, top):
    """Palette entries for a text: its brightness (`top` is the brightest red of the palette) with the game's black outline around it."""
    h, w = len(fill), len(fill[0])
    solid = [(k, c) for k, c in enumerate(palette) if c[3] >= 120]
    dark = [(k, c) for k, c in enumerate(palette) if c[0] <= 40]
    low = min(c[0] for _, c in solid)
    out = []
    for y in range(h):
        for x in range(w):
            b = fill[y][x]
            if b > 0.03:
                want = low + b * (top - low)
                out.append(min(solid, key=lambda e: abs(e[1][0] - want))[0])
                continue
            near = min((dx * dx + dy * dy for dy in range(-4, 5) for dx in range(-4, 5)
                        if 0 <= y + dy < h and 0 <= x + dx < w and fill[y + dy][x + dx] > 0.2), default=99) ** 0.5
            alpha = 128 if near <= 1.5 else 118 if near <= 2.0 else 95 if near <= 2.3 else 49 if near <= 2.9 else 22 if near <= 3.2 else 8 if near <= 3.7 else 0
            out.append(min(dark, key=lambda e: abs(e[1][3] - alpha))[0])
    return out


# ---------------------------------------------------------------- the icon: the screen of SCREEN ADJUST with a landscape on it
def icon(pic):
    w, h, row = 56, 48, 3
    out = [pic.at(x, row * h + y) for y in range(h) for x in range(w)]
    a, b, c, d = (12.0, 10.5), (41.5, 13.5), (37.0, 36.5), (9.3, 29.0)  # its corners: top left, top right, bottom right, bottom left

    def inside(px, py):
        u = v = 0.5
        for _ in range(12):  # where on the screen the point is
            x = (1 - v) * ((1 - u) * a[0] + u * b[0]) + v * ((1 - u) * d[0] + u * c[0]) - px
            y = (1 - v) * ((1 - u) * a[1] + u * b[1]) + v * ((1 - u) * d[1] + u * c[1]) - py
            ux, uy = (1 - v) * (b[0] - a[0]) + v * (c[0] - d[0]), (1 - v) * (b[1] - a[1]) + v * (c[1] - d[1])
            vx, vy = (1 - u) * (d[0] - a[0]) + u * (c[0] - b[0]), (1 - u) * (d[1] - a[1]) + u * (c[1] - b[1])
            det = ux * vy - uy * vx
            u, v = u - (x * vy - y * vx) / det, v - (y * ux - x * uy) / det
        return u, v

    def shade(u, v):
        if not (0.09 < u < 0.91 and 0.11 < v < 0.89):
            return 225 - 45 * v  # the frame
        if (u - 0.72) ** 2 * 1.7 + (v - 0.33) ** 2 < 0.012:
            return 246
        left, right = 0.25 + abs(u - 0.36) * 1.55, 0.47 + abs(u - 0.68) * 1.35
        if v > left:
            return 206 if u < 0.36 + (v - 0.25) * 0.12 else 166
        if v > right:
            return 190 if u < 0.68 + (v - 0.47) * 0.12 else 152
        return 118 + 22 * v
    solid = [(k, p) for k, p in enumerate(pic.palette) if p[3] >= 120]
    for y in range(h):
        for x in range(w):
            if pic.palette[out[y * w + x]][3] < 120:
                continue
            total = 0.0
            for sy in range(4):
                for sx in range(4):
                    u, v = inside(x + (sx + 0.5) / 4, y + (sy + 0.5) / 4)
                    total += shade(min(max(u, 0.0), 1.0), min(max(v, 0.0), 1.0))
            out[y * w + x] = min(solid, key=lambda e: abs(e[1][0] - total / 16))[0]
    return out


def packed(index):
    return bytes(index[i] | index[i + 1] << 4 for i in range(0, len(index), 2))


def tim2(w, h, index, palette):
    """A TIM2 picture with 16 colours, as the game's own are; the game's code sends it to video memory."""
    pixels, clut = packed(index), b''.join(struct.pack('<4B', *c) for c in palette[:16])
    header = struct.pack('<IIIHHBBBBHH', 48 + len(pixels) + len(clut), len(clut), len(pixels), 48, 16, 0, 1, 3, 4, w, h) + bytes(24)
    return b'TIM2' + struct.pack('<BBH8x', 4, 0, 1) + header + pixels + clut


def main():
    iso, idx, out_path = sys.argv[1:4]
    preview = sys.argv[4] if len(sys.argv) > 4 else None
    p = pictures(iso, idx)
    label = list_label(p[LABELS])
    word = back_word(p[WORDS])
    landscape = icon(p[ICONS])
    alphabet = serif(p[ROWS])
    page, empty = [], painted([[0.0] for _ in range(ROW_H)], p[ROWS].palette, 204)[0]
    for text in PAGE:
        if isinstance(text, tuple):  # two short names share a row: the picture is as high as it can be (host/dw4ce_empires_menu.cpp, name)
            wide = [HALVES.get(t, CELL_W) for t in text]
            grey = p[CHOICES].palette[:16]  # these are no names but words to choose, of FULL SCREEN and of NAMES AND LIFE
            cells = [painted(line_of(alphabet, t, w), grey, max(c[0] for c in grey)) if t in ('EXCLUSIVE', 'NAMED') else painted(line_of(alphabet, t, w), p[ROWS].palette, 204) for t, w in zip(text, wide)]
            for y in ROW_KEPT:
                for cell, w in zip(cells, wide):
                    page += cell[y * w:(y + 1) * w]
                page += [empty] * (PICTURE_W - sum(wide))
            continue
        name = painted(line_of(alphabet, text, ROW_W), p[ROWS].palette, 204)
        for y in ROW_KEPT:
            page += name[y * ROW_W:(y + 1) * ROW_W] + [empty] * (PICTURE_W - ROW_W)
    grey_palette = p[CHOICES].palette[:16]
    for pair in CELLS:
        cells = [painted(line_of(alphabet, text, CELL_W), grey_palette, max(c[0] for c in grey_palette)) for text in pair]
        for y in ROW_KEPT:
            for cell in cells:
                page += cell[y * CELL_W:(y + 1) * CELL_W]
            page += [empty] * (PICTURE_W - 2 * CELL_W)
    page_h = len(page) // PICTURE_W
    assert page_h <= 1024  # further down the card does not read

    parts = [packed(label), packed(word), packed(landscape), tim2(PICTURE_W, page_h, page, p[ROWS].palette)]
    header, at = [MAGIC, VERSION], 0x40
    blob = b''
    for part in parts:  # where each is in this file, and how long
        header += [at + len(blob), len(part)]
        blob += part + bytes(-len(part) % 16)
    with open(out_path, 'wb') as f:
        f.write(struct.pack('<%dI' % len(header), *header).ljust(0x40, b'\0') + blob)
    print("menu of Empires: %d KB" % ((0x40 + len(blob)) // 1024))
    if preview:
        save(preview, 'emp_label', 320, 32, label, p[LABELS].palette)
        save(preview, 'emp_word', 256, 40, word, p[WORDS].palette)
        save(preview, 'emp_icon', 56, 48, landscape, p[ICONS].palette)
        save(preview, 'emp_page', PICTURE_W, page_h, page, p[ROWS].palette)


if __name__ == '__main__':
    main()
