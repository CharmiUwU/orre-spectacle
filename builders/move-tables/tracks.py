"""What the two Pokemon do in every move, read whole from the games' scripts: steps, turns, sizes, shaking, colours, edge lights, held or slowed
motions, and when their own motions begin (host/xd_move_tracks.inc).

A cue is one line of the table. Its numbers are in the axes of `frame`: the actor's own (+z ahead of it), the field's (+z to the user's side) or
those of the one it refers to. Moves without a script of either game keep the cues of the first edition."""
import json
from pathlib import Path
import re
import struct

import scarlet as timeline
import scripts as source

HERE = Path(__file__).resolve().parent
OWN, FIELD, REF = 0, 1, 2
# in `axes`: a step that is not there for a giant target, or only for one (condition 4: 63 or 62)
NOT_GIANT, GIANT = 0x80, 0x40
SIZED = (2, 3, 5, 7, 9, 15, 32)             # the commands that have a version for a giant target
HOME, FAR_HOME = 220., 350.                 # from the field's middle to a Pokemon, in Sword and in Scarlet (centimetres)
NODES = {'': 0, 'origin': 0, 'eff_front01': 40, 'eff_overhead01': 41, 'eff_center01': 15}


def cue(start, end, cmd, who, ref=None, node=0, rel=0, ease=0, frame=OWN, axes=7, xyz=(0, 0, 0), w=1.):
    return dict(start=int(start), end=int(end), cmd=cmd, who=who, ref=who if ref is None else ref, node=node, rel=rel, ease=ease,
                frame=frame, axes=axes, xyz=[float(v) for v in xyz], w=float(w))


def mask(v):
    return sum(1 << i for i, x in enumerate(v) if x)


def own(v, world):
    """Turns in the body's own axes. Those in the world's come in pairs, one for each side: for the user, who looks to -z (the target looks
    to +z: its axes are the world's)."""
    return (-v[0], v[1], -v[2]) if world else v


def c24(a):
    """who, and the speed of its motion"""
    return int(a[1]), 1. if int(a[0]) else a[2]


def sword(rows):
    """cues of Sword's commands; rows: (first tick, last tick, command, numbers)"""
    out = []
    for start, end, i, a in rows:
        def put(cmd, **more):
            out.append(cue(start, end, cmd, who, **more))
        who = int(a[0]) if a else 9
        if i == 6:                                                      # both back to their places
            out += [cue(start, end, 5, w, ease=int(a[0])) for w in (0, 1)]
            continue
        if i == 15:                                                     # the others on the field: hidden, back
            out.append(cue(start, start, 15, 0, xyz=(a[0], 0, 0)))
            continue
        if who not in (0, 1):
            continue
        if i == 2:
            # Far behind its own home (1,400 in its own axes) the user has a stage without its trainer. Ours stands close behind it,
            # and the cameras there look at the user alone: it stays at its home.
            if not a[4] and a[5]:
                a = [*a[:3], max(a[3], -HOME), *a[4:]]
            put(2, rel=int(a[4]), ease=int(a[7]), frame=OWN if a[5] else FIELD, axes=mask(a[8:11]) or 7, xyz=a[1:4])
        elif i == 3:                                                    # to a place of one of the two, a share of the way (per cent)
            if int(a[1]) in (0, 1):
                put(3, ref=int(a[1]), node=int(a[2]), ease=int(a[11]), frame=REF, axes=mask(a[12:15]) or 7, xyz=a[3:6], w=a[6]/100.)
        elif i == 5:
            put(5, ease=int(a[1]))
        elif i == 7:
            put(7, rel=int(a[4]), ease=int(a[5]), xyz=a[1:4])
        elif i == 8:
            put(7, node=int(a[1]), rel=int(a[6]), ease=int(a[7]), xyz=a[3:6])
        elif i == 9:
            put(9, rel=int(a[4]), ease=int(a[6]), xyz=own(a[1:4], a[5] and who == 0))
        elif i == 13:                                                   # about a point of it
            put(9, node=int(a[1]), rel=int(a[5]), ease=int(a[7]), xyz=own(a[2:5], a[6] and who == 0))
        elif i == 10:                                                   # to the other one
            if int(a[1]) in (0, 1):
                put(10, ref=int(a[1]), ease=int(a[4]), xyz=(0, a[3], 0))
        elif i == 11:                                                   # to the middle of the foes (1) or of the field (2)
            put(10, node=int(a[1]), ease=int(a[8]))
        elif i in (14, 17, 24):
            end = start if i != 24 else end
            put(i, xyz=(a[2 if i == 24 else 1], 0, 0))
        elif i == 18 and a[1] == 16:                                    # the pain
            if who:
                put(18, xyz=(16, 0, 0))
        elif i in (18, 23):                                             # its own motion for an attack
            if a[1] >= 30:
                put(23, xyz=(a[1], 0, 0))
        elif i == 32:
            put(32, node=int(a[5]), xyz=a[1:4], w=a[4])
    return out


def of_size(records, battle, size):
    """the cues that play for a target of this size (63 ordinary, 62 giant); battle: the kind of battle they are taken from"""
    allowed = {0: (battle,), 1: (1, 4), 4: (size,), 5: (65,), 6: (66,), 8: (101, 103), 12: (61,), 23: (173,)}
    rows, held, both = [], [], set()
    for start, end, i, opts, a in sorted(records, key=lambda r: r[0]):
        if any(v and k in allowed and v not in allowed[k] for k, v in enumerate(opts)):
            continue
        if i == 24:
            who, speed = c24(a)
            if who in (0, 1):
                held.append(cue(start, end, 24, who, xyz=(speed, 0, 0)))
        elif i == 28:                                                   # its colour, from and to (the fourth numbers do nothing)
            who = int(a[0])
            if who in (0, 1):
                held += [cue(start, end, 30, who, xyz=v, w=0, rel=rel) for rel, v in enumerate((a[1:4], a[5:8]))]
        elif i == 16:                                                   # everybody who stands there, hidden or back
            both.add(start)
            rows += [(start, start, 15, a[:1])]+[(start, start, 14, [w, a[0]]) for w in (0, 1)]
        elif i in (2, 3, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 17, 18, 23, 32):
            rows.append((start, end, i, a))
    # Who is in sight is in the packs, by command 14. But not by 16, which is for both at once: where that comes, the last word of the tick.
    last = {(r[0], int(r[3][0])): n for n, r in enumerate(rows) if r[2] == 14}
    rows = [r for n, r in enumerate(rows) if r[2] != 14 or r[0] in both and last[r[0], int(r[3][0])] == n]
    return sorted(sword(rows)+held, key=lambda q: q['start'])


def of_script(records, battle=1):
    """the cues of a script for both sizes of the target, marked where they differ"""
    rows, big = of_size(records, battle, 63), of_size(records, battle, 62)
    for q in rows:
        if q not in big and q['cmd'] in SIZED:
            q['axes'] |= NOT_GIANT
    plain = [{**q, 'axes': q['axes'] & 7} for q in rows]
    return sorted(rows+[{**q, 'axes': q['axes'] | GIANT} for q in big if q['cmd'] in SIZED and q not in plain], key=lambda q: q['start'])


def side(name):
    return timeline.who(name) if isinstance(name, str) else None


def scarlet(events):
    """cues of Scarlet's commands"""
    out = []
    edge, fill = {0: [0]*6, 1: [0]*6}, {0: [0]*4, 1: [0]*4}
    others = [c for c in events if c['command'] == 'Model/SetAllOtherVisibility']       # (in the shots for two against two)
    for c in [c for c in others if c['selected']] or others:
        q = cue(c['start'], c['start'], 15, 0, xyz=(int(c['args']['Visibility']), 0, 0))
        if q not in out:
            out.append(q)
    for c in sorted(events, key=lambda c: (c['start'], c['end'])):
        if not c['selected'] or c.get('target') not in ('ATK', 'DEF'):
            continue
        who, a, cmd, start, end = side(c['target']), c['args'], c['command'], c['start'], c['end']
        till = end if end-start > 1 else start                          # a key of one tick is set at once
        ease = int(a.get('EasingType', 0))

        def put(cmd, **more):
            out.append(cue(start, till, cmd, who, **{'ease': ease, **more}))

        def glow(cmd, store, frm, to):
            for rel, v in enumerate((frm, to)):
                # an edge light (29): its power in tenths and its strength in quarters, in the fields a step has its points in
                more = dict(node=round(10*v[4]), ref=min(255, round(4*v[5]))) if cmd == 29 else {}
                put(cmd, xyz=v[:3], w=v[3], rel=rel, **more)
            store[who] = list(to)
        if cmd == 'GameObject/SetTranslation':
            ref, v = side(a['Target']), [x*100. for x in a['Translation']]
            if ref is None:
                put(2, rel=1, xyz=v)
            elif ref == who:
                put(3, ref=who, node=60, frame=REF, xyz=v)              # from its own home
            else:
                put(3, ref=ref, node=NODES[a['Node']], frame=REF, xyz=v)
        elif cmd == 'Title/Battle/ResetPosition':
            put(5, rel=1)                                               # the place only
        elif cmd == 'GameObject/SetRotation':
            put(9, rel=int(a['isRelative']), node=NODES.get(a.get('Node', ''), 0), xyz=a['Rotation'])
        elif cmd == 'GameObject/SetRotationtoTarget':
            if side(a['Target']) is not None:
                put(10, ref=side(a['Target']), xyz=(0, a['OffsetRotateY'], 0))
        elif cmd == 'GameObject/SetScale':
            put(7, node=NODES.get(a.get('NodeName', ''), 0), xyz=a['Scale'])
        elif cmd == 'Title/Battle/AttackMotion':
            out.append(cue(start, end, 23, who, xyz=(a['MotionType'], 0, 0)))
        elif cmd == 'Animation/SetTrigger' and a['Trigger'] == 'damage_trigger':
            put(18, xyz=(16, 0, 0), ease=0)
        elif cmd == 'Animation/SetMasterSpeed':
            out += [cue(t, t, 24, who, xyz=(v, 0, 0)) for t, v in ((start, a['Speed']), (end, 1))]
        elif cmd == 'GameObject/Shake':
            # metres from and to, cycles from and to, the axis (1 up, 3 to the side): Sword's command 32
            out.append(cue(start, end, 32, who, node={0: 0, 1: 1, 2: 2, 3: 0}[a['ShakeAxis']],
                           xyz=(100*a['StartRate'], 100*a['EndRate'], a['StartDec']), w=a['EndDec']))
        elif cmd == 'Title/BlendColor/ObjectBlendColor':
            glow(28, fill, [*a['BeginColor'], a['BeginAlpha']], [*a['EndColor'], a['EndAlpha']])
        elif cmd == 'Title/BlendColor/RimBlend':
            to = [*a['Color'], a['Alpha'], a['RimPower'], a['Intensity']]
            glow(29, edge, edge[who] if edge[who][3] else [*a['Color'], 0., *to[4:]], to)
        elif cmd == 'Title/BlendColor/Rim':
            glow(29, edge, *[[*a[k+'Color'], a[k+'Alpha'], a[k+'RimPower'], a[k+'Intensity']] for k in ('Begin', 'End')])
        elif cmd == 'Title/BlendColor/ResetRim':
            glow(29, edge, edge[who], [*edge[who][:3], 0., *edge[who][4:]])
    return sorted(out, key=lambda q: q['start'])


def first_table(text):
    """(cues, ranges) of the first edition's motion_tracks.inc"""
    cues, ranges = [], []
    raw, table = text.split('static const MvRange mvranges[]={\n')
    for line in raw.splitlines():
        m = re.match(r'\s*\{([\d,-]+),\{([^}]*)\}', line)
        if m:
            cues.append(([int(x) for x in m[1].split(',')], [float(x.strip('f')) for x in m[2].split(',')]))
    for line in table.splitlines():
        m = re.match(r'\s*\{([\d,-]+)\}', line)
        if m:
            ranges.append([int(x) for x in m[1].split(',')])
    return cues, ranges


def of_first(cues):
    """the first edition's cues in the present form: its steps count from the Pokemon's own place"""
    out = []
    for (start, end, cmd, who, ref, node, rel, ease), v in cues:
        if cmd == 2:
            out.append(cue(start, end, 2, who, rel=1 if rel else 2, ease=ease, xyz=v))
        elif cmd == 32:
            out.append(cue(start, end, 32, who, xyz=(v[0], 0., 0.), w=max(1., round((end-start)/4.))))
        elif cmd == 8:
            out.append(cue(start, end, 7, who, node=node, rel=rel, ease=ease, xyz=v))
        elif cmd == 3 and ref == who:                                   # a step, or from its own home
            out.append(cue(start, end, 2, who, rel=1 if rel == 2 else 2, ease=ease, xyz=v))
        elif cmd == 3:
            out.append(cue(start, end, 3, who, ref=ref, node=node, ease=ease, frame=REF, xyz=v))
        else:
            out.append(cue(start, end, cmd, who, ref=ref, node=node, rel=rel, ease=ease, xyz=v))
    return out


def across(rows, home):
    """A step or place of the user's own that takes it to the target's side says so by its reference, as an approach does (the game then has it
    go to the target itself)."""
    z = home
    for q in rows:
        if q['who'] or q['cmd'] not in (2, 3, 5) or q['axes'] & GIANT:
            continue
        way = 1. if q['frame'] == FIELD else -1.
        if q['cmd'] == 5:
            z = home
        elif q['cmd'] == 3 and q['ref']:
            z += q['w']*(-home+(1. if q['frame'] == REF else way)*q['xyz'][2]-z)
        else:
            start = {0: 0. if q['cmd'] == 2 else z, 1: z, 2: home}[q['rel'] if q['cmd'] == 2 else 1]
            z = start+way*q['xyz'][2]
            if q['cmd'] == 2 and z < -20.:
                q['ref'] = 1


def undark(rows):
    """A colour that starts at 0 0 0 while the body is not black starts at what it has by then. Sword took these colours over from Ultra Sun,
    where 0 0 0 with a share of 0 meant "no colour yet". Sword has no share: its writers rewrote most such starts to 1 1 1 and missed 21."""
    have = {}
    for q in rows:
        if q['cmd'] != 30:
            continue
        if q['rel']:
            have[q['who']] = q['xyz'][:3]
        elif q['xyz'][:3] == [0, 0, 0] and q['end'] > q['start'] and max(have.get(q['who'], (1., 1., 1.))) > .02:
            q['xyz'] = have.get(q['who'], (1., 1., 1.))


def idles(records):
    """whether the script itself plays the idle on the user as it begins and never names an attack for it: then it has none here either"""
    named = [(start, i, int(a[1])) for start, _, i, _, a in records if i in (18, 23) and len(a) > 1 and int(a[0]) == 0]
    return any(i == 18 and not v and start <= 2 for start, i, v in named) and not any(i == 23 or v >= 30 for _, i, v in named)


def launch(records, move):
    """the tick at which the user of an older move begins its own motion; -1: none is named"""
    ordinary = [(start, i, a) for start, _, i, opts, a in records if opts[4] in (0, 63) and i in (18, 23)]
    for cmd in (23, 18):
        ticks = sorted(start for start, i, a in ordinary if i == cmd and a[0] == 0 and a[1] >= 30)
        if ticks:
            break
    ticks = [t for t in ticks if t < move['frames'] and (move['status'] or t <= move['hit'])]
    return ticks[0] if ticks else -1


def read(scripts, name):
    """a script's records as rows: first tick, last tick, command, conditions, numbers (of the commands that move a Pokemon)"""
    used = (2, 3, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 23, 24, 28, 32)
    return [(r.start, r.end, r.idx, r.opts, source.numbers(r)) for r in scripts.records(name) if r.idx in used]


def branch(records, wanted):
    """the records of one version of a script: those without a condition, and those whose only conditions are these"""
    return [(start, end, i, [0]*len(opts), a) for start, end, i, opts, a in records
            if all(not v or wanted.get(k) == v for k, v in enumerate(opts))]


def build(scripts, events, first):
    """[(range, where it is from, cues)]. events(move): Scarlet's timeline; first: the text of the first edition's motion_tracks.inc"""
    choice = json.loads((HERE/'tracks.json').read_text())
    cues, ranges = first_table(first)
    out = []

    def add(row, name, rows, home=HOME, idle=False):
        across(rows, home)
        if row[0] not in choice['dark']['moves']:
            undark(rows)
        if row[3] < 0:
            row[3] = -2 if idle else -1
        out.append((row, name, rows))
    for row in ranges:
        move = row[0]
        if move in scripts.newer:
            records = read(scripts, scripts.newer[move])
            battle = next((k for k in (1, 7, 6, 4, 2) if any(r.opts[0] == k for r in scripts.records(scripts.newer[move]))), 1)
            add(row, scripts.newer[move], of_script(records, battle), idle=idles(records))
        elif move in scripts.reserve:
            records = branch(read(scripts, scripts.reserve[move]), {int(k): v for k, v in choice['branch'].get(str(move), {}).items()})
            add(row, scripts.reserve[move], of_script(records), idle=idles(records))
        elif move in scripts.scarlet and move not in choice['first']['moves']:
            rows = scarlet(events(move))
            if move in choice['drive']['moves']:        # it drives on up to the target
                near = choice['drive']['to']
                rows = [cue(q['start'], q['end'], 3, 0, ref=1, ease=q['ease'], frame=REF, xyz=(0, 0, near))
                        if q['cmd'] == 3 and q['xyz'][2] == 500 else q for q in rows]
            add(row, 'Scarlet %d' % move, rows, FAR_HOME)
        else:
            add(row, 'first edition', of_first(cues[row[1]:row[1]+row[2]]))
    for name, m in scripts.older.items():
        records = read(scripts, name)
        row = [m['national'], 0, 0, launch(records, m), int(m['status']), int(m['self']), int(m['spread']),
               int(m['target'] == 'all others' and not m.get('charge'))]
        add(row, name, of_script(records), idle=idles(records))
    for row, _, _ in out:
        row[3] = choice['launch']['ticks'].get(str(row[0]), row[3])
    return out


def ten(v):
    """an offset in millimetres"""
    return tuple(int(round(10*x)) if abs(x) < 3000 else 0 for x in v)


def sets(scripts, moves):
    """What the packs lack of a particle set's place. Command 99 puts a set at a point of a body, where that is on that tick, and there it
    stays; its last flag lets it go along. Command 111 does the same with a point and offset of its own, always goes along, and has the last word
    when both come on one tick; the packs keep those of 99.
    -> (move, tick, who, point, offset as packed): goes along (1) or stands as far ahead as its own size says (2), point and offset as meant"""
    choice = json.loads((HERE/'tracks.json').read_text())
    fitted = {tuple(k) for k in choice['fitted']['sets']}
    out, middle = {}, set()
    for move in moves:
        name = scripts.of(move)
        if not name:
            continue
        found = [(r.start, r.end, r.idx, r.group, tuple(r.opts), r.params) for r in scripts.records(name)
                 if r.idx in (99, 111) and r.opts[1] not in (2, 3)]             # (those are the same seen from the other side)
        for start, end, i, group, opts, p in found:
            if i == 99:
                who, point = struct.unpack_from('<ii', p)
                offset, along = struct.unpack_from('<3f', p, 8), struct.unpack_from('<i', p, 40)[0]
                share = struct.unpack_from('<i', p, 20)[0]/100.
                if who not in (0, 1):
                    continue
                tied = [q for q in found if q[2] == 111 and (q[0], q[3], q[4]) == (start, group, opts) and struct.unpack_from('<ii', q[5]) == (1, who)]
                if point == 32:             # the middle of the body (the packs use this number for the ground at its home)
                    row = (2, 15, *ten(offset))
                    middle.add((move, start, who, point, *ten(offset)))
                elif tied:
                    row = (1, struct.unpack_from('<i', tied[0][5], 8)[0], *ten(struct.unpack_from('<3f', tied[0][5], 12)))
                elif along == 1:
                    row = (1, point, *ten(offset))
                elif end == start and share > .001 and abs(share-1.) > .001:
                    # a new set starts in the middle of the field, 220 before the Pokemon: its share of the way from there
                    row = (0, point, *ten((offset[0]*share, offset[1]*share+(60.*(share-1.) if point in (5, 15) else 0.),
                                           offset[2]*share+HOME*(1.-share))))
                elif (move, start) in fitted:
                    row = (2, point, *ten(offset))
                else:
                    continue
            else:
                on, who, point = struct.unpack_from('<iii', p)
                offset = struct.unpack_from('<3f', p, 12)
                if on != 1 or who not in (0, 1) or any(q[2] == 99 and (q[0], q[3], q[4]) == (start, group, opts) for q in found):
                    continue
                row = (1, point, *ten(offset))
            key = (move, start, who, point, *ten(offset))
            if out.setdefault(key, row) != row:
                raise ValueError('Two places for one set of move %d' % move)
    trail = choice['drive']
    out.update({(move, *trail['set'][0]): tuple(trail['set'][1]) for move in trail['moves']})

    def order(row):             # (the game does not care: it looks for the first row that fits, and no two fit the same)
        key = row[0]
        return 1 if key in middle else 2*(key[0] > 10000) if key[0] in scripts.keys else -1, key
    return sorted(out.items(), key=order)


def num(v):
    s = ('%.4f' % v).rstrip('0').rstrip('.')
    return s if s not in ('-0', '') else '0'


def real(v):
    s = num(v)
    return s+('f' if '.' in s else '.f')


def write(path, moves, places):
    """how many cues went into the table"""
    lines, ranges, n = [], [], 0
    for row, name, rows in moves:
        lines.append('    /* %d %s */' % (row[0], name))
        for q in rows:
            v = [q[k] for k in ('start', 'end', 'cmd', 'who', 'ref', 'node', 'rel', 'ease', 'frame', 'axes')]
            if not (all(0 <= x <= 65535 for x in v[:2]) and all(0 <= x < 256 for x in v[2:])):
                raise ValueError('Invalid cue in move %d' % row[0])
            lines.append('    {%s,{%s},%s},' % (','.join(map(str, v)), ','.join(map(real, q['xyz'])), real(q['w'])))
        ranges.append('    {%s},' % ','.join(map(str, [row[0], n, len(rows), *row[3:]])))
        n += len(rows)
    if n > 65535:
        raise ValueError('Too many cues for the table')
    Path(path).write_text(
        "/* From the games' own battle scripts: what the two Pokemon do in each move.\n"
        ' * start, end, command, who, reference, node, relative, easing, frame, axes (and 128: not for a giant target, 64: only for one), xyz, w */\n'
        'static const MvCue mvcues[]={\n'+'\n'.join(lines)+'\n};\nstatic const MvRange mvranges[]={\n'+'\n'.join(ranges)+'\n};\n'
        '/* particle sets for which the packs lack something of the script: move, tick, offset, who, point as packed; goes along with the point (1) or\n'
        ' * is as far ahead as its own size says (2), the point and the offset that are meant. Offsets in millimetres. */\n'
        'static const MvSet mvsets[]={\n    '
        + ',\n    '.join('{%d,%d,{%d,%d,%d},%d,%d,%d,%d,{%d,%d,%d}}' % (*k[:2], *k[4:], *k[2:4], *v) for k, v in places)+'\n};\n')
    return n
