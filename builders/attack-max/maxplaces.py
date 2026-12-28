"""Where every set of a Max or G-Max Move stands, how it glides, turns, swings and grows, in the words of the player's place table
(layout: builders/attack-bake/dmpl.py). A track counts from a point of a Pokemon, a joint, the lens or a model of the script."""
import math
import struct

from entries import ease
import maxlens
import maxlimits
from maxscript import GIANT, NORMAL, rows, size
from maxstage import TARGET, USER, own
from maxturns import angles, matrix, product
from maxway import AIMED, FIELD, OWN_TURN, STAND, WORLD, Place, Script, along, measured
from script import stem

FLOOR = (0, 16, 32, 34)                         # points of a body that lie on the ground
FEET, GROUND = 16, 32                           # the ground under the middle of the body, the ground at its home
FRONT = (5, 30, 31, 33)
ALONG = 0x80                                    # mark of a track: it goes along with its point
WHOLE_FIELD = 2                                 # mark of a track: a place in the field of the giants
FIELD_Z = 1660.                                 # the target's side of that field
BALL_NODE, STAYS, TRAINER_NODE, HELD_BALL, POINT, LENS, MODEL = 1, 2, 3, 4, 5, 8, 9       # what a track counts from
MODEL_ENTRY = '@model'                          # the name of an entry that gives a model its place

# Sets that stand in the world of the script although they belong to one of the two: our shots look at that one, not at the
# script's empty place. (who, the point of the script's world that is its home; None: where the script has it then)
AT = {'eg759_main_hit': (TARGET, (0, 0, 0)), 'eg759_0025_mainhit': (TARGET, (0, 0, 0)), 'eg759_0922_main_hit': (TARGET, (0, 0, 0)),
      'eg757_0815_fire_bg': (TARGET, (0, 0, 0)), 'eg759_crack': (TARGET, (0, 0, 0)), 'eg759_0922_crack': (TARGET, (0, 0, 0)),
      'eg772_0892_kobushi_dosei': (USER, None), 'eg772_0892_charge_end_temae': (USER, None), 'eg772_0892_kobushi_trail': (USER, None)}
# Sword's own recall inside the returns: the game has its own
LEFT_OUT = {'return-switch': {'eg_down_scale_down02_shine', 'ee600_line', 'ee600_center', 'ee600_absorb'},
            'return-faint': {'eg_down_scale_down02_shine', 'ee600_line', 'ee600_center', 'ee600_absorb', 'ee620_cutin_down_g'}}
BALL = {'Waist': 1, 'loc_upper': 2, 'loc_lower': 3}
JOINT = {'Head': 6, 'Jaw': 2, 'Waist': 15, 'Spine3': 15, 'Origin': 0, 'RHand': 11, 'LHand': 12, 'RFoot': 13, 'LFoot': 14}
TRAINER = {'RHand': 5, 'RHandAttach': 5, 'Origin': 0, 'Waist': 1, 'Head': 4, 'locator': 7}
SMOKE, BLAST = 'eg765_0009_c3_smog', 'eg765_0009_c2_exp'                # of Cannonade
# What Sword hangs on every giant without a script: the storm, the lightning, the light on the floor. (set, group, point; 4 is
# the middle of the red cloud)
AURA = (('eg_cmn_G_Storm', 2, 4), ('eg_cmn_G_Thunder', 4, 4), ('eg_cmn_G_under_light', 8, 0))
AURA_KEY = 'giant-aura'


class Track:
    """from tick to tick at one place: glide (with ease, percent of the way) or there at once"""
    __slots__ = ('first', 'last', 'kind', 'node', 'who', 'point', 'offset', 'taken', 'sized', 'glide', 'mark', 'ease', 'percent')

    def __init__(self, first, last, anchor, glide=0, ease=0, percent=100., sized=0):
        self.first, self.last, self.glide, self.ease, self.percent, self.sized = first, last, glide, ease, percent, sized
        self.kind, self.node, self.who, self.point, offset, self.taken, self.mark = anchor
        self.offset = list(offset)

    def same(self, other):
        return (self.kind, self.node, self.who, self.point, self.mark) == (other.kind, other.node, other.who, other.point, other.mark) \
            and (self.kind != MODEL or self.taken == other.taken) and all(abs(x - y) < .01 for x, y in zip(self.offset, other.offset))

    def row(self):
        percent = 0 if abs(self.percent - 100) < .01 else max(1, min(255, round(self.percent)))
        return (self.first, self.last, self.kind, self.node, self.who & 255, self.point, *[round(float(v), 4) + 0. for v in self.offset],
                self.taken, self.sized, self.glide, self.mark, self.ease if self.glide else 0, percent)

    def axes(self):
        """what the player turns a set on this track with: the user's axes, the world's, the lens or a model"""
        if self.kind in (BALL_NODE, TRAINER_NODE, HELD_BALL) or self.kind == POINT and self.who == USER:
            return 'user'
        return 'world' if self.kind == POINT else 'lens' if self.kind == LENS else 'model'


def moving(segments, tick, start=(0., 0., 0.)):
    """the value of a line of changes (first, last, from, to, ease) at a tick"""
    now = list(start)
    for first, last, a, b, code in segments:
        if first > tick:
            break
        k = 1. if tick >= last else ease(code, (tick - first) / (last - first))
        now = [x + (y - x) * k for x, y in zip(a, b)]
    return now


def near(v, other):
    """the same angles, whole turns added until they are nearest to others"""
    return [x + 360. * round((n - x) / 360.) for x, n in zip(v, other)]


class Placer(Script):
    """the ways of a script in the player's words"""

    def nearest(self, place, tick):
        d = [math.hypot(place.offset[0] - p[0], place.offset[2] - p[2]) for p in (self.stage.at(USER, tick), self.stage.at(TARGET, tick))]
        return USER if d[0] < d[1] else TARGET

    def in_world(self, name, place, tick, held):
        """a place in the world, counted from the home of the one it belongs to. held: what the set was counted from before"""
        v = place.offset
        if held is None:
            if name in AT:
                who, home = AT[name]
                held = (who, home or self.stage.at(who, tick))
            elif self.key.endswith('-shock') and min(math.hypot(v[0] - p[0], v[2] - p[2]) for p in
                                                     (self.stage.at(USER, tick), self.stage.at(TARGET, tick))) > 400:
                held = (FIELD, None)
            else:
                who = self.nearest(place, tick)
                held = (who, self.stage.at(who, tick))
        who, home = held
        if who == FIELD:
            return (POINT, 0, TARGET, GROUND, [v[0], v[1], v[2] + FIELD_Z], -1, WHOLE_FIELD), held
        return (POINT, 0, who, GROUND, own(who, [v[0] - home[0], v[1], v[2] - home[2]]), -1, 0), held

    def at_points(self, name, place, tick):
        """a place counted from points of a Pokemon, maybe with single axes in the world"""
        base, v = place.base, place.offset
        who = next(b for b in base if b[0] == 'point')[1]
        home = self.stage.home(who) if name == BLAST else self.stage.at(who, tick)
        home[1] = 0.
        offset = own(who, [v[k] - (home[k] if base[k][0] == 'world' else 0) for k in range(3)])
        high = base[1][2] if base[1][0] == 'point' else None
        flat = [base[k][2] for k in (0, 2) if base[k][0] == 'point']
        if high is None or high in FLOOR:
            point = FEET if any(p not in FLOOR for p in flat) else flat[0] if flat else high
        else:
            other = any(p != high for p in flat) or any(base[k][0] == 'world' for k in (0, 2))
            point = 15 if other and high in FRONT else high                     # its height only, not its place at the front
        return (POINT, 0, who, point, offset, -1, ALONG if place.along else 0)

    def anchor(self, name, place, tick, held):
        """((what it counts from, node, who, point, offset, reference, mark), held)"""
        base, v, kind = place.base[0], place.offset, {b[0] for b in place.base}
        if kind == {'camera'}:
            return (LENS, 0, 0, 0, v, -1, 0), held
        if kind == {'model'}:
            return (MODEL, 8, 1, 0, v, base[1], 0), held
        if kind == {'trainer'}:
            ball = base[2] == 'loc_ob_ball'
            return (HELD_BALL if ball else TRAINER_NODE, 6 if ball else TRAINER.get(base[2], 5), 0, 0, own(USER, v), -1, 0), held
        if kind == {'ball'}:
            if base[1] == 4:                    # (the one in the trainer's hand)
                return (HELD_BALL, 6, 0, 0, [0., 0., abs(v[2])], -1, 0), held
            return (BALL_NODE, BALL[base[2]], 1, 0, own(USER, v), -1, 0), held
        if kind == {'joint'}:
            way = measured(self.key, base[2])
            if way:
                return (POINT, 0, base[1], GROUND, [x + y for x, y in zip(v, along(way, tick))], -1, 0), held
            return (POINT, 0, base[1], JOINT.get(base[2], 15), v, -1, ALONG), held
        if kind == {'world'}:
            return self.in_world(name, place, tick, held)
        if name == SMOKE:                       # before the body, but as high as the great barrel
            return (POINT, 0, USER, 5, [0., 650., 300.], -1, 0), held
        return self.at_points(name, place, tick), held

    def tracks(self, name, way, start, end):
        out, held, taken = [], None, None
        for step in way.steps:
            if step.first > end and out:
                continue
            place = step.place
            if place is None:
                last = out[-1]
                out.append(Track(step.first, step.first, (STAYS, last.node, last.who, 0, (0, 0, 0), -1, 0), sized=last.sized))
                continue
            if not step.glide and all(b == WORLD for b in place.base):
                held = None                     # a new place in the world: counted anew
            anchor, held = self.anchor(name, place, step.taken, held)
            t = Track(step.first, step.last if step.glide else step.first, anchor, step.glide, step.ease, step.percent)
            fixed = t.kind != POINT or t.mark & ALONG or t.mark & 15 or t.point == GROUND       # the same on every tick
            if t.kind == POINT and not fixed and step.taken != step.first:
                t.taken = step.taken
            if out and out[-1].last <= t.first and out[-1].same(t) and (fixed or taken == step.taken):
                continue
            if out and t.glide and out[-1].mark & ALONG:        # it no longer goes along: it starts from where it is now
                last = out[-1]
                if last.first == t.first:
                    last.mark &= ~ALONG
                else:
                    out.append(Track(t.first, t.first, (last.kind, last.node, last.who, last.point, last.offset, -1, last.mark & ~ALONG)))
            while out and not t.glide and out[-1].first == t.first and not (out[-1].glide and out[-1].last > t.first):
                out.pop()                       # the last word of a tick counts
            t.sized = place.sized
            out.append(t)
            taken = step.taken
            barrel = place.along and place.base[0][0] == 'joint' and measured(self.key, place.base[0][2])
            if barrel:
                till = min([s.first for s in way.steps if s.place is not None and s.first > step.first], default=end)
                for before, mark in zip([None] + barrel, barrel):
                    if t.first < mark[0] < till:
                        offset = [x + y for x, y in zip(place.offset, mark[1:])]
                        if any(abs(x - y) > 1 for x, y in zip(offset, out[-1].offset)):
                            out.append(Track(max(t.first, before[0]), mark[0], (POINT, 0, t.who, GROUND, offset, -1, 0), 1))
        if not out:
            out = [Track(start, start, self.anchor(name, Place(), start, None)[0])]      # the middle of the world
        return out

    # ---------------------------------------------------------------- one set, one model
    def effect(self, row):
        way = self.effect_way(row)
        stops = [r.start for r in self.early(row) + self.commands(row, 96, 119) if r.idx == 96]
        return self.placed(stem(row), row, way, row.end if row.end > row.start else self.last_tick(), min(stops) if stops else -1)

    def model(self, row):
        way = self.object_way(self.alive(self.objects, row.group, row.start))
        return dict(self.placed(stem(row), row, way, row.end, -1), name=MODEL_ENTRY)

    def placed(self, name, row, way, end, stop):
        tracks = self.tracks(name, way, row.start, end)
        return dict(name=name, group=row.group, start=row.start, end=end, stop=stop, tracks=[t.row() for t in tracks], sizes=size_rows(way),
                    turns=turn_rows(way, tracks), arcs=[(first, last, *v) for first, last, v, _ in way.arcs], aims=way.aims)


def turn_rows(way, tracks):
    """[(from, to, x, y, z, ease)]: a set's turn in the axes of the place it has then; after an aim, in the aimed axes"""
    outer, inner, aims = [], [], []             # turns in the world, in the set's own axes; the ticks it aims at

    def add(line, first, last, v, relative, code):
        now = moving(line, first)
        line.append((first, last, now, [x + y for x, y in zip(now, v)] if relative else list(map(float, v)), code))
    for first, last, kind, v, relative, code in way.turns:
        if kind == AIMED:
            aims.append(first)
            inner[:] = [x for x in inner if x[1] <= first]
            inner.append((first, first, moving(inner, first), [0., 0., 0.], 0))
        elif kind == OWN_TURN:
            add(inner, first, last, v, relative, code)
        elif not aims or aims[-1] > first:
            add(outer, first, last, v, relative, code)
        elif relative:
            add(inner, first, last, v, relative, code)
    aimed = aims[0] if aims else 1 << 30
    changes = [(t.first, t.axes()) for t in tracks if t.kind != STAYS]

    def axes(tick):
        now = changes[0][1]
        for first, name in changes:
            if first <= tick:
                now = name
        return now

    def turn(tick, close=(0, 0, 0)):
        own_turn, frame = moving(inner, tick), axes(tick)
        if tick >= aimed or frame == 'model':
            return own_turn
        v = moving(outer, tick)
        if frame == 'lens':
            return v if not any(own_turn) else [x + y for x, y in zip(v, own_turn)]
        if frame == 'user':
            v = [v[0], v[1] - 180., v[2]]
        if not any(own_turn):
            return v
        if abs(v[0]) < 1e-6 and abs(v[2]) < 1e-6:
            return [own_turn[0], v[1] + own_turn[1], own_turn[2]]
        return angles(product(matrix(v), matrix(own_turn)), close)
    out = []

    def write(first, last, v, code):
        v = [round(x, 4) + 0. for x in v]
        if out and first == last and out[-1][0] == out[-1][1] == first:
            out.pop()                           # the last word of a tick counts
        if not (out and out[-1][2:5] == tuple(v) and out[-1][1] <= first):
            out.append((first, last, *v, code))

    def upright(line, *ticks):
        return not any(moving(line, t)[k] for t in ticks for k in (0, 2))
    start = tracks[0].first
    cuts = {start, *[t for line in (outer, inner) for x in line for t in x[:2]], *[first for first, _ in changes], *aims[:1]}
    cuts = sorted(c for c in cuts if c >= start)
    now = near(turn(start), (0, 0, 0))
    write(start, start, now, 0)
    for i, cut in enumerate(cuts):
        if i:
            v = turn(cut, now)
            if axes(cut) == axes(cut - 1e-4):
                v = near(v, now)
            if any(abs(x - y) > .01 for x, y in zip(v, now)):
                write(cut, cut, v, 0)
                now = v
        if i + 1 == len(cuts):
            break
        end = cuts[i + 1]
        live = [x for line in (outer, inner) for x in line if x[0] <= cut and x[1] > cut and x[2] != x[3]]
        if not live:
            continue
        one = live[0]
        if len(live) == 1 and one[:2] == (cut, end) and (
                not any(moving(inner, cut)) and not any(moving(inner, end)) or one in inner and upright(outer, cut) or
                one in outer and upright(outer, cut, end) or cut >= aimed):       # one change alone: a single glide with its ease
            v = [x + (b - a) for x, a, b in zip(now, *one[2:4])] if one in inner or cut < aimed else turn(end - 1e-4, now)
            write(cut, end, v, one[4])
            now = v
        else:                                   # several at once: in steps of three ticks
            tick = cut
            while tick < end:
                following = min(end, tick + 3)
                now = near(turn(following - 1e-4, now), now)
                write(tick, following, now, 0)
                tick = following
    return out


def size_rows(way):
    """[(from, to, x, y, z, ease)]: sizes in full, not as factors"""
    out = []

    def now(tick):
        v = [1., 1., 1.]
        for first, last, goal, code in out:
            if tick >= last:
                v = list(goal)
            elif tick >= first:
                k = ease(code, (tick - first) / (last - first))
                v = [a + (b - a) * k for a, b in zip(v, goal)]
        return v
    for first, last, v, relative, code in way.sizes:
        if out and out[-1][0] <= first and out[-1][1] > last:
            continue                            # a longer change that has begun writes on after it
        if out and out[-1][1] > first and out[-1][0] < first:
            out[-1][1:] = [first, now(first), 0]
        elif out and out[-1][1] > first:
            out.pop()
        goal = [a * b for a, b in zip(now(first), v)] if relative else list(v)
        out.append([first, last, goal, code if last > first else 0])
    return [(first, last, *[round(x, 6) for x in v], code) for first, last, v, code in out]


# -------------------------------------------------------------------- the entries of a key
def playing(key, what):
    """the rows for sets ('effects') or models ('objects') that play for a normal target or a giant one, and the two readings"""
    read = {z: Placer(key, z) for z in (NORMAL, GIANT)}
    normal, giant = (getattr(read[z], what) for z in (NORMAL, GIANT))
    for r in normal + [x for x in giant if not any(x is y for y in normal)]:
        yield r, size(r), {z: read[z] for z in ((size(r),) if size(r) else (NORMAL, GIANT))}


def effects(key):
    """[(size of the target or 0, {size: places of the set})], in the order of the script"""
    if key == AURA_KEY:
        return [(0, {NORMAL: dict(name=name, group=group, start=0, end=32000, stop=-1, sizes=[], turns=[], arcs=[], aims=[],
                                  tracks=[(0, 32000, POINT, 0, USER, point, 0., 0., 0., -1, 0, 0, ALONG, 0, 0)])})
                for name, group, point in AURA]
    out = []
    for r, z, read in playing(key, 'effects'):
        if stem(r) not in LEFT_OUT.get(key, ()):
            out.append((r, z, {q: maxlens.hang(key, q, p.effect(r)) for q, p in read.items()}))
    order = {id(r): i for i, r in enumerate(rows(key))}
    return [(z, places) for r, z, places in sorted(out, key=lambda x: order[id(x[0])])]


def models(key):
    """the same for the models that are drawn. The balls of the entrance and of the returns are the game's own"""
    if key == AURA_KEY or key.startswith(('entrance', 'return')):
        return []
    return [(z, {q: p.model(r) for q, p in read.items()}) for r, z, read in playing(key, 'objects') if stem(r) != STAND]


def sized(places, kind):
    """the rows of both sizes, each with the size it is for (0: both)"""
    if len(places) == 1:
        return [(r, 0) for r in next(iter(places.values()))[kind]]
    normal, giant = places[NORMAL][kind], places[GIANT][kind]
    return [(r, 0) for r in normal] if normal == giant else [(r, NORMAL) for r in normal] + [(r, GIANT) for r in giant]


def packed(size_, places, model):
    """one set as builders/attack-bake/dmpl.py writes it"""
    x = places.get(NORMAL) or places[GIANT]
    tracks, sizes, turns, arcs, aims = [sized(places, kind) for kind in ('tracks', 'sizes', 'turns', 'arcs', 'aims')]
    assert len(tracks) < 256 and len(sizes) < 256, x['name']
    lists = b''
    if arcs or aims or any(sum(q in (0, z) for _, q in turns) > 1 for z in (GIANT, NORMAL)):
        lists = struct.pack('>4H', len(turns), len(arcs), len(aims), 0)
        lists += b''.join(struct.pack('>hhfffBB2x', *r[:5], q, r[5]) for r, q in turns)
        lists += b''.join(struct.pack('>hhffffBB2x', *r[:6], q, r[6]) for r, q in arcs)
        for (tick, who, point, degrees, up, more), q in aims:
            flags = (1 if degrees else 0) | (2 if up else 0) | (4 if more else 0)
            lists += struct.pack('>hhBBBBI', tick, tick, who, point, q, 1, (round(degrees * 10) & 0xFFFF) << 16 | flags)
    first = next((r for r, q in turns if q in (0, NORMAL)), turns[0][0] if turns else (0,) * 6)[2:5]
    first = [(v + 180.) % 360. - 180. if abs(v) > 180 else v for v in first]
    head = struct.pack('>48shhhBBBBHIIfff', x['name'].encode()[:47], x['start'], x['end'], x['stop'], size_, int(model), len(tracks),
                       len(sizes), x['group'] & 0xFFFF, 0, 0, *first)
    return dict(head=head, tracks=b''.join(struct.pack('>hhBBBBfffhBBBBBB', *r[:12], q, *r[12:]) for r, q in tracks),
                scales=b''.join(struct.pack('>hhfffBB2x', *r[:5], q, r[5]) for r, q in sizes), list=lists)


def entry(key):
    """every set of a key and every model"""
    sets = [(z, {q: maxlimits.begun(key, p) for q, p in places.items()}) for z, places in effects(key)]
    return [packed(z, places, False) for z, places in sets] + [packed(z, places, True) for z, places in models(key)]
