"""Trainers of Pokemon Masters EX, the first of four steps: a clean model for each trainer of the player's list.

The collection has a folder for each trainer: a .pmx file with its pictures. mended.py reads it and mends what is wrong or in the way in a
battle, glb.py writes it with the trainer's own skeleton, weights, normals and pictures, in the parts the game draws:

    <dest>/trainers/<name>/model.glb

What all four steps share is here too: the names (ids.json), the player's list (lists.py, trainers.txt) and the keeping of finished
trainers (keep.py). About a second for each trainer."""
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1])]
from glb import check, write
from keep import convert, deliver
from lists import chosen
from mended import folders, read
from tools.common import require

FILE = 'model.glb'


def make(ctx, name, folder):
    write(read(ctx, name), folder / FILE)
    check(folder / FILE)


def build(ctx, dest):
    names = chosen(ctx)
    deliver(convert(ctx, 'masters-source', names, lambda name: folders(ctx, name), make), dest)
    missing = [name for name in names if not (dest / 'trainers' / name / FILE).is_file()]
    require(not missing, f'No model came out for {", ".join(missing[:5])}.')
    size = sum((dest / 'trainers' / name / FILE).stat().st_size for name in names)
    print(f'{len(names)} trainers, {size / 1e6:.0f} MB', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
