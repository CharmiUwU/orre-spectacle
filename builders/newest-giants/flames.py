"""Centiskorch's burning whiskers.

In Sword a thin rod with three toothed blades marks where the flame shows (its two pictures are added, and what is weaker than a
bound falls away); a wide tube round it only lends the colour. The game here has no such mark: the tube is drawn itself, drawn in
to the width that Sword's flame has there."""
import struct

import numpy as np

import colours
import replace
import swordfix

ROD = .12                              # (the rod reads this much of the mark's picture, from its left edge)


def strength(source, n, u, v):
    """how strong the fire burns, 0..1: two pictures added, thinned by the third one's opacity, that one's red on top"""
    first, second = (colours.sample((source.plain.rgba(n, k) / 255.).astype(np.float32), u, v, (0, 0))[:, 0] for k in ('Blend0Tex', 'Blend1Tex'))
    still = colours.sample((source.plain.rgba(n, 'LerpTex') / 255.).astype(np.float32), u, v, (1, 1))
    return np.clip(np.minimum(1, np.minimum(1, first + second) * (1 - still[:, 3])) + still[:, 0], 0, 1)


def _paint(giant, picture):
    """the tube's picture: from the outer colour to the inner one by the fire's strength"""
    part, image = giant.readers(picture)[0], giant.model.images[picture]
    n, (box, _miss) = part.source.material, giant.fit(part)
    u, v = np.meshgrid(colours.across(box, image.width), colours.down(box, image.height))
    s, own = strength(giant.source, n, u.ravel(), v.ravel())[:, None], giant.source.info.mats[n]['colours']
    rgb = np.array(own['BaseColor0'][:3]) * (1 - s) + np.array(own['LayerColor0'][:3]) * s
    new = swordfix.enc(rgb.reshape(u.shape + (3,)).astype(np.float32), np.ones(u.shape, np.float32))
    replace.change(giant, picture, new, np.ones(u.shape, bool))


class _Flame:
    """the mark of a flame: its axis, and how far the flame stands out from it"""

    def __init__(self, source, mesh):
        ways = mesh.uv[mesh.triangles][:, :, 0].max(1)
        rod = mesh.points[np.unique(mesh.triangles[ways <= ROD])]
        self.way = np.linalg.svd(rod - rod.mean(0), full_matrices=False)[2][0]
        t = rod @ self.way
        steps = np.linspace(t.min(), t.max(), 25)
        rings = [(t >= a) & (t <= b) for a, b in zip(steps[:-1], steps[1:])]
        self.along = np.array([t[r].mean() for r in rings if r.any()])
        self.middle = np.array([rod[r].mean(0) for r in rings if r.any()])
        blades = mesh.triangles[ways > ROD]
        corners, some = mesh.points[blades], np.random.default_rng(0).dirichlet((1, 1, 1), 600)
        points = np.einsum('kc,tcx->tkx', some, corners).reshape(-1, 3)
        uv = np.einsum('kc,tcx->tkx', some, mesh.uv[blades]).reshape(-1, 2)
        size = np.linalg.norm(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]), axis=1) / 2
        self.area = np.repeat(size / len(some), len(some))
        mark = sum(self._nearest(source.plain.rgba(mesh.material, k) / 255., uv) for k in ('Mask0Texture', 'Mask1Texture'))
        self.burns = mark >= source.info.mats[mesh.material]['values']['DiscardValuie']
        self.at, self.half = points @ self.way, (t.max() - t.min()) / 16
        far = np.linalg.norm(points - self.axis(self.at), axis=1)
        widths = [self._over(x, 1) / max(far[np.abs(self.at - x) < self.half].max(), 1e-6)
                  for x in np.linspace(t.min() + self.half, t.max() - 3 * self.half, 9)]
        self.blades = max(1, round(float(np.median(widths))))

    @staticmethod
    def _nearest(a, uv):
        h, w = a.shape[:2]
        return a[np.floor((uv[:, 1] % 1) * h).astype(int) % h, np.floor((uv[:, 0] % 1) * w).astype(int) % w][:, 0]

    def axis(self, s):
        """the axis' points, straight on past its ends"""
        first, last = self.along[0], self.along[-1]
        past = np.where(s < first, s - first, np.where(s > last, s - last, 0))
        return np.stack([np.interp(s, self.along, self.middle[:, c]) + past * self.way[c] for c in range(3)], 1)

    def _over(self, x, share):
        """the blades' area over a stretch round x, by its length"""
        return (self.area * (np.clip(1 - np.abs(self.at - x) / self.half, 0, None) * share)).sum() / self.half

    def width(self, x):
        """how far the flame stands out from its axis: its area over a stretch, by the number of its blades"""
        return float(self._over(x, self.burns) / self.blades)


def _joints_of_points(giant, part):
    """{place of a point in the data: the joints it hangs on, [(joint, weight)]}"""
    reader, out = giant.look.reader, {}
    u32, u16 = reader.u32, reader.u16
    drawn = giant.chain(u32(giant.joint_at[part.mesh.joint] + 0x10), 4)[part.number]
    for polygons in giant.chain(u32(drawn + 12), 4):
        layout, groups, row = reader.vertex_layout(u32(polygons + 8)), [], u32(polygons + 0x14)
        points = next(a['ptr'] for a in layout if a['attr'] == 9)
        while u32(row):
            at, joints = u32(row), []
            while u32(at):
                joints.append((reader.joint_at[u32(at)], reader.f32(at + 4)))
                at += 8
            groups.append(joints)
            row += 4
        at = u32(polygons + 0x10)
        end = at + u16(polygons + 0xE) * 32
        while at < end and reader.d[at]:
            count, at = u16(at + 1), at + 3
            for _ in range(count):
                group = 0
                for a in layout:
                    if a['type'] == 1:
                        group = reader.d[at] // 3 if a['attr'] == 0 else group
                        at += 1
                    elif a['type'] == 3:
                        if a['attr'] == 9:
                            point = points + 12 * u16(at)
                        at += 2
                out[point] = groups[group]
    return out


def _move(giant, part, to):
    """a part's points to new places, given where the body rests"""
    a, b = part.span
    old = giant.look.points[a:b]
    for place, joints in _joints_of_points(giant, part).items():
        point = np.array(struct.unpack_from('>3f', giant.look.reader.d, place))
        alone = len(joints) == 1 and joints[0][1] >= 1 - 1.2e-7
        if alone:                                        # (it is kept in its joint's space)
            bind = np.array(giant.model.joints[joints[0][0]].inv_bind, float).reshape(3, 4)
            point = (np.linalg.inv(np.vstack([bind, [0, 0, 0, 1]])) @ np.append(point, 1))[:3]
        new = to[((old - point) ** 2).sum(1).argmin()]
        struct.pack_into('>3f', giant.data, place, *(bind[:, :3] @ new + bind[:, 3] if alone else new))
    giant.points[a:b] = to


def narrow(giant, materials):
    """the tubes of these materials drawn in to Sword's flames, in the colours of the fire"""
    parts = [p for p in giant.pairs if p.source.material in materials]
    for picture in sorted({p.texture.image for p in parts}):
        _paint(giant, picture)
    marks = [m for m in giant.source.meshes if m.material.startswith('FireMask')]

    def middle(mesh):
        return (mesh.points.min(0) + mesh.points.max(0)) / 2
    for part in parts:
        flame = _Flame(giant.source, min(marks, key=lambda m: np.linalg.norm(middle(m) - middle(part.source))))
        points = giant.points[part.span[0]:part.span[1]]
        s = points @ flame.way
        axis = flame.axis(s)
        far = np.linalg.norm(points - axis, axis=1)
        # three blades of length w cover .83 w on either side of the axis, seen from all round; a tube whose rings are two
        # points each, set crosswise, .62 of their distance
        wide = np.array([flame.width(x) * 1.34 for x in s])
        share = np.where(far > 1e-3, np.minimum(1.0, wide / np.maximum(far, 1e-3)), 1.0)
        _move(giant, part, axis + (points - axis) * share[:, None])
