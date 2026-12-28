"""Draws the triangles of a figure, one after the other, with their pictures and a light of the caller's."""
import numpy as np

GLASS = 2


class Canvas:
    """for each dot the colour (0 to 1), how much is there and how near it is; x, y, z: the points of the figure on it"""

    def __init__(self, figure, points, normals, size, view, light):
        self.width, self.height = size
        middle, bottom, tall = view
        scale = self.height / tall
        self.x, self.y = (points[:, 0] - middle) * scale + self.width / 2, self.height - (points[:, 1] - bottom) * scale
        self.z = points[:, 2]
        self.uvs, self.normals, self.light = figure.uvs, normals, light
        self.colour, self.there = np.zeros((self.height, self.width, 3)), np.zeros((self.height, self.width, 1))
        self.depth = np.full((self.height, self.width), -1e9)

    def paint(self, triangles, picture, glass=False):
        """triangles in their order; glass hides nothing and is mixed with what is behind it"""
        xs, ys = self.x[triangles], self.y[triangles]
        left, right = np.maximum(xs.min(1).astype(int), 0), np.minimum(xs.max(1).astype(int) + 1, self.width - 1)
        top, low = np.maximum(ys.min(1).astype(int), 0), np.minimum(ys.max(1).astype(int) + 1, self.height - 1)
        areas = (xs[:, 1] - xs[:, 0]) * (ys[:, 2] - ys[:, 0]) - (xs[:, 2] - xs[:, 0]) * (ys[:, 1] - ys[:, 0])
        rows, columns = picture.shape[:2]
        for i in np.flatnonzero((left <= right) & (top <= low) & (abs(areas) >= 1e-9)):
            (a, b, c), (xa, xb, xc), (ya, yb, yc), area = triangles[i], xs[i], ys[i], areas[i]
            box = np.s_[top[i]:low[i] + 1, left[i]:right[i] + 1]
            px, py = np.arange(left[i], right[i] + 1)[None] + .5, np.arange(top[i], low[i] + 1)[:, None] + .5
            u = ((xb - px) * (yc - py) - (xc - px) * (yb - py)) / area
            v = ((xc - px) * (ya - py) - (xa - px) * (yc - py)) / area
            w = 1 - u - v
            near = u * self.z[a] + v * self.z[b] + w * self.z[c]
            seen = (u >= -1e-6) & (v >= -1e-6) & (w >= -1e-6) & (near > self.depth[box])
            if not seen.any():
                continue
            u, v, w = u[seen][:, None], v[seen][:, None], w[seen][:, None]
            uv = u * self.uvs[a] + v * self.uvs[b] + w * self.uvs[c]
            texel = picture[(uv[:, 1] % 1 * rows).astype(int) % rows, (uv[:, 0] % 1 * columns).astype(int) % columns]
            solid = texel[:, 3] > (3 if glass else 127)
            if not solid.any():
                continue
            seen[seen] = solid
            texel, normal = texel[solid], (u * self.normals[a] + v * self.normals[b] + w * self.normals[c])[solid]
            normal /= np.maximum(np.linalg.norm(normal, axis=-1, keepdims=True), 1e-6)
            lit = self.light(texel[:, :3] / 255, normal)
            if glass:
                own, under = texel[:, 3:] / 255, self.there[box][seen]
                whole = own + under * (1 - own)
                self.colour[box][seen] = (lit * own + self.colour[box][seen] * under * (1 - own)) / whole
                self.there[box][seen] = whole
            else:
                self.depth[box][seen], self.colour[box][seen], self.there[box][seen] = near[seen], lit, 1


def draw(figure, points, normals, size, view, light):
    """(height, width, 4) numbers from 0 to 1: the colour, and how much is there. view: (the middle's x, the lower edge's y, the height) in the units of the
    points, which are seen from +z. light(colours, normals) -> colours. Glass and veils come last, the farthest first."""
    canvas, late = Canvas(figure, points, normals, size, view, light), []
    for triangles, picture, kinds, own_side in figure.parts:
        if own_side.any():                          # these are shown from the side they look to
            a, b, c = (points[triangles[:, k]] for k in range(3))
            e, f = b - a, c - a
            shown = ~own_side | (e[:, 0] * f[:, 1] - e[:, 1] * f[:, 0] > 0)
            triangles, kinds = triangles[shown], kinds[shown]
        canvas.paint(triangles[kinds != GLASS], picture)
        late += [(canvas.z[one].mean(), one, picture) for one in triangles[kinds == GLASS]]
    for _, one, picture in sorted(late, key=lambda row: row[0]):
        canvas.paint(one[None], picture, glass=True)
    return np.concatenate([np.where(canvas.there > 0, canvas.colour, 0), canvas.there], 2)
