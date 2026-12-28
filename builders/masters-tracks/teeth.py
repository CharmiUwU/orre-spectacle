"""How much of an open mouth is teeth and how much its dark inside, counted from the front on the heads of the games' own trainers.

The way of the lips alone does not tell it: these trainers' upper teeth go up with the lip."""
import ctypes
import os
from pathlib import Path
import subprocess

import numpy as np

MOUTH = ('UpperJaw LowerJaw UpperLip LowerLip LUpperLipA RUpperLipA LLowerLipA RLowerLipA LSideLip RSideLip Tongue Mouth '
         'Head').split()                      # (the back of the mouth hangs on the head itself)
TEETH = 'UpperTeeth', 'LowerTeeth'
WIDTH, HEIGHT, TALL = 720, 660, 2.2           # the picture in pixels, and its height in widths of the mouth


def compiled(folder):
    """seen.c as a library in this folder"""
    target = Path(folder) / 'seen.so'
    subprocess.run(['cc', '-O2', '-shared', '-fPIC', '-o', target, Path(__file__).with_name('seen.c'), '-lm'], check=True)
    os.environ['SEEN'] = str(target)


def pointer(array):
    return array.ctypes.data_as(ctypes.c_void_p)


class Head:
    """the head of a trainer (dances.Trainer or trainers.Trainer) seen from the front, the mouth in the middle; hands and collars are left out"""

    def __init__(self, trainer):
        self.library, self.rest = ctypes.CDLL(os.environ['SEEN']), trainer.rest
        at = {name: i for i, name in enumerate(trainer.names)}
        self.head = at['Head']
        points, joints, weights, triangles, count = [], [], [], [], 0
        for places, bound, corners in trainer.meshes():
            j, w = np.zeros((len(places), 4), int), np.zeros((len(places), 4))
            for i, row in enumerate(bound):
                for k, (joint, weight) in enumerate(sorted(row, key=lambda pair: -pair[1])[:4]):
                    j[i, k], w[i, k] = at.get(joint, self.head), weight
            points.append(places)
            joints.append(j)
            weights.append(w / np.maximum(w.sum(1, keepdims=True), 1e-9))
            triangles.append(corners + count)
            count += len(places)
        self.points, self.joints, self.weights, triangles = map(np.concatenate, (points, joints, weights, triangles))
        main = self.joints[np.arange(count), self.weights.argmax(1)]
        on_head = np.zeros(len(at), bool)
        for i, up in enumerate(trainer.parents):              # (a joint comes after the one it hangs on)
            on_head[i] = i == self.head or up >= 0 and on_head[up]
        self.triangles = np.ascontiguousarray(triangles[on_head[main[triangles]].all(1)], 'i4')
        corners = main[self.triangles]
        tooth, deep = (np.isin(corners, [at[name] for name in names if name in at]).sum(1) >= 2 for names in (TEETH, MOUTH))
        left, right = (trainer.rest[at[name]][:3, 3] for name in ('LSideLip', 'RSideLip'))
        self.middle, self.wide = (left + right) / 2, np.linalg.norm(left - right)
        self.scale = HEIGHT / (self.wide * TALL)
        self.back = np.linalg.inv(trainer.rest)
        self.depth, self.seen = np.empty((HEIGHT, WIDTH), 'f4'), np.empty((HEIGHT, WIDTH), 'i4')
        skin = self.look(self.points)
        deep[np.unique(skin[skin >= 0])] = False              # what is seen of a shut mouth is skin
        self.kind = np.concatenate([np.where(tooth, 2, np.where(deep, 1, 0)), [0]])      # (the last one: no triangle at all)

    def look(self, points):
        q = points - self.middle
        q = np.stack([q[:, 0] * self.scale + WIDTH / 2, HEIGHT / 2 - q[:, 1] * self.scale, q[:, 2]], 1)
        self.library.look(len(self.triangles), pointer(self.triangles), pointer(q), WIDTH, HEIGHT, pointer(self.depth), pointer(self.seen))
        return self.seen

    def count(self, world):
        """opening and teeth in squares of the mouth's width, and how wide the opening is, with the joints as in world"""
        move = np.einsum('ij,njk,nkl->nil', self.rest[self.head] @ np.linalg.inv(world[self.head]), world, self.back)
        q = np.einsum('nk,nkij->nij', self.weights, move[self.joints])
        kind, size = self.kind[self.look(np.einsum('nij,nj->ni', q[:, :3, :3], self.points) + q[:, :3, 3])], self.scale * self.wide
        teeth, both = (kind == 2).sum(), (kind > 0).sum()
        return both / size ** 2, teeth / max(1, both) * (both / size ** 2), ((kind > 0).sum(0) > 1).sum() / size

    def clip(self, worlds):
        """[tick, 3]: every second tick is counted, what lies between is the middle"""
        ticks = sorted({*range(0, len(worlds), 2), len(worlds) - 1})
        counted = np.array([self.count(worlds[t]) for t in ticks])
        return np.stack([np.interp(np.arange(len(worlds)), ticks, column) for column in counted.T], 1).astype('f4')
