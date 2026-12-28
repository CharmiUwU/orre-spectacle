"""The openings of the signature Z-Moves, where the trainer calls and the Pokemon takes in his power, as the tables of the bank.

An opening has neither a camera nor ways of the bodies here (trainer-z.bin has them), so its models and particles stay bound to what they
belong to: the user's feet (node 0) or middle (1), the trainer (4), his hand (6), the place of the user (7).  Its script says

  a size, turn or place with the last word 1 in addition to the one before: the crystal's glow of each move has a size of its own, and all of
      them then grow by the same 1.35
  what is put at the user once (49, 36): it stays there when he jumps, so it carries the tick it was put down at
  what hangs on a joint of a model with the word behind the joint's name: it takes over how the joint is turned"""
import numpy as np

import gfmotion
import joints
from usum_scripts import of_group
import zscript
from zplay import angles, text
from ztracks import HAND, HAND_JOINTS, HOME, INSTANCE, KEY, PLACE, SET, SET_PLACE, SET_SIZE, SET_STOP, SET_TURN, SIZE, TURN, drawn, event_table, fades

TRAINER, BESIDE_USER = 4, (0, 16)
MIDDLE = np.array([0., 75., 0.])
CLOSE, FAR = .2, 1250.                           # (cm: how far a way may be off; how far from the field anything goes)


class Model:
    """a model over one of its motions; times in frames"""

    def __init__(self, r, part, motion, first, last, begins, loop):
        self.group, self.part, self.model, self.motion, self.kind = r.group & 65535, part, r.i(0), motion, r.i(2)
        self.first, self.last, self.begins, self.loop, self.to_camera = first, last, begins, loop, r.i(3) == 4
        self.node, self.offset, self.keys, self.commands, self.ends = HOME, np.zeros(3), [], [], False

    def value(self, kind, frames, start):
        """what its keys have made of a value at these frames"""
        out = np.tile(np.asarray(start, float), (len(frames), 1))
        for first, last, what, v in self.keys:
            if what == kind:
                w = np.clip((frames - first)/float(last - first), 0., 1.) if last > first else (frames >= first).astype(float)
                out += (np.asarray(v) - out)*w[:, None]
        return out

    def put_down(self, models):
        """the tick at which it is put at the user to stay there, or nothing"""
        if any(q.command in (0x51, 0x52) and q.i(0) for q in self.commands):
            return None
        bearers = [m for q in self.commands if q.command == 0x50 and q.i(0) >= 0 for m in models if m.group == q.i(0)]
        if bearers:
            return bearers[0].put_down(models)
        return next((2*q.first for q in self.commands if q.command == 0x49), None)


def spot(node):
    return MIDDLE*(node == 1)


def beside(q, word):
    """node and place of what a command puts at the user or the trainer, or nothing"""
    if q.command in (0x49, 0x36):
        return int(q.i(1) not in BESIDE_USER), zscript.vector(q, 2)
    if not q.i(0):
        return None
    if q.command in (0x51, 0x3e):
        return int(q.i(2) not in BESIDE_USER), zscript.vector(q, 3)
    return HAND if q.command == 0x3f and text(q, 2) in HAND_JOINTS else TRAINER, zscript.vector(q, word)


def together(q, before):
    """what a size (4b, 39) or turn (4c, 3a) command comes to"""
    v = zscript.vector(q, 0)
    if q.i(3) != 1:
        return v
    return before*v if q.command in (0x4b, 0x39) else before + v


def models(cartridge, records, number):
    out = []
    for k, r in enumerate(records):
        if r.command != 0x45 or not drawn(r):
            continue
        commands, node, offset, keys = list(of_group(records, k)), None, np.zeros(3), []
        size, turn = np.ones(3), np.zeros(3)
        for q in commands:
            if q.command == 0x4b:
                size = together(q, size)
                keys.append((q.first, q.last, SIZE, size))
            elif q.command == 0x4c:
                turn = together(q, turn)
                keys.append((q.first, q.last, TURN, turn))
            elif q.command in (0x49, 0x51, 0x52):
                at = beside(q, 13)
                if at and node is None and q.first == q.last == r.first:
                    node, offset = at
                elif at:
                    keys.append((q.first, q.last, PLACE, at[1] + spot(at[0]) - spot(node)))
        motions = [(q.first, q.i(0)) for q in commands if q.command == 0x58] or [(r.first, None)]
        for j, (begins, motion) in enumerate(motions):
            last = motions[j + 1][0] - 1 if j + 1 < len(motions) else r.last
            m = Model(r, number((r.i(0), motion)), motion, begins if j else r.first, last, begins, bool(motion) and
                      joints.movement(cartridge, motion)['loop'])
            if m.first > m.last:
                continue
            m.node, m.offset, m.keys, m.commands = HOME if node is None else node, offset, list(keys), commands
            if r.i(0) in SKY:
                m.offset = offset - SKY_DOWN
            m.ends = last == r.last and last > m.first and not r.stays
            out.append(m)
    for m in out:
        for j, q in enumerate(m.commands):
            if q.command == 0x50:
                for bearer, first, places in hanging(cartridge, m.commands, j, out, m.last):
                    if first <= m.first:
                        m.node = bearer.node
                    places, last = places + spot(bearer.node) - spot(m.node), first
                    for f in corners(places):
                        m.keys.append((last, first + f, PLACE, places[f]))
                        last = first + f
        m.keys.sort(key=lambda k: k[0])
    return out


SKY, SKY_DOWN = {6860, 6861, 6477}, np.array([0., 108., 0.])        # (its pink floor lies below the trainer's shoes)


def hanging(cartridge, commands, j, models, last):
    """where a joint of the models of a group goes: [(model, first frame, a place a frame from the model's node)]"""
    q = commands[j]
    if q.i(0) < 0:
        return
    last = min([p.first - 1 for p in commands[j + 1:] if p.command == q.command] + [last])
    for m in models:
        first, end = max(q.first, m.first), min(m.last, last)
        if m.group != q.i(0) or first > end:
            continue
        frames = np.arange(first, end + 1, dtype=float)
        v = joints.place(cartridge, m.model, m.motion, frames - m.begins, m.loop, text(q, 1), zscript.vector(q, 12))
        turn = joints.euler(np.deg2rad(m.value(TURN, frames, np.zeros(3))))
        v = joints.turned(turn, m.value(SIZE, frames, np.ones(3))*v) + m.value(PLACE, frames, m.offset)
        yield m, first, v*np.minimum(1., FAR/np.maximum(.0001, np.linalg.norm(v, axis=1)))[:, None]


def corners(way):
    """the frames between which a way is straight"""
    stack, keep = [(0, len(way) - 1)], {0, len(way) - 1}
    while stack:
        a, b = stack.pop()
        if b - a > 1:
            off = np.linalg.norm(way[a:b + 1] - np.linspace(way[a], way[b], b - a + 1), axis=1)
            k = int(np.argmax(off))
            if off[k] > CLOSE:
                keep.add(a + k)
                stack.extend([(a, a + k), (a + k, b)])
    return sorted(keep)


def joint_turns(cartridge, m, name, first, count):
    """how a joint of a model is turned, a frame each"""
    frames = np.arange(first, first + count, dtype=float)
    bones, move = joints.rig(cartridge, m.model), joints.movement(cartridge, m.motion)
    long, t = move.get('frames', 0), np.maximum(frames - m.begins, 0.)
    t = np.remainder(t, long) if long and m.loop else np.minimum(t, long)
    out = np.tile(np.eye(3), (count, 1, 1))
    while name in bones:
        bone, own = bones[name], move.get('bones', {}).get(name, {})
        half = own.get('is_axis_angle') and any(own['tracks'][3:6])
        r = np.array([gfmotion.evaluate_timeline(track, t, x)
                      for track, x in zip(own.get('tracks', [[]]*9)[3:6], (0., 0., 0.) if half else bone['rotation'])]).T
        out = (joints.axis_angle if half else joints.euler)(r) @ out
        name = bone['parent']
    return angles(joints.euler(np.deg2rad(m.value(TURN, frames, np.zeros(3)))) @ out)


def particles(cartridge, records, shown, number):
    """the events of the sets, and for each set whether its range ends it and the tick it is put down at"""
    events, later, ends, puts = [], [], [], []
    for k, r in enumerate(records):
        if r.command != 0x32:
            continue
        run, commands, node, keys = len(ends), list(of_group(records, k)), None, []
        size, turn, place = np.ones(3), np.zeros(3), np.zeros(3)
        for j, q in enumerate(commands):
            c = q.command
            if c == 0x3d:
                for m, first, places in hanging(cartridge, commands, j, shown, r.last):
                    node = m.node if node is None else node
                    places, before = places + spot(m.node) - spot(node), None
                    for f, v in enumerate(places):
                        if before is None or sum((v - before)**2) >= CLOSE**2:
                            keys.append((first + f, first + f, SET_PLACE, v))
                            before = v
                    if q.i(10) == 1:
                        before = None
                        for f, v in enumerate(joint_turns(cartridge, m, text(q, 1), first, len(places))):
                            if before is None or np.abs(v - before).max() > 1.:
                                later.append((2*(first + f), 2*(first + f), SET_TURN, run, 0, 0, 0, v))
                                before = v
            elif c in (0x35, 0x36, 0x3e, 0x3f):
                if c == 0x35:
                    place = zscript.vector(q, 0) + place*(q.i(3) == 1)
                    at = HOME, place
                else:
                    at = beside(q, 12)
                if at:
                    node = at[0] if node is None else node
                    keys.append((q.first, q.last, SET_PLACE, at[1] + spot(at[0]) - spot(node)))
            elif c == 0x39:
                size = together(q, size)
                keys.append((q.first, q.last, SET_SIZE, size))
            elif c == 0x3a:
                turn = together(q, turn)
                keys.append((q.first, q.last, SET_TURN, turn))
            elif c == 0x33:
                keys.append((q.first, q.first, SET_STOP, ()))
        events.append((2*r.first, 2*r.last, SET, run, r.i(3), node or 0, 0, (float(number(r.i(0))),)))
        events += [(2*a, 2*b, what, run, 0, 0, 0, v) for a, b, what, v in keys]
        ends.append(not r.stays and r.last > r.first)
        puts.append(put_down(commands, shown))
    return events + later, ends, puts


def put_down(commands, models):
    if any(q.command in (0x3e, 0x3f) and q.i(0) for q in commands):
        return None
    bearers = [m for q in commands if q.command == 0x3d and q.i(0) >= 0 for m in models if m.group == q.i(0)]
    if bearers:
        return bearers[0].put_down(models)
    return next((2*q.first for q in commands if q.command == 0x36), None)


def tables(cartridge, script, number, set_number):
    """-> instances, keys, events; for every model and every set: whether its range ends it"""
    _, records = zscript.selected(cartridge.rom, script)
    shown = models(cartridge, records, number)
    instances, keys = [], []
    for m in shown:
        put = m.put_down(shown)
        instances.append((m.part, 2*m.first, 2*m.last + 1, 2*m.begins if m.motion else 65535, m.node, m.to_camera, m.kind, m.loop, m.offset,
                          24*len(keys), len(m.keys), put + 1 if put is not None and m.node < TRAINER else 0))
        keys += [(2*a, 2*b, what, 0, 65535, (*v, 0.)) for a, b, what, v in m.keys]
    events, ends, puts = particles(cartridge, records, shown, set_number)
    events = event_table(fades(records) + events)
    for k in np.flatnonzero((events['kind'] == SET) & (events['node'] < TRAINER)):
        put = puts[events['run'][k]]
        if put is not None:
            events['put'][k] = put + 1
    return np.array(instances, INSTANCE), np.array(keys, KEY), events, [m.ends for m in shown], ends
