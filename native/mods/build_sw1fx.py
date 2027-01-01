"""How the attacks of the characters of Samurai Warriors look: what host/dw4ce_swfx.cpp needs of the player's own disc, and their program for the translator.

Usage: python -I build_sw1fx.py <Samurai Warriors: Xtreme Legends> <Dynasty Warriors 4: Xtreme Legends> <its LINKDATA.IDX> <its program> <folder> <folder for the translator>
  <folder>/sw1_fx.bin                  "SWFX", version, how many parts, 0; for each {first sector, bytes, its number, 0}; each at a sector of 2048
      0 its program from 100000 on   1 the numbers of what each of the 19 throws, 32 a man (FF: none)   the others are pictures, by the number of their file
  <translator>/program.elf, entries.txt  only the routines the effects need, the rest of its code is empty

ANSWERS are routines that ask for something outside the effects: files, memory, the ground, a sound, the weather. In this copy they are a break and a return, and the engine
answers. The files are made of the game's data: never give them away."""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_sw1 as sw1  # noqa: E402

VERSION, SECTOR, START, CODE_END, DATA = 1, 2048, 0x100000, 0x2F0000, 0x25D180
ROOTS = (0x1D86B0, 0x1D8630, 0x2023E0, 0x1D8090, 0x1D7F90, 0x13FED0, 0x277750, 0x1D67A0, 0x1D5CE0, 0x2776B0, 0x1DF240,
         0x263130, 0x262FA0, 0x262E50)  # the last three: a Musou begins, its sign, the true one ends
ANSWERS = (0x140A90, 0x140A20, 0x140AC0, 0x1409C0, 0x13F6B0, 0x144780, 0x161490, 0x1777D0, 0x2663C0, 0x263F60, 0x265470, 0x265320, 0x2643C0, 0x2668B0)
PICTURES = [*range(0x1199, 0x11A1), 0x11A3, 0x11A4, 0x11A5, *range(0x11A6, 0x11D8)]


def program():
    return bytearray(sw1.mem(START, DATA))


def needed(code):
    """The routines that are reached from ROOTS: by a call, a jump or an address the code makes. Address -> size."""
    words = struct.unpack_from('<%dI' % ((CODE_END - START) // 4), code)
    word = lambda a: words[(a - START) >> 2]
    begins = {(v & 0x3FFFFFF) << 2 for v in words if v >> 26 == 3}  # what is called anywhere
    for i in range(2, len(words)):  # and whatever makes room on the stack behind the end of another
        if words[i] >> 16 == 0x27BD and words[i] & 0x8000:
            k = i - 1
            while k > 1 and words[k] == 0:
                k -= 1
            if words[k - 1] == 0x03E00008 or words[k] == 0x03E00008:
                begins.add(START + 4 * i)
    signed = lambda v: v - 0x10000 if v & 0x8000 else v

    def size(at):
        far = i = at
        while i < CODE_END - 16:
            v, op = word(i), word(i) >> 26
            if op in (1, 4, 5, 6, 7, 20, 21, 22, 23) or op in (16, 17, 18) and v >> 21 & 31 == 8:
                far = max(far, i + 4 + signed(v & 0xFFFF) * 4)
            if v == 0x03E00008 and i >= far:
                return i + 8 - at
            i += 4
        return 0

    found, todo = {}, list(ROOTS)
    while todo:
        at = todo.pop()
        if at in found or not START <= at < CODE_END:
            continue
        found[at] = 0 if at in ANSWERS else size(at)
        for i in range(at, at + found[at], 4):
            v, op = word(i), word(i) >> 26
            if op in (2, 3):
                to = (v & 0x3FFFFFF) << 2
                if op == 3 or not at <= to < at + found[at]:
                    todo.append(to)
            elif op == 15:
                for k in range(1, 12):
                    x = word(i + 4 * k)
                    if x >> 26 in (9, 13, 25) and x >> 21 & 31 == v >> 16 & 31:
                        to = ((v & 0xFFFF) << 16) + (x & 0xFFFF if x >> 26 == 13 else signed(x & 0xFFFF)) & 0xFFFFFFFF
                        if to in begins:
                            todo.append(to)
                        break
    return found


def for_translator(code, folder):
    found = needed(code)
    keep = bytearray(CODE_END - START)
    for at, size in found.items():
        keep[at - START:at - START + size] = b'\1' * size
    small = bytearray(b if k else 0 for b, k in zip(code[:len(keep)], keep)) + code[len(keep):]
    for at in ANSWERS:
        struct.pack_into('<3I', small, at - START, 0x0000000D, 0x03E00008, 0)
    head = struct.pack('<16sHHIIIIIHHHHHH', b'\x7fELF\1\1\1', 2, 8, 1, ROOTS[0], 0x34, 0, 0x20924001, 0x34, 0x20, 1, 0, 0, 0)
    head += struct.pack('<8I', 1, 0x1000, START, START, len(small), 0x5BB000, 7, 0x1000)
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, 'program.elf'), 'wb') as f:
        f.write(head.ljust(0x1000, b'\0') + small)
    with open(os.path.join(folder, 'entries.txt'), 'w', newline='\n') as f:
        f.write(''.join('%08X\n' % a for a in sorted(found)))
    return len(found)


def main():
    code = program()
    thrown = b''.join(bytes(sw1.Moves(who).used).ljust(sw1.MOST_THROWN, b'\xff') for who in range(19))
    pieces = [(0, bytes(code)), (1, thrown)] + [(n, sw1.gets(n)) for n in PICTURES]
    head, sector, out = struct.pack('<4s3I', b'SWFX', VERSION, len(pieces), 0), 1, []
    for number, data in pieces:
        head += struct.pack('<4I', sector, len(data), number, 0)
        out.append(data + bytes(-len(data) % SECTOR))
        sector += len(out[-1]) // SECTOR
    with open(os.path.join(sys.argv[5], 'sw1_fx.bin'), 'wb') as f:
        f.write(head.ljust(SECTOR, b'\0') + b''.join(out))
    print('samurai warriors: its effects, %d routines, %d KB' % (for_translator(code, sys.argv[6]), sector * SECTOR // 1024))


if __name__ == '__main__':
    main()
