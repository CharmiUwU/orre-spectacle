"""The points of a model as the game's file will hold them.

A display mesh of the game takes points of at most ten kinds of weights, so the importer sorts a material's triangles by their weights and
cuts them into pieces, each with points of its own. It rounds places, normals and weights, and a point of a single joint stands in that
joint's frame. The same is worked out here, number by number, because the soft light of a face (softlight.py) was measured on such files:
with the same points in the same order it comes out the same to the last bit."""
import numpy as np

from surface import FLIP

UNIT, METRE = .1, 10                                # metres in a unit of the files, units of the game in a metre
KINDS = 10                                          # kinds of weights in a display mesh
ORDER = str.maketrans(',:.0123456789', 'abcdefghijklm')     # how the importer's language puts these characters in order


def single(rows):
    """as a file with 32 bit numbers gives them back"""
    return np.asarray(rows).astype(np.float32).astype(float)


def unit(rows, least=1e-12):
    return rows / np.maximum(np.linalg.norm(rows, axis=1, keepdims=True), least)


def total(rows):
    """each row added up from the left"""
    return ((rows[:, 0] + rows[:, 1]) + rows[:, 2]) + rows[:, 3]


class GameMesh:
    """points, normals, uvs (places in the picture), j and w (joints and shares of each point), and the model's point each was made from
    (source); triangles, and for each its row and its number there (part, at)"""

    def __init__(self, p, parts, rows):
        """parts: see parts.py; rows: those of its rows that are wanted"""
        used, number = np.unique(np.concatenate([row.triangles.ravel() for row in rows])), np.zeros(len(p.names), int)
        number[parts.joints] = np.arange(len(parts.joints))
        points = self.place(p, parts.joints, number, used)
        kind, rank = self.kinds()
        source, triangles, part, at, count = [], [], [], [], 0
        for i, row in enumerate(rows):
            corners = np.searchsorted(used, row.triangles)
            order = np.argsort(rank[corners[:, 0]], kind='stable')
            part.append(np.full(len(order), i))
            at.append(order)
            for piece in cut(corners[order], kind):
                mine, first, corner = np.unique(piece, return_index=True, return_inverse=True)
                come = np.argsort(first)            # (a point's number is when it comes first)
                source.append(mine[come])
                triangles.append(np.argsort(come)[corner.reshape(piece.shape)] + count)
                count += len(mine)
        rows = np.concatenate(source)
        self.source, self.triangles, self.part, self.at = used[rows], np.concatenate(triangles), np.concatenate(part), np.concatenate(at)
        self.points, self.uvs, self.j, self.w = points[rows], single(p.uvs[self.source]), self.j[rows], single(self.w[rows] / 100)
        self.normals = single(unit(single(unit(p.normals[self.source] * FLIP, 1e-9))))

    def place(self, p, joints, number, used):
        """the weights of the points and where they stand"""
        place = p.places[joints] * FLIP * UNIT
        world, frame = np.zeros_like(place), np.zeros_like(place)       # (as the file holds it each step is rounded)
        for k, j in enumerate(joints):
            up = p.parents[j]
            if up < 0:
                world[k], frame[k] = place[k], single(place[k] * METRE)
            else:
                world[k] = (place[k] - place[number[up]]) + world[number[up]]
                frame[k] = single(world[k] * METRE - world[number[up]] * METRE) + frame[number[up]]
        whole, shift = self.weigh(number[p.joints[used]], single(p.weights[used]), single(-place) + world)
        points = (single(p.points[used] * FLIP * UNIT) * whole[:, None] + shift) * METRE
        alone, own = self.w[:, 1] == 0, self.j[:, 0]
        points[alone] -= world[own[alone]] * METRE
        points = single(points)
        points[alone] = single(points[alone] + frame[own[alone]])
        return points

    def weigh(self, joints, weights, shift):
        """j and w: each point's joints in their order, and their shares in hundredths. -> what the shares add up to, and how far rounding
        moves the point"""
        for k in range(1, 4):
            for i in range(k):                      # (a joint named twice)
                same = (joints[:, k] == joints[:, i]) & (weights[:, k] > 0) & (weights[:, i] > 0)
                weights[same, i] += weights[same, k]
                weights[same, k] = 0
        whole = total(weights)[:, None]
        share = weights / whole
        moved = sum((shift[joints[:, k]] * weights[:, [k]] / whole for k in range(4)), np.zeros((len(joints), 3)))
        heavy = np.argsort(-share, axis=1, kind='stable')
        joints, rows = np.take_along_axis(joints, heavy, 1), np.take_along_axis(share, heavy, 1)
        exact = rows / total(rows)[:, None] * 100
        shares = np.floor(exact)
        left, most = 100 - shares.sum(1), np.argsort(shares - exact, axis=1, kind='stable')
        for k in range(4):
            shares[np.arange(len(shares)), most[:, k]] += k < left
        order = np.argsort(np.where(shares > 0, joints, len(shift)), axis=1, kind='stable')
        self.j = np.take_along_axis(np.where(shares > 0, joints, -1), order, 1)
        self.w = np.take_along_axis(shares, order, 1)
        return total(share), moved

    def kinds(self):
        """for each point the kind of its weights, and that kind's rank: by the heaviest joint, then by the weights as the importer writes
        them in a line"""
        rows, kind = np.unique(np.concatenate([self.j, self.w.astype(int)], 1), axis=0, return_inverse=True)
        keys = []
        for row in rows.tolist():
            pairs = [(j, share) for j, share in zip(row[:4], row[4:]) if share]
            line = ','.join(f'{j}:{share / 100:g}' for j, share in pairs)
            keys.append((max(pairs, key=lambda pair: pair[1])[0], line.translate(ORDER)))
        rank = np.empty(len(rows), int)
        rank[sorted(range(len(rows)), key=keys.__getitem__)] = np.arange(len(rows))
        return kind.reshape(-1), rank[kind.reshape(-1)]


def cut(corners, kind):
    """a material's triangles in pieces of at most ten kinds of points"""
    first, kinds = 0, set()
    for i, new in enumerate(kind[corners].tolist()):
        more = kinds.union(new)
        if len(more) > KINDS and i > first:
            yield corners[first:i]
            first, more = i, set(new)
        kinds = more
    yield corners[first:]
