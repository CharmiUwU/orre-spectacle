"""The standing pose of the two trainers that the dances turn, solved from the disc as the game itself solves it.

Michael stands at frame 19.5 of his animation 59, Wes at frame 20 of his animation 9.  Hands and feet of both hang on
two-bone chains and constraints, which plain joint tracks leave out: without them the arms point elsewhere.  The rules
are those of the game's library (decomp: GSAPI/baselib jobj, robj, fobj, spline, mtx_base).  The arithmetic is single
precision, every product and sum rounded on its own, and the matrices are kept to seven digits.
"""
import functools
import math

import numpy as np

import measure
from model import J_ROTX, J_ROTZ, J_SCAX, J_SCAZ, J_TRAX, J_TRAZ, OP_CON, OP_KEY, OP_LIN, track_value
from tools.gcdisc import Fsys

F = np.float32
TINY = F(1e-10)
# Model, animation, frame, and where he stood in the battle he was measured in: turn about y and x.  The place decides
# the last digit of every number.
STAND = {'michael': ('rinto_0101', 59, 19.5, math.pi / 2, -3.2000008),
         'wes': ('ken_a1', 9, 20., -math.pi / 2, 6.5176353)}
# The game hangs one more joint on the root, in the middle of the box around the model.  Michael's file has the boxes of
# every frame; Wes's has none, the game measures him once while he idles.
MIDDLE = {'wes': (.0036807059, 7.52441, -.254623)}
GOAL, UP = 1, 3                                    # constraints: stand at a joint, bend towards a joint
UPPER, LOWER, END = 1, 2, 3                        # the joints of a two-bone chain


def root(x):
    return F(math.sqrt(float(x))) if x > 0 else x


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return np.array([a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], F)


def unit(v):
    return v * root(F(1) / (TINY + dot(v, v)))


def concat(a, b):
    out = np.zeros((3, 4), F)
    for i in range(3):
        for j in range(4):
            out[i, j] = a[i, 0] * b[0, j] + a[i, 1] * b[1, j] + a[i, 2] * b[2, j] + (a[i, 3] if j == 3 else F(0))
    return out


def turned(scale, rotation, place, above):
    """Matrix of a joint from its own scale, turn and place; `above` is the scale that its parent has gathered."""
    sx, cx, sy, cy, sz, cz = [F(f(float(a))) for a in rotation for f in (math.sin, math.cos)]
    x, y, z = np.repeat(scale[:, None], 3, 1)
    if above is not None:
        inverse = F(1) / (above + np.finfo(F).eps)
        x[1:] *= above[0] * inverse[1:]
        y[[0, 2]] *= above[1] * inverse[[0, 2]]
        z[:2] *= above[2] * inverse[:2]
    return np.array([[cz * (x[0] * cy), y[0] * (cz * (sx * sy) - cx * sz), z[0] * (cz * (cx * sy) + sx * sz), place[0]],
                     [sz * (x[1] * cy), y[1] * (sz * (sx * sy) + cx * cz), z[1] * (sz * (cx * sy) - sx * cz), place[1]],
                     [-x[2] * sy, cy * (y[2] * sx), cy * (z[2] * cx), place[2]]], F)


def value(track, frame):
    """A track at a frame: held, straight or curved between its keys."""
    track_value(track, frame)                      # leaves the stretches between the keys on the track
    at = frame - track.start
    for start, length, op, p0, p1, d0, d1 in track._segs:
        if at >= start + length:
            continue
        t, p0, p1, d0, d1 = map(F, (at - start, p0, p1, d0, d1))
        if op in (OP_CON, OP_KEY):
            return p0
        if op == OP_LIN:
            return (p1 - p0) / F(length) * t + p0
        per = F(1. / length)
        t2, per2 = t * t, per * per
        a, b = t2 * per, per2 * (t2 * t)
        c, d = F(2) * b * per, F(3) * t2 * per2
        return d1 * (b - a) + (d0 * (t + ((b - a) - a)) + (p0 * (F(1) + (c - d)) + p1 * (-c + d)))
    return F(track._segs[-1][4])


class Rig:
    def __init__(self, disc, name):
        file, animation, self.frame, turn, x = STAND[name]
        fs = Fsys(disc.read('pkx_%s.fsys' % file))
        self.reader = r = measure.hsd_read.Reader(measure.split(fs.extract(fs.entries[0]))[0])
        self.actor = r.read(False)
        self.joints = self.actor.joints
        self.tracks = self.actor.animations[animation]
        self.stand = np.array([0, turn, 0], F), np.array([x, 0, 0], F)
        self.middle = MIDDLE.get(name)
        if self.middle is None:
            box = np.array(self.tracks.bounds[int(self.frame)], F)
            self.middle = (box[3:] - box[:3]) * F(.5) + box[:3]
        self.bones, self.leads = {}, {}
        for j, at in enumerate(r.joint_off):
            self.read_constraints(j, r.u32(at + 0x3C))
        self.switches(animation)
        self.world, self.scale, self.reach = {}, {}, {}

    def read_constraints(self, j, at):
        r = self.reader
        while at:
            flags, data = r.u32(at + 4), r.u32(at + 8)
            kind = flags & 0x70000000
            if kind == 0x40000000:
                self.bones[j] = F(r.f32(data)), bool(flags & 4)
            elif kind == 0x10000000:
                self.leads.setdefault(j, []).append([flags & 0xFFFFFFF, r.joint_at[data], bool(flags >> 31)])
            at = r.u32(at)

    def switches(self, animation):
        """An animation can switch a constraint off: Wes's ball leaves his hand."""
        r, count = self.reader, [0]

        def walk(at):
            while at:
                j = count[0]
                count[0] += 1
                node = r.u32(at + 12)
                for lead in self.leads.get(j, []):
                    track = r.aobj(r.u32(node + 4)) if node else None
                    if track:
                        lead[2] = value(track.tracks[0], self.frame) >= .5
                    node = r.u32(node) if node else 0
                walk(r.u32(at))
                at = r.u32(at + 4)
        models = r.u32(r.u32(r.arc.public['scene_data']))
        walk(r.u32(r.u32(models + 4) + 4 * animation))

    def kind(self, j):
        return self.joints[j].flags >> 21 & 3

    def below(self, j, kind):
        return next(k for k, x in enumerate(self.joints) if x.parent == j and self.kind(k) == kind)

    def lead(self, j, rule):
        """Place of the joint that leads joint j by this rule, or None."""
        for kind, other, on in self.leads.get(j, []):
            if kind == rule and on:
                return self.matrix(other)[:, 3]
        return None

    def length(self, j):
        return self.bones[j][0] * self.scale[j][0]

    def matrix(self, j):
        if j not in self.world:
            self.solve(j)
        return self.world[j]

    def solve(self, j):
        joint = self.joints[j]
        srt = {J_SCAX: np.array(joint.scale, F), J_ROTX: np.array(joint.rot, F), J_TRAX: np.array(joint.pos, F)}
        moved = self.tracks.joints.get(j)
        for track in moved.tracks if moved else ():
            for first, last in ((J_ROTX, J_ROTZ), (J_TRAX, J_TRAZ), (J_SCAX, J_SCAZ)):
                if track.keys and first <= track.kind <= last:
                    srt[first][track.kind - first] = value(track, min(self.frame, moved.end))
        if j == 0:
            srt[J_ROTX], srt[J_TRAX] = self.stand
        above = None if j == 0 else self.matrix(joint.parent)
        gathered = self.scale.get(joint.parent)
        self.scale[j] = srt[J_SCAX] if gathered is None else srt[J_SCAX] * gathered
        m = turned(srt[J_SCAX], srt[J_ROTX], srt[J_TRAX], gathered)
        self.world[j] = m = m if above is None else concat(above, m)
        kind = self.kind(j)
        if kind == UPPER:
            m = self.upper(j, m, above[:, 3])
        elif kind == LOWER:
            m = self.lower(j, above)
        elif kind == END:
            m = m.copy()
            m[:, 3] = above[:, 3] + unit(above[:, 0]) * self.length(joint.parent)
        else:
            goal = self.lead(j, GOAL)
            if goal is not None:
                m = m.copy()
                m[:, 3] = goal
        self.world[j] = m

    def upper(self, j, m, base):
        """Upper bone of a chain: bent so that the lower one ends at the goal."""
        lower = self.below(j, LOWER)
        end = self.below(lower, END)
        self.reach[lower] = goal = self.lead(end, GOAL)
        a, b = self.length(j), self.bones[lower][0] * F(self.joints[lower].scale[0]) * self.scale[j][0]
        way = goal - base
        square = dot(way, way)
        up = self.lead(j, UP)
        if up is not None:
            z = cross(way, up - base)
            y = cross(z, way)
        else:
            z = m[:, 2]
            y = cross(z, way)
            z = cross(way, y)
        z, y = unit(z), unit(y)
        a2, b2 = a * a, b * b
        odd = a2 - b2
        height = max(F(0), F(.25) * ((F(2) * (a2 + b2) - square) - odd * odd / square))
        along = (a2 - height) / square
        along = along * root(F(1) / (TINY + along))
        out = height * root(F(1) / (TINY + height))
        if self.bones[lower][1]:
            out = -out
        x = unit(way * (along if b2 - height < square else -along) + y * out)
        return self.framed(j, x, cross(z, x), z, base)

    def lower(self, j, above):
        """Lower bone of a chain: from the end of the upper one straight to the goal."""
        at = above[:, 3] + unit(above[:, 0]) * self.length(self.joints[j].parent)
        x = unit(self.reach[j] - at)
        y = unit(cross(above[:, 2], x))
        return self.framed(j, x, y, cross(x, y), at)

    def framed(self, j, x, y, z, at):
        s = self.scale[j]
        return np.stack([x * s[0], y * s[1], z * s[2], at], 1).astype(F)

    def pose(self):
        out = [self.matrix(j) for j in range(len(self.joints))]
        one = np.ones(3, F)
        out.append(concat(out[0], turned(one, np.zeros(3, F), np.array(self.middle, F), self.scale[0])))
        return np.array([[float('%.7g' % v) for v in m.ravel()] for m in out]).reshape(-1, 3, 4)


@functools.lru_cache(maxsize=2)
def stand(disc, name):
    """(matrices of all joints seen from the first one, parents) of a trainer."""
    rig = Rig(disc, name)
    m = rig.pose()
    rest = m[0, :, :3].T @ (m - m[0, :, 3, None] * np.array([0, 0, 0, 1]))
    return rest, np.array([j.parent for j in rig.joints] + [0])
