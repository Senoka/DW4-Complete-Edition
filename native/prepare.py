"""Give ps2-native-recomp what its static pass cannot find in DW4 and DW4 Xtreme Legends, before port.sh runs.

  python -I prepare.py <boot ELF> <folder with OVL_*.BIN> <games/<name> folder>

1. Constructor table. CodeWarrior's start-up code (XL 0x25D380) calls every pointer of a table that lies between the code and
   the data. Nothing jumps to those functions directly, so the translator misses them and the exploring run stops at one per
   round: XL has 12, port.sh tries 8 rounds. They are written to entries.txt (existing lines are kept).
2. Overlays. OVL_*.BIN are Metrowerks MWo3 files. The game reads each whole, header included, to its load address, so an image
   is the file placed there: header (0x40, or 0x80 with the padding before the first function), code, data. They are written to
   overlays/<base>_<name>.bin, the form eerecomp --overlays reads. The names are not CRCs, so windows.py never trims them.
"""
import glob
import os
import struct
import sys


def segments(elf):
    phoff, = struct.unpack_from('<I', elf, 28)
    phentsize, phnum = struct.unpack_from('<HH', elf, 42)
    return [struct.unpack_from('<8I', elf, phoff + i * phentsize) for i in range(phnum)]


# The loop of the start-up code that walks the table (XL 0x25D380): load a pointer, call it, step 4 bytes, compare, branch back.
LOOP = (0x8E020000, 0x0040F809, 0x00000000, 0x26100004, 0x0211182B)


def constructors(elf):
    _, off, base, _, size, _, _, _ = next(s for s in segments(elf) if s[0] == 1 and s[4])
    words = struct.unpack_from('<%dI' % (size // 4), elf, off)
    end = base + size
    if not any(words[i:i + 5] == LOOP for i in range(len(words) - 5)):
        sys.exit('the constructor loop is not in this executable: check the table by hand')

    def starts_function(p):
        # a function: aligned, inside the image, a first instruction, and a return within the next 4096 instructions
        if p % 8 or not base <= p < end:
            return False
        i = (p - base) // 4
        return words[i] != 0 and 0x03E00008 in words[i:i + 4096]

    # the longest run of rising pointers to functions that sits just after the end of a function (jr ra, then only zeros)
    best = []
    for i in range(len(words) - 2):
        if words[i - 1] or not starts_function(words[i]):
            continue
        j = i
        while j < len(words) and starts_function(words[j]) and (j == i or words[j] > words[j - 1]):
            j += 1
        k = i - 1
        while k > 0 and words[k] == 0:
            k -= 1
        if j - i > 2 and words[k] == 0x03E00008 and j - i > len(best):
            best = [base + i * 4] + list(words[i:j])
    return best[0] if best else None, best[1:]


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    elf, ovl, game = open(sys.argv[1], 'rb').read(), sys.argv[2], sys.argv[3]
    os.makedirs(os.path.join(game, 'overlays'), exist_ok=True)

    at, found = constructors(elf)
    if not found:
        sys.exit('no constructor table found')
    print('constructor table at 0x%X: %d functions, 0x%X to 0x%X' % (at, len(found), found[0], found[-1]))
    path = os.path.join(game, 'entries.txt')
    have = open(path).read().split() if os.path.exists(path) else []
    new = [t for t in ('%x' % p for p in found) if t not in have]
    with open(path, 'a', newline='\n') as f:
        f.writelines(t + '\n' for t in new)
    print('entries.txt: %d there, %d added' % (len(have), len(new)))

    for p in sorted(glob.glob(os.path.join(ovl, 'OVL_*.BIN'))):
        data = open(p, 'rb').read()
        if data[:4] != b'MWo3':
            sys.exit('%s: not an MWo3 file' % p)
        ident, base, code, init, bss = struct.unpack_from('<5I', data, 4)
        name = os.path.splitext(data[0x20:0x40].split(b'\0')[0].decode('ascii'))[0]
        size = 0x40 + code + init
        if size > len(data):  # bss (Empires' option page has some) is memory behind the file, nothing to translate
            sys.exit('%s: header does not fit the file (code %X, data %X, bss %X)' % (p, code, init, bss))
        out = os.path.join(game, 'overlays', '%08X_%s.bin' % (base, name))
        open(out, 'wb').write(data[:size] + b'\0' * (-size % 4))
        print('overlay %d %-8s base 0x%X  0x%X bytes (code 0x%X)' % (ident, name, base, size, code))


if __name__ == '__main__':
    main()
