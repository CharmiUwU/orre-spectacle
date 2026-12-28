"""What a trainer carries, put where the motions of the battle can hold it.

Some files keep a thing (a guitar, a coin, a bag) on no joint of the body: only the motions of the game they come from, which the files do
not have, bring it into a hand."""
import re

import numpy as np

from joints import BODY

LEFT = re.compile('(?:[LR]_?(?=[A-Z_]))?(?:Bag|Basket|Bucket|GuitarCase|Parasol|Rod|Club|Flute|Wand|Baton|PaperFan|Note|Book|Tablet|Rotom'
                  '|Phone|Case|Matoma|Cup|Cameras)')
HAND = re.compile('[LR]Hand$')


def arrange(p):
    """Beside a hand: it is put into it. At the origin, under or inside the trainer: left out. A stand stays where it is."""
    left, right = p.names.index('LHand'), p.names.index('RHand')
    for i, name in enumerate(p.names):              # (in battle the left hand holds, the right one throws)
        if p.parents[i] == right and LEFT.match(name):
            p.parents[i] = left
    for side in 'LR':                               # (a mitten has two rows of joints: they are its thumb and its fingers)
        if side + 'GloveB0' in p.names:
            p.names = [mitten(name, side) for name in p.names]
    gone = loose(p, (left, right)) | far(p)
    if gone.any():
        drop(p, gone)


def mitten(name, side):
    if re.match(side + r'Finger[A-E][0-2]$', name):
        return name + '_'
    return re.sub(r'^([LR])Glove([AB][0-2])$', r'\1Finger\2', name) if name.startswith(side) else name


def tops(p):
    """for each joint that hangs on nothing of the body the first one above it that is not above the body as well; -1: it is on the body"""
    count = len(p.names)
    above = [False] * count                         # (a joint of the body, or one that has such a joint below)
    for j in range(count):
        if BODY.match(p.names[j]):
            while j >= 0 and not above[j]:
                above[j], j = True, p.parents[j]
    out = np.arange(count)
    for j in range(count):
        k, body = j, False
        while k >= 0:
            body |= bool(BODY.match(p.names[k]))
            if not above[k]:
                out[j] = k
            k = p.parents[k]
        if body:
            out[j] = -1
    return out, above


def loose(p, hands):
    """things on no joint of the body -> the points that are left out"""
    main, (top, above) = p.main(), tops(p)
    gone = np.zeros(len(p.points), bool)
    for t in np.unique(top[main]):
        if t < 0 or above[t]:
            continue
        mine, points = top == t, top[main] == t
        near, hand = min((float(np.linalg.norm(p.places[mine] - p.places[h], axis=1).min()), h) for h in hands)
        if np.hypot(p.places[t][0], p.places[t][2]) < 1:
            gone |= points
        elif near < 3:
            ball = p.names[hand][0] + 'EffBall'
            shift = p.places[p.names.index(ball) if ball in p.names else hand] - p.places[t]
            p.places[mine] += shift
            p.points[points] += shift
            p.parents[t] = hand
    return gone


def far(p):
    """what hangs on a hand but lies far away from its own joint there: how it is held only those motions know"""
    main, gone = p.main(), np.zeros(len(p.points), bool)
    for j, up in enumerate(p.parents):
        if up >= 0 and HAND.match(p.names[up]):
            points = np.isin(main, p.below(j))
            if points.any() and np.linalg.norm(p.points[points] - p.places[j], axis=1).min() > 6:
                gone |= points
    return gone


def drop(p, gone):
    """the triangles of these points are taken out"""
    kept, first = [], 0
    for m in p.materials:
        triangles = p.triangles(m)
        triangles = triangles[~gone[triangles].any(1)]
        kept.append(triangles.ravel())
        m.first, m.count = first, triangles.size
        first += triangles.size
    p.indices = np.concatenate(kept)
