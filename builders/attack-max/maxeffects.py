"""The effects of the Max and G-Max Moves: a key file for every script, made from Sword's archives by builders/attack-bake/bake.py."""
import functools
import hashlib
import json
from multiprocessing import get_context
import os
from pathlib import Path

import archives
import bake
import maxplaces
from maxscript import KEYS

BUILDERS = Path(__file__).resolve().parents[1]
SHARED = {'entrance-gmax': 'entrance'}          # keys that play the effects of another
CODE = ('attack-bake/bake.py', 'attack-bake/dmxk.py', 'attack-bake/emitter.py', 'attack-bake/extra.py', 'attack-bake/pictures.py',
        'attack-classic/archives.py', 'attack-classic/bnsh.py', 'attack-classic/vfxb.py', 'gmax-models/gfpak.py', 'gmax-models/texdec.c',
        'particles/scarlet/rec.py', 'particles/scarlet/prims.py', 'particles/sword/vfxb.py', 'attack-max/thin.json')


def archives_of(key):
    """the effect archives that a key plays, by name"""
    names = sorted({p['name'] for _, places in maxplaces.effects(key) for p in places.values()})
    for name in names:
        if not (archives.folder() / (name + '.gfpak')).is_file():
            raise ValueError('Sword has no effect archive ' + name)
    return names


def digest(paths):
    h = hashlib.sha256()
    for p in paths:
        h.update(hashlib.sha256(Path(p).read_bytes()).digest())
    return h.hexdigest()


def one(cache, thin, job):
    """bakes one key; the file gets its name when it is whole"""
    packs, path = job
    part = path.with_suffix('.part%d' % os.getpid())
    missing = bake.key(packs, bake.Source(archives.effect, cache, thin=thin), part)['missing']
    if missing:
        raise ValueError('%s: an archive lacks something its emitters use: %s' % (path.stem, missing))
    os.replace(part, path)


def effects(folder, jobs):
    """{key: its file}. Finished files stay in the folder under a name with a digest of the converter and of the archives"""
    folder.mkdir(parents=True, exist_ok=True)
    thin = {k: v for k, v in json.loads((BUILDERS / 'attack-max/thin.json').read_text()).items() if k != 'about'}
    code = digest(BUILDERS / name for name in CODE)
    files, todo = {}, []
    for key in [*KEYS, maxplaces.AURA_KEY]:
        packs = archives_of(key)
        if packs and key not in SHARED:
            source = digest(archives.folder() / (name + '.gfpak') for name in packs)
            files[key] = folder / ('%s-%s.bin' % (key, hashlib.sha256((code + source).encode()).hexdigest()[:16]))
            if not files[key].exists():
                todo.append((packs, files[key]))
    print('Effects of the Max and G-Max Moves: %d keys, %d of them to be made' % (len(files), len(todo)), flush=True)
    with get_context('spawn').Pool(jobs) as pool:
        work = functools.partial(one, folder / 'pictures', thin)
        for done, _ in enumerate(pool.imap_unordered(work, todo), 1):
            if done % 20 == 0 or done == len(todo):
                print('  %d of %d' % (done, len(todo)), flush=True)
    return files
