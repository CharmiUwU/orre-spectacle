"""The dark sheet that closes a skirt or a coat inside.

In some files it is no surface but a heap of triangles hung between the strips and the legs, turned this way and that and shown from both
sides. Where the cloth is laid over a knee they stand in it as dark spots: hung askew from a strip to one on the other side, right across
the inside, they cannot follow both. So every triangle of such a heap that is to be seen at rest from nowhere but below is left out, and
the cloth over it gets an inside of its own in the heap's colour, which goes where the cloth goes. A whole sheet stays (sides.py)."""
import re

import numpy as np

from joints import is_cloth
from sides import twins
from surface import FLIP, Surface

FLAT = np.array([1, 0, 1])                          # a way without its height
WAYS = sorted((np.array([np.cos(h) * np.sin(r), np.sin(h), np.cos(h) * np.cos(r)])
               for h, many in ((0, 12), (.5, 8), (1, 6), (1.5, 1)) for r in np.arange(many) * 2 * np.pi / many), key=lambda way: way[1])
OTHER, SHEET = 40, 25                               # so far another colour is from the cloth's (of 255); the same for the rest of the heap


def undersides(p, parts):
    """parts: the triangles of each material and its picture (rows, columns, 4 numbers) -> the triangles again, changed only where there
    is a heap. The points of the new inside are added to p."""
    faces = [triangles for triangles, _ in parts]
    if not p.gown:
        return faces
    heap = Heap(p, parts)
    gone = heap.find() if len(heap.mine) else None
    if gone is None:
        return faces
    over = np.array([i for i in heap.shown if heap.light[i] and heap.height[i] > heap.height[gone].min() - .05], int)
    one = np.flatnonzero(gone)[heap.faces.size[gone].argmax()]                  # (the largest one gives the colour)
    points, corners = np.unique(heap.triangles[over], return_inverse=True)
    inside = corners.reshape(-1, 3)[:, [0, 2, 1]] + len(p.points)
    p.points, p.normals = np.concatenate([p.points, p.points[points]]), np.concatenate([p.normals, -p.normals[points]])
    p.uvs = np.concatenate([p.uvs, np.repeat(heap.uvs[one][None], len(points), 0)])
    p.joints, p.weights = np.concatenate([p.joints, p.joints[points]]), np.concatenate([p.weights, p.weights[points]])
    kept = [triangles[~gone[heap.whose == k]] for k, triangles in enumerate(faces)]
    kept[heap.whose[one]] = np.concatenate([kept[heap.whose[one]], inside])
    return kept


def colours(p, parts):
    """for each triangle the middle of its texture places, and the picture's colour there"""
    places, found = [], []
    for triangles, picture in parts:
        (h, w), place = picture.shape[:2], p.uvs[triangles].mean(1)
        places.append(place)
        x, y = (((place % 1)[:, k] * size).astype(int).clip(0, size - 1) for k, size in enumerate((w, h)))
        found.append(picture[y, x, :3].astype(float))
    return np.concatenate(places), np.concatenate(found)


class Heap:
    """All triangles of a trainer, those of its skirts and coats (mine), and what is needed to tell a heap among them."""

    def __init__(self, p, parts):
        self.triangles = np.concatenate([triangles for triangles, _ in parts])
        self.whose = np.repeat(np.arange(len(parts)), [len(triangles) for triangles, _ in parts])
        self.uvs, self.colour = colours(p, parts)
        points = p.points * FLIP
        self.faces, self.height = Surface(points, self.triangles), points[self.triangles][:, :, 1].min(1)
        part = np.array([is_cloth(name) for name in p.names])[p.joints] * p.weights
        self.held = part.sum(1)
        whole = self.faces.size > 1e-6
        self.solid = Surface(points, self.triangles[whole])
        self.mine = np.flatnonzero((self.held[self.triangles] > .3).any(1) & whole)
        kind = [re.sub(r'^[LR]?[FBS]?(?=[A-Z])|[A-Z]?[0-9_]*[A-Z]?[0-9]*$', '', name) for name in p.names]     # (LFSkirtA0 -> Skirt)
        lead = p.joints[np.arange(len(points)), part.argmax(1)]
        self.kind = np.array([next(kind[lead[v]] for v in self.triangles[i] if self.held[v] > .3) for i in self.mine])
        hips = p.places[p.names.index('Hips')] * FLIP
        self.pairs = twins(p.points, self.triangles)
        self.light = ~self.pairs & (((self.faces.middle - hips) * FLAT * self.faces.looks).sum(1) > 0)      # (it looks out: the cloth)
        self.flat, self.points = (points - hips) * FLAT, points

    def find(self):
        """which triangles are the heap, or None"""
        loose = self.loose()
        if len(loose) < 4:                          # (a heap has several that go across and are no part of a surface)
            return None
        gone = np.zeros(len(self.triangles), bool)
        for i, kind in zip(self.mine, self.kind):
            gone[i] = (not self.pairs[i] and self.differs(i, self.mine[(self.kind == kind) & self.light[self.mine]]) >= OTHER
                       and self.hidden(self.faces.spots(i)))
        if gone[loose].sum() < 4:
            return None
        own = self.mine[np.isin(self.kind, self.kind[gone[self.mine]]) & ~self.pairs[self.mine]]
        deep = np.array([self.hidden(self.faces.middle[[i]]) for i in own])
        self.shown = own[~deep]
        gone[[i for i in own[deep] if self.differs(i, self.shown) >= SHEET]] = True       # (what is whole of the sheet goes too)
        return gone

    def loose(self):
        """the triangles that go right across the inside and have no neighbour that looks the same way on every side"""
        spot, beside = [tuple(q) for q in np.round(self.points * 50).astype(int)], {}
        edges = {i: [frozenset((spot[u], spot[v])) for u, v in self.around(i)] for i in self.mine}
        for i in self.mine:
            for edge in edges[i]:
                beside.setdefault(edge, []).append(i)
        looks = self.faces.looks
        askew = [i for i in self.mine if abs(looks[i][1]) <= .8 and any(self.across(u, v) for u, v in self.around(i))]
        return [i for i in askew if sum(any(j != i and abs(looks[j] @ looks[i]) > .7 for j in beside[edge]) for edge in edges[i]) < 3]

    def around(self, i):
        return zip(self.triangles[i], np.roll(self.triangles[i], 1))

    def across(self, u, v):
        """does the line between two points pass the middle of the body much nearer than its ends?"""
        a, b = self.flat[u], self.flat[v]
        nearest = a + np.clip(a @ (a - b) / max(((a - b) ** 2).sum(), 1e-9), 0, 1) * (b - a)
        return max(self.held[u], self.held[v]) > .5 and np.linalg.norm(nearest) < .5 * min(np.linalg.norm(a), np.linalg.norm(b))

    def hidden(self, spots):
        """is none of these places to be seen from the side or from above?"""
        return all(len(self.solid.meets(spot, way, slice(None), .01, .02)) for way in WAYS for spot in spots)

    def differs(self, i, cloth):
        """how far the colour of a triangle is from that of the cloth around it"""
        gap = np.linalg.norm(self.faces.middle[cloth] - self.faces.middle[i], axis=1)
        near = cloth[(gap < 2.5) & (cloth != i)]
        return np.abs(self.colour[i] - np.average(self.colour[near], axis=0, weights=self.faces.size[near])).mean() if len(near) else 0
