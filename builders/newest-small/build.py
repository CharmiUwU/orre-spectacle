"""Three small packs: the shut eyes of whoever sleeps, the Substitute doll, and the red cloud over a giant."""
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
sys.path[:0] = [str(HERE), *(str(BUILDERS / name) for name in ('newest-tree', 'gmax-models', 'motion', 'z-body')), str(HERE.parents[1])]
from tools.common import clone, require, sha

GAMES = ('scarlet', 'za', 'arceus', 'sword')
PACKS = ('pokemon-newest.bin', 'pokemon-newest-forms.bin')
DOLL = {'sub': 'doll', 'game': 'scarlet', 'model': 'pm9999_00_00'}
# what each file comes to, and what that is (edition 11n's own table of shut eyes: 6669f3e714615ca2...)
KNOWN = {'dynamax-cloud.bin': ('bef22d1f5630b823aa24f12b5e50ac84a9d04aef0c44f0af3feb5f7bf58f4d8a', "edition 11n's file"),
         'substitute.pkx': ('61335fe838350e2a238979a0dfaf13dbc133536d81dc4a41bc409b17a45fd09b', "edition 11n's file"),
         'sleep-eyes.bin': ('14482765e5c7ebb66ed2b938d9a17da5b831e6b8a177e6b41c6482a18c32a6c3',
                            "edition 11n's table with the rows of Zeraora and Cyclizar for their models with attack motions, "
                            "and without its two for models that are in no pack any more")}


def origins():
    """{'SPEC-413-0': (game, model)} of the looks from the three newest games; the others have no blink like theirs"""
    looks = {row['sub']: row for row in json.loads((BUILDERS / 'newest-tree/looks.json').read_text(encoding='utf8'))}
    folders = json.loads((BUILDERS / 'newest-faces/rows.json').read_text(encoding='utf8'))
    found = {}
    for tag in ('SPEC', 'LOOK', 'FORM'):
        for row, folder in folders[tag].items():
            species, _, form = row.partition(':')
            look = looks.get(folder)
            if look and look['game'] in GAMES[:3]:
                found[f'{tag}-{species}-{form or 0}'] = look['game'], look['model']
    return found


def eyes(ctx, dest):
    import table
    packs = [Path(ctx['stages']['newest-rush']) / name for name in PACKS]
    for path in packs:
        require(path.is_file(), f'{path.name} is missing: newest-rush has to be built first')
    hand = {look: row for row in json.loads((HERE / 'by_hand.json').read_text(encoding='utf8')) for look in row['looks']}
    known = {look: origin for look, origin in origins().items() if 'own' not in hand.get(look, ())}
    dest.write_bytes(table.build(packs, known, hand, Path(ctx['parts']) / 'eyes', int(ctx['jobs'])))


def doll(ctx, dest):
    from looks import MODELS, PLUGINS, convert_looks
    import packs
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        convert_looks(ctx, [DOLL], Path(tmp), plugins=('doll_clips', *PLUGINS), paths=[HERE / 'plugins'])
        model, shiny = [Path(tmp) / DOLL['sub'] / name for name in MODELS]
        require(sha(model) == sha(shiny), 'The Substitute doll has a shiny look of its own')
        require(len(packs.reader(model.read_bytes()).joint_off) == 26, 'The Substitute doll has other joints')
        clone(model, dest)


def build(ctx, dest):
    dest.mkdir(parents=True, exist_ok=True)
    os.environ.update({'ROM_' + game: ctx[game] for game in GAMES}, SWORD_BIN=str(Path(ctx['sword']) / 'bin'))
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tools:
        runpy.run_path(str(BUILDERS / 'gmax-models/build.py'))['compile_tools'](ctx, Path(tools))
        import cloud
        (dest / 'dynamax-cloud.bin').write_bytes(cloud.make())
        eyes(ctx, dest / 'sleep-eyes.bin')
    doll(ctx, dest / 'substitute.pkx')
    for name, (known, what) in KNOWN.items():
        print(name, 'is' if sha(dest / name) == known else 'is not', what, flush=True)


if __name__ == '__main__':
    ctx = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(ctx, Path(ctx['dest']))
