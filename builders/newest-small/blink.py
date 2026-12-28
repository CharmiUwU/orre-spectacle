"""A look's eyes in the game it comes from: Scarlet, Legends: Arceus or Legends: Z-A. Which bones that game's own blink moves and
where they are when the eye is shut, and which parts of the model its blink, its sleep and its rest show."""
import os
from pathlib import Path
import re

import numpy as np

from fb import T
import gfpak
import trinity
import trpfs
import visibility

LID = re.compile('lid|mabuta|lash', re.I)
EYE = re.compile('lid|mabuta|lash|brow|eyeball', re.I)
PART = re.compile('eye|lid|lash|brow|pupil|mabuta|iris|highlight', re.I)
SCALE = .1                  # ten of the source's centimetres are one unit of a battle
FOLDERS = {'scarlet': 'pokemon/data', 'za': 'ik_pokemon/data'}
_open = {}


def archive(game, model):
    """the file that holds the model's files, or, where all share one, the list of what is in it"""
    root = Path(os.environ['ROM_' + game])
    if game in FOLDERS:
        return root / 'arc/data.trpfd'
    return root / 'bin/archive/pokemon' / (model + '.gfpak')


def reader(game, model):
    """a function that reads one of the model's files by its name; None when the game has no such file"""
    if game in FOLDERS:
        if game not in _open:
            _open[game] = trpfs.FS(archive(game, model).parent)
        folder = f'{FOLDERS[game]}/{model[:6]}/{model}/'
        _open[game].cache.clear()
        return lambda name: _open[game].read(folder + name)
    pack = gfpak.GFPak(archive(game, model))
    folder = 'bin/pokemon/' + (f'{model[:6]}/' if game == 'arceus' else '') + model
    return lambda name: pack.read(f"{folder}/{'anm' if name.endswith(('.tranm', '.tracm', '.gfbanm')) else 'mdl'}/{name}")


def quaternion(turn):
    cx, cy, cz = [np.cos(turn[..., i] / 2) for i in range(3)]
    sx, sy, sz = [np.sin(turn[..., i] / 2) for i in range(3)]
    return np.stack([sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz - sx * sy * cz, cx * cy * cz + sx * sy * sz], -1)


def apart(a, b, unit):
    """how far two poses of a joint are apart (size, turn, place); unit: the model's own length for a place"""
    turned = 2 * np.arccos(np.clip(np.abs((quaternion(a[..., 3:6]) * quaternion(b[..., 3:6])).sum(-1)), 0, 1))
    return turned / .35 + np.linalg.norm(a[..., 6:9] - b[..., 6:9], axis=-1) / unit + np.abs(a[..., :3] - b[..., :3]).max(-1) / .3


class Source:
    """What a game has of one model's eyes.

    bones     names of the eyes' bones that the blink moves
    shut      their poses (size, turn, place) in the middle of the time in which they are farthest from the open eye
    frame     that frame; None when the blink moves no bone of the eyes
    blink     {part: shown, one a frame}
    asleep    {part: shown} in the middle of its sleep
    rest      {part: shown} at the start of its wait
    changing  the parts of the eyes that these do not all show alike"""

    def __init__(self, game, model):
        self.model = model
        self.read = reader(game, model)
        if not self.read(model + '.trmdl'):
            raise ValueError(f'the {game} files have no such model; the game and its newest update are needed')
        # (motions come in sets, for the ground, the air and the water; those of the eyes alone are 08, 28 and 18)
        self.set = next((s for s in ('08', '28', '18') if self.read(f'{model}_{s}000_eye01.tranm')), None)
        self.blink = self.parts(self.set + '000_eye01') if self.set else {}
        sleeps = {n: self.parts(n) for n in ('00281_sleep01_loop', '00280_sleep01_start', '20281_sleep01_loop', '10281_sleep01_loop',
                                             '30281_sleep01_loop')}
        rests = {n: self.parts(n) for n in ('00000_defaultwait01_loop', '20000_defaultwait01_loop')}
        self.asleep = {part: bool(x[len(x) // 2]) for part, x in sleeps[('20' if self.set == '28' else '00') + '281_sleep01_loop'].items()}
        order = list(rests.values())
        self.rest = {part: x[0] for part, x in (order[self.set == '28'] or order[self.set != '28']).items()}
        seen = {}
        for shown in (*sleeps.values(), *rests.values()):
            for part, x in shown.items():
                seen.setdefault(part, set()).update((x[0], x[len(x) // 2], x[-1]))
        for part, x in self.blink.items():
            seen.setdefault(part, set()).update(x)
        self.changing = sorted(part for part, x in seen.items() if len(x) > 1 and (PART.search(part) or self.swaps(part)))
        self.bones, self.shut, self.frame = [], None, None
        self.lids()

    def parts(self, clip):
        """{part: shown, one a frame}: what a motion shows; nothing when the model has no such motion"""
        data = self.read(f'{self.model}_{clip}.tracm')
        return visibility.tracm(data)[0] if data else {}

    def swaps(self, part):
        """the blink shows this part for some of its time"""
        return len(set(self.blink.get(part, ()))) > 1

    def skeleton(self):
        return trinity.read_skeleton(self.read(T.root(self.read(self.model + '.trmdl')).table(2).str(0)))

    def meshes(self):
        mesh = T.root(self.read(self.model + '.trmdl')).vtables(1)[0].str(0)
        return trinity.read_meshes(self.read(mesh), self.read(T.root(self.read(mesh)).str(2)), self.skeleton()[1])

    def poses(self, clip, wanted=lambda name, tracks: True):
        """{bone: its pose at each frame of a motion}, places in the battle's units"""
        motion = trinity.read_motion(self.read(f'{self.model}_{clip}.tranm'), unit=trinity.CM)
        rest = {b['name']: (*b['scale'], *b['rotation'], *b['translation']) for b in self.skeleton()[0]}
        found = {}
        for name, bone in motion['bones'].items():
            tracks = bone['tracks']
            if not wanted(name, tracks):
                continue
            still = rest.get(name, (1, 1, 1, 0, 0, 0, 0, 0, 0))
            pose = np.array([[t[min(f, len(t) - 1)][1] if t else still[c] for c, t in enumerate(tracks)]
                             for f in range(motion['frames'] + 1)], float)
            pose[:, 6:] *= SCALE
            found[name] = pose
        return found

    def lids(self):
        def moving(name, tracks):
            return EYE.search(name) and any(len({round(key[1], 4) for key in t}) > 1 for t in tracks if t)
        found = self.poses(self.set + '000_eye01', moving) if self.set else {}
        if not found:
            return
        self.bones = list(found)
        poses = np.stack(list(found.values()))
        lids = [i for i, name in enumerate(self.bones) if LID.search(name)] or list(range(len(self.bones)))
        unit = max(1e-6, float(np.linalg.norm(poses[lids][:, :, 6:9] - poses[lids][:, :1, 6:9], axis=-1).max()))
        away = sum(apart(poses[i], poses[i, :1], unit) for i in lids)
        far = np.nonzero(away >= .85 * away.max())[0]
        self.frame = int(far[0] + far[-1] + 1) // 2
        self.shut = poses[:, self.frame]

    def blinking(self):
        """{part: shown} while the blink is shut: at the lids' shut frame, or in the middle of the time in which it shows other parts
        than at first"""
        if not self.blink:
            return {}

        def at(x, frame):
            return x[min(frame, len(x) - 1)]
        frame = self.frame
        if frame is None:
            changed = [f for f in range(max(map(len, self.blink.values()))) if any(at(x, f) != x[0] for x in self.blink.values())]
            frame = (changed[0] + changed[-1]) // 2 if changed else 0
        return {part: at(x, frame) for part, x in self.blink.items()}
