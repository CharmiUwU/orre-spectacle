"""What is drawn of a trainer: the joints that are kept, and the triangles in parts that are drawn alike."""
from collections import namedtuple

import numpy as np
from PIL import Image

from glass import clear
from sides import own_side
from textures import open_texture, texture_file
from tools.common import require
from undersides import undersides

KEPT = {'Hips', 'Spine0', 'Spine1', 'Neck', 'Head'} | {side + part for side in 'LR' for part in (
    'Shoulder', 'Arm', 'ForeArm', 'Hand', 'Thigh', 'Leg', 'Foot', 'Toe', 'EffBall')}          # (joints that stay in any case)
Part = namedtuple('Part', 'material picture one_sided how triangles')           # how: 0 solid, 1 cut out, 2 glass


class Parts:
    """names: every joint has one of its own; joints: the numbers of those that are kept, each after the one above it; pictures: by name;
    whole: the materials as the file has them, each with its triangles, its picture (rows, columns, 4 numbers), how each triangle is drawn
    and whether it is shown from its own side only; rows: the same split into parts. What closes a skirt inside may add points to p."""

    def __init__(self, p):
        materials = [m for m in p.materials if m.count and m.alpha > 0]
        self.names = []
        for i, name in enumerate(p.names):
            self.names.append(name if name and name not in self.names else f'node{i}_{name}')
        self.joints = self.kept_joints(p, np.unique(np.concatenate([p.triangles(m).ravel() for m in materials])))
        names = [p.textures[m.texture] if m.texture >= 0 else None for m in materials]
        self.pictures = {name: self.read(p, name) for name in dict.fromkeys(names)}
        pictures = [np.asarray(self.pictures[name]) for name in names]
        faces = undersides(p, [(p.triangles(m)[:, [0, 2, 1]], picture) for m, picture in zip(materials, pictures)])
        kinds = [clear(p, triangles, picture, m.alpha) for triangles, m, picture in zip(faces, materials, pictures)]
        glass = np.concatenate(kinds) == 2
        single = np.concatenate([np.full(len(triangles), not m.both_sides) for triangles, m in zip(faces, materials)])
        own = own_side(p, np.concatenate(faces), single if glass.any() else None, glass)
        ends = np.cumsum([len(triangles) for triangles in faces])[:-1]
        self.whole = list(zip(materials, faces, pictures, kinds, np.split(own, ends)))
        # (Some files say of a whole material that it is seen from one side only. Without glass, what lies back to back stays a part of its
        # own all the same: that is nothing to be seen, but whatever counts the parts counts them so.)
        self.rows = []
        for name, (m, triangles, _, kind, mine) in zip(names, self.whole):
            for how in range(3):
                for one_sided in (False, True):
                    these = (mine == one_sided) & (kind == how)
                    if these.any():
                        self.rows.append(Part(m, name, one_sided or not m.both_sides, how, triangles[these]))

    def kept_joints(self, p, points):
        """the joints these points hang on, those of the body and the balls of its hands, all above them, and the ends of chains"""
        load = np.bincount(p.joints[points].ravel(), p.weights[points].ravel(), len(p.names))
        keep = {i for i, name in enumerate(self.names) if load[i] > 0 or name in KEPT}
        for i in list(keep):
            while i >= 0:
                keep.add(i)
                i = p.parents[i]
        keep |= {i for i, name in enumerate(self.names) if name.endswith('_end') and p.parents[i] in keep}
        return [i for top, up in enumerate(p.parents) if up < 0 for i in p.below(top) if i in keep]

    @staticmethod
    def read(p, name):
        if name is None:
            return Image.new('RGBA', (8, 8), (255,) * 4)
        path = texture_file(p.path.parent, name)
        require(path is not None, f'the picture "{name}" of "{p.path.name}" is missing.')
        return open_texture(path)
