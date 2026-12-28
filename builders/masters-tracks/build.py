"""mouths.bin, one file for all trainers of Pokemon Masters EX: how mouth and eyes move in every motion of a trainer in battle.

The motions are those of the games' own trainers, measured tick by tick: Ultra Sun's in the dances of the Z-Moves, Sword's in the Dynamax throw
and when they command, throw, laugh and speak. It does not depend on which trainers the player has chosen. About a minute."""
from concurrent.futures import ProcessPoolExecutor
import json
from multiprocessing import get_context
import os
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
sys.path[:0] = [str(HERE), *(str(BUILDERS / name) for name in ('z', 'z-body', 'max', 'gmax-models')), str(HERE.parents[1])]
from tools.common import require, sha

FILE, KNOWN = 'mouths.bin', '2b5abe8d87511c4a382b8a499cf28bccd7c68b1ab06232bd35e44f1b96fdd654'      # (the file of 11n)
CLIPS, ROWS = 82, 15814


def measured(ctx, pool):
    """what clips.made() needs"""
    import clips
    import dances
    import sources
    import trainers
    import zsource
    with zsource.rom3ds.Rom3DS(ctx['usum']) as zsource.cartridge:
        table = dances.table()
    dancing = [pool.submit(sources.dance, *row) for row in table]
    battle = {name: {clip: pool.submit(sources.battle, name, clip) for clip in (clips.CALM, *wanted)} for name, wanted in clips.MEASURED.items()}
    speaking = [pool.submit(sources.speaker, *row) for row in trainers.speakers()]
    dancing = [task.result() for task in dancing]
    print(f"Ultra Sun's trainers dance: {len(dancing)} clips", flush=True)
    battle = {name: {clip: task.result() for clip, task in tasks.items()} for name, tasks in battle.items()}
    speaking = [faces for task in speaking if (faces := task.result())]
    print(f"Sword's trainers command, throw and laugh: {len(battle)} of them; {len(speaking)} speak", flush=True)
    return [ticks for _, ticks in table], (dancing, battle, speaking)


def build(ctx, dest):
    sys.path.append(str(Path(ctx['launcher']) / 'scripts/3ds2pkx'))
    import clips
    import teeth
    import tracks
    dest.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='masters-tracks-') as tmp:
        # (no picture is read here, so the readers of Sword's models need no decoder)
        os.environ.update(ULTRA_SUN=str(ctx['usum']), SWORD_BIN=str(Path(ctx['sword']) / 'bin'), MAX_WORK=tmp, TEXDEC='')
        teeth.compiled(tmp)
        with ProcessPoolExecutor(int(ctx['jobs']), mp_context=get_context('spawn')) as pool:
            ticks, faces = measured(ctx, pool)
    (dest / FILE).write_bytes(clips.made(*faces).bytes())
    made = tracks.read((dest / FILE).read_bytes())
    count = len(made), sum(len(rows) for rows, _ in made.values())
    require(count == (CLIPS, ROWS), 'The mouths have %d clips with %d ticks in place of %d with %d' % (*count, CLIPS, ROWS))
    faults = tracks.faults(made, ticks)
    require(not faults, 'The clips of the mouths are not right: ' + '; '.join(faults))
    print(FILE, 'has the bytes of 11n' if sha(dest / FILE) == KNOWN else 'has other bytes than in 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
