"""A finished model on its feet: where every corner of its skin is at a frame of a motion, and which parts are drawn then."""
import numpy as np

import hsd_read
import measure
from model import track_value
from motions import poses

ALPHA = 10                              # a material track: how much its part is seen through


class Body:
    def __init__(self, blob):
        archive, _, self.idle = measure.split(blob)
        self.model = m = hsd_read.Reader(archive).read(True)
        places, joints, weights, stiff = [], [], [], []
        self.parts, seen = [], {}
        for mesh in m.meshes:
            k = seen.get(mesh.joint, 0)
            seen[mesh.joint] = k + 1
            if m.joints[mesh.joint].hidden or not mesh.verts:
                continue
            first = len(places)
            for v in mesh.verts:
                held = [] if mesh.rigid else list(v.weights or [])[:6]
                held = held or [(mesh.joint, 1.0)]
                rest = 6 - len(held)
                places.append(v.pos)
                joints.append([j for j, _ in held] + [0] * rest)
                weights.append([w for _, w in held] + [0.] * rest)
                stiff.append(bool(mesh.rigid) or not v.weights)
            faces = np.array(mesh.tris, np.int32).reshape(-1, 3) + first
            self.parts.append((mesh, k, faces, (first, len(places))))
        self.places = np.array(places, float).reshape(-1, 3)
        self.joints = np.array(joints, int).reshape(-1, 6)
        self.weights = np.array(weights, float).reshape(-1, 6)
        self.stiff = np.array(stiff, bool)
        self.home = np.array([j.inv_bind or [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0] for j in m.joints], float).reshape(-1, 3, 4)

    def end(self, motion):
        return measure.anim_end(self.model.animations[motion])

    def skin(self, motion, frame):
        """(every corner, which of them can be placed): a joint shrunk to nothing hides what it carries"""
        world = poses(self.model, self.model.animations[motion] if motion is not None else None, [frame])[0]
        bent = np.empty_like(world)
        bent[:, :, :3] = world[:, :, :3] @ self.home[:, :, :3]
        bent[:, :, 3] = np.einsum('jik,jk->ji', world[:, :, :3], self.home[:, :, 3]) + world[:, :, 3]
        size = np.sqrt((world[:, :, 0] ** 2).sum(1))
        middle = float(np.median(size[size > 0])) if (size > 0).any() else 1
        alive = size > 1e-3 * middle
        out, whole = np.zeros((len(self.places), 3)), np.zeros(len(self.places))
        for k in range(6):
            j = self.joints[:, k]
            w = self.weights[:, k] * alive[j]
            if not w.any():
                continue
            m = np.where(self.stiff[:, None, None], world[j], bent[j])
            out += w[:, None] * (np.einsum('vij,vj->vi', m[:, :, :3], self.places) + m[:, :, 3])
            whole += w
        ok = whole > .5
        out[ok] /= whole[ok][:, None]
        return out, ok

    def alpha(self, mesh, k, motion, frame):
        """how solid a part is at a frame: 0 when the motion hides it"""
        m = self.model
        value = m.materials[mesh.material].alpha if mesh.material is not None else 1.0
        layers = m.animations[motion].materials.get(mesh.joint) if motion is not None else None
        if layers and k < len(layers) and layers[k].aobj:
            for track in layers[k].aobj.tracks:
                if track.kind == ALPHA and track.keys:
                    value = 1.0 - track_value(track, frame)
        return value
