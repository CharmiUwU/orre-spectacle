"""The joints of the cartridge's models: where a point at one is, and which of them turn to the camera by themselves."""
from functools import lru_cache

import numpy as np

import gfmotion


@lru_cache(None)
def rig(cartridge, model):
    return {b['name']: b for b in cartridge.model(model)['skeleton']}


@lru_cache(None)
def movement(cartridge, motion):
    return gfmotion.read_gfmotion(cartridge.effect(motion)) if motion else {}


def euler(turns):
    """turns about x, then y, then z (radians) as matrices"""
    (sx, sy, sz), (cx, cy, cz) = np.sin(turns.T), np.cos(turns.T)
    return np.stack([cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz, cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz,
                     -sy, sx * cy, cx * cy], -1).reshape(-1, 3, 3)


def axis_angle(half):
    """turns given as an axis times half the angle"""
    angle = np.linalg.norm(half, axis=1)
    x, y, z = (half * np.sinc(angle[:, None] / np.pi)).T
    w = np.cos(angle)
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z),
                     2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1).reshape(-1, 3, 3)


def turned(matrices, v):
    return np.einsum('...ij,...j->...i', matrices, v)


def place(cartridge, model, motion, times, loop, joint, offset):
    """where a point beside a joint is at these frames of the motion, in the model's own space (cm)"""
    bones, moves = rig(cartridge, model), movement(cartridge, motion)
    frames = moves.get('frames', 0)
    times = np.maximum(times, 0.)
    times = np.remainder(times, frames) if frames and loop else np.minimum(times, frames)
    value = np.tile(offset, (len(times), 1))
    if joint not in bones:
        raise ValueError('Ultra Sun model %d has no joint %s' % (model, joint))
    while joint in bones:
        b, own = bones[joint], moves.get('bones', {}).get(joint, {})
        half = own.get('is_axis_angle') and any(own['tracks'][3:6])
        rest = (*b['scale'], *((0., 0., 0.) if half else b['rotation']), *b['translation'])
        pose = np.array([gfmotion.evaluate_timeline(track, times, x) for track, x in zip(own.get('tracks', [[]] * 9), rest)]).T
        value = turned((axis_angle if half else euler)(pose[:, 3:6]), pose[:, :3] * value) + pose[:, 6:9]
        joint = b['parent']
    return value
