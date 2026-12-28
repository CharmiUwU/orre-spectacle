"""Joints that Sword frees of their parent's scale.

The game here hands a scale down the whole chain: joints that each grow to twice their size grew by the product of them all. Each
joint that Sword frees gets its own scale over its parent's."""
import struct

import numpy as np

import edit
import keys
import rig
import sword_clips

TOLERANCE = .004                       # (of the scale as drawn)
SCALE = 8                              # (kinds of tracks: 8, 9, 10 for the three axes)


def freed(blob, model_name):
    look = rig.Look(blob)
    work, model = edit.Edit(look), look.model
    names = sword_clips.free_of_parent(model_name)
    free = [names.get(j.name, False) for j in model.joints]
    written = {}                                         # (tracks with the same bytes stand in the file once)
    for motion, anim in enumerate(model.animations):
        n = int(round(anim.end()))
        s = rig.curves(model, anim, [x / 2 for x in range(2 * n + 1)])[0]
        nodes = None
        for joint, x in enumerate(model.joints):
            up = x.parent
            if up < 0 or not free[joint] or np.abs(s[up] - 1).max() < .004:
                continue
            nodes = nodes or edit.nodes(work, edit.JOINTS, motion)
            some = np.abs(s[up]) > 1e-4
            own = np.where(some, s[joint] / np.where(some, s[up], 1), s[joint])
            for axis in range(3):
                _write(work, nodes, joint, axis, own[:, axis], np.abs(s[up][:, axis]), x.scale[axis], written)
    return work.build(sort=True) if written else look.blob


def _write(work, nodes, joint, axis, values, weight, rest, written):
    """one axis of a joint's scale: over its old track where the bytes fit, else behind the data; a new track where there was none"""
    node = nodes[joint]
    moved = work.u32(node + 8)
    track = next((f for f in work.chain(work.u32(moved + 8) if moved else 0, 0) if work.data[f + 12] == SCALE + axis), None)
    if track is None and np.abs(values - rest).max() < .002:
        return
    new, form, steep = keys.curve(values, weight, TOLERANCE)
    if track is not None:
        length, at = work.u32(track + 4), work.u32(track + 16)
        if new not in written and len(new) <= length and at not in written.values():
            work.data[at:at + length] = new + bytes(length - len(new))
            written[new] = at
        elif new not in written:
            written[new] = work.add(new)
        work.set(track + 16, written[new])
        work.set(track + 4, len(new))
        work.data[track + 13], work.data[track + 14] = form, steep
        return
    if new not in written:
        written[new] = work.add(new)
    if not moved:
        like = next(work.u32(o + 8) for o in nodes if work.u32(o + 8))
        moved = work.add(work.data[like:like + 8] + bytes(8))
        work.point(node + 8, moved)
    first = work.u32(moved + 8)
    track = work.add(struct.pack('>IIfBBBBI', 0, len(new), 0.0, SCALE + axis, form, steep, 0, 0))
    work.point(moved + 8, track)
    if first:
        work.point(track, first)
    work.point(track + 16, written[new])
