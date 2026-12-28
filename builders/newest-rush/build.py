"""The rush of Legends: Z-A in the packs of the newest battle models, and the tables that say which motion a look makes a move with.

Legends: Z-A shows physical moves with two motions, a blow on the spot and a rush at the target. The looks from it have the blow
alone. Some of them are converted once more, with the rush (plugins/rush.py), and get it as their second blow; everything else in
the packs stays as newest-roster made it. rushes.json has what was chosen and measured:

  rush      turned: the look's own blow turns the face away from the target. The rush is for every blow but one with the tail
            body: for the moves of the whole body. moves: for those that Legends: Z-A itself shows with it
  moments   frames of the wind-up and the hit, where the face is on the target at another moment than usual
  whole     looks whose meshes or eye sheets have no place for something that the rush shows: taken as they are converted, some
            with the faint of the finished look (faint)
  held      how many frames an expression may be missing, where that is more than two
  bare      only the joints move: its model in the packs is divided in another way
  straight  looks with two blows or two shots of which only this one keeps the face on the target
  sword     a model's row in Sword's own table of motions

    <dest>/pokemon-newest.bin, pokemon-newest-forms.bin
    <dest>/attackpicks.inc      which moves each look makes with its second blow or shot (picks.py)
    <dest>/attackkinds.inc      what each move is made with (kinds.py)
    <dest>/attackrushes.inc     the moves that Legends: Z-A shows with the rush
    <dest>/places.json          where the tables belong in the game source"""
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
import multiprocessing
from pathlib import Path
import runpy
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
FOLDERS = 'newest-roster', 'newest-faces', 'newest-corrections', 'newest-tree', 'z-body', 'gmax-models', 'motion'
sys.path[:0] = [str(HERE), *(str(BUILDERS / name) for name in FOLDERS), str(BUILDERS.parent)]
from looks import PLUGINS, convert_looks
from tools.common import require

PACKS = 'pokemon-newest.bin', 'pokemon-newest-forms.bin'
# a look that is not in the tree, because newest-primals makes it
PRIMAL = {'sub': 'form/383-1', 'national': 383, 'name': 'Primal Groudon', 'game': 'za', 'model': 'pm0383_51_00'}
KNOWN = {'attackpicks.inc': 'fa3fd883a0307460b5885db60b66fe094e0705cbe64c74aa4dc4d96bcd559793',
         'attackkinds.inc': 'b2fcb6f675c0ce656cb86ba195523e51404ffd1c13ece19cc3935a6a5522a1c9',
         'attackrushes.inc': '2e470f0088d705dadc82040b101a666b013440662ac483cf575070fa1b03e34c',
         'the models with the rush': '1f04dea85ca1ba428dd15aefb1ee975f5e2bdb4db18bf39a034a3149481511a3'}


def finished(ctx, stage, name):
    """a file of an earlier stage"""
    path = Path(ctx['stages'][stage]) / name
    require(path.is_file(), f'{name} is missing: the stage {stage} has to be built first')
    return path


def build(ctx, dest):
    # (not at the top: the converter's workers load this file, too, and one of its own modules has the name of one of newest-roster)
    import fitting
    import look3d
    from pack import Pack
    import packs
    from rows import Rows
    import tables
    choices = json.loads((HERE / 'rushes.json').read_text(encoding='utf8'))
    tree = {row['sub']: row for row in [*json.loads((BUILDERS / 'newest-tree/looks.json').read_text(encoding='utf8')), PRIMAL]}
    rows = Rows()
    names = {**rows.folder, **rows.kept}
    rush = [look for looks in choices['rush'].values() for look in looks]
    require(set(rush) <= tree.keys() & set(names.values()), 'rushes.json names a look that is in no pack')
    old = [Pack(finished(ctx, 'newest-roster', name)) for name in PACKS]
    tracks = finished(ctx, 'move-tables', 'xd_move_tracks.inc').read_text()
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='rush-') as tmp:
        tmp = Path(tmp)
        runpy.run_path(str(BUILDERS / 'gmax-models/build.py'))['compile_tools'](ctx, tmp)
        look3d.prepare(tmp)
        print('Tables of the attacks', flush=True)
        found = tables.write(ctx, dest, old, names, {look: (row['game'], row['model']) for look, row in tree.items()}, choices, tracks)
        print(len(rush), 'looks once more, with the rush', flush=True)
        convert_looks(ctx, [tree[look] for look in rush], tmp / 'looks', plugins=(*PLUGINS, 'rush'), paths=[HERE / 'plugins'])
        jobs = {row: (str(tmp / 'looks' / look), fitting.settings(choices, look)) for row, look in names.items() if look in rush}
        print('Writing the packs', flush=True)
        with ProcessPoolExecutor(max_workers=int(ctx['jobs']), mp_context=multiprocessing.get_context('spawn')) as pool:
            for name, pack in zip(PACKS, old):
                packs.write(pack, dest / name, jobs, pool, 4 * int(ctx['jobs']))
    sums = sorted(line for name, pack in zip(PACKS, old) for line in packs.check(pack, dest / name, jobs))
    require(len(sums) == packs.ROWS, f'{len(sums)} rows have the rush, not {packs.ROWS}')
    found['the models with the rush'] = hashlib.sha256('\n'.join(sums).encode()).hexdigest()
    other = [name for name, known in KNOWN.items() if found[name] != known]
    print('Not as in edition 11n: ' + ', '.join(other) if other else 'The models with the rush and the numbers of the tables are as in edition 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
