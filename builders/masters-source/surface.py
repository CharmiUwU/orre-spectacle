"""Triangles as a surface: where they look, how large they are, and where a straight way meets them."""
import numpy as np

FLIP = np.array([1, 1, -1.])                        # the files look along -z and are left-handed: z is mirrored


class Surface:
    """Rows of triangles: a corner of each and the two sides that begin there, where it looks, twice its area, and its middle."""

    def __init__(self, points, triangles):
        self.corners = a, b, c = [points[triangles[:, k]] for k in range(3)]
        self.side, self.other = b - a, c - a
        across = np.cross(self.side, self.other)
        self.size = np.linalg.norm(across, axis=1)
        self.looks = across / np.maximum(self.size, 1e-9)[:, None]
        self.middle = (a + b + c) / 3

    def reach(self):
        """how far the corners lie from the middle"""
        return np.sqrt(np.maximum.reduce([((corner - self.middle) ** 2).sum(1) for corner in self.corners]))

    def spots(self, i):
        """the middle of one triangle, and a place near each corner"""
        return [self.middle[i], *(corner[i] * .8 + self.middle[i] * .2 for corner in self.corners)]

    def meets(self, start, way, rows, beside, near, far=np.inf):
        """The way from start through these rows: how far it is to each triangle that it meets between near and far. A triangle still
        counts that is missed by a small share of its sides (beside)."""
        side, other, start = self.side[rows], self.other[rows], start - self.corners[0][rows]
        h = np.cross(way, other)
        turn = (side * h).sum(1)
        turn = np.where(np.abs(turn) < 1e-9, 1e-9, turn)
        x = (start * h).sum(1) / turn
        some = (x > -beside) & (x < 1 + 2 * beside)
        h, x, turn = np.cross(start[some], side[some]), x[some], turn[some]
        y, gap = h @ way / turn, (other[some] * h).sum(1) / turn
        return gap[(y > -beside) & (x + y < 1 + beside) & (gap > near) & (gap < far)]
