"""The camera of a double battle where Sword's scripts have other views for it (host/xd_move_doubles_cam.inc)."""
from bisect import bisect

import script
import scripts as source
from camera import ALL, BODY, HOME, SHIFT, Key

SIDE, OTHER_SIDE, SHIFTED, VIEW = 51, 48, 47, 50      # commands: a view from the middle of a side, the same in the other side's axes, ...
NEAR = 46                                             # share of the picture's height that a view of both closes in to
FOES = 1


def taken(name, first, last, front):
    """lens, eye and aim of the view, or the shift of the view before it, that a script has on these ticks"""
    for r in script.load(name).records:
        if (r.start, r.end) != (first, last):
            continue
        v = source.numbers(r)
        if r.idx == VIEW:
            return int(v[8]), (v[2], v[3], front * v[4]), tuple(v[5:8])
        if r.idx == SHIFTED:
            return int(v[6]), (-v[0], v[1], -v[2]), (-v[3], v[4], -v[5])
    raise ValueError('%s has no view on the ticks %d to %d' % (name, first, last))


def own(rows):
    """the keys of a move that has views of our own"""
    for first, last, who, point, ease, flags, *pose in rows:
        lens, eye, aim = pose if len(pose) == 3 else taken(*pose)
        yield Key(first, last, SHIFT if who == 2 else BODY, who % 2, point, ease, flags, ALL, lens, 100, tuple(eye), tuple(aim), '')


def played(camera, move, command):
    """the views of this command that the script of a move shows in a double battle, up to the end of the move"""
    return [(first, last, v) for first, last, c, v in camera.keys(camera.scripts.of(move), rule=2)
            if c == command and first < camera.moves[move]['frames']]


def views(camera, choices):
    """[(move, 2 in a double battle or 0 always, its keys, tick at which the view closes in on the target or -1, share)]"""
    out = []
    for move in choices['views']['script']:
        keys, _, near = camera.table_of(move, 2, plain=True)
        keys += [Key(first, last, BODY, int(v[0] == 1), 0, int(v[8]), HOME, ALL, int(v[7]), 100, (-v[1], v[2], -v[3]), (-v[4], v[5], -v[6]), '')
                 for first, last, v in played(camera, move, OTHER_SIDE)]
        out.append((move, 2, sorted(keys, key=lambda k: k.start), *near))
    out += [(move, 2, camera.table_of(move, 2, plain=True)[0], -1, NEAR) for move in choices['views']['whole']]
    out += [(int(move), 2, list(own(rows)), -1, NEAR) for move, rows in choices['own_views'].items() if move != 'why']
    return out


def sides(camera, choices):
    """[(move, tick, whose middle the view is of: 0 the user's side, 1 the target's, 2 everybody)]; our own stand together at the first one's place"""
    out = {(move, first, int(v[0])) for move in camera.moves if camera.moves[move]['sword'] and camera.scripts.of(move)
           for command in (SIDE, OTHER_SIDE) for first, _, v in played(camera, move, command)}
    out = sorted((move, tick, FOES if side == 2 and move in choices['goal']['views'] else side) for move, tick, side in out)
    more = [(int(move), *at) for move, at in choices['sides'].items() if move != 'why']
    k = bisect(out, more[0])
    return out[:k] + more + out[k:]
