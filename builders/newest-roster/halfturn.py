"""Even turns between two frames.

The game shows a motion at every half frame too, and there it goes half way from angle to angle. Where the middle one of a
joint's three angles is near a right angle, that is not half way in the turn: an arm or a tail jumps for one picture. The
angles of such joints become curves through the true half way turn; whole frames stay as they are."""
import struct

import numpy as np

import hsd_read
import measure
from archive import Archive
from keys import through
from motions import poses, tracks
from turns import angles, apart, halfway, quaternions

OFF, FAR = 1.5, .01                     # a joint is changed when its turn is off by so many degrees and that moves something so far, over the body's size
SMALL = .25                             # frames less off than this keep the angles half way
OVER = 150                              # nearly right round from one frame to the next: half way of that is anywhere
WEIGHT = 3.                             # near a right angle the errors of all three angles add up


def reach(model, world):
    """how far the farthest joint below each joint is from it, over the body's size"""
    at, far = world[:, :, 3], np.zeros(len(model.joints))
    for j in range(len(far)):
        up = model.joints[j].parent
        while up >= 0:
            far[up] = max(far[up], float(np.linalg.norm(at[j] - at[up])))
            up = model.joints[up].parent
    return far / max(1e-9, float(np.linalg.norm(at.max(0) - at.min(0))))


def halves(motion):
    return [k / 2 for k in range(2 * int(round(motion.end())) + 1)]


def uneven(turn):
    """(true half way turns, how many degrees each joint is off there)"""
    middle = halfway(turn[:, ::2])
    off = apart(turn[:, 1::2], middle)
    off[apart(turn[:, :-2:2], turn[:, 2::2]) > OVER] = 0
    return middle, off


def same(before, after, changed):
    """whole frames, places, sizes and every other joint are as they were, the changed joints half way"""
    for i, (a, b) in enumerate(zip(before.animations, after.animations)):
        frames = halves(a)
        size, angle, place = tracks(before, a, frames)
        size2, angle2, place2 = tracks(after, b, frames)
        if a.end() != b.end() or np.abs(size - size2).max() >= 1e-6 or np.abs(place - place2).max() >= 1e-6:
            return False
        turn, turn2 = quaternions(angle), quaternions(angle2)
        for j, joint in enumerate(before.joints):
            if (i, joint.name) not in changed:
                if np.abs(angle[j] - angle2[j]).max() >= 1e-6:
                    return False
                continue
            off = apart(turn2[j, 1::2], halfway(turn[j:j + 1, ::2])[0])
            off[apart(turn[j, :-2:2], turn[j, 2::2]) > OVER] = 0
            if apart(turn[j, ::2], turn2[j, ::2]).max() >= .5 or off.max() >= .9:
                return False
    return True


def even(blob):
    """the model with even turns; as it was when nothing is off or it cannot be done"""
    model = hsd_read.Reader(measure.split(blob)[0]).read(False)
    first = next((m for m in model.animations if m.joints), None)
    if first is None:
        return blob
    far = reach(model, poses(model, first, [0.0])[0])
    archive, changed = Archive(blob), set()
    for i, motion in enumerate(model.animations):
        if not motion.joints or motion.end() < 2:
            continue
        angle = tracks(model, motion, halves(motion))[1]
        middle, off = uneven(quaternions(angle))
        most, nodes = off.max(1), None
        for j in np.flatnonzero((most > OFF) & (np.radians(most) * far > FAR)):
            curve = angle[j].copy()
            for k in np.flatnonzero(off[j] > SMALL):
                curve[2 * k + 1] = angles(middle[j][k], (curve[2 * k] + curve[2 * k + 2]) / 2)
            if float(apart(quaternions(curve[1::2]), middle[j]).max()) > .5:
                continue
            if nodes is None:
                nodes = archive.nodes(i)
                like = next(node[1] for node in nodes if node[1])
            for c in range(3):
                track = nodes[j][2].get(1 + c)
                if track is None and np.abs(curve[:, c] - angle[j, 0, c]).max() < .004:
                    continue
                if track is not None and struct.unpack_from('>f', archive.data, track + 8)[0]:
                    return blob                             # (a track that starts later)
                write(archive, nodes, nodes[j], 1 + c, *through(curve[:, c], WEIGHT), like)
            changed.add((i, model.joints[j].name))
    if not changed:
        return blob
    archive.links = sorted(archive.links)
    new = archive.file(32)
    return new if same(model, hsd_read.Reader(measure.split(new)[0]).read(False), changed) else blob


def write(archive, nodes, node, kind, keys, form, slope, like):
    """a joint's new track, over its old keys where it fits and nobody else uses them"""
    track = node[2].get(kind)
    if track is not None:
        size, at = archive.u32(track + 4), archive.u32(track + 16)
        users = sum(archive.u32(t + 16) == at for other in nodes for t in other[2].values())
        if len(keys) <= size and users == 1:
            archive.data[at:at + size] = keys + bytes(size - len(keys))
        else:
            at = archive.add(keys)
    else:
        at = archive.add(keys)
        if not node[1]:
            archive.move(node, like)
    archive.put(node, kind, at, len(keys), form, slope)
