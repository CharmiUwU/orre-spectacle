"""Sword's own giants: how much larger it draws each one, how far it lets it down, and where its red cloud hangs."""
import os
from pathlib import Path
import struct

import numpy as np

import gcfg
import gcloud
import gfpak
import sword
from body import Body
from fb import T
from idle import is_puff
from motions import poses

WAIT = 'ba10_waitA01'
CLOUD_FRAME, SMALLEST = 15, .25         # the frame of the cloud's motion that the giants carry, and the puffs left out of it


def catalogue(name):
    """{national number: {(form, female): model}} by one of Sword's lists of models"""
    data = (Path(os.environ['SWORD_BIN']) / 'pokemon/table' / (name + '.gfbpmcatalog')).read_bytes()
    models = {}
    for entry in T.root(data).vtables(1):
        key = entry.table(0)
        models.setdefault(key.sc(0, 'H'), {}).setdefault((key.sc(1, 'H'), key.sc(2, 'B')), entry.str(1).split('/')[2])
    return models


def _vector(table):
    return [round(table.sc(i, 'f'), 4) for i in range(3)]


def _bones(archive, model):
    """where each bone stands in the first frame of the battle wait, in the model's centimetres"""
    folder = f'bin/pokemon/{model}/'
    bones = sword.read_model(archive.read(f'{folder}mdl/{model}.gfbmdl'))['skeleton']
    moved = {}
    for track in T.root(archive.read(f'{folder}anm/{model}_{WAIT}.gfbanm')).table(1).vtables(0):
        turn = sword._track(track.table(4), track.sc(3, 'B'), 1, lambda b, at: sword.quat(*struct.unpack_from('<3H', b, at)), 6)
        place = sword._track(track.table(6), track.sc(5, 'B'), 1, lambda b, at: struct.unpack_from('<3f', b, at), 12)
        moved[track.str(0)] = turn and turn[0], place and place[0]
    turns, places = [], []
    for i, bone in enumerate(bones):
        turn, place = moved.get(bone['name'], (None, None))
        turn, place, up = turn or gcloud.e2q(bone['rotation']), place or tuple(bone['translation']), bone['parent_index']
        if 0 <= up < len(bones) and up != i:
            place = gcloud.qrot(turns[up], place)
            place = tuple(places[up][k] + place[k] for k in range(3))
            turn = gcloud.qmul(turns[up], turn)
        turns.append(turn)
        places.append(place)
    return {bone['name']: [round(x, 2) for x in place] for bone, place in zip(bones, places)}


def giant(model):
    """what Sword's files say of one giant: times its model's size, centimetres it is let down, the box of its model (min, max),
    the bone its cloud hangs from, how far from it, how large; where that bone, the head and the waist are"""
    archive = gfpak.GFPak(Path(os.environ['SWORD_BIN']) / 'archive/pokemon' / (model + '.gfpak'))
    box, own = T.root(archive.read(f'bin/pokemon/{model}/{model}.gfbpokecfg')), T.root(gcfg.cfg(model))
    cloud, bones = own.table(9), _bones(archive, model)
    size = [round(box.sc(i, 'f'), 2) for i in range(8, 17)]
    return dict(times=size[1] / size[0] * round(own.sc(4, 'f'), 4), down=round(own.sc(8, 'f'), 4), min=size[3:6], max=size[6:9],
                bone=cloud.str(0), off=_vector(cloud.table(1)), cloud=round(cloud.sc(2, 'f'), 4), at=bones[cloud.str(0)],
                head=bones.get('Head'), waist=bones.get('Waist'))


def puffs():
    """the middles of the puffs in the cloud that the giants carry, in metres"""
    world = gcloud.world(CLOUD_FRAME)
    shown = [np.mean(posed['positions'], 0) / 1000 for mesh, posed in zip(gcloud._load()[0]['meshes'], gcloud.cloud_meshes(CLOUD_FRAME))
             if world[mesh['weights'][0][0][0]][2][0] >= SMALLEST]
    return np.array(shown)


def carried(blob, cloud):
    """[joint, x, y, z]: the middle of the ring that a giant carries, seen from the joint it hangs on; None without one.
    cloud: the same puffs around their middle, as puffs() gives them"""
    body = Body(blob)
    model = body.model
    skin, _ = body.skin(body.idle, 0.0)
    own, corners = [], np.zeros(len(body.places), bool)
    for mesh, _, _, (first, last) in body.parts:
        if is_puff(model, mesh):
            corners[first:last] = True
            own.append(skin[first:last].mean(0))
    if len(own) != len(cloud):
        return None
    own = np.array(own)
    joint = int(np.bincount(body.joints[corners][body.weights[corners] > .5]).argmax())
    middle, about = own.mean(0), cloud.mean(0)
    u, s, v = np.linalg.svd((own - middle).T @ (cloud - about))
    side = np.diag([1, 1, np.sign(np.linalg.det(u @ v))])
    times = float(np.trace(np.diag(s) @ side) / ((cloud - about) ** 2).sum())
    middle = middle - times * (u @ side @ v) @ about
    world = poses(model, model.animations[body.idle], [0.0])[0, joint]
    return [joint, *(round(float(x), 4) for x in np.linalg.solve(world[:, :3], middle - world[:, 3]))]
