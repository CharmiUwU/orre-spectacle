"""What a battle of two against two has otherwise than one of one against one, read from the scripts of the games: three headers.

xd_move_doubles.inc      what each move is aimed at, who is in sight, who turns where, which sets and models stand at every target, and the
                         cues of the bodies and the effect sets where a script has others for a double battle
xd_move_doubles_cam.inc  the views
move_doubles_looks.inc   when the two of an Ultra Sun move turn to each other

choices.json holds our own choices and corrections, each with its reason."""
import hashlib
import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parents[1]
sys.path += [str(BUILDERS / name) for name in ('attack-bake', 'attack-usum')]       # last: some of their modules have the names of ours
from tools.common import require  # noqa: E402
from camera import KINDS, Camera  # noqa: E402
import script  # noqa: E402
import scripts as source  # noqa: E402
import tracks  # noqa: E402
from . import cameras, looks, sets, sword, timelines  # noqa: E402

NATIVE = 354                    # the last move that the game itself has
WIDTH = 150
BODIES = (2, 3, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 17, 18, 23, 24, 28, 32)          # commands that do something to a body
OWN_TABLES = ('10', '14', '15')                     # turning and hiding have tables of their own here
FIRST = {sword.ALL: 0, sword.REST: 1, sword.TRAINERS: 3}                            # order of what is shown and hidden on one tick
COUNTS = {'mvd_moves': 841, 'mvd_ends': 333, 'mvd_hides': 2608, 'mvd_turns': 831, 'mvd_each': 145, 'mvd_group': 57, 'mvd_models': 3,
          'mvd_cues': 86, 'mvd_ranges': 4, 'mvd_keys': 13, 'mvd_rows': 9084, 'mvd_shots': 85, 'mvd_plays': 30, 'mvd_sides': 37,
          'mvd_us_looks': 179}
# the numbers of 11n's tables: the text without its comments, spaces and line ends
KNOWN = {'xd_move_doubles.inc': '1605b7607325301aa4d93cd5003c8b18f608f0279af8928fef1b4959dbf94484',
         'xd_move_doubles_cam.inc': '0629e64fcbee5c5f4f57f7fa8a82d0973b835d1da9b0c7764ec4d5fb42cc5aa1',
         'move_doubles_looks.inc': '1868018db865012ffd115fe9837be7f2b4443b8f203ae57051d6a0594dbb5869'}


def braced(row):
    return '{' + ','.join(braced(v) if isinstance(v, (tuple, list)) else str(v) for v in row) + '}'


def table(name, about, form, rows, text=braced):
    """a table as C has it, as many rows in a line as there is room for"""
    require(len(rows) == COUNTS[name], f'{name} has {len(rows)} rows instead of {COUNTS[name]}: a script is missing, or of another version')
    out, line = [f'/* {about} */', f'static const {form} {name}[{len(rows) if text is str else ""}]={{'], '    '
    for row in rows:
        row = text(row) + ','
        if len(line) + len(row) > WIDTH:
            out.append(line)
            line = '    '
        line += row
    return [*out, line, '};']


def headed(name, about, form, groups):
    """a table with the rows of each move in lines of their own; groups: [(move, its rows as text)]"""
    count = sum(len(rows) for _, rows in groups)
    require(count == COUNTS[name], f'{name} has {count} rows instead of {COUNTS[name]}: a script is missing, or of another version')
    return [f'/* {about} */', f'static const {form} {name}[]={{',
            *(line for move, rows in groups for line in (f'    /* {move} */', *(f'    {row},' for row in rows))), '};']


def ranges(groups):
    """[(move, first row, rows)] of the groups in such a table"""
    at, out = 0, []
    for move, rows in groups:
        out.append((move, at, len(rows)))
        at += len(rows)
    return out


def aimed(ctx, scripts, choices, stems):
    """[(move, what it is aimed at, 1: its script is here)]"""
    plan = json.loads((BUILDERS / 'motion/selectors.json').read_text())
    older = scripts.older.values()
    itself = {*plan['self'], *(m['national'] for m in older if m['self']), *choices['aim']['itself']}
    both = {*plan['spread'], *(m['national'] for m in older if m['spread']), *choices['aim']['both']} - {*choices['aim']['one']}
    swords = {*scripts.keys, *scripts.newer, *scripts.reserve}
    without = {*choices['ultra_sun']['moves'], *map(int, plan['partner']), *choices['no_script']['moves'], *choices['timelines']['moves']}
    require(not without & (swords | {*stems}), 'A move that should have no script has one')
    return [(move, move in swords and sword.aim(ctx['sword'], move) or (5 if move in both else 7 if move in itself else 0), int(move not in without))
            for move in sorted(swords | {*stems} | without)]


def bodies(scripts, path):
    """[(move, its cues)] of the moves whose script has the bodies do otherwise in a double battle: the rows of the single battle's table (path)
    without those that only its branch has, and with those that only the other one has"""
    text = path.read_text()
    rows = re.findall(r'^    (\{\d+(?:,\d+){9},\{[^}]*\},[^}]*\}),', text, re.M)
    single = {int(move): rows[int(first):int(first) + int(count)]
              for move, first, count in re.findall(r'^    \{(\d+),(\d+),(\d+),-?\d+(?:,\d+){4}\},', text, re.M)}

    def cues(move, battles):
        rule = {**sword.DOUBLE, 0: battles, 4: (63,)}
        records = [(r.start + later, r.end + later, r.idx, (0,) * len(r.opts), source.numbers(r))
                   for name, later, _ in sword.names(scripts, move) for r in script.load(name).records if r.idx in BODIES and sword.plays(r, rule)]
        return ['{%s,{%s},%s}' % (','.join(str(q[k]) for k in ('start', 'end', 'cmd', 'who', 'ref', 'node', 'rel', 'ease', 'frame', 'axes')),
                                  ','.join(map(tracks.real, q['xyz'])), tracks.real(q['w'])) for q in tracks.of_size(records, 1, 63)]
    out = []
    for move in sorted({*scripts.keys, *scripts.newer, *scripts.reserve}):
        one, two = cues(move, (1, 7)), cues(move, sword.DOUBLE[0])
        if [q for q in one if q.split(',')[2] not in OWN_TABLES] == [q for q in two if q.split(',')[2] not in OWN_TABLES]:
            continue
        rest = [q for q in single[move] if q not in one or q in two]
        out.append((move, sorted(rest + [q for q in two if q not in one], key=lambda q: int(q[1:].split(',')[0]))))
    return out


def moves(ctx, dest, scripts, choices):
    """the lines of xd_move_doubles.inc"""
    from trpfs import FS
    stems = {move: stem for move, stem in scripts.scarlet.items() if move not in choices['timelines']['moves']}
    one, two = sword.read(scripts), timelines.read(FS(Path(ctx['scarlet']) / 'arc'), stems)
    back = {(int(move), at): tick for move, (at, tick) in ((k, v) for k, v in choices['back'].items() if k != 'why')}
    hides = one.hides | {(move, back.get((move, at), at), *rest) for move, at, *rest in two.hides}
    middle, foes = sword.MIDDLE + 2, sword.MIDDLE + 1
    turns = {(move, a, b, who, foes if goal == middle and move in choices['goal']['turns'] else goal, *rest)
             for move, a, b, who, goal, *rest in one.turns | two.turns}
    more, less = ({(int(move), *at) for move, places in choices['each'][k].items() for at in places} for k in ('more', 'less'))
    each = (one.each | two.each | more) - less
    cues = bodies(scripts, dest / 'xd_move_tracks.inc')
    index, block = sets.block(scripts, choices['sets']['moves'])
    return [
        "/* From the games' own battle scripts: what a battle of two against two has otherwise. */",
        *table('mvd_moves', "move, what it is aimed at (0 one, 2 the partner, 4 all others, 5 both foes, 6 the own team, 7 itself, 8 all, 9 one of the foes, "
               "10 the field,\n * 11 the foes' side, 12 the own side, 13 whoever struck it), 1: its script is here",
               'struct { u16 nat; u8 kind, script; }', aimed(ctx, scripts, choices, stems)),
        *table('mvd_ends', "move, tick: its script goes back to the battle's own view for the last time, and on that very tick who was away is there again",
               'struct { u16 nat; s16 at; }', sorted(one.ends)),
        *table('mvd_hides', "move, tick, who (0 the user, 1 every target, 3 5 the places of the user's side, 4 6 of the other, 15 whoever takes no part, "
               "16 everyone, 17 the\n * trainers; 20 21 the user and the targets once more, in a way that outlasts the script: in sight only while both say so), "
               "shown,\n * for this size of the target (0 any, 62 a giant, 63 not)",
               'struct { u16 nat; s16 at; u8 who, shown, size; }', sorted(hides, key=lambda r: (r[0], r[1], FIRST.get(r[2], 2), r[2:]))),
        *table('mvd_turns', "move, from, to, who (2 all) turns to: 0 1 the other, 16 the middle of the user's side, 17 the target's, 18 the field, 32 back; "
               "ease; size of the\n * target; degrees more", 'struct { u16 nat; s16 from, to; u8 who, goal, ease, size; s16 more; }', sorted(turns)),
        *table('mvd_each', 'move, tick (-1 any), group: the effect set plays once at every target', 'struct { u16 nat; s16 at; u16 group; }', sorted(each)),
        *table('mvd_group', "move, tick, group, which: the place that begins on this tick counts from the middle of the user's side (0), the target's (1), "
               "of the field (2)", 'struct { u16 nat; s16 at; u16 group; u8 which; }', sorted(one.sides)),
        *table('mvd_models', "move, group of a model, 1: it stands at every target; 0: at this place of the field, in cm from its middle (z to the user), "
               "where a single\n * battle has it at a Pokemon",
               'struct { u16 nat, group; u8 each; s16 at[3]; }', [(*r[:3], r[3:]) for r in sorted(one.models)]),
        *headed('mvd_cues', 'what the bodies do in the moves whose script has it otherwise in a double battle; the fields of xd_move_tracks.inc', 'MvCue', cues),
        *table('mvd_ranges', 'move, first of these cues, how many', 'struct { u16 nat, first, count; }', ranges(cues)),
        *table('mvd_keys', 'moves with other effect sets in a double battle: move, sets, where in the block', 'struct { u16 nat, n; u32 at; }', index),
        *table('mvd_rows', 'their sets, as in the pack of effects: 0x50 bytes each and where the list of turns is, then places, sizes and lists', 'u8',
               block, str)]


def views(ctx, scripts, choices):
    """the lines of xd_move_doubles_cam.inc"""
    camera = Camera(ctx, scripts)
    shown = cameras.views(camera, choices)
    keys = [(move, [braced((*k[:2], KINDS[k.kind], *k[3:10], *([int(round(x)) for x in v] for v in (k.eye, k.aim)))) for k in rows])
            for move, _, rows, _, _ in shown]
    plays = [(move, double, first, count, *near) for (move, double, _, *near), (_, first, count) in zip(shown, ranges(keys))]
    plays += [(move, 0, 0, 1, -1, cameras.NEAR) for move in choices['battle_view']['moves']]
    return [
        "/* The views of a double battle where Sword's scripts have others for it, and some of our own; the fields of move_camera_keys.inc. */",
        *headed('mvd_shots', 'from, to, kind, who, point, ease, flags, axes, lens, share or size in hundredths, eye, aim', 'MvcKey', keys),
        *table('mvd_plays', "move, 2: in double battles, 0: in all; first key, keys, the tick at which a view of both closes in on the target (-1 never), and to what\n"
               " * part of the height. The last row has the battle's own view", 'MvcPlay', plays),
        *table('mvd_sides', "move, tick: a view of the middle of the user's side (0), of the target's (1), or of everybody on the field (2)",
               'struct { u16 move; s16 from; u8 group; }', cameras.sides(camera, choices))]


def turned(ctx, choices):
    """the lines of move_doubles_looks.inc"""
    import usum_paths
    usum_paths.prepare(ctx)
    import usum_scripts
    rows = {**usum_scripts.rows(), **{move: (move, None) for move in choices['ultra_sun']['moves']}}
    found = looks.read(usum_scripts.Cartridge(ctx['usum']), usum_scripts.sesd.parse, rows, choices['goes_on']['moves'])
    return table('mvd_us_looks', "From Ultra Sun's battle scripts: move (20003 to 50003 the further slaps of Double Slap), who (0 the user, 1 the target), "
                 "1: turns to the other one,\n * 0: back to its own place and way; from tick, to tick",
                 'struct { u16 nat; u8 who,to; u16 at,by; }', sorted(found, key=lambda r: (r[0] % 10000 <= NATIVE, r[0], r[1])))


def numbers(text):
    return hashlib.sha256(re.sub(r'/\*.*?\*/|\s+', '', text, flags=re.S).encode()).hexdigest()


def write(ctx, dest):
    """{file: its place in the game source}; dest holds xd_move_tracks.inc by then"""
    choices = json.loads((HERE / 'choices.json').read_text())
    scripts = source.Scripts(ctx)
    made = {'xd_move_doubles.inc': moves(ctx, dest, scripts, choices), 'xd_move_doubles_cam.inc': views(ctx, scripts, choices),
            'move_doubles_looks.inc': turned(ctx, choices)}
    other = []
    for name, lines in made.items():
        text = '\n'.join(lines) + '\n'
        (dest / name).write_text(text)
        if numbers(text) != KNOWN.get(name):
            other.append(name)
    print('Double battles: ' + ('every number as in edition 11n' if not other else 'other numbers than edition 11n in ' + ', '.join(other)), flush=True)
    return {name: 'host/' + name for name in made}
