"""Sets of a scene in which nobody stands, seen by the script's own camera: they are hung before our lens at the places they have
before that camera, so the picture is the script's wherever ours stands."""
import math

from entries import ease
from maxscript import GIANT, plays, rows, size
from maxstage import BODY, TARGET, USER, Stage, own
from script import floats, ints

SCENE = {'eg757_0815_fire_bg': 204}             # the last tick of that shot: the ball's flight in G-Max Fireball
FRONT = 5
LENS = 8                                        # the kind of a track that counts from the lens


def shots(key, target):
    """the commands of the script's camera: back to the battle's view, a place in the world, a place beside somebody"""
    for r in rows(key):
        if r.idx not in (47, 50, 53) or not plays(r, key) or size(r) not in (0, target):
            continue
        if r.idx == 53:
            yield r.start, r.end, None
        elif r.idx == 47:
            code, relative = ints(r, 7, 2)
            yield r.start, r.end, dict(eye=floats(r, 0, 3), aim=floats(r, 3, 3), ease=code, relative=relative, who=None, share=1.)
        else:
            who, percent = ints(r, 0, 1)[0], ints(r, 9, 1)[0]
            yield r.start, r.end, dict(eye=floats(r, 2, 3), aim=floats(r, 5, 3), ease=ints(r, 14, 1)[0], who=who,
                                       share=percent / 100. if percent > 1 else percent or 1.)


def camera(key, target, tick, stage):
    """(eye, aim) of the script's camera in its world"""
    eye, aim = [0., 300., 0.], [0., 300., 1.]
    started = [s for s in shots(key, target) if s[0] <= tick]
    ends = [i for i, s in enumerate(started) if s[2] is None]
    for first, last, shot in started[ends[-1] + 1 if ends else 0:]:
        k = 1. if tick >= last or last <= first else ease(shot['ease'], (tick - first) / (last - first))
        who = shot['who']
        if who is None:
            goal = shot['eye'], shot['aim']
            if shot['relative']:
                goal = [[a + b for a, b in zip(now, step)] for now, step in zip((eye, aim), goal)]
        else:
            here, front = [0, 0, 0], [0, 0, 0]
            if who in (USER, TARGET):
                here, front = stage.at(who, tick), own(who, BODY[GIANT if who == USER else target][FRONT])
            goal = [[a + b + c for a, b, c in zip(here, front, own(who, v))] for v in (shot['eye'], shot['aim'])]
        k *= shot['share']
        eye, aim = ([a + (b - a) * k for a, b in zip(now, to)] for now, to in zip((eye, aim), goal))
    return eye, aim


def value(rows_, tick, at):
    """three numbers of a line of rows at a tick"""
    now = None
    for r in rows_:
        if r[0] > tick and now is not None:
            break
        goal = r[at:at + 3]
        k = 1. if tick >= r[1] or r[1] <= r[0] or now is None else (tick - r[0]) / (r[1] - r[0])
        now = [a + (b - a) * k for a, b in zip(now or goal, goal)]
    return now


def hang(key, target, places):
    """the places of a set, before the lens when it belongs to such a scene"""
    if places['name'] not in SCENE:
        return places
    stage = Stage(key, target)
    start, end = places['start'], SCENE[places['name']]
    tracks, turns = [], []
    ticks = [start] + list(range(start + 6, end, 6)) + [end]
    for before, tick in zip(ticks[:1] + ticks, ticks):
        eye, aim = camera(key, target, tick, stage)
        ahead = [a - b for a, b in zip(aim, eye)]
        n = math.sqrt(sum(v * v for v in ahead))
        ahead = [v / n for v in ahead]
        right = [-ahead[2], 0., ahead[0]]
        n = math.hypot(right[0], right[2])
        right = [v / n for v in right]
        up = [right[1] * ahead[2] - right[2] * ahead[1], right[2] * ahead[0] - right[0] * ahead[2], right[0] * ahead[1] - right[1] * ahead[0]]
        way = [a - b for a, b in zip(value(places['tracks'], tick, 6), eye)]
        offset = [round(sum(a * b for a, b in zip(way, axis)), 3) for axis in (right, up, ahead)]
        turn = value(places['turns'], tick, 2)
        yaw = math.degrees(math.atan2(-ahead[0], -ahead[2]))
        tracks.append((before, tick, LENS, 0, 0, 0, *offset, -1, 0, 1 if tracks else 0, 0, 0, 0))
        turns.append((before, tick, turn[0], round(turn[1] - yaw, 3), turn[2], 0))
    return dict(places, tracks=tracks, turns=turns, end=end + 1)        # (the next shot does not have it any more)
