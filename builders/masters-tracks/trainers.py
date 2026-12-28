"""Sword's own trainers: the joints of their heads in the motions of a battle, tick by tick, and the shape of the heads."""
from pathlib import Path
import os
import struct

import numpy as np

import gfpak
import sword
from fb import T
from scene.max_ball import sample_clip
from scene.max_scene import motion

# the boy and the girl the player can be: how their motions are called, and what their heads are put together from
# (without the eyes one would look through their holes at the hair behind and count it as mouth)
HEROES = {'p1': ('pc0001_00', ('p1_face01', 'p1_lns0000_00_contactLens', 'p1_hrs0000_00_default')),
          'p2': ('pc0002_00', ('p2_face01', 'p2_lns0000_00_contactLens', 'p2_hrs0001_00_defaultBobD'))}


def folder():
    return Path(os.environ['SWORD_BIN']) / 'archive/chara/data'


class Archive(gfpak.GFPak):
    """a trainer's archive; its files are found by their bare names"""

    def __init__(self, path):
        super().__init__(path)
        folders, _, _, at = struct.unpack_from('<IQQQ', self.data, 20)
        self.places = {}
        for _ in range(folders):
            count = struct.unpack_from('<I', self.data, at + 8)[0]
            self.places.update(struct.iter_unpack('<QI4x', self.data[at + 16:at + 16 + 16 * count]))
            at += 16 + 16 * count

    def file(self, name):
        key = gfpak.fnv1a64(name)
        if key not in self.places:
            raise ValueError(f'Sword has no {name} where it is expected. The edition with its update is needed.')
        return self.read_index(self.places[key])


def skeleton(data):
    return [dict(name=bone.str(0), type=bone.sc(1, 'I'), parent_index=bone.sc(2, 'i', -1), scale=bone.scs(5, '3f', (1., 1., 1.)),
                 rotation=bone.scs(6, '3f', (0., 0., 0.)), translation=bone.scs(7, '3f', (0., 0., 0.))) for bone in T.root(data).vtables(9)]


class Trainer:
    """one trainer, `name` as the model is called; `motions`: 1 or 2, the first or the second archive of motions"""

    def __init__(self, name, motions=1):
        self.name, hero = name, name in HEROES
        self.folder = folder() / (f'pc/{name}' if hero else 'tr')
        self.short = HEROES[name][0] if hero else name[:9]
        self.motions = Archive(self.folder / 'anm' / f'{name}_{"base" if hero else self.short}_battle0{motions}.gfpak')
        self.bones = skeleton(self.model(name + '_base', self.short + '_base') if hero else self.model(name, self.short))
        self.names = [bone['name'] for bone in self.bones]
        self.parents = [bone['parent_index'] for bone in self.bones]
        self.rest = self.worlds(dict(frames=1, joints={}))[0]

    def model(self, archive, file):
        return Archive(self.folder / 'mdl' / (archive + '.gfpak')).file(file + '.gfbmdl')

    def meshes(self):
        """the head as (places, [(joint, weight) ...] of each point, triangles)"""
        for data in [self.model(name, name) for name in HEROES[self.name][1]] if self.name in HEROES else [self.model(self.name, self.short)]:
            model = sword.read_model(data)
            names = [bone['name'] for bone in model['skeleton']]
            for mesh in model['meshes']:
                bound = [[(names[joint], weight) for joint, weight in point] for point in mesh['weights']]
                yield np.asarray(mesh['positions'], float), bound, np.asarray(mesh['triangles'], int)

    def worlds(self, clip):
        """[tick, joint, 4, 4]"""
        return sample_clip(dict(skeleton=self.bones), clip)

    def clip(self, name):
        out = motion(self.motions.file(f'{self.short}_{name}.gfbanm'))
        if out['fps'] != 60:
            raise ValueError(f'{self.name} moves at {out["fps"]} frames a second in {name}')
        return self.worlds(out)


def speakers():
    """every trainer with motions for a battle, as (name, archive)"""
    found = [path.stem for path in sorted((folder() / 'tr/anm').glob('*_battle0[12].gfpak'))]
    return [(name[:-len('_tr0000_00_battle01')], int(name[-1])) for name in found]
