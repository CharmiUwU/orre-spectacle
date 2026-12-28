"""Which triangles are shown from one side only.

The files show nearly every material from both sides. Where two faces lie back to back, or a skirt has a layer of its own for the inside,
the two would come through each other."""
from itertools import combinations

import numpy as np

from joints import cloth_share
from surface import FLIP, Surface

TURNED = [(1, 0, 2), (0, 2, 1), (2, 1, 0)]          # the orders of three corners that turn a triangle round


def same_places(points, near=.01):
    """One place for all points closer together than `near`: a cape and its lining are not laid quite exactly.
    -> the places, and the number of its place for each point"""
    places, at = np.unique(np.round(points, 3), axis=0, return_inverse=True)
    root, cells = list(range(len(places))), {}

    def find(i):
        while root[i] != i:
            root[i] = root[root[i]]
            i = root[i]
        return i
    keys, spots = np.floor(places / near).astype(int).tolist(), places.tolist()
    for i, key in enumerate(keys):
        cells.setdefault(tuple(key), []).append(i)
    around = [(a, b, c) for a in (-1, 0, 1) for b in (-1, 0, 1) for c in (-1, 0, 1)]
    for i, (x, y, z) in enumerate(keys):
        for a, b, c in around:
            for j in cells.get((x + a, y + b, z + c), ()):
                if j > i and sum((u - v) ** 2 for u, v in zip(spots[i], spots[j])) < near * near:
                    root[find(j)] = find(i)
    return places, np.array([find(i) for i in range(len(places))])[at.reshape(-1)]


def twins(points, triangles):
    """the triangles that have another in the same place, turned the other way"""
    places, at = same_places(points)
    corners = at[triangles]
    order = np.argsort(corners, axis=1, kind='stable')
    keys = np.take_along_axis(corners, order, 1)
    turned = (order[:, None] == TURNED).all(2).any(1)
    whole = (keys[:, 0] != keys[:, 1]) & (keys[:, 1] != keys[:, 2])
    group = np.unique(keys, axis=0, return_inverse=True)[1].reshape(-1)
    found = whole.copy()
    for way in (turned, ~turned):
        found &= np.bincount(group[whole & way], minlength=group.max() + 1)[group] > 0

    # the same four corners cut along the other diagonal on the other side: two and two triangles that make one square each way round
    edges, squares = {}, {}
    for i in np.flatnonzero(whole & ~found):
        for a, b in combinations(sorted(corners[i]), 2):
            edges.setdefault((a, b), []).append(i)
    looks = np.cross(places[corners[:, 1]] - places[corners[:, 0]], places[corners[:, 2]] - places[corners[:, 0]])
    for beside in edges.values():
        for i, j in combinations(beside, 2):
            four = frozenset(corners[i]) | frozenset(corners[j])
            if len(four) == 4 and looks[i] @ looks[j] > 0:
                squares.setdefault(four, []).append((i, j))
    for same in squares.values():
        for i, j in same:
            if any((looks[i] + looks[j]) @ (looks[k] + looks[m]) < 0 for k, m in same):
                found[[i, j]] = True
    return found


def linings(p, triangles):
    """Skirts and coats with a side of their own for the inside, a little under the outer one, and the dark sheets that close some inside:
    where the cloth bends the layers do not bend quite alike, and the inside comes out in spots. Such a side is shown from its own side
    only. Cloth of one layer is shown from both sides as ever."""
    cloth, faces, found = cloth_share(p), Surface(p.points * FLIP, triangles), np.zeros(len(triangles), bool)
    looks, middle, reach = faces.looks, faces.middle, faces.reach()
    right = (faces.size > 1e-6) & ((looks * (p.normals[triangles].mean(1) * FLIP)).sum(1) > 0)
    mine = np.flatnonzero((cloth[triangles] > .3).any(1) & right)
    found[mine] = looks[mine][:, 1] < -.8
    hips = p.places[p.names.index('Hips')] * FLIP
    inward = ((middle - hips) * [1, 0, 1] * looks).sum(1) + .3 * np.minimum(looks[:, 1], 0) < -.05
    for i in mine[~found[mine]]:                    # straight back from the side it shows: is the outer side of the cloth there?
        most = 2.5 if inward[i] else .35            # (what looks towards the legs is inside however thick the cloth is)
        near = mine[(looks[mine] @ looks[i] < (-.3 if inward[i] else -.5))
                    & (np.linalg.norm(middle[mine] - middle[i], axis=1) < reach[mine] + reach[i] + most)]
        found[i] = len(near) > 0 and all(len(faces.meets(spot, -looks[i], near, .06, -.03, most)) for spot in faces.spots(i))
    return found


def lined(p, triangles, ask, most=.8):
    """Which of the triangles `ask` have the other side of the same thing close behind them (a lining, the far side of something thin):
    straight back from the side they show, within `most`, a face that looks the other way."""
    faces = Surface(p.points * FLIP, triangles)
    looks, middle, reach, found = faces.looks, faces.middle, faces.reach(), ask & (faces.size < 1e-6)
    for i in np.flatnonzero(ask & ~found):
        near = np.flatnonzero((looks @ looks[i] < -.3) & (((middle - middle[i]) ** 2).sum(1) < (reach + reach[i] + most) ** 2))
        if len(near):
            found[i] = sum(len(faces.meets(spot, -looks[i], near, .06, -.03, most)) > 0 for spot in faces.spots(i)) > 2
    return found


def own_side(p, triangles, single=None, glass=None):
    """Which of all triangles are shown from their own side only: one of each pair in the same place, the insides of skirts and coats,
    those the file says so (`single`), and `glass` with the other side of the same thing close behind it, else it is seen twice."""
    own = twins(p.points, triangles)
    if p.gown:
        own |= linings(p, triangles)
    if single is not None:
        own |= single
    if glass is not None and (glass & ~own).any():
        own |= lined(p, triangles, glass & ~own)
    return own
