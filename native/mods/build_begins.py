"""build_begins.py <Xtreme Legends' program> <characters.txt> <host/dw4ce_begins.inc>: what somebody made in OFFICER EDIT begins with, by his moves (host/dw4ce_edited.cpp).

Xtreme Legends' own editor knows no types. It has a table by the weapon (0x355430 what he begins with, 0x3554F0 his record), once for the man and once for the
woman, and every one of the 42 characters has such values of his own (0x332B70 in the program, the speeds in his officer record). So moves of
a character bring what that character begins with; Great Sword and Rapier what the editor gives. It offers the Great Sword to the man and the Rapier to the woman
only. For the other two the difference between man and woman is taken, which is the same with every weapon: 20 life, 4 attack, -2 defence.
characters.txt has a line for each of the 42, from the game's memory. Only numbers go into the output: life, Musou, attack, defence, items he can carry, running, guarding, jumping (the speeds in tenths)."""
import struct
import sys

BEGINS, RECORDS, ROW = 0x355430, 0x3554F0, 24


def segments(path):
    d = open(path, 'rb').read()
    at, n = struct.unpack_from('<I', d, 28)[0], struct.unpack_from('<H', d, 44)[0]
    heads = [struct.unpack_from('<8I', d, at + 32 * i) for i in range(n)]
    return [(h[2], d[h[1]:h[1] + h[4]]) for h in heads]


def main(program, characters, out):
    parts = segments(program)

    def read(a, n):
        for v, b in parts:
            if v <= a < v + len(b):
                return b[a - v:a - v + n]
        raise SystemExit('nothing at %X' % a)

    editor = {}
    for woman in range(2):
        for weapon in range(4):
            b, r = (read(t + woman * 96 + weapon * ROW, ROW) for t in (BEGINS, RECORDS))
            assert b[5] == r[0x15] and tuple(b[3:5]) == tuple(r[8:10]) and r[0x0A:0x0E] == b'\x4b' * 4 and r[4] == 42 + woman
            editor[woman, r[6]] = (*b[1:5], b[6], *r[14:17])
    apart = {tuple(m - w for m, w in zip(editor[0, k][:4], editor[1, k][:4])) for k in (47, 51, 53)}
    assert apart == {(20, 0, 4, -2)}, apart
    (life, musou, attack, defence), = apart
    m, w = editor[0, 42], editor[1, 43]
    editor[1, 42] = (m[0] - life, m[1] - musou, m[2] - attack, m[3] - defence, *m[4:])
    editor[0, 43] = (w[0] + life, w[1] + musou, w[2] + attack, w[3] + defence, *w[4:])
    rows = [tuple(map(int, line.split())) for line in open(characters)]
    assert [r[0] for r in rows] == list(range(42))
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// made by mods/build_begins.py from the game\'s tables: life, Musou, attack, defence, items, running, guarding, jumping\n')
        f.write('constexpr Begins kOfCharacters[42] = {\n')
        for i in range(0, 42, 4):
            f.write('    ' + ' '.join('{%s},' % ', '.join(map(str, r[1:])) for r in rows[i:i + 4]) + '\n')
        f.write('};\n// the moves of the editor\'s own weapons, for the man and for the woman\nstruct OfEditor { std::uint8_t moves; Begins begins[2]; };\nconstexpr OfEditor kOfEditor[] = {\n')
        for k in (42, 43, 47, 51, 53):
            f.write('    {%d, {{%s}, {%s}}},\n' % (k, ', '.join(map(str, editor[0, k])), ', '.join(map(str, editor[1, k]))))
        f.write('};\n')


if __name__ == '__main__':
    main(*sys.argv[1:])
