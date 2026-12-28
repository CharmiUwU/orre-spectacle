"""Skirts and coats that hang over the legs, made ready to be laid over them.

gowns.json says who wears such a cloth, and how deep the hips may go in it: in hundredths of the height they have at rest, 180 = as deep
as the motion wants. It is our own measurement, the first height with which no leg is seen through the cloth in any motion of a battle.
The game lays all strips of the cloth over the legs at once; here the model is prepared for it."""
import json
from pathlib import Path
import re

import numpy as np

from joints import BODY, LEGS, cloth_share, is_cloth
from surface import Surface

DEPTH = {name: int(depth) for depth, names in json.loads((Path(__file__).parent / 'gowns.json').read_text()).items() for name in names}
SLIM = .45                                          # what is left of the thickness of a leg under a long gown


def seat(p):
    """The joints of skirts and coats stand where the motions of the game they come from want them: inside the body, some swung forward or
    all leaning to one side, because those motions turn them a little only. A knee that lifts a strip turns it a lot, and about such a
    place it swings away from the ones beside it. So each joint is put onto the cloth it moves, at its own height; at rest nothing changes
    by that. And what hangs further down hangs on the strips alone: some coats are fixed to the hips by a third as far down as the shins."""
    parents, cloth = p.parents, [is_cloth(name) and bool(LEGS.search(body_above(p, up))) for name, up in zip(p.names, p.parents)]
    from_hips(p, np.array(cloth))
    share, was = p.shares(), p.places.copy()
    for j in np.flatnonzero(cloth):
        up, own = parents[j], share[:, j]
        above = share[:, up] if up >= 0 and cloth[up] else np.zeros(len(own))
        if own.sum() <= 1 and above.sum() <= 1:
            continue
        held, y = own + above, was[j, 1]
        height = p.points[held > .1, 1]
        if above.sum() <= 1:
            y = min(y, beginning(p, own, share[:, cloth]))
        y = min(max(y, height.min()), height.max())
        near = held * np.exp(-((p.points[:, 1] - y) / .7) ** 2)
        if near.sum() > .5:
            x, z = (near @ p.points[:, [k]] / near.sum() for k in (0, 2))
            p.places[j] = [*x, y, *z]
    pass_down(p, share, cloth)


def body_above(p, j):
    """the name of the first joint of the body from here up"""
    while j >= 0 and not BODY.match(p.names[j]):
        j = p.parents[j]
    return p.names[j] if j >= 0 else ''


def from_hips(p, cloth):
    """what hangs on the trunk as well as on a strip goes over to the strip, all of it from one and a half units below the strip's top"""
    top = np.arange(len(p.names))
    for j in np.flatnonzero(cloth):
        while p.parents[top[j]] >= 0 and cloth[p.parents[top[j]]]:
            top[j] = p.parents[top[j]]
    strips = cloth[p.joints] * p.weights
    trunk = np.array([bool(re.fullmatch('Hips|Waist|Spine.', name)) for name in p.names])[p.joints] * p.weights
    held, fixed = strips.sum(1), trunk.sum(1)
    drop = (strips * p.places[top, 1][p.joints]).sum(1) / np.maximum(held, 1e-6) - p.points[:, 1]
    moved = np.clip((drop - .3) / 1.2, 0, 1) * fixed * (held > .2)
    p.weights = p.weights - trunk * (moved / np.maximum(fixed, 1e-6))[:, None] + strips * (moved / np.maximum(held, 1e-6))[:, None]


def beginning(p, own, strips):
    """how high the first joint of a strip may stand: a little above the height where all strips together come to hold half of the cloth, or
    where nine tenths of its points are lower"""
    mine = own > .1
    height, hold = p.points[mine, 1], strips[mine].sum(1)
    start = float(np.quantile(height, .9))
    for h in np.arange(height.max(), start, -.05):
        if (np.exp(-((height - h) / .25) ** 2) * (hold - .5)).sum() >= 0:
            return h + .3
    return start + .3


def pass_down(p, share, cloth):
    """The layers inside hang on the same piece of a strip as the outer one at their height: what lies below the end of a piece goes with
    the next one."""
    after = np.full(len(p.names), -1)
    for j, kids in enumerate(p.children()):
        for k in sorted(kids, key=lambda k: -share[:, k].sum()) if cloth[j] else ():
            if cloth[k] and share[:, k].sum() > 1:
                after[j] = k
                break
    joints, weights = p.joints, p.weights
    for _ in range(4):
        for k in range(4):
            to = after[joints[:, k]]
            low = np.clip((p.places[to][:, 1] - .2 - p.points[:, 1]) / .6, 0, 1) * (to >= 0) * (weights[:, k] > 0)
            for v in np.flatnonzero(low > .01):
                there = np.flatnonzero((joints[v] == to[v]) & (weights[v] > 0))
                free = np.flatnonzero(weights[v] <= 0)
                part = weights[v, k] * low[v]
                if len(there):
                    weights[v, there[0]] += part
                    weights[v, k] -= part
                elif low[v] > .99:
                    joints[v, k] = to[v]
                elif len(free):
                    joints[v, free[0]], weights[v, free[0]] = to[v], part
                    weights[v, k] -= part
                elif low[v] > .5:
                    joints[v, k] = to[v]


class Leg:
    """one leg under a cloth: its joints and places, the points that belong to it alone, and how far down the cloth hides it all around"""

    def __init__(self, p, side, hung):
        self.joints = [p.names.index(side + part) for part in ('Thigh', 'Leg', 'Foot')]
        self.hip, self.knee, self.foot = p.places[self.joints]
        self.shin = self.knee[1] - self.foot[1]
        own, faces = np.isin(p.main(), self.joints[:2]) & ~hung, p.indices.reshape(-1, 3)
        self.points = np.unique(faces[own[faces].all(1)])
        way = p.points[hung] - self.knee
        near = np.hypot(way[:, 0], way[:, 2]) < 6
        eighth = (np.arctan2(way[near, 0], way[near, 2]) / (2 * np.pi) * 8 + 8.5).astype(int) % 8
        self.hem = max(p.points[hung][near][eighth == k, 1].min(initial=99) for k in range(8))
        self.cut = len(self.points) > 0 and p.points[self.points, 1].max() <= self.knee[1] + .45 * (self.hip[1] - self.knee[1])

    def middle(self, y):
        """the leg's own line at these heights"""
        up = y > self.knee[1]
        t = (y - self.knee[1]) / np.where(up, self.hip[1] - self.knee[1], self.shin)
        return self.knee + np.where(up, t, 0)[:, None] * (self.hip - self.knee) + np.where(up, 0, t)[:, None] * (self.knee - self.foot)


def stumps(p):
    """Under many long gowns there are no whole legs: they begin near the knee with an open rim that nothing shows at rest. A knee bent far
    would bring that end out through the cloth. As far as the cloth hides such a leg it is drawn together upwards, to a point below the
    knee; what was above goes into that point."""
    hung = cloth_share(p) > .5
    for side in 'LR':
        leg = Leg(p, side, hung)
        if not leg.cut or leg.shin <= 0:
            continue
        top = p.points[leg.points, 1].max()
        low = max(leg.hem + .3, leg.foot[1] + .45 * leg.shin)
        high = min(max(low + .35, leg.foot[1] + .8 * leg.shin), top)
        if low > top - .2:
            continue
        y = p.points[leg.points, 1]
        t = np.clip((y - low) / (high - low), 0, 1)
        wide, line = np.sqrt(np.maximum(0, 1 - t * t)), leg.middle(np.minimum(y, high))
        x, z = (line[:, k] + (p.points[leg.points, k] - line[:, k]) * wide for k in (0, 2))
        p.points[leg.points] = np.stack([x, np.minimum(y, high), z], 1)
        tip = leg.points[y > low]                   # (it is the shin's alone: nothing of the thigh's turn may draw it out again)
        p.joints[tip] = np.where(p.joints[tip] == leg.joints[0], leg.joints[1], p.joints[tip])


def slim(p):
    """What a long gown hides all around at rest, thighs, knees and the shins from a little above its hem on, is drawn slimmer under it: a
    bent knee between two strips of the cloth does not come out then. The cloth is laid over the legs as thick as they really are. A slit,
    an open coat, a short skirt: such a leg stays as it is. -> for each side the heights between which it grows slimmer, and what is left"""
    hung, faces, out = cloth_share(p) > .5, p.indices.reshape(-1, 3), {}
    over = faces[hung[faces].sum(1) > 1]
    if not len(over):
        return out
    cloth, height = Surface(p.points, over), p.points[over][:, :, 1]
    lowest, highest = height.min(1), height.max(1)

    def hidden(point, way):
        return len(cloth.meets(point, way, (lowest <= point[1]) & (highest >= point[1]), .02, -.03)) > 0
    for side in 'LR':
        leg = Leg(p, side, hung)
        if not len(leg.points) or leg.shin <= 0 or leg.cut:
            continue
        low = max(leg.hem + .8, leg.foot[1] + .35 * leg.shin)
        high = low + 2.2
        if low > leg.knee[1] + .5 * (leg.hip[1] - leg.knee[1]):
            continue
        y = p.points[leg.points, 1]
        line = leg.middle(y)
        off = (p.points[leg.points] - line) * [1, 0, 1]
        far = np.linalg.norm(off, axis=1)
        above = np.flatnonzero((y > low) & (y < leg.hip[1] - .5) & (far > .1))
        if len(above) < 8 or np.mean([hidden(p.points[leg.points[i]], off[i] / far[i]) for i in above]) < .97:
            continue
        t = np.clip((y - low) / (high - low), 0, 1)
        wide = 1 - (1 - SLIM) * t * t * (3 - 2 * t)
        p.points[leg.points] = np.stack([line[:, 0] + off[:, 0] * wide, y, line[:, 2] + off[:, 2] * wide], 1)
        out[side] = [round(float(low), 4), round(float(high), 4), SLIM]
    return out
