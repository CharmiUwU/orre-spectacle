"""The commands with which a script places an effect set become the entries of the game's file (dmpl.py).

A set comes as a dictionary: pack, start, end, stop, group, conditions, space ('camera' or 'world') and its commands: track
(places), scale, turns (c105, c108), arcs (c118) and aims (c106, c114); n is a command's number in the file.

What the commands mean:
  A set stands in the middle of the field on the floor until a command puts it somewhere, without a turn.
  c99   puts it at a point of one of the two (offset in that one's own axes), once: it stays there though the Pokemon moves on;
        only so much of the way (percent), only the axes that are set (the others stay as they were), its direction or not, and
        with a flag it goes along with the point from then on.          c101  the same with a joint of a move's model.
  c111  goes along with a point (offset in the world's axes) until it is switched off.    c110  the same with a joint of a move's
        model, offset and turn in the joint's axes, with the joint's turn or not.         c103  the place of another set.
  c98   a place in the world, from the middle of the field, or (relative) so much further from where it is, in world axes.
  c105  its turn in the world's axes (from then on no place turns it: Grav Apple's apple, Brave Bird's bird), or added to the one
        it has; a later c99 with the direction flag gives it that of the Pokemon anew, a flight at its first tick (Hydro Pump's
        hit adds its 180 each time), but a turn that is under way goes on over it (Horn Leech's horn). The commands of a tick act
        in the order of the file: a turn before the place is lost.
  c106  its z looks at a point, once, from where it is then.        c114  its y points along its own way.
  c108  a second turn on top of it, in the axes the first one gives (Court Change's halves, the bear trap's jaw).
  A turn is about z first, then x, then y, so half a turn about y before it is y + 180.

What the entries hold:
  place  >hhBBBBfffhBBBBBB   from, to, kind, bits, who, point, offset, reference, 0x16 its Pokemon turns it, 0x17 it glides,
         size of the target (62 a giant, 63 not, 0 both), field, ease, percent of the way (0: all)
         bits (kinds 5, a point, and 9, a joint): 0x80 the entry says all itself; 0x08 it goes along; 0x01, 0x02, 0x04 its x, y, z
              is not set: there it stays where the set was before, plus the offset given here; 0x10 (kind 9) it keeps the world's axes
         reference (kind 5)  the tick on which the point counts, -1: the entry's own `from`
         field  1 a place in the field of normal Pokemon, 2 in the giants' field: point 32 (the floor), offset from that Pokemon's
              own place in the source's cm, one unit = lane / 500 (1) or lane / 1400 (2), for the place and for the size;
              3 the z of the offset is a way along the lane, in lane / 1400 units
  size   >hhfffBB2x   from, to, x, y, z (absolute), size of the target, ease
  list   >4H turns, arcs, aims, 0
         turn >hhfffBB2x   from, to, degrees about x, y, z (absolute, in the axes the place gives the set), size of the target, ease
         arc  >hhffffBB2x  from, to, amplitude a, b, phase a, b (turns), size of the target, axis (0 x, 1 y, 2 z, 3 sideways)
         aim  >hhBBBBhH    from, to, who, point, size of the target, 1: the turn above counts on top, tenths of a degree, bits
                           who 0 / 1: its z looks at that point (bit 2: up and down too, bit 1: and those degrees on about the
                           vertical), 2: no longer, 3: its y points along its own way"""
import math
import struct

LANE = 2.8                      # lane / 500 (normal Pokemon) in lane / 1400 units
HALF, GIANT_HALF = 250.0, 700.0
SELF, ALONG, KEEP_AXES = 0x80, 0x08, 0x10
USER, WORLD = (0.0, 180.0, 0.0), (0.0, 0.0, 0.0)        # the directions of the two, in the world's axes
NODES = {'Origin': 0, 'Waist': 1, 'loc_upper': 2, 'loc_lower': 3, 'Head': 4, 'RHand': 5, 'loc_ob_ball': 6, 'locator': 7}
TWICE = ('move-501', 'move-587')        # their sets with the same times in two groups are two sets


def ease(code, t):
    """how far a movement is after the part t of its time, by the scripts' ease codes"""
    if code <= 0 or code > 33 or t <= 0 or t >= 1:
        return min(1.0, max(0.0, t))
    family, kind = divmod(int(code) - 1, 3)

    def c(x):
        if family == 0:
            return 1 - math.cos(x * math.pi / 2)
        if family in (1, 2, 3, 4):
            return x ** (family + 1)
        if family == 5:
            return 0 if x <= 0 else 2 ** (10 * (x - 1))
        if family == 6:
            return 1 - math.sqrt(max(0, 1 - x * x))
        if family == 7:
            return x * x * (2.70158 * x - 1.70158)
        return x * x * (3 - 2 * x)
    if kind == 0:
        return c(t)
    if kind == 1:
        return 1 - c(1 - t)
    return c(2 * t) * .5 if t < .5 else 1 - c(2 - 2 * t) * .5


def shift(script, frame):
    """where the script has moved one of the two to: (who, its z in its own axes); places are then counted from that one"""
    if script == 'ew824' and frame >= 123:
        return 1, -1400.0
    if script == 'ew615' and frame < 192:
        return 0, -1200.0
    return None


def field(script, frame, p, giant):
    """a place in the source's world (middle of the field, z toward the user) -> (who, offset, number of the field)"""
    s = shift(script, frame)
    x, y, z = p
    if s:
        return s[0], [x, y, z - s[1]] if s[0] == 1 else [-x, y, -z - s[1]], 1
    if giant:
        return 1, [x, y, z + GIANT_HALF], 2
    return 1, [x, y, z + HALF], 1


def turned(r, v):
    """v turned by r degrees: about z first, then x, then y"""
    x, y, z = v
    a, b, c = (math.radians(q) for q in r)
    x, y = x * math.cos(c) - y * math.sin(c), x * math.sin(c) + y * math.cos(c)
    y, z = y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a)
    return [round(q, 6) + 0.0 for q in (x * math.cos(b) + z * math.sin(b), y, z * math.cos(b) - x * math.sin(b))]


def for_size(conditions, size):
    return not (size and conditions.get('target_size', size) != size)


def of_size(rows, ok, size):
    return [r for r in rows if ok(r['conditions']) and for_size(r['conditions'], size)]


def states(s, script, size, ok, warn, sets=(), deep=0):
    """the set's places for the target size `size` (0: the set asks for none): dictionaries with a, b (its ticks), the fields of an
    entry and for its turn: p (the player gives it the user's axes) and dir (the direction it takes over: world degrees, or
    ('joint', turn))"""
    home = dict(kind=8 if s.get('space') == 'camera' else 'world', node=0, who=1, point=0, ref=-1, poke=0, offset=[0.0] * 3, add=[0.0] * 3,
                step=[0.0] * 3, keep=0, along=0, tick=None)
    st, out = home, []

    def put(a, b, q, glide=0, e=0, pct=100, turn=None):
        out.append(dict(q, a=a, b=b, glide=glide, ease=e if glide and b > a else 0, pct=pct if glide else 100, dir=turn, n=n))
    rows = of_size(s['track'], ok, size)
    rows.sort(key=lambda t: (t['from'], 0 if t['kind'] == 'stay' else 2 if t['cmd'] == 'c111' else 1))   # (going along has the last word)
    n = -1
    for t in rows:
        n = t.get('n', n)
        k, node, a, b = t['kind'], t['node'] or '', t['from'], t['to']
        o = [float(v) for v in (t['offset'] or [0, 0, 0])]
        axes = t.get('axes') or [1, 1, 1]
        keep = sum(1 << i for i, q in enumerate(axes) if not q)
        glide, pct, turn = 1 if b > a else 0, t.get('pct') or 100, None
        if k == 'stay':                         # c111 switched off: it stays where the point is now
            if st['along']:
                st = dict(st, along=0, tick=a)
                put(a, a, st)
            continue
        if k == 'release':                      # c110 switched off
            put(a, a, dict(st, kind=2))
            st = dict(st, along=0)
            continue
        new = dict(home, who=st['who'])
        if k == 'pokemon':
            who = int(t['side_param'] or 0)
            new.update(kind=1, node=NODES.get(node, 1), who=1 if who == 1 else 0, poke=1)
            glide, turn = 0, WORLD if who == 1 else USER
        elif k == 'trainer':
            new.update(kind=3, node=NODES.get(node, 5))
            glide, turn = 0, WORLD if new['who'] == 1 else USER
        elif k == 'locator':
            new.update(kind=4, node=NODES.get(node, 6))
            glide, turn = 0, WORLD if new['who'] == 1 else USER
        elif k == 'model':
            takes = t['cmd'] == 'c110' and t.get('turn', 0)
            new.update(kind=9, node=8, who=1, ref=int(t['ref']) if isinstance(t['ref'], int) else -1, offset=o, along=int(t['cmd'] == 'c110'),
                       free=0 if takes else KEEP_AXES)
            rot = [float(v) for v in t.get('rot') or (0, 0, 0)]      # (without the joint's turn it is one in the world's axes: Core Enforcer's beam)
            turn = ('joint', rot) if takes else tuple(rot) if any(rot) else None
        elif k == 'group':                      # c103: where that one is on this tick
            found = [x for x in sets if x is not s and x['group'] == t['ref'] and x['start'] <= a and ok(x['conditions'] or {}) and
                     for_size(x['conditions'] or {}, size)]
            if deep > 3 or not found:
                warn.append('%s frame %d: no set in group %s' % (s['pack'], a, t['ref']))
                new.update(kind=6, ref=int(t['ref']) if isinstance(t['ref'], int) else -1, who=1)
                put(a, a, new)
                st = new
                continue
            other = max(found, key=lambda x: x['start'])
            theirs = [e for e in states(other, script, size, ok, [], sets, deep + 1) if e['a'] <= a]
            for e in theirs:
                e = dict(e, dir=None)
                if e['glide'] and e['b'] > a:                # (it is still on its way: so much of it)
                    e.update(b=e['a'], pct=max(1, round(e['pct'] * ease(e['ease'], (a - e['a']) / (e['b'] - e['a'])))), ease=0)
                if e['along'] or e['kind'] == 9:             # (it goes along: the place of this tick)
                    e.update(a=a, b=a, along=0, tick=None)
                out.append(e)
            st = {q: theirs[-1][q] for q in (*home, *(['free'] if 'free' in theirs[-1] else []))}
            continue                                         # (the place only: Whirlwind has aimed the set just before)
        elif k == 'ground':
            who = int(t['side_param'] or 0)
            if t.get('world') and who != 1:                  # (c111's offset is in the world's axes)
                o = [-o[0], o[1], -o[2]]
            new.update(kind=5, who=who, point=int(node.split()[1]) if node.startswith('point ') else 0, offset=o, keep=keep,
                       along=int(t.get('along') or 0))
            if t.get('turn', 1):                             # (a flight, too, at its first tick: the scripts switch the flag off behind an aim)
                turn = WORLD if who == 1 else USER
        elif k == 'camera':                     # c115: held for the command's frames, or a camera set's own c98
            new.update(kind=8, who=1, offset=o)
            glide = 1 if t['cmd'] == 'c98' and b > a else 0
        elif k == 'world':
            if t.get('own'):                                 # (in its own axes, but from the middle of the field: Thousand Arrows)
                o = turned(base_at(s, out, ok, size, a, n), o)
            new.update(kind='world', who=1, offset=o, keep=keep)
        elif k == 'offset':                     # c98 with its relative flag: from where the set is now
            if out and out[-1]['glide'] and out[-1]['b'] > a:
                warn.append('%s frame %d: relative move while the glide before it still runs' % (s['pack'], a))
            o = [v if q else 0.0 for v, q in zip(o, axes)]
            if t.get('own') and st['kind'] == 'world':
                o = turned(base_at(s, out, ok, size, a, n), o)
            new = dict(st, step=o)
            if st['kind'] in (8, 'world'):
                new['offset'] = [p + q for p, q in zip(st['offset'], o)]
            else:
                new['add'] = [p + q for p, q in zip(st['add'], o)]
        else:
            raise ValueError('%s: a place of the unknown kind %s' % (s['pack'], k))
        if keep == 7 and k in ('ground', 'world'):           # (sets no axis at all: Black Hole Eclipse's sky stays in the middle)
            new = dict(st, step=[0.0] * 3)
            glide, pct = 0, 100
        new['tick'] = st['tick'] if k == 'offset' or keep == 7 else a
        asks = glide or pct != 100 or new['keep']            # (it counts from the place before)
        if asks and not out:
            put(min(s['start'], a), min(s['start'], a), home)
        elif asks and st['along'] and not (st['kind'] == 9 and any(x['kind'] == 'release' for x in rows)) and k != 'offset':
            if st['kind'] == 9:
                put(a, a, dict(st, kind=2))
            else:
                put(a, a, dict(st, along=0, tick=a))         # (it no longer goes along: it starts from where it is on this tick)
        put(a, b, new, 1 if glide or pct != 100 else 0, t.get('ease', 0), pct, turn)
        st = new
    if not out:
        put(s['start'], s['start'], st)
    return out if deep else [entry(q, s, script, size, warn) for q in out]


def base_at(s, st, ok, size, f, n):
    """the first turn (c105's) of a set on tick f, as far as the file's commands before its command n have made it"""
    def early(r):
        return (r['from'], r.get('n', -1)) < (f, n)
    s = dict(s, turns=[r for r in s['turns'] if early(r)], aims=[r for r in s['aims'] if early(r)])
    return tuple(value_at(channels(s, [dict(q, p=0) for q in st], ok, size)[1][0], f))


def entry(q, s, script, size, warn):
    """a place as the file has it"""
    q, a = dict(q, mark=0), q['a']
    kept = [bool(q['keep'] >> i & 1) for i in range(3)]
    if q['kind'] == 'world':
        q['who'], x, q['mark'] = field(script, a, q['offset'], size == 62)
        q.update(kind=5, point=32, offset=x, node=SELF, tick=None)
    elif q['kind'] in (5, 9):
        q['node'] = SELF | (ALONG if q['along'] else 0) | (q.get('free', 0) if q['kind'] == 9 else 0)
        if any(q['add']):
            x, y, z = q['add']
            if q['kind'] != 5:
                warn.append('%s frame %d: relative move of a set on kind %s' % (s['pack'], a, q['kind']))
            if abs(z) >= 200:                   # (a way along the lane, else a step at the body)
                z, q['mark'] = z * (1.0 if size == 62 else LANE), 3
            q['offset'] = [v + w for v, w in zip(q['offset'], (x, y, z) if q['who'] == 1 else (-x, y, -z))]
    elif any(q['add']):
        warn.append('%s frame %d: relative move of a set on kind %s' % (s['pack'], a, q['kind']))
    if q['kind'] == 5 and q['keep']:
        q['node'] |= q['keep']
        step = q['step'] if q['who'] == 1 else [-q['step'][0], q['step'][1], -q['step'][2]]
        if q['mark'] in (1, 2) and kept[2]:
            raise ValueError('%s: a place in the field that keeps its z' % s['pack'])
        q['offset'] = [w if k else v for v, w, k in zip(q['offset'], step, kept)]
    if q['kind'] == 5:
        q['ref'] = q['tick'] if q['tick'] is not None and q['tick'] != a and not q['along'] else -1
    if q['poke'] and q['who'] != 1 and q['kind'] not in (6, 9):
        q['poke'] = 0
    q['offset'] = [v + 0.0 for v in q['offset']]              # (no -0)
    q['p'] = 1 if q['kind'] in (1, 3, 4, 5) and q['who'] != 1 else 0
    if q['kind'] == 8:
        q['who'] = 0
    return q


def value_at(line, f, g=None):
    """a turn on tick f; g: only what had begun by g"""
    r = [x for x in line if x[0] <= (f if g is None else g)][-1]
    t = 1.0 if f >= r[1] else ease(r[4], (f - r[0]) / (r[1] - r[0]))
    return [p + (q - p) * t for p, q in zip(r[2], r[3])]


def channels(s, st, ok, size):
    """the two turns of a set over time -> ([(turn, from, to, ease)] for those that take time, {turn: its line}, the times it is aimed)

    turn 0: world degrees (of a set that takes a joint's turn: in the joint's axes; of an aimed one: in the axes the aim gives it);
    turn 1: on top of it. The commands of a tick act in the order of the file: a place with the direction flag after a c105 takes
    that one's turn away again (Psybeam's beam, which else would leave backwards), unless that one was absolute"""
    rows = of_size([*s['turns'], *(r for r in s['aims'] if r['cmd'] == 'c106')], ok, size)
    events = [(q['a'], q.get('n', -1), 0, i, q) for i, q in enumerate(st) if q['kind'] != 2]
    events += [(r['from'], r.get('n', 10 ** 6), 1, i, r) for i, r in enumerate(rows)]
    events.sort(key=lambda e: e[:4])
    line = {k: [(-10 ** 6, -10 ** 6, [0.0] * 3, [0.0] * 3, 0)] for k in (0, 1)}
    aimed = []                                               # [from, until (None: to the end), the command]
    held = False                                             # (by an absolute turn: no place turns it any more)

    def anew(f):
        if aimed and aimed[-1][1] is None:
            aimed[-1][1] = f
    for f, _, what, _, e in events:
        r = line[0][-1]
        if what == 0 or e['cmd'] == 'c106':
            if what == 0 and r[0] == f < r[1] and e['dir'] and not held:
                d = list(e['dir'][1] if e['dir'][0] == 'joint' else e['dir'])
                line[0][-1] = (f, r[1], d, [p + q - o for p, q, o in zip(d, r[3], r[2])], r[4])
                continue                                     # (one that begins on this tick writes from the next on: Disarming Voice's half turn)
            if what == 0 and (e['dir'] is None or held) or r[0] <= f < r[1]:
                continue                                     # (a turn that is under way writes on: Horn Leech's horn)
            anew(f)
            d = [0.0] * 3 if what else list(e['dir'][1] if e['dir'][0] == 'joint' else e['dir'])
            line[0].append((f, f, d, d, 0))
            if what:
                aimed.append([f, None, e])
                held = False
            continue
        k, x = 0 if e['cmd'] == 'c105' else 1, [float(v) for v in e['xyz']]
        now = value_at(line[k], f)
        goal = [p + q for p, q in zip(now, x)] if e['rel'] else x
        if k == 0 and not e['rel']:
            anew(f)
            held = True
        line[k].append((f, e['to'], now if e['to'] > f else goal, goal, e['ease'] if e['to'] > f else 0))
    return [(k, r[0], r[1], r[4]) for k in line for r in line[k][1:] if r[1] > r[0]], line, [a for a in aimed if a[1] != a[0]]


def aims(s, st, ok, size, end):
    """what turns the set by places: [(from, to, who, point, own turn on top, tenths of a degree, bits)]"""
    _, line, aimed = channels(s, st, ok, size)
    out = []
    for f, until, r in aimed:
        who, point, angle, up = r['w'][:4]
        own = any(any(abs(v) > 1e-6 for v in value_at(line[c], g)) for c in (0, 1) for g in range(f, until or max(end, f + 1)))
        out.append((f, r['to'], int(who == 1), point, int(own), round(10 * angle), (1 if angle else 0) | (2 if up else 0)))
        if until is not None:
            out.append((until, until, 2, 0, 0, 0, 0))
    on = None
    for r in [*of_size([r for r in s['aims'] if r['cmd'] == 'c114'], ok, size), None]:      # (along its own way from .. to)
        if on is not None:
            out.append((on, r['from'] if r else end, 3, 0, 0, 0, 0))
        on = r['from'] if r and r['w'][0] else None
    return sorted(out, key=lambda x: x[0])


def turns(s, st, ok, size, start, end, warn):
    """the set's turn in the axes the player gives it: [(from, to, x, y, z, ease)], and the one it has for a player without the list"""
    ramp, line, aimed = channels(s, st, ok, size)
    st = [q for q in st if q['kind'] != 2]

    def axes(f):
        if any(a <= f and (b is None or f < b) for a, b, _ in aimed):
            return 0
        return ([q for q in st if q['a'] <= f] or st[:1])[-1]['p']

    def total(f, g=None):
        """the turn on tick f, as it is on its way at g (f = the end of a piece that began at g)"""
        b, o = (value_at(line[c], f, g) for c in (0, 1))
        b = [b[0], b[1] - 180.0, b[2]] if axes(f if g is None else g) else b
        if any(o) and (b[0] % 360 or b[2] % 360) and (o[0] % 360 or o[1] % 360):
            warn.append('two turns that do not add up: %s and %s' % (b, o))
        return [p + q for p, q in zip(b, o)]

    def same(x, y):
        return all(abs((p - q + 180.0) % 360.0 - 180.0) < 1e-3 for p, q in zip(x, y))
    # the ticks on which something changes; a place given to the set counts only when its turn is another one then
    first = min(q['a'] for q in st)
    ticks = {first} | {x for r in line[1][1:] for x in r[:2]}
    for r in line[0][1:]:
        if r[0] == r[1] and r[0] > first and any(q['a'] == r[0] for q in st) and not any(x[0] == r[0] and x is not r for x in line[0]):
            continue                                         # (looked at below)
        ticks |= set(r[:2])
    for f in {q['a'] for q in st if q['a'] > first} | {x for a in aimed for x in a[:2] if x is not None and x > first}:
        if axes(f) != axes(f - 1) or any(r[0] == f for r in line[0]):
            b = [value_at(line[0], f), value_at(line[0], f, f - 1)]
            b = [[v[0], v[1] - 180.0 * x, v[2]] for v, x in zip(b, (axes(f), axes(f - 1)))]
            if not same(*b):
                ticks.add(f)
    ticks = sorted(ticks)
    out = []
    for t0, t1 in zip(ticks, ticks[1:] + [None]):
        run = [r for r in ramp if r[1] <= t0 < r[2] and live(line[r[0]], r, t0)]
        out.append((t0, t0, *total(t0), 0))
        if t1 is None or not run:
            continue
        if len(run) == 1 and (run[0][1], run[0][2]) == (t0, t1):   # (the whole of one turn: with its own ease)
            out.append((t0, t1, *total(t1, t0), run[0][3]))
        elif all(r[3] == 0 for r in run):
            out.append((t0, t1, *total(t1, t0), 0))
        else:
            for x in range(t0, t1, 2):
                y = min(t1, x + 2)
                out.append((x, y, *total(y, t0), 0))
    keys = []
    for k in out:                                            # (same frame: the last one counts; no change: nothing)
        k = tuple(round(q, 4) + 0.0 if isinstance(q, float) else q for q in k)
        if keys and keys[-1][0] == k[0] and keys[-1][1] == k[1] == k[0]:
            keys.pop()
        if keys and keys[-1][2:5] == k[2:5] and keys[-1][1] <= k[0]:
            continue
        keys.append(k)
    # whole turns: the first value small
    n = [360.0 * round(v / 360.0) if abs(v) > 180.0 else 0.0 for v in keys[0][2:5]]
    keys = [(*k[:2], *(round(v - w, 4) + 0.0 for v, w in zip(k[2:5], n)), k[5]) for k in keys]
    keys = [(*k[:2], *(180.0 if len(keys) == 1 and v == -180.0 else v for v in k[2:5]), k[5]) for k in keys]
    long = {}
    marks = sorted({start, end, *[q['a'] for q in st if start < q['a'] < end]})
    for x, y in zip(marks, marks[1:]):
        long[axes(x)] = long.get(axes(x), 0) + y - x
    at = start
    if long and max(long, key=long.get) != axes(start):      # (for a player that knows no lists: the axes it is longest in)
        at = next(x for x in marks if axes(x) != axes(start))
    fixed = [(q + 180.0) % 360.0 - 180.0 if abs(q) > 180 else q for q in total(max(at, ticks[0]))]
    return keys, [180.0 if q == -180.0 else q + 0.0 for q in fixed]


def live(line, r, f):
    """does this ramp still count on tick f (nothing later has taken over)?"""
    return [x for x in line if x[0] <= f][-1][:2] == (r[1], r[2])


def ramps(rows, ok, size):
    """commands (from, to, xyz, relative, ease) -> [(from, to, x, y, z, ease)] with absolute values that never overlap

    A relative value multiplies the present one. Commands that run at once each write on every tick, in the order of the file: the
    later one is seen, and when it is done the earlier one goes on on its own way (Encore's 2, x1.2 and 185-234 to 3.5 all begin
    together: the 1.2 lasts for one tick). A piece of an eased way is written tick by tick."""
    rows = of_size(rows, ok, size)
    if not rows:
        return []
    f0, f1 = min(r['from'] for r in rows), max(r['to'] for r in rows)
    base = [1.0] * 3
    v, begin, goal, val, who = base, {}, {}, {}, {}

    def on_way(i, f):
        r = rows[i]
        t = ease(r.get('ease', 0), (f - r['from']) / (r['to'] - r['from'])) if r['to'] > r['from'] else 1.0
        return [p * (1 - t) + q * t for p, q in zip(begin[i], goal[i])] if t < 1.0 else list(goal[i])
    for f in range(f0, f1 + 1):
        for i, r in enumerate(rows):
            if r['from'] == f:
                x = [float(q) for q in r['xyz']]
                begin[i], goal[i] = v, [p * q for p, q in zip(v, x)] if r.get('rel') else x
            if r['from'] <= f <= r['to']:
                v, who[f] = on_way(i, f), i
        val[f] = v
    out, last = [], base

    def near(p, q):
        return all(abs(x - y) <= 1e-6 * max(1.0, abs(x), abs(y)) for x, y in zip(p, q))

    def put(x, y, w, e=0):
        nonlocal last
        if x < y or not near(w, last) or not out:
            out.append((x, y, *w, e))
        last = w
    f = f0
    while f <= f1:
        if f not in who:
            f += 1
            continue
        i, g = who[f], f
        while g < f1 and who.get(g + 1) == i:
            g += 1
        r = rows[i]
        if r['from'] == r['to']:
            put(f, f, goal[i])
        else:
            if f == r['from']:                               # (what stood there as it began, also from a command of the same tick)
                if not near(begin[i], last) or not out and not near(begin[i], base):
                    put(f, f, begin[i])
            else:
                put(f, f, val[f])
            if f == r['from'] and g == r['to']:
                put(f, g, goal[i], r.get('ease', 0))
            else:
                h = who.get(g + 1)
                end = g + 1 if g < r['to'] and h is not None and rows[h]['from'] == g + 1 else g    # (the next one begins where this one is)
                x = f
                while x < end:
                    y = end if not r.get('ease', 0) else x + 1
                    put(x, y, on_way(i, y))
                    x = y
        f = g + 1
    return out


def variants(s, make):
    """make(size) for the sizes the set's commands ask for -> [(row, size)], what is the same for both once"""
    own = int(s['conditions'].get('target_size', 0) or 0)
    if own:
        return [(r, 0) for r in make(own)]
    if not any(r['conditions'].get('target_size') for k in ('track', 'scale', 'turns', 'arcs', 'aims') for r in s[k]):
        return [(r, 0) for r in make(0)]
    a, b = make(63), make(62)
    return [(r, 0) for r in a] if a == b else [(r, 63) for r in a] + [(r, 62) for r in b]


def build(key, script, sets, joints, ok, notes):
    """the sets of a key as dmpl.py has them

    joints  {key: {group of a model: {name of a node: its number}}}
    ok      function: do these conditions hold (whatever they say of the target's size)?
    notes   a list that takes what could not be said exactly"""
    def numbered(t):
        if t['kind'] != 'model':
            return t
        return dict(t, ref=joints.get(key, {}).get(str(t['ref']), {}).get(t.get('node'), t['ref']))
    sets = [dict(s, conditions=s['conditions'] or {}, track=[numbered(t) for t in s['track']]) for s in sets]
    out, chosen = [], []
    for s in sets:
        plays, warn = ok(s['conditions']), []
        if key not in TWICE and plays and any(c.startswith('c') for c in s['conditions']):      # (the same set for two conditions)
            plays = not any(c['group'] != s['group'] and all(c[k] == s[k] for k in ('pack', 'start', 'end')) for c in chosen)
        if plays:
            chosen.append(s)
        fixed = {}

        def turning(size):
            listed, fixed[size] = turns(s, states(s, script, size, ok, [], sets), ok, size, s['start'], s['end'] if s['stop'] is None else s['stop'], warn)
            return listed
        places = variants(s, lambda size: states(s, script, size, ok, warn, sets))
        sizes = variants(s, lambda size: ramps([x for x in s['scale'] if x['xyz'] is not None], ok, size))
        turn = variants(s, turning)
        arcs = variants(s, lambda size: [(r['from'], r['to'], *r['v'], r['axis']) for r in of_size(s['arcs'], ok, size)])
        aim = variants(s, lambda size: aims(s, states(s, script, size, ok, [], sets), ok, size, s['end']))
        if plays:
            notes += ['%s %s%s' % (key, '' if w.startswith(s['pack']) else s['pack'] + ': ', w) for w in sorted(set(warn))]
        if len(places) > 255 or len(sizes) > 255 or not all(0 < q['pct'] < 256 for q, _ in places):
            raise ValueError('%s %s: its places do not fit the file' % (key, s['pack']))
        more = b''
        if arcs or aim or any(sum(q in (0, size) for _, q in turn) > 1 for size in (62, 63)):
            more = struct.pack('>4H', len(turn), len(arcs), len(aim), 0)
            more += b''.join(struct.pack('>hhfffBB2x', *r[:5], size, r[5]) for r, size in turn)
            more += b''.join(struct.pack('>hhffffBB2x', *r[:6], size, r[6]) for r, size in arcs)
            more += b''.join(struct.pack('>hhBBBBhH', *r[:4], size, *r[4:]) for r, size in aim)
        head = struct.pack('>48shhhBBBBHIIfff', s['pack'].encode()[:47], s['start'], s['end'], -1 if s['stop'] is None else s['stop'],
                           int(s['conditions'].get('target_size', 0) or 0), not plays, len(places), len(sizes), s['group'] & 0xFFFF, 0, 0,
                           *map(float, fixed.get(63) or next(iter(fixed.values()))))
        out.append(dict(
            head=head, list=more,
            tracks=b''.join(struct.pack('>hhBBBBfffhBBBBBB', q['a'], q['b'], q['kind'], q['node'], q['who'] & 0xFF, q['point'], *q['offset'],
                                        q['ref'], q['poke'], q['glide'], size, q['mark'], q['ease'], 0 if q['pct'] == 100 else q['pct'])
                            for q, size in places),
            scales=b''.join(struct.pack('>hhfffBB2x', a, b, x, y, z, size, e) for (a, b, x, y, z, e), size in sizes)))
    return out
