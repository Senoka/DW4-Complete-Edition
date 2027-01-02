#!/usr/bin/env python3
"""The raised limits for Empires' program (SLUS_209.38), the counterpart of build_mods.py.

  python build_emp.py <SLUS_209.38> <game folder> <dw4ce_empires_limits.cpp>

Empires' program itself stays as it is on the disc. All changes are made when it is translated:
  edits.txt     numbers that may be larger (numbers_emp.txt), and instructions that add a variable to their own number (eerecomp: plus).
                The variables start at VARS in the order of "enum Var" in host/dw4ce_empires.cpp, which sets them. While a variable is 0,
                as it is before anybody writes to it, the instruction is the original one.
  switches.txt  instructions that are another one while a flag in the same block is 1.
Everything that needs new code is a hook in host/dw4ce_empires.cpp.

Every address was found by comparing the two programs, and each is checked here against the instruction it must be."""
import os
import re
import struct
import sys

VARS = 0x7C00          # as in build_mods.py: memory neither the game nor the runtime's kernel uses
FLAGS = VARS + 0x1C0   # 16 bits each

# (variable, the number in the original, addresses)
PLUS = [
    # drawn models: 28 for soldiers, 10 officers, 6 horses, 6 others; every limit moves by the number of soldiers more
    ('Models', 0x1C, '195DB0 19657C 1CAAB8 1CAAF8 1CABC0 1CBA9C 1CBAA4 1CC1D8 1CCDF8 1CCDFC 1CD870 1CD964 1D40C0 1DA050 1DBB5C 1DC204 1DE5F4'),
    ('Models', 0x26, '1CBAAC 1CBAB4 1CC1E4 1CCE04 1CCE08 1CD880 1DC210 1DC22C'),
    ('Models', 0x2C, '1CBABC 1CBAC0 1CC1EC 1CCE10 1CCE14 1CD888 1DC240 1DC25C'),
    ('Models', 0x32, '1B811C 1B8134 1CB37C 1CB4CC 1CB60C 1CC044 1CC0AC 1CC23C 1CCE18 1CD98C 1D1D18 1D269C 1D2764 1DBA18 1DBCC8 1DBDEC'),
    ('Models', 0x31, '1CAAA8 1D54E8 1D5680'),
    ('FreedModels', 0x31, '1CD748'),
    ('FreedRecord', 0xC40, '1CD74C'),
    ('LastRecord', 0xC40, '1D5690'),
    ('LastSlot', 0xB1A0, '1CAA7C'),
    ('NoModel', 0x64, '''194D78 195B3C 1B85DC 1B8EB0 1C2F5C 1C2FCC 1C30FC 1C316C 1C32A4 1C4AC0 1C5F48 1CACB4 1CAE20 1CAF40 1CB2B0 1CB400 1CB548 1CB710 1CB9A8
        1CBF78 1CC6FC 1CCE28 1CCE74 1CDB70 1CE08C 1CEA1C 1CF71C 1CF78C 1CF88C 1D0490 1D2744 1D69E4 1D9ECC 1DA360 1DA4E8 1DA60C 1DA68C 1DA810 1DA97C
        1DAAEC 1DAC5C 1DADA4 1DAF00 1DB4DC 1DB61C 1DB800 1DCD88 250D38 251150 251274 2513C8 25142C 251490 251668 2516E8 251768 25192C 251A44 2F473C'''),
    # people: 128, and 40 horses after them
    ('People', 0x80, '16946C 169F80 1C4194 1D0D60 1D0FAC'),
    ('People', 0xA8, '1C6044 1C6068 20A164'),
    ('TableAt', 0x360, '1C6048 20A168'),
    ('MembersAt', -0x7E10, '169FA0'),
    ('NodesAt', 0x7590, '169024 1693F4'),
    # who is near enough to be drawn, one list for each view
    ('List', 0x40, '1CBD90 1CBE90 1CCC4C'),
    ('ListCount', 0x200, '1CB38C 1CB4DC 1CBD70 1CBE74 1CC660 1CC6A8 1CC818 1CC88C 1CCC48 1CCD30 1CCD38'),
    ('ListCount', 0x204, '1CB39C 1CB4EC 1CBDDC 1CBEDC'),
    ('ListShift', 7, '1CC5E4 1CCC30'),
    ('ListAt', 0x2640, '1CB2A8 1CB3F8 1CBD68 1CBE6C 1CC5CC 1CCC3C'),
    # arrays with one place for each model on the stack of the routine that draws them
    ('FrameDown', -0x1F0, '1DBB90'),
    ('FrameUp', 0x1F0, '1DBFBC'),
    ('FrameFlags', 0xE0, '1DBD68 1DBDBC'),
    ('FrameModels', 0x120, '1DBBF0 1DBCFC'),
    # the drawing commands of the bars over people's heads: two buffers for each of 28 soldiers, for each view
    ('BarsAt', -0x5280, '1959B8 1962C4 1963DC'),
    ('BarsView', 0x7390, '1959AC 19629C 19658C'),
    ('BarsFlag', 0x7380, '195AC4 195CC0 195DC4 195DE4 196310 196324 196404 1965C4'),
    ('BarsSecond', 0x3480, '195D88 196480'),
    # memory handed out at the start of a battle, and what the lights on the map take of it
    ('PoolAt', -0x5810, '16E7F4'),
    ('Lights', 0x80, '16A9E8'),
    # room for people in the battle: two players one side, one player, both sides with two, with one
    ('RoomSideTwo', 0x40, '15F3A8'),
    ('RoomSide', 0x60, '15F3B0'),
    ('RoomTwo', 0x50, '15F404'),
    ('Room', 0x80, '15F40C'),
    # the places of a squad's people: who stands where, and the two sets of places
    ('RanksA', 0x7FB0, '167944'),
    ('RanksB', 0x7F80, '167990 1679F4'),
    ('Places', -0x6A90, '204768'),
    ('PlacesMarching', -0x6A00, '2046F8'),
    # squads that wait behind a full front line
    ('LineSquads', 8, '15DFD0 15DFEC 179904 179914'),
    ('LineSquads', 7, '15EFEC'),
    ('LinePeople', 0x1C, '15E018 17993C'),
    ('LinePeople', 0x25, '15E044 17995C'),
    # the two buffers for drawing commands
    ('BufferA', 0x2800, '12EA08'),
    ('BufferB', 0x3000, '12EA34'),
    # where the tables of moves (0x3800E0) and of bodies (0x37D560) lie: in our memory when the characters of Samurai Warriors are there
    ('StylesAt', 0xe0, '1C6F64 1C7474 1C8054 1C86F4 1FD3A0 21E524 21F8C0 21FA08 21FA78 21FBE8 237440 237D58 3146D0 31493C 314CF8 314FEC 315EE0'),
    ('StylesAt', 0xe1, '1C1CE0 1C1D20 1C2CA4 1C3E24 1C4C58 1CC420 1CCF8C 1CF634'),
    ('StylesAt', 0xe3, '1CD10C 237540'),
    ('StylesAt', 0xe6, '1C322C'),
    ('StylesAt', 0xe7, '1DF4A8'),
    ('StylesAt', 0xf2, '1C8C2C'),
    ('BodiesAt', -0x2aa0, '1C9220 1C99A4 21E16C 21FB20 314574 3148DC 314E64 315120'),
    ('BodiesAt', -0x2a9e, '1C9AD8'),
    ('BodiesAt', -0x2a94, '1C9B94 314544 314E34'),
    ('BodiesAt', -0x2a92, '1C9A18'),
    ('BodiesAt', -0x2a70, '1C9A84 1C9B78 314E80'),
    # the end of every loop over the 280 officers of a campaign; 33C014 divides by it
    ('Officers', 0x118, '''13E028 2DA60C 2DA8AC 2DB07C 2DBF54 2DC054 2DC15C 2DC26C 2DE114 2DE1A4 2E3554 2EA924 2EAEF0 2EDB2C 2EDC1C 2F76F4 2F7CA4 32684C 3268B4 328B54
        328FEC 34A394 34FC44 34FE6C 3504BC 3504EC 3505BC 350664 35076C 357DBC 359C84 359CB4 35A944 35A994 35A9F4 35AA34 35AED4 35AF4C 34FEF0 34FF70
        34FFE8 350068 3502E4 3503B4 350E78 33C014'''),
    ('Officers', 0x119, '33E208 33E23C'),
]

# (address, the original instruction, the other one, flag)
SWITCH = [
    (0x159584, 0x3C02454D, 0x3C0246FF, 'Large'),    # lui v0: the most health a squad may have together, 3,290, too little for twenty
    (0x159588, 0x3442A000, 0x3442FE00, 'Large'),    # ori v0
    (0x15E06C, 0x0202102A, 0x24020001, 'Crowded'),  # slt v0, s0, v0 -> 1
    (0x15E094, 0x0050082A, 0x0000082D, 'Crowded'),  # slt at, v0, s0 -> 0
    (0x17996C, 0x0050082A, 0x24010001, 'Crowded'),  # slt at, v0, s0 -> 1
    (0x17997C, 0x0202102A, 0x0000102D, 'Crowded'),  # slt v0, s0, v0 -> 0
    (0x15EFDC, 0x0202082A, 0x24010001, 'Crowded'),  # slt at, s0, v0 -> 1
    # Fictional Mode draws an officer by a random number below 280, a ruler from the 234 behind the characters
    (0x2ED238, 0x3C02438C, 0x3C024396, 'Samurai'),  # lui v0: 280.0 -> 300.0
    (0x2EDA64, 0x3C02438C, 0x3C024396, 'Samurai'),
    (0x2EDDE4, 0x3C02438C, 0x3C024396, 'Samurai'),
    (0x2EE314, 0x3C02436A, 0x3C02437E, 'Samurai'),  # 234.0 -> 254.0
]


def main():
    elf, game, host = sys.argv[1:4]
    data = open(elf, 'rb').read()
    phoff, = struct.unpack_from('<I', data, 28)
    count, = struct.unpack_from('<H', data, 44)
    loads = [struct.unpack_from('<6I', data, phoff + 32 * i) for i in range(count)]

    def word(address):
        for kind, offset, vaddr, _, filesz, _ in loads:
            if kind == 1 and vaddr <= address < vaddr + filesz:
                return struct.unpack_from('<I', data, offset + address - vaddr)[0]
        raise SystemExit('%08X is not in the program' % address)

    source = open(host, encoding='utf-8').read()

    def names(enum):
        body = re.search(r'^enum %s\b[^{\n]*\{([^}]*)\}' % enum, source, re.M).group(1)
        return [n.strip() for n in re.sub(r'//[^\n]*', '', body).split(',') if n.strip()]
    variables = {n: VARS + 4 * i for i, n in enumerate(names('Var'))}
    flags = {n: FLAGS + 2 * i for i, n in enumerate(names('Flag'))}
    if len(variables) * 4 > FLAGS - VARS:
        raise SystemExit('too many variables')

    edits = {}
    for name, own, addresses in PLUS:
        for text in addresses.split():
            address = int(text, 16)
            w = word(address)
            op, value = w >> 26, w & 0xFFFF
            if op == 0:  # sll
                value = w >> 6 & 31
                if w & 63:
                    raise SystemExit('%08X is %08X: no shift' % (address, w))
            if value != own & 0xFFFF:
                raise SystemExit('%08X is %08X, not an instruction with %X' % (address, w, own))
            if address in edits:
                raise SystemExit('%08X is changed twice' % address)
            edits[address] = 'plus %08X' % variables[name]
    wide = [int(a, 16) for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'numbers_emp.txt')) if not line.startswith('#') for a in line.split()]
    for address in wide:
        w = word(address)
        if w >> 26 not in (0x20, 0x24, 0x28) and not (w >> 26 == 0x0C and w & 0xFFFF == 0xFF):
            raise SystemExit('%08X is %08X, no instruction for a byte' % (address, w))
        if address in edits:
            raise SystemExit('%08X is changed twice' % address)
        edits[address] = 'wide'
    with open(os.path.join(game, 'edits.txt'), 'w', newline='\n') as out:
        for address, what in sorted(edits.items()):
            out.write('%08X %s\n' % (address, what))
    with open(os.path.join(game, 'switches.txt'), 'w', newline='\n') as out:
        for address, was, now, flag in SWITCH:
            if word(address) != was:
                raise SystemExit('%08X is %08X, not %08X' % (address, word(address), was))
            out.write('%08X %08X %08X 1\n' % (address, now, flags[flag]))
    unused = set(variables) - {n for n, _, _ in PLUS}
    if unused:
        raise SystemExit('variables nobody reads: ' + ' '.join(sorted(unused)))
    print('%d wide instructions, %d with a variable, %d switched' % (len(wide), len(edits) - len(wide), len(SWITCH)))


if __name__ == '__main__':
    main()
