"""Takes the generic officers' voices from Empires.

Usage: python -I build_voices.py <Empires .iso> <its LINKDATA.IDX> <its program> <output voices.bin>

The disc image is only read. Xtreme Legends has six voices for all its officers (numbers 44 to 49) and one single cry for each of them; its characters
have eleven, those of the Musou attacks among them. In Empires, where the officers can be played, these six voices have eleven cries each as well, in
files of the very same kind. They also have a call for the beginning of a battle and 32 remarks on how it goes, which Xtreme Legends does not have.

The output is made of whole sectors, because host/dw4ce_officer_moves.cpp lets the game read it like a piece of the disc:
  sector 0 on   a table: the cries (for each voice: where the description is and its size, where the sound is and its size), then the lines
                (for each voice 33: where the text is, the first sector of the recording and its size; the call is the last one), then the texts
  then          the files themselves
It is made of the game's data: never give it away.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import linkdata_start

MAGIC, VERSION, SECTOR = 0x56344544, 1, 2048  # "DE4V"
FIRST, VOICES, REMARKS = 44, 6, 32
CRIES, CRIES_OF_ALL = 0x378F20, 60            # the table of the descriptions (sector, size), and behind it the one of the sounds
LINES, CALLS_AT, REMARKS_AT = 83, 9, 11       # the file with everything the voices say in English (84: in Japanese), and which words of its head say where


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
    iso, index, elf = open(sys.argv[1], 'rb'), open(sys.argv[2], 'rb').read(), open(sys.argv[3], 'rb').read()

    def read(sector, size):
        iso.seek(sector * SECTOR)
        return iso.read(size)

    offset, address = struct.unpack_from('<II', elf, struct.unpack_from('<I', elf, 28)[0] + 4)
    cries, recordings = file_start(iso, b'SE.BNS'), file_start(iso, b'VOICE.BNS')

    files = []
    for voice in range(FIRST, FIRST + VOICES):
        for kind in range(2):
            sector, size = struct.unpack_from('<II', elf, CRIES - address + offset + (kind * CRIES_OF_ALL + voice) * 8)
            data = read(cries + sector, size)
            if kind == 0 and data[:8] != b'IECSsreV':
                raise SystemExit('the cries of voice %d are not where they should be' % voice)
            files.append(data)

    sector, _, size = struct.unpack_from('<III', index, LINES * 16 + 16)
    said = read(linkdata_start(iso) + sector, size)
    calls, remarks = said[struct.unpack_from('<I', said, CALLS_AT * 4)[0]:], said[struct.unpack_from('<I', said, REMARKS_AT * 4)[0]:]

    lines = []

    def line(data, number):
        """A line: how it is written, a zero, and at the next multiple of four the sector and the size of the recording."""
        at = struct.unpack_from('<I', data, 4 + 4 * number)[0]
        end = data.index(b'\0', at)
        sector, size = struct.unpack_from('<II', data, (end + 4) & ~3)
        sound = read(recordings + sector, size)
        if not data[at:end].startswith(b'54') or b'"' not in data[at:end] or size < SECTOR or size % 16 or sound[:16] != bytes(16):
            raise SystemExit('this is not a line: %r' % data[at:end])
        # who speaks is written in one of Empires' colours; in Xtreme Legends every officer's name has this one
        text = data[at:end]
        lines.append((b'54\x1bC3%s\x1bR ' + text[text.index(b'"'):], len(files)))
        files.append(sound)

    for voice in range(FIRST, FIRST + VOICES):
        own = remarks[struct.unpack_from('<I', remarks, voice * 8)[0]:]
        for number in range(REMARKS):
            line(own, number)
        line(calls, voice)

    cry_table, line_table = 16 + 0, 16 + VOICES * 16
    texts_at, texts, where = line_table + len(lines) * 12, b'', []
    for text, _ in lines:
        where.append(texts_at + len(texts))
        texts += text + b'\0'
    first = (texts_at + len(texts) + SECTOR - 1) // SECTOR
    starts, body = [], bytearray()
    for data in files:
        starts.append(first + len(body) // SECTOR)
        body += data + bytes(-len(data) % SECTOR)

    head = struct.pack('<4I', MAGIC, VERSION, VOICES, REMARKS + 1)
    assert len(head) == cry_table
    for i in range(VOICES):
        head += struct.pack('<4I', starts[i * 2], len(files[i * 2]), starts[i * 2 + 1], len(files[i * 2 + 1]))
    for (_, number), at in zip(lines, where):
        head += struct.pack('<3I', at, starts[number], len(files[number]))
    with open(sys.argv[4], 'wb') as f:
        f.write((head + texts).ljust(first * SECTOR, b'\0') + body)
    print('voices: %d voices with 11 cries each, %d lines, %d KB' % (VOICES, len(lines), (first * SECTOR + len(body)) // 1024))


if __name__ == '__main__':
    main()
