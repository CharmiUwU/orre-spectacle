"""Bakes the key files of all ordinary moves, several at once. Finished ones stay in a folder, so a stopped run can go on."""
import functools
import hashlib
from multiprocessing import get_context
import os
from pathlib import Path

import archives
import bake
import origins
import scenes

BUILDERS = Path(__file__).resolve().parents[1]
CODE = ('attack-bake/bake.py', 'attack-bake/bakeall.py', 'attack-bake/dmxk.py', 'attack-bake/emitter.py', 'attack-bake/extra.py',
        'attack-bake/pictures.py', 'attack-bake/scenes.py', 'attack-classic/archives.py', 'attack-classic/bnsh.py', 'attack-classic/vfxb.py',
        'particles/scarlet/prims.py', 'particles/scarlet/rec.py', 'particles/sword/vfxb.py', 'gmax-models/texdec.c')
# One move has more particles than the player has room for: three of its emitters let out so many times fewer.
THIN = {'ew795_beam01': {15: 2.996}, 'ew795_beam01_tip': {13: 4.97, 14: 2.377}}


def digest(paths):
    out = hashlib.sha256()
    for p in paths:
        out.update(hashlib.sha256(Path(p).read_bytes()).digest())
    return out.hexdigest()


@functools.lru_cache(maxsize=None)
def source(scarlet, pictures, games):
    """what bake.key reads from, once in every process"""
    if not scarlet:
        return bake.Source(archives.effect, pictures, 1.0, THIN)
    return bake.Source(scenes.Scenes(*games).effect, pictures, 100.0, mend=scenes.mend)


def one(pictures, games, job):
    """bakes one key file in a process of its own"""
    packs, path = job
    fresh = path.with_suffix('.new')
    missing = bake.key(packs, source(origins.is_scarlet(packs), pictures, games), fresh)['missing']
    if missing:                                     # (before it gets its name: a file with this name counts as finished)
        raise ValueError('The effect files %s lack something their emitters use: %s' % (', '.join(packs), missing))
    os.replace(fresh, path)


def all_files(keys, folder, games, jobs):
    """{key: its file}; keys: {key: its effect files, in their order}; games: the folders of Scarlet and Legends: Z-A"""
    folder.mkdir(parents=True, exist_ok=True)
    code = digest(BUILDERS / name for name in CODE)
    # (what is in Scarlet's and Z-A's big archives is told by their tables of contents)
    contents = digest(Path(g) / 'arc/data.trpfd' for g in games)
    files, todo = {}, {}
    for key, packs in keys.items():
        origin = contents if origins.is_scarlet(packs) else digest(archives.folder() / (name + '.gfpak') for name in packs)
        files[key] = folder / (hashlib.sha256(' '.join((code, origin, *packs)).encode()).hexdigest()[:24] + '.bin')
        if not files[key].exists():
            todo[files[key]] = packs
    print('Effects of the ordinary moves: %d keys, %d files of them to be made' % (len(files), len(todo)), flush=True)
    with get_context('spawn').Pool(jobs) as pool:
        work = functools.partial(one, folder / 'pictures', games)
        for done, _ in enumerate(pool.imap_unordered(work, [(packs, path) for path, packs in todo.items()]), 1):
            if done % 100 == 0 or done == len(todo):
                print('  %d of %d' % (done, len(todo)), flush=True)
    return files
