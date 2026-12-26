"""Takes the generic officers' voices from Empires.

Usage: python -I build_voices.py <Empires .iso> <its LINKDATA.IDX> <its program> <output voices.bin>

The disc image is only read. Xtreme Legends has six voices for all its officers (numbers 44 to 49) and one single cry for each of them; its characters
have eleven, those of the Musou attacks among them. In Empires, where the officers can be played, these six voices have eleven cries each as well, in
files of the very same kind. (Up to 1.8 also a call for the beginning of a battle and 32 remarks on how it goes. They are not taken any more.)

The output is made of whole sectors, because host/dw4ce_officer_moves.cpp lets the game read it like a piece of the disc:
  sector 0 on   a table: the cries (for each voice: where the description is and its size, where the sound is and its size)
  then          the files themselves
It is made of the game's data: never give it away.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

MAGIC, VERSION, SECTOR = 0x56344544, 1, 2048  # "DE4V"
FIRST, VOICES = 44, 6
CRIES, CRIES_OF_ALL = 0x378F20, 60            # the table of the descriptions (sector, size), and behind it the one of the sounds


def file_start(iso, wanted):
    """The first sector of a file on the disc."""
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
        if records[at + 33:at + 33 + records[at + 32]].split(b';')[0] == wanted:
            return struct.unpack_from('<I', records, at + 2)[0]
        at += length
    raise SystemExit('%s is not on this disc' % wanted.decode())


def main():
    iso, elf = open(sys.argv[1], 'rb'), open(sys.argv[3], 'rb').read()

    def read(sector, size):
        iso.seek(sector * SECTOR)
        return iso.read(size)

    offset, address = struct.unpack_from('<II', elf, struct.unpack_from('<I', elf, 28)[0] + 4)
    cries = file_start(iso, b'SE.BNS')

    files = []
    for voice in range(FIRST, FIRST + VOICES):
        for kind in range(2):
            sector, size = struct.unpack_from('<II', elf, CRIES - address + offset + (kind * CRIES_OF_ALL + voice) * 8)
            data = read(cries + sector, size)
            if kind == 0 and data[:8] != b'IECSsreV':
                raise SystemExit('the cries of voice %d are not where they should be' % voice)
            files.append(data)

    first = 1
    starts, body = [], bytearray()
    for data in files:
        starts.append(first + len(body) // SECTOR)
        body += data + bytes(-len(data) % SECTOR)

    head = struct.pack('<4I', MAGIC, VERSION, VOICES, 0)  # 0: no lines
    for i in range(VOICES):
        head += struct.pack('<4I', starts[i * 2], len(files[i * 2]), starts[i * 2 + 1], len(files[i * 2 + 1]))
    with open(sys.argv[4], 'wb') as f:
        f.write(head.ljust(first * SECTOR, b'\0') + body)
    print('voices: %d voices with 11 cries each, %d KB' % (VOICES, (first * SECTOR + len(body)) // 1024))


if __name__ == '__main__':
    main()
