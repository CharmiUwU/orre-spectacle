"""The face of a trainer and the skin around it, with the way along the skin from the face's edge."""
import heapq
import re

import numpy as np

from gamemesh import GameMesh, unit

AROUND = 1.6                                        # so far around the face the skin is looked at


def is_face(row):
    """a mesh of the face, not its glasses and no mask"""
    picture = (row.picture or '').replace('\\', '/').split('/')[-1]
    return 'face' in f'{row.material.name} {picture}'.lower() and not re.search('lass|ask', row.material.name)


def is_skin(row):
    """bare skin; caps, straps and clothes are other materials"""
    return row.material.name.split('_')[-1].lower().rstrip('0123456789') == 'skin' and not is_face(row)


class FaceMesh(GameMesh):
    """The face and the bare skin of a trainer as the game's file will hold them: the numbers of these rows in `parts`, which of them are
    faces and skin, the joints of the head and those of a beard. front: two heights and a depth, for a head without a mesh of its own for
    the face; there the face is what lies between the two heights and before the depth."""

    def __init__(self, p, parts, front=None):
        self.numbers = [i for i, row in enumerate(parts.rows) if is_face(row) or is_skin(row) or front and row.material.name == 'Eye']
        rows = [parts.rows[i] for i in self.numbers]
        super().__init__(p, parts, rows)
        self.front = front
        self.faces, self.skin = ([i for i, row in enumerate(rows) if test(row)] for test in (is_face, is_skin))
        self.head = np.flatnonzero(np.isin(parts.joints, p.below(p.names.index('Head'))))
        self.beard = [k for k, j in enumerate(parts.joints) if 'ustache' in parts.names[j] or 'Beard' in parts.names[j]]


def face_of(m):
    """-> the points and the triangles of the face"""
    if m.front:
        low, high, back = m.front
        middle = m.points[m.triangles].mean(1)
        mine = (middle[:, 1] > low) & (middle[:, 1] < high) & (middle[:, 2] > back) & (np.abs(middle[:, 0]) < 1.02)
    else:
        mine = np.isin(m.part, m.faces)
    return np.unique(m.triangles[mine]), m.triangles[mine]


def looks_of(points, triangles):
    """the normals of the shape, corners at one place joined, each face weighted by its angle there"""
    used, key = np.unique(triangles), np.full(len(points), -1)
    key[used] = np.unique(np.round(points[used] * 2000).astype(int), axis=0, return_inverse=True)[1].ravel()
    a, b, c = (points[triangles[:, k]] for k in range(3))
    face, total = unit(np.cross(c - a, b - a)), np.zeros((key.max() + 1, 3))
    for k in range(3):
        corner = points[triangles[:, k]]
        e, h = unit(points[triangles[:, (k + 1) % 3]] - corner), unit(points[triangles[:, (k + 2) % 3]] - corner)
        np.add.at(total, key[triangles[:, k]], face * np.arccos(np.clip((e * h).sum(1), -1, 1))[:, None])
    out = np.zeros_like(points)
    out[used] = unit(total)[key[used]]
    return out


def groups(count, pairs):
    """which of `count` things hang together by these pairs: the number of its group for each"""
    up = list(range(count))

    def top(i):
        while up[i] != i:
            up[i] = up[up[i]]
            i = up[i]
        return i
    for a, b in pairs:
        up[top(b)] = top(a)
    return np.array([top(i) for i in range(count)], int)


class HeadSkin:
    """Places (points at one spot together) of the skin near the face: how far each is from the face's edge along the skin (way, inf where
    it is not joined to it) and from which place there (root), how much of it hangs on the head, and where it looks."""

    def __init__(self, m):
        self.m, (face, _) = m, face_of(m)
        self.low, self.high = m.points[face].min(0), m.points[face].max(0)
        triangles = m.triangles[np.isin(m.part, m.skin)]
        if m.front:
            triangles = triangles[~np.isin(triangles, face).all(1)]
        near = ((m.points > self.low - AROUND) & (m.points < self.high + AROUND)).all(1)
        triangles = triangles[near[triangles].all(1)]
        self.triangles = triangles[~self.beard(triangles)]
        self.points = np.unique(self.triangles)
        self.places, at = np.unique(np.round(m.points[self.points], 3), axis=0, return_inverse=True)
        self.place = np.full(len(m.points), -1)
        self.place[self.points] = at.ravel()
        count = len(self.places)
        self.links = [{} for _ in range(count)]
        for a, b in ((0, 1), (1, 2), (2, 0)):
            for i, j in zip(self.place[self.triangles[:, a]].tolist(), self.place[self.triangles[:, b]].tolist()):
                if i != j:
                    self.links[i][j] = self.links[j][i] = float(np.linalg.norm(self.places[i] - self.places[j]))
        edge, gap = np.unique(np.round(m.points[face], 3), axis=0), np.full(count, 9.)
        for k in range(0, count, 512):
            gap[k:k + 512] = np.sqrt((((self.places[k:k + 512, None] - edge[None]) ** 2).sum(2)).min(1))
        self.rim = np.flatnonzero(gap < .004)
        self.way, self.root = self.ways(self.rim)
        self.head = np.zeros(count)
        np.maximum.at(self.head, at.ravel(), (m.w * np.isin(m.j, m.head)).sum(1)[self.points])
        whole = groups(count, ((i, j) for i, links in enumerate(self.links) for j in links))
        for k in np.unique(whole[~np.isfinite(self.way)]):      # (ears behind the strap of a helmet: the straight way to the face counts)
            piece = whole == k
            self.way[piece] = gap[piece] if (self.head[piece] > .99).mean() > .5 else np.inf
        looks = looks_of(m.points, self.triangles)[self.points]
        if np.median(np.degrees(np.arccos(np.clip((looks * unit(m.normals[self.points])).sum(1), -1, 1)))) > 90:
            looks = -looks
        total = np.zeros((count, 3))
        np.add.at(total, at.ravel(), looks)
        self.looks = unit(total)

    def beard(self, triangles):
        """the triangles of a moustache or a beard in the skin's mesh: each piece of which a third or more hangs on such joints"""
        out = np.zeros(len(triangles), bool)
        if not self.m.beard or not len(triangles):
            return out
        points = np.unique(triangles)
        at = np.full(len(self.m.points), -1)
        at[points] = np.unique(np.round(self.m.points[points], 3), axis=0, return_inverse=True)[1].ravel()
        held = ((self.m.w * np.isin(self.m.j, self.m.beard)).sum(1)[triangles] > .2).any(1)
        corners = at[triangles]
        piece = groups(at.max() + 1, np.concatenate([corners[:, [0, 1]], corners[:, [0, 2]]]).tolist())[corners[:, 0]]
        for k in np.unique(piece[held]):
            out |= (piece == k) & (held[piece == k].mean() > .33)
        return out

    def ways(self, starts):
        """the shortest way along the skin from any of these places to each, and from which"""
        way, root = np.full(len(self.places), np.inf), np.full(len(self.places), -1)
        way[starts], root[starts] = 0, starts
        wait = [(0., int(i)) for i in starts]
        while wait:
            far, i = heapq.heappop(wait)
            if far > way[i]:
                continue
            for j, step in self.links[i].items():
                if far + step < way[j]:
                    way[j], root[j] = far + step, root[i]
                    heapq.heappush(wait, (far + step, j))
        return way, root

    def to_neck(self):
        """for each place the way along the skin to where the neck begins (inf: it is not joined to it)"""
        return self.ways(np.flatnonzero((self.head < .99) & np.isfinite(self.way)))[0]
