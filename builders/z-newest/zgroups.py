"""The pooled groups of a script, swarms of models (85) and of particles (86), as Ultra Sun's own program plays them.

  85 model motion has-motion kind order POOL TIME INTERVAL NUMBER CHANCE LIFE shape axis size(3) from to hollow
  86 set mode order POOL ... the same
  87 88 8a 8b  the group's place, its place at a Pokemon, its size (that only widens the shape), its turn: as 48 49 4b 4c of a model
  8d mask x y z speed damping: away from a point beside the group      8e x y z . speed damping: along a direction
  8f mask x y z . strength: a pull towards a point of the field
  90 size from .. to (3 + 3), the same along all axes                  91 turn from .. to (3 + 3)
  92 five frames with a size each, a curve times the first size        93 the same for turns, added
  94 level: a floor that ends them      95 time: until when it makes new ones      96 group: born where a piece of that group ends

In each frame n of its range it makes NUMBER new ones where n is a multiple of INTERVAL below TIME (TIME -1: in every frame), each
with CHANCE per cent and only while the POOL has room; each lives LIFE frames.  The numbers it draws are the game's own at each
play; here they are drawn once, from a fixed start."""
import copy
import math
import struct

import numpy as np

from zplay import RAD, rot

AS_MODEL = {0x87: 0x48, 0x88: 0x49, 0x8a: 0x4b, 0x8b: 0x4c}
MASK = {0: (1, 1, 1), 1: (0, 1, 1), 5: (0, 1, 0)}                 # the axes along which a point pushes or pulls
AROUND = {1: (0, 2), 2: (1, 0), 3: (2, 1)}                        # axis of a shape: the plane in which a ball's circles are tilted


class AsModel:
    """a group's record read as a model's: its kind and the order of its turns"""
    command = 0x45

    def __init__(self, record, kind, order):
        self.first, self.last, self.group = record.first, record.last, record.group
        self.words = {2: kind, 3: order}

    def i(self, word):
        return self.words[word]


def unit(v):
    n = math.sqrt(float(v @ v))
    return v/n if n > 0 else np.zeros(3)


def between(q, word):
    """the two vectors a command names one behind the other"""
    return [np.array([q.f(word + j) for j in part]) for part in ((0, 1, 2), (3, 4, 5))]


class Piece:
    """one of the swarm: P T S place, turn, size, C as that of a body"""

    def __init__(self, group, frame, place, turn, size, c):
        self.frame, self.age, self.free, self.end, self.trace = frame, 0, math.inf, None, []
        self.P, self.C = place + rot(turn)[0] @ group.inside(size), np.array(c, float)
        self.way, self.speed, self.damping = np.zeros(3), 0., 0.
        q = group.now.get('way')
        if q is not None:
            if q.command == 0x8d:
                self.way = unit((self.P - (np.array([q.f(1), q.f(2), q.f(3)]) + place))*MASK[q.i(0)])
            else:
                self.way = rot(turn)[0] @ unit(np.array([q.f(0), q.f(1), q.f(2)]))
            self.speed, self.damping = q.f(4), q.f(5)
        self.S0, self.T0 = np.ones(3), np.array(turn, float)
        q = group.now.get(0x90)
        if q is not None:
            a, b = between(q, 0)
            self.S0 = a + np.array([group.rand(x*100. + 1e-3)*.01 for x in b - a])
            self.S0[:] = self.S0[0]
        q = group.now.get(0x91)
        if q is not None:
            a, b = between(q, 0)
            self.T0 += a + np.array([group.rand(x*100. + 1e-3)*.01 for x in b - a])
        self.T, self.S = self.T0.copy(), self.S0.copy()


class Group:
    def __init__(self, play, k, sets):
        records = play.records
        r = self.record = records[k]
        self.model = r.command == 0x85
        head = 5 if self.model else 3
        self.what = (r.i(0), r.i(1) if r.i(2) else None) if self.model else r.i(0)
        self.kind, order = r.i(head - 2), r.i(head - 1)
        self.order = order - 1 if order else 5
        self.pool, self.time, self.interval, self.number, self.chance, self.life, self.shape, self.axis = [r.i(head + j) for j in range(8)]
        self.box = np.array([r.f(head + 8 + j) for j in range(3)])
        self.first_angle, self.last_angle, self.hollow = [r.i(head + 11 + j) for j in range(3)]
        after = next((q.first for q in records[k + 1:] if q.command in (0x85, 0x86) and q.group & 65535 == r.group & 65535 and q.first <= r.last),
                     math.inf)
        self.commands = sorted((q for q in records[k + 1:] if q.group & 65535 == r.group & 65535 and 0x87 <= q.command <= 0x96 and
                                r.first <= q.first <= r.last and q.first < after), key=lambda q: q.first)
        me = AsModel(r, self.kind if self.model else 0, order)
        play.commands[id(me)] = []
        for q in self.commands:
            if q.command in AS_MODEL:
                same = copy.copy(q)
                same.command = AS_MODEL[q.command]
                play.commands[id(me)].append(same)
        self.me = me                             # (kept: its commands are found by its id)
        self.raw = self.kind == (2 if self.model else 1)
        self.body = play.pose(me)
        self.pieces, self.now, self.tail = [], {}, 0 if self.model else lives(sets, self.what)
        self.parent = next((q.i(0) for q in self.commands if q.command == 0x96), None)
        self.random = np.random.default_rng(1000*play.number + k)

    def rand(self, n):
        return int(self.random.integers(0, int(n))) if int(n) > 0 else 0

    def inside(self, size):
        """a place in its shape: 0 a point, 1 a ball, 2 a tube on its place, 3 a tube around it, 4 the faces of a box"""
        box, v = np.abs(size*self.box), np.zeros(3)
        out = 1. - self.rand(100 - self.hollow)*.01
        if self.shape in (1, 2, 3):
            angle = self.first_angle + self.rand(self.last_angle - self.first_angle)
            c, s = math.cos(angle*RAD), math.sin(angle*RAD)
            v = np.array({1: (0., s, c), 2: (c, 0., s), 3: (s, c, 0.)}[self.axis])
            if self.shape == 1:
                tilt = self.rand(180) - 90
                c, s = math.cos(tilt*RAD), math.sin(tilt*RAD)
                i, j = AROUND[self.axis]
                v[i], v[j] = v[i]*c - v[j]*s, v[i]*s + v[j]*c
            v = v*out*box
            if self.shape != 1:
                j = self.axis - 1
                v[j] = self.rand(box[j]*100.)*.01 - (box[j]*.5 if self.shape == 3 else 0.)
        elif self.shape == 4:
            x = self.rand(box.sum())
            face = 0 if box[0] > x else 1 if box[0] + box[1] > x else 2
            v = np.array([out*.5*box[j] if j == face else self.rand(int(box[j])*50.)*.01 for j in range(3)])
            v = v*np.array([-1. if self.rand(2) else 1. for _ in range(3)])
        return v

    def bear(self, frame, place, turn, size, c):
        for _ in range(self.number):
            if self.chance != 100 and self.chance <= self.rand(100):
                continue
            if sum(piece.free > frame for piece in self.pieces) < self.pool:
                self.pieces.append(Piece(self, frame, place, turn, size, c))

    def curve(self, command, age):
        q = self.now.get(command)
        if q is None:
            return None
        frames = [q.i(4*j) for j in range(5)]
        values = [np.array([q.f(4*j + 1 + k) for k in range(3)]) for j in range(5)]
        for j in range(4):
            a, b = frames[j], frames[j + 1]
            if a == -1:
                return None
            if b == -1:
                return values[j]
            if a <= age < b:
                return values[j] + (values[j + 1] - values[j])*(age - a)/float(b - a)
        return values[4] if frames[4] < age else None

    def step(self, piece, frame, children):
        height, way = piece.P[1], piece.way*piece.speed
        piece.P = piece.P + way
        q = self.now.get(0x8f)
        if q is not None:
            way = way + unit((np.array([q.f(1), q.f(2), q.f(3)]) - piece.P)*MASK[q.i(0)])*q.f(5)
            piece.speed, piece.way = math.sqrt(float(way @ way)), unit(way)
        if piece.speed:
            piece.speed *= piece.damping
        q = self.now.get(0x94)
        if q is not None and (height > q.f(0) >= piece.P[1] or height < q.f(0) <= piece.P[1]):
            piece.P[1], piece.speed, piece.damping, piece.age = q.f(0), 0., 0., self.life + 1
        size, turn = self.curve(0x92, piece.age), self.curve(0x93, piece.age)
        if size is not None:
            piece.S = piece.S0*size
        if turn is not None:
            piece.T = piece.T0 + turn
        piece.trace.append((piece.P.copy(), piece.T.copy(), piece.S.copy(), piece.C.copy()))
        piece.age += 1
        if piece.age > self.life and piece.end is None:
            piece.end, piece.free = frame, frame + self.tail
            for child in children:
                child.bear(frame, piece.P, piece.T, piece.S, piece.C)

    def update(self, frame, children):
        if not self.record.first <= frame <= self.record.last:
            return
        for q in self.commands:
            if q.first == frame:
                self.now['way' if q.command in (0x8d, 0x8e) else q.command] = q
                if q.command == 0x95:
                    self.time = q.i(0)
        n, body = frame - self.record.first, self.body
        if self.parent is None and (n % max(1, self.interval) == 0 and n < self.time or self.time == -1):
            self.bear(frame, body.place()[2*frame], body.turn()[2*frame], body.size()[2*frame], body.C[2*frame])
        for piece in self.pieces:
            if piece.end is None or not self.model and frame <= piece.free:
                self.step(piece, frame, children)

    def tracks(self):
        """every piece: what and how it is, its first and last tick, from when a set makes no new particles, whether it ends with its
        group, and P T S C, a row a tick"""
        for piece in self.pieces:
            frames = min(len(piece.trace), self.record.last - piece.frame + 1)
            if self.model:
                frames = min(frames, self.life, math.inf if piece.end is None else piece.end - piece.frame)
            if frames < 1:
                continue
            tracks = []
            for j in range(4):
                x = np.repeat(np.array([step[j] for step in piece.trace[:frames]]), 2, axis=0)
                x[1:-1:2] = (x[0:-2:2] + x[2::2])*.5
                tracks.append(x)
            yield dict(what=self.what, model=self.model, kind=self.kind, order=self.order, raw=self.raw, first=2*piece.frame,
                       last=2*(piece.frame + frames) - 1, stop=None if piece.end is None or self.model else 2*piece.end,
                       to_the_end=piece.frame + frames - 1 >= self.record.last, **dict(zip('PTSC', tracks)))


def lives(sets, number):
    """how many frames the particles of a set live on at most"""
    return min(200, max(sum(struct.unpack_from('<2i', record, 0x31C)) for _, record in sets.records(number)))


def swarms(play, sets):
    """sets: zparticles.Sets"""
    groups = [Group(play, k, sets) for k, r in enumerate(play.records) if r.command in (0x85, 0x86)]
    if not groups:
        return []
    children = {id(g): [] for g in groups}
    for g in groups:
        if g.parent is not None:
            bearer = next(x for x in groups if x is not g and x.record.group & 65535 == g.parent and
                          x.record.first <= g.record.last and x.record.last >= g.record.first)
            children[id(bearer)].append(g)
    order = sorted(groups, key=lambda g: g.parent is not None)
    for frame in range(min(g.record.first for g in groups), max(g.record.last for g in groups) + 1):
        for g in order:
            g.update(frame, children[id(g)])
    return [track for g in order for track in g.tracks()]
