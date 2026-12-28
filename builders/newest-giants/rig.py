"""A finished model as the game draws it: its joints at a frame, its points on them, what its motions do to each part."""
import numpy as np

import hsd_read
import measure
from model import J_ROTX, J_SCAX, J_TRAX, track_value
import texels

ACROSS, DOWN = 2, 3                    # (kinds of tracks: a picture's place across and down)


def curves(model, anim, frames):
    """every joint's scale, turn and place at the frames: three arrays (joints, frames, 3)"""
    s = np.empty((len(model.joints), len(frames), 3))
    r, p = np.empty_like(s), np.empty_like(s)
    for i, joint in enumerate(model.joints):
        s[i], r[i], p[i] = joint.scale, joint.rot, joint.pos
        own = anim.joints.get(i) if anim else None
        for track in own.tracks if own else ():
            for first, out in ((J_ROTX, r), (J_TRAX, p), (J_SCAX, s)):
                if track.keys and first <= track.kind <= first + 2:
                    out[i, :, track.kind - first] = [track_value(track, min(float(t), own.end)) for t in frames]
    return s, r, p


def _over(x):
    small = np.abs(x) < 1e-10
    return np.where(small, 0.0, 1.0 / np.where(small, 1.0, x))


def poses(model, anim, frames):
    """the joints' matrices in the model's space (frames, joints, 3, 4) as the game makes them: a joint keeps the scale that
    comes down from its parents on its own axes, so nothing is sheared"""
    s, r, p = curves(model, anim, frames)
    joints, count = model.joints, len(frames)
    world, handed = np.zeros((len(joints), count, 3, 4)), [None] * len(joints)
    c, n = np.cos(r), np.sin(r)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = n[..., 0], n[..., 1], n[..., 2]
    turn = np.empty((len(joints), count, 3, 3))
    turn[..., 0, 0], turn[..., 1, 0], turn[..., 2, 0] = cz * cy, sz * cy, -sy
    turn[..., 0, 1], turn[..., 1, 1], turn[..., 2, 1] = cz * sx * sy - cx * sz, sz * sx * sy + cx * cz, cy * sx
    turn[..., 0, 2], turn[..., 1, 2], turn[..., 2, 2] = cz * cx * sy + sx * sz, sz * cx * sy - sx * cz, cy * cx
    for i, joint in enumerate(joints):
        up = joint.parent
        above = handed[up] if up >= 0 else None
        handed[i] = s[i] * above if above is not None else s[i]
        own = turn[i] * s[i][:, None, :]
        if above is not None:
            own = own * (above[:, None, :] * _over(above)[:, :, None])
        if up >= 0:
            world[i, :, :, :3] = world[up][:, :, :3] @ own
            world[i, :, :, 3] = np.einsum('fij,fj->fi', world[up][:, :, :3], p[i]) + world[up][:, :, 3]
        else:
            world[i, :, :, :3], world[i, :, :, 3] = own, p[i]
    return world.transpose(1, 0, 2, 3)


def pose(model, anim, frame):
    return poses(model, anim, [frame])[0]


class Look:
    """a model read from its file. parts: (mesh, its number on its joint, triangles, (first point, last point + 1)) of each"""

    def __init__(self, blob):
        self.blob = bytes(blob)
        self.archive, _size, self.idle = measure.split(self.blob)
        self.reader = hsd_read.Reader(self.archive)
        m = self.model = self.reader.read(True)
        self.parts, self._pictures = [], {}
        place, joint, weight, single, normal, uv = [], [], [], [], [], []
        count = {}
        for mesh in m.meshes:
            number = count.get(mesh.joint, 0)
            count[mesh.joint] = number + 1
            first = len(place)
            for v in mesh.verts:
                ws = [] if mesh.rigid else list(v.weights or [])[:6]
                ws = ws or [(mesh.joint, 1.0)]
                place.append(v.pos)
                joint.append([j for j, _ in ws] + [0] * (6 - len(ws)))
                weight.append([w for _, w in ws] + [0.] * (6 - len(ws)))
                single.append(bool(mesh.rigid) or not v.weights)
                normal.append(v.nrm or (0, 1, 0))
                uv.append(v.uv or (0, 0))
            self.parts.append((mesh, number, np.array(mesh.tris, np.int32).reshape(-1, 3) + first, (first, len(place))))
        self.points = np.array(place, float).reshape(-1, 3)
        self.normals = np.array(normal, float).reshape(-1, 3)
        self.uv = np.array(uv, np.float32).reshape(-1, 2)
        self._joint, self._weight = np.array(joint, int).reshape(-1, 6), np.array(weight, float).reshape(-1, 6)
        self._single = np.array(single, bool)
        self._bind = np.array([j.inv_bind if j.inv_bind else [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0] for j in m.joints],
                              float).reshape(-1, 3, 4)

    def end(self, motion):
        return measure.anim_end(self.model.animations[motion])

    def skin(self, motion, frame):
        """the points and normals at a frame of a motion, and which points are there at all"""
        world = pose(self.model, self.model.animations[motion], frame)
        from_rest = np.empty_like(world)
        from_rest[:, :, :3] = world[:, :, :3] @ self._bind[:, :, :3]
        from_rest[:, :, 3] = np.einsum('jik,jk->ji', world[:, :, :3], self._bind[:, :, 3]) + world[:, :, 3]
        points, normals, total = np.zeros((len(self.points), 3)), np.zeros((len(self.points), 3)), np.zeros(len(self.points))
        size = np.sqrt((world[:, :, 0] ** 2).sum(1))
        alive = size > 1e-3 * (float(np.median(size[size > 0])) if (size > 0).any() else 1)
        for k in range(6):
            w = self._weight[:, k] * alive[self._joint[:, k]]
            if not w.any():
                continue
            m = np.where(self._single[:, None, None], world[self._joint[:, k]], from_rest[self._joint[:, k]])
            points += w[:, None] * (np.einsum('vij,vj->vi', m[:, :, :3], self.points) + m[:, :, 3])
            normals += w[:, None] * np.einsum('vij,vj->vi', m[:, :, :3], self.normals)
            total += w
        there = total > .5
        points[there] /= total[there][:, None]
        normals /= np.maximum(np.linalg.norm(normals, axis=1), 1e-9)[:, None]
        return points, normals, there

    def _moved(self, mesh, number, motion):
        """what a motion does to a part's material, or None"""
        anim = self.model.animations[motion]
        own = anim.materials.get(mesh.joint) if anim else None
        return own[number] if own and number < len(own) else None

    def slides(self, mesh, number, motion):
        """the tracks that move a part's picture in a motion"""
        moved = self._moved(mesh, number, motion)
        return [t for ta in (moved.texanims if moved else ()) if ta.aobj for t in ta.aobj.tracks
                if t.kind in (ACROSS, DOWN) and t.keys]

    def shift(self, mesh, number, motion, frame):
        """the place a motion moves a part's picture to: {0: across, 1: down}, without the axes it leaves alone"""
        return {t.kind - ACROSS: track_value(t, frame) for t in self.slides(mesh, number, motion)}

    def picture(self, number):
        """a picture of the model as RGBA rows from the top"""
        if number not in self._pictures:
            self._pictures[number] = texels.unpack(self.model.images[number])
        return self._pictures[number]
