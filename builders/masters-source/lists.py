"""The trainers of the collection, and those of them the player wants.

ids.json has a row for each trainer: the name used here and in the game, which of XD's two heroes the motions come from (boy or girl), and
the folder in the collection.

The player's list is a text file with a battle on each line, "left,right". It is the file the game reads before every battle: blanks do
not count, # begins a remark, and a side left empty keeps the game's own hero. A line with only the word "random" is no battle: the game
then takes two different trainers of the list at random for every battle, and the other lines only say who takes part."""
import difflib
import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))
from tools.common import require

TRAINERS = json.loads((HERE / 'ids.json').read_text(encoding='utf8'))


def nearest(word):
    """the names most like this one, those that contain it first"""
    word = re.sub('[^a-z0-9]+', '_', word.lower()).strip('_')
    inside = sorted((name for name in TRAINERS if word and word in name), key=len)
    return (inside + [name for name in difflib.get_close_matches(word, TRAINERS, 5, .5) if name not in inside])[:5]


def pairs(path):
    """the battles of a list: (left, right), an empty text for a side that keeps the game's own hero"""
    path, rows = Path(path), []
    for number, line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
        sides = line.split('#')[0].split(',')
        names = [''.join(side.split()) for side in sides]
        if names in ([''], ['random']):
            continue
        require(len(names) <= 2, f'{path.name}, line {number}: a battle has two trainers, "left,right".')
        for side, name in zip(sides, names):
            if name and name not in TRAINERS:
                near = nearest(name)
                raise ValueError(f'{path.name}, line {number}: there is no trainer "{side.strip()}". '
                                 + (f'Nearest names: {", ".join(near)}.' if near else 'All names are in trainers-all.txt.'))
        rows.append((*names, '')[:2])
    return rows


def chosen(ctx):
    """every trainer of the player's list once, in the order of the list"""
    names = list(dict.fromkeys(name for pair in pairs(ctx['trainers']) for name in pair if name))
    require(names, f'{Path(ctx["trainers"]).name} names no trainer.')
    return names


def body(name):
    """boy or girl: which of XD's two heroes the motions come from"""
    return TRAINERS[name][0]


def model(ctx, name):
    """the trainer's .pmx file; where a folder has two, one in another stance, the one with the shorter name is the usual one"""
    folder = Path(ctx['masters']) / TRAINERS[name][1]
    require(folder.is_dir(), f'{name}: the folder of the trainers\' models has no "{folder.name}".')
    found = [path for path in folder.iterdir() if path.suffix.lower() == '.pmx' and not path.name.startswith('.')]
    require(found, f'{name}: "{folder.name}" holds no .pmx file.')
    return min(found, key=lambda path: (len(path.name), path.name))
