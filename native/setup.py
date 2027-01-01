#!/usr/bin/env python3
"""From your discs to the finished game, with nothing but what is in the download: no internet, nothing to install.

  ps2-native-recomp\\tools\\portable\\python\\python.exe -I setup.py          (the launcher runs this)
  ... setup.py --prepare --game=<Xtreme Legends> [--empires=<Empires>] [--dw2=<Dynasty Warriors 2>] [--samurai=<Samurai Warriors: Xtreme Legends>]   (RecompLauncher does, through "Play DW4 Complete Edition.cmd")

The download has a small Python, a compiler, and our engine compiled already (ps2-native-recomp/ready, native/make_release.py). Your PC
does the rest, because it is made from your discs and may not be passed on: the games' programs are translated to C++ and compiled.
Everything that is done already is kept, so it can be stopped and started at any time. The discs are only read.

It prints lines the launcher reads: "== n of 4: ..." is a step, "== building" the last part of the third, "@part <done> <all>" how far
it is. The last line of all says what went wrong, in words for the player. (Without the ready engine: native/setup.sh.)

With --prepare it keeps to the rules of RecompLauncher (recomplauncher.json at the top of the download): lines "progress 0.4 text" instead,
"wrong-input <game, empires, dw2 or samurai> <why>" for a disc that is not the right one, and nothing is built when the game is already there."""
import concurrent.futures
import ctypes
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import discs  # noqa: E402
import game  # noqa: E402

ENGINE = game.ENGINE
READY = os.path.join(ENGINE, 'ready')
LLVM = os.path.join(ENGINE, 'tools', 'portable', 'llvm-mingw')
CLANG = os.path.join(LLVM, 'bin', 'clang++.exe')
BUILT = os.path.join(ENGINE, 'build', 'native-dw4ce')
PROGRAM = 'DW4CompleteEdition.exe'  # launcher.ps1, recomplauncher.json and "Play DW4 Complete Edition.cmd" name it too
BELOW_NORMAL = 0x4000
DATA = os.environ.get('RECOMPLAUNCHER_DATA') or HERE  # where the player's files go: saves/, and discs/ for what comes out of .chd files
PREPARE = '--prepare' in sys.argv[1:]
# for "progress": a line of ours that begins like this, where the bar stands then, how much of it the step takes (as in launcher.ps1), its name
STEPS = [('== 1 of 4', 0, 2, 'Reading your discs'), ('== 2 of 4: E', 2, 5, 'Translating Empires'), ('== 3 of 4', 7, 8, 'Translating Dynasty Warriors 4 and Xtreme Legends'),
         ('== building', 15, 85, 'Building the game'), ('== 4 of 4', 100, 0, 'The game is ready')]


def feature(number):
    return bool(ctypes.windll.kernel32.IsProcessorFeaturePresent(number))


# The engine is in the download three times (native/make_release.py, KINDS): for processors with AVX2 (Intel since 2013, AMD since 2015), with
# SSE4.2 (since about 2009) and for every other 64-bit one. The newer the faster; the game is the same. Everything of a game has to be
# compiled for the same kind. PS2_PROCESSOR=avx2, sse4 or any picks one, for tests.
MACHINES = {'avx2': (40, ['-mavx2']), 'sse4': (38, ['-march=x86-64-v2']), 'any': (None, [])}  # the number asks Windows for it
KIND = os.environ.get('PS2_PROCESSOR') or next(k for k, (number, _) in MACHINES.items() if number is None or feature(number))
MACHINE = MACHINES[KIND][1]
# The same words the engine's own CMakeLists.txt compiles generated code with. Relative names, so the folder can be called anything.
FLAGS = ['-DPS2_GPU', '-isystem', 'runtime/include', *MACHINE, '-ffp-contract=off', '-O3', '-DNDEBUG', '-std=gnu++20', '-Wno-unused-label', '-Wno-unused-variable']
SECOND = ['-Dgen=gen2', '-Dregister_generated_code=register_generated_code2', '-Dregister_generated_vu=register_generated_vu2']  # Empires, beside the other
THIRD = ['-DPS2_SWFX_UNIT', '-include', 'runtime/include/ps2/swfx.hpp']  # the effects of Samurai Warriors, on a memory of their own
LIBRARIES = ['winmm', 'dwmapi', 'ws2_32', 'userenv', 'ntdll', 'synchronization', 'pthread', 'm', 'kernel32', 'user32', 'gdi32', 'winspool', 'shell32', 'ole32', 'oleaut32', 'uuid', 'comdlg32', 'advapi32']


def say(text, at=[0, 0, '']):
    if PREPARE:
        step, part = next((s for s in STEPS if text.startswith(s[0])), None), re.fullmatch(r'@part (\d+) (\d+)', text)
        if step:
            at[:3] = step[1:]
        if step or part:
            done, all_ = (int(part[1]), int(part[2])) if part else (0, 1)
            text = 'progress %.3f %s' % ((at[0] + at[1] * done / max(1, all_)) / 100, at[2] + (', part %d of %d' % (done, all_) if part and at[0] == 15 else ''))
        text = text.replace('with the file native\\setup.log', 'with the full log')
        try:  # nobody sees this window when Steam or a launcher starts it (the Steam Deck): it stands in a file as well
            with open(os.path.join(HERE, 'setup.log'), 'a' if at[3:] else 'w', encoding='utf-8') as log:
                log.write(text + '\n')
            at[3:] = [True]
        except OSError:
            pass
    print(text, flush=True)


def stop(text):
    say('')
    say(text)
    sys.exit(1)


def call(words):
    return subprocess.run(words, cwd=ENGINE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, creationflags=BELOW_NORMAL, text=True, encoding='utf-8', errors='replace')


def check_pc():
    for path in (CLANG, os.path.join(READY, KIND, 'libps2runtime.a'), os.path.join(READY, 'eerecomp.exe')):
        if not os.path.exists(path):
            stop('A part of the download is missing: %s. Unpack the whole zip file again; a virus scanner may have taken it out.' % os.path.relpath(path, HERE))
    free = shutil.disk_usage(ENGINE).free
    if free < 1.5e9 and not os.path.exists(os.path.join(BUILT, PROGRAM)):
        stop('There are only %.1f GB free on this drive. The game needs 1.5 GB. Make some room, or move the whole folder to another drive.' % (free / 1e9))


def jobs():
    """Compilers at once: three quarters of the processor's threads (they run with low priority), but no more than the memory is good for."""
    if os.environ.get('PS2_JOBS', '').isdigit():
        return max(1, int(os.environ['PS2_JOBS']))

    class Memory(ctypes.Structure):
        _fields_ = [('size', ctypes.c_ulong), ('load', ctypes.c_ulong)] + [(n, ctypes.c_ulonglong) for n in ('all', 'free', 'a', 'b', 'c', 'd', 'e')]
    m = Memory(size=ctypes.sizeof(Memory))
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
    return max(1, min((os.cpu_count() or 4) * 3 // 4, int(m.all // 1.2e9)))


def forget_learned(name):
    """While it runs the game notes code it met for the first time beside what the setup made (entry points, overlays, programs of the vector processors). Built in at the next update that
    made a game of its own for everybody who had played: here it starts from the package and the disc alone, so an updated game is the one a fresh setup makes."""
    folder = os.path.join(ENGINE, 'games', name)
    if os.path.exists(os.path.join(folder, 'entries.txt')):
        os.remove(os.path.join(folder, 'entries.txt'))
    for part in ('overlays', 'vu0', 'vu1', 'vu0-live', 'vu1-live'):
        shutil.rmtree(os.path.join(folder, part), ignore_errors=True)


def translate(which):
    """The game's machine code as C++ in generated/<name>."""
    _, name, program, folder = game.GAMES[which]
    say('@part 0 4')
    forget_learned(name)
    game.prepare(which)
    say('@part 1 4')
    out, there = os.path.join('generated', name), os.path.join('games', name)
    os.makedirs(os.path.join(ENGINE, out), exist_ok=True)
    core = os.path.join(there, 'core.elf')  # the Complete Edition's program, changed by mods/build_mods.py
    elf = core if os.path.exists(os.path.join(ENGINE, core)) else os.path.join(game.UNPACKED, folder, program)
    shutil.copyfile(os.path.join(ENGINE, there, 'switches.txt'), os.path.join(ENGINE, there, 'toggles.txt'))
    files = lambda n: os.path.join(there, n)
    for step, words in ((2, [os.path.join(READY, 'eerecomp.exe'), elf, '--entries', files('entries.txt'), '--overlays', files('overlays'), '--toggles', files('toggles.txt'),
                             '--edits', files('edits.txt'), '--probes', files('hooks.txt'), '--out', out]),
                        (3, [os.path.join(READY, 'vurecomp.exe'), files('vu1'), out, '--vu0-dir', files('vu0'), '--elf', elf])):
        done = call(words)
        say('\n'.join(done.stdout.strip().splitlines()[-1:]))
        if done.returncode:
            say('\n'.join(done.stdout.strip().splitlines()[-12:]))
            stop('The game\'s program could not be translated. This should not happen with an unchanged disc; please report it with the file native\\setup.log.')
        say('@part %d 4' % step)


def effects():
    """How the attacks of the characters of Samurai Warriors look: their own code, translated as a third program (host/dw4ce_swfx.cpp). Without that disc an empty one takes its place."""
    out, there = os.path.join(ENGINE, 'generated', 'swfx'), os.path.join('games', 'dw4ce', 'swfx')
    os.makedirs(out, exist_ok=True)
    has = os.path.exists(os.path.join(ENGINE, there, 'program.elf')) and os.path.exists(os.path.join(ENGINE, 'games', 'dw4ce', 'sw1_fx.bin'))
    for old in glob.glob(os.path.join(out, '*.cpp')):
        if has or os.path.basename(old) != 'none.cpp':
            os.remove(old)
    if not has:
        with open(os.path.join(out, 'none.cpp'), 'w', newline='\n') as f:
            f.write('void register_swfx_code() {}\n')
        return
    done = call([os.path.join(READY, 'eerecomp.exe'), os.path.join(there, 'program.elf'), '--entries', os.path.join(there, 'entries.txt'), '--out', os.path.join('generated', 'swfx')])
    say('\n'.join(done.stdout.strip().splitlines()[-1:]))
    if done.returncode:
        stop('The effects of Samurai Warriors could not be translated. This should not happen with an unchanged disc; please report it with the file native\\setup.log.')


def stamp():
    """What the compiled parts depend on besides their own text: the compiler and the engine's headers."""
    # (not ready/made.txt, which changes with every version: an update then takes seconds when the translated code has stayed the same)
    h = hashlib.sha256(' '.join('%s %d' % (n, os.path.getsize(os.path.join(LLVM, 'bin', n))) for n in sorted(os.listdir(os.path.join(LLVM, 'bin')))).encode())
    for path in sorted(glob.glob(os.path.join(ENGINE, 'runtime', 'include', 'ps2', '*'))):
        h.update(open(path, 'rb').read())
    return h.hexdigest()


def compile_all(names):
    """Compiles generated/<name>/*.cpp of every name; answers with the objects in the order they are linked in."""
    base, work, objects = stamp(), [], []
    for name in names:
        flags = FLAGS + ['-Igenerated/' + name] + (SECOND if name == 'dw4emp' else THIRD if name == 'swfx' else [])
        folder = os.path.join('build', 'parts', name)
        os.makedirs(os.path.join(ENGINE, folder), exist_ok=True)
        wanted = set()
        for source in sorted(glob.glob(os.path.join(ENGINE, 'generated', name, '*.cpp'))):
            part = os.path.basename(source)
            made = folder.replace('\\', '/') + '/' + part + '.obj'
            wanted.update((part + '.obj', part + '.key'))
            objects.append(made)
            key = hashlib.sha256((base + ' '.join(flags)).encode() + open(source, 'rb').read()).hexdigest()
            kept = os.path.join(ENGINE, folder, part + '.key')
            if not (os.path.exists(os.path.join(ENGINE, made)) and os.path.exists(kept) and open(kept).read() == key):
                work.append((flags, 'generated/%s/%s' % (name, part), made, kept, key))
        for old in set(os.listdir(os.path.join(ENGINE, folder))) - wanted:
            os.remove(os.path.join(ENGINE, folder, old))

    def one(job, more=()):
        flags, source, made, kept, key = job
        if os.path.exists(kept):
            os.remove(kept)
        done = call([CLANG, *flags, *more, '-c', source, '-o', made])
        if done.returncode == 0:
            open(kept, 'w').write(key)
        return done

    all_, failed, start = len(objects), [], time.time()
    count = all_ - len(work)
    say('%d parts, %d to compile, %d at once, for this kind of processor: %s' % (all_, len(work), jobs(), KIND))
    say('@part %d %d' % (count, all_))
    work.sort(key=lambda j: -os.path.getsize(os.path.join(ENGINE, *j[1].split('/'))))  # the long ones first, so that none is left over at the end
    with concurrent.futures.ThreadPoolExecutor(jobs()) as pool:
        running = {pool.submit(one, job): job for job in work}
        for finished in concurrent.futures.as_completed(running):
            job, done = running[finished], finished.result()
            if done.returncode:
                failed.append(job)
                say('%s: did not compile (%s), once more later' % (job[1], done.returncode))
            else:
                count += 1
                say('@part %d %d' % (count, all_))
    # one at a time now, which helps when the memory was short; a part the compiler crashes on is tried with simpler settings
    for job in failed:
        for more in ((), ('-O1',), ('-O0',)):
            done = one(job, more)
            if done.returncode == 0:
                break
        else:
            say('\n'.join(done.stdout.strip().splitlines()[-15:]))
            stop('The compiler stopped at %s. Restart the PC, close other programs and choose TRY AGAIN. If it stays like this, please report it with the file native\\setup.log.' % job[1])
        count += 1
        say('@part %d %d' % (count, all_))
    if work:
        say('compiled in %d s' % (time.time() - start))
    return objects


def link(objects, empires):
    say('putting the game together')
    os.makedirs(BUILT, exist_ok=True)
    host = [os.path.splitext(f)[0] for f in os.listdir(os.path.join(READY, KIND, 'host')) if f.endswith('.obj')]
    # an update is unpacked over the old folder: a part the new version no longer has is still there
    sources = os.path.join(ENGINE, 'host')
    host = [n for n in host if not n.startswith('dw4ce') or os.path.exists(os.path.join(sources, n + '.cpp')) and n != 'dw4ce_tags']
    first = 'main_with_empires' if empires else 'main'
    parts = ['ready/%s/host/%s.obj' % (KIND, n) for n in [first] + sorted(n for n in host if not n.startswith('main'))]
    words = [*MACHINE, '-ffp-contract=off', '-O3', '-DNDEBUG', '-mwindows', '-static-libgcc', '-static-libstdc++', '-Wl,--stack,16777216', *parts, *objects,
             'ready/%s/libps2runtime.a' % KIND, 'ready/libSDL2.dll.a', 'ready/libwgpu_native.a', *('-l' + n for n in LIBRARIES), '-o', 'build/native-dw4ce/new.exe']
    listed = os.path.join(ENGINE, 'build', 'parts', 'link.txt')  # too long for a command line
    open(listed, 'w', encoding='utf-8', newline='\n').write('\n'.join(words) + '\n')
    done = call([CLANG, '@build/parts/link.txt'])
    if done.returncode:
        say('\n'.join(done.stdout.strip().splitlines()[-15:]))
        stop('The parts of the game could not be put together. Please report it with the file native\\setup.log.')
    try:
        for name in ('SDL2.dll', 'dxcompiler.dll'):
            shutil.copyfile(os.path.join(READY, name), os.path.join(BUILT, name))
        os.replace(os.path.join(BUILT, 'new.exe'), os.path.join(BUILT, PROGRAM))
        for name in ('ps2run.exe', 'ps2run.new.exe'):  # its name up to 1.17, which other games made this way have as well
            if os.path.exists(os.path.join(BUILT, name)):
                os.remove(os.path.join(BUILT, name))
    except PermissionError:
        stop('The game is running, so it cannot be replaced. Close it and choose TRY AGAIN.')


def picked(words):
    """The discs the player chose in RecompLauncher go into discs.txt. Without --game the ones of the last time are taken, and what is named comes to them."""
    found = {}
    for name, key, title in (('game', 'XL', 'Dynasty Warriors 4: Xtreme Legends'), ('empires', 'EMPIRES', 'Dynasty Warriors 4: Empires'), ('dw2', 'DW2', 'Dynasty Warriors 2'),
                             ('samurai', 'SW1', 'Samurai Warriors: Xtreme Legends')):
        path = next((w.split('=', 1)[1] for w in words if w.startswith('--%s=' % name)), '')
        if not path:
            continue
        is_, text = discs.look(path) if os.path.isfile(path) else (None, 'not a file')
        if is_ != key:
            text = re.sub(r'^(?=not |another |the \w+ version)', 'this is ', text) if not is_ else 'this is ' + text
            say('wrong-input %s %s. Choose your disc of %s (USA).' % (name, text[0].upper() + text[1:], title))
            sys.exit(1)
        found[key] = discs.track(path)
    if 'XL' in found:
        discs.write(HERE, found)
    elif found and os.path.exists(os.path.join(HERE, 'discs.txt')):  # one more to those of the last time
        discs.write(HERE, {**discs.known(HERE), **found})
    elif not os.path.exists(os.path.join(HERE, 'discs.txt')):
        stop('Dynasty Warriors 4: Xtreme Legends is needed.')


def wanted(empires):
    """What the game is made for, besides the version in ready/made.txt."""
    there = game.discs()
    return '%s, %s Empires%s%s\n' % (KIND, 'with' if empires else 'without', ', with Dynasty Warriors 2' if os.path.exists(there['DW2']) else '', ', with Samurai Warriors' if os.path.exists(there['SW1']) else '')


def text_of(path):
    return open(path, encoding='utf-8').read() if os.path.exists(path) else ''


def is_current(empires):
    there = all(os.path.exists(p) for p in (os.path.join(BUILT, PROGRAM), os.path.join(ENGINE, 'games', 'dw4ce', 'core.elf')))
    return there and text_of(os.path.join(BUILT, 'made.txt')) == text_of(os.path.join(READY, 'made.txt')) and text_of(os.path.join(BUILT, 'made_for.txt')) == wanted(empires)


def main():
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    start = time.time()
    check_pc()
    for old in ('scene.jpg', 'seal.png', 'icon.ico', 'launcher.png'):  # the launcher's own pictures up to 1.23.1; now it has the game's
        try:
            os.remove(os.path.join(HERE, 'launcher', 'art', old))
        except OSError:
            pass
    try:
        os.rmdir(os.path.join(HERE, 'launcher', 'art'))
    except OSError:
        pass
    for old in glob.glob(os.path.join(READY, '*', 'host', 'ps2run_icon.obj')):  # and the icon of the program
        os.remove(old)
    say('== 1 of 4: the discs')
    if PREPARE:
        picked(sys.argv[1:])
    elif len(sys.argv) > 1 or not os.path.exists(os.path.join(HERE, 'discs.txt')):
        if discs.find(HERE, sys.argv[1:] or [game.ROOT]):
            stop('Dynasty Warriors 4: Xtreme Legends is needed.')
    problem = discs.plain(HERE, os.path.join(DATA, 'discs'), [os.path.join(READY, 'chdunpack.exe')], lambda done, all_: say('@part %d %d' % (done, all_)))
    if problem:
        stop(problem)
    image = game.discs()
    if not os.path.exists(image['XL']):
        stop('This disc image is not there any more: %s' % image['XL'])
    if PREPARE:
        if is_current(os.path.exists(image['EMPIRES'])):  # RecompLauncher runs this after every update
            return say('progress 1 Already built')
        if os.path.exists(os.path.join(BUILT, 'made.txt')):  # from here on the game is not finished; made.txt comes back at the very end
            os.remove(os.path.join(BUILT, 'made.txt'))
    discs.unpack(HERE, game.UNPACKED)
    empires = os.path.exists(image['EMPIRES']) and os.path.exists(os.path.join(game.UNPACKED, 'emp', 'LINKDATA.IDX'))
    if empires:
        say('== 2 of 4: Empires, from machine code to C++')
        translate('emp')
    else:
        say('== 2 of 4: skipped, no disc of Empires')
    say('== 3 of 4: Dynasty Warriors 4 and Xtreme Legends, from machine code to C++')
    translate('ce')
    say('== building')
    effects()
    link(compile_all((['dw4emp'] if empires else []) + ['dw4ce', 'swfx']), empires)
    os.makedirs(os.path.join(DATA, 'saves'), exist_ok=True)
    open(os.path.join(BUILT, 'made_for.txt'), 'w', encoding='utf-8', newline='\n').write(wanted(empires))
    shutil.copyfile(os.path.join(READY, 'made.txt'), os.path.join(BUILT, 'made.txt'))  # what it was built with; the launcher sees an update by it
    say('== 4 of 4: done after %d s. Start the game with "Play DW4 Complete Edition.cmd"' % (time.time() - start))


if __name__ == '__main__':
    main()
