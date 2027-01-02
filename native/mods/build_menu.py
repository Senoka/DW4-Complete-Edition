"""Makes the lettering of the Graphics page, of the new rows of the Settings and the Sound page and of the officers' list out of the game's own pictures.

Usage: python -I build_menu.py <Xtreme Legends .iso> <LINKDATA.IDX> <output menu.bin> [folder for preview .ppm files]

The disc image is only read. The words the Option menu has no picture for (GRAPHICS, VIEW DISTANCE, ...) are put together letter by
letter from the words it has; only Q, Z and the digits, which it never uses, are drawn here. The result is a block of memory for the game program
(build_mods.py puts it at BASE); host/dw4ce_menu.cpp draws with it. It holds pieces of the game's pictures: never give it away.
"""

import os
import struct
import sys

BASE = 0x05300000
WORD_DROP = 0  # how much lower the choices' words stand in their cells
MAGIC = 0x4D344544  # "DE4M"
VERSION = 36         # dw4ce_menu.cpp knows it too
ARCHIVE = 178       # the pictures of the Option menu in LINKDATA
SELECT_ARCHIVE, SELECT_MODEL = 21, 13  # those of the character select screen; SELECT MODEL among them
OFFICERS = 0x80     # where in the header the address of SELECT OFFICER is; behind it that of the second page's letters, and their height
SECTOR = 2048
HEADER = 0x300      # the addresses, and from 0x100 on where each label ends

LABEL_ROW, CELL_W, CELL_H = 30, 96, 32
PAGE_W = 256
# the labels of the page in the order of its rows, two for the game's own Settings page and one for its Sound page, then the words of the choices
LABELS = ['CAMERA', 'DETAIL', 'EFFECTS', 'SYSTEM', 'FIELD OF VIEW', 'CAMERA HEIGHT', 'TURN CAMERA', 'TURN SPEED', 'CENTER CAMERA', 'ATTACK CAMERA', 'DEFAULT',
          'SOUNDS AT ONCE', 'SOUND DISTANCE', 'SCENE BARS']  # two for the SOUND page, the last one for the camera (kSheets in dw4ce_menu.cpp has the same order)
DETAIL = ['VIEW DISTANCE', 'TROOP DISTANCE', 'STEADY FOG', 'SOLDIERS', 'SOLDIER DETAIL', 'ANIMATION DETAIL', 'SCENERY DETAIL', 'TEXTURE FILTER', 'DEFAULT']
WORDS = ['OFF', 'ON', 'INVERT']
SETTINGS = ['SQUAD SIZE', 'MASS BATTLES', 'UNIQUE OFFICERS', 'SMARTER CPU', 'MISCELLANEOUS',
            'NAMES AND LIFE', 'HEALTH BARS', 'ALLY BARS', 'BARS BY DISTANCE', 'MORALE',
            'WEAPON LOOT', 'RARE WEAPON LOOT', 'STAGE DIFFICULTY', 'BODYGUARD FORCE']  # our rows of the SETTINGS page
SIZES = ['NORMAL', 'LARGE', 'HUGE', 'OFF', 'ON', 'SQUAD', 'NAMED']
EFFECTS = ['EFFECTS', 'SHADOWS', 'SHADOW DISTANCE', 'AMBIENT OCCLUSION', 'LIGHTING', 'SURFACES', 'GLOW', 'SUNBEAMS', 'DEPTH OF FIELD', 'COLORS', 'ANTI-ALIASING', 'DEFAULT']  # the second page
SWITCH = ['OFF', 'ON']
MISC = ['GATE WALLS', 'HORSE WHISTLE', 'MUSOU PAUSE', 'CHARGE REWARD', 'BATTLE FIXES', 'CLASH BAR', 'CLASH CAMERA', 'CLASH SHOCKWAVE', 'TURN LOCK', 'DEFEAT SCENES', 'DEFAULT',
        'SKIP SILENT SCENES']  # the page that MISCELLANEOUS opens; and, with the same DEFAULT, the page SAMURAI WARRIORS
MISC_WORDS = ['OFF', 'ON', 'L3', 'D-PAD']
SCREEN = ['RESOLUTION', 'UPSCALING', 'ASPECT RATIO', 'FULL SCREEN', 'VSYNC', 'FPS UNLOCK', 'FRAME SKIP', 'RENDERER', 'CPU POWER', 'BUTTONS', 'DEFAULT']
BESIDE = {'MORALE': ('ALLY BARS', 152), 'SHADOW DISTANCE': ('GLOW', 84)}  # that picture is as high as it can be: this label stands in the row of a short one, from this column on
SCREEN_WORDS = ['OFF', 'ON', '4:3', '16:9', 'FSR', 'PS2', 'XBOX', 'DIRECTX', 'VULKAN']
AT_LABEL = {'EXCLUSIVE': (132, 'BUTTONS', 'DEFAULT')}  # a word there is no row left for: from this column on beside two short labels, grey and yellow
AT_WORD = {'DW2': ('NORMAL', 'LARGE')}  # a short word there is no row left for: behind the two cells of two others, 64 wide, grey and yellow
WIDE_WORDS, WIDE_CELL = ('DIRECTX', 'VULKAN', 'EXCLUSIVE'), 124  # drawn narrower, like the game's own BEGINNER
GAME_WORDS = {'NORMAL': (96, 0), 'OFF': (96, 32), 'ON': (0, 32)}  # their cells in the pictures of the choices


def linkdata_start(iso):
    iso.seek(16 * SECTOR + 156)
    root = iso.read(34)
    start, size = struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0]
    iso.seek(start * SECTOR)
    records, at = iso.read(size), 0
    while at < size:
        length = records[at]
        if not length:
            at = (at // SECTOR + 1) * SECTOR
            continue
        name = records[at + 33:at + 33 + records[at + 32]]
        if name.startswith(b'LINKDATA.BIN'):
            return struct.unpack_from('<I', records, at + 2)[0]
        at += length
    raise SystemExit('LINKDATA.BIN is not on this disc')


class Picture:
    """A TIM2 picture: indices, one a pixel, and the palette in index order."""

    def __init__(self, data, at):
        if data[at:at + 4] != b'TIM2':
            raise SystemExit('no picture at %X' % at)
        _, clut_size, image_size, header, colours, _, _, clut_type, image_type, self.w, self.h = struct.unpack_from('<IIIHHBBBBHH', data, at + 16)
        pixels = at + 16 + header
        if image_type == 4:
            self.index = [v for b in data[pixels:pixels + self.w * self.h // 2] for v in (b & 15, b >> 4)]
        else:
            self.index = list(data[pixels:pixels + self.w * self.h])
        clut = pixels + image_size
        self.palette = [tuple(data[clut + 4 * k:clut + 4 * k + 4]) for k in range(clut_size // 4)]
        if image_type == 5:
            self.palette = [self.palette[(k & 0xE7) | ((k & 8) << 1) | ((k & 16) >> 1)] for k in range(256)]

    def at(self, x, y):
        return self.index[y * self.w + x]


def pictures(iso_path, idx_path):
    index = open(idx_path, 'rb').read()
    sector, count = struct.unpack_from('<II', index, ARCHIVE * 16)
    with open(iso_path, 'rb') as iso:
        iso.seek((linkdata_start(iso) + sector) * SECTOR)
        data = iso.read(count * SECTOR)
    number = struct.unpack_from('<I', data)[0]
    if number != 63:
        raise SystemExit('the Option menu archive holds %d pictures, 63 expected' % number)
    sizes, out, at = struct.unpack_from('<%dI' % number, data, 4), {}, 0x100
    for i, size in enumerate(sizes):
        if i in (0, 1, 47, 50, 51, 53, 54):
            out[i] = Picture(data, at)
        at += size * 16
    return out


def select_model(iso_path, idx_path):
    """SELECT MODEL, the title over the figures on the character select screen."""
    index = open(idx_path, 'rb').read()
    sector, count = struct.unpack_from('<II', index, SELECT_ARCHIVE * 16)
    with open(iso_path, 'rb') as iso:
        iso.seek((linkdata_start(iso) + sector) * SECTOR)
        data = iso.read(count * SECTOR)
    number = struct.unpack_from('<I', data)[0]
    sizes = struct.unpack_from('<%dI' % number, data, 4)
    picture = Picture(data, (4 + 4 * number + 15) // 16 * 16 + sum(sizes[:SELECT_MODEL]) * 16)
    if (picture.w, picture.h) != (256, 24):
        raise SystemExit('SELECT MODEL is not where it is expected')
    return picture


# ---------------------------------------------------------------- letters
#
# A letter is a list of rows of (brightness 0..1, alpha 0..1); brightness 0 is the black outline.
def light(picture, x, y, top):
    r, _, _, a = picture.palette[picture.at(x, y)]
    return (min(1.0, r / top), min(1.0, a / 128)) if a else (0.0, 0.0)


# where each letter is: picture, row, the columns of its bright part
SOURCES = {
    'S': (50, 0, 13, 24), 'E': (50, 0, 27, 40), 'T': (50, 0, 42, 55), 'I': (50, 0, 73, 79), 'N': (50, 0, 82, 97), 'G': (50, 0, 99, 113),
    'C': (50, 1, 13, 27), 'O': (50, 1, 30, 45), 'R': (50, 1, 80, 93), 'L': (50, 1, 113, 125),
    'U': (50, 2, 45, 60), 'D': (50, 2, 80, 95), 'A': (50, 8, 12, 28), 'B': (50, 8, 30, 43), 'M': (50, 5, 12, 32),
    'V': (51, 1, 27, 42), 'F': (51, 0, 40, 51), 'P': (54, 0, 28, 40), 'W': (53, 1, 40, 58),
}

Z_ART = '''
BDCCCCCCCCEED
DB7666666AEEB
CA......7EEE8
B8......DEEA.
8......8EEE7.
......7DEEA..
......AEEE8..
.....8EEEA...
.....DEEE7...
....AEEEA....
...8DEED....8
...BEEE8....A
..8EEEB....8C
.7DEEEA7777BC
.BEEEECCCCCEB
'''
# the tail of Q, from the row under the letter's own last row but one
Q_TAIL = '''
....BEEC8.........
.....9EEEDA8....7.
......7BEEEEEDDDA.
.........8ACDDB8..
'''

HYPHEN = '\n'.join(['.......'] * 7 + ['9EEEEE9', '9EEEEE9'] + ['.......'] * 6)
DIGITS = {  # none of the pictures has any in these letters
    '-': HYPHEN,
    '2': '''
....9CEEEB9...
...CEB9.9CEEC.
..9EB.....CEEB
...99.....BEEC
..........BEEB
..........CEE9
.........9EEB.
........9EEB..
.......9EEB...
......9EEB....
.....9EEB.....
....9EEB...9A.
...9EEB....CC.
..9EEEEEEEEEC.
..EEEEEEEEEEB.
''',
    '1': '''
...8BC..
.8CEEC..
99DEEC..
..9EEC..
..9EEC..
..9EEC..
..9EEC..
..9EEC..
..9EEC..
..9EEC..
..9EEC..
..9EEC..
..9EEC..
..AEED..
8ADEEEB9
''',
    '3': '''
..8DEEEC..
.7EDEEEEB.
.C8..BEEE.
.7....EED.
......EE9.
.....9EA..
...7AEEE9.
...9CEEEE8
.....9EEEB
......AEEB
.......EEB
.......CE8
9DA....DC.
CEEC7.AC..
7CDEEC9...
''',
    '4': '''
......8EA.
......DEA.
.....CEEA.
....AEEEA.
...8CAEEA.
...D7AEEA.
..B9.AEEA.
.9B..AEEA.
7D...AEEA.
CCAAACEECA
DEEEEEEEED
BCCCCDEEDB
.....AEEA.
.....AEEA.
.....AEEA.
''',
    '6': '''
.....9CC9.
...8DE9...
..8EE8....
.7DEB.....
.BEE7.....
7EEDABB9..
AEEDACEEB.
BEEA..DEE8
CEEA..BEEB
CEEA..9EEC
BEEA..9EEC
9EEC..9EEA
.DED..9EE7
.8EE9.BEA.
..7BDCC8..
''',
    '9': '''
..BDADD9..
.CEA.7EEA.
8EE9..DEE7
BEE9..BEEA
CEE9..AEEC
CEEA..AEEC
BEEB..AEEC
7EEE7.BEEB
.9EEEDEEE9
...997DEE.
.....8EEA.
.....CEC..
....BEC...
..7CEA....
9BCA......
''',
    ':': '''
....
....
....
....
8CC8
EEEE
EEEE
8CC8
....
....
....
8CC8
EEEE
EEEE
8CC8
''',
}


def from_art(text):
    rows = text.strip('\n').split('\n')
    width = max(len(r) for r in rows)
    return [[0.0 if c == '.' else (int(c, 16) - 6) / 8 for c in r.ljust(width, '.')] for r in rows]


def cross(v):
    """An X from a V: the V at half its height, and below it the same turned round."""
    rows = [y for y, r in enumerate(v) if max(r) > 0.3]
    v = v[rows[0]:rows[-1] + 1]
    h, w = len(v), len(v[0])
    out = [[0.0] * w for _ in range(h)]
    for y in range((h + 1) // 2):
        pair = [v[min(2 * y + k, h - 1)] for k in (0, 1)]
        for x in range(w):
            b = 0.6 * max(pair[0][x], pair[1][x]) + 0.4 * min(pair[0][x], pair[1][x])
            for to_y, to_x in ((y, x), (h - 1 - y, w - 1 - x)):
                out[to_y][to_x] = max(out[to_y][to_x], b)
    return out


def k_of(stem, v):
    """A K from an I and a V."""
    rows = [y for y, r in enumerate(v) if max(r) > 0.3]
    x = cross(v)
    stem = stem[rows[0]:rows[-1] + 1]
    half = len(x[0]) // 2
    return [a[:-1] + [max(a[-1], b[half])] + b[half + 1:] for a, b in zip(stem, x)]


def y_of(stem, v):
    """A Y from an I and a V: the V at a little more than half its height, and below it the lower part of the I."""
    rows = [y for y, r in enumerate(v) if max(r) > 0.3]
    v, stem = v[rows[0]:rows[-1] + 1], stem[rows[0]:rows[-1] + 1]
    h, w, arms = len(v), len(v[0]), (len(v) * 5 + 4) // 9
    out = [[0.0] * w for _ in range(h)]
    for y in range(arms + 1):
        at = min(y * (h - 1) / arms, h - 1)
        a, b = v[int(at)], v[min(int(at) + 1, h - 1)]
        for x in range(w):
            out[y][x] = max(a[x], b[x]) * 0.7 + min(a[x], b[x]) * 0.3
    foot = [x for x in range(w) if v[-2][x] > 0.3] or [w // 2]
    left = round((foot[0] + foot[-1]) / 2 - (len(stem[0]) - 1) / 2)
    for y in range(arms - 1, h):
        for x, b in enumerate(stem[y]):
            if 0 <= left + x < w:
                out[y][left + x] = max(out[y][left + x], b)
    return out


def outlined(fill, top, height=LABEL_ROW, margin=3):
    """Puts the black outline of the game's lettering around the bright pixels of `fill`."""
    w, h = len(fill[0]) + 2 * margin, height
    get = lambda x, y: fill[y - top][x - margin] if 0 <= y - top < len(fill) and 0 <= x - margin < len(fill[0]) else 0.0
    out = []
    for y in range(h):
        row = []
        for x in range(w):
            b = get(x, y)
            if b > 0:
                row.append((b, 1.0))
                continue
            near = min(((dx * dx + dy * dy) ** 0.5 for dy in range(-3, 4) for dx in range(-3, 4) if get(x + dx, y + dy) > 0.2), default=9)
            row.append((0.0, 1.0 if near <= 1.5 else 0.6 if near <= 2.0 else 0.35 if near <= 2.5 else 0.08 if near <= 3 else 0.0))
        out.append(row)
    return out


def letters(p):
    out = {}
    for c, (i, row, x0, x1) in SOURCES.items():
        pic, y0 = p[i], row * LABEL_ROW
        out[c] = outlined([[light(pic, x, y0 + y, 188.0)[0] if y0 + y < pic.h else 0.0 for x in range(x0, x1 + 1)] for y in range(LABEL_ROW)], 0)
    # H: the grey one of HARD. The choices' words stand lower in their cells than the labels do.
    pic = p[0]
    get = lambda x, y: light(pic, x, y, 124.0)[0] if 0 <= y < 32 and pic.palette[pic.at(x, y)][3] > 100 else 0.0
    start = next(x for x in range(192, 288) if max(get(x, y) for y in range(32)) > 0.45)
    end = start
    while max(get(end + 1, y) for y in range(32)) > 0.3:
        end += 1
    top = next(y for y in range(32) if sum(get(x, y) for x in range(start, end + 1)) > 4)
    out['H'] = outlined([[get(x, y + top - 7) for x in range(start, end + 1)] for y in range(LABEL_ROW)], 0)
    global WORD_DROP
    WORD_DROP = top - 7
    out['Z'] = outlined(from_art(Z_ART), 7)
    i, row, x0, x1 = SOURCES['V']
    out['X'] = outlined(cross([[light(p[i], x, row * LABEL_ROW + y, 188.0)[0] for x in range(x0, x1 + 1)] for y in range(LABEL_ROW)]), 7)
    # K: the stem is the I, the arms are the right half of the X
    stem = [[light(p[SOURCES['I'][0]], x, SOURCES['I'][1] * LABEL_ROW + y, 188.0)[0] for x in range(SOURCES['I'][2], SOURCES['I'][3] + 1)] for y in range(LABEL_ROW)]
    out['K'] = outlined(k_of(stem, [[light(p[i], x, row * LABEL_ROW + y, 188.0)[0] for x in range(x0, x1 + 1)] for y in range(LABEL_ROW)]), 7)
    out['Y'] = outlined(y_of(stem, [[light(p[i], x, row * LABEL_ROW + y, 188.0)[0] for x in range(x0, x1 + 1)] for y in range(LABEL_ROW)]), 7)
    for c, art in DIGITS.items():
        out[c] = outlined(from_art(art), 7)
    tail = from_art(Q_TAIL)
    q = [list(r) for r in out['O']]
    fill = [[b if a > 0.9 else 0.0 for b, a in r[3:-3]] for r in q]
    width = max(len(fill[0]), len(tail[0]))
    fill = [r + [0.0] * (width - len(r)) for r in fill]
    for y, r in enumerate(tail):
        for x, b in enumerate(r):
            fill[21 + y][x] = max(fill[21 + y][x], b)
    out['Q'] = outlined(fill[7:26], 7)
    return out


CLOSER = {'AT': 1, 'TA': 2, 'AV': 2, 'VI': 0, 'LT': 1, 'LU': 0, 'FA': 1, 'RT': 0, 'RG': 0, 'QU': 3}


def compose(alphabet, text, space=9, gap=2):
    """A word as rows of (brightness, alpha), its first bright column at 13 like the menu's own labels."""
    places, x, before = [], 13, ''
    for c in text:
        if c == ' ':
            x += space - gap
            before = ''
            continue
        x -= CLOSER.get(before + c, 0)
        places.append((c, x - 3))
        x += len(alphabet[c][0]) - 6 + gap
        before = c
    width, end = x + 4, x - gap
    rows = [[(0.0, 0.0)] * width for _ in range(LABEL_ROW)]
    for c, at in places:
        for y, line in enumerate(alphabet[c]):
            for dx, (b, a) in enumerate(line):
                old = rows[y][at + dx]
                rows[y][at + dx] = (max(old[0], b if a > 0.5 else 0.0), max(old[1], a))
    return rows, end


def narrower(line, first, last, width):
    """One row of numbers with the columns `first` to `last` drawn together to `width`, as the game's own long words are."""
    step, out = (last - first) / width, []
    for x in range(width):
        a, b, total = first + x * step, first + (x + 1) * step, 0.0
        for k in range(int(a), min(int(b) + 1, len(line))):
            total += line[k] * max(0.0, min(b, k + 1) - max(a, k))
        out.append(total / step)
    return out


LABEL_ENDS = 214  # where a label has to end: the bars and choices beside it begin behind


def fitted(rows, end, most=None):
    """The rows of `compose`, narrower when the text is too long for its place."""
    most = most or LABEL_ENDS
    if end <= most:
        return rows, end
    last, width, out = len(rows[0]), most - 9 + len(rows[0]) - end, []
    for row in rows:
        alpha = narrower([a for _, a in row], 9, last, width)
        bright = narrower([b * a for b, a in row], 9, last, width)
        out.append([(0.0, 0.0)] * 9 + [(b / a if a > 0.02 else 0.0, a) for b, a in zip(bright, alpha)])
    return out, most


def nearest(palette, brightness, alpha, colour, full):
    """The palette entry for a pixel; `colour` is the palette's brightest colour, full its highest alpha."""
    if alpha <= 0.02:
        return next(k for k, v in enumerate(palette) if v[3] == 0)
    best, best_d = 0, 1e9
    for k, (r, g, b, a) in enumerate(palette):
        if not a:
            continue
        d = (r - brightness * colour[0]) ** 2 + (g - brightness * colour[1]) ** 2 + (b - brightness * colour[2]) ** 2 + ((a - alpha * full) * 1.5) ** 2
        if d < best_d:
            best, best_d = k, d
    return best


# ---------------------------------------------------------------- the title
TITLE_H = 48


def title_mask(pic, row, reach=3.2):
    """Which pixels of a title belong to its letters: the bright ones and the black line around them."""
    w = pic.w
    bright = [[20 < x < 184 and 4 < y < 34 and pic.palette[pic.at(x, row * TITLE_H + y)][0] > 150 for x in range(w)] for y in range(TITLE_H)]
    span = range(-int(reach), int(reach) + 1)
    disc = [(dx, dy) for dx in span for dy in span if dx * dx + dy * dy <= reach * reach]
    out = [[False] * w for _ in range(TITLE_H)]
    for y in range(TITLE_H):
        for x in range(w):
            if bright[y][x]:
                for dx, dy in disc:
                    if 0 <= x + dx < w and 0 <= y + dy < TITLE_H:
                        out[y + dy][x + dx] = True
    return out


def title_stone(pic, masks):
    """The strip of stone the titles stand on, without a title: what the titles show where they have no letter."""
    w, stone = pic.w, []
    for y in range(TITLE_H):
        line = []
        for x in range(w):
            count = {}
            for r, mask in enumerate(masks):
                if not mask[y][x]:
                    k = pic.at(x, r * TITLE_H + y)
                    count[k] = count.get(k, 0) + 1
            line.append(max(count, key=count.get) if count else None)
        for x in range(w):  # letters in every title here: the stone a little further on
            if line[x] is None:
                line[x] = next(line[(x + d) % w] for d in range(37, 37 + w) if line[(x + d) % w] is not None)
        stone += line
    return stone


# where the letters of the title are: row, bright columns, columns to add in the middle (H comes from a narrower title)
TITLE = {'G': (8, 132, 150, 0), 'R': (2, 104, 121, 0), 'A': (10, 26, 44, 0), 'P': (0, 48, 63, 0), 'H': (11, 40, 54, 3), 'I': (0, 83, 89, 0),
         'C': (2, 27, 44, 0), 'S': (1, 27, 41, 0)}
LONG_TITLE = {'M': (6, 26, 50), 'I': (6, 91, 97), 'S': (3, 27, 41), 'C': (2, 27, 44), 'E': (6, 100, 115), 'L': (2, 144, 158), 'A': (10, 26, 44), 'N': (3, 84, 102), 'O': (3, 43, 62), 'U': (3, 65, 81), 'R': (2, 104, 121), 'W': (12, 26, 47)}
WORD_SPACE = 8  # between two words of one
LONG_FROM, LONG_TO = 27, 208  # as wide as the game's own long titles: the letters are drawn together to that


def lettering(p, alphabet, styles, palette, labels, words):
    """The picture of a page's lettering: its labels, below one another, then the words of its choices in grey and in yellow."""
    rows_there = [t for t in labels if t not in BESIDE]
    page_h = (len(rows_there) * LABEL_ROW + len(words) * CELL_H - 1) // 4 * 4  # the last four rows of a cell are empty, and not drawn: 640 rows end with a page of video memory
    assert page_h <= 640
    clear = next(k for k, v in enumerate(palette) if v[3] == 0)
    page, ends = [clear] * (PAGE_W * page_h), []
    for i, text in enumerate(labels):
        rows, end = fitted(*compose(alphabet, text), PAGE_W - 4 - BESIDE[text][1] if text in BESIDE else None)
        ends.append(end)
        host, column = BESIDE.get(text, (text, 0))
        i = rows_there.index(host)
        assert column + end <= PAGE_W and not any(BESIDE.get(t, ('', 0))[0] == text and end > BESIDE[t][1] + 9 for t in labels)
        for y, line in enumerate(rows):
            for x, (b, a) in enumerate(line, column):
                if a > 0.02 and x < PAGE_W:
                    page[(i * LABEL_ROW + y) * PAGE_W + x] = nearest(styles[0][0], b, a, styles[0][1], styles[0][2])
    for text, (column, *hosts) in AT_LABEL.items():
        if not all(t in rows_there for t in hosts):
            continue
        assert column + WIDE_CELL <= PAGE_W and all(ends[labels.index(t)] < column - 2 for t in hosts)
        rows, end = fitted(*compose(alphabet, text), WIDE_CELL + 5)
        for k, host in enumerate(hosts, 1):
            for y, line in enumerate(rows):
                for x, (b, a) in enumerate(line):
                    if a > 0.02 and y < CELL_H - 4:
                        page[(rows_there.index(host) * LABEL_ROW + y) * PAGE_W + column + (WIDE_CELL - (end - 13)) // 2 - 13 + x] = k * 16 + nearest(styles[k][0], b, a, styles[k][1], styles[k][2])
    for text, hosts in AT_WORD.items():
        if not all(t in words for t in hosts):
            continue
        rows, end = compose(alphabet, text)
        room = PAGE_W - 2 * CELL_W
        assert end - 13 <= room - 4 and not any(t in WIDE_WORDS for t in hosts)
        for k, host in enumerate(hosts, 1):
            top = len(rows_there) * LABEL_ROW + words.index(host) * CELL_H + WORD_DROP
            for y, line in enumerate(rows):
                for x, (b, a) in enumerate(line):
                    if a > 0.02 and y + WORD_DROP < CELL_H - 4:
                        page[(top + y) * PAGE_W + 2 * CELL_W + (room - (end - 13)) // 2 - 13 + x] = k * 16 + nearest(styles[k][0], b, a, styles[k][1], styles[k][2])
    for i, text in enumerate(words):
        rows, end = compose(alphabet, text)
        cell_w = WIDE_CELL if text in WIDE_WORDS else CELL_W
        shift = (cell_w - (end - 13)) // 2 - 13
        top = len(rows_there) * LABEL_ROW + i * CELL_H
        if text in GAME_WORDS:  # the menu has it in both colours
            for k in (1, 2):
                for y in range(CELL_H):
                    for x in range(CELL_W):
                        v = p[k - 1].at(GAME_WORDS[text][0] + x, GAME_WORDS[text][1] + y)
                        if styles[k][0][v][3]:
                            assert y < CELL_H - 4
                            page[(top + y) * PAGE_W + (k - 1) * CELL_W + x] = k * 16 + v
            continue
        for k in (1, 2):
            for y, line in enumerate(rows):
                for x, (b, a) in enumerate(line):
                    if a > 0.02 and y + WORD_DROP < CELL_H - 4:
                        page[(top + y + WORD_DROP) * PAGE_W + (k - 1) * cell_w + shift + x] = k * 16 + nearest(styles[k][0], b, a, styles[k][1], styles[k][2])
    return page, page_h, ends


def main():
    iso, idx, out_path = sys.argv[1:4]
    preview = sys.argv[4] if len(sys.argv) > 4 else None
    p = pictures(iso, idx)
    alphabet = letters(p)

    # 1. the labels of the Option list; behind them SAMURAI WARRIORS, an empty row and GRAPHICS: states 9 and 11 of the menu, 30 lines a state
    pic = p[50]
    empty = next(k for k, v in enumerate(pic.palette) if v[3] == 0)
    height = 12 * LABEL_ROW
    listing = pic.index + [empty] * (pic.w * (height - pic.h))
    list_ends = []
    for state, text in ((11, 'GRAPHICS'), (9, 'SAMURAI WARRIORS')):
        rows, end = fitted(*compose(alphabet, text), 226)  # the game draws 232 columns of a row
        list_ends.append(end)
        for y, line in enumerate(rows):
            for x, (b, a) in enumerate(line):
                listing[(state * LABEL_ROW + y) * pic.w + x] = nearest(pic.palette, b, a, (188, 188, 188), 128)
    graphics_end, samurai_end = list_ends

    # 2. the title
    title = make_title(p[47])

    # 3. the page: labels, then the words of the choices in grey and in yellow
    styles = [(p[50].palette, (188, 188, 188), 128), (p[0].palette, (124, 124, 124), 128), (p[1].palette, (226, 225, 74), 128)]
    palette = [c for style in styles for c in (style[0] + [(0, 0, 0, 0)] * 16)[:16]]
    palette += [(0, 0, 0, 0)] * (256 - len(palette))
    page, page_h, ends = lettering(p, alphabet, styles, palette, LABELS, WORDS)
    effects, effects_h, more = lettering(p, alphabet, styles, palette, EFFECTS, SWITCH)
    settings, settings_h, rest = lettering(p, alphabet, styles, palette, SETTINGS, SIZES)
    screen, screen_h, last = lettering(p, alphabet, styles, palette, SCREEN, SCREEN_WORDS)
    detail, detail_h, fifth = lettering(p, alphabet, styles, palette, DETAIL, SWITCH)
    misc, misc_h, sixth = lettering(p, alphabet, styles, palette, MISC, MISC_WORDS)
    ends += more + last + rest + fifth + sixth

    # 4. the title of the officers' list on the character select screen
    model = select_model(iso, idx)
    officer = officer_title(model)

    # the block: header, then the pictures, each at a multiple of 16
    parts = [bytes(listing[i] | listing[i + 1] << 4 for i in range(0, len(listing), 2)), bytes(title), bytes(page),
             b''.join(struct.pack('<4B', *palette[(k & 0xE7) | ((k & 8) << 1) | ((k & 16) >> 1)]) for k in range(256)), bytes(officer), bytes(effects), bytes(settings), bytes(screen), bytes(detail), bytes(misc)]
    header, at, blob = [MAGIC, VERSION], HEADER, b''
    for part in parts:
        header.append(BASE + at + len(blob))
        blob += part + bytes(-len(part) % 16)
    sixth, fifth, third, ours, second, officers = header.pop(), header.pop(), header.pop(), header.pop(), header.pop(), header.pop()
    header += [height, page_h, graphics_end]
    header += [0] * (OFFICERS // 4 - len(header)) + [officers, second, effects_h, ours, settings_h, third, screen_h, fifth, detail_h, sixth, misc_h, samurai_end]
    header += [0] * (0x100 // 4 - len(header)) + ends
    assert len(header) <= HEADER // 4
    with open(out_path, 'wb') as out:
        out.write(struct.pack('<%dI' % len(header), *header).ljust(HEADER, b'\0') + blob)
    assert HEADER + len(blob) <= 0x100000
    print('menu: %d KB, %s' % ((HEADER + len(blob)) // 1024, ' '.join('%X' % v for v in header[2:6])))
    if preview:
        save(preview, 'list', pic.w, height, listing, pic.palette)
        save(preview, 'title', 240, 624, title, p[47].palette)
        save(preview, 'page', PAGE_W, page_h, page, palette)
        save(preview, 'effects', PAGE_W, effects_h, effects, palette)
        save(preview, 'screen', PAGE_W, screen_h, screen, palette)
        save(preview, 'detail', PAGE_W, detail_h, detail, palette)
        save(preview, 'settings', PAGE_W, settings_h, settings, palette)
        save(preview, 'misc', PAGE_W, misc_h, misc, palette)
        save(preview, 'officer', model.w, model.h, officer, model.palette)
        save(preview, 'model', model.w, model.h, model.index, model.palette)


def long_title(pic, masks, stone, out, row, text):
    """A title that is too long for its place, its letters drawn together as in the game's SCREEN ADJUST and CHARACTER RESET."""
    w, rh = pic.w, TITLE_H
    wide = sum(WORD_SPACE if c == ' ' else LONG_TITLE[c][2] - LONG_TITLE[c][1] + 3 for c in text) - 2
    layer = [[None] * (wide + 8) for _ in range(rh)]  # what the letters have, four columns to the left and right of them
    x = 4
    for c in text:
        if c == ' ':
            x += WORD_SPACE
            continue
        r, s, e = LONG_TITLE[c]
        for dx, sx in enumerate(range(s - 3, e + 4), -3):
            for y in range(rh):
                colour = pic.palette[pic.at(sx, r * rh + y)]
                if not masks[r][y][sx] or (colour[0] > 60 and not s <= sx <= e):  # the stone, or the letter next to it
                    continue
                if layer[y][x + dx] is None or colour[0] > layer[y][x + dx][0]:
                    layer[y][x + dx] = colour
        x += e - s + 3
    step = wide / (LONG_TO - LONG_FROM)
    for y in range(rh):
        for x in range(w):
            out[(row * rh + y) * w + x] = stone[y * w + x]
        for x in range(LONG_FROM - 3, LONG_TO + 4):
            a, b, cover, colour = 4 + (x - LONG_FROM) * step, 4 + (x + 1 - LONG_FROM) * step, 0.0, [0.0] * 4
            for k in range(max(int(a), 0), min(int(b) + 1, len(layer[y]))):
                part = max(0.0, min(b, k + 1) - max(a, k))
                if part and layer[y][k] is not None:
                    cover += part
                    colour = [v + part * n for v, n in zip(colour, layer[y][k])]
            if cover < 0.02:
                continue
            want = [(v + (step - cover) * u) / step for v, u in zip(colour, pic.palette[stone[y * w + x]])]
            out[(row * rh + y) * w + x] = min(range(len(pic.palette)), key=lambda k: sum((v - u) ** 2 for v, u in zip(pic.palette[k], want)))


def make_title(pic):
    """The picture of the titles with GRAPHICS in its thirteenth row (WEAPON RESET), from the letters of the other titles."""
    w, rh, row = pic.w, TITLE_H, 12
    masks = [title_mask(pic, r) for r in range(pic.h // rh)]
    stone = title_stone(pic, masks)
    out = list(pic.index)
    for y in range(rh):
        for x in range(w):
            out[(row * rh + y) * w + x] = stone[y * w + x]
    x, middle = 27, 0
    for c in 'GRAPHICS':
        r, s, e, more = TITLE[c]
        middle = (s + e) // 2
        columns = list(range(s - 3, middle)) + [middle] * more + list(range(middle, e + 4))
        for dx, sx in enumerate(columns, -3):
            inside = s <= sx <= e
            for y in range(rh):
                k = pic.at(sx, r * rh + y)
                if not masks[r][y][sx] or (pic.palette[k][0] > 60 and not inside):  # the stone, or the letter next to it
                    continue
                at = (row * rh + y) * w + x + dx
                if pic.palette[out[at]][0] < 150 or pic.palette[k][0] > pic.palette[out[at]][0]:
                    out[at] = k
        x += e - s + 1 + more + 2
    long_title(pic, masks, stone, out, 1, 'MISCELLANEOUS')  # where SETTINGS is: this picture is only sent for our pages
    long_title(pic, masks, stone, out, 10, 'SAMURAI WARRIORS')  # where ABILITY RESET is
    return out


# where the letters of SELECT MODEL are: the first column and how many. There is no F, I or R: F is an E without its lower arm, I an L
# without its arm, and R is drawn here.
MODEL_LETTERS = {'O': (135, 15), 'C': (80, 13), 'E': (41, 11), 'F': (41, 11), 'I': (54, 6)}
MODEL_TOP, MODEL_BOTTOM = 5, 18
R_ART = '''
.............
###++###+....
.##+...##+...
.##+....##...
.##+....##...
.##+...+##...
.##+...##+...
.##+++##.....
.##+.+##.....
.##+..##+....
.##+..+##....
.##+...##+...
.##+...+##+..
+####+..+###+
'''


def officer_title(pic):
    """SELECT OFFICER in the picture of SELECT MODEL: black letters on a strip of light that fades to the right."""
    w, h = pic.w, pic.h
    under = lambda x, y: pic.palette[pic.at(x, y if not MODEL_TOP - 1 <= y <= MODEL_BOTTOM + 1 else MODEL_TOP - 2)]
    ink = lambda x, y: max(0.0, 1.0 - pic.palette[pic.at(x, y)][0] / 248)  # how much of a letter is here
    solid = max(pic.palette[pic.at(x, y)][3] for y in range(MODEL_TOP, MODEL_BOTTOM + 1) for x in range(26, 110) if ink(x, y) > 0.8)
    dark = [[ink(x, y) if x < 112 and MODEL_TOP <= y <= MODEL_BOTTOM else 0.0 for x in range(w)] for y in range(h)]
    x = 116
    for c in 'OFFICER':
        if c == 'R':
            art = [[{'#': 1.0, '+': 0.55}.get(v, 0.0) for v in line] for line in R_ART.strip('\n').split('\n')]
        else:
            first, n = MODEL_LETTERS[c]
            foot = MODEL_LETTERS['I'][0]
            art = [[ink(first + i, y) for i in range(n)] for y in range(MODEL_TOP, MODEL_BOTTOM + 1)]
            if c == 'F':
                for y in range(MODEL_BOTTOM - 4, MODEL_BOTTOM + 1):
                    art[y - MODEL_TOP] = [ink(foot + i, y) if i < 6 else 0.0 for i in range(n)]
        for dy, line in enumerate(art):
            for dx, v in enumerate(line):
                dark[MODEL_TOP + dy][x + dx] = v
        x += len(art[0]) + (2 if c in 'FI' else 3)
    stretch = (192 - 60) / (x - 60)  # the light reaches as far past the last letter as it did
    out = []
    for y in range(h):
        for i in range(w):
            r, g, b, a = under(i if i < 60 else int(60 + (i - 60) * stretch), y)
            a *= min(1.0, (w - i) / 28)
            d = dark[y][i]
            want = (r * (1 - d), g * (1 - d), b * (1 - d), a + (solid - a) * d)
            out.append(min(range(len(pic.palette)), key=lambda k: distance(pic.palette[k], want)))
    return out


def distance(have, want):
    """How different two colours with their alpha look; the colour of what is hardly there does not matter."""
    return sum((p - q) ** 2 for p, q in zip(have[:3], want[:3])) * max(have[3], want[3]) / 128 + 4 * (have[3] - want[3]) ** 2


def save(folder, name, w, h, index, palette):
    with open(os.path.join(folder, name + '.ppm'), 'wb') as f:
        f.write(b'P6 %d %d 255\n' % (w, h))
        for k in index:
            r, g, b, a = palette[k]
            a = min(1.0, a / 128)
            f.write(bytes(int(c * a + back * (1 - a)) for c, back in zip((r, g, b), (40, 40, 120))))


if __name__ == '__main__':
    main()
