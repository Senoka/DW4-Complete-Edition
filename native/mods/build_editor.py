"""Makes the lettering of the officer editor's page in Xtreme Legends (host/dw4ce_editor.cpp).

Usage: python -I build_editor.py <Xtreme Legends .iso> <its LINKDATA.IDX> <output editor.bin> [preview .pgm]

The editor of Xtreme Legends has NAME, MODEL, COLOR, HEAD, CHEST, ARMS & LEGS, HIP, MOTION and FINISHED in a picture of its own; those are taken as
they are. VOICE, TYPE and SKILL, which only Empires has, are put together from the letters of the Option menu (build_menu.py) in the same way. The
result is a picture as the game's own code takes it (TIM2, 16 colours), the labels below one another in the order of the page. It holds pieces of the
game's pictures: never give it away.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import LABEL_ROW, SECTOR, TITLE_H, Picture, compose, letters, light, linkdata_start, outlined, pictures, title_stone

EDITOR, LABELS = 183, 7                    # the editor's pictures in LINKDATA, and the one with the labels among them
CELL_W, CELL_H = 128, 32
ROWS = [0, 9, 4, 5, 6, 7, 8, 'VOICE', 3, 'TYPE', 'SKILL', 13]  # the rows of the page: from the picture, or letter by letter


def y_of(v, stem):
    """A Y from the upper half of a V and the lower half of an I."""
    rows = [y for y, r in enumerate(v) if max(r) > 0.3]
    v, stem = v[rows[0]:rows[-1] + 1], stem[rows[0]:rows[-1] + 1]
    h, w = len(v), len(v[0])
    half, left = h * 11 // 20, (w - len(stem[0])) // 2
    out = []
    for y in range(h):
        if y < half:
            a = v[min(h - 1, y * h // (half + 3))]
            out.append(list(a))
        else:
            row = [0.0] * w
            for x, b in enumerate(stem[y]):
                row[left + x] = b
            out.append(row)
    return out


# the letters of the title: in which of the editor's titles, and their bright columns
TITLE = {'O': (4, 171, 190), 'F': (6, 87, 101), 'I': (6, 107, 113), 'C': (4, 18, 35), 'E': (4, 60, 74), 'R': (4, 39, 55), 'D': (4, 195, 213), 'T': (4, 98, 116)}


def title(pic, text='OFFICER EDIT'):
    """A title like the editor's others: the stone they stand on, and on it letters out of them."""
    w, rows = pic.w, pic.h // TITLE_H
    disc = [(dx, dy) for dx in range(-3, 4) for dy in range(-3, 4) if dx * dx + dy * dy <= 10]
    masks = []
    for r in range(rows):
        mask = [[False] * w for _ in range(TITLE_H)]
        for y in range(5, 38):
            for x in range(14, w):
                if pic.palette[pic.at(x, r * TITLE_H + y)][0] > 150:
                    for dx, dy in disc:
                        if x + dx < w and 0 <= y + dy < TITLE_H:
                            mask[y + dy][x + dx] = True
        masks.append(mask)
    # to the right the stone fades away; only the short titles (SELECT, CONFIRM, CHANGE) show it there without letters
    out = title_stone(pic, [[[v or (x >= 168 and r not in (0, 6, 7)) for x, v in enumerate(line)] for line in mask] for r, mask in enumerate(masks)])
    x = 18
    for c in text:
        if c == ' ':
            x += 9
            continue
        r, s, e = TITLE[c]
        for sx in range(max(s - 3, 0), min(e + 4, w)):
            for y in range(TITLE_H):
                k = pic.at(sx, r * TITLE_H + y)
                at = y * w + x + sx - s
                if not masks[r][y][sx] or not 0 <= x + sx - s < w or (pic.palette[k][0] > 60 and not s <= sx <= e):  # the stone, or the letter next to it
                    continue
                if pic.palette[out[at]][0] < 150 or pic.palette[k][0] > pic.palette[out[at]][0]:
                    out[at] = k
        x += e - s + 5
    return out


def tim2(index, w, h, palette):
    """A picture as the game's code takes it: 4 bits a pixel with 16 colours, 8 with 256."""
    small = len(palette) == 16
    pixels = bytes(index[k] | index[k + 1] << 4 for k in range(0, len(index), 2)) if small else bytes(index)
    order = range(16) if small else [(k & 0xE7) | ((k & 8) << 1) | ((k & 16) >> 1) for k in range(256)]
    clut = b''.join(struct.pack('<4B', *palette[k]) for k in order)
    log = lambda v: next(k for k in range(11) if 1 << k >= v)
    tex0 = (0x14 if small else 0x13) << 20 | log(w) << 26 | log(h) << 30 | 1 << 34
    head = struct.pack('<IIIHHBBBBHH', 48 + len(clut) + len(pixels), len(clut), len(pixels), 48, len(palette), 0, 1, 3, 4 if small else 5, w, h)
    out = b'TIM2' + struct.pack('<BBH', 4, 0, 1) + b'\0' * 8 + head + struct.pack('<QQII', tex0, 0x260, 0, 0) + pixels + clut
    return out + b'\0' * (-len(out) % 128)


def main(iso_path, idx_path, out, preview=None):
    index = open(idx_path, 'rb').read()
    sector, count = struct.unpack_from('<II', index, EDITOR * 16)
    with open(iso_path, 'rb') as iso:
        iso.seek((linkdata_start(iso) + sector) * SECTOR)
        data = iso.read(count * SECTOR)
    places = [at for at in range(0, len(data), 16) if data[at:at + 4] == b'TIM2']
    if len(places) != 20:
        raise SystemExit('the editor has %d pictures, 20 expected' % len(places))
    have = Picture(data, places[LABELS])
    menu = pictures(iso_path, idx_path)
    alphabet = letters(menu)
    piece = lambda c: [[light(menu[i], x, row * LABEL_ROW + y, 188.0)[0] for x in range(x0, x1 + 1)] for i, row, x0, x1 in [c] for y in range(LABEL_ROW)]
    from build_menu import SOURCES
    alphabet['Y'] = outlined(y_of(piece(SOURCES['V']), piece(SOURCES['I'])), 7)

    # 16 colours: nothing, black as an outline in three strengths, twelve greys
    palette = [(0, 0, 0, 0), (0, 0, 0, 40), (0, 0, 0, 80), (0, 0, 0, 128)] + [(16 + 17 * k,) * 3 + (128,) for k in range(12)]
    top = max(max(have.palette[v][:3]) for v in set(have.index) if have.palette[v][3])

    def colour(b, a):
        if a < 0.12:
            return 0
        if b * top < 24:
            return 1 if a < 0.45 else 2 if a < 0.8 else 3
        return 4 + max(0, min(11, round((b * top - 16) / 17)))

    h = len(ROWS) * CELL_H
    page = [0] * (CELL_W * h)
    first = next(x for x in range(have.w) if any(light(have, x, y, top)[0] > 0.4 for y in range(28)))
    for i, what in enumerate(ROWS):
        if isinstance(what, int):
            for y in range(CELL_H):
                for x in range(CELL_W):
                    page[(i * CELL_H + y) * CELL_W + x] = colour(*light(have, x, what * CELL_H + y, top)) if what * CELL_H + y < have.h else 0
            continue
        rows, end = compose(alphabet, what)
        for y, line in enumerate(rows):
            for x, (b, a) in enumerate(line):
                if first <= x - 13 + first + 3 < CELL_W and a > 0.02:
                    page[(i * CELL_H + y) * CELL_W + x - 13 + first] = max(page[(i * CELL_H + y) * CELL_W + x - 13 + first], colour(b, a))
    titles = Picture(data, places[0])
    first_picture, second = tim2(page, CELL_W, h, palette), title(titles)
    whole = struct.pack('<4I', 0x44345744, 1, 128, 128 + len(first_picture)) + b'\0' * 112 + first_picture + tim2(second, titles.w, TITLE_H, titles.palette)  # "DW4D"
    open(out, 'wb').write(whole)
    print('editor.bin: %d labels and a title, %d bytes' % (len(ROWS), len(whole)))
    if preview:
        with open(preview, 'wb') as f:
            f.write(b'P5 %d %d 255\n' % (CELL_W, h) + bytes(palette[v][0] if palette[v][3] == 128 else 90 for v in page))
        with open(preview + '.title', 'wb') as f:
            f.write(b'P5 %d %d 255\n' % (titles.w, TITLE_H) + bytes(titles.palette[v][0] * titles.palette[v][3] // 128 for v in second))


if __name__ == '__main__':
    main(*sys.argv[1:])
