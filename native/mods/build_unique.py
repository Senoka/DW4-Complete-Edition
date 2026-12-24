"""build_unique.py <records.txt> <host/dw4ce_unique.inc> <host/dw4ce_looks.inc>: the officers of unique_officers.txt as rows of record numbers for both games
(host/dw4ce_unique.cpp), and those of unique_looks.txt (host/dw4ce_looks.cpp).

records.txt has a line for every officer record of both games: game (xl or emp), record, number of the name, body, moves, weapon, colour, name. The result is kept in the
source; this only has to run again when the list changes. Only numbers go into it."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WHOSE = ('Zhao Yun|Guan Yu|Zhang Fei|Xiahou Dun|Dian Wei|Xu Zhu|Zhou Yu|Lu Xun|Taishi Ci|Diao Chan|Zhuge Liang|Cao Cao|Lu Bu|Sun Shang Xiang|Liu Bei|Sun Jian|Sun Quan|'
         'Dong Zhuo|Yuan Shao|Ma Chao|Huang Zhong|Xiahou Yuan|Zhang Liao|Sima Yi|Lu Meng|Gan Ning|Jiang Wei|Zhang Jiao|Xu Huang|Zhang He|Zhen Ji|Huang Gai|Sun Ce|'
         'Wei Yan|Pang Tong|Meng Huo|Zhu Rong|Da Qiao|Xiao Qiao|Cao Ren|Zhou Tai|Yue Ying|Great Sword|Rapier').split('|')


def main(records, out, looks):
    rows = [line.rstrip('\n').split('\t') for line in open(records, encoding='utf-8')]
    lines, people, used = {'xl': [], 'emp': []}, 0, set()
    for line in open(os.path.join(HERE, 'unique_officers.txt'), encoding='utf-8'):
        if not line.strip() or line.startswith('#'):
            continue
        name, whose, _ = [x.strip() for x in line.split('|')]
        name, _, number = name.partition(' #')
        if whose not in WHOSE or (name, number) in used:
            raise SystemExit('cannot use: ' + line)
        used.add((name, number))
        moves, found = WHOSE.index(whose), 0
        for game, record, its_name, body, was, weapon, _, its in rows:
            if its == name and 42 <= int(record) < 540 and int(was) >= 42 and (not number or number == its_name):
                lines[game].append('{%s, %s, %s, %d},' % (record, was, weapon, moves))
                found |= 1 if game == 'xl' else 2
        people += 1
        if found != 3:
            print('%s: only in %s' % (name, ('neither game', 'Xtreme Legends', 'Empires')[found]))
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// made by mods/build_unique.py from mods/unique_officers.txt: record, its moves and weapon, whose it gets\n')
        for game, name in (('xl', 'kXl'), ('emp', 'kEmpires')):
            f.write('constexpr Row %s[] = {\n' % name)
            for i in range(0, len(lines[game]), 8):
                f.write('    ' + ' '.join(lines[game][i:i + 8]) + '\n')
            f.write('};\n')
    print('%d officers: %d records of Xtreme Legends, %d of Empires' % (people, len(lines['xl']), len(lines['emp'])))
    lines, n = {'xl': [], 'emp': []}, 0
    for line in open(os.path.join(HERE, 'unique_looks.txt'), encoding='utf-8'):
        if not line.strip() or line.startswith('#'):
            continue
        name, figure, styles, colour = [x.strip() for x in line.split('|')]
        name, _, number = name.partition(' #')
        what = '%d, {%s}, %d' % ('Hero|Warrior|Strategist|Princess|Amazon|Girl'.split('|').index(figure), ', '.join(str(int(s) - 1) for s in styles.split()),
                                 'Blue|Red|Green|Purple|White|Yellow'.split('|').index(colour))
        for game, record, its_name, body, was, weapon, was_colour, its in rows:
            if its == name and 42 <= int(record) < 540 and int(was) >= 42 and (not number or number == its_name):
                lines[game].append('    {%s, %s, %s, %s},  // %s' % (record, body, was_colour, what, name))
        n += 1
    with open(looks, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// made by mods/build_unique.py from mods/unique_looks.txt: record, its body and colour, the figure, the styles of its four parts, the colour\n')
        for game, name in (('xl', 'kLooks'), ('emp', 'kEmpiresLooks')):
            f.write('constexpr Look %s[] = {\n%s\n};\n' % (name, '\n'.join(lines[game])))
    print('%d looks: %d and %d records' % (n, len(lines['xl']), len(lines['emp'])))


if __name__ == '__main__':
    main(*sys.argv[1:])
