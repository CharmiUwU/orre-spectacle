"""The Max and G-Max Moves, a giant's entrance and its return, from Sword's own battle scripts: effects, places, models and screen commands,
put into the pack of all move effects."""
import json
import os
from pathlib import Path
import shutil
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), *(str(HERE.parent / name) for name in ('attack-max', 'attack-bake', 'attack-classic', 'attack-models'))]
from tools.common import require, sha  # noqa: E402

NAME = 'moves-ptcl.bin'
NEEDED = {'attack-bake': (NAME,), 'attack-models': ('models.dmmd',), 'attack-classic': ('models/classic.dmmd', 'keys.json')}
BAKED, MODEL_KEYS, MODELS = 109, 909, 205
COUNTS = {'keys': 911, 'pictures': 1052, 'cameras': 844, 'records': 23249, 'places': 5224, 'places of models': 106}
# What becomes this edition's pack, byte for byte, in builders/attack-join. The file used then was not this one: it still had older places of some
# ordinary moves, which attack-join replaces, and places that nothing led to
KNOWN = 'bc9c4a3fc9812cef004c6cdb22c784c2c402bfd1d7cf3d9d69043d0cb8548bae'


def complete(stages):
    """stops when something to read is not there"""
    from maxscript import KEYS
    import script
    for stage, names in NEEDED.items():
        for name in names:
            require((Path(stages[stage]) / name).is_file(), 'The stage %s has not left %s.' % (stage, name))
    lost = {*KEYS.values()} - {*script.names()}
    require(not lost, 'Sword has no battle script ' + ', '.join(sorted(lost)))


def models(stages):
    """the section of the move models: Sword's newer moves, then the older ones with what their scripts do to the stage, then the Max Moves"""
    import choice
    import maxmodels
    import maxscreen
    import screens
    from section import Sec, load_section, write_section
    older = Path(stages['attack-classic'])
    sec = maxmodels.joined(Sec(load_section(Path(stages['attack-models']) / 'models.dmmd')), Sec(load_section(older / 'models/classic.dmmd')))
    screens.stage(sec, screens.Source(older=(json.loads((older / 'keys.json').read_text()), choice)))
    return maxscreen.section(maxmodels.section(write_section(sec)))


def build(ctx, dest):
    parts, stages = Path(ctx['parts']), ctx['stages']
    os.environ['ORRE_SWORD'] = str(ctx['sword'])
    complete(stages)
    import movemodels
    movemodels.prepare(ctx, parts / 'tools')
    import check_pack
    import maxeffects
    import maxmerge
    from section import Sec
    files = maxeffects.effects(parts / 'effects', int(ctx['jobs']))
    require(len(files) == BAKED, 'Sword\'s scripts of the Max Moves give %d sets of effects, not %d.' % (len(files), BAKED))
    section = models(stages)
    sec = Sec(section)
    found = sec.nm, len(sec.keys)
    require(found == (MODELS, MODEL_KEYS), 'There are %d move models for %d keys, not %d for %d.' % (*found, MODELS, MODEL_KEYS))
    print('Models of the Max and G-Max Moves: %d of %d' % (sum('@' in sec.name(i) for i in range(sec.nm)), sec.nm), flush=True)
    dest.mkdir(parents=True)
    maxmerge.merge(Path(stages['attack-bake']) / NAME, files, section, dest / NAME)
    count = check_pack.check(dest / NAME)
    require(count.items() >= COUNTS.items(), 'The pack of effects holds %s, not %s.' % (count, COUNTS))
    print('%s: %s' % (NAME, 'the same as in this edition' if sha(dest / NAME) == KNOWN else 'NOT the same as in this edition'), flush=True)
    shutil.rmtree(parts / 'effects')


if __name__ == '__main__':
    job = json.loads(Path(sys.argv[1]).read_text())
    build(job, Path(job['dest']))
