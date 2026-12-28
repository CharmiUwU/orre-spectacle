"""The motions of a finished model: every joint's pose at any frame, as the game itself works it out."""
import numpy as np

from model import (J_ROTX, J_SCAX, J_TRAX, OP_CON, OP_KEY, OP_LIN, track_segments)


def values(track, frames):
    """a track at each of these frames (model.track_value for many frames at once)"""
    start, length, op, a, b, da, db = np.array(track_segments(track), float).T
    t = frames - track.start
    at = np.searchsorted(start + length, t, side='right')
    out = np.full(len(t), b[-1])
    inside = np.flatnonzero(at < len(start))
    k = at[inside]
    start, length, op, a, b, da, db = (x[k] for x in (start, length, op, a, b, da, db))
    t = t[inside] - start
    with np.errstate(divide='ignore', invalid='ignore'):
        s = t / length
        s2, s3 = s * s, s * s * s
        curve = ((2 * s3 - 3 * s2 + 1) * a + (-2 * s3 + 3 * s2) * b + (s3 - 2 * s2 + s) * length * da
                 + (s3 - s2) * length * db)
        line = a + (b - a) * t / length
    held = (t <= 0) | (op == OP_CON) | (op == OP_KEY)
    out[inside] = np.where(held, a, np.where(op == OP_LIN, line, curve))
    return out


def tracks(model, motion, frames):
    """each joint's scale, angles and place at every frame: three arrays (joints, frames, 3)"""
    frames = np.asarray(frames, float)
    shape = len(model.joints), len(frames), 3
    scale, angle, place = np.empty(shape), np.empty(shape), np.empty(shape)
    for j, joint in enumerate(model.joints):
        scale[j], angle[j], place[j] = joint.scale, joint.rot, joint.pos
        moved = motion.joints.get(j) if motion else None
        if not moved:
            continue
        t = np.minimum(frames, moved.end)
        for track in moved.tracks:
            for first, table in ((J_ROTX, angle), (J_TRAX, place), (J_SCAX, scale)):
                if track.keys and first <= track.kind <= first + 2:
                    table[j, :, track.kind - first] = values(track, t)
    return scale, angle, place


def _over(x):
    small = np.abs(x) < 1e-10
    return np.where(small, 0.0, 1.0 / np.where(small, 1.0, x))


def poses(model, motion, frames):
    """every joint's matrix in the model's space: (frames, joints, 3, 4). A joint without the flag 8 keeps the scale handed
    down by its parents on its own axes, so nothing is sheared"""
    scale, angle, place = tracks(model, motion, frames)
    count, n = scale.shape[:2]
    c, s = np.cos(angle), np.sin(angle)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = s[..., 0], s[..., 1], s[..., 2]
    turn = np.empty((count, n, 3, 3))
    turn[..., 0, 0] = cz * cy
    turn[..., 1, 0] = sz * cy
    turn[..., 2, 0] = -sy
    turn[..., 0, 1] = cz * sx * sy - cx * sz
    turn[..., 1, 1] = sz * sx * sy + cx * cz
    turn[..., 2, 1] = cy * sx
    turn[..., 0, 2] = cz * cx * sy + sx * sz
    turn[..., 1, 2] = sz * cx * sy - sx * cz
    turn[..., 2, 2] = cy * cx
    world = np.zeros((count, n, 3, 4))
    handed = [None] * count
    for j, joint in enumerate(model.joints):
        up = joint.parent
        above = handed[up] if up >= 0 else None
        if joint.flags & 8:
            handed[j] = above
        else:
            handed[j] = scale[j] * above if above is not None else scale[j]
        own = turn[j] * scale[j][:, None, :]
        if above is not None:
            own = own * (above[:, None, :] * _over(above)[:, :, None])
        if up >= 0:
            world[j, :, :, :3] = world[up][:, :, :3] @ own
            world[j, :, :, 3] = np.einsum('fij,fj->fi', world[up][:, :, :3], place[j]) + world[up][:, :, 3]
        else:
            world[j, :, :, :3] = own
            world[j, :, :, 3] = place[j]
    return world.transpose(1, 0, 2, 3)
