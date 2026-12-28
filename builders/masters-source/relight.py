"""Brings the soft light of a face (softlight.py) into the model.

A point of the model stands in the game's file once for every display mesh that has it, and each time it gets the normal of the triangles
there. So the light is worked out on the points of that file, and the .glb gets a normal for each corner of the parts that change. For a
drawing of the model each point has one normal."""
from copy import copy

import numpy as np
from scipy.spatial import cKDTree

from gamemesh import unit
from headskin import FaceMesh
from parts import Parts
from softlight import FRONT, NEAR, lender, light
from surface import FLIP

LENGTHS = 1 << 22                                   # so many are tried until a normal survives the importer's rounding


def relight(p, name, other):
    """p.light: {number of a part (parts.py): a normal for each corner of its triangles, as the .glb needs them}; p.normals: those for a
    drawing. other(name): the model of another trainer."""
    m, parts, corners = face_mesh(p, name)
    points, normals = light(m, name, face_mesh(other(lender(name)), lender(name))[0])
    new = m.normals.copy()
    new[points] = normals
    changed = np.flatnonzero((new.astype(np.float32) != m.normals).any(1))
    lit, here = np.zeros(new.shape, np.float32), np.zeros(len(new), bool)
    lit[changed], here[changed] = lasting(new[changed]), True
    for i, number in enumerate(m.numbers):
        mine = m.part == i
        at, those = m.at[mine], m.triangles[mine]
        corners[number][at] = np.where(here[those][..., None], lit[those], corners[number][at])
    p.normals, moved = for_drawing(p, m, changed, new[changed].astype(np.float32))
    p.light = {k: corners[k] for k, row in enumerate(parts.rows) if k in m.numbers or np.isin(row.triangles, moved).any()}


def face_mesh(p, name):
    """-> the face and the skin as the game's file will hold them, all parts of the model, and for each part the normals of its corners"""
    p = copy(p)                                     # (what closes a skirt inside adds points to it)
    parts = Parts(p)
    normals = unit(p.normals * FLIP, 1e-9).astype(np.float32)
    return FaceMesh(p, parts, FRONT.get(name)), parts, [normals[row.triangles] for row in parts.rows]


def lasting(normals):
    """The importer makes a normal's length 1 once more, and only then come the 32 bit numbers of the game's file. -> 32 bit normals that
    come out of this as if the exact ones had been rounded only once: where they do not, the first of many lengths with which they do"""
    out = normals.astype(np.float32)
    wanted = out.copy()
    for i in np.flatnonzero((rounded(out) != wanted).any(1)):
        for first in range(0, LENGTHS, 4096):
            longer = (normals[i] * (1 + np.arange(first, first + 4096)[:, None] / LENGTHS)).astype(np.float32)
            same = (rounded(longer) == wanted[i]).all(1)
            if same.any():
                out[i] = longer[same.argmax()]
                break
    below = (wanted == 0) & np.signbit(wanted)      # (a nought with a minus gets through as the smallest number there is, made smaller)
    out[below.any(1)] *= 4
    out[below] = -np.finfo(np.float32).smallest_subnormal
    return out


def rounded(normals):
    return unit(normals.astype(float)).astype(np.float32)


def for_drawing(p, m, changed, new):
    """one normal for each point: that of the nearest changed point of the game's file with the same place in the picture that looked the
    same way before -> the normals, and which points have a new one"""
    normals, points, old, moved = p.normals.copy(), p.points * FLIP, unit(p.normals * FLIP), []
    for i, some in enumerate(cKDTree(m.points[changed]).query_ball_point(points, NEAR, return_sorted=True)):
        if some:
            at = changed[some]
            far = np.linalg.norm(m.points[at] - points[i], axis=1)
            turned = np.degrees(np.arccos(np.clip(unit(m.normals[at]) @ old[i], -1, 1)))
            fits = np.flatnonzero((far < NEAR) & (turned < 2.5) & (np.abs(m.uvs[at] - p.uvs[i]).max(1) < .003))
            if len(fits):
                normals[i] = new[some[fits[(far[fits] + turned[fits] * .01).argmin()]]] * FLIP
                moved.append(i)
    return normals, moved
