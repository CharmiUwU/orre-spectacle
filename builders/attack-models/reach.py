"""Which move models reach from one Pokemon to the other (an arm, a whip, a tail, a chain), and which lie round a body (a ring).

In Sword the two stand 440 cm apart; ours are true to size and stand farther apart, so such a model would end in the air between them, or swing in the empty lane
before the target. Its placing command (c125) gets a fifth value: 440, or the model's own length where that is over 700, and the game draws out what lies between;
below zero for a model that is put at the user and reaches the target. A ring gets as fourth value of its size command (c128) how wide it is inside, half across in
centimetres: the game lays it round the whole body where that is wider.

The sections of the moves are made with an early, coarser measure (`early`); `put` measures the finished pack anew. It also puts the clubs of Ivy Cudgel's three
other masks into the user's hand until the view leaves the user, and Seismic Toss's beam gets its second picture (older.py)."""
import os
import struct
from pathlib import Path

import numpy as np

import section
from placing import SCRIPT

HOME, BODY = 440., 120.                 # Sword's distance between the two, and the height of its middle-sized body
FROM = 380., 330.                       # a model at the user, at the target counts from this length on (Dragon Tail's 335 is the shortest, a flying nut has 327)
AHEAD = {5: .28, 30: .28, 31: .28, 33: .28, 2: .29, 8: .29, 7: .22, 6: .07, 4: .10, 11: .03, 12: .03}     # how far before the body's middle a point lies (medians)
ASIDE = {'move-338'}                    # Frenzy Plant's root comes out of the ground beside the way between the two
MASKS = {'move-%d0904' % k: 126 for k in (2, 3, 4, 5)}      # Ivy Cudgel's other masks: the first tick with the user out of the picture
GRIP = 23.4                             # the cudgel is held so far above its lower end (cm); it is 122 long
LIGHT = struct.pack('>hhBBBBfffh', 30, 30, 6, 0, 0, 0, 0., 50., 0., 220)      # the place of the light that hangs on it, among the pack's places of effects


class Body:
    """a model's points in any frame of its motion"""
    def __init__(self, row, low):
        count, bones, self.frames = row[1:4]
        L = struct.unpack_from('>5I', low, 0)
        self.points = np.frombuffer(low, '>f4', 3 * count, L[0]).reshape(count, 3).astype(float)
        skin = np.frombuffer(low, 'u1', 8 * count, L[2]).reshape(count, 8)
        self.bones, self.shares = skin[:, :4].astype(int), skin[:, 4:] / 255.
        self.matrices = np.frombuffer(low, '>f4', 12 * self.frames * bones, L[3]).reshape(self.frames, bones, 3, 4).astype(float)

    def pose(self, frame):
        frame = max(0, min(self.frames - 1, frame))
        a, t = int(frame), frame - int(frame)
        now = self.matrices[a]
        if t > 0:
            now = now * (1 - t) + self.matrices[min(a + 1, self.frames - 1)] * t
        out = np.zeros_like(self.points)
        for k in range(4):
            each = now[self.bones[:, k]]
            out += self.shares[:, k][:, None] * (np.einsum('nij,nj->ni', each[:, :, :3], self.points) + each[:, :, 3])
        return out


def turned(angles, early):
    a, b, c = np.radians(angles)
    x = np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]])
    y = np.array([[np.cos(b), 0, np.sin(b)], [0, 1, 0], [-np.sin(b), 0, np.cos(b)]])
    z = np.array([[np.cos(c), -np.sin(c), 0], [np.sin(c), np.cos(c), 0], [0, 0, 1]])
    return (z @ y @ x if early else y @ x @ z).T


def value(rows, tick, start, share=False):
    """what a command's rows come to at a tick: each one goes on from where the last one is"""
    now = np.array(start, float)
    for e in rows:
        if tick < e[0]:
            break
        part = 1. if e[1] <= e[0] else min(max((tick - e[0]) / (e[1] - e[0]), 0.), 1.)
        now = now + (np.array(e[9:12]) - now) * part * (e[12] if share else 1.)
    return now


def objects(sec, first):
    """(key, object, its model) of the moves' models with materials of their own"""
    for key in sec.keys:
        if key['name'].startswith('move-') and key['name'][5:].isdigit():
            for o in key['objs']:
                if o[1] >= first and struct.unpack_from('>I', sec.lowpart[o[1]], 0x28)[0]:
                    yield key['name'], o


def reaches(sec, who, first, early=False):
    """(key, object, number for its c125) of the models at one Pokemon (who: 1 the target, 0 the user) that begin nearer than 130 cm to it and end at the
    other one, at any tick; a floor or a sky goes farther than 1,100 or more than 300 behind"""
    for key, o in objects(sec, first):
        a, b, speed, start, rows = o[2], o[3], o[8] if o[8] > 0 else 1, o[9], o[11]
        places = [e for e in rows if e[2] in (125, 126) and e[5] & SCRIPT]
        if not any(e[2] == 125 and e[7] == who for e in places):
            continue
        body, far, of = Body(sec.models[o[1]], sec.lowpart[o[1]]), 0., lambda c: [e for e in rows if e[2] == c]
        for tick in range(max(a, places[0][0]), min(b, a + 400) + 1, 2):
            last = [e for e in places if e[0] <= tick][-1]
            if last[2] != 125 or last[7] != who or tick < last[1] and any(e[7] != who for e in places):      # (not there yet)
                continue
            points = body.pose(start + (tick - a) * speed if early else (tick - start) * speed) * value(of(128), tick, (1, 1, 1))
            z = (points @ turned(value(of(129), tick, (0, 0, 0)), early) @ turned(value(of(136), tick, (0, 0, 0)), early))[:, 2]
            z = z + value(places, tick, (0, 0, 0), True)[2] + (0. if early else AHEAD.get(last[8], 0.) * BODY)
            if -300 < z.min() < 130 and (HOME if early else FROM[who]) <= z.max() < 1100:
                far = max(far, z.max())
        if far and (early or key not in ASIDE):
            yield key, o, (HOME if far < 700 else float(round(far))) * (1. if who else -1.)


def mark(sec, first=0):
    """the early measure of a section's models at the target, written into their rows"""
    far = {(key, o[0]): number for key, o, number in reaches(sec, 1, first, True)}
    for key in sec.keys:
        for o in key['objs']:
            number = far.get((key['name'], o[0]))
            if number:
                for e in o[11]:
                    if e[2] == 125 and e[7] == 1 and e[5] & SCRIPT:
                        e[13] = number


def rings(sec, first):
    """(key, object, half its width inside) of the closed rings: on all sides of the axis of the body they are put at, and nothing of them nearer to it than
    six tenths of their middle, at every tick (Bind's)"""
    for key, o in objects(sec, first):
        a, b, speed, start, rows = o[2], o[3], o[8] if o[8] > 0 else 1, o[9], o[11]
        places, sizes = [e for e in rows if e[2] in (124, 125, 126, 141)], [e for e in rows if e[2] == 128]
        if not sizes or not places or any(e[2] != 125 for e in places) or len({e[7] for e in places}) != 1:
            continue
        body, inside = Body(sec.models[o[1]], sec.lowpart[o[1]]), []
        for tick in range(a, min(b, a + 400) + 1, 4):
            points = body.pose((tick - start) * speed) * value(sizes, tick, (1, 1, 1))
            r = np.hypot(points[:, 0], points[:, 2])
            sides = np.floor((np.arctan2(points[:, 2], points[:, 0]) + np.pi) / (np.pi / 8)).astype(int) & 15
            if r.min() < .6 * np.median(r) or len(set(sides)) < 16:
                break
            inside.append(r.min())
        else:
            yield key, o, float(round(np.median(inside)))


def in_hand(rows, out_of_picture):
    """The rows of a mask's club: in the hand (point 12), with the size of its file, until the user is out of the picture; from there on Ivy Cudgel's own place and
    size. The pack has it on the ground before the user at first: Scarlet's rows for these masks name only the club's light"""
    rows = [list(e) for e in rows]
    at_first, later = [e for e in rows if e[2] == 125]
    turns, sizes = [e for e in rows if e[2] == 129][:2], [e for e in rows if e[2] == 128]
    there, big = list(at_first), list(sizes[1])
    there[:2] = big[:2] = [out_of_picture] * 2
    there[7], there[9:12] = 1, [0., 74., 205.]
    big[4] = 0
    later[:2], later[4] = [134, 145], 1
    at_first[5], at_first[7], at_first[8], at_first[9:] = 0xC0, 0, 12, [0., GRIP, 0., 1., 0.]
    sizes[0][9:12], sizes[1][9:12] = [sizes[0][9] / sizes[1][9]] * 3, [1.] * 3
    return sorted([e for e in rows if e not in turns] + [there, big], key=lambda e: e[0])


def put(source, target):
    """a copy of a finished pack with all of it"""
    import older
    size = os.path.getsize(source)
    with open(source, 'rb') as f:
        head = f.read(64)
        at, length = struct.unpack_from('>II', head, 0x2C)
        start, count = struct.unpack_from('>II', head, 0x18)
        f.seek(start)
        effects = f.read(count)
    data = bytearray(section.load_section(source))
    sec = section.Sec(bytes(data))
    changes = []
    for who in (1, 0):
        for _, o, far in reaches(sec, who, 19):
            changes += [(o[7] + 32 * k + 28, far) for k, e in enumerate(o[11]) if e[2] == 125 and e[5] & SCRIPT and e[7] == who]
    for _, o, inside in rings(sec, 19):
        changes += [(o[7] + 32 * k + 24, inside) for k, e in enumerate(o[11]) if e[2] == 128]
    for place, number in changes:
        struct.pack_into('>f', data, place, number)
    clubs = [(o, MASKS[key['name']]) for key in sec.keys if key['name'] in MASKS for o in key['objs']]
    for o, tick in clubs:
        rows = in_hand(o[11], tick)
        assert len(rows) == len(o[11])
        data[o[7]:o[7] + 32 * len(rows)] = b''.join(section.EVENT.pack(*e) for e in rows)
    lights, found = [], effects.find(LIGHT)
    while found >= 0:
        lights.append((start + found + 12, struct.pack('>f', GRIP)))
        found = effects.find(LIGHT, found + 1)
    assert len(clubs) == len(lights) == len(MASKS), 'the clubs of %d masks and %d places of their light in this pack' % (len(clubs), len(lights))
    data = older.use(bytes(data))
    section.put(source, data, Path(target), at if at + length == size else -(-size // 64) * 64, lights)
    print('%d numbers for models that reach or lie round a body, %d clubs in the hand' % (len(changes), len(clubs)), flush=True)
