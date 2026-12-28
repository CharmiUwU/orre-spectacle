"""The rush on an eye sheet that was packed in another way.

A face changes its expression by steps from place to place on a sheet of pictures. The finished look may have a picture in another
place than the look that was converted with the rush, or not at all. So each place is looked up by what the eye shows there."""
from itertools import groupby
import struct

import numpy as np

from keys import number, order, wait
from model import OP_CON, track_value

U, V = 2, 3                             # the kinds of the two tracks that move a picture
BYTE, WORD = 0x66, 0x2E                 # forms of a track's numbers: 64 to one in a byte, 16384 to one in two
SAME = 6                                # two pictures show the same when their colours are so near (of 255)


def textures(look, mesh):
    """the pictures of a mesh"""
    return look.m.materials[mesh.material].textures


def alike(look, mesh, other, twin):
    """do two meshes have the same pictures in the same places, whatever bytes these are packed in?"""
    ours, theirs = textures(look, mesh), textures(other, twin)
    return len(ours) == len(theirs) and all((a.scale, a.trans) == (b.scale, b.trans) and near(look.image(a), other.image(b)) for a, b in zip(ours, theirs))


def near(p, q):
    """one picture, but for what another packing does to a few of its points?"""
    return p.shape == q.shape and (np.abs(p.astype(int) - q.astype(int)).max(2) > 8).mean() <= 1e-3


def places(look, mesh, motion, joint, k, texture):
    """where the k-th mesh of a joint has its picture at each frame of a motion"""
    moved = [t.aobj for t in motion.materials[joint][k].texanims if t.tex_id == texture and t.aobj][0]
    rest, tracks = textures(look, mesh)[0].trans[:2], {track.kind: track for track in moved.tracks}
    frames = range(int(round(motion.end())) + 1)
    at = np.stack([[track_value(tracks[kind], float(f)) for f in frames] if kind in tracks else [still] * len(frames)
                   for kind, still in zip((U, V), rest)], 1)
    if any(key[0] != OP_CON for track in tracks.values() for key in track.keys):
        # not from picture to picture: the iris moves a little on the eye. Here it stays at rest and looks ahead
        room = np.ptp(np.array([v.uv for v in mesh.verts], float), axis=0).min()
        if np.abs(at - rest).max() > (.25 if room > .5 else .0625):
            raise ValueError('an eye sheet slides')
        at[:] = rest
    return [tuple(place) for place in at.tolist()]


def points(mesh):
    """places on the mesh's picture, some of each triangle, and how much of the picture each of them stands for"""
    uv = np.array([v.uv or (0, 0) for v in mesh.verts], float)
    a, b, c = (uv[corner] for corner in np.array(mesh.tris).reshape(-1, 3).T)
    middle = (a + b + c) / 3
    area = np.abs((b - a)[:, 0] * (c - a)[:, 1] - (b - a)[:, 1] * (c - a)[:, 0]) + 1e-9
    return np.concatenate([middle] + [middle + (corner - middle) * .6 for corner in (a, b, c)]), np.tile(area, 4)


def seen(look, mesh, place, at):
    """the colours at these points of a mesh with its picture moved to a place"""
    picture = look.image(textures(look, mesh)[0]).astype(float)
    height, width = picture.shape[:2]
    u, v = (at - np.array(place)).T
    return picture[np.floor(v * height).astype(int) % height, np.floor(u * width).astype(int) % width, :3]


def steps(look, mesh, spot, other, twin, spot2, motion, texture, held):
    """the places that the twin's picture has in the motion, as places on the look's own sheet, one a frame. spot, spot2: joint
    and number on it of each mesh. An expression that is not on the sheet is left out for up to `held` frames: the last one stays"""
    own = {(0., 0.)}
    for shown in look.m.animations:
        own.update(places(look, mesh, shown, *spot, texture))
    here, (at, weight) = points(mesh)[0], points(twin)
    weight, found, out, missing = weight / weight.sum(), {}, [], 0
    for place in places(other, twin, motion, *spot2, texture):
        if place not in found:
            wanted = seen(other, twin, place, at)
            found[place] = min((float((np.abs(seen(look, mesh, there, here) - wanted).mean(1) * weight).sum()), there) for there in own | {place})
        apart, there = found[place]
        missing = missing + 1 if apart > SAME else 0
        if missing > held:
            raise ValueError('an expression of the rush is not on the eye sheet')
        out.append(there if not missing else out[-1] if out else (0., 0.))
    return out


def track(values):
    """a track that steps from value to value, one a frame -> (its keys, the form of its numbers)"""
    runs = [(value, len(list(same))) for value, same in groupby(values[:-1])]
    small = all(abs(value) < 2 and value * 64 == int(value * 64) for value, _ in runs)
    out = order(OP_CON, len(runs) + 1)
    for value, frames in runs + [(runs[-1][0], 0)]:
        out += (struct.pack('<b', int(value * 64)) if small else number(value, WORD)) + wait(frames)
    return bytes(out), BYTE if small else WORD
