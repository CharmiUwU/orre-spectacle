"""A finished giant beside the model of Sword it was made from: which part is which mesh, and where it reads Sword's pictures."""
import numpy as np

import edit
import rig

EDGE = {0: 1, 1: 0, 2: 2}              # (a picture's edge, held, repeated or mirrored: the console's number -> Sword's, and back)


class Part:
    """a part of the finished model; source: its mesh in Sword's"""

    def __init__(self, index, model, found, hidden):
        self.index = index
        self.mesh, self.number, self.triangles, self.span = found
        self.joint = model.joints[self.mesh.joint].name or ''
        self.hidden = self.joint in hidden               # (the idle does not show it)
        self.texture = next((t for t in model.materials[self.mesh.material].textures if t.image is not None and not t.flags & 15), None)
        self.source = None


class Giant(edit.Edit):
    """points and normals: those of all parts in one space, where the body rests. pairs: the parts that are Sword's, the
    surest first. hidden: the joints whose parts the idle does not show"""

    def __init__(self, blob, source, hidden=()):
        look = rig.Look(blob)
        super().__init__(look)
        self.look, self.source, self.model, self.hidden = look, source, look.model, frozenset(hidden)
        self.picture_at = {number: at for at, number in look.reader.image_at.items()}
        self.material_at = {number: at for at, number in look.reader.mat_at.items()}
        self.joint_at = look.reader.joint_off
        self.parts = [Part(k, self.model, found, hidden) for k, found in enumerate(look.parts)]
        self._rest()
        self._pair()
        self._fits, self._shifts, self.written = {}, {}, {}
        self.times = {}                                  # (which moment of a clip each motion shows, once it is known)
        self.bound, self._world = set(), None            # (the joints that new parts gave an inverse; all joints at rest)
        self.welds, self.skin_colours = None, {}         # (what the seams of eyes and mouths need, once they need it)
        self.added = {}                                  # (new pictures: their entries)

    def again(self, hidden=()):
        """the giant with everything that was changed, read anew"""
        new = Giant(self.build(), self.source, self.hidden | set(hidden))
        new.times = self.times
        return new

    def recall(self, before):
        """parts whose points were moved lie elsewhere than Sword's now, and are still what they were `before`; their uv are
        Sword's own"""
        for part, old in zip(self.parts, before.parts):
            if part.source is None and old.source is not None:
                part.source = old.source
                self.pairs.append(part)
                self.set_fit(part, ((1.0, 0.0, 1.0, 0.0), 0.0))

    def rest(self):
        """the joints' matrices where the body rests"""
        if self._world is None:
            self._world = rig.pose(self.model, None, 0)
        return self._world

    def _rest(self):
        self.points, self.normals = self.look.points.copy(), self.look.normals.copy()
        for part in self.parts:
            if part.mesh.rigid:                          # (it keeps its points in its joint's space)
                a, b = part.span
                bind = np.array(self.model.joints[part.mesh.joint].inv_bind, float).reshape(3, 4)
                place = np.linalg.inv(np.vstack([bind, [0, 0, 0, 1]]))[:3]
                self.points[a:b] = self.look.points[a:b] @ place[:, :3].T + place[:, 3]
                n = self.look.normals[a:b] @ place[:, :3].T
                self.normals[a:b] = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)

    def _pair(self):
        """the mesh that every part was made from, each mesh once where that goes; the puffs of the cloud have none"""
        found = []
        for part in self.parts:
            middles = self.points[part.triangles].mean(1)
            some = middles[np.random.default_rng(0).permutation(len(middles))[:60]]
            for j, mesh in enumerate(self.source.meshes):
                if part.joint.endswith('Skin') and mesh.joint != part.joint:
                    continue                             # (a part put in later hangs where Sword's does)
                lo, hi = mesh.middles.min(0) - .05, mesh.middles.max(0) + .05
                if ((some < lo) | (some > hi)).any(1).mean() > .2:
                    continue
                far = np.sqrt(((some[:, None] - mesh.middles[None]) ** 2).sum(2).min(1))
                near = float((far < .02).mean())
                if near > .6:
                    unlike = abs(len(mesh.triangles) - len(part.triangles)) > max(3, .02 * len(part.triangles))
                    found.append((-round(near, 2), unlike, part.index, j))
        chosen, used = {}, set()
        for _near, _unlike, i, j in sorted(found):
            if i not in chosen and j not in used:
                chosen[i] = j
                used.add(j)
        for _near, _unlike, i, j in sorted(found):
            chosen.setdefault(i, j)
        self.pairs = [self.parts[i] for i in chosen]
        for part in self.pairs:
            part.source = self.source.meshes[chosen[part.index]]

    def made_of(self, material):
        """the parts that are of a material of Sword's"""
        return [p for p in self.pairs if p.source.material == material]

    def readers(self, picture):
        """the parts that read a picture"""
        return [p for p in self.pairs if p.texture is not None and p.texture.image == picture]

    def shown(self, parts):
        """those of the parts that the idle shows; all of them where it shows none"""
        return [p for p in parts if not p.hidden] or list(parts)

    def joint(self, name):
        """the number of the first joint of a name"""
        return next(k for k, j in enumerate(self.model.joints) if j.name == name)

    def place(self, part):
        """where the part's material stands in the data"""
        return self.material_at[part.mesh.material]

    def textures(self, material):
        """the places of the picture objects of the material that stands at `material`"""
        return self.chain(self.u32(material + 8), 4)

    def picture_object(self, part):
        """the place of the picture object that lays the part's own picture"""
        return next(t for t in self.textures(self.place(part)) if not self.u32(t + 0x40) & 15)

    def drawn(self, part, uv, shift=(0.0, 0.0)):
        """where points read the part's picture (1: its whole width or height), a motion's shift taken off"""
        t = part.texture
        across, down = t.repeat_s / t.scale[0], t.repeat_t / t.scale[1]
        return np.stack([(uv[:, 0] - t.trans[0] - shift[0]) * across,
                         (uv[:, 1] - t.trans[1] - shift[1]) * down], 1)

    def corners(self, part, shift=(0.0, 0.0)):
        """(triangles, 3, 2): where the part reads its picture"""
        return self.drawn(part, self.look.uv[part.triangles.reshape(-1)].astype(float), shift).reshape(-1, 3, 2)

    def shifts(self, part):
        """the places the motions move the part's picture to"""
        if part.index not in self._shifts:
            at, out = part.texture.trans, {(0.0, 0.0)}
            for motion in range(len(self.model.animations)):
                if self.look.slides(part.mesh, part.number, motion):
                    for frame in range(int(self.look.end(motion)) + 1):
                        moved = self.look.shift(part.mesh, part.number, motion, frame)
                        out.add(tuple(round(moved.get(k, at[k]) - at[k], 3) for k in (0, 1)))
            self._shifts[part.index] = sorted(out)
        return self._shifts[part.index]

    def fit(self, part):
        """((a, b, c, d), miss): Sword's uv is a x + b and c y + d of the place where the part reads its picture"""
        if part.index not in self._fits:
            self._fits[part.index] = self._measure(part)
        return self._fits[part.index]

    def set_fit(self, part, fit=None):
        """a fit known otherwise; None: to be measured anew"""
        self._fits.pop(part.index, None)
        if fit:
            self._fits[part.index] = fit

    def _measure(self, part):
        mesh, points = part.source, self.points
        middles = points[part.triangles].mean(1)
        twin, far = np.zeros(len(middles), int), np.zeros(len(middles))
        for k in range(0, len(middles), 512):
            d = ((middles[k:k + 512, None] - mesh.middles[None]) ** 2).sum(2)
            twin[k:k + 512], far[k:k + 512] = d.argmin(1), np.sqrt(d.min(1))
        near = far < .03
        ours, theirs = part.triangles[near], mesh.triangles[twin[near]]
        d = ((points[ours][:, :, None] - mesh.points[theirs][:, None, :]) ** 2).sum(3)
        theirs = np.take_along_axis(theirs, d.argmin(2), 1)
        drawn, uv = self.drawn(part, self.look.uv[ours.reshape(-1)].astype(float)), mesh.uv[theirs.reshape(-1)]
        out, miss = [], 0
        for x in (0, 1):
            m = np.stack([drawn[:, x], np.ones(len(drawn))], 1)
            z = np.linalg.lstsq(m, uv[:, x], rcond=None)[0]
            for _ in range(3):                           # (coincident triangles matched to their twin are left out)
                e = np.abs(m @ z - uv[:, x])
                good = e <= max(np.percentile(e, 80), 1e-5)
                z = np.linalg.lstsq(m[good], uv[good, x], rcond=None)[0]
            z = np.array([round(z[0] * 1024) / 1024, z[1]])
            miss = max(miss, float(np.percentile(np.abs(m @ z - uv[:, x]), 95)))
            out += [float(z[0]), float(z[1])]
        return tuple(out), miss
