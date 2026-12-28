"""Sword's own effects for what is common to all battles, and the clouds of Scarlet's Substitute.

attack-join appends the keys of this stage in four steps (merge.py), so they come as four groups:
common   conditions, stats, items, weather, terrain, traps (62 keys)        doll     the Substitute (5)
gmax-1   what three G-Max Moves do at a turn's end (3)                      gmax-2   Spectral Thief takes the target's stats (1)
Each is a folder with three files in the forms of the game, moves-table.bin, moves-fx.bin and moves-ptcl.bin, that hold only its own keys."""
from concurrent.futures import ProcessPoolExecutor
import json
import os
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
# the folders whose modules are used here, in the order in which they are searched
CODE = ('attack-common', 'attack-bake', 'attack-classic', 'attack-models', 'attack-sound', 'regular-audio', 'max-audio', 'voices', 'motion',
        'sword-data', 'gmax-models', 'particles')
sys.path[:0] = [str(HERE.parents[1]), *(str(HERE.parent / name) for name in CODE)]
from tools.common import require, sha

# keys, their sets of effects, camera tracks, rows in the table of moves
GROUPS = {'common': (62, 84, 8, 4), 'doll': (5, 7, 0, 0), 'gmax-1': (3, 4, 4, 3), 'gmax-2': (1, 4, 0, 1)}
SILENT = {'common-blocked', 'common-blocked-g', 'common-weather-ends', 'common-grassy-ends', 'common-misty-ends', 'common-electric-ends',
          'common-psychic-ends', 'common-doll-foot'}
# The files from which 11n was joined. Builds of vgmstream-cli round differently: with another one than the one used then, one sample
# in 3,000 is one step of 65,536 higher or lower.
KNOWN = {
    'common/moves-table.bin': '1ef05cf0d90cefddd9529300c6e5e7faa60345666e2b124bd36a7dd97c61d24a',
    'common/moves-fx.bin': '5b45900bc03b058286ede3fd500e29b1bbec37078f9db8c1af80cdde2acb363a',
    'common/moves-ptcl.bin': 'a78cad67c9ccd15b33c799334947a65e85824dce5c879d5177f39093bcc8b653',
    'doll/moves-table.bin': '590ccbdabd43389fd00b2f531018d3abbb99844ca5c5adbf97af59b1344e17b8',
    'doll/moves-fx.bin': 'b8ad6eafe60e730a0fef5a49f50e0992a8cc2363d6f229d1add4e6722b8eebca',
    'doll/moves-ptcl.bin': 'be65004fc94a1e49031983ba812cdc1b4f657a6329a8907a6d5028bbe1ff0d6a',
    'gmax-1/moves-table.bin': '26927bd650a29035f94cbd7e4aa64e9f79cf90db26b158616b7ec863ae89427f',
    'gmax-1/moves-fx.bin': '92b4ba7aeb55fdcf812024fff57c94771a347698daa01f4a8c11b5b12c90cc18',
    'gmax-1/moves-ptcl.bin': '9a3737583ea7a76f66cc650bb1b551880d723b288d40dfefa0777ac60c1d4f0e',
    'gmax-2/moves-table.bin': '80be80b943fe63c20e2edcba1c5b511334f95315560941c8abe3e05f4a16e44c',
    'gmax-2/moves-fx.bin': 'd2a9817c73e1e084743729ef3df53bd99c11b3f9d906cb3680e3b1d54ba37d5e',
    'gmax-2/moves-ptcl.bin': '96fcc025a5154d53ced6c3f32ecff042629c27d32086d5bb6492373c6c383b95'}


def check(folder, name):
    """a finished group, read back: every key has its effects, places, models and sounds"""
    import dmpl
    import dmxk
    from movefiles import read_sounds, read_table, text
    from section import Sec
    rows, _ = read_table(folder / 'moves-table.bin')
    sounds = read_sounds(folder / 'moves-fx.bin')
    pack = dmxk.load(folder / 'moves-ptcl.bin')
    keys, places = [k['name'] for k in pack['keys']], dmpl.read(pack['place'])
    found = len(keys), sum(len(p['sets']) for p in places.values()), sum(len(k['sched']) for k in pack['keys']), len(rows)
    require(found == GROUPS[name], f'{name}: keys, sets, camera tracks and rows are {found}, not {GROUPS[name]}')
    require(keys == list(places) == [k['name'] for k in Sec(pack['dmmd']).keys], f'{name}: the parts of the pack hold other keys')
    require({text(r[2]) for r in rows} == {k for k in keys if k.startswith('move-')}, f'{name}: the table holds other keys')
    heard = [(k, side) for k in keys if k not in SILENT for side in (0, 1)]
    require([(text(s[0]), s[1]) for s in sounds] == heard, f'{name}: the sounds are not those of its keys')
    for k in pack['keys']:
        sets = {dmxk.cstr(s['head'][:48]) for s in places[k['name']]['sets']}
        require(sets == set(dmxk.names(k['blob'])), f"{k['name']}: its places are those of other effects")


def build(ctx, dest):
    work, parts = Path(ctx['work']), Path(ctx['parts'])
    os.environ.update(ORRE_SWORD=str(ctx['sword']), ORRE_SEQ=str(work))        # (the second one is not read here)
    import movemodels
    movemodels.prepare(ctx, work / 'decoders')
    # (these read where the games and the decoders are)
    from kept import Kept
    import substitute
    import sword_keys
    import sword_mix
    kept = Kept(parts, [HERE.parent / name for name in CODE])
    tools, sequence = sword_mix.prepare(ctx['sword'], work)
    dest.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        os.environ['TMPDIR'] = tempfile.tempdir = tmp       # for the short-lived files of the readers, too
        with ProcessPoolExecutor(int(ctx['jobs']), initializer=sword_mix.start, initargs=(tools, sequence, tmp)) as pool:
            sword_keys.write(ctx, dest, kept, pool, Path(tmp))
        substitute.write(ctx, dest, kept, Path(tmp))
    kept.clean()
    for name in GROUPS:
        check(dest / name, name)
    other = [name for name, known in KNOWN.items() if sha(dest / name) != known]
    print('Common effects: all files have the bytes of 11n' if not other else 'Common effects: other bytes than in 11n: ' + ', '.join(other), flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
