"""Plays the script of a Z-Move or an ordinary move as Ultra Sun's own program does: where the two Pokemon, every model, every
set of particles and the camera are at each sixtieth of a second.

All in the world's axes, in cm: the middle of the field is (0, 0, 0), the user stands at z +200 and faces -z (turn 180), the
target at z -200 and faces +z (turn 0).  The bank counts from the user, half a turn about y away from that: see in_bank().
A turn is Rz Ry Rx in both.  The words of the commands, a dot for one that is not read:

  01 who x y z add own mirror       02 who beside node x y z % mirror turn own       03 who, 04 both: home
  05 who x y z times                06 who x y z add mirror                          07 who to node +y: turned towards it
  18 who group joint[32] place turn size x y z rx ry rz: goes with a joint of a model
  1a who A B from to axis: swings, and stays where that ends                         19 who: what a swing left goes back
  36 49 who node x y z % mirror . turn own: put at a Pokemon, % of the way there.  mirror: at the player's own side x changes its
        sign and the thing itself is mirrored; turn: it takes the Pokemon's; own: x y z are said in the Pokemon's own frame
  35 48 x y z add     39 4b x y z times     3a 4c x y z add     3b 4d who node +y pitch: turned towards a Pokemon
  43 5e A B from to axis: swings
  3d 50 group joint[32] place turn size x y z rx ry rz: with a joint of a model; x y z in the world's axes, the turn angle by angle
  3e 51 on who node x y z turn size: with a Pokemon             3f 52 on ...: in the trainer's hand
  21 eye aim lens ease add          22 who node eye aim lens % mirror . own . ease
  23 side eye aim lens mirror own ease (side 0 the user's, 1 the target's, 2 the middle)
  24 back to the battle's own       25 degrees ease other-way side: goes round its aim
  28 A B cycles axis: shakes        29 motion . who node x y z mirror . own, 2a motion x y z mirror: a clip
  2d the clip ends (1: its last picture stays), 2e its turn, 2f its size, 30 its speed"""
import math
import struct

import numpy as np

import gfmotion
import joints
from usum_scripts import of_group
import zscript
from zscript import vector
import zsource

RAD = np.pi / 180.
HOME = np.array([0., 0., 200.]), np.array([0., 0., -200.])
FACES = 180., 0.                                 # (the turn of the two at home)
TALL = 150.                                      # (how tall a Pokemon is taken to be)
GROUND, MIDDLE = 16, 50                          # (nodes that stay at the Pokemon's home)
# Where the points of a body are, in shares of its height: up, and ahead.  0 the ground, 2 where a breath leaves it, 4 over the
# head, 5 the front, where a hit lands, 6 the head, 7 the eyes, 8 the mouth, 13 and 14 the feet; any other is the middle.
SHARE = {0: (0., 0.), 1: (.5, .28), 2: (.75, .29), 3: (.5, .28), 4: (.9, .1), 5: (.5, .28), 6: (.7, .07), 7: (.8, .22),
         8: (.75, .29), 13: (.05, 0.), 14: (.05, 0.)}
# A group holds a model and a set of particles, two things with commands of their own.
OTHERS = {0x45: (0x35, 0x36, 0x39, 0x3a, 0x3b, 0x43), 0x32: (0x48, 0x49, 0x4b, 0x4c, 0x4d, 0x5e)}
# Hyperspace Hole is filmed over the shoulder of Hoopa, 50 cm high, who comes out of the ring 17 cm beside the line from the eye
# to the target: anybody larger hides the target.  Its shots are taken from the other side of the field, where both are seen.
OTHER_SIDE = {593}
FOREVER = 1 << 20
FAR = 1e9


def rot(turns, order=5):
    """(n, 3) degrees -> (n, 3, 3) Rz Ry Rx; a model may have another order: 3 Ry Rz Rx, 2 Ry Rx Rz"""
    turns = np.atleast_2d(np.asarray(turns, float))
    if order != 5:
        x, y, z = [rot(turns * k) for k in ([1, 0, 0], [0, 1, 0], [0, 0, 1])]
        return y @ z @ x if order == 3 else y @ x @ z
    turns = turns * RAD
    cx, cy, cz = np.cos(turns).T
    sx, sy, sz = np.sin(turns).T
    return np.stack([np.stack([cy*cz, sx*sy*cz - cx*sz, cx*sy*cz + sx*sz], -1),
                     np.stack([cy*sz, sx*sy*sz + cx*cz, cx*sy*sz - sx*cz], -1),
                     np.stack([-sy, sx*cy, cx*cy], -1)], 1)


def about_y(turn, v):
    turn = np.asarray(turn, float) * RAD
    v = np.asarray(v, float)
    c, s = np.cos(turn), np.sin(turn)
    return np.stack([v[..., 0]*c + v[..., 2]*s, v[..., 1] + 0*c, -v[..., 0]*s + v[..., 2]*c], -1)


def angles(m):
    """the three turns (degrees) of 3 x 3 matrices, each near the one before"""
    y = -np.arcsin(np.clip(m[:, 2, 0], -1., 1.))
    x = np.arctan2(m[:, 2, 1], m[:, 2, 2])
    z = np.arctan2(m[:, 1, 0], m[:, 0, 0])
    out = np.rad2deg(np.stack([x, y, z], 1))
    last = np.zeros(3)
    for f, a in enumerate(out):
        same = [a, np.array([a[0] + 180., 180. - a[1], a[2] + 180.])]
        same = [q + 360.*np.round((last - q)/360.) for q in same]
        out[f] = last = min(same, key=lambda q: abs(q - last).sum())
    return out


def held(track, big):
    """The 3DS has whole frames only.  Where a track jumps from one frame to the next, the tick between shows the frame before."""
    frames = track[::2]
    n = (len(track) - 1)//2
    if n < 2:
        return track
    step = np.linalg.norm(np.diff(frames[:n + 1], axis=0), axis=1)
    track = track.copy()
    for k in range(n):
        around = sorted(step[j] for j in (k - 2, k - 1, k + 1, k + 2) if 0 <= j < n)
        if step[k] > max(big, 6*around[len(around)//2]):
            track[2*k + 1] = track[2*k]
    return track


def ease(t, kind):
    """0 even, 1 quick, then slow, 2 slow, then quick, 3 slow at both ends"""
    t = np.clip(t, 0., 1.)
    if kind == 1:
        return np.sqrt(np.clip(1 - (1 - t)**2, 0, 1))
    if kind == 2:
        return 1 - np.sqrt(np.clip(1 - t*t, 0, 1))
    return .5 - .5*np.cos(np.pi*t) if kind == 3 else t


def in_bank(place, turn, order, raw):
    """place and turn as the bank has them; raw: it stands before the camera"""
    if raw:
        return place, turn if order == 5 else angles(rot(turn, order))
    if order == 5:
        return place_in_bank(place), np.stack([turn[..., 0], turn[..., 1] + 180., -turn[..., 2]], -1)
    return place_in_bank(place), angles(np.diag([-1., 1., -1.]) @ rot(turn, order))


def place_in_bank(place):
    return np.stack([-place[..., 0], place[..., 1], 200. - place[..., 2]], -1)


class Body:
    """What has a place, a turn and a size, over the ticks (two a frame).

    P T S     place, turn (degrees about x, y, z), size
    O T2 S2   what comes on top: a swing, or the way from the joint it hangs on; its turn there; the mirror
    D         how far its motion carries it from its place
    C         how its place changes for each cm the user (x y z) and the target (x y z) are taller than TALL"""
    order, raw, trainer = 5, False, None

    def __init__(self, ticks, place, turn):
        self.ticks = ticks
        self.P = np.tile(np.asarray(place, float), (ticks, 1))
        self.T = np.tile(np.asarray(turn, float), (ticks, 1))
        self.S = np.ones((ticks, 3))
        self.O, self.T2, self.S2 = np.zeros((ticks, 3)), np.zeros((ticks, 3)), np.ones((ticks, 3))
        self.D, self.C = np.zeros((ticks, 3)), np.zeros((ticks, 6))

    def go(self, name, q, to):
        """from its first frame to its last one a command takes this value to `to`"""
        values, k = getattr(self, name), 2*q.first
        to = np.asarray(to, float)
        if q.last > q.first:
            w = np.clip((np.arange(k, self.ticks) - k)/(2.*(q.last - q.first)), 0., 1.)[:, None]
            values[k:] = values[k] + (to - values[k])*w
        else:
            values[k:] = to

    def swing(self, q, word):
        """A B from to axis: from A to B cm, `from` and `to` in whole swings"""
        k, axis = 2*q.first, q.i(word + 4)
        t = np.clip((np.arange(k, self.ticks) - k)/max(1., 2*q.last - k), 0, 1)
        wide = q.f(word) + (q.f(word + 1) - q.f(word))*t
        at = (q.f(word + 2) + (q.f(word + 3) - q.f(word + 2))*t)*2*np.pi
        if axis > 2:                             # (its own x or z)
            way = np.zeros((len(t), 3))
            way[:, 0 if axis == 3 else 2] = wide*np.sin(at)
            self.O[k:] = about_y(self.T[k, 1], way)
        else:
            self.O[k:, axis] = wide*np.sin(at)

    def hold(self, name, first, end, values):
        """it has these values for some ticks, and the last of them from there on"""
        track = getattr(self, name)
        track[first:end], track[end:] = values, values[-1]

    def place(self):
        return self.P + self.O

    def turn(self):
        return self.T + self.T2

    def size(self):
        return self.S*self.S2


class Clip:
    """a camera motion of the cartridge, from tick k on"""

    def __init__(self, motion, k, end, at, by, turn, mirror, who):
        self.motion, self.k, self.end, self.at, self.by, self.turn, self.mirror, self.who = motion, k, end, at, by, turn, mirror, who
        self.turns, self.sizes, self.speeds, self.stays = [], [], [], 0


class Play:
    """One script, played."""

    def __init__(self, cartridge, number, users=()):
        """users: how the users of a signature move stand at rest (zusers.py)"""
        self.cartridge, self.number, self.users = cartridge, number, users
        self.length, self.records = zscript.selected(cartridge.rom, number)
        self.ticks = 2*self.length + 4
        self.tall = [TALL, TALL]
        if users:
            self.tall[0] = float(np.mean([user['span'][1] - user['span'][0] for user in users]))
        self.commands = {id(r): [q for q in of_group(self.records, k) if q.command not in OTHERS[r.command]]
                         for k, r in enumerate(self.records) if r.command in OTHERS}
        self.models = [r for r in self.records if r.command == 0x45]
        self.bodies, self.busy, self.two = {}, set(), self.at_home()
        # (a Pokemon on a joint of a model, a model put at a Pokemon: each takes the last tracks of the other)
        for turn in range(3):
            old = [body.place().copy() for body in self.two]
            self.play_two()
            self.bodies.clear()
            if not any(q.command == 0x18 and q.i(1) >= 0 for q in self.records):
                break
            if turn and max(np.abs(a - body.place()).max() for a, body in zip(old, self.two)) < .01:
                break

    def at_home(self):
        return [Body(self.ticks, HOME[who], (0., FACES[who], 0.)) for who in (0, 1)]

    # The points of the two

    def point(self, who, node, k):
        """how far a point of a Pokemon is from its feet at some ticks, for each cm of its height"""
        k, body = np.asarray(k), self.two[who]
        if node in (GROUND, MIDDLE):
            return np.broadcast_to([0., .5 if node == MIDDLE else 0., 0.], k.shape + (3,))
        up, ahead = SHARE.get(node, (.5, 0.))
        v, size = np.zeros((k.size, 3)), body.S[k].reshape(-1, 3)
        v[:, 1], v[:, 2] = up*size[:, 1], ahead*size[:, 2]
        return np.einsum('nij,nj->ni', rot(body.T[k].reshape(-1, 3)), v).reshape(k.shape + (3,))

    def at(self, who, node, k):
        body, v = self.two[who], self.point(who, node, k)*self.tall[who]
        if node in (GROUND, MIDDLE):
            return HOME[who] + v
        return body.place()[k] + v + (body.D[k] if node != 0 else 0.)

    def rise(self, who, node, k):
        v = self.point(who, node, k)
        return np.concatenate([v, 0.*v] if who == 0 else [0.*v, v], axis=-1)

    def yaw(self, who, node, k):
        return FACES[who] if node in (GROUND, MIDDLE) else self.two[who].T[k, 1]

    def beside(self, who, node, v, mirror, own, k):
        """a place beside a Pokemon, and how that changes with its height"""
        v = np.array(v, float)
        if mirror and who == 0:
            v[0] = -v[0]
        return self.at(who, node, k) + (about_y(self.yaw(who, node, k), v) if own else v), self.rise(who, node, k)

    @staticmethod
    def facing(place, to, now):
        """the turn about y towards something, near the turn now"""
        d = np.asarray(to, float) - place
        return now + (math.degrees(math.atan2(d[0], d[2])) - now + 180.) % 360. - 180.

    # The two Pokemon

    def play_two(self):
        before, self.two = self.two, self.at_home()
        hangs = {}                               # (until when a place, turn or size is that of a joint, put there anew each tick)
        for j, q in enumerate(self.records):
            c, k = q.command, 2*q.first
            if c not in (1, 2, 3, 4, 5, 6, 7, 0x18, 0x19, 0x1a) or k >= self.ticks:
                continue
            if c == 4:
                for who in (0, 1):
                    self.go_home(q, who, 'PTS')
                continue
            who = q.i(0)
            if who not in (0, 1):
                continue
            body = self.two[who]
            free = ''.join(name for name in 'PTS' if k >= hangs.get((who, name), 0))
            if c == 1 and 'P' in free:
                v = vector(q, 1)
                if q.i(6) and who == 0:
                    v[0] = -v[0]
                if q.i(5):
                    v = about_y(body.T[k, 1], v)
                body.go('P', q, body.P[k] + v if q.i(4) else v)
            elif c == 2:
                other = q.i(1)
                to = self.beside(other, q.i(2), vector(q, 3), q.i(7), q.i(9), k)[0]
                if q.i(6) != 100:
                    to = body.P[k] + (to - body.P[k])*q.i(6)/100.
                if 'P' in free:
                    body.go('P', q, to)
                if q.i(8) and 'T' in free:
                    body.T[k:] = self.two[other].T[k]
            elif c == 3:
                self.go_home(q, who, free)
            elif c == 5 and 'S' in free:
                v = vector(q, 1)
                body.go('S', q, body.S[k]*v if q.i(4) else v)
            elif c == 6 and 'T' in free:
                v = vector(q, 1)
                if q.i(4):
                    v = (-v if q.i(5) and who == 0 else v) + body.T[k]
                body.go('T', q, v)
            elif c == 7 and 'T' in free:
                towards = self.facing(body.place()[k], self.at(q.i(1), q.i(2), k), body.T[k, 1])
                body.go('T', q, (body.T[k, 0], towards + q.f(3), body.T[k, 2]))
            elif c == 0x18 and q.i(1) >= 0:
                end = min([2*z.first for z in self.records[j + 1:] if z.command == 0x18 and z.i(0) == who] + [self.ticks])
                now, self.two = self.two, before
                hung = list(self.on_joints(q.i(1), text(q, 2), k, end))
                self.two = now
                for first, last, place, turn, size, _ in hung:
                    for on, name, values in ((q.i(10), 'P', place + vector(q, 13)), (q.i(11), 'T', angles(turn) + vector(q, 16)),
                                             (q.i(12), 'S', size)):
                        if on:
                            body.hold(name, first, last, values)
                            hangs[who, name] = last
            elif c == 0x19:
                body.go('O', q, (0., 0., 0.))
            elif c == 0x1a:
                body.swing(q, 1)
        self.carry()

    def go_home(self, q, who, names):
        for name, value in zip('PTS', (HOME[who], (0., FACES[who], 0.), (1., 1., 1.))):
            if name in names:
                self.two[who].go(name, q, value)

    def carry(self):
        """How far the motion made for a signature move carries its user: by its joints Origin and Waist, against where they are at
        rest.  In the motion's own cm, whatever size the script gives the body: only so it stands in the middle of its shots."""
        if not self.users:
            return
        clips = [(q.first, [q.i(1)]) for q in self.records if q.command == 0xf and q.i(0) == 0]
        clips += [(q.first, [q.i(j) for j in range(1, 5)]) for q in self.records if q.command == 0x10 and q.i(0) == 0]
        clips.sort()
        if not clips:
            return
        end = min([q.first for q in self.records if q.command == 0xe and q.i(0) == 0 and q.first > clips[-1][0]] + [self.length])
        body = self.two[0]
        for j, (first, motions) in enumerate(clips):
            stop = clips[j + 1][0] if j + 1 < len(clips) else end
            a, b = 2*first, min(2*stop, self.ticks)
            t, ways = (np.arange(a, b) - a)*.5, []
            for number, user in zip(motions, self.users):
                motion = joints.movement(self.cartridge, number)
                ways.append(held(self.way(motion, user['joints'], np.minimum(t, float(motion['frames']))), 30.))
            body.D[a:b] = np.einsum('nij,nj->ni', rot(body.T[a:b]), np.mean(ways, axis=0))

    @staticmethod
    def way(motion, rest, t):
        value = gfmotion.evaluate_timeline
        at, turn = np.zeros((len(t), 3)), np.tile(np.eye(3), (len(t), 1, 1))
        for name in ('Origin', 'Waist'):
            joint, own = rest.get(name), motion['bones'].get(name)
            if not joint:
                continue
            tracks = own['tracks'] if own else [[]]*9
            v = np.array([value(track, t, x) for track, x in zip(tracks[6:9], joint['translation'])]).T
            at += np.einsum('nij,nj->ni', turn, v - np.array(joint['translation']))
            half = own and own['is_axis_angle'] and any(tracks[3:6])
            r = np.array([value(track, t, x) for track, x in zip(tracks[3:6], (0, 0, 0) if half else joint['rotation'])]).T
            turn = turn @ (joints.axis_angle if half else joints.euler)(r)
        return at

    # The joints of the models

    def motions(self, r):
        """[(from which frame, motion)] of a model"""
        return [(q.first, q.i(0)) for q in self.commands[id(r)] if q.command == 0x58] or [(r.first, None)]

    def clock(self, r, first, end):
        """for some ticks: the motions of a model [(from which frame, motion)], which of them plays, and the time in it"""
        motions = self.motions(r)
        speeds = [(q.first, q.f(0)) for q in self.commands[id(r)] if q.command == 0x5a]
        k = np.arange(first, end)
        which, t = np.zeros(len(k), int), np.zeros(len(k))
        for j, (begin, _) in enumerate(motions):
            on = k >= 2*begin if j else k >= -1
            x = np.maximum(k - 2*begin, 0)*.5
            if speeds:
                x, speed, last = np.zeros(len(k)), 1., begin
                stop = motions[j + 1][0] if j + 1 < len(motions) else FOREVER
                for at, new in [s for s in speeds if begin <= s[0] < stop] + [(FOREVER, 1.)]:
                    x += np.clip(k*.5, last, at)*speed - last*speed
                    last, speed = at, new
            which[on], t[on] = j, x[on]
        return motions, which, t

    def joint(self, r, name, first, end):
        """a joint of a model over some ticks, in the world: place, turn (3 x 3), size"""
        body = self.pose(r)
        bones = joints.rig(self.cartridge, r.i(0))
        motions, which, t = self.clock(r, first, end)
        n = end - first
        points = np.zeros((4, n, 3))             # (the joint's middle and a step along each of its axes)
        points[1, :, 0] = points[2, :, 1] = points[3, :, 2] = 1.
        for j, (_, number) in enumerate(motions):
            on = which == j
            if name not in bones or not on.any():
                continue
            motion = joints.movement(self.cartridge, number)
            frames, x = motion.get('frames', 0), t[on]
            x = np.remainder(x, frames) if frames and motion['loop'] else np.minimum(x, frames)
            v, at = points[:, on], name
            while at in bones:
                bone, own = bones[at], motion.get('bones', {}).get(at, {})
                half = own.get('is_axis_angle') and any(own['tracks'][3:6])
                still = tuple(bone['scale']) + ((0., 0., 0.) if half else tuple(bone['rotation'])) + tuple(bone['translation'])
                p = np.array([gfmotion.evaluate_timeline(track, x, y)
                              for track, y in zip(own.get('tracks', [[]]*9), still)]).T
                turn = (joints.axis_angle if half else joints.euler)(p[:, 3:6])
                v = np.einsum('nij,mnj->mni', turn, v*p[None, :, :3]) + p[None, :, 6:9]
                at = bone['parent']
            points[:, on] = v
        if first % 2 == 0:
            for m in range(4):
                points[m] = held(points[m], 30. if m == 0 else FAR)
        k = np.clip(np.arange(first, end), 0, self.ticks - 1)
        world = rot(body.turn()[k], body.order)*body.size()[k][:, None, :]
        place = np.einsum('nij,nj->ni', world, points[0]) + body.place()[k]
        axes = np.einsum('nij,mnj->mni', world, points[1:] - points[:1]).transpose(1, 2, 0)
        size = np.linalg.norm(axes, axis=1)
        turn = axes/np.maximum(size, 1e-9)[:, None, :]
        flipped = np.linalg.det(turn) < 0
        turn[flipped, :, 0] *= -1.
        size[flipped, 0] *= -1.
        return place, turn, size

    def on_joints(self, group, name, first, end, but=None):
        """[(from tick, to tick, place, turn, size, the model's body)] of a joint of the models that a group has in these ticks"""
        for m in self.models:
            if m.group & 65535 != group or m is but:
                continue
            a, b = max(first, 2*m.first), min(end, 2*m.last + 2)
            if a < b and id(m) not in self.busy:
                yield a, b, *self.joint(m, name, a, b), self.pose(m)

    # Models and particles

    def pose(self, r):
        """the body of a model or a set of particles; it starts at the middle of the world, unturned"""
        if id(r) in self.bodies:
            return self.bodies[id(r)]
        body = self.bodies[id(r)] = Body(self.ticks, (0., 0., 0.), (0., 0., 0.))
        model = r.command == 0x45
        body.raw = model and r.i(2) == 2 or not model and r.i(3) == 1
        body.order = r.i(3) - 1 if model and r.i(3) else 5
        ties = [q for q in self.commands[id(r)] if q.command in ((0x50, 0x51, 0x52) if model else (0x3d, 0x3e, 0x3f))]
        for q in self.commands[id(r)]:
            k = 2*q.first
            if k >= self.ticks:
                continue
            if q in ties:
                end = min(2*min([p.first for p in ties[ties.index(q) + 1:]] + [r.last + 1]), self.ticks)
                if k < end:
                    self.tie(r, body, q, k, end)
            else:
                self.move(body, q, k)
        return body

    def move(self, body, q, k):
        c = q.command
        if c in (0x36, 0x49):
            who, node = q.i(0), q.i(1)
            to, by = self.beside(who, node, vector(q, 2), q.i(6), q.i(9), k)
            if q.i(5) != 100:
                to = body.P[k] + (to - body.P[k])*q.i(5)/100.
                by = body.C[k] + (by - body.C[k])*q.i(5)/100.
            body.go('P', q, to)
            body.go('C', q, by)
            if q.i(6):                           # (without the word it stays as it was)
                body.S2[k:] = (-1. if who == 0 else 1., 1., 1.)
            if q.i(8):
                body.T[k:] = (0., FACES[who], 0.) if node in (GROUND, MIDDLE) else self.two[who].T[k]
        elif c in (0x35, 0x48):
            v = vector(q, 0)
            body.go('C', q, body.C[k].copy() if q.i(3) == 1 else np.zeros(6))
            body.go('P', q, body.P[k] + v if q.i(3) == 1 else v)
        elif c in (0x39, 0x4b):
            v = vector(q, 0)
            body.go('S', q, body.S[k]*v if q.i(3) == 1 else v)
        elif c in (0x3a, 0x4c):
            v = vector(q, 0)
            body.go('T', q, body.T[k] + v if q.i(3) == 1 else v)
        elif c in (0x3b, 0x4d):
            place, to, turn = body.place()[k], self.at(q.i(0), q.i(1), k), body.T[k].copy()
            turn[1] = self.facing(place, to, turn[1] - q.f(2)) + q.f(2)
            if q.i(3):
                d = to - place
                turn[0] = -math.degrees(math.atan2(d[1], math.hypot(d[0], d[2])))
            body.go('T', q, turn)
        elif c in (0x43, 0x5e):
            body.swing(q, 0)

    def tie(self, r, body, q, k, end):
        """it goes with a joint of a model, with a Pokemon, or with the trainer's hand"""
        if q.command in (0x3d, 0x50):
            if q.i(0) < 0:
                return
            self.busy.add(id(r))
            hung = list(self.on_joints(q.i(0), text(q, 1), k, end, r))
            self.busy.discard(id(r))
            for a, b, place, turn, size, bearer in hung:
                if q.i(9):
                    body.hold('P', a, b, place)
                    body.hold('C', a, b, bearer.C[a:b])
                if q.i(10):
                    body.hold('T', a, b, angles(turn))
                if q.i(11):
                    body.hold('S', a, b, size)
                body.raw = body.raw or bearer.raw
            if hung:
                body.O[k:], body.T2[k:] = vector(q, 12), vector(q, 15)
        elif q.command in (0x3e, 0x51):
            if not q.i(0):
                return
            who, node, ticks = q.i(1), q.i(2), np.arange(k, end)
            body.hold('P', k, end, self.at(who, node, ticks))
            body.hold('C', k, end, self.rise(who, node, ticks))
            body.O[k:] = vector(q, 3)
            if q.i(6):
                body.hold('T', k, end, self.two[who].T[k:end])
            if q.i(7):
                body.hold('S', k, end, self.two[who].S[k:end])
        elif q.i(0):
            body.trainer = q

    # The camera

    def camera(self, own, wider=1.):
        """eye, aim, lens (degrees, upright), roll (degrees), whether a new shot begins, whether it is the battle's own, and what the
        picture is of, for each tick.  own: the battle's own camera (eye, aim, lens); wider: the lenses of the script that much wider
        (as a tangent).  self.G: how eye and aim move with the height of the two, as C of a body"""
        n = self.ticks
        view = View(n, own)
        shake, clips = np.zeros((n, 3)), []

        def lens(degrees):
            return math.degrees(2*math.atan(math.tan(math.radians(degrees)*.5)*wider))
        for q in self.records:
            c, k = q.command, 2*q.first
            if k >= n or not 0x21 <= c <= 0x30:
                continue
            if c == 0x24:
                view.go(k, q, *own, np.zeros(6), 0)
                view.shot(k, q, True)
            elif c in (0x21, 0x22, 0x23):
                eye, aim, degrees, kind, by = self.stand(view, q, k)
                # (0: it goes on as it is; the battle's own is 30)
                view.go(k, q, eye, aim, lens(degrees or 30.) if degrees or view.own[k] else None, by, kind)
                view.shot(k, q, False, 0 if c == 0x21 else q.i(0) + 1)
            elif c == 0x25:
                turn = -float(q.i(0)) if q.i(2) and q.i(3) == 1 else float(q.i(0))
                w = ease((np.arange(k, n) - k)/float(max(2*(q.last - q.first), 1)), q.i(1))
                view.E[k:] = view.A[k] + about_y(-turn*w, np.tile(view.E[k] - view.A[k], (n - k, 1)))
                view.own[k:] = False
            elif c == 0x28:
                end = min(n, 2*q.last + 1)
                t = (np.arange(k, end) - k)/float(max(1, 2*(q.last - q.first)))
                shake[k:end, q.i(3) if q.i(3) in (0, 1, 2) else 1] += (q.f(0) + (q.f(1) - q.f(0))*t)*np.sin(2*np.pi*q.f(2)*t)
            elif c in (0x29, 0x2a, 0x2d) and clips and clips[-1].end > k:
                clips[-1].end = k
                if c == 0x2d:
                    clips[-1].stays = q.i(0)
                    view.cut[k] = not q.i(0)
            if c in (0x29, 0x2a):
                clips.append(self.clip_at(q, k))
                view.own[k:] = False
                view.cut[k] = True
            elif c == 0x2d and clips and clips[-1].stays:
                view.film(clips[-1], self.film(clips[-1], k, k + 1), k, n)
            elif c == 0x2e and clips:
                clips[-1].turns.append((k, q.f(0)))
            elif c == 0x2f and clips:
                clips[-1].sizes.append((k, vector(q, 0)))
            elif c == 0x30 and clips:
                clips[-1].speeds.append((k, q.f(0)))
        for clip in clips:
            a, b = clip.k, min(clip.end, n)
            if a < b:
                shot = self.film(clip, a, b)
                view.film(clip, shot, a, b)
                view.kind[a:b] = 10 if clip.who is None else 11 + clip.who
                for k, _ in clip.turns + clip.sizes:
                    view.cut[k] = True
                view.cut[a:b] |= shot[4]
        self.G = view.G
        return view.E + shake, view.A + shake, view.F, view.roll, view.cuts(), view.own, view.kind

    def stand(self, view, q, k):
        """where a command puts the camera: eye, aim, lens, ease, how it moves with the height of the two"""
        by = np.zeros(6)
        if q.command == 0x21:
            eye, aim = vector(q, 0), vector(q, 3)
            if q.i(8):
                eye, aim = eye + view.E[k], aim + view.A[k]
            return eye, aim, q.f(6), q.i(7), by
        if q.command == 0x23:
            side = q.i(0)
            v = [vector(q, 1), vector(q, 4)]
            if q.i(8) and side == 0:
                v = [x*[-1, 1, 1] for x in v]
            if q.i(9) and side in (0, 1):
                v = [about_y(FACES[side], x) for x in v]
            base = HOME[side] if side in (0, 1) else np.zeros(3)
            return base + v[0], base + v[1], q.f(7), q.i(10), by
        who, node = q.i(0), q.i(1)
        turned = self.number in OTHER_SIDE
        eye, aim = [self.beside(who, node, vector(q, word), 0 if turned else q.i(10), q.i(12), k)[0] for word in (2, 5)]
        by = self.rise(who, node, k)
        if turned and q.i(10) and who:
            eye, aim = eye*[-1, 1, 1], aim*[-1, 1, 1]
        if q.i(9) != 100:
            eye, aim, by = [now + (to - now)*q.i(9)/100. for now, to in ((view.E[k], eye), (view.A[k], aim), (view.G[k], by))]
        return eye, aim, q.f(8), q.i(14), by

    def clip_at(self, q, k):
        if q.command == 0x2a:
            return Clip(q.i(1), k, self.ticks, vector(q, 2), np.zeros(6), 0., bool(q.i(5)), None)
        who, node = q.i(2), q.i(3)
        at, by = self.beside(who, node, vector(q, 4), q.i(7), q.i(9), k)
        return Clip(q.i(1), k, self.ticks, at, by, self.yaw(who, node, k) if q.i(9) else 0., bool(q.i(7)) and who == 0, who)

    def film(self, clip, first, end):
        """eye, aim, lens, roll and cuts of a clip over some ticks"""
        data = self.cartridge.effect(clip.motion)
        frames = struct.unpack_from('<I', data, struct.unpack_from('<I', data, 16)[0])[0]
        k = np.arange(first, end)
        t = (k - clip.k)*.5
        if clip.speeds:
            t, speed, last = np.zeros(len(k)), 1., clip.k
            for at, new in clip.speeds + [(FOREVER, 1.)]:
                t += (np.clip(k, last, at) - last)*.5*speed
                last, speed = at, new
        x = zsource.camera(data, np.minimum(t, frames))
        frame = joints.euler(x[:, 4:7])
        eye, back, up, lens = x[:, 7:10].copy(), frame[:, :, 2].copy(), frame[:, :, 1].copy(), np.degrees(x[:, 2])
        cut = np.zeros(len(k), bool)
        if not clip.speeds and len(k) > 4:
            # what a clip does at once from one of its frames to the next is a cut: the tick between shows the frame before
            steps = [(np.linalg.norm(np.diff(v[::2], axis=0), axis=1), least, times) for v, least, times in ((eye, 30., 6), (back, .12, 6))]
            steps.append((np.abs(np.diff(lens[::2])), 6., 8))
            for j in range(len(steps[0][0])):
                if any(step[j] > max(least, times*usual(step, j)) for step, least, times in steps):
                    cut[2*j + 2] = True
                    for v in (eye, back, up, lens):
                        v[2*j + 1] = v[2*j]
        aim = eye - back*np.linalg.norm(eye, axis=1, keepdims=True)
        if clip.mirror:
            eye, aim, up = eye*[-1, 1, 1], aim*[-1, 1, 1], up*[-1, 1, 1]
        turn, size = np.full(len(k), clip.turn), np.ones((len(k), 3))
        for at, degrees in clip.turns:
            turn[k >= at] = -degrees
        for at, v in clip.sizes:
            size[k >= at] = v
        eye, aim, up = about_y(turn, eye)*size, about_y(turn, aim)*size, about_y(turn, up)
        # the roll: how far its own up is from the plain one
        ahead = aim - eye
        ahead = ahead/np.maximum(np.linalg.norm(ahead, axis=1, keepdims=True), 1e-9)
        side = np.cross(ahead, [0., 1., 0.])
        level = np.linalg.norm(side, axis=1, keepdims=True)
        side = side/np.maximum(level, 1e-9)
        roll = np.degrees(np.arctan2((up*side).sum(1), (up*np.cross(side, ahead)).sum(1)))
        roll[level[:, 0] < .05] = 0.
        return eye + clip.at, aim + clip.at, lens, roll, cut


class View:
    """the camera over the ticks: E eye, A aim, F lens, G how both move with the height of the two"""

    def __init__(self, ticks, own):
        eye, aim, lens = own
        self.ticks = ticks
        self.E, self.A = np.tile(np.asarray(eye, float), (ticks, 1)), np.tile(np.asarray(aim, float), (ticks, 1))
        self.F, self.G = np.full(ticks, float(lens)), np.zeros((ticks, 6))
        self.roll, self.cut = np.zeros(ticks), np.zeros(ticks, bool)
        self.own, self.kind = np.ones(ticks, bool), np.zeros(ticks, int)

    def go(self, k, q, eye, aim, lens, by, kind):
        """from tick k on to these values; the lens always goes evenly"""
        for track, to, how in ((self.E, eye, kind), (self.A, aim, kind), (self.G, by, kind), (self.F, lens, 0)):
            if to is None:
                continue
            to, long = np.asarray(to, float), 2*(q.last - q.first)
            if long == 2:                        # (one frame: the 3DS shows the old picture, then the new one, a cut)
                track[k + 2:] = to
            elif long:
                w = ease((np.arange(k, self.ticks) - k)/float(long), how)
                track[k:] = track[k] + (to - track[k])*(w[:, None] if track.ndim > 1 else w)
            else:
                track[k:] = to

    def shot(self, k, q, own, kind=None):
        long = q.last - q.first
        k += 2*(long == 1)
        self.own[k:], self.roll[k:] = own, 0
        if kind is not None:
            self.kind[k:] = kind
        if long < 2 and k < self.ticks:
            self.cut[k] = True

    def film(self, clip, shot, first, end):
        self.E[first:end], self.A[first:end], self.F[first:end], self.roll[first:end] = shot[:4]
        self.G[first:end], self.own[first:end] = clip.by, False

    def cuts(self):
        """a cut is where the picture changes at once"""
        way = self.A - self.E
        way /= np.maximum(np.linalg.norm(way, axis=1, keepdims=True), 1e-6)
        jump = np.ones(self.ticks, bool)
        jump[1:] = ((np.linalg.norm(np.diff(self.E, axis=0), axis=1) > 12.) | (np.linalg.norm(np.diff(way, axis=0), axis=1) > .07) |
                    (np.abs(np.diff(self.F)) > 3.))
        cut = self.cut & jump
        cut[0] = True
        return cut


def usual(steps, j):
    """how much a track changes around a step"""
    around = sorted(steps[i] for i in (j - 2, j - 1, j + 1, j + 2) if 0 <= i < len(steps)) or [0.]
    return around[len(around)//2]


def text(q, word):
    return q.params[4*word:4*word + 32].split(b'\0')[0].decode('ascii', 'replace')
