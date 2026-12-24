"""Takes the figures of Empires' officer editor, which Xtreme Legends does not have.

Usage: python -I build_figures.py <Empires .iso> <its LINKDATA.IDX> <its program> <output figures.bin>

The disc image is only read. Both games put an edited officer together in the same way: a body (model, texture, a second texture, a third file), and
four parts with three models and three textures each. Xtreme Legends has a man and a woman, Empires six: hero, warrior, strategist, princess, amazon and
girl. Even the hero and the princess are not quite the man and the woman. host/dw4ce_figures.cpp gives the game the numbers of these files, FIRST and
following, and what it reads for them. It is made of the game's data: never give it away.

  head: magic, version, FIRST, how many files; the six rows of 25 numbers the game has for a body; six times 4 x 3 numbers of the parts' models, the same
  for their textures; six times three rows of 144 bytes (how long hair and clothes swing); for each file its sector here and its size; the files.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import linkdata_start

MAGIC, VERSION, FIRST, SECTOR = 0x46344544, 1, 0x7400, 2048  # "DE4F"
FIGURES, NOTHING, NOTHING_XL = 6, 0x82B, 0xAC9
BODIES, BODY, FIRST_BODY = 0x37D560, 50, 42
MODELS, TEXTURES = 0x37F440, 0x37F4D0
SWING, SWING_ROW = 511, 144


def main(iso, idx, elf, out):
    disc, index, program = open(iso, 'rb'), open(idx, 'rb').read(), open(elf, 'rb').read()
    start = linkdata_start(disc)
    offset, address0 = struct.unpack_from('<II', program, struct.unpack_from('<I', program, 28)[0] + 4)
    halves = lambda address, n: struct.unpack_from('<%dh' % n, program, address - address0 + offset)

    def file(number):
        sector, count, size = struct.unpack_from('<III', index, number * 16)
        disc.seek((start + sector) * SECTOR)
        return disc.read(count * SECTOR)[:size]

    numbers = {}

    def ours(number):
        """The number of a file of Empires, as the program counts them, one less than in the index."""
        return NOTHING_XL if number == NOTHING else numbers.setdefault(number, FIRST + len(numbers))

    rows = [ours(n) for f in range(FIGURES) for n in halves(BODIES + (FIRST_BODY + f) * BODY, 25)]
    parts = [ours(n) for table in (MODELS, TEXTURES) for n in halves(table, FIGURES * 12)]
    if len(numbers) != FIGURES * 28 or max(numbers) + 1 >= len(index) // 16:
        sys.exit('this is not the program of Empires (USA)')
    swing = file(SWING)[FIRST_BODY * 3 * SWING_ROW:][:FIGURES * 3 * SWING_ROW]
    head = struct.pack('<4I', MAGIC, VERSION, FIRST, len(numbers)) + struct.pack('<%dh' % len(rows + parts), *rows, *parts) + b'\0' * 8
    head = head[:len(head) // 4 * 4] + swing
    first = (len(head) + len(numbers) * 8 + SECTOR - 1) // SECTOR
    table, data = b'', b''
    for number in numbers:
        contents = file(number + 1)
        table += struct.pack('<2I', first + len(data) // SECTOR, len(contents))
        data += contents + b'\0' * (-len(contents) % SECTOR)
    head += table
    with open(out, 'wb') as f:
        f.write(head + b'\0' * (-len(head) % SECTOR) + data)
    print('figures.bin: %d figures, %d files, %.1f MB' % (FIGURES, len(numbers), (first * SECTOR + len(data)) / 1e6))


if __name__ == '__main__':
    main(*sys.argv[1:])
