"""Ultra Sun's own trainers in the 51 clips of the Z-Moves, tick by tick: every joint of them, and their eyes.

Clips, ticks and the way from the game's 30 frames a second to the 60 ticks of the trainers' file are those of builders/z,
so a mouth opens on the tick on which the body has its accent."""
import struct

import numpy as np

import dance
import guest
import zsource
from zsource import gfmodel, gfmotion, rom3ds

GIRL = 1306                                 # this motion is the girl's, all others are the boy's
EYES = 13                                   # the part of a motion that moves the boy's face picture, the girl's follows it
THROW = 658, 0, 166, 1269                   # the throw of Catastropika runs to its end, as in the trainers' file (z-newest)
SKELETONS = '/a/1/7/4'
HEADS = [('/a/1/7/6', 0), ('/a/1/8/8', 0)]  # the boy's and the girl's


def named(name):
    """zsource leaves fingers and faces out by their names. With a dot before it no joint is left out."""
    return '.' + name if name else name


def clip(archive, number):
    """a motion of the trainers with the eyes that belong to it"""
    parts = rom3ds.parse_mini(archive.get_entry(number))[1]
    motion = gfmotion.read_gfmotion(parts[0])
    motion['bones'] = {named(name): track for name, track in motion['bones'].items()}
    pictures = gfmotion.read_gfmotion(parts[EYES + (number == GIRL)])['uv']
    motion['eyes'] = next(tracks[0][4] for name, tracks in pictures.items() if name.endswith('_face01'))
    return motion


def poses(bones, motion, times):
    """zsource.poses, and how far the picture of the eyes has slid: 0 open, .25 half shut, .5 shut"""
    places, turns = zsource.poses(bones, motion, times)
    places['eyes'] = gfmotion.evaluate_timeline(motion['eyes'], [int(t) for t in times], 0.)
    return places, turns


dance.clip, dance.poses = clip, poses       # (dance.take joins the parts of a clip and gives them the pack's timing)


def table():
    """(motion, ticks) of every clip, in the order of the trainers' file"""
    throws = [THROW if row[:2] == THROW[:2] else row for row in guest.GUESTS]
    dancing = [(dance.motion_id(script), 2 * cut) for _, (script, _, cut, _) in dance.DANCE]
    return dancing + [(motion, end - start) for _, start, end, motion in throws]


def models(raw):
    """the models of a pack, which begins with the names and places of all its files, kind by kind"""
    data = bytes(rom3ds.parse_mini(raw)[1][0])
    count, at, out = struct.unpack_from('<I', data, 4)[0], 24, []
    for _ in range(count):
        entry = struct.unpack_from('<I', data, at)[0]
        out.append(gfmodel.read_gfmodel(data[struct.unpack_from('<I', data, entry + 1 + data[entry])[0]:]))
        at += 4
    return out


class Trainer:
    """the boy (0) or the girl (1)"""

    def __init__(self, who):
        cartridge = zsource.cartridge
        skeleton = models(cartridge.garc(SKELETONS).get_entry(who))[0]['skeleton']
        self.names = [bone['name'] for bone in skeleton]
        at = {name: i for i, name in enumerate(self.names)}
        self.parents = [at.get(bone['parent'], -1) for bone in skeleton]
        self.bones = [dict(bone, name=named(bone['name']), parent=named(bone['parent'])) for bone in skeleton]
        self.motions = cartridge.garc('/a/0/8/7')
        self.rest = self.worlds(*zsource.poses(self.bones, {'bones': {}, 'frames': 1}, np.zeros(1)))[0]
        self.who = who

    def meshes(self):
        """the head as (places, [(joint, weight) ...] of each point, triangles)"""
        archive, entry = HEADS[self.who]
        for model in models(zsource.cartridge.garc(archive).get_entry(entry)):
            own = [bone['name'] for bone in model['skeleton']]
            for mesh in model['meshes']:
                for part in mesh['submeshes']:
                    bound = [[(own[joint] if joint < len(own) else 'Head', weight) for joint, weight in point] for point in part['weights']]
                    yield np.asarray(part['positions'], float)[:, :3], bound, np.asarray(part['triangles'], int)

    def worlds(self, places, turns):
        """[tick, joint, 4, 4]"""
        out = np.zeros((len(places[self.bones[0]['name']]), len(self.bones), 4, 4))
        out[:, :, 3, 3] = 1
        for i, bone in enumerate(self.bones):
            out[:, i, :3, :3], out[:, i, :3, 3] = turns[bone['name']], places[bone['name']]
        return out

    def dance(self, motion, ticks):
        """the joints of every tick and how far the eyes are shut"""
        places, turns = dance.take(self.bones, self.motions, motion, ticks)
        return self.worlds(places, turns), np.asarray(places['eyes'])
