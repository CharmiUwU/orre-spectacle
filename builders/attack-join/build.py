"""Joins what the other stages made into the four files of the attacks.

moves-table.bin     a row for every move
moves-fx.bin        the sounds
moves-ptcl.bin      effects, pictures, places, cameras and models
zfx-ordinary.bin    the effects of Ultra Sun: Z-Moves and ordinary moves

The steps follow each other. Each one takes the newest version of these files and leaves a new one of those that it changes."""
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
from multiprocessing import get_context
from pathlib import Path
import shutil
import sys

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
sys.path[:0] = [str(HERE), str(HERE.parents[1])]
from tools.common import clone, files, require, sha
from tools.stages import folders

TABLE, SOUNDS, PACK, BANK = 'moves-table.bin', 'moves-fx.bin', 'moves-ptcl.bin', 'zfx-ordinary.bin'
FIRST = {TABLE: 'attack-sound', SOUNDS: 'attack-sound', PACK: 'attack-max', BANK: 'z-newest'}
# the files of 11n
KNOWN = {
    TABLE: '032c4972871cdeccf4f8992024ecfcdd12cfc2a54fbb5a4a2d4b01c962865d8b',
    SOUNDS: '7fd1e34a46f1e882448b1bad9e9ee7ab38a2eb1c44167289ebfa035a906199a3',
    PACK: 'de7b3112991fbec706716f04bc0eb92dc3902bf6cbe1aea7dc988504b7a9629d',
    BANK: 'f5ade6a5e8ffc5a4453d6ffba58f21139e8b839e4cc21100149ab048d388c5d9',
}


def use(*names):
    sys.path[:0] = [str(BUILDERS / name) for name in names]


def made(ctx, name):
    return Path(ctx['stages'][name])


# Every step: old = {name: the newest version of the file}, new = the folder for what the step makes.

def places(ctx, old, new):
    """places, sizes and ends of the sets as the newest reading of the scripts has them"""
    use('attack-bake')
    import later
    later.places(old[PACK], new / PACK, made(ctx, 'attack-bake'))


def passes(ctx, old, new):
    """the drawing pass that a script gives to a whole set"""
    use('attack-bake')
    import later
    later.sets(old[PACK], new / PACK, made(ctx, 'attack-bake'))


def group(name, ctx, old, new):
    use('attack-common')
    from merge import merge
    merge(made(ctx, 'attack-common') / name, *(old[key] for key in (TABLE, SOUNDS, PACK)), *(new / key for key in (TABLE, SOUNDS, PACK)))


def common(ctx, old, new):
    """conditions, stats, weather, floors, traps"""
    group('common', ctx, old, new)


def ultra_sun(ctx, old, new):
    """the older moves that Ultra Sun shows better"""
    use('attack-usum')
    import merge_usum
    own = made(ctx, 'attack-usum')
    merge_usum.table(old[TABLE], own / 'table-classic.bin', new / TABLE)
    merge_usum.sounds(old[SOUNDS], own / 'fx-classic.bin', new / SOUNDS)
    merge_usum.particles(old[PACK], own / 'ptcl-classic.bin', new / PACK)
    merge_usum.bank(old[BANK], own / 'zfx-classic.bin', new / BANK)


def reach(ctx, old, new):
    """models that reach from one Pokemon to the other or lie round a body, and the clubs of Ivy Cudgel's masks: measured in the finished pack"""
    use('attack-models')
    import movemodels
    movemodels.prepare(ctx, new / 'tools')
    import reach
    reach.put(old[PACK], new / PACK)


def begun(ctx, old, new):
    """sets that are in full swing already when their shot begins"""
    use('attack-bake')
    import later
    later.begun(old[PACK], new / PACK, made(ctx, 'attack-bake'))


def single_moves(ctx, old, new):
    import corrections
    corrections.apply(old[PACK], new / PACK)


def levels(ctx, old, new):
    """Sword's sounds as loud as the others, no sound cut off"""
    use('attack-sound')
    import soundfix
    soundfix.fix(old[SOUNDS], new / SOUNDS, old[TABLE])


def blows(ctx, old, new):
    """the three sounds of a blow"""
    use('attack-sound')
    import hits
    hits.add(old[SOUNDS], new / SOUNDS, made(ctx, 'attack-sound') / 'hits.bin')


def substitute(ctx, old, new):
    group('doll', ctx, old, new)


def left_behind(ctx, old, new):
    """what three G-Max Moves leave on the field"""
    group('gmax-1', ctx, old, new)


def spectral_thief(ctx, old, new):
    group('gmax-2', ctx, old, new)


def bank(ctx, old, new):
    """the last steps on the joined bank: order and birth of particles, fields, cloth, cuts"""
    use('z-newest')
    import finish
    finish.finish(ctx, old[BANK], new / BANK)


STEPS = [places, passes, common, ultra_sun, reach, begun, single_moves, levels, blows, substitute, left_behind, spectral_thief, bank]


def look(folder):
    from checks import check
    check(folder)


def alone(function, *values):
    """run a function in a process of its own: the folders of the stages have modules of the same names"""
    with ProcessPoolExecutor(1, mp_context=get_context('spawn')) as pool:
        pool.submit(function, *values).result()


def token(ctx):
    """changes with the converters and with everything that the other stages hand over"""
    digest = hashlib.sha256()
    for folder in [BUILDERS / name for name in folders(HERE.name)] + [Path(ctx['stages'][name]) for name in sorted(ctx['stages'])]:
        for rel, path in files(folder):
            if '__pycache__' not in rel:
                digest.update(f'{folder.name}/{rel} {sha(path)}\n'.encode())
    return digest.hexdigest()[:16]


def build(ctx, dest):
    newest = {name: made(ctx, stage) / name for name, stage in FIRST.items()}
    for path in newest.values():
        require(path.is_file(), f'{path.name} of an earlier stage is missing')
    parts = Path(ctx['parts']) / token(ctx)
    for old in Path(ctx['parts']).iterdir():
        if old != parts and old.is_dir():
            shutil.rmtree(old)
    # a finished step keeps its files until a later one has made newer ones: a run after a stop goes on there
    for number, step in enumerate(STEPS):
        done = parts / f'{number:02}-{step.__name__}'
        if not done.is_dir():
            fresh = parts / 'unfinished'
            shutil.rmtree(fresh, ignore_errors=True)
            fresh.mkdir(parents=True)
            alone(step, ctx, newest, fresh)
            fresh.rename(done)
        for name in newest:
            if (done / name).is_file():
                if newest[name].is_relative_to(parts):
                    newest[name].unlink(missing_ok=True)
                newest[name] = done / name
    dest.mkdir(parents=True)
    for name, path in newest.items():
        clone(path, dest / name)
    alone(look, dest)
    shutil.rmtree(parts)
    for name, known in KNOWN.items():
        print(name, 'has the bytes of 11n' if sha(dest / name) == known else 'differs from the file of 11n in its bytes', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
