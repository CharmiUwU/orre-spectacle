"""The effects of all ordinary moves anew from the files of Sword, Scarlet and Legends: Z-A, in the first edition's pack of effects."""
import json
import os
from pathlib import Path
import runpy
import shutil
import sys
import tempfile

HERE = Path(__file__).resolve().parent
FOLDERS = ('attack-bake', 'attack-classic', 'motion', 'gmax-models', 'sword-data')
sys.path[:0] = [*(str(HERE.parent / name) for name in FOLDERS), str(HERE.parents[1])]
from tools.common import require, sha  # noqa: E402

NAME = 'moves-ptcl.bin'
# what this edition was made with
KNOWN = {NAME: '11e3d8b5a36fd93d6705ec0909882f882e22f9d441dde4c57de71076e89a02ed'}
BAKED, STARTS, COUNTS = 785, 7200, dict(keys=910, pictures=1187, cameras=844)
FIRST = 'moves-ptcl-13.bin'
OLDER = ('keys.json', 'effects/deliver/placements-8.json', 'cameras/tracks.bin', 'cameras/tracks.json', 'models/attachments.json')


def everything(ctx, first, older):
    """stops when something to read is not there"""
    require(first.is_file(), 'The first edition\'s pack of effects is missing: ' + first.name)
    for name in OLDER:
        require((older / name).is_file(), 'The older moves lack ' + name)
    require((Path(ctx['sword']) / 'bin/archive/battle/effect').is_dir(), 'Sword has no battle effects in this folder.')
    for game, name in (('scarlet', 'Scarlet'), ('za', 'Legends: Z-A')):
        require((Path(ctx[game]) / 'arc/data.trpfs').is_file(), 'The files of %s are missing: arc/data.trpfs' % name)


def effect_files(first, older):
    """{key: its effect files, in their order}: the first edition's keys, then the older moves"""
    import dmxk
    import origins
    out = {}
    for k in first['keys']:
        n = origins.number(k['name'])
        if n is not None and n not in origins.PARTNER:
            out[k['name']] = dmxk.names(k['blob'])
    placed = json.loads((older / 'effects/deliver/placements-8.json').read_text())['keys']
    for key, v in placed.items():
        require(key not in out, 'The older move %s is in the first edition already.' % key)
        out[key] = sorted({s['pack'] for s in v['sets']})
    return out


def prepare(dest, placed, files, older, games):
    """what later.py needs from the games"""
    import ahead
    import dmpl
    import origins
    import scenes
    notes = []
    scripts = {key: [origins.script_name(key)] for key, packs in files.items() if not origins.is_scarlet(packs)}
    scripts.update({k['key']: [name for name, _ in k['parts']] for k in json.loads((older / 'keys.json').read_text())})
    newest, starts = ahead.newest(placed, scripts, scenes.Scenes(*games), notes), ahead.starts()
    require(len(newest) == len(files), 'There are new places for %d moves, not for %d.' % (len(newest), len(files)))
    require(sum(map(len, starts.values())) == STARTS, 'Sword\'s scripts start %d effects, not %d. Check its revision.' %
            (sum(map(len, starts.values())), STARTS))
    dest.mkdir()
    (dest / 'places.bin').write_bytes(dmpl.write(newest))
    (dest / 'starts.json').write_text(json.dumps(starts))
    return notes


def build(ctx, dest):
    parts, older = Path(ctx['parts']), Path(ctx['stages']['attack-classic'])
    base = Path(ctx['stages']['11g-effects']) / FIRST
    everything(ctx, base, older)
    os.environ.update(ORRE_SWORD=ctx['sword'], ORRE_SEQ=ctx['work'])
    games = (ctx['scarlet'], ctx['za'])
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        runpy.run_path(str(HERE.parent / 'gmax-models/build.py'))['compile_tools'](ctx, Path(tmp))
        import bakeall
        import check_pack
        import dmpl
        import dmxk
        import fill
        pack = dmxk.load(base)
        packs = effect_files(pack, older)
        require(len(packs) == BAKED, 'There are %d ordinary moves to make, not %d.' % (len(packs), BAKED))
        files = bakeall.all_files(packs, parts / 'effects', games, int(ctx['jobs']))
        notes = fill.fill(pack, files, older)
        dest.mkdir(parents=True)
        dmxk.store(dest / NAME, pack)
        print('%s: %d MB' % (NAME, (dest / NAME).stat().st_size >> 20), flush=True)
        notes += prepare(dest / 'later', dmpl.read(pack['place']), packs, older, games)
    for note in notes:
        print('A place that is only nearly the script\'s: ' + note, flush=True)
    found = check_pack.check(dest / NAME)
    require({k: found[k] for k in COUNTS} == COUNTS, 'The pack holds %s.' % found)
    for name, known in KNOWN.items():
        print('%s: %s' % (name, 'the same as in this edition' if sha(dest / name) == known else 'NOT the same as in this edition'), flush=True)
    shutil.rmtree(parts / 'effects')


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
