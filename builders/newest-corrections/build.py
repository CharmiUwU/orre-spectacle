"""The looks of newest-tree with everything put right that its rules, which hold for all of them alike, did not get right.

First some looks are converted once more: with a faint of their own (motion/faints.py), where the common one came out torn, standing or with a part in the air, and
with points of the body put right (motion/repoint.py). Then finished files are changed, each written once:
  pointfix.py   where a body is struck, and where its shot or breath leaves
  sink.py       how high a body lies in its faint
  grain.py      see-through pictures on which the pattern of the 16-bit format can be seen
Unown's letters after A and Mega Garchomp come from paint/. All other files are those of newest-tree.

    <dest>/tree/<kind>/<number>[-<form>]/model.pkx, model-shiny.pkx"""
from concurrent.futures import ProcessPoolExecutor, as_completed
import hashlib
import json
import multiprocessing
from pathlib import Path
import struct
import sys
import tempfile

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(p) for p in (HERE, HERE / 'paint', HERE.parent / 'newest-tree', HERE.parent / 'z-body', HERE.parents[1])]
import grain
import letters
import look3d
from looks import MODELS, PLUGINS, convert_looks
import pointfix
import sink
from tools.common import clone, require, sha

LIMIT = 12 << 20                     # as large as one model may be
MOTIONS = 17                         # what the engine plays: waits, attacks, hits, the faint
PASSES = [HERE / name for name in ('archive.py', 'build.py', 'grain.json', 'grain.py', 'hsdpose.py', 'look3d.py', 'pointfix.py', 'points.json', 'sink.json', 'sink.py',
                                   'softdraw.c')] + [HERE.parent / 'z-body' / name for name in ('hsd_read.py', 'measure.py', 'model.py')]


def read(path):
    return json.loads(Path(path).read_text(encoding='utf8'))


def correct(look, source, beside):
    """a look's two files after the changes made in finished files; beside: where the pictures and joints of the looks are that need them"""
    both = [(source / name).read_bytes() for name in MODELS]
    if look in pointfix.LOOKS:
        both = [pointfix.correct(data, look) for data in both]
    if look in sink.TABLE:
        rule, own = sink.TABLE[look], None
        if rule != 'floor':
            with np.load(beside / 'joints' / look / 'joints.npz') as joints:
                own = {key: joints[key] for key in joints}
            own.update(names=own['names'].tolist(), height=float(own['height']))
        both = sink.correct(*both, rule, own)
    if look in grain.TABLE:
        with np.load(beside / ('again' if (beside / 'again' / look).is_dir() else 'pictures') / look / 'pictures.npz') as originals:
            both = [grain.correct(data, look, shiny, originals) for shiny, data in enumerate(both)]
    return both


def corrected(look, source, beside, kept, code):
    """make a look's files, or find those of a run before -> the folder they are in"""
    token = hashlib.sha256(code.encode())
    for path in [source / name for name in MODELS] + [p for name in ('again', 'pictures', 'joints') for p in sorted((beside / name / look).glob('*.npz'))]:
        token.update(sha(path).encode())
    ready = kept / token.hexdigest()[:32]
    if not ready.is_dir():
        both = correct(look, source, beside)
        with tempfile.TemporaryDirectory(dir=kept, prefix='.new-') as tmp:
            folder = Path(tmp) / 'look'
            folder.mkdir()
            for name, data in zip(MODELS, both):
                (folder / name).write_bytes(data)
            folder.rename(ready)
    return ready


def check(tree, looks):
    """every look is there and whole; say how many are those of the edition"""
    known, other = read(HERE / 'sums.json'), []
    require(set(known) == set(looks), 'sums.json is for other looks')
    require({p.relative_to(tree).as_posix() for p in tree.glob('*/*')} == {*looks, *(row['sub'] for row in letters.LETTERS)},
            'The tree does not hold the looks it should')
    for look in looks:
        both = hashlib.sha256()
        for name in MODELS:
            path = tree / look / name
            require(path.is_file(), f'{name} of {look} is missing')
            data = path.read_bytes()
            scene, effects, sections = struct.unpack_from('>3I', data)
            start = 0x40 + (scene + 31 & ~31) + (effects + 31 & ~31)
            require(sections == MOTIONS and start + 0xD0 * MOTIONS <= len(data) <= LIMIT and struct.unpack_from('>I', data, 0x40)[0] == scene,
                    f'{name} of {look} is not a whole model')
            both.update(data)
        if both.hexdigest()[:16] != known[look]:
            other.append(look)
    print(f'{len(looks)} looks:', 'all the same as in 11n' if not other else
          f'{len(looks) - len(other)} the same as in 11n, not {" ".join(other[:20])}{" ..." if len(other) > 20 else ""}', flush=True)


def make(ctx, tree, work):
    """the whole tree; `work`: an empty folder for what lies in between"""
    first = Path(ctx['stages']['newest-tree']) / 'tree'
    rows = {row['sub']: row for row in read(HERE.parent / 'newest-tree/looks.json')}
    apart = {row['sub'] for row in letters.LETTERS + [letters.GARCHOMP]}
    again = [look for look in read(HERE / 'motion/faints.json') if look not in apart]
    for name, table in (('faints', again), ('points', pointfix.LOOKS), ('sink', sink.TABLE), ('grain', grain.TABLE)):
        require(set(table) <= set(rows), f'{name}.json names looks that do not exist: {sorted(set(table) - set(rows))[:5]}')

    def convert(looks, folder, careful, before=(), after_expr=()):
        ground, expr, *others = PLUGINS
        convert_looks(ctx, looks, folder, paths=[HERE / 'motion'] + [HERE / 'paint'] * bool(before or after_expr),
                      plugins=(*before, *(('repoint', 'faints') if careful else (ground,)), expr, *after_expr, *others, 'pictures'))

    print(len(again), 'looks once more, with a faint of their own', flush=True)
    convert([dict(rows[look], pictures=True) if look in grain.TABLE else rows[look] for look in again], work / 'again', True)
    dotted = [look for look in grain.TABLE if look not in again]
    print(len(dotted), 'looks for their see-through pictures', flush=True)
    convert([dict(rows[look], pictures=True) for look in dotted], work / 'pictures', False)
    measured = [rows[look] for look, rule in sink.TABLE.items() if rule != 'floor']
    print(len(measured), 'looks for where they lie in their games', flush=True)
    convert_looks(ctx, measured, work / 'joints', plugins=('ground', 'joints'), paths=[HERE / 'motion'])

    kept = Path(ctx['parts']) / 'corrected'
    kept.mkdir(parents=True, exist_ok=True)
    look3d.prepare(work)
    code = ' '.join(map(sha, PASSES))
    source = {look: first / look for look in rows} | {look: work / 'again' / look for look in again}
    changed = [look for look in rows if look in pointfix.LOOKS or look in sink.TABLE or look in grain.TABLE]
    print(len(changed), 'looks changed as finished files', flush=True)
    with ProcessPoolExecutor(max_workers=max(1, int(ctx['jobs'])), mp_context=multiprocessing.get_context('spawn')) as pool:
        running = {pool.submit(corrected, look, source[look], work, kept, code): look for look in changed}
        for done, job in enumerate(as_completed(running), 1):
            source[running[job]] = job.result()
            if done % 200 == 0 or done == len(changed):
                print('Changed', done, 'of', len(changed), 'looks', flush=True)
    for look in rows:
        if look not in apart:
            for name in MODELS:
                clone(source[look] / name, tree / look / name)
    letters.build(tree, work, convert, sink.sink)
    check(tree, list(rows))


def build(ctx, dest):
    with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='corrections-') as work:
        make(ctx, Path(dest) / 'tree', Path(work))


if __name__ == '__main__':
    context = read(sys.argv[1])
    build(context, Path(context['dest']))
