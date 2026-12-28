"""The pictures in between. The 3DS's cameras and texture places have 30 frames a second; the ticks between two of them were worked out with the
curves of the keys, also where a shot is cut or a scrolling texture starts over: one picture that shows neither. The even ticks are the source's own
frames and stay; an odd one is made again from its neighbours: held where they do not belong together, their middle where the curve swings past
them."""
import struct

import numpy as np

KEY = np.dtype([('tick', '>u2'), ('cut', '>u2'), ('view', '>f4', 7)])


def steps(x):
    """for every odd tick: how far the frames before and after it are apart, and how far frames are apart around it"""
    ticks = np.arange(1, len(x) - 1, 2)
    far = np.linalg.norm(x[ticks + 1] - x[ticks - 1], axis=1)
    each = np.linalg.norm(np.diff(x[::2], axis=0), axis=1)
    near = np.zeros(len(ticks))
    for k in range(len(ticks)):
        around = [each[j] for j in (k - 2, k - 1, k + 1, k + 2) if 0 <= j < len(each)]
        near[k] = sorted(around)[len(around) // 2] if len(around) > 2 else max(around, default=0.)
    return ticks, far, near


def cameras(table):
    """the camera of a scene (32 bytes a tick: tick, cut, eye, aim, view angle)"""
    keys = np.frombuffer(table, KEY).copy()
    if len(keys) < 8:
        return table
    old = keys['view'].astype(float)
    new, eye, look = old.copy(), slice(0, 3), slice(3, 6)
    way = old[:, look] - old[:, eye]
    way = way / np.maximum(np.linalg.norm(way, axis=1, keepdims=True), 1e-6)
    ticks, far, near = steps(old[:, eye])
    (_, far_look, near_look), (_, far_view, near_view) = steps(way), steps(old[:, 6:])
    for k, t in enumerate(ticks):
        a, m, b = old[t - 1:t + 2]
        size = lambda part: np.linalg.norm(b[part] - a[part])
        off = lambda part: min(np.linalg.norm(m[part] - a[part]), np.linalg.norm(m[part] - b[part]))
        if far[k] > max(30., 6 * near[k]) or far_look[k] > max(.12, 6 * near_look[k]) or far_view[k] > max(6., 8 * near_view[k]):
            neither = (off(eye) > .04 * size(eye) + 1. or off(look) > .04 * size(look) + 1. or
                       min(abs(m[6] - a[6]), abs(m[6] - b[6])) > .04 * abs(b[6] - a[6]) + .3)
            if not neither and np.linalg.norm(m[:6] - a[:6]) <= 1.2 * np.linalg.norm(b[:6] - a[:6]):
                continue
            goes_on = t >= 3 and np.linalg.norm(a[eye] - old[t - 3][eye]) < max(20., 2 * near[k])
            new[t] = a + (.5 * (a - old[t - 3]) if goes_on else 0. * a)
            keys['cut'][t], keys['cut'][t + 1] = 0, 1
        else:
            middle = .5 * (a + b)
            if (np.linalg.norm(m[eye] - middle[eye]) > .75 * size(eye) + 3. or np.linalg.norm(m[look] - middle[look]) > .75 * size(look) + 5. or
                    abs(m[6] - middle[6]) > .75 * abs(b[6] - a[6]) + 1.5):
                new[t] = middle
    changed = np.any(new != old, axis=1)
    keys['view'][changed] = new[changed]
    return keys.tobytes()


def pictures(part):
    """the texture places of a part (bytearray), for each material and picture a 2x3 matrix a tick"""
    ticks, _, materials = struct.unpack_from('>3H', part, 0x20)
    if ticks < 6:
        return
    first = struct.unpack_from('>I', part, 0x34)[0]
    for head in range(first, first + 256 * materials, 256):
        frames, size = struct.unpack_from('>2I', part, head + 0x18)
        for unit in range(part[head + 9]):
            at = [frames + size * t + 24 + 24 * unit for t in range(ticks)]
            old = np.array([struct.unpack_from('>6f', part, o) for o in at])
            for t in range(1, ticks - 1, 2):
                new = place(old, t)
                if new is not None:
                    struct.pack_into('>6f', part, at[t], *new)


def place(old, t):
    a, x, b = old[t - 1:t + 2]
    step = b - a
    beside = ([a - old[t - 3]] if t >= 3 else []) + ([old[t + 3] - b] if t + 3 < len(old) else [])
    usual = min(beside, key=lambda z: np.abs(z).max()) if beside else step
    jump = np.abs(step - usual)
    if max(jump[2], jump[5]) < .2 and max(jump[[0, 1, 3, 4]]) < .3:
        # (beside a jump the curve swings past the frames it goes through)
        still = (len(beside) < 2 or max(np.abs(z - step)[[2, 5]].max() for z in beside) < .2 or
                 np.abs(x - .5 * (a + b)).max() < .3 * np.abs(step).max() + .005)
        return None if still else .5 * (a + b)
    # a scroll that starts over, or a picture of a sheet that changes at once
    if min(np.abs(x - a).max(), np.abs(x - b).max()) < .02:
        return None
    return a + (usual * .5 if np.abs(usual).max() < .2 else 0. * a)
