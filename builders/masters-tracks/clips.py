"""Which motion of the games gives which clip of mouths.bin.

      0 to 50   the dances and throws of the Z-Moves, from Ultra Sun, tick for tick; the last shout stays open as long as the pose stands
     51, 79     the Dynamax throw of the boy and of the girl, from Sword, tick for tick
     52 to 62   XD's own motions and the moments of a battle: command, throw, won and its loop, lost and its loop, a Pokemon called back, startled,
                a word of joy, a lighter blow, the entrance; the girl's own ones have 28 added
     63 to 70   the command as eight other trainers of Sword call it
     71 to 74   speaking, loops of two seconds: level, loud, glad, worried

XD's trainers move at 30 frames a second. In the throw the hand is fastest at tick 37, the ball is gone at 42, and at 51 the view from the
front begins; in the command the arm is out from the first tick. Mouths of Sword are drawn together to that. What Sword never does is made
by hand, after Battle Revolution."""
import numpy as np

from faces import LIDS
from strengths import curve, line, quiet, shape, soft
from tracks import ANY, GLAD, HALF, HELD, INTO, LIT, LOOP, ONCE, SHUT, STARTLED, Clips

CALM, COMMAND, THROW, WORRY = 'fa0011_face01_loop', 'ba0003_order01', 'ba0007_ballthrow01', 'fa0014_face04_loop'
JOY, JOY_LOOP, WON, ENTRANCE = 'ba0010_win01_start', 'ba0011_win01_loop', 'ba0020_win02_start', 'ba0004_advent01_start'
DYNAMAX = {'ba0120_g_ballthrow01_start': 51, 'ba0121_g_ballthrow01_loop': 30, 'ba0122_g_ballthrow01_end': 369}      # the ticks taken of each
SPEAKING = {71: 'fa0051_speak01_loop', 72: 'fa0052_speak02_loop', 73: 'fa0053_speak03_loop', 74: 'fa0054_speak04_loop'}
ADDED = {'p1': 0, 'p2': 28}                                 # Sword's boy and girl, and what is added to the numbers of their clips
HERO = [COMMAND, THROW, JOY, JOY_LOOP, WON, WORRY, *DYNAMAX]
RIVAL = 'tr0002_00_friend'
# clip: (trainer, the first and the last tick of the command there, the last tick here)
COMMANDS = {63: ('p1', 25, 106, 54), 64: ('tr0035_00_waiter', 14, 126, 56), 65: ('tr0005_00_EvilSister', 31, 62, 32),
            66: ('tr0018_00_dragon', 20, 104, 54), 67: ('tr0010_00_water', 15, 104, 55), 68: ('tr0030_00_studentM', 10, 106, 56),
            69: ('tr0160_01_master', 10, 114, 57), 70: ('tr0012_00_combat', 70, 104, 42)}
# what has to be measured: {trainer of Sword: clips}
MEASURED = {**{name: [COMMAND] for name, *_ in COMMANDS.values()}, **{name: HERO for name in ADDED}, RIVAL: [ENTRANCE]}

MOST = np.array([.85, .8, .7, .7, .6, .9, .3, .4])          # none of the other trainers' clips goes farther
# these two have mouths that grow shorter when they open
SMALL = {65: np.array([.45, 0, .7, .7, .3, .9, .3, .4]), 70: np.array([.65, 0, .7, .7, .4, .9, .3, .4])}
REST = shape()


class Sword:
    """a trainer of Sword: clip -> (its curve, how far the lids are apart)"""

    def __init__(self, measured):
        """measured: {clip: (face, what is seen of the mouth)}"""
        self.measured, self.rest = measured, measured[CALM][0][0]
        self.long = float(np.median([x for name, (face, seen) in measured.items() if name != CALM for x in line(face, self.rest, seen)]))

    def __call__(self, name):
        face, seen = self.measured[name]
        return curve(face, self.rest, seen, self.long), face[:, LIDS].mean(1)


def lids(apart):
    """the eyes from how far the lids are apart, 1 as at rest"""
    apart = np.asarray(apart, float)
    return np.where(apart < .3, SHUT, np.where(apart < .72, HALF, LIT))


def keys(ticks, *at):
    """(tick, shape) ... -> all ticks, eased in and out of every key"""
    t, v, x = np.array([tick for tick, _ in at], float), np.array([value for _, value in at], float), np.arange(ticks, dtype=float)
    i = np.clip(np.searchsorted(t, x, side='right') - 1, 0, len(t) - 2)
    u = np.clip((x - t[i]) / (t[i + 1] - t[i]), 0, 1)
    u = u * u * (3 - 2 * u)
    return v[i] + (v[i + 1] - v[i]) * u[:, None]


def eyes(ticks, *at):
    """open eyes; a number: a blink of six ticks from there; (first, end, eyes): those from there, half shut on the way to shut ones and back"""
    out = np.full(ticks, LIT)
    for first, end, what in [(a, a + 6, SHUT) if isinstance(a, int) else a for a in at]:
        out[first:end] = what
        if what in (SHUT, GLAD):
            out[first] = out[min(end, ticks) - 1] = HALF
    return out


def retimed(v, pairs, ticks):
    """pairs: (tick here, tick in the source), straight between them -> the curve, and the tick there for every tick here"""
    here, there = np.array(pairs, float).T
    t = np.interp(np.arange(ticks), here, there)
    return np.stack([np.interp(t, np.arange(len(v)), column) for column in np.asarray(v, float).T], 1), t


def at_ticks(lid, t):
    return lids(np.interp(t, np.arange(len(lid)), lid))


def alive(v, first, end, size, period):
    """a mouth that is held open is never quite still"""
    v, t = v.copy(), np.arange(end - first)
    w = np.clip(np.minimum(t, end - first - 1 - t) / 6, 0, 1)
    v[first:end, [0, 8]] *= (1 - size * w * (1 - np.cos(2 * np.pi * t / period)) / 2)[:, None]
    return v


def dances(clips, measured):
    """measured: (face, how far the picture of the eyes has slid, what is seen of the mouth) for each"""
    rest = np.array([-.01, -.04, -.03, -.01, -.03, -.01, 0, 0, 0, 0])       # these trainers' calm face against their joints at rest
    long = float(np.median([x for face, _, seen in measured for x in line(face, rest, seen)]))
    for number, (face, slid, seen) in enumerate(measured):
        clips.put(number, soft(quiet(curve(face, rest, seen, long))), np.array([LIT, HALF, SHUT])[np.round(slid / .25).astype(int)], HELD)


def hero(clips, who, add):
    """who: the boy or the girl of Sword"""
    parts = [[v[:ticks] for v in who(name)] for name, ticks in DYNAMAX.items()]
    clips.put(79 if add else 51, soft(quiet(np.concatenate([v for v, _ in parts]))), lids(np.concatenate([lid for _, lid in parts])), HELD)

    call, laugh, shock = who(COMMAND)[0][60], who(JOY_LOOP)[0][40], who(WORRY)[0][5]
    smile = shape(open=.03, wide=.08, smile=.66) if add else shape(wide=.22, smile=.5)
    # the command in two beats, as other trainers of Sword call it, in the shape and the size of the hero's own
    beat = np.interp(np.arange(60), [0, 2, 5, 11, 15, 18, 22, 25, 43, 47, 51, 53, 59], [.12, .4, .82, .8, .42, .36, .85, 1.03, 1, .8, .2, 0, 0])
    clips.put(52 + add, soft(beat[:, None] * call[None]), eyes(60), ONCE)
    # the throw: the shout with the arm, then from the front the Pokemon's name in three syllables, the last one the longest
    shout, lid = who(THROW)
    v, t = retimed(shout, [(0, 20), (9, 40), (14, 46), (24, 58), (35, 76), (46, 100), (53, 108), (54, 112)], 122)
    round_, low = shape(open=.46, narrow=.5), shape(open=.10, narrow=.10)
    name = keys(122, (0, REST), (53, v[53]), (59, .66 * call), (62, .62 * call), (67, low), (72, round_), (74, round_), (79, 1.4 * low),
                (85, call), (93, .97 * call), (100, .7 * smile + .3 * low), (108, smile), (112, .8 * smile), (121, REST))
    v[54:] = name[54:]
    e = at_ticks(lid, t)
    e[54:] = eyes(68, (47, 52, SHUT), (61, 68, ANY))
    clips.put(53 + add, soft(v), e, ONCE)
    # won: the laugh opens early, the eyes shut for joy, then a shut smile that stays: a slow breath, and once in five seconds a smaller laugh
    v, _ = retimed(who(WON)[0], [(0, 4), (3, 9), (8, 17), (16, 28), (58, 78), (64, 84), (97, 112)], 98)
    v[62:] = keys(36, (0, v[62]), (12, smile), (35, smile))
    clips.put(54 + add, alive(soft(v), 14, 60, .14, 21), eyes(98, (4, 72, GLAD)), INTO)
    v = keys(288, (0, smile), (30, .78 * smile), (62, smile), (96, .8 * smile), (128, smile), (142, smile), (152, .72 * laugh),
             (184, .68 * laugh), (194, 1.1 * smile), (232, .8 * smile), (262, smile), (287, smile))
    clips.put(55 + add, alive(v, 150, 188, .16, 19), eyes(288, 66, (146, 200, GLAD), 248), LOOP)
    # startled, open within five ticks, then troubled for a while
    worried = shape(narrow=.25, frown=.68, pressed=.22)
    v = keys(126, (0, REST), (6, .9 * shock), (17, .84 * shock), (30, .3 * shock), (38, worried), (92, .8 * worried), (125, REST))
    clips.put(59 + add, v, eyes(126, (1, 27, STARTLED), 28, (104, 126, ANY)), ONCE, np.array([.9, 1, 1, 1, .85, 1, 1, 1]))
    # a word of joy: a small beat, a sharper one, a shut smile
    v = keys(92, (0, REST), (6, .34 * laugh), (10, .2 * laugh), (17, .76 * laugh), (26, .7 * laugh), (36, 1.1 * smile), (66, smile), (91, REST))
    clips.put(60 + add, v, eyes(92, (32, 56, GLAD), (74, 92, ANY)), ONCE)


def by_hand(clips):
    """what the heroes of Sword never do: after its other trainers and those of Battle Revolution"""
    # lost: a gasp, then the lips pressed and turned down, the eyes shut for half a second; its loop is a slow breath
    gasp = shape(open=.59, narrow=.24, frown=.5, raised=.27, brows=.3)
    bite, breath = shape(narrow=.24, frown=.76, pressed=.33), shape(open=.06, narrow=.14, frown=.6, raised=.04)
    v = keys(112, (0, REST), (3, REST), (12, gasp), (24, .85 * gasp), (34, shape(narrow=.2, frown=.6, pressed=.15)), (46, bite), (111, bite))
    clips.put(56, v, eyes(112, (30, 72, SHUT)), INTO)
    v = keys(176, (0, bite), (24, bite), (56, breath), (88, bite), (112, bite), (144, breath), (175, bite))
    clips.put(57, v, eyes(176, (36, 46, SHUT), (100, 136, HALF), (136, 142, SHUT)), LOOP)
    # a Pokemon is called back: both games keep the mouth shut there, here two soft beats and a small smile
    v = keys(68, (0, REST), (3, REST), (9, shape(open=.35)), (14, shape(open=.12, narrow=.24)), (21, shape(open=.41, wide=.1)),
             (29, shape(open=.36, wide=.1)), (38, shape(wide=.12, smile=.32)), (52, shape(wide=.12, smile=.3)), (67, REST))
    clips.put(58, v, eyes(68, 34, (54, 68, ANY)), ONCE)
    # a lighter blow: teeth for a moment and a wince, then the mouth turned down
    v = keys(78, (0, REST), (5, shape(open=.27, wide=.14, frown=.5, raised=.23)), (15, shape(open=.22, wide=.12, frown=.55, raised=.18)),
             (24, shape(narrow=.2, frown=.58, pressed=.3)), (54, shape(narrow=.16, frown=.48, pressed=.18)), (77, REST))
    clips.put(61, v, eyes(78, (3, 14, SHUT), (58, 78, ANY)), ONCE)


def entrance(clips, rival):
    """the first word of Sword's rival, who smiles at rest already; that smile is added to the measured one"""
    v, lid = rival(ENTRANCE)
    v[:, [1, 3]] += np.clip(v[:, 8:9] / .15, 0, 1) * [.2, .5]
    v, t = retimed(v, [(0, 8), (72, 80), (86, 90)], 88)
    v[74:] *= np.linspace(1, 0, 14)[:, None]
    v[:12] *= np.clip(np.arange(12) / 12, 0, 1)[:, None]
    e = at_ticks(lid, t)
    e[78:] = ANY
    clips.put(62, soft(quiet(v), 2), e, ONCE)


def commands(clips, trainers):
    for number, (name, first, last, end) in COMMANDS.items():
        v, lid = trainers[name](COMMAND)
        v, t = retimed(v, [(0, first - 1), (1, first), (end, last), (59, last + 59 - end)], 60)
        v = quiet(v) * np.clip(np.minimum(np.arange(60) / 5, (end + 2 - np.arange(60)) / 6), 0, 1)[:, None]
        e = at_ticks(lid, t)
        if (e == SHUT).sum() >= 10:                         # (eyes that stay shut there only blink here)
            e = eyes(60, 50)
        e[:3] = e[-4:] = LIT
        clips.put(number, soft(v, 5), e, ONCE, SMALL.get(number, MOST))


def speaking(clips, trainers):
    """the middle one of all of Sword's trainers, who share the times and differ in size"""
    for number, name in SPEAKING.items():
        v = np.median(np.array([curve(faces[name], faces[CALM][0], down=1. if number == 74 else .55) for faces in trainers]), 0)
        v = np.concatenate([v[-4:], v, v[:4]])              # (a loop: smoothed over its end)
        clips.put(number, soft(quiet(v), 2)[4:-4], ANY, LOOP, MOST)


def made(dance_faces, sword, speakers):
    """dance_faces: see dances(); sword: {trainer: {clip: (face, what is seen of the mouth)}}, the calm face among them;
    speakers: [{clip: face}] -> Clips"""
    clips, trainers = Clips(), {name: Sword(measured) for name, measured in sword.items()}
    dances(clips, dance_faces)
    for name, add in ADDED.items():
        hero(clips, trainers[name], add)
    by_hand(clips)
    entrance(clips, trainers[RIVAL])
    commands(clips, trainers)
    speaking(clips, speakers)
    return clips
