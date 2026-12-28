"""The places, sizes and turns of Scarlet's effect sets from the commands of their timelines, as entries of the game's file.

What the commands say:
  SetTranslation        puts the object at a node of ATK, DEF or another object, once, or glides there (its own ease); the offset
                        counts in that one's own axes (+z ahead of it), in metres. It never turns the object. Without a target: so
                        much further in the object's own axes.
  AttachTransform       goes along with the node for its span, then stays.             CastRay (0 -20 0)   down on the ground.
  SetCenterPosition     puts it in the middle of the field, on the ground below the place where its ray begins.
  SetRotationtoTarget   its z looks at a node (AxisType 1: only about the vertical), for its whole span.
  SetRotationByTarget   the turn of ATK or DEF, plus an offset.                        SetRotation         absolute or added.
  SetScale              absolute or multiplied, with an ease.                          Shake               a swing: metres, cycles, axis.
  (AdjustScaleTarget, IsAdjustScale: by the body's size, which the player does with every set.)

The sets, their packs, times and groups are those of the first edition. Left as they were: a set that hangs on a prop, and the length
of the beams that the player stretches between the two. 860 and 865 (several strikes in one call) keep their scene; what a strike sets
and how large it is is the source's. 920 stays: its shot comes from the game's own bullets."""
import math
import struct

import dmxk
import entries

SIDE = {'ATK': 0, 'DEF': 1, 'DEF01': 1}
NODE = {'': 0, 'origin': 0, 'eff_center01': 15, 'eff_center': 0, 'eff_front01': 5, 'eff_overhead01': 4, 'eff_headcenter01': 6,
        'eff_rangeattack01': 2, 'eff_rangeattack02': 2, 'eff_attack01': 12, 'feeler_e_02': 6}       # (`eff_center` is no node of any body)
LEFT_OUT = dict(Target='', Node='', EasingType=0, isRelative=False, AxisType=0, OffsetRotateX=0.0, OffsetRotateY=0.0, Offset=[0.0] * 3,
                Rotation=[0.0] * 3, StartRate=0.0, EndRate=0.0, StartDec=0.0, EndDec=0.0, ShakeAxis=0, RayEnd=[0.0] * 3)
PLACES = ('SetTranslation', 'SetCenterPosition', 'AttachTransform', 'SetScale', 'SetLengthScale', 'SetRotationByTarget', 'SetRotation',
          'SetRotationtoTarget', 'SetRotationFront', 'Shake')
# keys whose scene was put together by hand and whose sets are the objects of one timeline: their ends and groups come from there too
COMPOSED = ('move-851', 'move-888', 'move-20888', 'move-906', 'move-30906', 'move-907', 'move-911', 'move-20911')
IN_PAIRS = 'move-907'                                                   # (its flashes and starts stand in pairs, not as in the timeline)
BEAMS = {('move-851', 'beam'), ('move-888', 'beam01'), ('move-20888', 'beam01'), ('move-907', 'beam02')}      # (the player stretches these)
MUZZLE = {'move-907': {'eff_attack01': 2}}      # (Fickle Beam's muzzle stands where its beam starts: at the middle head)
SKY = ('move-906', 'move-30906')                # (shots out of the sky over the target: their way in the target's own metres)
CLUB = '904'                                    # (its aura hangs on the club)
SAME = ('move-920', 'move-40913')               # (made for one body of 4.5 m; the same as 913 for a partner)
# {key: {pack: (size, stands at the target's front, turn about the vertical)}}
MERGED = {'move-860': {'ew0860_hit': (150.0, True, 0.0)},
          'move-865': {'ew0865_in': (140.0, False, None), 'ew0865_body': (80.0, False, None), 'ew0865_hit': (150.0, True, 180.0)}}
# The five Torques are made for a car (its middle is 1.6 m up; about 4 m high and wide, 8 m long) and played for no other body. The
# player's centimetre belongs to a body of 130 cm that is about as long as it is high: a third of the car, and shorter. What is about the
# body or bursts at its front gets that share (side, up, ahead); the flames before the car keep their shape, from nose to nose, and begin
# low enough to wrap a body without wheels under it (the last two: cm ahead, cm up).
CAR = {'move-%d' % n: {'charge': (0.33, 0.33, 0.2, 0.0, 0.0), 'drive': (0.33, 0.33, 0.33, -0.33 * 400.0, -25.0),
                       'attack': (0.33, 0.33, 0.2, 0.0, 0.0)} for n in range(896, 901)}
CAR_MIDDLE = 160.0
LANE, OURS = 600.0, 440.0                       # so far apart (cm) stand the two of a battle there, and here
MIDDLE = 7.0                                    # the middle of a battle's stage there, in metres from the user's feet
FAR = 400.0                                     # an offset that goes this far toward the other one is a place on the lane


class Set:
    """one set's commands in the form entries.py takes them, as if a script of Sword had said it"""

    def __init__(self, key, r, notes):
        self.key, self.r, self.notes, self.n = key, r, notes, 0
        self.track, self.turns, self.aims, self.arcs = [], [], [], []
        self.scale = [dict(cmd='c104', **{'from': 0, 'to': 0}, xyz=[100.0] * 3, conditions={})]
        self.at, self.faces = None, None                                # (who, point, offset) now; whom its z points to
        self.unit = 1.0

    def row(self, rows, a, b, **q):
        self.n += 1
        rows.append(dict(q, n=self.n, conditions={}, **{'from': a, 'to': b}))

    def place(self, a, b, who, point, off, ease=0, axes=None, along=0):
        self.row(self.track, a, b, cmd='c99', kind='ground', node='point %d' % point, side_param=who, offset=list(off), ease=ease,
                 axes=axes or [1, 1, 1], along=along, turn=0, ref=None)
        self.at = (who, point, list(off))

    def world(self, a, b, who, off, ease):
        """a place on the lane, in the units of our own field, from the middle"""
        s = OURS / LANE
        x, y, z = (v * s for v in off)
        a = min(a, b - 1)                                               # (never on one tick alone: the player takes such a place for one at one of the two)
        self.row(self.track, a, b, cmd='c98', kind='world', node=None, side_param=None,
                 offset=[x, y, z - OURS / 2] if who else [-x, y, OURS / 2 - z], ease=ease, ref=None)
        self.unit = s

    def translation(self, a, b, q, ray, objects):
        off, target = [100.0 * v for v in q.get('Translation', (0, 0, 0))], q['Target']
        if not target:
            if not any(off) or self.at is None:                         # (None: it hangs on a prop)
                return
            who, point, was = self.at
            x, y, z = off                                               # (its own axes: +z is what it looks at)
            if self.faces is not None and self.faces == who:
                x, z = -x, -z
            self.place(a, b, who, point, [was[0] + x, was[1] + y, was[2] + z], q['EasingType'])
            return
        if target not in SIDE:                                          # (on another object: where that one is on this tick)
            keep = []
            for t in self.other(target, a, objects).track:              # (the last place that sets all axes, and what came after it)
                if t['axes'] == [1, 1, 1]:
                    keep = []
                keep.append(t)
            for t in keep:
                self.place(a, b, t['side_param'], int(t['node'].split()[1]),
                           [p + (v if x else 0.0) for p, v, x in zip(t['offset'], off, t['axes'])], q['EasingType'], t['axes'])
            return
        who, point = SIDE[target], self.node(q['Node'])
        if self.key in CAR and who == 0:
            self.car(a, b, off, q['EasingType'], objects.get(target, []))
        elif self.key in SKY and off[2] >= FAR:
            self.place(a, b, who, point, off, q['EasingType'])
        elif off[2] >= LANE:                                            # (at the other one or behind: as far behind as there)
            self.place(a, b, who, point, [off[0], 0.0 if ray else off[1], off[2] * OURS / LANE], q['EasingType'])
        elif off[2] >= FAR:                                             # (between the two, and it reaches over to the other: Gigaton Hammer)
            self.world(a, b, who, off, q['EasingType'])
        elif ray and point == 5:                                        # (under the front of the body)
            self.place(a, a, who, 16, [0.0] * 3)
            self.place(a, a, who, 5, [off[0], 0.0, off[2]], axes=[1, 0, 1])
        elif ray:
            self.place(a, b, who, 16 if point == 15 else point, [off[0], 0.0, off[2]], q['EasingType'])
        else:
            self.place(a, b, who, point, off, q['EasingType'])

    def share(self):
        return CAR[self.key][self.r['pack'].split('_')[1].rstrip('0')]

    def car(self, a, b, off, ease, its):
        """what is about the car: about our body, whatever its size, and with it wherever it goes"""
        for c, f, t, q in its:                                          # (it counts from where the car was: what that one drives meanwhile)
            if c == 'SetTranslation' and f == a and t >= b > a:
                off = [v - 100.0 * w for v, w in zip(off, q['Translation'])]
        share = self.share()
        x, y, z = (v * s for v, s in zip(off, share))
        if off[1] < 50.0:                                               # (on the ground: the eruption where it stops)
            self.place(a, b, 0, 0, [x, y, z], ease)
            return
        y, z = round(y - share[1] * CAR_MIDDLE + share[4], 3), z + share[3]
        if self.at is None:
            self.place(a, a, 0, 15, [x, y, z], along=1)
            return
        step = [v - w for v, w in zip((x, y, z), self.at[2])]           # (it falls back a little, or gains on it)
        self.row(self.track, a, b, cmd='c98', kind='offset', node=None, side_param=None, offset=[-step[0], step[1], -step[2]], ease=ease, ref=None)
        self.at = (0, 15, [x, y, z])

    def node(self, name):
        return MUZZLE.get(self.key, {}).get(name, NODE.get(name))

    def near(self, name, f, objects):
        """the way to another object of the same body, in that one's own axes (None: it stands elsewhere)"""
        (w, p, to), (who, point, off) = self.other(name, f, objects).at, self.at
        ground = (0, 16, 32)
        return [b - a for a, b in zip(off, to)] if w == who and (p == point or (p in ground and point in ground)) else None

    def other(self, name, f, objects):
        """another object of the timeline as it is on tick f"""
        o = Set(self.key, self.r, self.notes)
        for c, a, b, q in objects[name]:
            if a <= f:
                o.command(c, a, min(b, f), q, objects[name], objects)
        if not o.track:
            raise ValueError('%s: the object %s has no place' % (self.key, name))
        return o

    def command(self, c, a, b, q, on, objects):
        q = {**LEFT_OUT, **q}
        q.update({k: '' for k in ('Target', 'Node') if q[k] == '0'})
        if c == 'SetTranslation':
            ray = q.get('RayCast') or any(n == 'CastRay' and f == a and {**LEFT_OUT, **p}['RayEnd'][1] < 0 for n, f, _, p in on)
            self.translation(a, b, q, ray, objects)
        elif c == 'SetCenterPosition':
            x, _, z = ([p['RayStart'] for n, _, _, p in on if n == 'CastRay'] or [(0.0, 0.0, 0.0)])[-1]
            self.translation(a, b, dict(LEFT_OUT, Target='ATK', Translation=[x, 0.0, MIDDLE + z]), True, objects)
        elif c == 'AttachTransform':
            if q['Target'] in SIDE:
                off = [100.0 * v for v in q.get('Translation', (0, 0, 0))]
                self.place(a, a, SIDE[q['Target']], self.node(q['Node']), off, along=1)
                self.row(self.track, b + 1, b + 1, cmd='c111', kind='stay', node=None, offset=None, side_param=None, ref=None)
        elif c == 'SetScale':
            v = [float(x) for x in q['Scale']]
            self.row(self.scale, a, b, cmd='c104', xyz=v if q['isRelative'] else [100.0 * x for x in v], rel=1 if q['isRelative'] else 0,
                     ease=q['EasingType'])
        elif c == 'SetLengthScale' and q['Target'] not in SIDE:         # (as long as the way to there; the beams between the two are the player's)
            v, way = list(self.scale[-1]['xyz']), math.dist(self.near(q['Target'], a, objects), (0, 0, 0))
            for k, n in enumerate('XYZ'):
                if q.get(n):
                    v[k] *= way / (100.0 * q['BaseLength'])
            self.row(self.scale, a, b, cmd='c104', xyz=v, rel=0, ease=0)
        elif c == 'SetRotationByTarget' and q['Target'] in SIDE:
            w, v = SIDE[q['Target']], [float(x) for x in q['Offset']]
            self.row(self.turns, a, b, cmd='c105', xyz=[v[0], v[1] + (0.0 if w else 180.0), v[2]], rel=0, ease=q['EasingType'])
            self.faces = 1 - w
        elif c == 'SetRotation':
            self.row(self.turns, a, b, cmd='c105', xyz=[float(x) for x in q['Rotation']], rel=1 if q['isRelative'] else 0, ease=q['EasingType'])
            if not q['isRelative']:
                self.faces = 0
        elif c == 'SetRotationtoTarget':
            self.look(a, b, q, objects)
        elif c == 'SetRotationFront' and q['Target'] not in SIDE:       # (else along the way of a body that runs at the other one)
            way = [t for t in self.track if t['to'] > t['from'] and t['to'] >= a - 1][-1]
            self.row(self.aims, a, a, cmd='c106', w=[way['side_param'], int(way['node'].split()[1]), 0.0, 1])
            self.faces = way['side_param']
        elif c == 'Shake':
            v = [100.0 * q['StartRate'], 100.0 * q['EndRate'], q['StartDec'], q['EndDec']]
            if v[0] or v[1]:
                self.row(self.arcs, a, b, cmd='c118', v=v, axis=q['ShakeAxis'])

    def look(self, a, b, q, objects):
        up, way = 0.0, None
        if q['Target'] not in SIDE and self.key in COMPOSED:
            way = self.near(q['Target'], a, objects)
        if way:                                                         # (at the same body: the same turn wherever that stands)
            x, y, z = way
            flat = math.hypot(x, z)
            self.row(self.turns, a, a, cmd='c105', rel=0, ease=0,
                     xyz=[-math.degrees(math.atan2(0.0 if q['AxisType'] == 1 else y, flat)) - float(q['OffsetRotateX']),
                          math.degrees(math.atan2(x, z)) + (0.0 if self.at[0] else 180.0) - float(q['OffsetRotateY']), 0.0])
            self.faces = None
            return
        if q['Target'] in SIDE:
            w, point = SIDE[q['Target']], self.node(q['Node'])
        else:                                                           # (another object: the point that one stands at)
            w, point, off = self.other(q['Target'], a, objects).at
            up = math.degrees(math.atan2(off[1], LANE))                 # (what it stands higher than that)
        turn = [-float(q['OffsetRotateX']) - up, -float(q['OffsetRotateY']), 0.0]
        last = [t for t in self.aims if t['cmd'] == 'c106']
        eased = q['EasingType'] and b > a and last and last[-1]['w'][:2] == [w, point]
        if not eased:
            self.row(self.aims, a, b, cmd='c106', w=[w, point, 0.0, 0 if q['AxisType'] == 1 else 1])
        if any(turn) or eased:                                          # (the same one, further turned on its way: Collision Course's wheel)
            self.row(self.turns, a, b if eased else a, cmd='c105', xyz=turn, rel=1, ease=q['EasingType'] if eased else 0)
        self.faces = w

    def done(self):
        if self.unit != 1.0:
            for t in self.scale:
                if not t.get('rel'):
                    t['xyz'] = [v * self.unit for v in t['xyz']]
        if self.key in CAR and self.at[0] == 0:
            for t in self.scale[1:]:
                t['xyz'] = [v * s for v, s in zip(t['xyz'], self.share()[:3])]
        r = self.r
        # An object that no command has turned lies as the world lies, and that is another way in every battle: it has no direction that
        # counts. It gets the one of the body it stands at as it begins (so has a set that goes along: with the body's turn).
        on = [t for t in self.track if t['from'] <= r['start'] and t['kind'] != 'stay']
        who = [t['side_param'] if t['kind'] == 'ground' else 1 for t in on]
        # It looked at something before it began, from another place than the one it begins at: the way it looked then (level) stays.
        for k, t in enumerate(self.aims):
            if t['cmd'] == 'c106' and t['to'] < r['start'] and any(p['n'] > t['n'] and p['from'] > t['to'] and p['from'] == p['to'] for p in on):
                then = [p for p in on if p['n'] < t['n']][-1]
                w = then['side_param']
                away = w == 0 if t['w'][0] != w else (then['offset'][2] > 0) == (w == 1)
                self.row(self.turns, t['from'], t['from'], cmd='c105', xyz=[0.0, 180.0 if away else 0.0, 0.0], rel=0, ease=0)
                self.turns[-1]['n'] = t['n']
                self.aims[k] = None
        self.aims = [t for t in self.aims if t]
        self.turns.sort(key=lambda t: t['n'])
        self.turns.insert(0, dict(cmd='c105', n=-1, xyz=[0.0, 0.0 if who and who[-1] == 1 else 180.0, 0.0], rel=0, ease=0, conditions={},
                                  **{'from': 0, 'to': 0}))
        return dict(pack=r['pack'], start=r['start'], end=r['end'], stop=r['stop'], group=r['group'], conditions={}, track=self.track,
                    scale=self.scale, turns=self.turns, arcs=self.arcs, aims=self.aims)


def rows(key, sets, length, events):
    """the key's sets with the object each one belongs to: its name and commands; the first edition has them in the timeline's order"""
    objects = {}
    for name, *rest in events:
        objects.setdefault(name, []).append(tuple(rest))
    begun = [(name, a) for name, c, a, _, _ in events if c == 'Emit']
    if key == IN_PAIRS:
        flashes, starts, small = begun[:5], begun[5:10], sorted(begun[10:14])
        begun = [x for pair in zip(flashes, starts) for x in pair] + small + begun[14:]
    out = []
    for s, (name, a) in zip(sets, begun, strict=True):
        start, end, stop, group = *struct.unpack_from('>3h', s['head'], 0x30), struct.unpack_from('>H', s['head'], 0x3A)[0]
        if start != a:
            raise ValueError('%s: the set %s begins at %d, its object at %d' % (key, dmxk.cstr(s['head'][:48]), start, a))
        stop = None if stop < 0 else stop
        if key in COMPOSED:
            stops = [(f, q) for c, f, _, q in objects[name] if c == 'Stop']
            stop, end = stops[0][0] if stops else None, next((f for f, q in stops if q['Kill']), length - 1)
            if (key, name) not in BEAMS:
                group &= 0x0FFF                                         # (Twin Beam's charge: its turn is in its list now)
        out.append(dict(pack=dmxk.cstr(s['head'][:48]), start=start, end=end, stop=stop, group=group, object=name,
                        commands=[c for c in objects[name] if key in COMPOSED or c[1] <= end]))
    return out, objects


def anew(key, old, length, events, notes):
    """the key's sets with new places"""
    sets, objects = rows(key, old, length, events)
    out = []
    for r, o in zip(sets, old):
        # on a joint that only one Pokemon has (Tachyon Cutter's horns): as it was composed for all bodies
        if key in COMPOSED and any(q.get('Node') and q.get('Target') in SIDE and q['Node'] not in NODE for *_, q in r['commands']):
            out.append(o)
            continue
        s = Set(key, r, notes)
        for c, a, b, q in r['commands']:
            if c in PLACES:
                s.command(c, a, b, q, r['commands'], objects)
        n = entries.build(key, 'ew' + key[5:], [s.done()], {}, lambda c: True, notes)[0]
        w = o['head']
        head = bytearray(n['head'])
        head[0x36:0x38] = w[0x36:0x38]
        if key.endswith(CLUB) and 6 in o['tracks'][4::0x1C]:
            out.append(o)
        elif r['group'] & 0xC000 == 0x4000:                             # (a beam: only where it starts, and in a composed scene how wide it is)
            beam, sizes = bytearray(w), o['scales']
            beam[0x32:0x36], beam[0x38] = head[0x32:0x36], head[0x38]
            if key in COMPOSED:
                sizes = sizes[:4] + n['scales'][-0x14:][4:12] + sizes[12:]
            out.append(dict(o, head=bytes(beam), tracks=n['tracks'], scales=sizes))
        else:
            out.append(dict(n, head=bytes(head)))
    return out


def merged(key, old):
    """860 and 865: what one strike sets"""
    out = []
    for o in old:
        size, front, turn = MERGED[key][dmxk.cstr(o['head'][:48])]
        head, tracks = bytearray(o['head']), bytearray(o['tracks'])
        if head[0x38] != 1 or head[0x39] != 1:
            raise ValueError('%s: a set with more than one place' % key)
        if front:
            tracks[5], tracks[7], tracks[8:20] = entries.SELF, 5, bytes(12)
        if turn is not None:
            head[0x44:0x50] = struct.pack('>3f', 0.0, turn, 0.0)
        out.append(dict(o, head=bytes(head), tracks=bytes(tracks), scales=o['scales'][:4] + struct.pack('>3f', size, size, size) + o['scales'][16:]))
    return out


def places(key, old, scenes, notes):
    """the sets of one of Scarlet's keys, the places from its timeline; old: the first edition's sets, as dmpl.py has them"""
    if key in MERGED:
        return merged(key, old)
    if key in SAME:
        return old
    return anew(key, old, *scenes.timeline(int(key[5:])), notes)
