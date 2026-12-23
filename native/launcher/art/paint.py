#!/usr/bin/env python3
"""Paints the launcher's picture and icon (scene.jpg, seal.png, icon.ico). Everything is drawn here from nothing; no picture of the game is used.

  python paint.py        needs Pillow and numpy; only for whoever wants to change the artwork, the results are part of the project"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 2240, 1320  # twice the window
rng = np.random.default_rng(4)


def noise(w, h, cell, octaves=5, stretch=1.0):
    """Soft cloud noise from 0 to 1."""
    total, weight = np.zeros((h, w)), 0.0
    for o in range(octaves):
        c = max(2, cell / 2 ** o)
        small = rng.random((int(h / c) + 3, int(w / (c * stretch)) + 3)).astype(np.float32)
        layer = np.asarray(Image.fromarray(small).resize((w, h), Image.BICUBIC))
        total += layer / 2 ** o
        weight += 1 / 2 ** o
    total /= weight
    return (total - total.min()) / (total.max() - total.min())


def ridge(base, height, rough, seed, peaks=()):
    """The upper line of a mountain range: a midpoint walk plus chosen peaks (x, height, width)."""
    r = np.random.default_rng(seed)
    x = np.arange(W)
    y = np.zeros(W)
    for o in range(1, 8):
        n = 2 ** o + 2
        y += np.interp(x, np.linspace(0, W, n), r.random(n) - 0.5) * height / o ** 1.25 * rough
    for px, ph, pw in peaks:
        d = np.abs(x - px) / pw
        y -= ph * np.exp(-d ** 1.35)
    return base + y


def mix(a, b, t):
    t = t[..., None] if np.ndim(t) == 2 else t
    return a * (1 - t) + b * t


yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
c = lambda s: np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float32)

# sky: night above, the last light low on the right
v = yy / H
sky = mix(c('0B0E17'), c('1D1A26'), np.clip(v * 1.7, 0, 1))
sky = mix(sky, c('5A2320'), np.clip((v - 0.30) * 2.1, 0, 1) * np.clip(0.15 + xx / W * 1.05, 0, 1))
SX, SY, SR = W * 0.762, H * 0.452, 236
d = np.hypot(xx - SX, yy - SY)
sky = mix(sky, c('C8492B'), 0.62 * np.exp(-(d / 620) ** 1.5))
sky = mix(sky, c('F0A05A'), 0.30 * np.exp(-(d / 330) ** 2))
clouds = noise(W, H, 420, 6, 3.4)
sky = mix(sky, c('0A0C14'), np.clip((clouds - 0.46) * 2.4, 0, 0.72) * np.clip(1.15 - v * 1.3, 0, 1))
# the sun, with bands of cloud across it
disc = np.clip((SR - d) / 2.2, 0, 1)
sun = mix(c('F7C987'), c('D9482B'), np.clip((yy - SY + SR) / (2 * SR), 0, 1))
bands = np.clip((noise(W, H, 130, 4, 7.0) - 0.50) * 5, 0, 0.62) * np.clip((yy - SY + 60) / SR, 0, 1)
sky = mix(sky, mix(sun, c('5A1F1D'), bands), disc)

# four ranges, each darker and nearer, with mist lying between them
img = sky
layers = [
    (ridge(H * .60, 70, 1.3, 11, [(W * .52, 150, 110), (W * .60, 90, 70), (W * .93, 210, 150), (W * .36, 80, 120)]), '6E3330', '8E4334', .50),
    (ridge(H * .67, 90, 1.4, 23, [(W * .44, 170, 90), (W * .86, 130, 120), (W * .15, 190, 170)]), '3B2027', '6A322E', .58),
    (ridge(H * .75, 80, 1.5, 37, [(W * .30, 120, 130), (W * .66, 80, 160), (W * .99, 170, 140)]), '1E1520', '46242A', .62),
]
mist = noise(W, H, 300, 5, 4.2)
for line, dark, light, veil in layers:
    top = line[None, :]
    inside = np.clip((yy - top) / 1.6, 0, 1)
    depth = np.clip((yy - top) / 230, 0, 1)
    body = mix(c(dark), c(light), depth * (0.35 + 0.65 * mist))
    shade = noise(W, H, 60, 4, 0.7)
    body = body * (0.86 + 0.28 * shade[..., None] * (1 - depth[..., None]))
    img = mix(img, body, inside)
    img = mix(img, c('A9583C') * 0.55 + c('2A1A22') * 0.45, np.clip(depth - .25, 0, 1) * veil * mist * inside)

scene = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGB')


# ---- the army: silhouettes, drawn four times as large and made smaller, so that the edges are fine
S = 3
INK = (9, 8, 13, 255)


def banner(dr, x, y, h, wide, lean, wind, colour, tails=True):
    """A war banner on a pole: the cloth hangs from a cross-bar and blows to the left."""
    tip = (x + lean, y - h)
    dr.line([(x, y), tip], fill=INK, width=max(2, int(h * .018)))
    dr.polygon([(tip[0] - h * .012, tip[1]), (tip[0], tip[1] - h * .085), (tip[0] + h * .012, tip[1])], fill=INK)
    left, right, n = [], [], 26
    long = h * .60
    for i in range(n + 1):
        t = i / n
        sway = math.sin(t * 5.2 + wind) * wide * .13 * t - wide * .42 * t ** 1.6
        py = tip[1] + h * .03 + long * t
        left.append((tip[0] - wide + sway, py + wide * .10 * math.sin(t * 3 + wind)))
        right.append((tip[0] - wide * .02 + sway * .82, py))
    cloth = left + ([(left[-1][0] + wide * .30, left[-1][1] - long * .10), ((left[-1][0] + right[-1][0]) / 2, left[-1][1] + long * .05), (right[-1][0] - wide * .25, right[-1][1] - long * .09)] if tails else []) + right[::-1]
    dr.polygon(cloth, fill=colour)
    dr.line([(tip[0] - wide * 1.04, tip[1] + h * .03), (tip[0] + wide * .06, tip[1] + h * .03)], fill=INK, width=max(2, int(h * .014)))


def soldier(dr, x, y, s, spear, lean, kind):
    """One man seen from behind, about s high: helmet with a plume, shoulders, skirt of armour, and a spear or a halberd."""
    dr.ellipse([x - s * .085, y - s * .99, x + s * .085, y - s * .80], fill=INK)
    dr.polygon([(x - s * .11, y - s * .86), (x, y - s * 1.03), (x + s * .11, y - s * .86)], fill=INK)
    dr.line([(x, y - s * 1.0), (x + s * .015, y - s * 1.11)], fill=INK, width=max(1, int(s * .035)))
    dr.polygon([(x - s * .21, y - s * .70), (x - s * .10, y - s * .80), (x + s * .10, y - s * .80), (x + s * .21, y - s * .70), (x + s * .17, y - s * .42), (x + s * .25, y), (x - s * .25, y), (x - s * .17, y - s * .42)], fill=INK)
    top = (x + s * .24 + lean, y - s * spear)
    dr.line([(x + s * .20, y - s * .1), top], fill=INK, width=max(2, int(s * .028)))
    b = s * .17
    dr.polygon([(top[0] - b * .22, top[1]), (top[0], top[1] - b * 1.5), (top[0] + b * .22, top[1])], fill=INK)
    if kind == 1:  # ji: the crescent beside the point
        dr.arc([top[0] - b * .15, top[1] - b * .55, top[0] + b * 1.15, top[1] + b * .75], 110, 250, fill=INK, width=max(2, int(s * .032)))
    elif kind == 2:  # tassel
        dr.line([(top[0], top[1] + b * .15), (top[0] - b * .45, top[1] + b * .75)], fill=(120, 34, 28, 255), width=max(2, int(s * .035)))


def troops(y_of, x0, x1, size, count, seed, flags):
    """A row of men and banners along a hill line."""
    r = np.random.default_rng(seed)
    layer = Image.new('RGBA', (W * S // 2, H * S // 2), (0, 0, 0, 0))
    dr = ImageDraw.Draw(layer)
    k = S / 2
    for x in np.linspace(x0, x1, flags):
        x += r.uniform(-18, 18)
        h = size * r.uniform(3.2, 4.3)
        red = r.uniform(.75, 1.1)
        banner(dr, x * k, (y_of(x) + 6) * k, h * k, h * .24 * k, r.uniform(-8, 3) * k, r.uniform(0, 6), (int(122 * red), int(30 * red), int(26 * red), 255))
    for x in np.sort(r.uniform(x0, x1, count)):
        soldier(dr, x * k, (y_of(x) + size * .35) * k, size * r.uniform(.9, 1.08) * k, r.uniform(1.65, 2.1), r.uniform(-5, 5) * k, int(r.integers(0, 3)))
    return layer.resize((W, H), Image.LANCZOS)


def hill(line, colour):
    mask = np.clip((yy - line[None, :]) / 1.4, 0, 1)
    out = np.zeros((H, W, 4), np.float32)
    out[..., :3] = c(colour)
    out[..., 3] = mask * 255
    return Image.fromarray(out.astype(np.uint8), 'RGBA')


def veil(strength, y0, y1, colour):
    band = np.clip((yy - y0) / (y1 - y0), 0, 1) * np.clip((H * 1.02 - yy) / (H * .12), 0, 1)
    out = np.zeros((H, W, 4), np.float32)
    out[..., :3] = c(colour)
    out[..., 3] = 255 * strength * band * (.35 + .65 * mist)
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGBA')


x = np.arange(W)
far = H * .845 + 26 * np.sin(x / 330 + 1.1) + 10 * np.sin(x / 97) - 16 * np.exp(-((x - W * .55) / 260) ** 2)
near = H * .955 - 34 * np.exp(-(np.abs(x - W * .90) / 420) ** 2.2) + 13 * np.sin(x / 210) + 3 * np.sin(x / 31)
scene = scene.convert('RGBA')
row = troops(lambda q: np.interp(q, x, far), W * .34, W * 1.0, 52, 118, 5, 15)
faded = np.asarray(row).astype(np.float32)
faded[..., :3] = faded[..., :3] * .72 + c('5A2A28') * .28
scene.alpha_composite(Image.fromarray(faded.astype(np.uint8), 'RGBA'))
scene.alpha_composite(hill(far + 10, '1A1119'))
scene.alpha_composite(veil(.55, H * .80, H * .93, '7A3A2E'))
scene.alpha_composite(troops(lambda q: np.interp(q, x, near) + 4, W * .27, W * .985, 92, 54, 9, 7))
scene.alpha_composite(hill(near, '08070B'))

# darker to the left and at the edges, where the words are; a little grain like paper
a = np.asarray(scene.convert('RGB')).astype(np.float32)
left = np.clip(1 - xx / (W * .56), 0, 1) ** .85
a = mix(a, c('090A11'), left * .93)
edge = np.clip(np.hypot((xx - W * .60) / (W * .75), (yy - H * .45) / (H * .85)) - .55, 0, 1)
a = mix(a, c('06060A'), np.clip(edge * .9, 0, .8))
a += (rng.random((H, W, 1)) - .5) * 7
Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(HERE, 'scene.jpg'), quality=90, optimize=True)


# ---- the seal: one character, "whole", cut in red stone
def seal(size):
    n = 1024
    r = np.random.default_rng(8)
    im = Image.new('L', (n, n), 0)
    dr = ImageDraw.Draw(im)
    dr.rounded_rectangle([54, 54, n - 54, n - 54], 96, fill=255)
    dr.rounded_rectangle([104, 104, n - 104, n - 104], 62, outline=0, width=24)
    font = next(f for f in ('simkai.ttf', 'STXINGKA.TTF', 'simsun.ttc', 'msyhbd.ttc', 'msgothic.ttc') if os.path.exists(os.path.join(os.environ['WINDIR'], 'Fonts', f)))
    glyph = ImageFont.truetype(os.path.join(os.environ['WINDIR'], 'Fonts', font), 720)
    box = dr.textbbox((0, 0), '全', font=glyph)
    dr.text(((n - box[0] - box[2]) / 2, (n - box[1] - box[3]) / 2), '全', font=glyph, fill=0, stroke_width=16, stroke_fill=0)
    m = np.asarray(im.filter(ImageFilter.GaussianBlur(5))).astype(np.float32) / 255
    wear = np.asarray(Image.fromarray(r.random((130, 130)).astype(np.float32)).resize((n, n), Image.BICUBIC))
    fine = np.asarray(Image.fromarray(r.random((400, 400)).astype(np.float32)).resize((n, n), Image.BICUBIC))
    m = np.clip((m + (wear - .5) * .34 + (fine - .5) * .16 - .47) * 9, 0, 1)
    out = np.zeros((n, n, 4), np.float32)
    top = np.linspace(0, 1, n)[:, None, None]
    out[..., :3] = np.array([214, 62, 40]) * (1 - top) + np.array([158, 30, 26]) * top
    out[..., 3] = m * 255
    return Image.fromarray(out.astype(np.uint8), 'RGBA').resize((size, size), Image.LANCZOS)


mark = seal(512)
mark.resize((256, 256), Image.LANCZOS).save(os.path.join(HERE, 'seal.png'), optimize=True)
plate = Image.new('RGBA', (512, 512), (0, 0, 0, 0))
ImageDraw.Draw(plate).rounded_rectangle([26, 26, 486, 486], 54, fill=(244, 226, 196, 255))
plate.alpha_composite(mark)
plate.save(os.path.join(HERE, 'icon.ico'), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print('scene.jpg %d KB, seal.png %d KB, icon.ico %d KB, character from %s' % tuple([os.path.getsize(os.path.join(HERE, f)) >> 10 for f in ('scene.jpg', 'seal.png', 'icon.ico')] + ['a font of Windows']))
