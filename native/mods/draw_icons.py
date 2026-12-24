"""draw_icons.py <host/dw4ce_icons.inc> [sheet.png]: the buttons of an Xbox controller for BUTTONS in the GRAPHICS options, drawn here with lines and circles
(nothing is taken from anywhere), in the sizes and with the 16 colours the games use for the ones of the PS2 pad. The result is kept in the source; this only has
to run again when the drawing changes. Needs Pillow."""
import sys
from PIL import Image, ImageDraw, ImageFilter

K = 16  # drawn so many times larger
WHITE, DARK = (250, 250, 250), (18, 20, 22)


def canvas(w, h):
    return Image.new('RGBA', (w * K, h * K), (0, 0, 0, 0))


def stroke(d, points, width, color, ox, oy, sx=1.0, sy=1.0):
    p = [((ox + x * sx) * K, (oy + y * sy) * K) for x, y in points]
    r = width * K / 2
    d.line(p, fill=color, width=int(width * K), joint='curve')
    for x, y in p:
        d.ellipse((x - r, y - r, x + r, y + r), fill=color)


def curve(cx, cy, rx, ry, a0, a1, n=14):
    import math
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


# letters in a box one wide and one high
LETTERS = {
    'A': [[(0, 1), (0.5, 0), (1, 1)], [(0.2, 0.66), (0.8, 0.66)]],
    'B': [[(0, 0), (0, 1)], [(0, 0), (0.6, 0)] + curve(0.6, 0.24, 0.34, 0.24, -90, 90) + [(0, 0.48)], [(0, 0.48), (0.62, 0.48)] + curve(0.62, 0.74, 0.38, 0.26, -90, 90) + [(0, 1)]],
    'X': [[(0, 0), (1, 1)], [(1, 0), (0, 1)]],
    'Y': [[(0, 0), (0.5, 0.5), (1, 0)], [(0.5, 0.5), (0.5, 1)]],
    'L': [[(0, 0), (0, 1), (0.9, 1)]],
    'R': [[(0, 1), (0, 0), (0.6, 0)] + curve(0.6, 0.27, 0.36, 0.27, -90, 90) + [(0, 0.54)], [(0.5, 0.54), (1, 1)]],
    'T': [[(0, 0), (1, 0)], [(0.5, 0), (0.5, 1)]],
    'M': [[(0, 1), (0, 0), (0.5, 0.62), (1, 0), (1, 1)]],
    'E': [[(0.9, 0), (0, 0), (0, 1), (0.9, 1)], [(0, 0.5), (0.75, 0.5)]],
    'N': [[(0, 1), (0, 0), (1, 1), (1, 0)]],
    'U': [[(0, 0), (0, 0.62)] + curve(0.5, 0.62, 0.5, 0.38, 180, 0) + [(1, 0)]],
    'V': [[(0, 0), (0.5, 1), (1, 0)]],
    'I': [[(0.5, 0), (0.5, 1)]],
    'W': [[(0, 0), (0.25, 1), (0.5, 0.25), (0.75, 1), (1, 0)]],
}


def letter(img, c, x, y, w, h, width, color, shadow=None):
    for dx, dy, col in ([(0.7, 0.7, shadow)] if shadow else []) + [(0, 0, color)]:
        d = ImageDraw.Draw(img)
        for s in LETTERS[c]:
            stroke(d, s, width, col, x + dx, y + dy, w, h)


def shaded(w, h, shape, top, bottom, edge):
    """a body with a dark rim, lighter above than below"""
    img = canvas(w, h)
    shape(ImageDraw.Draw(img), 0.0, edge + (255,))
    inner = Image.new('L', img.size, 0)
    shape(ImageDraw.Draw(inner), 1.0, 255)
    fill = Image.new('RGBA', img.size)
    px = ImageDraw.Draw(fill)
    for y in range(h * K):
        t = min(1.0, y / (18 * K))
        px.line((0, y, w * K, y), fill=tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)) + (255,))
    img.paste(fill, (0, 0), inner)
    return img


def face(c, top, bottom, edge):
    img = shaded(20, 20, lambda d, i, col: d.ellipse(((0.6 + i) * K, (0.4 + i) * K, (18.8 - i) * K, (18.4 - i) * K), fill=col), top, bottom, edge)
    gloss = canvas(20, 20)
    ImageDraw.Draw(gloss).ellipse((3.4 * K, 1.8 * K, 16 * K, 9 * K), fill=(255, 255, 255, 62))
    img.alpha_composite(gloss.filter(ImageFilter.GaussianBlur(K * 0.6)))
    letter(img, c, 6.1 if c != 'B' else 6.6, 4.9, 7.2 if c != 'B' else 6.4, 8.8, 2.1, WHITE + (255,), edge + (210,))
    return img


def shoulder(text, side):
    def shape(d, i, col):
        big, small = (6.5 - i) * K, (3 - i) * K
        x0, y0, x1, y1 = (0.4 + i) * K, (1.4 + i) * K, (19.2 - i) * K, (17.6 - i) * K
        d.rounded_rectangle((x0, y0, x1, y1), small, fill=col)
        d.rectangle((x0, y0, x0 + big, y0 + big) if side == 'L' else (x1 - big, y0, x1, y0 + big), fill=(0, 0, 0, 0) if isinstance(col, tuple) else 0)
        d.ellipse((x0, y0, x0 + 2 * big, y0 + 2 * big) if side == 'L' else (x1 - 2 * big, y0, x1, y0 + 2 * big), fill=col)
    img = shaded(20, 20, shape, (118, 122, 128), (62, 65, 70), DARK)
    letter(img, text[0], 4.0, 5.4, 4.6, 8.2, 1.9, WHITE + (255,), DARK + (230,))
    letter(img, text[1], 11.3, 5.4, 4.6, 8.2, 1.9, WHITE + (255,), DARK + (230,))
    return img


def middle(word, picture):
    """the two small buttons in the middle, with their name below as on the pictures they stand in for"""
    img = canvas(40, 20)
    body = shaded(40, 20, lambda d, i, col: d.ellipse(((13.4 + i) * K, (0.0 + i * 0.5) * K, (26.6 - i) * K, (11.2 - i * 0.5) * K), fill=col), (84, 88, 94), (44, 47, 52), DARK)
    img.alpha_composite(body)
    d = ImageDraw.Draw(img)
    if picture == 'menu':
        for y, half in ((2, 2.5), (5, 3.5), (8, 2.5)):
            d.rectangle(((20 - half) * K, y * K, (20 + half) * K - 1, (y + 1) * K - 1), fill=WHITE + (255,))
    else:
        for x, y, w, h in ((16, 2, 6, 5), (19, 4, 6, 5)):
            d.rectangle((x * K, y * K, (x + w) * K - 1, (y + h) * K - 1), fill=(58, 61, 66, 255), outline=WHITE + (255,), width=K)
    widths = {'I': 2.4, 'M': 6.4, 'W': 7.4}
    total = sum(widths.get(c, 5.2) for c in word) + 2.4 * (len(word) - 1)
    for col, dx, dy, extra in ((DARK + (255,), 0, 0, 1.7), (WHITE + (255,), 0, 0, 0)):
        x = 20 - total / 2
        for c in word:
            w = widths.get(c, 5.2)
            d = ImageDraw.Draw(img)
            for s in LETTERS[c]:
                stroke(d, s, 1.6 + extra, col, x + dx, 12.6 + dy, w, 5.6)
            x += w + 2.4
    return img


def small(img, w, h):
    """down to the size of the game's, the colours of what is see-through left out of the mixture"""
    px, out = img.load(), []
    for y in range(h):
        for x in range(w):
            r = g = b = a = 0
            for j in range(0, K, 2):
                for i in range(0, K, 2):
                    p = px[x * K + i, y * K + j]
                    r += p[0] * p[3]; g += p[1] * p[3]; b += p[2] * p[3]; a += p[3]
            n = (K // 2) ** 2
            out.append((r / a, g / a, b / a, a / n) if a else (0.0, 0.0, 0.0, 0.0))
    return out


def sixteen(px):
    """16 colours, the first of them nothing: k-means over what can be seen"""
    seen = [p for p in px if p[3] > 6]
    far = lambda p, q: sum((p[i] * p[3] - q[i] * q[3]) ** 2 for i in range(3)) / 65025 + 1.5 * (p[3] - q[3]) ** 2
    centre = [max(seen, key=lambda p: p[3] * (p[0] + p[1] + p[2]))]
    while len(centre) < 15:
        centre.append(max(seen, key=lambda p: min(far(p, q) for q in centre)))
    for _ in range(24):
        group = [[] for _ in centre]
        for p in seen:
            group[min(range(15), key=lambda k: far(p, centre[k]))].append(p)
        for k, g in enumerate(group):
            if g:
                a = sum(p[3] for p in g)
                centre[k] = tuple(sum(p[i] * p[3] for p in g) / a for i in range(3)) + (a / len(g),)
    centre.sort(key=lambda p: (p[3], sum(p[:3])))
    index = [0 if p[3] <= 6 else 1 + min(range(15), key=lambda k: far(p, centre[k])) for p in px]
    words = [0] + [min(128, round(q[3] * 128 / 255)) << 24 | round(q[2]) << 16 | round(q[1]) << 8 | round(q[0]) for q in centre]
    return index, words


ICONS = [  # in the order of the games' own: circle, cross, triangle, square, then L1 L2 R1 R2 START SELECT
    ('B', 20, face('B', (236, 84, 70), (168, 28, 26), (70, 10, 12))),
    ('A', 20, face('A', (122, 200, 72), (56, 132, 30), (20, 54, 12))),
    ('Y', 20, face('Y', (250, 200, 62), (206, 138, 14), (92, 56, 6))),
    ('X', 20, face('X', (84, 156, 240), (26, 84, 180), (10, 32, 78))),
    ('LB', 20, shoulder('LB', 'L')), ('LT', 20, shoulder('LT', 'L')), ('RB', 20, shoulder('RB', 'R')), ('RT', 20, shoulder('RT', 'R')),
    ('MENU', 40, middle('MENU', 'menu')), ('VIEW', 40, middle('VIEW', 'view')),
]

if __name__ == '__main__':
    lines, sheet = [], Image.new('RGB', (280, 24), (70, 72, 120))
    at = 2
    for name, w, big in ICONS:
        index, words = sixteen(small(big, w, 20))
        hexed = ''.join('%X' % i for i in index)
        rows = '\n'.join('     "%s"' % hexed[y * w:(y + 1) * w] for y in range(20))
        lines.append('    {"%s", %d,\n%s,\n     {%s}},' % (name, w, rows, ', '.join('0x%08X' % v for v in words)))
        for i, k in enumerate(index):
            v = words[k]; a = (v >> 24) / 128; x, y = at + i % w, 2 + i // w; o = sheet.getpixel((x, y))
            sheet.putpixel((x, y), tuple(int(o[c] * (1 - a) + ((v >> 8 * c) & 255) * a) for c in range(3)))
        at += w + 4
    with open(sys.argv[1], 'w', encoding='utf-8', newline='\n') as f:
        f.write('// made by mods/draw_icons.py: name, width, 20 rows of colour numbers, the 16 colours (red in the lowest byte, 0x80 is solid)\n' + '\n'.join(lines) + '\n')
    if len(sys.argv) > 2:
        sheet.resize((1680, 144), Image.NEAREST).save(sys.argv[2])
    print('%d icons' % len(ICONS))
