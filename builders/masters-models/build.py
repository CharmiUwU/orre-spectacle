"""Trainers of Pokemon Masters EX, the second of four steps: each trainer as the game shows it in a battle.

    <dest>/trainers/<name>/battle.pkx     the model with the battle motions of one of XD's heroes
    <dest>/trainers/<name>/dance.bin      how the game moves it itself, in the dances of the Z-Moves and in the Dynamax throw
    <dest>/trainers/<name>/fingers.bin    the hands in those
    <dest>/trainers/<name>/cloth.bin      a skirt or coat that is laid over the legs, only for those who wear one
    <dest>/hands.bin                      how the fingers move in those dances and in the throw, one file for all

kit.py makes what all trainers have in common, in half a minute; then trainer.cjs takes two to ten seconds for each."""
from concurrent.futures import ProcessPoolExecutor
import json
from multiprocessing import get_context
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
sys.path[:0] = [str(HERE), str(BUILDERS / 'masters-source'), str(BUILDERS / 'z-body'), str(HERE.parents[1])]
import finished
import kit
from keep import convert, deliver
from lists import body, chosen
from tools.common import require, sha

HANDS = 'hands.bin'
KNOWN = 'dedffc2f9fd62853dfb26901c4f48bcdafb30d45e17375527e11680f857d9844'      # SHA-256 of that file in 11n


def make(ctx, name, folder):
    glb = Path(ctx['models']) / name / 'model.glb'
    run = subprocess.run(['node', HERE / 'trainer.cjs', glb, body(name), folder], env=dict(os.environ, MASTERS_KIT=ctx['kit']),
                         stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    require(run.returncode == 0, next((line for line in run.stderr.splitlines() if 'Error: ' in line), run.stderr[-300:]))
    with glb.open('rb') as stream:
        header = json.loads(stream.read(struct.unpack('<12xI4x', stream.read(20))[0]))
    finished.check(folder, len(header['skins'][0]['joints']) + 2, bool(header['asset'].get('extras', {}).get('gown')))


def build(ctx, dest):
    dest.mkdir(parents=True)
    models = Path(ctx['stages']['masters-source']) / 'trainers'
    common = Path(ctx['parts']) / 'kit'
    shutil.rmtree(common, ignore_errors=True)                      # (left by a run that was stopped)
    with ProcessPoolExecutor(1, mp_context=get_context('spawn')) as pool:
        pool.submit(kit.make, ctx, common, dest / HANDS).result()
    finished.hands(dest / HANDS)
    print(HANDS, 'has the bytes of 11n' if sha(dest / HANDS) == KNOWN else 'has other bytes than in 11n', flush=True)

    def sources(name):
        return [models / name / 'model.glb', common / f'{body(name)}.pkx', common / 'wes.pkx', common / 'hand-shapes.json']
    names = chosen(ctx)
    deliver(convert(dict(ctx, kit=str(common), models=str(models)), 'masters-models', names, sources, make, others=('masters-source',)), dest)
    size = sum(path.stat().st_size for path in (dest / 'trainers').rglob('*') if path.is_file())
    print(f'{len(names)} trainers, {size / 1e6:.0f} MB', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
