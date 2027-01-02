"""The officers of Samurai Warriors: Xtreme Legends who lead squads in Dynasty Warriors 4: Xtreme Legends, without the weapon in their hands: for whoever of them is lent another one.

Usage: python -I build_sw1_lead.py <Samurai Warriors: Xtreme Legends> <Dynasty Warriors 4: Xtreme Legends> <its LINKDATA.IDX> <its program> <folder>
Makes sw1_lead.bin in the folder; host/dw4ce_swlead.cpp reads it. build_sw1_guards.py makes the same bodies with the weapon as a part of them, and its routines are used here. (The 19 themselves need
nothing: as a player's character each has a body without a weapon, build_sw1.py.)
The file is made of the games' data: never give it away.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_sw1_guards as g  # noqa: E402
from build_sw1_guards import SECTOR, s, tools, word  # noqa: E402

MAGIC, VERSION = 0x4C315753, 1  # "SW1L"
FIRST_FILE, FIRST_BODY = 0x7F00, 160
# Captain, High Mistress, Master Monk, Spy Leader, the three officers, the three generals, Ieyasu, Nagamasa, Kennyo; kLooks of dw4ce_swlead.cpp says who of swguards::Man has which
LOOKS = [0x32, 0x33, 0x3A, 0x36, 0x2C, 0x2D, 0x2E, 0x29, 0x2A, 0x2B, 0x26, 0x27, 0x28]


def bare(body, sheet):
    """Body and picture as they are. Whoever wears the emblem of a clan counts 512 lines where his picture has 256: below it that of the emblem comes there. Here nobody has one (as in g.joined)."""
    p, d = g.Sheet(sheet), bytearray(body)
    mesh = word(d, 8)
    strips = [[k for k, _ in strip] for strip in tools.packets(d[mesh:])]
    v = lambda k: struct.unpack_from('<f', d, mesh + k + 4)[0]
    if p.w == 128 and p.h == 256 and max(v(k) for strip in strips for k in strip) < 0.65:
        for strip in strips:
            flat = any(v(k) * 512 > p.h for k in strip)
            for k in strip:
                struct.pack_into('<f', d, mesh + k + 4, min(v(k) * 512, p.h) / 256)
                if flat:
                    struct.pack_into('<I', d, mesh + k + 8, 0x8000)  # not drawn
    return bytes(d), p


def main():
    files, bodies = [], b''

    def add(data):
        files.append(data)
        return FIRST_FILE + len(files) - 1
    for look in LOOKS:
        r = struct.unpack('<8H', s.mem(0x32A2A0 + 16 * look, 16))
        model, sheet = bare(g.body(s.gets(r[0])), s.gets(r[2]))
        m, a, b = add(model), add(sheet.bytes()), add(sheet.half().bytes())
        stands = add(s.gets(r[5])) if r[5] != 5269 else g.NOTHING
        loose = struct.unpack_from('<2H', model, 0x10)[1] > 46
        bodies += struct.pack('<26H', *[m, g.NOTHING] * 3, *[a, b, g.NOTHING] * 6, stands, loose) + (g.swings(look) if loose else bytes(144))
        print('samurai leaders: body %02X alone: %d x %d' % (look, sheet.w, sheet.h), flush=True)
    head = struct.pack('<6I', MAGIC, VERSION, FIRST_FILE, len(files), FIRST_BODY, len(LOOKS)) + bodies
    at = first = -(-(len(head) + 8 * len(files)) // SECTOR)
    places = b''
    for f in files:
        places += struct.pack('<2I', at, len(f))
        at += -(-len(f) // SECTOR)
    with open(os.path.join(sys.argv[5], 'sw1_lead.bin'), 'wb') as out:
        out.write((head + places).ljust(first * SECTOR, b'\0') + b''.join(f + bytes(-len(f) % SECTOR) for f in files))
    print('samurai leaders: %d files, %.1f MB' % (len(files), at * SECTOR / 1e6), flush=True)


if __name__ == '__main__':
    main()
