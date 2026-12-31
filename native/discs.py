#!/usr/bin/env python3
"""Finds your game discs and takes out of them what the build needs. The disc images are only read.

  python discs.py find <folder of native/> <image or folder> ...     looks at the images, says what each one is and writes discs.txt
  python discs.py unpack <folder of native/> <extracted folder>      the programs and the table of contents of every disc found
  python discs.py plain <folder of native/> <folder for .iso files>  makes an .iso of every disc that is a .chd
  python discs.py look <image>                                       one line: XL|, EMPIRES|, DW2|, SW1| or | and what the image is (discs.cs asks for .chd files)

A disc is known by its program, never by the name of the file. discs.txt holds one line for each: XL=, EMPIRES=, DW2= and SW1=; env.sh and
the launcher read it. Exit code of "find": 0 when Xtreme Legends is there (the others are optional), else 1. Dynasty Warriors 2 is a CD: a .cue with its .bin, or an .iso. An image may be an .iso or a .chd; the
game itself reads .iso files, so the setup turns a .chd into one (plain)."""
import fnmatch
import hashlib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for folder in (os.path.join(HERE, 'ps2-native-recomp', 'scripts'),):
    sys.path.insert(0, folder)
import disc  # noqa: E402  (the engine's readers of disc images)
import chd  # noqa: E402

# key, folder in extracted/, name, program, its SHA-1, size of the whole disc in bytes
GAMES = [
    ('XL', 'xl', 'Dynasty Warriors 4: Xtreme Legends', 'SLUS_208.12', '0369de24020b3eec441ac3e4d2e642a00ea886d7', 3620831232),
    ('EMPIRES', 'emp', 'Dynasty Warriors 4: Empires', 'SLUS_209.38', '5ff7ba1071543719a64708776b044dd3d846dbbb', 3740958720),
    ('DW2', '', 'Dynasty Warriors 2', 'SLUS_200.79', 'f81c15fecd8a4bb7771640bc633734949b13dac7', 566812672),  # (as far as its last file with data; music follows)
    ('SW1', '', 'Samurai Warriors: Xtreme Legends', 'SLUS_210.80', 'a654ecb4d3028eefc901541d44de94fc61c14b9f', 4697882624),
]
SAMURAI_ALONE = 'SLUS_208.78'  # Samurai Warriors itself
NOT_NEEDED = 'SLUS_206.53'  # Dynasty Warriors 4 itself: all of it, down to every film, is on the disc of Xtreme Legends too
REGIONS = {'SLUS': 'USA', 'SCUS': 'USA', 'SLES': 'European', 'SCES': 'European', 'SLPM': 'Japanese', 'SLPS': 'Japanese', 'SCPS': 'Japanese', 'SLKA': 'Korean',
           'SCKA': 'Korean', 'SLAJ': 'Asian', 'SCAJ': 'Asian'}
PACKED = {'.cso', '.zso', '.zip', '.7z', '.rar', '.gz', '.img', '.nrg', '.mdf'}
CD = {'.bin', '.cue'}
NEEDED = ['SYSTEM.CNF', 'OVL_*.BIN', 'LINKDATA.IDX']


class Unpacked:
    """A .chd read like the .iso inside it."""

    def __init__(self, path):
        self.image, self.at = chd.ChdImage(path), 0
        self.size = self.image.total_sectors * disc.SECTOR

    def seek(self, to):
        self.at = to

    def read(self, count):
        first = self.at // disc.SECTOR
        data = self.image.read_sectors(first, (self.at + count + disc.SECTOR - 1) // disc.SECTOR - first)
        start = self.at - first * disc.SECTOR
        self.at += count
        return data[start:start + count]


class Raw:
    """The first track of a CD as it lies on the disc, 2,352 bytes a sector, read like an .iso."""

    def __init__(self, path):
        self.file, self.at = open(path, 'rb'), 0
        self.head = 24 if self.file.read(16)[15] == 2 else 16
        self.size = os.path.getsize(path) // 2352 * disc.SECTOR

    def seek(self, to):
        self.at = to

    def read(self, count):
        first, start = divmod(self.at, disc.SECTOR)
        sectors = (start + count + disc.SECTOR - 1) // disc.SECTOR
        self.file.seek(first * 2352)
        data = self.file.read(sectors * 2352)
        self.at += count
        return b''.join(data[i + self.head:i + self.head + disc.SECTOR] for i in range(0, len(data), 2352))[start:start + count]


def is_raw(path):
    with open(path, 'rb') as f:
        return f.read(12) == b'\0' + b'\xff' * 10 + b'\0'


def track(path):
    """The file with the data that a .cue names; any other image is that itself."""
    if os.path.splitext(path)[1].lower() != '.cue':
        return path
    named = re.search(r'FILE\s+"?(.+?)"?\s+BINARY', open(path, encoding='utf-8', errors='replace').read(), re.I)
    return os.path.join(os.path.dirname(path), named.group(1)) if named else path


def is_chd(path):
    return os.path.splitext(path)[1].lower() == '.chd'


def boot_program(image):
    """The program's name from SYSTEM.CNF and its bytes."""
    entry = image.find('SYSTEM.CNF')
    if entry is None:
        return None, None
    text = read(image, entry).decode('latin-1')
    found = re.search(r'BOOT2\s*=\s*cdrom0?:\\*([^;\s]+)', text, re.I)
    if not found:
        return None, None
    name = found.group(1).upper()
    entry = image.find(name)
    return name, read(image, entry) if entry is not None else None


def read(image, entry):
    _, _, sector, size = entry
    return disc.read_at(image, sector, 0, size)


def opened(path):
    """An image for whoever only reads: seek and read as in an .iso."""
    path = track(path)
    if is_chd(path) or is_raw(path):
        return Unpacked(path) if is_chd(path) else Raw(path)
    file = open(path, 'rb')
    file.size = os.path.getsize(path)
    return file


def program_of(file, name):
    """The program `name` in the first folder of an opened image, or None."""
    image = disc.Image('', file)
    entry = image.find(name)
    return read(image, entry) if entry is not None else None


def look(path):
    """(key, text): the key of a game that can be used or None, and what to tell the player."""
    if os.path.splitext(path)[1].lower() in PACKED:
        return None, 'packed or in another form. Turn it into an .iso file first'
    path = track(path)
    if not os.path.isfile(path):
        return None, 'the file it names is not beside it: %s' % os.path.basename(path)
    try:
        image = disc.Image(path, Unpacked(path) if is_chd(path) else Raw(path) if is_raw(path) else None)
        size = image.size
        whole = image.layers[0].sectors * disc.SECTOR
        name, program = boot_program(image)
        if size < whole and name != 'SLUS_200.79':
            return None, 'the image is not complete: %.2f of %.2f GB. Copy the disc again' % (size / 1e9, whole / 1e9)
    except (Exception, SystemExit) as problem:
        return None, 'not a PlayStation 2 disc image, or a damaged one (%s)' % problem
    if not name:
        return None, 'not a PlayStation 2 game disc'
    if name == NOT_NEEDED:
        return None, 'Dynasty Warriors 4 is not needed: all of it is on the disc of Xtreme Legends too'
    if name == SAMURAI_ALONE:
        return None, 'Samurai Warriors itself cannot be used, its Xtreme Legends has all of its characters: that disc is needed'
    for key, _, title, wanted, sha1, whole in GAMES:
        if name == wanted:
            if key == 'DW2' and is_chd(path):
                return None, '%s, but as a .chd file. For this game a .cue with its .bin, or an .iso, is needed' % title
            if size < whole:
                return None, '%s, but the image is not complete: %.2f of %.2f GB. Copy the disc again' % (title, size / 1e9, whole / 1e9)
            if program is None or hashlib.sha1(program).hexdigest() != sha1:
                return None, '%s (USA), but its program is not the one of the original disc (patched, or another edition). An unchanged copy is needed' % title
            return key, '%s (USA)' % title
    region = REGIONS.get(name[:4])
    if region and region != 'USA':
        return None, 'the %s version of a game (%s). Only the USA versions work' % (region, name)
    return None, 'another game (%s)' % name


def images(places):
    for place in places:
        if os.path.isdir(place):
            for folder, folders, files in os.walk(place):
                if folder.count(os.sep) - place.rstrip('/\\').count(os.sep) >= 2:
                    folders.clear()
                for name in sorted(files):
                    if os.path.splitext(name)[1].lower() == '.iso' or (os.path.splitext(name)[1].lower() in PACKED | {'.chd'} and re.search(r'dynasty.*(4|iv\b)|samurai.*(xtreme|xl\b)', name, re.I)) \
                            or (os.path.splitext(name)[1].lower() in CD | {'.chd'} and re.search(r'dynasty.*(2|ii\b)', name, re.I) and not re.search(r'track 0*([2-9]|1\d)', name, re.I)):
                        yield os.path.join(folder, name), False
        else:
            yield place, True


def find(native, places):
    found = {}
    for path, named in images(places):
        if not os.path.isfile(path):
            print('%s: there is no such file' % path)
            continue
        key, text = look(path)
        if key or named or text.startswith(('packed', *(g[2] for g in GAMES))):
            print('%s: %s' % (path, text))
        if key and key not in found:
            found[key] = os.path.abspath(track(path))
    write(native, found)
    print()
    for key, _, title, _, _, _ in GAMES:
        print('%-36s %s' % (title, 'found' if key in found else 'not found' + {'EMPIRES': ' (optional: without it there is no EMPIRE MODE)', 'DW2': ' (optional: without it there is no DW2 MODE)', 'SW1': ' (optional: without it the characters of Samurai Warriors are not there)'}.get(key, ' (needed)')))
    return 0 if 'XL' in found else 1


def write(native, found):
    with open(os.path.join(native, 'discs.txt'), 'w', encoding='utf-8', newline='\n') as out:
        for key, _, _, _, _, _ in GAMES:
            if key in found:
                out.write('%s=%s\n' % (key, os.path.abspath(found[key]).replace('\\', '/')))


def plain(native, folder, tool, part):
    """The .iso out of every .chd in discs.txt, into this folder, and discs.txt with that instead. tool: the engine's chdunpack, as words; part(done, all) is
    told how far it is. Answers with what went wrong, or nothing. An image that is there already is not unpacked again."""
    found = known(native)
    for key, _, title, _, _, whole in GAMES:
        if key not in found or not is_chd(found[key]) or key == 'SW1':  # (that one is only read while the game is made, mods/build_sw1.py can do it as it is)
            continue
        iso = os.path.join(folder, title.replace(':', '') + ' (USA).iso')
        if not (os.path.exists(iso) and os.path.getsize(iso) == whole and look(iso)[0] == key):
            os.makedirs(folder, exist_ok=True)
            print('%s: unpacking the .chd file, %.1f GB' % (title, whole / 1e9), flush=True)
            said = ''
            work = subprocess.Popen([*tool, found[key], iso], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace', creationflags=0x4000)
            for line in work.stdout:
                far = re.search(r'(\d+) %', line)
                if far:
                    part(int(far.group(1)), 100)
                else:
                    said = line.strip().replace('chd.py: ', '') or said
            if work.wait():
                return '%s could not be unpacked from its .chd file: %s.' % (title, said.rstrip('.'))
        found[key] = iso
    write(native, found)
    return ''


def known(native):
    path = os.path.join(native, 'discs.txt')
    if not os.path.exists(path):
        sys.exit('no discs.txt: run "discs.py find" first')
    return dict(line.rstrip('\n').split('=', 1) for line in open(path, encoding='utf-8') if '=' in line)


def unpack(native, target):
    discs = known(native)
    for key, folder, title, program, sha1, _ in GAMES:
        if key not in discs or not folder:  # (mods/build_dw2.py and build_sw1.py read theirs)
            continue
        there = os.path.join(target, folder)
        done = os.path.join(there, program)
        if os.path.exists(done) and os.path.exists(os.path.join(there, 'LINKDATA.IDX')) and hashlib.sha1(open(done, 'rb').read()).hexdigest() == sha1:
            print('%s: already unpacked' % title)
            continue
        image = disc.Image(discs[key])
        os.makedirs(there, exist_ok=True)
        for entry in sorted(image.files(), key=lambda e: e[0].upper() == program):  # its program last: with it everything counts as unpacked
            if any(fnmatch.fnmatch(entry[0].upper(), wanted) for wanted in NEEDED + [program]):
                image.copy(entry, os.path.join(there, entry[0]))
        if hashlib.sha1(open(done, 'rb').read()).hexdigest() != sha1:
            sys.exit('%s could not be read from %s' % (program, discs[key]))
        print('%s: unpacked' % title)


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    if len(sys.argv) >= 4 and sys.argv[1] == 'find':
        sys.exit(find(sys.argv[2], sys.argv[3:]))
    if len(sys.argv) == 4 and sys.argv[1] == 'plain':  # for setup.sh, which has no ready-made chdunpack
        sys.exit(plain(sys.argv[2], sys.argv[3], [sys.executable, '-I', '-X', 'utf8', chd.__file__, 'iso'], lambda done, all_: print('%d %%' % done, flush=True)) or 0)
    if len(sys.argv) == 3 and sys.argv[1] == 'look':
        sys.exit(print('%s|%s' % tuple(word or '' for word in look(sys.argv[2]))))
    if len(sys.argv) == 4 and sys.argv[1] == 'unpack':
        sys.exit(unpack(sys.argv[2], sys.argv[3]))
    sys.exit(__doc__)
