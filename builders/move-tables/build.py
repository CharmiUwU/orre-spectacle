"""The tables of the moves that the game is compiled with. They hold curves and times of the games, so they are read from the player's own.

xd_move_tracks.inc      what the two Pokemon do in every move: steps, turns, sizes, colours, their motions
move_camera_keys.inc    Sword's camera commands
move_camera_shows.inc   what stands or flies beside the body and has to stay in the picture
motion_tracks.inc       the first edition's tracks (motion), which some moves keep
max_pose_times.inc      when the poses of the Max Moves change (sword-data)
itempictures.h          the game's item pictures and two of Sword's (sword-data)
xd_prop_data.inc        what two Gigantamax Pokemon carry (max-forms)

The tables for double battles are made in doubles/. places.json says where each file belongs in the game source."""
import hashlib
import json
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1])]
from tools.common import require, write_json
import scripts as source
from camera import Camera
import shows
import tracks
import scarlet
from doubles.tables import write as write_doubles

NEEDS = {'attack-classic': 'work/moves.json', '11g-ordinary': 'moves-table-13.bin', '11g-max': 'xd_prop_data.inc'}
# the numbers of 11n's tables: the text without its comments, spaces and line ends
KNOWN = {'itempictures.h': 'cfc9aa464b781e8fe97b777b0c3b07557a8ba2b2407d3e315bebd1b4605e15f3',
         'max_pose_times.inc': '1f14f90333538d508b72aa482d42e8f75f91011a643e434ad111467177f5660e',
         'motion_tracks.inc': '8142099a00c9e39baf23b29b38edb2263b73a9b6bffec1c7d875d94147de9237',
         'xd_prop_data.inc': 'feedd57870a1640589459a69757a8fc2860ababc1f1ff041fd7ab6e71bc3f8e3',
         'xd_move_tracks.inc': '993b651e24cf7911caaf79fbd3f0ca951405b65f6d78e8291678b289faa31b69',
         'move_camera_keys.inc': '0aa90791c95dea6b587be396d4f45aeb619da971255e1cdf53d68b78c6eaade3',
         'move_camera_shows.inc': '968defcda81de4af5f85b10815e751e747bbe4f8c30d89f010f122e951c403c3'}


def first_edition(ctx, dest):
    """the four tables that the first edition's converters make"""
    made = [Path(ctx['stages']['11g-max']) / NEEDS['11g-max']]
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        job = Path(tmp) / 'job.json'
        write_json(job, {**ctx, 'mods': tmp})
        for builder in ('motion', 'sword-data'):
            subprocess.run([sys.executable, '-I', '-B', HERE.parent / builder / 'build.py', job], check=True)
            made += (Path(tmp) / builder).iterdir()
        for path in made:
            shutil.copyfile(path, dest / path.name)


def timelines(ctx, scripts, tools):
    """a function that reads Scarlet's timeline of a move"""
    runpy.run_path(str(HERE.parent / 'gmax-models/build.py'))['compile_tools'](ctx, tools)
    from trpfs import FS
    archive = FS(Path(ctx['scarlet']) / 'arc')
    known = {}

    def events(move):
        if move not in known:
            known[move] = scarlet.read(archive, move, scripts.scarlet[move])['events']
        return known[move]
    return events


def rows(path, kind):
    """the rows of a table that holds nothing but numbers"""
    body = re.search(r'static const %s \w+\[\] ?= ?\{\n(.*?)\n\};' % kind, path.read_text(), re.S)
    require(body, f'{path.name} has no table of {kind}')
    return [[int(x) for x in row.split(',')] for row in re.findall(r'\{([\d,-]+)\}', body[1])]


def check(dest, scripts):
    """the finished tables, read back: every move is there once, and its rows are inside their table"""
    ranges = rows(dest / 'xd_move_tracks.inc', 'MvRange')
    require([r[1] for r in ranges] == [sum(r[2] for r in ranges[:i]) for i in range(len(ranges))], 'The tracks of the moves do not join')
    require(len({r[0] for r in ranges}) == len(ranges) == 466 + len(scripts.older), f'Tracks of {len(ranges)} moves')
    require({*scripts.newer, *scripts.reserve, *scripts.scarlet, *scripts.keys} <= {r[0] for r in ranges}, 'A move with a script has no track')
    cues = len(re.findall(r'^    \{\d+,\d+,\d+,\d+,\d+,\d+,\d+,\d+,\d+,\d+,\{', (dest / 'xd_move_tracks.inc').read_text(), re.M))
    require(cues == sum(r[2] for r in ranges), 'The tracks have another length than their list says')
    keys = (dest / 'move_camera_keys.inc').read_text().count(',MVK_')
    plays = rows(dest / 'move_camera_keys.inc', 'MvcPlay')
    # (no keys: a script without a camera command for this kind of battle stays with the battle's own view)
    require(len({(r[0], r[1]) for r in plays}) == len(plays) and all(r[3] >= 0 and r[2] + r[3] <= keys for r in plays), 'The camera has rows outside its keys')
    require({r[0] for r in plays if not r[1]} >= set(scripts.keys), 'An older move has no camera')


def numbers(path):
    return hashlib.sha256(re.sub(r'/\*.*?\*/|\s+', '', path.read_text(encoding='utf-8'), flags=re.S).encode()).hexdigest()


def build(ctx, dest):
    for stage, name in NEEDS.items():
        require((Path(ctx['stages'][stage]) / name).is_file(), f'The stage {stage} has no {name}')
    dest.mkdir(parents=True)
    first_edition(ctx, dest)
    scripts = source.Scripts(ctx)
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        events = timelines(ctx, scripts, Path(tmp))
        moves = tracks.build(scripts, events, (dest / 'motion_tracks.inc').read_text())
        places = tracks.sets(scripts, [row[0] for row, _, _ in moves])
        cues = tracks.write(dest / 'xd_move_tracks.inc', moves, places)
        print(f'Tracks of {len(moves)} moves: {cues} cues, {len(places)} places of particle sets', flush=True)
        keys, plays, rolls = Camera(ctx, scripts).write(dest / 'move_camera_keys.inc')
        print(f'Cameras of {plays} moves: {keys} keys, {rolls} rolls', flush=True)
        beside = shows.write(dest / 'move_camera_shows.inc', scripts, events)
        print(f'{beside} things beside the body', flush=True)
        check(dest, scripts)
        files = {name: 'host/' + name for name in KNOWN}
        files.update(write_doubles(ctx, dest))
    write_json(dest / 'places.json', files)
    require({p.name for p in dest.iterdir()} == {*files, 'places.json'}, 'Files without a place in the game source')
    other = [name for name, known in KNOWN.items() if numbers(dest / name) != known]
    print('Every number as in edition 11n' if not other else 'Other numbers than edition 11n: ' + ', '.join(other), flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
