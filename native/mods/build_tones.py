"""Takes the four voices of Empires' officer editor that Xtreme Legends does not have.

Usage: python -I build_tones.py <Xtreme Legends .iso> <its LINKDATA.IDX> <Empires .iso> <its LINKDATA.IDX> <its program> <output tones.bin>

The disc images are only read. An edited officer of Xtreme Legends speaks as a man (voice 42) or a woman (43). In Empires one can choose: fiery is that
man and active that woman; savage, calm, mild and innocent are voices 55 to 58. Each of them has the eleven cries every character has, and its own
version of all the lines an edited officer says in a battle. Both games keep those in a file of the same kind, in three blocks: for each voice a list,
and the same line has the same place in every list. That is checked here with the lines of the man and the woman, which are the same in both games.

  sector 0 on   head: magic, version, voices, lines of each, how many of them are in each block; the cries (for each voice: sector and size of the
                description, of the sound); the lines (for each voice: where the text is, sector and size of the recording); the texts
  then          the recordings
It is made of the games' data: never give it away.
"""

import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_menu import linkdata_start
from build_voices import CRIES, CRIES_OF_ALL, SECTOR, file_start

MAGIC, VERSION, FIRST_LINE = 0x54344544, 1, 9200    # "DE4T"; the numbers of the recordings, behind those of build_voices.py
VOICES, MAN, WOMAN = (55, 56, 57, 58), 42, 43
XL_LINES, XL_BLOCKS, EMP_LINES, EMP_BLOCKS = 288, (3, 7, 9), 84, (3, 5, 7)   # the files with the lines, and which words of their heads say where


def main(xl_iso, xl_idx, iso_path, idx, elf_path, out):
    def linkdata(iso, index, number):
        sector, _, size = struct.unpack_from('<III', open(index, 'rb').read(), number * 16)
        with open(iso, 'rb') as f:
            f.seek((linkdata_start(f) + sector) * SECTOR)
            return f.read(size)

    word = lambda d, at: struct.unpack_from('<I', d, at)[0]
    ours, theirs = linkdata(xl_iso, xl_idx, XL_LINES), linkdata(iso_path, idx, EMP_LINES)

    def lines(d, block, voice):
        own = block + word(d, block + voice * 8)
        out = []
        for k in range(word(d, own)):
            at = own + word(d, own + 4 + 4 * k)
            end = d.index(b'\0', at)
            out.append((d[at:end], (end + 4) & ~3))
        return out

    iso, elf = open(iso_path, 'rb'), open(elf_path, 'rb').read()
    offset, address = struct.unpack_from('<II', elf, struct.unpack_from('<I', elf, 28)[0] + 4)
    cries, recordings = file_start(iso, b'SE.BNS'), file_start(iso, b'VOICE.BNS')

    def read(sector, size):
        iso.seek(sector * SECTOR)
        return iso.read(size)

    files, texts, counts, said = [], [], [], {v: [] for v in VOICES}
    for voice in VOICES:
        for kind in range(2):
            data = read(*(lambda s, n: (cries + s, n))(*struct.unpack_from('<II', elf, CRIES - address + offset + (kind * CRIES_OF_ALL + voice) * 8)))
            if kind == 0 and data[:8] != b'IECSsreV':
                raise SystemExit('the cries of voice %d are not where they should be' % voice)
            files.append(data)
    for a, b in zip(XL_BLOCKS, EMP_BLOCKS):
        a, b = word(ours, a * 4), word(theirs, b * 4)
        for voice in (MAN, WOMAN):
            have, want = [re.sub(rb'@\d+$', b'', t) for t, _ in lines(ours, a, voice)], [t for t, _ in lines(theirs, b, voice)]
            if len(have) != len(want) or sum(p == q for p, q in zip(have, want)) < len(have) * 0.8:
                raise SystemExit('the lines of voice %d are not the same in both games' % voice)
        counts.append(len(have))
        for voice in VOICES:
            for text, at in lines(theirs, b, voice):
                if not text:  # nothing is said here; whatever the man or the woman has stays
                    said[voice].append((b'', None))
                    continue
                sector, size = struct.unpack_from('<II', theirs, at)
                sound = read(recordings + sector, size)
                if b'"' not in text or size < SECTOR or size % 16 or sound[:16] != bytes(16):
                    raise SystemExit('this is not a line: %r' % text)
                number = FIRST_LINE + VOICES.index(voice) * 64 + len(said[voice])
                said[voice].append((text + b'@%04d' % number, len(files)))
                files.append(sound)

    each = sum(counts)
    assert all(len(v) == each for v in said.values()) and each < 64
    table = 32 + len(VOICES) * 16
    texts_at, body_texts, where = table + len(VOICES) * each * 12, b'', []
    for voice in VOICES:
        for text, _ in said[voice]:
            where.append(texts_at + len(body_texts))
            body_texts += text + b'\0'
    first = (texts_at + len(body_texts) + SECTOR - 1) // SECTOR
    starts, body = [], bytearray()
    for data in files:
        starts.append(first + len(body) // SECTOR)
        body += data + bytes(-len(data) % SECTOR)
    head = struct.pack('<8I', MAGIC, VERSION, len(VOICES), each, *counts, FIRST_LINE)
    for i in range(len(VOICES)):
        head += struct.pack('<4I', starts[i * 2], len(files[i * 2]), starts[i * 2 + 1], len(files[i * 2 + 1]))
    for (_, number), at in zip([line for voice in VOICES for line in said[voice]], where):
        head += struct.pack('<3I', at, starts[number], len(files[number])) if number is not None else bytes(12)
    with open(out, 'wb') as f:
        f.write((head + body_texts).ljust(first * SECTOR, b'\0') + body)
    print('tones.bin: %d voices with 11 cries and %d lines each, %d KB' % (len(VOICES), each, (first * SECTOR + len(body)) // 1024))


if __name__ == '__main__':
    main(*sys.argv[1:])
