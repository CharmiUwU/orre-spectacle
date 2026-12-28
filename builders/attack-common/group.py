"""Writes a group of keys as three small files in the forms of the game: table, sounds, effects. merge.py joins them to the big ones."""
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), *(str(HERE.parent / name) for name in ('attack-bake', 'attack-classic', 'attack-models', 'attack-sound'))]
import dmpl
import dmxk
import later
from movefiles import HEADER, append_sounds, write_table
from section import HEAD, Sec, write_section


def without_models(names):
    """a section of models for keys that bring none"""
    section = Sec(HEAD.pack(b'DMMD', 1, 0, HEAD.size, 0, HEAD.size, HEAD.size, 0))
    section.keys = [dict(name=name, rest=(0, 0), objs=[], scr=b'', cam=b'') for name in names]
    section.nk = len(section.keys)
    return write_section(section)


def write_sounds(path, keys):
    fresh = path.with_suffix('.new')
    fresh.write_bytes(HEADER.pack(b'DMFX', 1, 0, 32, 32) + bytes(12))
    append_sounds(fresh, path, [(k['key'], k['ticks'], k['sounds']) for k in keys if k['sounds']])
    fresh.unlink()


def write_pack(path, keys, models):
    pack = dict(pics=[], cams=[], keys=[], head=b'DMXK' + struct.pack('>I', 1) + bytes(0x38), dmmd=models)
    pictures, shots = dmxk.Pics(pack), {}
    for k in keys:
        pack['keys'].append(dict(name=k['key'], blob=b'', tlist=[], sched=[]))
        new = dmxk.replace(pack, pictures, k['key'], k['effects'])
        new['blob'] = later.passed(new['blob'])         # when each of its emitters is drawn
        for name, rows, count, kind in k['shots']:
            if rows not in shots:
                shots[rows] = len(pack['cams'])
                pack['cams'].append((name.encode()[:23].ljust(24, b'\0'), count, rows))
            new['sched'].append((0, shots[rows] & 255, kind | shots[rows] >> 8 << 2, 0, 0))
    pack['place'] = dmpl.write({k['key']: dict(blob=i, sets=k['places']) for i, k in enumerate(keys)})
    dmxk.store(path, pack)


def write(folder, keys, models):
    """keys, in their order: key, ticks, row of the table or None, sounds (two sides) or None, effects (its file from the bake),
    shots (camera tracks), places (its sets as dmpl.read gives them); models: the section of all their models"""
    folder.mkdir(parents=True)
    write_table(folder / 'moves-table.bin', [k['row'] for k in keys if k['row']], [])
    write_sounds(folder / 'moves-fx.bin', keys)
    write_pack(folder / 'moves-ptcl.bin', keys, models)
