#!/usr/bin/env python3
"""Portraits for figures of the officer editor: from the player's own disc of Empires, which has one for every figure, colour, head and body, and drawn from the
models on the disc of Xtreme Legends for its own two, the man and the woman, who have none (draw_portraits.py).

Usage: python -I build_portraits.py <Empires .iso> <its LINKDATA.IDX> <host/dw4ce_looks.inc> <output portraits.bin> <Xtreme Legends .iso> <its LINKDATA.IDX>

portraits.bin (host/dw4ce_looks.cpp): "DW4P", version, how many portraits, how many paintings; then the portraits, in the order of the disc
(figure * 54 + colour * 9 + head * 3 + body; the man is figure 6, the woman 7), 256 colours in the order of video memory and 64x80 numbers; then the paintings of the results for the officers of
dw4ce_looks.inc: the number of the portrait, and the file as it is on the disc, which has the form of those of Xtreme Legends."""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import linkdata_start
from draw_portraits import portraits

SECTOR, VERSION, COUNT, OWN = 2048, 3, 6 * 6 * 3 * 3, 2 * 6 * 3 * 3
PORTRAITS, PORTRAIT_SECTORS, WIDE, HIGH = 23, 4, 64, 80
PAINTINGS, PAINTING_SECTORS, BIG_WIDE, BIG_HIGH = 18, 55, 288, 384


def picture(data, wide, high):
    """The numbers and the colours of a picture (TIM2, 256 colours)."""
    colours, numbers, head = struct.unpack_from('<IIH', data, 20)
    if data[:4] != b'TIM2' or struct.unpack_from('<HH', data, 36) != (wide, high) or colours != 1024 or numbers != wide * high:
        sys.exit('this is not the disc of Empires (USA)')
    at = 16 + head
    return data[at:at + numbers], data[at + numbers:at + numbers + colours]


def main(iso, index, looks, out, own_iso, own_index):
    index = open(index, 'rb').read()
    text = open(looks, encoding='utf-8').read()
    text = text[text.index('kLooks[]'):]
    wanted = []
    for figure, head, body, colour in re.findall(r'\{\d+, \d+, \d+, (\d+), \{(\d+), (\d+), \d+, \d+\}, (\d+)\}', text[:text.index('};')]):
        number = int(figure) * 54 + int(colour) * 9 + int(head) * 3 + int(body)
        if number not in wanted:
            wanted.append(number)
    with open(iso, 'rb') as disc:
        start = linkdata_start(disc)

        def part(file, sectors, number):
            first, count, size = struct.unpack_from('<III', index, file * 16)
            if count != COUNT * sectors:
                sys.exit('this is not the disc of Empires (USA)')
            disc.seek((start + first + number * sectors) * SECTOR)
            return disc.read(sectors * SECTOR)

        whole = [b'DW4P' + struct.pack('<3I', VERSION, COUNT + OWN, len(wanted))]
        for number in range(COUNT):
            numbers, colours = picture(part(PORTRAITS, PORTRAIT_SECTORS, number), WIDE, HIGH)
            whole.append(colours + numbers)
        with open(own_iso, 'rb') as own_disc:
            own_start, own_list = linkdata_start(own_disc), open(own_index, 'rb').read()

            def file(number):
                sector, count, size = struct.unpack_from('<III', own_list, (number + 1) * 16)
                own_disc.seek((own_start + sector) * SECTOR)
                return own_disc.read(count * SECTOR)[:size]

            for colours, numbers in portraits(file):
                whole.append(colours + numbers)
        for number in wanted:
            data = part(PAINTINGS, PAINTING_SECTORS, number)
            picture(data, BIG_WIDE, BIG_HIGH)
            whole.append(struct.pack('<I', number) + data)
    whole = b''.join(whole)
    with open(out, 'wb') as f:
        f.write(whole)
    print('portraits.bin: %d portraits, %d paintings, %.1f MB' % (COUNT + OWN, len(wanted), len(whole) / 1e6))


if __name__ == '__main__':
    if len(sys.argv) != 7:
        sys.exit(__doc__)
    main(*sys.argv[1:])
