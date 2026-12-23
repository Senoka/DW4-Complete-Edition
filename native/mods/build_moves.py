"""Takes from Empires what its generic officers have and those of Xtreme Legends lack, because nobody could play them there.

Usage: python -I build_moves.py <Xtreme Legends .iso> <its LINKDATA.IDX> <its program> <Empires .iso> <its LINKDATA.IDX> <its program> <output moves.bin>

The disc images are only read. Both games describe a fighting style with a row of 20 bytes: eight bytes of kinds and the numbers of six files (the
motions, a second file of them, the table that says which motion belongs to which move, the table of the attacks, motions of the style's own, and
motions only a player needs). Nearly all files are the same in both games, byte for byte. For the four styles of the officers Empires has other
tables and the two last files, which Xtreme Legends leaves empty: with them come the jump charge, deflecting, mounting and the like.

The output has the rows for Xtreme Legends with its own numbers wherever it has the same file, and the other files with numbers from FIRST on;
host/dw4ce_officer_moves.cpp hands them to the game. Also what each officer begins with. It is made of the game's data: never give it away.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import linkdata_start

MAGIC, VERSION, FIRST = 0x4D344544, 2, 0x7000  # "DE4M"
STYLES = {47: 20, 48: 16, 51: 26, 53: 24}      # the officers' styles, and the character who fights with the same weapon
ROW, NAMES, SECTOR = 20, 286, 2048
RECORDS, RECORD, RECORDS_USED = 54, 26, 545    # the officer records of Empires
BASE, SECOND, MOTIONS, ATTACKS, OWN, PLAYER = range(6)


class Disc:
    def __init__(self, iso, idx, elf, table, nothing, name_pointers):
        self.iso, self.index, self.elf = open(iso, 'rb'), open(idx, 'rb').read(), open(elf, 'rb').read()
        self.start, self.table, self.nothing, self.name_pointers = linkdata_start(self.iso), table, nothing, name_pointers

    def file(self, number):
        sector, count, size = struct.unpack_from('<III', self.index, number * 16 + 16)
        self.iso.seek((self.start + sector) * SECTOR)
        return self.iso.read(count * SECTOR)[:size]

    def at(self, address):
        """The place of an address in the program."""
        offset, address0 = struct.unpack_from('<II', self.elf, struct.unpack_from('<I', self.elf, 28)[0] + 4)
        return address - address0 + offset

    def row(self, style):
        a = self.at(self.table + style * ROW)
        return self.elf[a:a + 8], list(struct.unpack_from('<6h', self.elf, a + 8))

    def name(self, number):
        a = self.at(struct.unpack_from('<I', self.elf, self.at(self.name_pointers + number * 4))[0])
        return self.elf[a:self.elf.index(b'\0', a)] if 0 < a < len(self.elf) else b''


def merged_motions(xl, emp):
    """Empires' table. What it has taken away from an officer (five motions of the axe) stays."""
    out = bytearray(emp)
    for i in range(0, len(out), 16):
        if struct.unpack_from('<i', emp, i + 4)[0] == 0 and struct.unpack_from('<i', xl, i + 4)[0] != 0:
            out[i:i + 16] = xl[i:i + 16]
    return bytes(out)


def main():
    xl = Disc(*sys.argv[1:4], 0x31CE50, 2761, 0x3345B0)
    emp = Disc(*sys.argv[4:7], 0x3800E0, 2091, 0x397A10)

    files, rows = [], []

    def ours(data):
        if data not in files:
            files.append(data)
        return FIRST + files.index(data)

    for style, character in STYLES.items():
        kinds, x = xl.row(style)
        kinds_e, e = emp.row(style)
        _, like = xl.row(character)
        if x[OWN] != xl.nothing or e[OWN] == emp.nothing or xl.file(x[BASE]) != emp.file(e[BASE]):
            raise SystemExit('style %d is not what it should be' % style)
        new = list(x)
        second = emp.file(e[SECOND])
        if xl.file(x[SECOND]) != second:  # one motion more, which is empty in the other file; a character shares it, and gets the same
            new[SECOND] = ours(second)
            kinds_c, c = xl.row(character)
            if c[SECOND] == x[SECOND]:
                c[SECOND] = new[SECOND]
                rows.append((character, kinds_c, c))
        new[MOTIONS] = ours(merged_motions(xl.file(x[MOTIONS]), emp.file(e[MOTIONS])))
        new[ATTACKS] = ours(emp.file(e[ATTACKS]))
        new[OWN] = ours(emp.file(e[OWN]))
        if xl.file(like[PLAYER]) != emp.file(e[PLAYER]):
            raise SystemExit("the player's motions of character %d are not those of style %d" % (character, style))
        new[PLAYER] = like[PLAYER]
        rows.append((style, kinds[:7] + kinds_e[7:8], new))

    # What an officer begins with: life, Musou, attack and defence. The 42 characters of Xtreme Legends have the same life and Musou as in Empires
    # and four fifths of its attack and defence, every one of them.
    records, by_name = emp.file(RECORDS), {}
    for a in range(0, min(len(records), RECORDS_USED * RECORD) - RECORD + 1, RECORD):
        name, values = struct.unpack_from('<H', records, a)[0], records[a + 8:a + 12]
        if min(values) and a // RECORD >= 42:
            by_name.setdefault(emp.name(name), bytes((values[0], values[1], values[2] * 4 // 5, values[3] * 4 // 5)))
    begin = [by_name.get(xl.name(n), bytes(4)) if n >= 42 else bytes(4) for n in range(NAMES)]

    head = struct.pack('<6I', MAGIC, VERSION, NAMES, len(rows), len(files), FIRST)
    head += b''.join(begin)
    for style, kinds, numbers in rows:  # the new row, and the game's own
        kinds_was, was = xl.row(style)
        head += struct.pack('<I', style) + kinds + struct.pack('<6h', *numbers) + kinds_was + struct.pack('<6h', *was)
    offset, table = (len(head) + 8 * len(files) + 15) & ~15, b''
    body = b''
    for data in files:
        table += struct.pack('<II', offset + len(body), len(data))
        body += data + bytes(-len(data) % 16)
    with open(sys.argv[7], 'wb') as f:
        f.write((head + table).ljust(offset, b'\0') + body)
    print('moves: %d styles, %d files, %d officers with values of their own, %d KB' % (len(rows), len(files), sum(1 for b in begin if any(b)), (offset + len(body)) // 1024))


if __name__ == '__main__':
    main()
