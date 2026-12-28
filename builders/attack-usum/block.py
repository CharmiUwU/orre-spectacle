"""A scene as a block of the bank: its models and particles, and where and when the script has them.

Where things stand. The script says for an effect: at Pokemon so-and-so, at a point of its body, so far beside it in ITS OWN frame (x its right, y up,
z ahead). The player's frame is the field's (z from the user to the target) for both, so at the target x and z change sign, and what takes over the
target's way of standing (word 8 of 36 and 49) is turned by half a turn. A placement is made once: it stays where the Pokemon stood at that moment
(the home nodes, and the way it had gone by then); 3e hangs it on the Pokemon.
How large. What belongs to a body (an effect's size, its place beside the body) is made ways.fit() times as large; what goes from one Pokemon to the
other keeps the whole way.
The script's commands:
  45 [model, ., kind]          a model; kind 2 stands before the camera
  58 [motion]  5a [speed]      its motion, and how fast it runs
  49 [who, part, x y z, share] its place at a Pokemon        48 [x y z]  its place on the field, or before the camera
  4b 4c [x y z, ., on top]     its size, its turn            4d [who, part]  turned toward that Pokemon
  5e                           a swing about its way         56 7f       a colour of its material, where its light comes from
  85                           a handful of pieces thrown out of a box
  32 [set, ., ., mode]         particles; mode 1 before the camera     33  no new ones from here on
  36 35 39 3a 3b               as 49 48 4b 4c 4d             3e 3d       hung on a Pokemon, on a joint of a model
  7b 7c 16                     a colour over the stage, the stage shown or hidden, a colour on one Pokemon"""
import struct

import numpy as np

import megafx
from joints import euler, place, turned
from megafx import (EV_BACKDROP, EV_PPLACE, EV_PSCALE, EV_PSET, EV_PSTOP, EV_PTURN, EV_STAGE, EV_TINT, KEY_COLOUR, KEY_PLACE, KEY_SCALE, KEY_TURN)
from usum_scripts import of_group
from ways import APART, LENS, fit, node_place, number, share, vector, ways

KEY_LIGHT = 8
FIELD = 7                             # the player's node at the user's own place
# The points of a body from its middle, for a body of 150 cm
PART = {2: (0, 37, 40), 8: (0, 37, 40), 4: (0, 75, 0), 6: (0, 45, 20), 7: (0, 50, 30), 5: (0, 0, 30)}
FLY = {(318, 2338), (169, 1966)}      # (script, set) whose particles fly the whole way themselves: their z is not made smaller
# (script, model) -> last tick: Sky Uppercut's fist waits 350 cm up, out of the 3DS's picture but not of the wide shot here
LAST = {(327, 5084): 98}
ARC = .7                              # how high a thrown thing flies: it belongs to the way as much as to the bodies
LIMIT = 1300.                         # no place is farther from its node than this (cm)


class Field:
    """what a body's frame is, for the scene being made"""

    def __init__(self, scene):
        self.alone, self.fit = scene.alone, fit(scene)
        self.way = ways(scene, recoil=False)[:, :, :3]

    def at(self, who, part, offset, frame, live=False):
        """-> the player's node, the place from it (cm, the field's frame). live: it goes along with the Pokemon"""
        who = 0 if self.alone else who
        place = (offset + np.array(PART.get(part, (0., 0., 0.)))) * self.fit
        if who == 1:
            place = place * [-1., 1., -1.]
        body = part not in (0, 16)
        if live:
            return 2 * who + body, place
        gone = self.way[min(2 * frame, len(self.way) - 1), who] * (0. if part == 16 else 1.)
        return FIELD + who + 2 * body, place + gone

    def turned(self, who):
        return who == 1 and not self.alone


class Way:
    """The places of one effect in cm from its first node, for every tick. A way from one Pokemon to the other is laid out in the player's field"""

    def __init__(self, r):
        self.node, self.first = None, 2 * r.first
        self.ticks = np.arange(2 * r.first, 2 * r.last + 2)
        self.places, self.lift = np.zeros((len(self.ticks), 3)), np.zeros((len(self.ticks), 3))

    def share_of(self, first, last, start):
        u = (self.ticks[start:] - 2 * first) / max(1., 2. * (last - first))
        return np.clip(u, 0., 1.)[:, None]

    def go(self, node, offset, first, last=0, part=1.):
        """to a place, from the frame `first` to `last` or at once, or so much of the way to it"""
        start = max(0, 2 * first - self.first)
        if start >= len(self.ticks):
            return
        goal = offset + node_place(node)
        if self.node is None:
            self.node = node
            self.places[:] = goal
            return
        now = self.places[start].copy()
        goal = now + (goal - now) * part
        self.places[start:] = now + (goal - now) * (self.share_of(first, last, start) if last > first else 1.)

    def follow(self, tick, node, places):
        """from a tick on along these places, and then where the last one is"""
        if self.node is None:
            self.node = node
        start, places = tick - self.first, places + node_place(node)
        n = min(len(places), len(self.ticks) - start)
        self.places[start:start + n] = places[:n]
        self.places[start + n:] = places[n - 1]

    def swing(self, q, size):
        """size and phase (in turns) run between two values, up (axis 1) or across (0)"""
        start = max(0, 2 * q.first - self.first)
        u = self.share_of(q.first, q.last, start)[:, 0]
        amount = number(q, 0) + (number(q, 1) - number(q, 0)) * u
        phase = number(q, 2) + (number(q, 3) - number(q, 2)) * u
        self.lift[start:] = 0.
        self.lift[start:, q.i(4)] = amount * np.sin(2 * np.pi * phase) * size

    def out(self):
        return self.places + self.lift - node_place(self.node)


def mirrored(v, back):
    """a turn (degrees about x, then y, then z) of something that stands turned round with the target"""
    return np.array([v[0], v[1] + 180., -v[2]]) if back else np.array(v)


def direction(start, goal):
    """the turn that brings +z onto the line between two places"""
    x, y, z = goal - start
    return -np.degrees(np.arctan2(y, np.hypot(x, z))), np.degrees(np.arctan2(x, z)), 0.


def told(records, command, times=False):
    """the sizes, turns or places the script gives something, as they are in the end: with a fourth word of 1 one goes on from what was there before
    (a size is multiplied, a turn or a place added) -> [(record, x y z)]"""
    out, now = [], None
    for q in records:
        if q.command == command:
            v = vector(q, 0)
            if q.i(3) == 1 and now is not None:
                v = now * v if times else now + v
            out.append((q, v))
            now = v
    return out


def shot_end(cuts, first, last):
    """what ends in the very frame its shot does is not seen in the next: the cut at its last frame, if there is one"""
    return next((c for c in cuts if 2 * last - 1 <= c <= 2 * last + 1 and c > 2 * first + 1), None) if last > first else None


def let_go(records, frame):
    """where a model's motion starts: Clamp's shell is held at its first frame while it grows, and snaps shut when it is let go"""
    speeds = [q for q in records if q.command == 0x5a]
    if not speeds:
        return frame
    if {q.f(0) for q in speeds} - {0., 1.} or not any(q.first == frame and q.f(0) == 0. for q in speeds):
        raise ValueError('a motion with a speed of its own')
    return next(q.first for q in speeds if q.first > frame and q.f(0) == 1.)


def corners(places, tolerance=.3):
    """the fewest ticks between which the way is as good as straight (cm)"""
    keep, open_ends = {0, len(places) - 1}, [(0, len(places) - 1)]
    while open_ends:
        a, b = open_ends.pop()
        if b - a <= 1:
            continue
        off = np.linalg.norm(places[a:b + 1] - np.linspace(places[a], places[b], b - a + 1), axis=1)
        j = int(np.argmax(off))
        if off[j] > tolerance:
            keep.add(a + j)
            open_ends += [(a, a + j), (a + j, b)]
    return sorted(keep)


def key(start, end, kind, values, constant=0, material=None):
    return dict(start=start, end=end, kind=kind, values=tuple(values), constant=constant, material=material)


def models_of(scene, numbers, parts, field, cuts):
    """what stands on the field -> [dict]; numbers: {(model, motion): number of the part}. (seen: the last tick it is drawn)"""
    out = []
    for k, r in enumerate(scene.records):
        if r.command != 0x45 or r.i(2) in (6, 11):
            continue
        model, kind, mine = r.i(0), r.i(2), list(of_group(scene.records, k))
        way, keys, back, aimed, size = Way(r), [], False, None, field.fit
        places = {id(q): v for q, v in told(mine, 0x48)}
        for q in mine:
            c = q.command
            if c == 0x49:
                way.go(*field.at(q.i(0), q.i(1), vector(q, 2), q.first), q.first, q.last, share(q, 5))
                if q.first == r.first and q.i(8):
                    back = field.turned(q.i(0))
            elif c == 0x48:
                # (the field's own middle, z to the user; before the lens: x right, y up, z ahead)
                v, size = places[id(q)], 1.
                if kind == 2:
                    way.go(LENS, v, q.first, q.last)
                else:
                    back = True
                    way.go(FIELD, v if scene.alone else np.array([-v[0], v[1], APART / 2 - v[2]]), q.first, q.last)
            elif c == 0x5e:
                way.swing(q, 1. if scene.alone else ARC)
            elif c == 0x4d:
                aimed = q
            elif c == 0x7f:
                x, y, z = vector(q, 0)
                keys.append(key(2 * q.first, 2 * q.last, KEY_LIGHT, (-x, y, -z, 0.)))
            elif c == 0x56:
                keys.append(key(2 * q.first, 2 * q.last, KEY_COLOUR, [q.f(j) for j in range(9, 13)], q.i(8), q.name()))
        if way.node is None:
            raise ValueError('Ultra Sun script %d: model %d has no place' % (scene.script, model))
        sizes, turns, start = told(mine, 0x4b, True), told(mine, 0x4c), 2 * r.first
        keys += [key(2 * q.first, 2 * q.last, KEY_SCALE, (*v * size, 0.)) for q, v in sizes]
        keys += [key(2 * q.first, 2 * q.last, KEY_TURN, (*mirrored(v, back), 0.)) for q, v in turns]
        if size != 1. and not any(q.first == r.first for q, _ in sizes):
            keys.append(key(start, start, KEY_SCALE, (size, size, size, 0.)))
        if aimed is not None:
            node, offset = field.at(aimed.i(0), aimed.i(1), np.zeros(3), aimed.first)
            keys.append(key(start, start, KEY_TURN, (*direction(way.places[0], offset + node_place(node)), 0.)))
        elif back and not any(q.first == r.first for q, _ in turns):
            keys.append(key(start, start, KEY_TURN, (0., 180., 0., 0.)))
        places = way.out()
        if np.abs(places).max() >= LIMIT:
            raise ValueError('Ultra Sun script %d: model %d leaves the field' % (scene.script, model))
        last = 0
        if np.abs(places - places[0]).max() > .05:
            for a in corners(places)[1:]:
                if np.abs(places[a] - places[last]).max() > 1e-3:
                    keys.append(key(start + last, start + a, KEY_PLACE, (*places[a], 0.)))
                last = a
        motions = [(q.first, q.i(0)) for q in mine if q.command == 0x58] or [(r.first, None)]
        ends = [frame - 1 for frame, _ in motions[1:]] + [r.last]
        for j, ((frame, motion), end) in enumerate(zip(motions, ends)):
            first = frame if j else r.first
            if first > end:
                continue
            part = numbers[model, motion]
            final = min(LAST.get((scene.script, model), 2 * r.last + 1), 2 * end + 1)
            cut = shot_end(cuts, first, (final - 1) // 2) if end == r.last else None
            out.append(dict(group=r.group & 0xFFFF, part=part, model=model, motion=motion, first=2 * first, last=final,
                            seen=cut - 1 if cut else final, motion_at=2 * let_go(mine, frame), node=way.node, offset=places[0], kind=kind,
                            loop=parts[part]['loop'], keys=keys, way=places, start=start))
    for r in scene.records:
        if r.command == 0x85:
            out += thrown(scene, r, numbers, parts, field)
    return out


def thrown(scene, r, numbers, parts, field):
    """a handful of pieces thrown out of a box (Ice Ball's shards): how many, how wide, how high and how they fall is in the script's records"""
    model, motion, count, box = r.i(0), r.i(1), r.i(6), vector(r, 14)
    at, far, big, size = (next(q for q in scene.records if (q.group, q.first, q.command) == (r.group, r.first, c))
                          for c in (0x88, 0x8e, 0x90, 0x92))
    node, offset = field.at(at.i(0), at.i(1), vector(at, 2), at.first)
    part = numbers[model, motion]
    stops = [(size.i(4 * j), vector(size, 4 * j + 1)) for j in range(5) if size.i(4 * j) >= 0]
    life = max(frame for frame, _ in stops)
    rng, out = np.random.default_rng(model), []
    for n in range(count):
        born = r.first + n * r.i(7) // count
        start = (rng.random(3) * 2. - 1.) * box
        away = np.array([start[0], 0., start[2]])
        away /= max(1e-3, np.linalg.norm(away))
        speed = (far.f(1) * (.45 + .55 * rng.random())) / 6.
        move = np.array([away[0] * speed * .9, far.f(1) * (.30 + .35 * rng.random()), away[2] * speed * .9])
        own = big.f(0) + (big.f(3) - big.f(0)) * rng.random()
        turn, spin = rng.random(3) * 360., (rng.random(3) * 2. - 1.) * 22.
        keys = [key(2 * born, 2 * born, KEY_SCALE, (*stops[0][1] * own * field.fit, 0.))]
        keys += [key(2 * (born + a), 2 * (born + b), KEY_SCALE, (*v * own * field.fit, 0.)) for (a, _), (b, v) in zip(stops, stops[1:])]
        keys += [key(2 * born, 2 * born, KEY_TURN, (*turn, 0.)), key(2 * born, 2 * (born + life), KEY_TURN, (*turn + spin * life, 0.))]
        where = start.copy()
        for frame in range(life):
            where = where + move
            move = move * far.f(5) + [0., far.f(2), 0.]
            if frame % 3 == 2 or frame == life - 1:
                keys.append(key(2 * (born + frame - frame % 3), 2 * (born + frame + 1), KEY_PLACE, (*offset + where * field.fit, 0.)))
        out.append(dict(group=None, part=part, model=model, motion=motion, first=2 * born, seen=min(2 * r.last + 1, 2 * (born + life)),
                        motion_at=2 * born, node=node, offset=offset + start * field.fit, kind=r.i(3), loop=parts[part]['loop'], keys=keys))
    return out


def values_at(keys, kind, ticks, start):
    """what the keys of a model have made of a value at these ticks"""
    value = np.tile(np.asarray(start, dtype=float), (len(ticks), 1))
    for k in keys:
        if k['kind'] == kind:
            u = np.clip((ticks - k['start']) / float(k['end'] - k['start']), 0., 1.) if k['end'] > k['start'] else (ticks >= k['start']).astype(float)
            value += (np.asarray(k['values'][:3]) - value) * u[:, None]
    return value


def on_joint(cartridge, q, models, end):
    """3d: where a joint of a model that is there goes -> (first tick, node, places a tick from that node)"""
    joint = q.params[4:36].split(b'\0')[0].decode('ascii')
    for m in models:
        first, last = max(2 * q.first, m['first']), min(m['last'], end)
        if m['group'] != q.i(0) or first > last:
            continue
        ticks = np.arange(first, last + 1)
        beside = place(cartridge, m['model'], m['motion'], ticks / 2. - m['motion_at'] / 2., m['loop'], joint, vector(q, 12))
        size = values_at(m['keys'], KEY_SCALE, ticks, (1., 1., 1.))
        turn = values_at(m['keys'], KEY_TURN, ticks, (0., 0., 0.))
        yield first, m['node'], turned(euler(np.deg2rad(turn)), size * beside) + m['way'][first - m['start']:last - m['start'] + 1]


def particles_of(cartridge, scene, places, even, models, field, cuts):
    """the events of the particle sets -> [(first tick, last tick, what, run, mode, node, values)]; places: {set: its place in the block},
    even: sets whose uneven sizes their emitters have taken over"""
    events, run = [], 0
    for k, r in enumerate(scene.records):
        if r.command != 0x32:
            continue
        number_, mode, mine, start = r.i(0), r.i(3), list(of_group(scene.records, k)), 2 * r.first
        lens, size = mode == 1, 1. if mode == 1 else field.fit
        end, cut = min(2 * r.last, 2 * scene.length - 1), shot_end(cuts, r.first, r.last)
        if cut:
            end = cut - 2
        way, back, aimed, stop = Way(r), False, None, None
        live = any(q.command == 0x3e and q.i(0) and q.first <= r.first + 1 for q in mine)
        put, hung = {id(q): v for q, v in told(mine, 0x35)}, [q for q in mine if q.command == 0x3d]
        for q in mine:
            c = q.command
            if c == 0x35:
                v = put[id(q)]
                middle = np.array([0., 0., 0. if scene.alone else APART / 2])
                way.go(FIELD, v if lens else middle + v * [-1., 1., -1.], q.first, q.last)
            elif c == 0x36:
                way.go(*field.at(q.i(0), q.i(1), vector(q, 2), q.first, live and q.last == q.first), q.first, q.last, share(q, 5))
                if q.i(8) and q.first == r.first:
                    back = field.turned(q.i(0))
            elif c == 0x3e and q.i(0):
                way.go(*field.at(q.i(1), q.i(2), vector(q, 3), q.first, True), q.first)
            elif c == 0x3d and q.i(0) >= 0:
                until = min([2 * p.first - 1 for p in hung if p.first > q.first] + [end])
                for tick, node, beside in on_joint(cartridge, q, models, until):
                    way.follow(tick, node, beside)
            elif c == 0x3b:
                aimed = q
            elif c == 0x33:
                stop = q.first
        if way.node is None:
            way.go(FIELD, np.array([0., 0., 0. if lens or scene.alone else APART / 2]), r.first)
            size = 1.
        flies = np.array([1., 1., 1. / size if (scene.script, number_) in FLY else 1.])
        sizes = [(q, np.full(3, np.abs(v).mean()) if number_ in even else v) for q, v in told(mine, 0x39, True)]
        turns, way_ = told(mine, 0x3a), way.out()
        if np.abs(way_).max() >= LIMIT:
            raise ValueError('Ultra Sun script %d: particle set %d leaves the field' % (scene.script, number_))
        events.append((start, end, EV_PSET, run, mode, way.node, (places[number_],)))
        shown = None
        for t, place_ in enumerate(way_):
            if shown is None or np.abs(place_ - shown).max() > .15:
                events.append((start + t, start + t, EV_PPLACE, run, 0, 0, tuple(place_)))
                shown = place_
        events += [(2 * q.first, 2 * q.last, EV_PSCALE, run, 0, 0, tuple(v * size * flies)) for q, v in sizes]
        if size != 1. and not any(q.first <= r.first for q, _ in sizes):
            events.append((start, start, EV_PSCALE, run, 0, 0, tuple(size * flies)))
        if aimed is not None:
            node, offset = field.at(aimed.i(0), aimed.i(1), np.zeros(3), aimed.first)
            events.append((start, start, EV_PTURN, run, 0, 0, direction(way.places[0], offset + node_place(node))))
        elif back and not any(q.first <= r.first for q, _ in turns):
            events.append((start, start, EV_PTURN, run, 0, 0, (0., 180., 0.)))
        before = mirrored((0., 0., 0.), back)
        for q, v in turns:
            # (the player takes a turn at once: one over some frames is laid out)
            v = mirrored(v, back)
            span = 2 * (q.last - q.first)
            events += [(2 * q.first + a, 2 * q.first + a, EV_PTURN, run, 0, 0, tuple(before + (v - before) * a / span if span else v))
                       for a in range(0, span + 1, 2)]
            before = v
        if stop is not None:
            events.append((2 * stop, 2 * stop, EV_PSTOP, run, 0, 0, ()))
        run += 1
    if run > 48:
        raise ValueError('Ultra Sun script %d: too many particle sets' % scene.script)
    return events


def about(scene):
    """the script's own picture about the Pokemon: a colour over the stage, the stage itself shown or hidden, a colour on one Pokemon"""
    for r in scene.records:
        start, end = 2 * r.first, 2 * r.last
        if r.command == 0x7b:
            yield start, end, EV_BACKDROP, 0, 0, 0, tuple(r.f(k) for k in range(4))
        elif r.command == 0x7c:
            yield start, end, EV_STAGE, int(bool(r.i(0))), r.i(1), r.i(0), ()
        elif r.command == 0x16:
            yield start, end, EV_TINT, 0 if scene.alone else r.i(0), 0, 0, tuple(r.f(k) for k in range(5, 9))


def build(cartridge, scene, parts, pictures, particles, camera):
    """parts, pictures: models.convert; particles: (block, {set: its place}, sets of one proportion); camera: its table (32 bytes a tick)"""
    data, places, even = particles
    ticks, field, picture = 2 * scene.length, Field(scene), list(about(scene))
    cuts = {k for k in range(1, len(camera) // 32) if camera[32 * k + 3] & 1} | {e[0] for e in picture if e[2] == EV_STAGE}
    models = models_of(scene, {(p['model'], p['motion']): k for k, p in enumerate(parts)}, parts, field, sorted(cuts))
    events = picture + particles_of(cartridge, scene, places, even, models, field, sorted(cuts))
    b = bytearray(0x60)
    timeline = len(b)
    b += bytes(24)
    first_model = len(b)
    b += bytes(32 * len(models))
    for k, m in enumerate(models):
        keys, materials = sorted((q for q in m['keys'] if q['start'] <= m['seen']), key=lambda q: q['start']), parts[m['part']]['materials']
        struct.pack_into('>4H4B3fIHH', b, first_model + 32 * k, m['part'], m['first'], min(m['seen'], ticks - 1),
                         m['motion_at'] if m['motion'] else 0xFFFF, m['node'], 0, m['kind'], int(m['loop']), *m['offset'], len(b), len(keys), 0)
        for q in keys:
            material = materials.index(q['material']) if q['material'] in materials else 0xFFFF
            b += struct.pack('>HHBBH4f', q['start'], q['end'], q['kind'], q['constant'] & 255, material, *q['values'])
    first_event = len(b)
    for start, end, what, a, p, c, values in sorted(events, key=lambda e: e[0]):
        b += struct.pack('>HH5B3x9f', start, end, what, a, p, c, 0, *(*values, *[0.] * 9)[:9])
    struct.pack_into('>HHIIHHHHf', b, timeline, len(models), len(events), first_model, first_event, ticks, 0xFFFF, 0xFFFF, 0, 0.)
    struct.pack_into('>6HI', b, 0x40, 0, len(parts), 0xFFFF, ticks, 0, 0, timeline)
    megafx.align(b)
    part_table = len(b)
    b += bytes(4 * len(parts))
    megafx.align(b)
    picture_table = len(b)
    b += bytes(16 * len(pictures))
    megafx.align(b)
    for k, part in enumerate(parts):
        struct.pack_into('>I', b, part_table + 4 * k, len(b))
        b += part['data']
        megafx.align(b)
    for k, ((_, wrap_s, wrap_t), (width, height, pixels)) in enumerate(pictures):
        struct.pack_into('>HHIBBHI', b, picture_table + 16 * k, width, height, 6, wrap_s, wrap_t, 0, len(b))
        b += pixels
        megafx.align(b)
    first_set = len(b) if data else 0
    b += data
    megafx.align(b)
    struct.pack_into('>4s15I', b, 0, b'MGFX', 5, len(parts), part_table, len(pictures), picture_table, 1, 0x40, 0, 0, 0, 0, len(b), first_set,
                     len(data), 0)
    return bytes(b)
