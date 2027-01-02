#!/usr/bin/env python3
"""Makes everything a translation needs from the unpacked discs: the folder ps2-native-recomp/games/<name>.

  python -I game.py ce|xl|dw4|emp|emp0

port.sh (building with the tools of a developer) and setup.py (the ready-made download) both use this, so there is one list of what goes
into a game. The scripts it runs are prepare.py and mods/build_*.py; what they do is written in each of them."""
import hashlib
import glob
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ENGINE = os.path.join(HERE, 'ps2-native-recomp')
UNPACKED = os.path.join(ROOT, 'extracted')
# game: (disc, name of its folder, program, folder with the unpacked disc). ce is Xtreme Legends with everything of the Complete Edition,
# xl and emp0 are the games as they are on the disc.
GAMES = {'ce': ('XL', 'dw4ce', 'SLUS_208.12', 'xl'), 'xl': ('XL', 'dw4xl', 'SLUS_208.12', 'xl'), 'dw4': ('DW4', 'dw4', 'SLUS_206.53', 'dw4'),
         'emp': ('EMPIRES', 'dw4emp', 'SLUS_209.38', 'emp'), 'emp0': ('EMPIRES', 'dw4emp0', 'SLUS_209.38', 'emp')}
BESIDE = {'XL': 'Dynasty Warriors 4 - Xtreme Legends (USA).iso', 'DW4': 'Dynasty Warriors 4 (USA).iso', 'EMPIRES': 'Dynasty Warriors 4 - Empires (USA).iso',
          'DW2': 'Dynasty Warriors 2 (USA) (Track 1).bin', 'SW1': 'Samurai Warriors - Xtreme Legends (USA).iso'}


def discs():
    """Where the disc images are: discs.txt, else beside the project."""
    found = {key: os.path.join(ROOT, name) for key, name in BESIDE.items()}
    listed = os.path.join(HERE, 'discs.txt')
    if os.path.exists(listed):
        for line in open(listed, encoding='utf-8-sig').read().splitlines():
            key, _, path = line.partition('=')
            if key in found and path:
                found[key] = path
    return found


def run(script, *words):
    sys.stdout.flush()
    done = subprocess.run([sys.executable, '-I', '-X', 'utf8', os.path.join(HERE, *script.split('/')), *words], stdout=sys.stdout, stderr=subprocess.STDOUT)
    if done.returncode:
        sys.exit('%s did not work' % script)


def numbers(word, files):
    """The addresses in HOOK(0x...) and ENTER(0x...) of our own code."""
    return [a for f in files for a in re.findall(word + r'\(0x([0-9A-Fa-f]+)', open(f, encoding='utf-8').read())]


def said_by(makers):
    """What the scripts say that make something. By that, not by their dates: those in a zip are the packer's clock, and an update looked older than what a player further east had made"""
    return hashlib.sha256(b''.join(open(os.path.join(HERE, 'mods', name), 'rb').read() for name in makers)).hexdigest()


def samurai(image, there, folder):
    """The 19 characters of Samurai Warriors, from the player's disc of its Xtreme Legends (host/dw4ce_dw5.cpp). As with DW2 MODE: without the disc what was made before stays."""
    if not os.path.exists(image['SW1']):
        return
    said, note = said_by(('build_sw1.py', 'build_sw1_tools.py', 'build_sw1fx.py', 'build_sw1_guards.py', 'build_sw1_lead.py', 'build_names.py')), os.path.join(folder, 'sw1.made')
    files = [os.path.join(folder, 'sw1_%02d.bin' % k) for k in range(19)] + [os.path.join(folder, n) for n in ('sw1_row.bin', 'sw1_guards.bin', 'sw1_lead.bin', 'sw1_emp.bin', 'sw1_fx.bin', os.path.join('swfx', 'program.elf'))]
    if all(os.path.exists(f) for f in files) and os.path.exists(note) and open(note).read() == said:
        return
    run('mods/build_sw1.py', image['SW1'], image['XL'], os.path.join(there, 'LINKDATA.IDX'), os.path.join(there, 'SLUS_208.12'), folder)
    run('mods/build_sw1_guards.py', image['SW1'], image['XL'], os.path.join(there, 'LINKDATA.IDX'), os.path.join(there, 'SLUS_208.12'), folder)  # its soldiers, for the squads
    run('mods/build_sw1_lead.py', image['SW1'], image['XL'], os.path.join(there, 'LINKDATA.IDX'), os.path.join(there, 'SLUS_208.12'), folder)  # what the leaders of squads need to fight with their weapons
    run('mods/build_sw1fx.py', image['SW1'], image['XL'], os.path.join(there, 'LINKDATA.IDX'), os.path.join(there, 'SLUS_208.12'), folder, os.path.join(folder, 'swfx'))  # how their attacks look
    with open(note, 'w') as f:
        f.write(said)


def stages(image, target):
    """DW2 MODE: the eight stages of Dynasty Warriors 2, from the player's disc of it (host/dw4ce_dw2.cpp). Without that disc what was made before stays; it is
    made anew only when what makes it has changed."""
    if not os.path.exists(image['DW2']):
        return
    said = said_by(('build_dw2.py', 'build_dw2_armies.py', 'build_dw2_brief.py'))
    note = target + '.made'
    if os.path.exists(target) and os.path.exists(note) and open(note).read() == said:
        return
    run('mods/build_dw2.py', image['DW2'], image['XL'], target)
    with open(note, 'w') as f:
        f.write(said)


def prepare(game):
    disc, name, program, folder = GAMES[game]
    image, there, out = discs(), os.path.join(UNPACKED, folder), os.path.join(ENGINE, 'games', name)
    elf, index = os.path.join(there, program), os.path.join(there, 'LINKDATA.IDX')
    empires = os.path.join(UNPACKED, 'emp')
    empires_index, empires_elf = os.path.join(empires, 'LINKDATA.IDX'), os.path.join(empires, 'SLUS_209.38')
    has_empires = os.path.exists(empires_index) and os.path.exists(image['EMPIRES'])
    made = lambda n: os.path.join(out, n)

    run('prepare.py', elf, there, out)
    if game == 'ce':
        run('mods/build_menu.py', image[disc], index, made('menu.bin'))
        run('mods/build_armpics.py', image[disc], index, elf, made('armpics.bin'))  # pictures of the soldiers' bow, crossbow and bomb (host/dw4ce_gear.cpp)
        # the officers' names in the lettering of the characters' (host/dw4ce_officer_names.cpp); it takes 15 seconds, so only when it has changed
        script = os.path.join(HERE, 'mods', 'build_names.py')
        if not os.path.exists(made('names.bin')) or os.path.getmtime(made('names.bin')) <= os.path.getmtime(script):
            run('mods/build_names.py', image[disc], index, elf, made('names.bin'))
    if game == 'emp' or (game == 'ce' and has_empires):  # the Graphics page of Empires' OPTIONS (host/dw4ce_empires_menu.cpp)
        run('mods/build_menu_emp.py', image['EMPIRES'], empires_index, made('menu_emp.bin'))
    if game == 'ce' and has_empires:  # what Empires has for its officers and Xtreme Legends has not: moves and voices (host/dw4ce_officer_moves.cpp)
        run('mods/build_moves.py', image[disc], index, elf, image['EMPIRES'], empires_index, empires_elf, made('moves.bin'))
        run('mods/build_voices.py', image['EMPIRES'], empires_index, empires_elf, made('voices.bin'))
        run('mods/build_figures.py', image['EMPIRES'], empires_index, empires_elf, made('figures.bin'))  # the officer editor (host/dw4ce_figures.cpp, dw4ce_editor.cpp)
        run('mods/build_tones.py', image[disc], index, image['EMPIRES'], empires_index, empires_elf, made('tones.bin'))
        run('mods/build_editor.py', image[disc], index, made('editor.bin'))
        run('mods/build_portraits.py', image['EMPIRES'], empires_index, os.path.join(ENGINE, 'host', 'dw4ce_looks.inc'), made('portraits.bin'), image[disc], index)
    if game == 'ce':
        run('mods/build_mods.py', elf, out)
        stages(image, made('dw2.bin'))
        samurai(image, there, out)
    if game == 'emp':
        run('mods/build_emp.py', elf, out, os.path.join(ENGINE, 'host', 'dw4ce_empires_limits.cpp'))
    # the programs of the vector processors, which the translator cannot find in the game
    vector = os.path.join(HERE, 'mods', 'vu_%s.txt' % folder)
    if os.path.exists(vector):
        run('mods/build_vu.py', 'read', there, vector, out)
        if game == 'ce' and os.path.exists(made('sw1_fx.bin')):
            run('mods/build_vu.py', 'read', there, os.path.join(HERE, 'mods', 'vu_sw1.txt'), out)

    # the addresses our own code runs at (host/dw4ce.cpp), and the ones in the middle of a routine it goes on from (ENTER)
    if folder != 'xl' and game != 'emp':
        return
    host = os.path.join(ENGINE, 'host')
    hooks = numbers('HOOK', [os.path.join(host, 'dw4ce_empires.cpp' if game == 'emp' else 'dw4ce.cpp')])
    open(made('hooks.txt'), 'w', newline='\n').write(''.join(a + '\n' for a in hooks))
    print('hooks: %d' % len(hooks))
    ours = [f for f in sorted(glob.glob(os.path.join(host, 'dw4ce*.cpp'))) if ('_empires' in os.path.basename(f)) == (game == 'emp')]
    enter = ['34e0c0'] if game == 'emp' else []  # a routine the translator cannot see: the VS course ENDURANCE calls it through a pointer
    enter += [a.lower() for a in numbers('ENTER', ours)] + ['edt:' + a.lower() for a in numbers('ENTER_EDT', ours)] + ['res:' + a.lower() for a in numbers('ENTER_RES', ours)]
    have = open(made('entries.txt')).read().split()
    with open(made('entries.txt'), 'a', newline='\n') as f:
        for a in enter:
            if a.startswith('edt:'):  # in the overlay of Edit Mode (host/dw4ce_edited.cpp)
                a = '0061A800_ovl_edt:%x' % (int(a[4:], 16) - 0x61a800)
            elif a.startswith('res:'):  # in the overlay of the results (host/dw4ce_loot.cpp)
                a = '0061A800_ovl_res:%x' % (int(a[4:], 16) - 0x61a800)
            elif len(a) == 6 and a > '61a7ff':  # in the overlay of the character select screen (host/dw4ce_officer_list.cpp), counted from its beginning
                a = '0061A800_ovl_sel:%x' % (int(a, 16) - 0x61a800)
            if a not in have:
                have.append(a)
                f.write(a + '\n')


if __name__ == '__main__':
    if len(sys.argv) != 2 or sys.argv[1] not in GAMES:
        sys.exit(__doc__)
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    prepare(sys.argv[1])
