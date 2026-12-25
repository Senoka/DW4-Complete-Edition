#!/usr/bin/env python3
"""Makes the Complete Edition's program: Xtreme Legends' own program with the raised limits built in, every one of them at the
original value until the Graphics page of the game's Option menu changes it.

  python build_mods.py <SLUS_208.12> <game folder>

limits.txt holds what is changed (view distance, soldiers on screen, soldier range, squad size, battle lines). It began as patches for
PCSX2, where each level is a patch of its own and needs a restart. Here:
  - what only makes room (bigger tables, relocated buffers, wider numbers) is always in;
  - a number that is the level itself is read from the settings block at VARS, which host/dw4ce.cpp fills in;
  - other changed instructions are switched while a flag in the settings block is 1 (eerecomp --toggles);
  - places where a patch jumps to new code stay as they were: hooks in host/dw4ce.cpp go to the new code when the option is on.
So with everything at the original value the game runs its original instructions.

Writes core.elf (what port.sh translates and the host boots), switches.txt and adds the new code's entry points to entries.txt."""
import os
import struct
import sys

VARS = 0x7C00  # below 0x8000, so one instruction (lw rt, VARS+n($zero)) reads it; the game and the runtime's kernel do not use it
DRAW_A, DRAW_B, DRAW_C = VARS, VARS + 4, VARS + 8
ROOM = VARS + 0x0C             # four words: 2 players own side, 1 player, 2 players all, 1 player all
SQUAD_SIZE = VARS + 0x1C
KEEP2, SPAWN2 = VARS + 0x20, VARS + 0x24  # 2 players: keep and spawn radius squared (floats)
FLAG_SIZE, FLAG_LINES, FLAG_HEADS = VARS + 0x40, VARS + 0x42, VARS + 0x44
# The sizes of the tables of characters and drawn models, chosen when a battle starts (choose_tables in host/dw4ce.cpp must match).
SIZES = VARS + 0x60
(TABLES, DRAWN, DRAWN_A, DRAWN_B, MODELS, LAST_MODEL, PEOPLE, CHARACTERS, LIST, LIST_COUNT, LIST_SIZE, LIST_SHIFT, LIGHTS, FRAME_DOWN, FRAME_UP,
 FRAME_1, FRAME_2, TABLE_AT, MEMBERS_AT, NODES_AT, SLOTS, SLOTS_END, BARS, BARS_2, LAST_MODEL_AT, DRAWN_B_AT) = (SIZES + 4 * i for i in range(26))
MENU = 0x05300000  # the block of build_menu.py
POOL = 0x04000000  # the battle's own memory (below), 1 MB before anything else uses these addresses

RT = {'at': 1, 'v0': 2, 'v1': 3, 'a0': 4, 'a1': 5, 's0': 16}


def lw(reg, address):
    assert address < 0x8000
    return 0x8C000000 | RT[reg] << 16 | address


def read_limits(program):
    """limits.txt: sections of addresses and words; "from" takes the words from the game's own program."""
    sections, current = {}, None
    for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'limits.txt'), encoding='utf-8'):
        part = line.split('#', 1)[0].split()
        if not part:
            continue
        if part[0][0] == '[':
            current = sections.setdefault(part[0][1:-1], {})
            continue
        address = int(part[0], 16)
        words = [program.word(int(part[2], 16) + 4 * i) for i in range(int(part[3], 16))] if part[1] == 'from' else [int(w, 16) for w in part[1:]]
        current.update((address + 4 * i, word) for i, word in enumerate(words))
    return sections


class Program:
    def __init__(self, data):
        self.data = bytearray(data)
        self.phoff, = struct.unpack_from('<I', data, 28)
        self.phentsize, self.phnum = struct.unpack_from('<HH', data, 42)
        self.loads = []
        for i in range(self.phnum):
            kind, offset, vaddr, _, filesz, memsz = struct.unpack_from('<6I', data, self.phoff + i * self.phentsize)
            if kind == 1:
                self.loads.append((vaddr, offset, filesz, memsz))
        self.new = {}

    def at(self, address):
        for vaddr, offset, filesz, memsz in self.loads:
            if vaddr <= address and address + 4 <= vaddr + filesz:
                return offset + address - vaddr
            if vaddr <= address < vaddr + memsz:
                raise SystemExit('%08X is in zero-filled memory of the program' % address)
        return None

    def word(self, address):
        at = self.at(address)
        return self.new.get(address, 0) if at is None else struct.unpack_from('<I', self.data, at)[0]

    def put(self, address, word):
        at = self.at(address)
        if at is None:
            self.new[address] = word
        else:
            struct.pack_into('<I', self.data, at, word)

    def finish(self):
        """New code and data outside the program become segments of their own."""
        blocks = []
        for address in sorted(self.new):
            if blocks and address <= blocks[-1][0] + len(blocks[-1][1]) + 64:
                start, data = blocks[-1]
                data.extend(bytes(address - start - len(data)))
                data.extend(struct.pack('<I', self.new[address]))
            else:
                blocks.append((address, bytearray(struct.pack('<I', self.new[address]))))
        table = bytearray(self.data[self.phoff:self.phoff + self.phentsize * self.phnum])
        for address, data in blocks:
            data.extend(bytes(16 + -len(data) % 16))
            self.data.extend(bytes(-len(self.data) % 16))
            table += struct.pack('<8I', 1, len(self.data), address, address, len(data), len(data), 6 if address == MENU else 7, 16) + bytes(self.phentsize - 32)
            self.data.extend(data)
        self.data.extend(bytes(-len(self.data) % 4))
        struct.pack_into('<I', self.data, 28, len(self.data))
        struct.pack_into('<H', self.data, 44, self.phnum + len(blocks))
        self.data.extend(table)
        return blocks


def main():
    elf_path, game = sys.argv[1:3]
    program = Program(open(elf_path, 'rb').read())
    sections = read_limits(program)
    switches, used = {}, {}

    def section(name):
        if not sections.get(name):
            raise SystemExit('limits.txt has no section [%s]' % name)
        used[name] = len(sections[name])
        return dict(sections[name])

    def switch(address, word, flag):
        if address in switches and switches[address] != (word, flag):
            raise SystemExit('%08X is switched twice' % address)
        if program.word(address) != word:
            switches[address] = (word, flag)

    # Soldiers on screen: room for 192 drawn and 208 in the battle is always there; how many are used comes from the settings.
    # 0019AAD8/0019AAF4 (health bars over allies) came along with the first version of that patch and have nothing to do with it.
    p = section('onscreen')
    for address in (0x19AAD8, 0x19AAF4):
        p.pop(address, None)
    p[0x1CD7CC] = lw('v0', DRAW_A)
    p[0x1CDF90] = lw('v1', DRAW_B)
    p[0x1CDFB0] = lw('v1', DRAW_C)
    p[0x160E68] = lw('s0', ROOM)
    p[0x160E70] = lw('v0', ROOM + 4)
    p[0x160EC0] = lw('a0', ROOM + 8)
    p[0x160EC8] = lw('v1', ROOM + 12)
    for address, word in p.items():
        program.put(address, word)

    # More than 192 drawn and 208 in the battle: every number of that patch that stands for a size becomes a variable, and the numbers of
    # characters, one byte in the game, may be larger (numbers.txt; eerecomp --edits).
    edits = {}
    kinds = {0xC0: DRAWN, 0xCA: DRAWN_A, 0xD0: DRAWN_B, 0xD6: MODELS, 0xD5: LAST_MODEL}
    special = {0x16BB38: PEOPLE, 0x1C6928: PEOPLE, 0x1D2E14: PEOPLE, 0x1D2F3C: PEOPLE, 0x1C8384: CHARACTERS, 0x1C83B0: CHARACTERS, 0x20D374: CHARACTERS,
               0x1CD768: LIST, 0x1CD8B8: LIST, 0x1CE71C: LIST, 0x1CE054: LIST_SHIFT, 0x1CE700: LIST_SHIFT, 0x16CECC: LIGHTS,
               0x1DD8E0: FRAME_DOWN, 0x1DDD0C: FRAME_UP, 0x1DDAF8: FRAME_1, 0x1DDB78: FRAME_1, 0x1DD940: FRAME_2, 0x1DDA84: FRAME_2,
               0x1C8388: TABLE_AT, 0x20D378: TABLE_AT, 0x16C3C8: MEMBERS_AT, 0x16B6D4: NODES_AT, 0x16BA94: NODES_AT,
               0x1CF120: LAST_MODEL_AT, 0x1D75B0: LAST_MODEL_AT, 0x1DBE08: DRAWN_B_AT}
    for address, word in p.items():
        op, value = word >> 26, word & 0xFFFF
        if address >= 0x2000000:
            continue
        if address in special:
            edits[address] = special.pop(address)
        elif op in (0x09, 0x0A) and value in kinds and (op == 0x0A or word >> 21 & 31 in (0, 2)):  # addiu, slti
            edits[address] = kinds[value]
        elif op in (0x23, 0x2B) and value == 0x800:  # lw, sw
            edits[address] = LIST_COUNT
        elif op == 0x09 and value == 0x804:
            edits[address] = LIST_SIZE
        elif op == 0x0A or (op == 0x09 and word >> 21 & 31 == 0):
            raise SystemExit('%08X %08X: a size of the 192 patch without a variable' % (address, word))
    # an address of a record is a size too: only the start of a table may stay a number
    for address, word in p.items():
        if address < 0x2000000 and address not in edits and word >> 26 == 0x09 and word >> 21 & 31 and word & 0xFFFF not in (0x7000, 0x9DC0, 0x9DD0, 0x9DF0):
            raise SystemExit('%08X %08X: an address of the 192 patch without a variable' % (address, word))
    if special:
        raise SystemExit('not in the 192 patch: ' + ' '.join('%X' % a for a in special))
    code = {0x7690000: (0x3C050003, 'a1', SLOTS), 0x7690010: (0x3C010003, 'at', SLOTS_END), 0x76901A4: (0x3C050003, 'a1', BARS),
            0x76901C4: (0x3C030001, 'v1', BARS_2), 0x7690230: (0x3C030001, 'v1', BARS_2)}
    for address, (was, reg, var) in code.items():
        assert program.word(address) == was and program.word(address + 4) >> 26 == 0x0D  # lui, ori
        program.put(address, lw(reg, var))
        program.put(address + 4, 0)
    wide = [int(a, 16) for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'numbers.txt')) if not line.startswith('#') for a in line.split()]

    # The memory a battle hands out piece by piece at its start (001712E0) begins at 004A1980 and has no check of its end, 004D7150, where
    # the sound driver's connection to the IOP lies. That patch makes the queue of the soldiers' lights (0016CEC8) longer, 20 KB with one
    # player and 36 KB with two, because it is made twice then: a duel in Versus Mode ran 24 KB over the end, the music stopped and the
    # duel never ended, as the game waits for the winner's music. So all of it starts where there is room.
    assert program.word(0x171310) == 0x3C03004A and program.word(0x171314) == 0x24631980
    program.put(0x171310, 0x3C030000 | POOL >> 16)
    program.put(0x171314, 0x24630000)

    # View distance of the level. Always: the visible-cell list and the two drawing buffers in their roomier places.
    p = section('level')
    hooked = {0x1598F0, 0x1598F4, 0x18DEC8, 0x139244, 0x12C95C, 0x12CAA4}
    for address, word in p.items():
        if address in hooked:
            continue
        if address == 0xFA7F0:
            word = 0x3F800000
        program.put(address, word)

    # View distance of soldiers
    p = section('soldier')
    for address, word in p.items():
        if address in (0x1CC9F4, 0x1CCB5C):
            continue
        if address == 0xFA8F0:
            word = 0x3F800000
        program.put(address, word)

    # How far from the player squads are made and kept
    p = section('range')
    hooked = {0x219214, 0x219218, 0x2192F4, 0x2192F8, 0x160E84, 0x160E88, 0x160ED4, 0x160ED8, 0x16A470}
    pairs = {0x2191A0: KEEP2, 0x2191DC: KEEP2, 0x219280: SPAWN2, 0x2192BC: SPAWN2}
    for address, word in p.items():
        if address in hooked or address in pairs or address - 4 in pairs:
            continue
        program.put(address, word)
    for address, var in pairs.items():
        program.put(address, lw('v0', var))
        program.put(address + 4, 0)

    # People in a squad. The patches for 10 and for 20 people differed in one number only (6001040), so one page of code serves every size.
    p = section('squad')
    for address, word in p.items():
        if address in (0x143158, 0x14315C, 0x16AB84):
            continue
        if address == 0x6001040:
            word = lw('v0', SQUAD_SIZE)
        if address >= 0x2000000:
            program.put(address, word)
        else:
            switch(address, word, FLAG_HEADS if address in (0x15FC74, 0x15FCA4, 0x17CFF0, 0x17D018) else FLAG_SIZE)

    # Squads that wait behind a full front line
    for address, word in section('lines').items():
        switch(address, word, FLAG_HEADS if address in (0x15FC74, 0x15FCA4, 0x17CFF0, 0x17D018) else FLAG_LINES)

    # The kinds of moves and of bodies a battle has loaded: lists with room for every one the game has
    for address, word in section('kinds').items():
        program.put(address, word)

    # The lettering of the Graphics page (build_menu.py), next to the code of the page in host/dw4ce_menu.cpp
    menu = os.path.join(game, 'menu.bin')
    if os.path.exists(menu):
        data = open(menu, 'rb').read()
        for i in range(0, len(data) // 4 * 4, 4):
            program.put(MENU + i, struct.unpack_from('<I', data, i)[0])

    blocks = program.finish()
    with open(os.path.join(game, 'core.elf'), 'wb') as out:
        out.write(program.data)
    with open(os.path.join(game, 'switches.txt'), 'w', newline='\n') as out:
        for address, (word, flag) in sorted(switches.items()):
            out.write('%08X %08X %08X 1\n' % (address, word, flag))

    with open(os.path.join(game, 'edits.txt'), 'w', newline='\n') as out:
        for address in wide:
            out.write('%08X wide\n' % address)
        for address, var in sorted(edits.items()):
            out.write('%08X var %08X\n' % (address, var))

    entries_path = os.path.join(game, 'entries.txt')
    known = open(entries_path).read().split() if os.path.exists(entries_path) else []
    wanted = [0xFA000, 0xFA12C, 0xFA2D8, 0xFA348, 0xFA800, 0x76D1094, 0x76D10E0, 0x76D111C, 0x76D114C, 0x76D117C, 0x6001000, 0x6001050,
              0x160E8C, 0x160EDC]
    have = {int(e, 16) for e in known if ":" not in e}
    with open(entries_path, 'a', newline='\n') as out:
        for address in wanted:
            if address not in have:
                out.write('%x\n' % address)
    for name, count in used.items():
        print('%5d words  %s' % (count, name))
    print('%d wide instructions, %d sizes made variable' % (len(wide), len(edits)))
    print('%d switched instructions, %d new segments: %s' % (len(switches), len(blocks), ' '.join('%X-%X' % (a, a + len(d)) for a, d in blocks)))


if __name__ == '__main__':
    main()
