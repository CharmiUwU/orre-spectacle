"""Headers that the game is compiled with, read from the games' own effect programs and battle scripts.

gx_layer_programs.inc    the special pixel programs of the finished effect pack as texts for the renderer
dmxprograms.inc          which program is which text, and what it has to be given
dmxshotdata.inc          the lens and the distance of the games' own camera through every move
dmxpicdata.inc           what the moves do to the whole picture
gen8_dmxaura_data.inc    when the Max Moves take a giant's clouds, storm, lightning and light away
xd_zsize.inc             how large Ultra Sun's battle shows each Pokemon

places.json says where each file belongs in the game source."""
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import sys
import tempfile

HERE = Path(__file__).resolve().parent
FOLDERS = ('move-programs', 'attack-classic', 'motion', 'gmax-models', 'sword-data')
sys.path[:0] = [*(str(HERE.parent / name) for name in FOLDERS), str(HERE.parents[1])]
from tools.common import require, write_json  # noqa: E402

PLACES = {'gx_layer_programs.inc': 'ext/sms_gx/src/gx_layer_programs.inc',
          **{name: 'port_src/xd/' + name for name in ('dmxprograms.inc', 'dmxshotdata.inc', 'dmxpicdata.inc')},
          **{name: 'host/' + name for name in ('gen8_dmxaura_data.inc', 'xd_zsize.inc')}}
# what this edition's tables come to without comments, spaces and line ends
KNOWN = {'dmxshotdata.inc': '660b5466ebce9190cbec369d9b949ea3ca53ddcf47b52fa79ddcce082f8b35df',
         'dmxpicdata.inc': 'ed15c63c3db53fa1edc2366370082557decf818a44175147e3ebf01f1ec5109d',
         'gen8_dmxaura_data.inc': '6e886773c0d0ff50dc3890d421cfc3350407e9c869bf0c6b34aaa373c1e1fb2e',
         'xd_zsize.inc': 'b817a67a9a3231828a8735838ffeafaafd135bace55aff40933b9a255b0badcb'}
# 14 of the 361 special programs are the same formulas as in this edition in another arrangement, and with that the texts' numbers move
ARRANGED = {'gx_layer_programs.inc': '6e2e51c828a7ac84cd99f13a6e5352c88d37f05944850e7333af79f1bf7d228e',
            'dmxprograms.inc': 'cdda6ee411d2de1255b739f91cd953482f2e2f2305d16fdb9e71c8e3ccbc767a'}
# programs and their texts; moves and their shots; moves and their changes; kinds of scripts, and giants with a light of their own size
COUNTS = {'gx_layer_programs.inc': (361, 264), 'dmxshotdata.inc': (869, 6694), 'dmxpicdata.inc': (262, 2632), 'gen8_dmxaura_data.inc': (25, 464)}


def sources(ctx):
    """the finished effect pack and the list of the older moves; stops when something to read is not there"""
    pack, keys = Path(ctx['stages']['attack-join']) / 'moves-ptcl.bin', Path(ctx['stages']['attack-classic']) / 'keys.json'
    require(pack.is_file(), 'The finished effect pack is missing: ' + pack.name)
    require(keys.is_file(), 'The older moves lack keys.json')
    for name in ('bin/battle/waza/sequence', 'bin/archive/battle/effect', 'bin/archive/gpokemon'):
        require((Path(ctx['sword']) / name).is_dir(), 'Sword lacks ' + name)
    for game, name in (('scarlet', 'Scarlet'), ('za', 'Legends: Z-A')):
        require((Path(ctx[game]) / 'arc/data.trpfs').is_file(), 'The files of %s are missing: arc/data.trpfs' % name)
    return pack, keys


def programs(ctx, pack):
    """the two headers of the special pixel programs, {name: (text, counts)}"""
    import emitters
    import headers
    import texts
    listed = json.loads((HERE / 'programs.json').read_text())
    games = emitters.Games(Path(ctx['scarlet']) / 'arc', Path(ctx['za']) / 'arc')
    rows = emitters.drawing(emitters.used(pack.read_bytes()), games, listed['programs'])
    lost = [name for name, found in rows.items() if not found]
    require(not lost, 'No emitter of the finished effect pack draws with the programs ' + ', '.join(lost))
    print('Special pixel programs: %d emitters read' % sum(map(len, rows.values())), flush=True)
    made = texts.make(rows, listed['steps'], listed['zero'])
    bodies, table = headers.make(made)
    return {'gx_layer_programs.inc': (bodies, (len(made), bodies.count('R"('))), 'dmxprograms.inc': (table, None)}


def moves(ctx, keys):
    """the three headers of the battle scripts, {name: (text, counts)}"""
    import giants
    import picture
    import scripts
    import shots
    import trpfs
    newer = json.loads((HERE.parent / 'motion/selectors.json').read_text())['sword']
    maxes = scripts.giant_scripts(json.loads((HERE.parent / 'sword-data/keys.json').read_text()))
    known = scripts.Scripts(ctx['sword'], json.loads(keys.read_text()), newer, maxes)
    made = {'dmxshotdata.inc': shots.table(known, trpfs.FS(Path(ctx['scarlet']) / 'arc')), 'dmxpicdata.inc': picture.table(known),
            'gen8_dmxaura_data.inc': giants.table(known, Path(ctx['sword']))}
    return {name: (text, tuple(counts)) for name, (text, *counts) in made.items()}


def check(made):
    """the finished tables, read back from their texts"""
    for name, (_, counts) in made.items():
        require(counts == COUNTS.get(name), '%s has %s entries and not %s. Check the revisions of the games.' % (name, counts, COUNTS.get(name)))
    bodies, table = made['gx_layer_programs.inc'][0], made['dmxprograms.inc'][0]
    rows = re.findall(r'\{ 0x(\w{8}), 0x\w{4}(\w{4}) \}', table)
    require(len({name for name, _ in rows}) == COUNTS['gx_layer_programs.inc'][0], 'The table of the special programs has a gap.')
    require({int(n, 16) for _, n in rows} == {*range(1, bodies.count('R"(') + 1)} and
            re.search(r'0x\w+u', bodies)[0] == re.search(r'0x\w+u', table)[0], 'The special programs and their texts do not belong together.')
    for name in ('dmxshotdata.inc', 'dmxpicdata.inc'):
        keys, at = [[int(x, 0) for x in key] for key in re.findall(r'\{ (0x\w{8})u, (\d+), (\d+) \}', made[name][0])], 0
        require(sorted({key for key, _, _ in keys}) == [key for key, _, _ in keys], 'The moves in %s are not in order.' % name)
        for _, first, count in keys:
            require(first == at, 'The rows in %s do not join.' % name)
            at += count
        require(at == COUNTS[name][1], 'The rows in %s end too early.' % name)


def compared(name, text):
    """what a table is beside this edition's own"""
    found = hashlib.sha256(re.sub(r'/\*.*?\*/|//[^\n]*|\s+', '', text, flags=re.S).encode()).hexdigest()
    if found == KNOWN.get(name):
        return 'the same as in this edition'
    return 'as in this edition, 14 of 361 programs in another arrangement' if found == ARRANGED.get(name) else 'NOT the same as in this edition'


def build(ctx, dest):
    import sizes
    pack, keys = sources(ctx)
    os.environ['ORRE_SWORD'] = ctx['sword']
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        runpy.run_path(str(HERE.parent / 'gmax-models/build.py'))['compile_tools'](ctx, Path(tmp))
        made = {'xd_zsize.inc': (sizes.table(ctx['launcher'], ctx['usum']), None), **moves(ctx, keys)}
        for name in ('dmxshotdata.inc', 'dmxpicdata.inc'):
            print('%s: %d moves, %d rows' % (name, *made[name][1]), flush=True)
        made.update(programs(ctx, pack))
    check(made)
    dest.mkdir(parents=True)
    for name, (text, _) in made.items():
        (dest / name).write_text(text, encoding='utf-8')
    write_json(dest / 'places.json', PLACES)
    for name, (text, _) in made.items():
        print('%s: %s' % (name, compared(name, text)), flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
