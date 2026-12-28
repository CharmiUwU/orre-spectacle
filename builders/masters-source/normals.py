"""Sound normals for the files whose own are spoiled.

In some of the files every point's normal is its own, unlike those beside it and unlike the shape: dark specks and folds in a smooth face,
in any light. normals.json names these trainers and, for each, sound ones with the same mesh in a part (the same face in another outfit).
Theirs are taken point for point. Where none has it the normals of the shape are taken, with a crease where two faces stand more than 80
degrees apart. A sound file stays as it is."""
import numpy as np
from scipy.spatial import cKDTree

SAME = .004                                         # so near lies the same point of another file
CREASE = np.cos(np.radians(80))


def length(rows, least):
    return np.maximum(np.linalg.norm(rows, axis=1, keepdims=True), least)


def of_shape(points, triangles):
    """for the points of these triangles: at each corner the faces that share its place and stand within the crease's angle of its own,
    weighted by their size and their angle there"""
    a, b, c = (points[triangles[:, k]] for k in range(3))
    face = np.cross(b - a, c - a)
    area = np.linalg.norm(face, axis=1)
    face = face / np.maximum(area, 1e-12)[:, None]
    used = np.unique(triangles)
    place = np.full(len(points), -1)
    place[used] = np.unique(np.round(points[used] * 2000).astype(np.int64), axis=0, return_inverse=True)[1].ravel()
    weight = np.empty(triangles.shape)
    for k in range(3):
        corner = points[triangles[:, k]]
        e, h = points[triangles[:, (k + 1) % 3]] - corner, points[triangles[:, (k + 2) % 3]] - corner
        sides = np.maximum(np.linalg.norm(e, axis=1) * np.linalg.norm(h, axis=1), 1e-12)
        weight[:, k] = np.arccos(np.clip((e * h).sum(1) / sides, -1, 1)) * area
    whose, spot, point, weight = np.repeat(np.arange(len(triangles)), 3), place[triangles].ravel(), triangles.ravel(), weight.ravel()
    order = np.argsort(spot, kind='stable')
    out = np.zeros((len(points), 3))
    for here in np.split(order, np.flatnonzero(np.diff(spot[order])) + 1):
        mine = face[whose[here]]
        total = ((mine @ mine.T >= CREASE) * weight[here][None]) @ mine
        for q in np.unique(point[here]):
            own = point[here] == q
            out[q] = (total[own] * weight[here][own][:, None]).sum(0)
    return out / length(out, 1e-12)


def face_box(p):
    """the middle of the face's box, or None"""
    for m in p.materials:
        picture = p.textures[m.texture].replace('\\', '/').split('/')[-1].lower() if 0 <= m.texture < len(p.textures) else ''
        if picture.startswith('face') and m.count > 300:
            points = p.points[np.unique(p.triangles(m))]
            return points.min(0) + points.max(0)
    return None


def mend(p, others):
    """new normals for the spoiled file p; others: the sound files that share a part of its mesh"""
    new, done = np.zeros_like(p.normals), np.zeros(len(p.points), bool)
    for m in p.materials:
        if m.count:
            triangles = p.triangles(m)
            used = np.unique(triangles)
            new[used] = of_shape(p.points, triangles)[used]
    shape, mine = new.copy(), np.unique(p.indices)
    for q in others:
        theirs, moves = np.unique(q.indices), [np.zeros(3)]
        a, b = face_box(p), face_box(q)
        if a is not None and b is not None and np.abs((a - b) / 2).max() > SAME:
            moves.append((a - b) / 2)               # (other shoes: the same head stands higher)
        for by in moves:
            tree = cKDTree(q.points[theirs] + by)
            open_ = mine[~done[mine]]
            for i, near in zip(open_, tree.query_ball_point(p.points[open_], SAME, return_sorted=True)):
                if not near:
                    continue
                normals = q.normals[theirs[near]]
                normals = normals / length(normals, 1e-9)
                fit = normals @ shape[i]
                if fit.max() >= 0:                  # (else a layer that looks the other way)
                    new[i], done[i] = normals[fit.argmax()], True
    p.normals = np.where((np.linalg.norm(new, axis=1) > .5)[:, None], new, p.normals)
