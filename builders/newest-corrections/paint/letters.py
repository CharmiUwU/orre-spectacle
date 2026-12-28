"""Unown's letters after A as forms of their own, and Mega Garchomp with a lid that stays where it is."""
import json
from pathlib import Path
import shutil

from falls import give
from tools.common import require, sha

HERE = Path(__file__).resolve().parent
MODELS = ('model.pkx', 'model-shiny.pkx')
LETTERS = [{'sub': f'form/201-{n}', 'game': 'arceus', 'model': f'pm0201_{11 + n}_00'} for n in range(1, 28)]     # B to Z, ! and ?
GARCHOMP = {'sub': 'mega/445-1', 'game': 'za', 'model': 'pm0445_51_00'}
# K, N and V tear in the plain fall; the careful one keeps them whole
CAREFUL = ('form/201-10', 'form/201-13', 'form/201-21')


def build(tree, work, convert, sink):
    """write the 28 looks into `tree`; `convert` and `sink` are those of build.py"""
    plain, careful, low = (work / name for name in ('letters', 'letters-careful', 'letters-low'))
    print('Unown from B to ?, and Mega Garchomp', flush=True)
    convert(LETTERS, plain, False, before=('hover',), after_expr=('lids',))
    convert([row for row in LETTERS if row['sub'] in CAREFUL] + [GARCHOMP], careful, True,
            before=('hover',), after_expr=('lids',))
    for row in LETTERS:
        sink(plain / row['sub'], tree / row['sub'])
    for look in CAREFUL:
        sink(careful / look, low / look)
        for name in MODELS:
            path = tree / look / name
            path.write_bytes(give(path.read_bytes(), (low / look / name).read_bytes()))
    (tree / GARCHOMP['sub']).mkdir(parents=True, exist_ok=True)
    for name in MODELS:
        shutil.copyfile(careful / GARCHOMP['sub'] / name, tree / GARCHOMP['sub'] / name)
    check(tree)


def check(tree):
    """every look is there; say how many files are those of 11n"""
    known = json.loads((HERE / 'models.json').read_text())
    require(set(known) == {row['sub'] for row in LETTERS + [GARCHOMP]}, 'Wrong list of letters')
    same = 0
    for look, sums in known.items():
        for name, wanted in zip(MODELS, sums):
            path = tree / look / name
            require(path.is_file(), f'{look}/{name} was not made')
            same += sha(path) == wanted
    print(f'Unown and Mega Garchomp: {same} of {2 * len(known)} files are the same as in 11n', flush=True)
