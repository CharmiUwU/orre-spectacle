"""Soft light for the faces that lost it.

The faces of the collection take the light as if they were smooth and round: their normals are not those of the shape but, within a degree
or two, those of a standing cylinder about an axis in the head with half a ball on top. In 224 files they had been worked out again from
the shape, and the light draws grey patches beside nose, eyes and chin. light.json names these trainers. Where a sound file has the same
face, its normals are taken corner by corner; the others get the cylinder. The skin of the head goes along, ears and crown too, and fades
out under the jaw. Nothing but normals changes."""
import json
from pathlib import Path

import numpy as np

from gamemesh import unit
from headskin import HeadSkin, face_of

TABLE = json.loads((Path(__file__).parent / 'light.json').read_text())
TWIN = {name: twin for twin, names in TABLE['same face'].items() for name in names}
FIRST = {name: names[0] for names in TABLE['field'] for name in names}
FRONT = TABLE['front of the head']
AXIS = .61, -.62                                    # the axis stands at .61 of the face's middle depth less .62 (202 sound faces: to .15)
DOME = .659, .547                                   # the field turns up from .659 of the face's height plus .547 above the chin (to .19)
NEAR = .012                                         # so near lie the same corners of two files
SKIN = 1.7                                          # so far around the face a sound file's skin is looked at


def lender(name):
    """the trainer whose file decides about the light of this one, or None if its light is sound"""
    return TWIN.get(name) or FIRST.get(name)


def angle(a, b):
    return np.degrees(np.arccos(np.clip((a * b).sum(1), -1, 1)))


def smooth(x):
    t = np.clip(x, 0, 1)
    return t * t * (3 - 2 * t)


def field(points, z, y):
    """the soft field: upright around the axis at depth z, above the height y half a ball"""
    return unit(np.stack([points[:, 0], np.maximum(0, points[:, 1] - y), points[:, 2] - z], 1))


def axis(m):
    points, triangles = face_of(m)
    a, b, c = (m.points[triangles[:, k]] for k in range(3))
    area, weight = np.linalg.norm(np.cross(b - a, c - a), axis=1), np.zeros(len(m.points))
    for k in range(3):
        np.add.at(weight, triangles[:, k], area)
    weight = weight[points]
    return float(AXIS[0] * (m.points[points, 2] * weight).sum() / weight.sum() + AXIS[1])


def dome(m):
    y = m.points[face_of(m)[0], 1]
    return float(y.min() + DOME[0] * np.ptp(y) + DOME[1])


def nearest_field(m, points):
    """axis and height of the field that comes nearest to the normals a sound face has"""
    face = face_of(m)[0]
    points, normals = points[face], unit(m.normals[face])
    low, tall, best = points[:, 1].min(), np.ptp(points[:, 1]), None
    for coarse, depths, heights in ((True, np.arange(-.6, .61, .1), np.arange(.7, 1.31, .1)),
                                    (False, np.arange(-.08, .081, .02), np.arange(-.08, .081, .02))):
        z, y = (0, low) if coarse else best[1:]
        for dz in depths:
            for dy in heights:
                off = float(np.minimum(angle(field(points, z + dz, y + dy * tall), normals), 25).mean())
                if best is None or off < best[0]:
                    best = off, z + dz, y + dy * tall
    return best[1:]


def fade(skin):
    """How much of the field each place of the skin gets, as in 295 sound heads: all of it over cheeks, temples, ears and skull; under the
    jaw it ends .4 from the face's edge, but goes on where the neck is still far away (broad jaws)."""
    to_neck, down = skin.to_neck(), np.interp(skin.looks[:, 1], [-.7, -.35], [0, 1])
    share = 1 - smooth((skin.way - .04) / .36)
    far = np.where(np.isfinite(to_neck), smooth((np.minimum(to_neck, 9) - .3) / .35), 0)
    share = np.maximum(share, far) * (1 - down) + down
    share[~np.isfinite(skin.way)] = 0
    share *= np.where(skin.head > .99, 1, smooth((skin.head - .3) / .69))
    share[skin.rim] = 1
    return share


def mix(old, new, share):
    return unit(old * (1 - share[:, None]) + new * share[:, None])


def at_place(points, normals, place):
    """the normals of those points that lie at this place, or the nearest one's"""
    far = ((points - place) ** 2).sum(1)
    here = normals[far < .005 ** 2]
    return here if len(here) else normals[[far.argmin()]]


def with_field(m, z, y, normals):
    """the face with these normals and the skin around it with the field -> points, their normals, the skin"""
    face, skin = face_of(m)[0], HeadSkin(m)
    share, soft, lead = fade(skin), field(skin.places, z, y), np.zeros((len(skin.places), 3))
    for r in skin.rim:                              # (at the common places skin and face are one, so nothing shows there)
        lead[r] = unit(at_place(m.points[face], normals, skin.places[r]).sum(0)[None])[0]
    joined, base = skin.root >= 0, soft.copy()
    root, pull = skin.root[joined], np.exp(-(skin.way[joined] / .22) ** 2)[:, None]
    base[joined] = unit(soft[joined] + pull * (lead[root] - soft[root]))
    base[skin.rim] = lead[skin.rim]
    points = skin.points[share[skin.place[skin.points]] > .002]
    at = skin.place[points]
    return np.concatenate([face, points]), np.concatenate([normals, mix(unit(m.normals[points]), base[at], share[at])]), skin


class Twin:
    """A sound file with the same face, laid over the one that is mended: it may be of another size and stand elsewhere."""

    def __init__(self, m, other):
        self.m, self.other = m, other
        a, b = m.points[face_of(m)[0]], other.points[face_of(other)[0]]
        size = float(np.median(np.ptp(a, 0) / np.ptp(b, 0)))
        self.points = other.points * size + ((a.min(0) + a.max(0)) - (b.min(0) + b.max(0)) * size) / 2

    def carry(self, triangles, theirs, points):
        """Normals for these points of `triangles`, from the triangles `theirs` of the sound file. -> the normals, and where each comes
        from: 0 the same triangles, 1 the same place, 2 it is not there"""
        m, other, used = self.m, self.other, np.unique(theirs)
        normals = np.zeros_like(other.points)
        normals[used] = unit(other.normals[used])
        places = np.unique(np.round(self.points[used], 4), axis=0)
        mine, others = self.number(m.points, np.unique(triangles), places), self.number(self.points, used, places)
        same_triangle, same_place = {}, {}
        for corners in theirs:
            at = others[corners].tolist()
            if len(set(at)) == 3:
                same_triangle.setdefault(tuple(sorted(at)), []).append(corners)
        for i in used:
            same_place.setdefault(int(others[i]), []).append(int(i))
        found = {int(i): [] for i in points}
        for corners in triangles:
            at = mine[corners]
            if (at < 0).any() or not any(int(i) in found for i in corners):
                continue
            for twin in same_triangle.get(tuple(sorted(at.tolist())), ()):
                for i, place in zip(corners, at):
                    if int(i) in found:
                        here = [j for j in twin if others[j] == place]
                        found[int(i)].append(normals[min(here, key=lambda j: np.abs(other.uvs[j] - m.uvs[i]).sum())])
        out, how = np.zeros((len(m.points), 3)), np.full(len(m.points), 2)
        for i, rows in found.items():
            if rows:
                how[i] = 0
            elif mine[i] >= 0:
                near = np.array(same_place[int(mine[i])])
                off = np.abs(other.uvs[near] - m.uvs[i]).sum(1)
                rows, how[i] = [normals[j] for j in near[off < off.min() + .004]], 1
            else:
                continue
            total = np.sum(rows, 0)
            out[i] = total / max(np.linalg.norm(total), 1e-9)
        return out, how

    @staticmethod
    def number(points, wanted, places):
        """the nearest place of each wanted point, -1 where none is near"""
        out = np.full(len(points), -1)
        for k in range(0, len(wanted), 256):
            some = wanted[k:k + 256]
            far = ((points[some, None] - places[None]) ** 2).sum(2)
            out[some] = np.where(far.min(1) < NEAR ** 2, far.argmin(1), -1)
        return out

    def light(self):
        """points and their new normals. What the sound file does not have goes by its nearest points (the face) or by the fade."""
        m, other, (face, triangles), (their_face, theirs) = self.m, self.other, face_of(self.m), face_of(self.other)
        normals, how = self.carry(triangles, theirs, face)
        sound = unit(other.normals[their_face])
        for i in face[how[face] == 2]:
            far = np.linalg.norm(self.points[their_face] - m.points[i], axis=1)
            near = np.argsort(far)[:12]
            total = (sound[near] * (1 / (far[near] ** 2 + 1e-5))[:, None]).sum(0)
            normals[i] = total / np.linalg.norm(total)
        points, new, skin = with_field(m, *nearest_field(other, self.points), normals[face])
        out, marked = np.zeros_like(m.points), np.zeros(len(m.points), bool)
        out[points], marked[points] = new, True
        self.carry_skin(skin, out, marked)
        rim = np.isin(skin.place, skin.rim) & marked
        rim[face] = False
        for i in np.flatnonzero(rim):               # (at the common places skin and face are one)
            here = at_place(m.points[face], normals[face], m.points[i])
            if angle(here, np.repeat(out[i][None], len(here), 0)).min() > 4:
                out[i] = unit(here.sum(0)[None])[0]
        points = np.flatnonzero(marked)
        return points, out[points]

    def carry_skin(self, skin, out, marked):
        """the skin of the head from the sound file, if it has the same jaw: half of one and half of the other would show"""
        m, other = self.m, self.other
        theirs = other.triangles[np.isin(other.part, other.skin)]
        inside = ((self.points > skin.low - SKIN) & (self.points < skin.high + SKIN)).all(1)
        theirs, at = theirs[inside[theirs].all(1)], skin.place[skin.points]
        wanted = skin.points[(skin.head[at] > .5) & np.isfinite(skin.way[at])]
        if not len(theirs) or not len(wanted):
            return
        normals, how = self.carry(skin.triangles, theirs, wanted)
        at = skin.place[wanted]
        core = wanted[(skin.head[at] > .99) & (skin.way[at] < .6)]
        if not len(core) or (how[core] == 0).mean() < .8:
            return
        got = wanted[how[wanted] == 0]
        share = np.interp(skin.head[skin.place[got]], [.5, .99], [0, 1])
        out[got] = mix(np.where(marked[got][:, None], out[got], unit(m.normals[got])), normals[got], share)
        marked[got[share > .002]] = True


def light(m, name, first):
    """The new normals for one trainer: the numbers of the points that change, and their normals. first: the face mesh of lender(name)."""
    if name in TWIN:
        return Twin(m, first).light()
    face, first_face = m.points[face_of(m)[0]], first.points[face_of(first)[0]]     # (the same field for all with the same face)
    z, y = axis(first), dome(first) + float(face[:, 1].min() - first_face[:, 1].min())
    return with_field(m, z, y, field(face, z, y))[:2]
