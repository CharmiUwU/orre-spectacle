"""The newest look of every Pokemon and form: 1,460 models out of Legends: Z-A, Scarlet, Legends: Arceus, Sword and Ultra Sun,
in this order of preference. looks.json says which game each comes from.

    <dest>/tree/<kind>/<number>[-<form>]/model.pkx, model-shiny.pkx      kind: base, female, form, mega; number: the National Pokedex'
    <dest>/targets.json                                                  the list, for the stages behind this one"""
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1])]
from looks import MODELS, convert_looks
from tools.common import require, write_json

KINDS = {'base': 1025, 'female': 99, 'form': 239, 'mega': 97}
LIMIT = 12 << 20                                                     # (as large as one model may be)
MOTIONS = 17                                                         # (what the engine plays: waits, attacks, hits, the faint)
SUM = 'a824ce0ba1ee7948fa045be0d0cb599ee1a4b9e572b4b8c2348a95b38158f1a0'      # (of 11n's looks before its corrections)


def check(tree, rows):
    """every look as the engine reads it: both files, each with a scene and a section for every motion -> their common sum"""
    digest = hashlib.sha256()
    for row in rows:
        for name in MODELS:
            path = tree / row['sub'] / name
            require(path.is_file(), f"{name} of {row['sub']} is missing")
            data = path.read_bytes()
            scene, effects, sections = struct.unpack_from('>3I', data)
            start = 0x40 + (scene + 31 & ~31) + (effects + 31 & ~31)
            require(sections == MOTIONS and start + 0xD0 * MOTIONS <= len(data) <= LIMIT and struct.unpack_from('>I', data, 0x40)[0] == scene,
                    f"{name} of {row['sub']} is not a whole model")
            digest.update(f"{row['sub']}/{name} {hashlib.sha256(data).hexdigest()}\n".encode())
    return digest.hexdigest()


def build(ctx, dest):
    rows = json.loads((HERE / 'looks.json').read_text(encoding='utf8'))
    require(Counter(row['sub'].split('/')[0] for row in rows) == KINDS, 'The list of looks is not complete')
    dest.mkdir(parents=True, exist_ok=True)
    convert_looks(ctx, rows, dest / 'tree')
    same = check(dest / 'tree', rows) == SUM
    write_json(dest / 'targets.json', rows)
    print(f'{len(rows)} looks:', 'the same as in 11n' if same else 'not all the same as in 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
