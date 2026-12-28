"""A script as the tables of the bank: its models, particles, camera and bodies as zplay.py works them out tick by tick, in as few straight
pieces as follow each track.

A place is said from the user's place at home (node 7), before the camera (node 11), in the trainer's hand (node 6) or from the target's
place (node 8: what stands at every target, which the player draws once more at each further one).

Keys of a model, 24 bytes: 1 size (below 0 in x: mirrored), 2 turn, 3 colour of a material, 4 place, 5 and 6 how far the place moves (cm)
for each cm the user, the target is taller than taken, 7 the motion's own clock (ticks), where the script changes its speed.
Events of a set of particles, 48 bytes: 12 it begins, 13 place, 14 size, 15 turn, 16 no new particles, 17 the keys 5 and 6 in one; and of
the picture: 1 the colour over the stage, 2 the arena's stage shown or hidden, 18 the whole picture goes to a colour or comes back.
The camera, 32 bytes a tick: tick, a cut (bit 0) and the roll (180 a degree), eye, aim, lens.
The way of the two, 32 bytes a tick: how far each is from home and how far it has turned about y; their poses, 64 bytes a tick: size and the
turns about x and z of each, then how far eye and aim move for each cm the user, the target is taller."""
import numpy as np

import joints
from usum_scripts import of_group
from zplay import FACES, in_bank, place_in_bank
from zscript import vector

INSTANCE = np.dtype([('part', '>u2'), ('first', '>u2'), ('last', '>u2'), ('begins', '>u2'), ('node', 'u1'), ('turned', 'u1'), ('kind', 'u1'),
                     ('loop', 'u1'), ('offset', '>f4', 3), ('keys', '>u4'), ('count', '>u2'), ('put', '>u2')])
KEY = np.dtype([('first', '>u2'), ('last', '>u2'), ('kind', 'u1'), ('constant', 'u1'), ('material', '>u2'), ('value', '>f4', 4)])
EVENT = np.dtype([('first', '>u2'), ('last', '>u2'), ('kind', 'u1'), ('run', 'u1'), ('mode', 'u1'), ('node', 'u1'), ('flag', 'u1'), ('free', 'u1'),
                  ('put', '>u2'), ('value', '>f4', 9)])
VIEW = np.dtype([('tick', '>u2'), ('cut', '>u2'), ('eye', '>f4', 3), ('aim', '>f4', 3), ('lens', '>f4')])
ACTION = np.dtype([('first', '>u2'), ('last', '>u2'), ('kind', '>u4'), ('who', '>u4'), ('value', '>u4')])
SIZE, TURN, COLOUR, PLACE, BY_USER, BY_TARGET, CLOCK = range(1, 8)
SET, SET_PLACE, SET_SIZE, SET_TURN, SET_STOP, SET_BY = range(12, 18)
COLOUR_OVER, STAGE, FADE = 1, 2, 18
OUT = 0xF1                                       # (an event that is taken out)
SHOWN = 1                                        # (an action: one of the two is shown or hidden)
HOME, AT_TARGET, EYE, HAND = 7, 8, 11, 6
TARGET = 0., 0., 400.
NEAR = .35                                       # (how far a piece may be off its track: cm, degrees)
SKY, NAME = {6860, 6861, 6477}, 6047             # (models; NAME: a picture of the menu, as the kinds UNSEEN are)
UNSEEN = 6, 11
Z_SCRIPTS = range(929, 1012)
HAND_JOINTS = 'Bngl', 'LHand', 'Ref:EndLHand'
MOST_SETS = 64

BATTLE = (125., 50., 360.), (-50., 50., -40.), 30.              # the battle's own camera as a script takes it to be
BOTH = (-460., 214., 294.), (0., 67., -9.), 47.                 # a view of both, for what an ordinary move leaves to it
ENDS = (460., 214., -94.), (0., 67., 209.), 47.                 # the same in the bank's axes: the last shot of a Z-Move
WIDTH, WIDE = 1.28, 5./3.                        # of the picture against its height: the battle's here, the 3DS's
ON_HIMSELF = 969                                 # Extreme Evoboost has no target: its last shot stays its own


def ordinary(script):
    return script not in Z_SCRIPTS


def drawn(r):
    """whether a model of a script is shown at all; the sky of the openings also stands in others, for one frame"""
    return r.i(2) not in UNSEEN and r.i(0) != NAME and not (r.i(0) in SKY and r.first == r.last)


def parts(script, records):
    """[(model, motion)] of a scene in the base bank, in its order; the pooled models of the ordinary moves are among them"""
    out = {}
    for k, r in enumerate(records):
        if r.command == 0x85 and ordinary(script):
            out[r.i(0), r.i(1)] = None
        elif r.command == 0x45 and drawn(r):
            out.update({(r.i(0), motion): None for motion in [q.i(0) for q in of_group(records, k) if q.command == 0x58] or [None]})
    return list(out)


def fades(records):
    """7e takes the whole picture to a colour over its frames, 7d brings it back; between the two it stays"""
    out, colour = [], (0., 0., 0.)
    for r in sorted((r for r in records if r.command in (0x7d, 0x7e)), key=lambda r: (r.first, -r.command)):
        if r.command == 0x7e:
            colour = tuple(min(1., max(0., r.f(k)/255.)) for k in (1, 2, 3))
        out.append((2*r.first, 2*(r.last if r.last > r.first else r.first + 2), FADE, 0, 0, 0, 0, (*colour, float(r.command == 0x7e))))
    return out


def pieces(first, track, keep, before):
    """[(from tick, to tick, value)]: straight pieces within `keep` of the track; before: what holds until it begins"""
    track = np.asarray(track, float)
    n = len(track)
    keep = np.broadcast_to(np.asarray(keep, float), (n,))
    out = [(first, first, track[0])] if np.abs(track[0] - before).max() > 1e-6 else []

    def fits(a, b):
        if b - a < 2:
            return True
        w = (np.arange(a + 1, b) - a)[:, None]/float(b - a)
        return bool((np.abs(track[a] + (track[b] - track[a])*w - track[a + 1:b]).max(axis=1) <= keep[a + 1:b]).all())
    a = 0
    while a < n - 1:
        good, step = a + 1, 1
        while good + step < n and fits(a, good + step):
            good += step
            step *= 2
        bad = min(n - 1, good + step)
        while bad - good > 1:
            middle = (good + bad)//2
            if fits(a, middle):
                good = middle
            else:
                bad = middle
        if bad > good and fits(a, bad):
            good = bad
        if np.abs(track[a:good + 1] - track[a]).max() > 1e-6:
            out.append((first + a, first + good, track[good]))
        a = good
    return out


def track(play, r, first, last):
    """place, turn, size and what the place owes to the height of the two, of a record's model or set"""
    body, ticks = play.pose(r), slice(first, last + 1)
    return dict(zip('PT', in_bank(body.place()[ticks], body.turn()[ticks], body.order, body.raw)), S=body.size()[ticks],
                C=owed(body.C[ticks], body.raw), node=EYE if body.raw else HOME)


def swarmed(piece):
    """the same of a piece of a pooled group"""
    return dict(zip('PT', in_bank(piece['P'], piece['T'], piece['order'], piece['raw'])), S=piece['S'], C=owed(piece['C'], piece['raw']),
                node=EYE if piece['raw'] else HOME)


def owed(c, raw):
    return np.zeros_like(c) if raw else c*np.array([-1., 1., -1.]*2)


def at_every_target(t):
    t['node'], t['P'] = AT_TARGET, t['P'] - np.array(TARGET)


def close(size):
    """how far a size may be off"""
    return .004*np.abs(size).max(axis=1) + 2e-4


class Models:
    """the instances of a script and their keys"""

    def __init__(self):
        self.instances, self.keys, self.ends = [], [], []

    def add(self, part, first, last, begins, kind, loop, t, ends, more=()):
        """more: keys beside those of its track; ends: its range ends it, and its last frame is the first of the next shot"""
        keys = [(a, b, PLACE, 0, 65535, (*v, 0.)) for a, b, v in pieces(first, t['P'], NEAR, t['P'][0])]
        keys += [(a, b, TURN, 0, 65535, (*v, 0.)) for a, b, v in pieces(first, t['T'], NEAR, np.zeros(3))]
        keys += [(a, b, SIZE, 0, 65535, (*v, 0.)) for a, b, v in pieces(first, t['S'], close(t['S']), np.ones(3))]
        for name, by in ((BY_USER, t['C'][:, :3]), (BY_TARGET, t['C'][:, 3:])):
            if np.abs(by).max() > 1e-4:
                keys += [(a, b, name, 0, 65535, (*v, 0.)) for a, b, v in pieces(first, by, .004, np.zeros(3))]
        keys = sorted([*keys, *more], key=lambda k: k[0])
        self.instances.append((part, first, last, begins, t['node'], 0, kind, loop, t['P'][0], 24*len(self.keys), len(keys), 0))
        self.keys += keys
        self.ends.append(ends)

    def tables(self):
        return np.array(self.instances, INSTANCE), np.array(self.keys, KEY), self.ends


def models(play, swarm, number):
    """number: the part of a (model, motion)"""
    out = Models()
    for r in play.models:
        if not drawn(r):
            continue
        commands, motions, materials = play.commands[id(r)], play.motions(r), [m['name'] for m in play.cartridge.model(r.i(0))['materials']]
        for j, (begins, motion) in enumerate(motions):
            first = begins if j else r.first
            last = motions[j + 1][0] - 1 if j + 1 < len(motions) else r.last
            if first > last:
                continue
            a, b = 2*first, 2*last + 1
            t = track(play, r, a, b)
            if ordinary(play.number) and r.i(1) == 1 and t['node'] == HOME:
                at_every_target(t)
            more = []
            if motion and any(q.command == 0x5a for q in commands):
                clock = play.clock(r, a, b + 1)[2]*2.
                more = [(x, y, CLOCK, 0, 65535, (*v, 0., 0., 0.)) for x, y, v in pieces(a, clock[:, None], .05, np.zeros(1))]
            more += [(2*q.first, 2*q.last, COLOUR, q.i(8) & 255, materials.index(q.name()) if q.name() in materials else 65535,
                      [q.f(k) for k in range(9, 13)]) for q in commands if q.command == 0x56]
            out.add(number((r.i(0), motion)), a, b, 2*begins if motion else 65535, r.i(2), loops(play.cartridge, motion), t,
                    last == r.last and last > first and not r.stays, more)
    for p in swarm:
        if p['model']:
            motion = p['what'][1]
            out.add(number(p['what']), p['first'], p['last'], 65535 if motion is None else p['first'], p['kind'], loops(play.cartridge, motion),
                    swarmed(p), p['to_the_end'])
    return out.tables()


def loops(cartridge, motion):
    return bool(motion) and joints.movement(cartridge, motion)['loop']


def particles(play, swarm, number):
    """number: the place of a set in the particle file"""
    events, run, ends = fades(play.records), 0, []

    def moves(first, t):
        out = [(a, b, SET_PLACE, run, 0, 0, 0, tuple(v)) for a, b, v in pieces(first, t['P'], NEAR, np.zeros(3))]
        if np.abs(t['C']).max() > 1e-4:
            out += [(a, b, SET_BY, run, 0, 0, 0, tuple(v)) for a, b, v in pieces(first, t['C'], .004, np.zeros(6))]
        return out

    def turns(first, t):
        return [(a, b, SET_TURN, run, 0, 0, 0, tuple(v)) for a, b, v in pieces(first, t['T'], NEAR, np.zeros(3))] + \
               [(a, b, SET_SIZE, run, 0, 0, 0, tuple(v)) for a, b, v in pieces(first, t['S'], close(t['S']), np.ones(3))]
    for r in play.records:
        if r.command != 0x32:
            continue
        first, set_of = 2*r.first, (float(number(r.i(0))),)
        t = track(play, r, first, 2*r.last + 1)
        if play.pose(r).trainer is not None:
            held = [q for q in play.commands[id(r)] if q.command == 0x3f and q.i(0)]
            events += [(first, 2*r.last, SET, run, r.i(3), HAND, 0, set_of)]
            events += [(2*q.first, 2*q.last, SET_PLACE, run, 0, 0, 0, tuple(vector(q, 12))) for q in held]
        else:
            if ordinary(play.number) and r.i(2) == 1 and t['node'] == HOME:
                at_every_target(t)
            events += [(first, 2*r.last, SET, run, r.i(3), t['node'] if t['node'] == AT_TARGET else HOME, 0, set_of)] + moves(first, t)
        events += turns(first, t)
        events += [(2*q.first, 2*q.first, SET_STOP, run, 0, 0, 0, ()) for q in play.commands[id(r)] if q.command == 0x33]
        ends.append(r.last > r.first and not r.stays)
        run += 1
    for p in swarm:
        if p['model']:
            continue
        t = swarmed(p)
        events += [(p['first'], p['last'] - 1, SET, run, p['kind'], HOME, 0, (float(number(p['what'])),))]
        events += moves(p['first'], t) + turns(p['first'], t)
        if p['stop'] is not None and p['stop'] < p['last']:
            events.append((p['stop'], p['stop'], SET_STOP, run, 0, 0, 0, ()))
        ends.append(False)
        run += 1
    if run > MOST_SETS:
        raise ValueError('script %d has %d sets of particles; the player takes %d' % (play.number, run, MOST_SETS))
    return event_table(events), ends


def event_table(events):
    out = np.zeros(len(events), EVENT)
    for row, (first, last, kind, run, mode, node, flag, value) in zip(out, sorted(events, key=lambda e: e[0])):
        row['first'], row['last'], row['kind'], row['run'], row['mode'], row['node'], row['flag'] = first, last, kind, run, mode, node, flag
        row['value'][:len(value)] = value
    return out


def seen(play, ticks):
    """whether each of the two is shown"""
    shown = np.ones((ticks, 2), bool)
    for r in play.records:
        if r.command == 0xa and r.i(0) in (0, 1):
            shown[2*r.first:, r.i(0)] = bool(r.i(1))
    return shown


def without_flashes(cut, own, tracks):
    """A script gives the camera back a few pictures before its end: the battle's own comes then anyway, so the shot before it stays.  And
    the Z-Moves begin with five pictures of the battle's own, right behind the opening: their first shot stands there from the start."""
    n = len(cut)
    cuts = [k for k in range(1, n) if cut[k]]
    if cuts and cuts[0] <= 12 and own[:cuts[0]].all() and not own[cuts[0]]:
        for x in tracks:
            x[:cuts[0]] = x[cuts[0]]
        cut[cuts.pop(0)] = False
    if cuts and n - cuts[-1] <= 10 and own[cuts[-1]:].all():
        for x in tracks:
            x[cuts[-1]:] = x[cuts[-1] - 1]
        cut[cuts[-1]] = False


def views(eye, aim, lens, roll, cut):
    out = np.zeros(len(eye), VIEW)
    out['tick'], out['eye'], out['aim'], out['lens'] = np.arange(len(eye)), eye, aim, lens
    out['cut'] = np.rint((roll + 180.) % 360.*180. - 180.*180.).astype(int) & 0xFFFE | cut
    return out


def lines(eye, aim):
    """the way the camera looks, and how far its aim is"""
    way = aim - eye
    far = np.linalg.norm(way, axis=1)
    return way/np.maximum(far, 1e-6)[:, None], far


def ordinary_camera(play, ticks):
    """An ordinary move: what the script leaves to the battle is the view of both; its own shots are half as much wider as the battle's
    picture is narrower.  Nothing for a script without any."""
    eye, aim, lens, roll, cut, own, kind = [x[:ticks] for x in play.camera(BOTH, (WIDE/WIDTH)**.5)]
    if own.all():
        return np.zeros(0, VIEW)
    without_flashes(cut, own, (eye, aim, lens, roll, kind))
    way, _ = lines(eye, aim)
    shown = seen(play, ticks)
    for who in (0, 1):                           # (the aim of a clip lies anywhere along its line: at the depth of the one it shows)
        to = play.at(who, 15, np.arange(ticks)) - eye
        depth = (to*way).sum(1)
        off = np.linalg.norm(to - way*depth[:, None], axis=1)
        on = (kind >= 10) & shown[:, who] & (depth > 60.) & (off < .6*depth*np.tan(np.radians(lens)*.5)*1.33)
        aim = np.where(on[:, None], eye + way*depth[:, None], aim)
    return views(place_in_bank(eye), place_in_bank(aim), lens, roll, cut)


def camera(play, ticks):
    """A Z-Move: the aim lies at the depth of the one it shows, so that the player can fit the shot to its size.  The picture is as high as
    the 3DS's, and wider only so far as one of the two would be cut off at its side, the same through a shot."""
    eye, aim, lens, roll, cut, own, kind = [x[:ticks] for x in play.camera(BATTLE)]
    without_flashes(cut, own, (eye, aim, lens, roll, kind, play.G))
    way, far = lines(eye, aim)
    shown = seen(play, ticks)
    right = np.cross(way, [0., 1., 0.])
    right /= np.maximum(np.linalg.norm(right, axis=1, keepdims=True), 1e-6)
    up = np.cross(right, way)
    half = np.tan(np.radians(lens)*.5)
    depth, best, side = np.maximum(far, 60.), np.full(ticks, 9.), np.zeros((ticks, 2))
    for who in (0, 1):
        to = play.at(who, 15, np.arange(ticks)) - eye
        z = (to*way).sum(1)
        x, y = [np.abs((to*axis).sum(1))/np.maximum(z*half, 1e-6) for axis in (right, up)]
        inside = shown[:, who] & (z > 30.) & (x < 1.9) & (y < 1.4)
        off = np.hypot(x, y)
        side[:, who] = np.where(inside & (x < 1.67), x, 0.)
        nearer = inside & (off < best)
        depth[nearer], best[nearer] = z[nearer], off[nearer]
    starts, wider = [k for k in range(ticks) if cut[k]] + [ticks], np.ones(ticks)
    for a, b in zip(starts, starts[1:]):
        if side[a:b].max() > 0:
            wider[a:b] = min(WIDE/WIDTH, max(1., (side[a:b].max() + .15)/WIDTH))
    lens = np.degrees(2*np.arctan(half*wider))
    eye, aim = place_in_bank(eye), place_in_bank(eye + way*depth[:, None])
    last = max((k for k in range(1, ticks) if cut[k]), default=ticks)
    if ticks - last > 10 and own[last:].all() and play.number != ON_HIMSELF:
        eye[last:], aim[last:], lens[last:] = ENDS
        roll[last:] = 0.
    return views(eye, aim, lens, roll, cut)


def bodies(play, ticks):
    """the way of the two and their poses, each only where there is one; the camera comes first"""
    way, pose = [], []
    for who, body in enumerate(play.two):
        turn = body.T[:ticks]
        way += [place_in_bank((body.place() + body.D)[:ticks]) - np.array(TARGET)*who, (turn[:, 1] - FACES[who])[:, None]]
        pose += [body.S[:ticks], turn[:, :1], -turn[:, 2:]]
    way, pose = np.hstack(way), np.hstack(pose + [owed(play.G[:ticks], False)])
    plain = np.array([1., 1., 1., 0., 0.]*2 + [0.]*6)
    return [x.astype('>f4') if np.abs(x - still).max() > 1e-4 else np.zeros((0, x.shape[1]), '>f4') for x, still in ((way, 0.), (pose, plain))]


def shown_when(play, actions, ticks):
    """the actions of the two, with the script's own times at which each is shown"""
    shown, out = seen(play, ticks), [a for a in actions if a['kind'] != SHOWN]
    for who in (0, 1):
        for k in np.flatnonzero(np.diff(shown[:, who], prepend=True)):
            out.append(np.array((k, k, SHOWN, who, shown[k, who]), ACTION))
    return np.array(sorted(out, key=lambda a: a['first']), ACTION)
