"""The Gigantamax models of edition 11n: edition 11g's, corrected and completed from Pokemon Sword's own files.

    <dest>/<species row>-<form>/model.pkx, model-shiny.pkx      35 folders, numbered as in the add-on pack"""
from concurrent.futures import ProcessPoolExecutor, as_completed
import hashlib
import json
import multiprocessing
import os
from pathlib import Path
import runpy
import signal
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
FOLDERS = 'newest-tree/plugins', 'newest-tree', 'gmax-models', 'z-body'
sys.path[:0] = [str(HERE), *(str(BUILDERS / name) for name in FOLDERS), str(BUILDERS.parent)]
from tools.common import PINS, clone, require, sha

MODELS = 'model.pkx', 'model-shiny.pkx'
USED = ('newest-tree/plugins/swordfix.py', 'newest-tree/visibility.py', 'newest-tree/skin3.c', 'gmax-models/*',
        'z-body/hsd_read.py', 'z-body/model.py', 'z-body/measure.py')
CLOUD = 27                             # (puffs of the red cloud round a giant: the parts with a picture of 4x4 texels)
MOTIONS = 5                            # (the least a giant has: the idle, two attacks, the hurt, the faint)


def first_giants(path):
    """{'species row-form': (model, shiny model)} out of edition 11g's pack of giants"""
    data, at, out = path.read_bytes(), 16, {}

    def u32(at):
        return struct.unpack_from('>I', data, at)[0]
    require(data[:4] == b'CPKM', f'{path.name} is not a pack of models')
    while at + 8 <= len(data):
        tag, end, row = data[at:at + 4], at + 8 + u32(at + 4), at + 12
        for _ in range(u32(at + 8) if tag == b'FORM' else 0):
            name, row = '%d-%d' % struct.unpack_from('>2H', data, row), row + 4
            models = []
            for _model in MODELS:
                models.append(data[row + 4:row + 4 + u32(row)])
                row += 4 + (u32(row) + 3 & ~3)
            out[name] = tuple(models)
        at = end + 3 & ~3
    return out


def prepare(ctx, folder):
    """the tools the converter calls, and where it finds the game"""
    os.environ.update(SKIN_SIZE='auto', SWORD_BIN=str(Path(ctx['sword']) / 'bin'), NEWEST_TOOLS=str(folder), TMPDIR=str(folder))
    tempfile.tempdir = None                              # (temporary files in the work folder)
    runpy.run_path(str(BUILDERS / 'gmax-models/build.py'))['compile_tools'](ctx, folder)
    subprocess.run(['cc', '-O2', '-o', folder / 'skin3', BUILDERS / 'newest-tree/skin3.c', '-lm'], check=True)


def make(start, how, shiny, ready):
    """one model, checked; it appears as `ready` when it is finished"""
    from convert import convert
    from rig import Look
    model = convert(start, how, shiny)
    look = Look(model)
    small = [m for m in look.model.meshes for t in look.model.materials[m.material].textures[:1]
             if t.image is not None and (look.model.images[t.image].width, look.model.images[t.image].height) == (4, 4)]
    require(len(small) == CLOUD, f'{len(small)} puffs of its cloud, not {CLOUD}')
    require(len(look.model.animations) >= MOTIONS, 'it lacks a motion')
    require(model[8:12] == start[8:12] and len(model) >= len(start), 'its table of actions is not whole')
    ready.with_suffix('.new').write_bytes(model)
    ready.with_suffix('.new').rename(ready)


def convert_all(wanted, jobs):
    """wanted: {(row, shiny): what make() takes}"""
    # (on Ctrl-C the workers end at once: else they go on with the models that wait, and the temporary folder is left behind)
    with ProcessPoolExecutor(max_workers=jobs, mp_context=multiprocessing.get_context('spawn'),
                             initializer=signal.signal, initargs=(signal.SIGINT, signal.SIG_DFL)) as pool:
        running = {pool.submit(make, *how): key for key, how in wanted.items()}
        for done, job in enumerate(as_completed(running), 1):
            (name, shiny), wrong = running[job], job.exception()
            if wrong:
                pool.shutdown(cancel_futures=True)
            require(not wrong, f'{MODELS[shiny]} of {name} could not be made: {type(wrong).__name__}: {wrong}')
            if done % 10 == 0 or done == len(wanted):
                print('Converted', done, 'of', len(wanted), 'models', flush=True)


def code():
    """what the converter's own files come to"""
    digest = hashlib.sha256(json.dumps(PINS, sort_keys=True).encode())
    files = [p for p in HERE.glob('*.py') if p.name != 'build.py']
    for pattern in USED:
        found = [p for p in BUILDERS.glob(pattern) if p.is_file()]
        require(found, f'builders/{pattern} is missing')
        files += found
    for path in sorted(files):
        digest.update(f'{path.relative_to(BUILDERS)} {sha(path)}\n'.encode())
    return digest


def build(ctx, dest):
    giants, sums = (json.loads((HERE / name).read_text(encoding='utf8')) for name in ('giants.json', 'sums.json'))
    start = first_giants(Path(ctx['stages']['11g-max']) / 'gigantamax-3.bin')
    require(set(start) == set(giants), 'Edition 11g has other giants than expected')
    kept, digest, ready = Path(ctx['parts']), code(), {}
    for name, how in giants.items():
        if 'same' not in how:
            game = sha(Path(ctx['sword']) / 'bin/archive/pokemon' / (how['sword'] + '.gfpak'))
            for shiny, model in enumerate(start[name]):
                own = digest.copy()
                own.update(json.dumps([how, shiny, game, hashlib.sha256(model).hexdigest()], sort_keys=True).encode())
                ready[name, shiny] = kept / f'{name}{"-shiny" * shiny}-{own.hexdigest()[:32]}.pkx'
    waiting = [key for key, path in ready.items() if not path.is_file()]
    print(f'{len(ready)} models, {len(ready) - len(waiting)} of them are there already', flush=True)
    if waiting:
        with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='giants-') as tmp:
            prepare(ctx, Path(tmp))
            convert_all({key: (start[key[0]][key[1]], giants[key[0]], bool(key[1]), ready[key]) for key in waiting}, int(ctx['jobs']))
    other = []
    for name, how in giants.items():
        source = how.get('same', name)
        for shiny, model in enumerate(MODELS):
            clone(ready[source, shiny], dest / name / model)
            if sha(dest / name / model) != sums[source][shiny]:
                other.append(f'{name}/{model}')
    require(sum(1 for p in dest.rglob('*') if p.is_file()) == len(MODELS) * len(giants), 'The folder of giants is not complete')
    print(f'{len(giants)} giants:', 'not the same as in 11n: ' + ', '.join(other) if other else 'the same as in 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
