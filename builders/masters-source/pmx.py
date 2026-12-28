"""Reads a trainer's .pmx file as it is: points with their weights, joints at rest, materials. Nothing is moved here."""
from dataclasses import dataclass
from pathlib import Path
import struct
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.common import require

NUMBER = {1: 'b', 2: 'h', 4: 'i'}                   # signed whole numbers by their size


@dataclass
class Material:
    name: str
    alpha: float                                    # 1: nothing is seen through it
    texture: int                                    # which of the file's pictures, -1: none
    first: int                                      # its corners: a piece of `indices`
    count: int
    both_sides: bool


class PMX:
    def __init__(self, path):
        self.path = Path(path)
        self.raw, self.at = self.path.read_bytes(), 0
        tag, version, length = self.take('4sfB') if len(self.raw) > 17 else (b'', 0, 0)
        require(tag == b'PMX ' and 2 <= version < 2.11 and length == 8, f'"{self.path.name}" is not a PMX model of version 2.')
        try:
            self.read()
        except (IndexError, ValueError, struct.error) as error:
            raise ValueError(f'"{self.path.name}" is damaged.') from error
        del self.raw

    def read(self):
        encoding, more, vertex, picture, _, bone, _, _ = self.take('8B')
        self.encoding = ('utf-16-le', 'utf-8')[encoding]
        for _ in range(4):                          # (title and remarks)
            self.text()
        self.read_points(more, bone)
        corners = self.count()
        self.indices = np.frombuffer(self.raw, f'<u{vertex}', corners, self.at).astype('i8')
        self.at += vertex * corners
        self.textures = [self.text() for _ in range(self.count())]
        self.read_materials(picture)
        self.read_joints(bone)

    def take(self, form):
        form = '<' + form
        values = struct.unpack_from(form, self.raw, self.at)
        self.at += struct.calcsize(form)
        return values

    def count(self):
        number, = self.take('i')
        require(0 <= number <= 4000000, 'a number that cannot be')
        return number

    def text(self):
        size = self.count()
        self.at += size
        return self.raw[self.at - size:self.at].decode(self.encoding).rstrip('\0')

    def read_points(self, more, bone):
        """points, normals, texture places; four joints and shares for each point"""
        count, raw = self.count(), np.frombuffer(self.raw, 'u1')
        head = 32 + 16 * more
        size = {0: bone, 1: 2 * bone + 4, 2: 4 * bone + 16, 3: 2 * bone + 40, 4: 4 * bone + 16}     # what follows, by the kind of weights
        kinds, starts = np.empty(count, int), np.empty(count, int)
        for i in range(count):
            kinds[i], starts[i] = self.raw[self.at + head], self.at
            self.at += head + 1 + size[self.raw[self.at + head]] + 4

        def read(at, many, form):
            width = np.dtype(form).itemsize
            return np.ascontiguousarray(raw[at[:, None] + np.arange(many * width)]).view(form).reshape(len(at), many)
        shape = read(starts, 8, '<f4').astype(float)
        self.points, self.normals, self.uvs = shape[:, :3].copy(), shape[:, 3:6].copy(), shape[:, 6:].copy()
        self.joints, self.weights = np.zeros((count, 4), int), np.zeros((count, 4))
        starts += head + 1
        for kind in np.unique(kinds):
            mine = np.flatnonzero(kinds == kind)
            many = {0: 1, 1: 2, 3: 2}.get(int(kind), 4)
            self.joints[mine, :many] = read(starts[mine], many, f'<i{bone}')
            if many == 1:
                self.weights[mine, 0] = 1
            elif many == 2:
                share = read(starts[mine] + 2 * bone, 1, '<f4').astype(float)
                self.weights[mine, :2] = np.concatenate([share, 1 - share], 1)
            else:
                self.weights[mine] = read(starts[mine] + 4 * bone, 4, '<f4')
        self.joints[self.weights <= 0] = 0
        self.weights = np.maximum(self.weights, 0)
        self.weights /= self.weights.sum(1, keepdims=True)

    def read_materials(self, picture):
        self.materials, first = [], 0
        for _ in range(self.count()):
            name, _ = self.text(), self.text()
            alpha = self.take('4f')[3]
            self.at += 28
            flags, = self.take('B')
            self.at += 20
            texture, = self.take(NUMBER[picture])
            self.at += picture + 1
            shared, = self.take('B')
            self.at += 1 if shared else picture
            self.text()
            count = self.count()
            self.materials.append(Material(name, alpha, texture, first, count, bool(flags & 1)))
            first += count

    def read_joints(self, bone):
        self.names, self.parents, places = [], [], []
        for _ in range(self.count()):
            self.names.append(self.text())
            self.text()
            places.append(self.take('3f'))
            parent, _, flags = self.take(NUMBER[bone] + 'iH')
            self.parents.append(parent)
            self.at += bone if flags & 1 else 12
            if flags & 0x300:
                self.at += bone + 4
            self.at += 12 * bool(flags & 0x400) + 24 * bool(flags & 0x800) + 4 * bool(flags & 0x2000)
            if flags & 0x20:                        # (a chain that reaches for something)
                self.at += bone + 8
                for _ in range(self.count()):
                    self.at += bone
                    self.at += 24 * self.take('B')[0]
        self.places = np.asarray(places)

    def triangles(self, material):
        """a material's triangles as rows of three points"""
        return self.indices[material.first:material.first + material.count].reshape(-1, 3)

    def main(self):
        """for each point the joint it hangs on most"""
        return self.joints[np.arange(len(self.points)), self.weights.argmax(1)]

    def shares(self):
        """how much of each point (row) hangs on each joint (column)"""
        share, rows = np.zeros((len(self.points), len(self.names))), np.arange(len(self.points))
        for k in range(4):
            share[rows, self.joints[:, k]] += self.weights[:, k]
        return share

    def children(self):
        kids = [[] for _ in self.names]
        for j, up in enumerate(self.parents):
            if up >= 0:
                kids[up].append(j)
        return kids

    def below(self, j):
        """a joint and all that hang on it, each before its own"""
        kids, out, wait = self.children(), [], [j]
        while wait:
            out.append(wait.pop())
            wait += reversed(kids[out[-1]])
        return out
