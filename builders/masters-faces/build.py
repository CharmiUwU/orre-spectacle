"""What the faces of the player's trainers can do.

For each of them two portraits for the screens before and after a battle (faces.bin), the other eyes and brows of its face (eyes.bin), and how
its mouth moves (lips.bin). Not every trainer has the last two: a mouth may be covered, eyes may be painted shut, a costume may have no face."""
import json
from pathlib import Path
import re
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / 'masters-source'), str(HERE.parents[1])]
from tools.common import require, sha

from card import card
from figure import Figure, Pose
from keep import convert, deliver
from lists import body, chosen
from mended import folders, read
from parts import Parts
from portrait import portrait

FILES = FACES, EYES, LIPS = 'faces.bin', 'eyes.bin', 'lips.bin'


def models(ctx, name):
    """the source model as .glb and the battle model"""
    source, battle = (Path(ctx['stages'][stage]) / 'trainers' / name for stage in ('masters-source', 'masters-models'))
    return [source / 'model.glb', battle / 'battle.pkx']


def make(ctx, name, folder):
    tables = subprocess.run(['node', HERE / 'trainer.cjs', ctx['launcher'], *models(ctx, name), body(name), folder],
                            capture_output=True, encoding='utf8')
    if tables.returncode:
        error = re.search(r'^\w*Error: (.*)', tables.stderr, re.M)
        raise ValueError(error[1] if error else tables.stderr)
    source = read(ctx, name)
    figure, pose = Figure(source, Parts(source).whole), Pose(**json.loads(tables.stdout))
    right, left = (portrait(figure, pose, way) for way in (1, -1))
    (folder / FACES).write_bytes(card(right, left))


def whole(file, data):
    """has it the form that the game reads?"""
    if file == FACES:
        return data[:4] == b'WFAC' and len(data) == 3902208
    joints, parts = struct.unpack_from('<2i', data, 8)
    if file == EYES:
        count, = struct.unpack_from('<i', data, 16)
        return data[:8] == b'MEYE\2\0\0\0' and 0 < count <= parts and len(data) == 76 + 8 * count
    return data[:8] == b'MLIP\1\0\0\0' and 0 < parts <= min(24, joints) and len(data) == 20 + 200 * parts


def check(places):
    """Every trainer has the files it has to have, and they are whole. known.json: for each trainer the first twelve digits of the SHA-256
    of its files, or null where it has no such file. They are those of edition 11n, except that the portraits show the arms in the calmer
    rest that masters-models gives them, and that heads without a face have portraits too."""
    known, made, other = json.loads((HERE / 'known.json').read_text()), {}, []
    for name, place in places.items():
        made[name] = [file for file in FILES if (place / file).is_file()]
        for file, digits in zip(FILES, known[name]):
            require(file in made[name] or not digits, f'{name}: {file} is missing.')
            require(digits or file not in made[name], f'{name}: there should be no {file}.')
            if digits:
                require(whole(file, (place / file).read_bytes()), f'{name}: {file} is damaged.')
                if sha(place / file)[:12] != digits:
                    other.append(f'{name}/{file}')
    portraits, blink, lips = (sum(file in files for files in made.values()) for file in FILES)
    print(f'{len(made)} trainers: {portraits} have portraits, {blink} blink, {lips} move their lips.',
          f'{len(other)} files have other bytes than the known ones, first {other[0]}' if other else
          'All files are the known ones.', flush=True)


def build(ctx, dest):
    names = chosen(ctx)
    for name in names:
        for path in models(ctx, name):
            require(path.is_file(), f'{name}: there is no {path.name}.')
    places = convert(ctx, 'masters-faces', names, lambda name: models(ctx, name) + folders(ctx, name), make, others=('masters-source',))
    check(places)
    deliver(places, dest)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
