"""What the picture of a move must not lose beside the body: a hand, a rock in its flight, a ring on the floor (host/move_camera_shows.inc).

shows.json names the records of the scripts which set these things down; their sizes and the ticks at which they count are own measurements."""
import json
from pathlib import Path

import scripts as source
from tracks import NODES, side

HERE = Path(__file__).resolve().parent
AXES = ('x', 'y', 'z')


def record(scripts, events, move, name):
    """a place as the script has it: who (2: the middle of the field), point, tick, offset in centimetres; last tick and easing of its flight"""
    if isinstance(name[0], str):
        thing, n = name
        e = [e for e in events(move) if e['selected'] and e['owner'] == thing and e['command'] == 'GameObject/SetTranslation'][n]
        a = e['args']
        return dict(who=side(a['Target']), point=NODES[a['Node']], tick=e['start'], end=e['end']-1, ease=a['EasingType'],
                    **{k: 100*x for k, x in zip(AXES, a['Translation'])})
    command, group, n = name
    r = [r for r in scripts.records(scripts.of(move), (0, 1, 4)) if (r.idx, r.group) == (command, group)
         and r.opts[1] in (0, 1) and r.opts[12] in (0, 61)][n]              # (as seen from the player's side)
    v = source.numbers(r)
    if command == 124:                      # a place in the field
        v = [2, 0, *v[:3], *[0]*7]
    return dict(who=int(v[0]), point=int(v[1]), tick=r.start, end=r.end, ease=int(v[11]), **dict(zip(AXES, v[2:5])))


def write(path, scripts, events):
    """how many rows went into the table; events(move): Scarlet's timeline"""
    lines = []
    for row in json.loads((HERE/'shows.json').read_text())['shows']:
        flight, places = [0, 0, 0], []
        if 'flight' in row:
            r = record(scripts, events, row['move'], row['flight'])
            flight = [r['tick'], r['end'], row.get('ease', r['ease'])]
        for own in row['places']:
            p = dict(point=0, tick=0, x=0, y=0, z=0)
            if 'of' in own:
                p = record(scripts, events, row['move'], own['of'])
            p.update({k: own[k] for k in ('who', 'point', 'tick', *AXES) if k in own})
            p['z'] += own.get('ahead', 0)
            who = '|'.join(str(x) for x in (p['who'], own.get('as')) if x)
            point = '|'.join(str(x) for x in (p['point'], own.get('along')) if x)
            places.append('{%s,%s,%d,{%d,%d,%d}}' % (who or 0, point or 0, p['tick'], *(round(p[k]) for k in AXES)))
        text = '    {%d,%d,%d, %d,%d,%d, %d,%d, {%s}},' % (row['move'], *row['between'], *flight, row.get('high', 0), row['size'],
                                                         ','.join((places+['{0}'])[:2]))
        lines.append(text+(' /* %s */' % row['what'] if 'what' in row else ''))
    Path(path).write_text(
        "/* What the source's picture has beside the body and ours would lose, at the places of the battle scripts.\n"
        ' * move, from, to; its flight: from, to, ease; how high (cm; of what does not fly: the air over the bodies beside it, per cent of\n'
        ' * their height); its size (cm); the first place, the second */\n'
        'static const MvcShow mvc_shows[] = {\n'+'\n'.join(lines)+'\n};\n')
    return len(lines)
