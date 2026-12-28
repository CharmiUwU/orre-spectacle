"""The three old moves that only Scarlet has, Sketch, Tail Glow and Psycho Boost: a pack of their effects, and their sounds.

This needs a process of its own: its modules have names that those of builders/usum have, too. scarlet.json holds the choices; `shots` are two shots
for Sketch in the settings that Scarlet's own scripts use: it names none, Scarlet's free camera sees both Pokemon close together there, but the lane
between ours is longer."""
import json
from pathlib import Path
import runpy
import struct
import sys
import tempfile

HERE = Path(__file__).resolve().parent
CODE = ('attack-bake', 'attack-classic', 'attack-models', 'regular-audio', 'voices', 'motion', 'gmax-models', 'particles/scarlet')
GAME = 'scarlet-upd'                 # (all of the three is in the update)
FOLDER = 'effect/battle_ew/ew%04d/'
CAMERA = 'Title/Battle/CompositionCamera'
UNIT = 100.                          # Scarlet's lengths are metres


def timeline(files, number, shots):
    """a move's timeline with our own shots behind its events"""
    import scarlet
    out = scarlet.read(files, number, 'ew%04d' % number)
    out['script'] = 'ew%04d.trtml' % number
    out['events'] += [dict(command=CAMERA, start=a, end=b, args=args, selected=True, group=-1, target='') for a, b, args in shots]
    return out


def row(line, number, choices):
    """what the table says of it; a move that strikes nobody ends on its last tick"""
    def when(command, target):
        return sorted(e['start'] for e in line['events'] if e['selected'] and (e['command'], e['target']) == (command, target))
    blows, own = when('Animation/SetTrigger', 'DEF'), when('Title/Battle/AttackMotion', 'ATK')
    return dict(number=number, kind=choices['moves'][str(number)], alone=number in choices['self'], ticks=line['frames'],
                hit=blows[0] if blows else line['frames'] - 1, user=own[0], target=blows[0] if blows else None)


def models(screens):
    """the section of the models: these moves bring none, only what happens to the whole picture. screens: {key: [event]}"""
    from section import EVENT, HEAD, Sec, write_section
    section = Sec(HEAD.pack(b'DMMD', 1, 0, HEAD.size, 0, HEAD.size, HEAD.size, 0))
    for name, events in screens.items():
        rows = [EVENT.pack(*(e[k] for k in ('from', 'to', 'command', 'size', 'ease', 'mode', 'mask', 'i0', 'i1')), *e['v'])
                for e in sorted(events, key=lambda e: (e['from'], e['to']))]
        section.keys.append(dict(name=name, rest=(0, 0), objs=[], scr=b''.join(rows), cam=b''))
    section.nk = len(section.keys)
    return write_section(section)


def build(ctx, folder, out):
    """writes the pack `out`; folder: for its tools and opened files -> [row of the table], {number: samples of the two sides}"""
    tempfile.tempdir = str(folder)                 # (some of the readers used here ask for the system's)
    sys.path[:0] = [str(HERE)] + [str(HERE.parent / name) for name in CODE] + [str(Path(ctx['launcher']) / 'scripts/3ds2pkx')]
    runpy.run_path(str(HERE.parent / 'gmax-models/build.py'))['compile_tools'](ctx, folder)
    import bake
    import bank
    import dmxk
    import paldea
    import scarlet_places
    import shots
    import trpfs
    choices = json.loads((HERE / 'scarlet.json').read_text())
    files, bank.roots[GAME] = trpfs.FS(Path(ctx['scarlet']) / 'arc'), Path(ctx['scarlet'])
    pack = dict(pics=[], cams=[], keys=[], head=b'DMXK' + struct.pack('>I', 1) + bytes(0x38))
    pictures, rows, sounds, places, screens = dmxk.Pics(pack), [], {}, {}, {}
    for number in map(int, choices['moves']):
        name = 'move-%d' % number
        line = timeline(files, number, choices['shots'].get(str(number), []))
        paths = scarlet_places.objects(files.read((FOLDER + 'ew%04d_0.trsot') % (number, number)))
        source = bake.Source(lambda archive: files.read((FOLDER + '%s.ptcl') % (number, archive)), folder / 'pictures', UNIT)
        missing = bake.key([Path(p).stem for p in sorted(set(paths.values()))], source, folder / name)['missing']
        if missing:
            raise ValueError('%s: Scarlet lacks %s' % (name, missing))
        pack['keys'].append(dict(name=name, blob=b'', tlist=[], sched=[(0, len(pack['cams']), 0, 0, 0)]))
        dmxk.replace(pack, pictures, name, (folder / name).read_bytes())
        camera, more = shots.bake(line)
        pack['cams'].append(((name + '@all').encode().ljust(24, b'\0'), line['frames'], camera.astype('>f4').tobytes()))
        places[name] = [dict(s, pack=Path(paths[s['object']]).stem) for s in scarlet_places.sets(line)]
        screens[name] = more['screen']
        rows.append(row(line, number, choices))
        sounds[number] = [samples.tobytes() for samples in paldea.mix(line)]
    pack['place'], pack['dmmd'] = scarlet_places.section(places), models(screens)
    dmxk.store(out, pack)
    return rows, sounds
