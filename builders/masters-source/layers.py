"""Two layers that lie close together at rest and come out through each other in motion: the inner one is drawn in."""
import re

import numpy as np

from joints import is_cloth
from sides import same_places
from surface import Surface

ROOM = .35                                          # between a skirt and a coat, a mantle and an arm or the hair
BELLY = .5                                          # between a closed mantle and the trunk
FLAT = [1, 0, 1]                                    # a way without its height
MANTLE = re.compile('mant|cloak|cape|robe', re.I)


def apart(p):
    """A long skirt under a coat that hangs on another joint of the body (one on the hips, the other on the spine) moves apart from it,
    and comes out through the coat's hem. What is covered at rest is drawn in until there is room between the two, what is not covered any
    more below that hem less and less. (A short skirt lies on the legs.)"""
    cloth, holder = np.array([is_cloth(name) for name in p.names]), np.full(len(p.names), -1)
    for j in np.flatnonzero(cloth):                 # (each joint comes after the one it hangs on)
        up = p.parents[j]
        holder[j] = holder[up] if up >= 0 and cloth[up] else up
    part = cloth[p.joints] * p.weights
    hung, whose = part.sum(1) > .5, holder[p.joints[np.arange(len(p.points)), part.argmax(1)]]
    faces = p.indices.reshape(-1, 3)
    faces = faces[hung[faces].all(1)]
    if not len(faces) or len(set(whose[hung])) < 2:
        return
    axis, points = p.places[p.names.index('Hips')] * FLAT, p.points.copy()
    way = points * FLAT - axis
    far = np.linalg.norm(way, axis=1)
    way /= np.maximum(far, 1e-6)[:, None]
    mine = np.flatnonzero(hung & (far > .3))
    need = too_close(p, faces, whose, way, mine)
    tight = need > .1
    if tight.sum() < 12 or points[hung & np.isin(whose, whose[tight]), 1].min() > p.places[p.names.index('LLeg')][1]:
        return
    drawn, close = np.zeros(len(points)), np.flatnonzero(need > 0)
    for k in mine:                                  # (the other side of the cloth goes with it)
        same = close[whose[close] == whose[k]]
        if len(same):
            drawn[k] = (need[same] * np.clip(1 - (np.linalg.norm(points[same] - points[k], axis=1) - .4) / 1.2, 0, 1)).max()
    p.points -= way * np.minimum(drawn, .5 * far)[:, None]


def too_close(p, faces, whose, way, mine):
    """how much room is missing between each of these points and a cloth on another joint straight outside of it"""
    legs = [j for j, name in enumerate(p.names) if re.match('[LR](Thigh|Leg|Foot|Toe)$', name)]
    cloth, by, height, need = Surface(p.points, faces), whose[faces[:, 0]], p.points[faces][:, :, 1], np.zeros(len(p.points))
    low, high, on_legs = height.min(1), height.max(1), np.isin(by, legs)
    for k in mine:
        if whose[k] in legs:
            continue
        near = (low <= p.points[k, 1]) & (high >= p.points[k, 1]) & (by != whose[k]) & ~on_legs
        gaps = cloth.meets(p.points[k], way[k], near, .01, .005, 1.5) if near.any() else ()
        if len(gaps):
            need[k] = max(0, ROOM - gaps.min())
    return need


def on_breast(p):
    """the joints of a mantle that hangs on the breast, the neck or the shoulders"""
    own = np.zeros(len(p.names), bool)
    for j, name in enumerate(p.names):
        up = p.parents[j]
        while up >= 0 and MANTLE.search(p.names[up]):
            up = p.parents[up]
        own[j] = bool(MANTLE.search(name)) and up >= 0 and bool(re.match('Spine[12]|Neck|Chest|[LR]Shoulder', p.names[up]))
    return own


def share_of(p, pattern):
    """how much of each point hangs on the joints of this name"""
    return (np.array([bool(re.match(pattern, name)) for name in p.names])[p.joints] * p.weights).sum(1)


def covered(p):
    """A mantle that hangs on the breast and is closed around the legs lies close on the shoulders, and its collar on the hair that is
    tucked into it: both come out through it in spots, in some files even at rest. What it covers is drawn in until there is room."""
    own, points, faces = on_breast(p), p.points.copy(), p.indices.reshape(-1, 3)
    if not own.any():
        return
    part, (hips, knee, head, shoulder) = (own[p.joints] * p.weights).sum(1), (p.places[p.names.index(name)]
                                                                               for name in ('Hips', 'LLeg', 'Head', 'LShoulder'))
    low = points[(part > .5) & (points[:, 1] < knee[1])] - hips
    turn = np.degrees(np.arctan2(low[:, 0], low[:, 2]))
    if not all(q.any() for q in (abs(turn) < 35, abs(turn) > 145, (turn > 60) & (turn < 120), (turn < -60) & (turn > -120))):
        return                                      # (it is open on a side)
    arms, at = share_of(p, '[LR](Shoulder|Arm)$'), same_places(points)[1]
    cloth = np.isin(at, at[part > .2])              # (the ring between the collar and the rest goes with the breast alone)
    cloth |= np.isin(at, at[faces[cloth[faces].any(1)]])
    shell = faces[(arms[faces] < .1).all(1) & cloth[faces].any(1)]
    hair = np.zeros(len(points), bool)
    for m in p.materials:
        if re.search('hair', m.name, re.I):
            hair[p.triangles(m)] = True
    hair &= points[:, 1] < head[1]
    below = np.clip(shoulder[1] - .3 - points[:, 1], 0, 1)      # (what is sewn to the mantle above is its own)
    trunk = (share_of(p, '(Hips|Spine[012]|Chest)$') > .6) & (part < .05) & ~hair & (arms <= .3) & (below > 0)
    under = np.flatnonzero(((arms > .3) | hair | trunk) & (part < .3) & (points[:, 1] > knee[1]))
    step = steps_in(p, Surface(points, shell), p.normals[shell].mean(1), under, np.where(trunk, BELLY * below, ROOM), trunk, hips)
    for group in (arms > .3, hair, trunk):
        moved = np.flatnonzero(step.any(1) & group)
        for k in np.flatnonzero(group) if len(moved) else ():       # (what is beside it goes with it)
            fade = np.clip(1 - (np.linalg.norm(points[moved] - points[k], axis=1) - .1) / .9, 0, 1)
            m = fade.argmax()
            p.points[k] = points[k] + (step[k] if step[k].any() else step[moved[m]] * fade[m])


def steps_in(p, shell, normals, under, room, trunk, hips):
    """for each of the points `under`: the step that brings it so far under the mantle that there is room"""
    looks, step = shell.looks * np.where((shell.looks * normals).sum(1) < 0, -1, 1)[:, None], np.zeros_like(p.points)
    for k in under:
        out = ((p.points[k] - shell.corners[0]) * looks).sum(1)
        near = (out > -room[k]) & (out < .15) & (shell.size > 1e-6) & (p.normals[k] @ looks.T > .3)
        if trunk[k]:
            near &= looks @ ((p.points[k] - hips) * FLAT) > 0
        near = np.flatnonzero(near)
        inside = near[inside_of(shell, near, p.points[k] - out[near, None] * looks[near], looks[near])]
        if len(inside):
            top = inside[out[inside].argmax()]
            step[k] = -looks[top] * (room[k] + out[top])
    return step


def inside_of(shell, rows, places, looks):
    """which of the places, one for each of these triangles and in its plane, lie in it or hardly outside"""
    a, b, c = (corner[rows] for corner in shell.corners)
    margins = [(np.cross(v - u, places - u) * looks).sum(1) * np.sign((np.cross(v - u, w - u) * looks).sum(1))
               / np.maximum(np.linalg.norm(v - u, axis=1), 1e-6) for u, v, w in ((a, b, c), (b, c, a), (c, a, b))]
    return np.min(margins, 0) > -.03
