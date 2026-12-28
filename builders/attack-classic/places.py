"""Where a script puts its particle effects: for every effect it starts the track of its places, sizes, turns and aims."""
import re
import struct

import script

PLACES = ('c98', 'c99', 'c101', 'c102', 'c103', 'c110', 'c113')
NUMBERS = (98, 99, 100, 104, 105, 106, 108, 111, 115, 118)    # only numbers: the text form takes some of them for strings
LISTS = ('track', 'scale', 'turns', 'arcs', 'aims')
_rows = {}


def rows(name):
    """the records of a script as dictionaries, the parameters of the effect commands also as text"""
    if name not in _rows:
        _rows[name] = [dict(a=r.start, b=r.end, group=r.group, cmd='c%d' % r.idx, name=script.NAMES.get(r.idx, ''),
                            params='' if not 96 <= r.idx <= 119 else ' '.join(script.words(r.params)) if r.idx in NUMBERS
                            else script.fmt(r.params), cond=script.cond(r), binary=r.params)
                       for r in script.load(name).records]
    return _rows[name]


def floats(row, off):
    return list(struct.unpack_from('<3f', row['binary'], off))


def ints(row, off, n):
    return struct.unpack_from('<%di' % n, row['binary'], off)


def parameters(text):
    """(numbers, strings) of a command's text"""
    numbers, strings = [], []
    for token in text.split():
        zeros = re.match(r'^0\*(\d+)$', token)
        if zeros:
            numbers += [0.0] * int(zeros[1])
        elif token.startswith('"'):
            strings.append(token.strip('"'))
        else:
            numbers.append(float(token))
    return numbers, strings


def compatible(a, b):
    return all(b.get(k, v) == v for k, v in a.items())


def models(name):
    """the groups in which the script loads a model"""
    return {r['group'] for r in rows(name) if r['cmd'] == 'c120'}


def tail(effect, name):
    """words 66 (where the effect lives) and 68 of the command that starts it"""
    found = {ints(r, 66 * 4, 3)[::2] for r in rows(name)
             if r['cmd'] == 'c95' and r['a'] == effect['frames'][0] and r['group'] == effect['group'] and
             r['cond'] == effect['conditions'] and ('/' + effect['pack'] + '.ptcl') in r['binary'].decode('latin1')}
    if len(found) != 1:
        raise ValueError('%s: the start of %s is not clear' % (name, effect['pack']))
    where, more = found.pop()
    if where not in (0, 1, 2, 3):
        raise ValueError('%s: %s lives in an unknown space' % (name, effect['pack']))
    return where, more


def anchor(row, name):
    """one place command as an entry of the track, before its own rules"""
    cmd = row['cmd']
    n, s = parameters(row['params'])
    e = {'from': row['a'], 'to': row['b'], 'cmd': cmd, 'conditions': row['cond'], 'offset': [0.0, 0.0, 0.0],
         'node': None, 'side_param': None, 'ref': None}
    if cmd == 'c110':
        who = n[0] if n else 0
        if who == -1:
            e.update(kind='release')
        elif who > 1 and int(who) in models(name):
            e.update(kind='model', ref=int(who), node=s[0] if s else None)
        else:
            e.update(kind='pokemon', node=s[0] if s else 'Waist', side_param=who)
    elif cmd == 'c113':
        e.update(kind='trainer', node=s[0] if s else 'RHand', side_param=n[0] if n else None)
    elif cmd in ('c101', 'c102'):
        e.update(kind='locator', node=s[0] if s else 'loc_ob_ball', side_param=n[0] if n else None)
    elif cmd == 'c99':
        e.update(kind='ground', node='point %d' % int(n[1]) if len(n) > 1 else None,
                 side_param=n[0] if n else None, move=row['b'] > row['a'])
    elif cmd == 'c98':
        e.update(kind='offset')
    elif cmd == 'c103':
        e.update(kind='group', ref=int(n[0]) if n else None)
    e['raw'] = row['params']
    return e


def placed(row, name, space):
    """a place command's entry of the track"""
    t = anchor(row, name)
    cmd, raw = row['cmd'], row['binary']
    if cmd == 'c99':
        # percent of the way; takes the direction of the one it is put at; goes along with it from then on; ease; the axes it
        # sets (Shadow Claw's marks: x and z of the hit point, y as it was, which is the floor)
        t['offset'] = floats(row, 8)
        t['pct'], t['turn'], t['along'], t['ease'] = (ints(row, o, 1)[0] for o in (20, 32, 40, 44))
        t['axes'] = list(ints(row, 48, 3))
    elif cmd == 'c98':
        t['offset'] = floats(row, 0)
        relative, own, t['ease'] = ints(row, 12, 3)
        t['axes'] = list(ints(row, 24, 3))
        if own:
            t['own'] = 1              # (x y z in the set's own axes, still from the middle of the field)
        t['kind'] = 'offset' if relative else space
    elif cmd in ('c101', 'c102', 'c110'):
        group = ints(row, 0, 1)[0]
        if group == -1:
            t.update(kind='release', side_param=None, ref=None)
        elif group in models(name):
            t.update(kind='model', ref=group, side_param=None, node=script.cstr(raw[4:36]))
            if cmd == 'c110':         # its turn or not, an offset and a turn in the joint's axes
                t['turn'], t['offset'], t['rot'] = ints(row, 40, 1)[0], floats(row, 48), floats(row, 60)
            elif cmd == 'c101':       # put there once, on its way as long as the command
                t['ease'] = ints(row, 36, 1)[0]
    return t


def moved(row, first):
    """the entry of a command that moves an effect without naming a joint: c100, c111, c115; None: it does nothing"""
    cmd, raw = row['cmd'], row['binary']
    t = {'from': row['a'], 'to': row['b'], 'cmd': cmd, 'conditions': row['cond'], 'offset': [0.0] * 3,
         'node': None, 'side_param': None, 'ref': None, 'raw': row['params']}
    if cmd == 'c111':
        # Goes along with the point from now on, or stays where it is. Its offset is in the world's axes (Head Charge and
        # Smart Strike give the two sides opposite ones); word 6: takes the direction of that one.
        attached, who, point = ints(row, 0, 3)
        if attached:
            t.update(kind='ground', side_param=who, node='point %d' % point, offset=floats(row, 12), along=1,
                     turn=ints(row, 24, 1)[0], world=1)
        elif first:
            return None
        else:
            t.update(kind='stay')
    elif cmd == 'c100':
        who, offset = ints(row, 0, 1)[0], floats(row, 4)
        t['ease'] = ints(row, 16, 3)[2]
        if who == 2:
            t.update(kind='world', offset=offset, side_param=None, node=None)
        else:
            t.update(kind='ground', side_param=who, node='point 0', offset=offset, move=row['b'] > row['a'])
    else:
        depth, x, y, z = struct.unpack_from('<4f', raw)
        t.update(kind='camera', offset=[x, y, depth - z])
    return t


def place(effect, name):
    """an effect of script.effects with everything its script does with it"""
    lines = rows(name)
    a, b = effect['frames']
    if a == b:
        # A start without a length: the effect lives until c96 stops it or its particles are gone, and the later commands of
        # the group are still for it.
        b = max(r['b'] for r in lines)

    def same(r):
        return r['group'] == effect['group'] and compatible(r['cond'], effect['conditions'])
    commands = [r for r in lines if same(r) and a <= r['a'] <= b and 96 <= int(r['cmd'][1:]) <= 119]
    stops = [r['a'] for r in lines if r['cmd'] == 'c96' and r['group'] == effect['group'] and a < r['a'] <= b]
    turns = [r for r in commands if r['cmd'] == 'c105']
    space = 'camera' if tail(effect, name)[0] == 1 else 'world'
    out = {'pack': effect['pack'], 'start': a, 'end': b, 'stop': min(stops) if stops else None, 'group': effect['group'],
           'conditions': effect['conditions'],
           'anchor': {'kind': 'ground', 'node': None, 'offset': [0.0, 0.0, 0.0], 'side_param': None, 'ref': None},
           'track': [], 'scale': [], 'rotate_deg': parameters(turns[-1]['params'])[0][:3] if turns else [0.0, 0.0, 0.0],
           'commands': [{'cmd': r['cmd'], 'name': r['name'], 'frames': [r['a'], r['b']], 'conditions': r['cond'],
                         'params': r['params']} for r in commands],
           'space': space, 'early': 0}
    if not any(r['cmd'] == 'c95' and r['a'] < a and same(r) for r in lines):
        # (a group can be set one frame before its effect starts: that counts for the effect)
        early = [r for r in lines if r['a'] < a and same(r) and 96 <= int(r['cmd'][1:]) <= 119]
        out['early'] = len(early)
        commands = early + commands
    track = []
    for i, r in enumerate(commands):          # commands of one tick act in the order of the file: n
        if r['cmd'] in PLACES:
            t = placed(r, name, space)
        elif r['cmd'] in ('c100', 'c111', 'c115'):
            # c100 and c99 that end on one tick are one placement; c99 with its body point is the closer one
            if r['cmd'] == 'c100' and any(x['a'] == r['a'] == r['b'] and x['cmd'] == 'c99' and compatible(x['cond'], r['cond'])
                                          for x in commands):
                continue
            t = moved(r, not track)
            if t is None:
                continue
        else:
            continue
        track.append(dict(t, n=i))
    track.sort(key=lambda t: t['from'])
    if track:
        out['anchor'] = {k: track[0][k] for k in ('kind', 'node', 'offset', 'side_param', 'ref')}
    out['track'] = track

    def kept(i, r, **more):
        return dict({'from': r['a'], 'to': r['b'], 'cmd': r['cmd'], 'conditions': r['cond'], 'n': i}, **more)
    for i, r in enumerate(commands):
        if r['cmd'] == 'c104':
            relative, ease = ints(r, 12, 2)
            out['scale'].append({'from': r['a'], 'to': r['b'], 'xyz': floats(r, 0), 'conditions': r['cond'],
                                 'rel': relative, 'ease': ease})
    out['turns'] = [kept(i, r, xyz=floats(r, 0), rel=ints(r, 12, 2)[0], ease=ints(r, 12, 2)[1])
                    for i, r in enumerate(commands) if r['cmd'] in ('c105', 'c108')]
    out['arcs'] = [kept(i, r, v=list(struct.unpack_from('<4f', r['binary'])), axis=ints(r, 16, 1)[0])
                   for i, r in enumerate(commands) if r['cmd'] == 'c118']
    # c106: who, point, degrees about the vertical, 1 = up and down too. c114: it turns along its own way (1 on, 0 off)
    out['aims'] = [kept(i, r, w=[*ints(r, 0, 2), struct.unpack_from('<f', r['binary'], 8)[0], ints(r, 12, 1)[0]]
                        if r['cmd'] == 'c106' else list(ints(r, 0, 1)))
                   for i, r in enumerate(commands) if r['cmd'] in ('c106', 'c114')]
    return out


def part(name, choice, at=0, groups=0):
    """the effects of a script that play, their conditions decided by `choice` (only the target's size stays in them);
    everything `at` frames later and its groups `groups` higher"""
    out = []
    for effect in script.effects(name):
        if not choice.ok(effect['conditions'], name):
            continue
        s = place(effect, name)
        for k in LISTS:
            s[k] = [dict(r, conditions=choice.rest(r['conditions'])) for r in s[k] if choice.ok(r['conditions'], name)]
        stops = [r['a'] for r in rows(name) if r['cmd'] == 'c96' and r['group'] == effect['group'] and
                 choice.ok(r['cond'], name) and s['start'] < r['a'] <= s['end']]
        s['stop'] = min(stops) if stops else None
        s['conditions'] = choice.rest(s['conditions'])
        word = tail(effect, name)[1]
        if word:
            s['word68'] = word
        s['commands'] = [c for c in s['commands'] if choice.ok(c['conditions'], name)]
        if s['track']:
            s['anchor'] = {k: s['track'][0][k] for k in ('kind', 'node', 'offset', 'side_param', 'ref')}
        s['start'] += at
        s['end'] += at
        s['group'] += groups
        if s['stop'] is not None:
            s['stop'] += at
        for k in LISTS:
            for r in s[k]:
                r['from'] += at
                r['to'] += at
                if r.get('kind') in ('model', 'group') and isinstance(r.get('ref'), int):
                    r['ref'] += groups
        out.append(s)
    return out


def make(keys, choice):
    """{key: its effects} for the rows of keys.json; the groups of a key's second script count from 200"""
    return {k['key']: dict(script=k['script'], frame_rate=60, parts=k['parts'],
                           sets=[s for i, (name, at) in enumerate(k['parts']) for s in part(name, choice, at, 200 * i)])
            for k in keys}
