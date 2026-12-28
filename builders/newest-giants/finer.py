"""Pictures at twice the size.

The camera of a giant's entrance shows one texel of many pictures three to seven points wide. Soft places stay soft; a contour
between two even colours stays as narrow, in screen points, as it was."""
import numpy as np

LARGEST = 512                          # (a side longer than this is not doubled)


def _index(i, n, wrap):
    if wrap == 0:
        return i % n
    if wrap == 1:
        return np.clip(i, 0, n - 1)
    return np.where(i % (2 * n) < n, i % (2 * n), 2 * n - 1 - i % (2 * n))


def _along(a, axis, wrap):
    """twice as many texels along an axis, by a cubic through the four nearest"""
    n = a.shape[axis]
    p = (np.arange(2 * n) + .5) / 2 - .5
    i = np.floor(p).astype(int)
    f = (p - i).astype(np.float32)
    shape = [1, 1, 1]
    shape[axis] = -1
    weights = [-.5 * f + f * f - .5 * f ** 3, 1 - 2.5 * f * f + 1.5 * f ** 3, .5 * f + 2 * f * f - 1.5 * f ** 3,
               -.5 * f * f + .5 * f ** 3]
    return sum(np.take(a, _index(i - 1 + k, n, wrap), axis) * weights[k].reshape(shape) for k in range(4))


def _reach(a, k, wrap, times):
    """the least and the greatest value of the 2k x 2k texels round each new one"""
    lo = hi = a
    for axis, mode in ((1, wrap[0]), (0, wrap[1])):
        n, m = a.shape[axis], times[1 - axis]
        i = np.floor((np.arange(m * n) + .5) / m - .5).astype(int) if m == 2 else np.arange(n)
        near = [_index(i + 1 - k + j, n, mode) for j in range(2 * k)]
        least, most = np.take(lo, near[0], axis), np.take(hi, near[0], axis)
        for q in near[1:]:
            least, most = np.minimum(least, np.take(lo, q, axis)), np.maximum(most, np.take(hi, q, axis))
        lo, hi = least, most
    return lo, hi


def doubled(a, wrap, times=(2, 2), cut=False):
    """display values (0..1) at twice the width and/or height. cut: its opacity is cut at a share of its own, and stays soft"""
    a = a.astype(np.float32)
    u = a
    if times[0] == 2:
        u = _along(u, 1, wrap[0])
    if times[1] == 2:
        u = _along(u, 0, wrap[1])
    lo, hi = _reach(a, 2, wrap, times)
    u = np.clip(u, lo, hi)
    wide_lo, wide_hi = _reach(a, 3, wrap, times)

    def range_of(low, high):
        return np.sqrt(((high - low) ** 2).sum(2, keepdims=True))
    near, wide = range_of(lo, hi), range_of(wide_lo, wide_hi)
    hard = np.clip((1.35 - wide / np.maximum(near, 1e-4)) / .25, 0, 1) * np.clip((near - .12) / .2, 0, 1)
    d = np.maximum(hi - lo, 1e-4)
    steep = lo + d * np.clip(((u - lo) / d - .5) * 1.9 + .5, 0, 1)
    out = u + (steep - u) * hard
    if cut:
        out[:, :, 3] = u[:, :, 3]
    return out


def smooth(a, times):
    """a soft map (a shade, a light) at the size of a doubled picture"""
    a = _along(a, 1, 1) if times[0] == 2 else a
    return _along(a, 0, 1) if times[1] == 2 else a


class Pictures(dict):
    """the source's pictures by name, doubled when asked for"""

    def __init__(self, pictures, materials, cut):
        super().__init__()
        self.plain, self.cut, self.wraps = pictures, cut, {}
        for m in materials.values():
            for which, name in m['maps'].items():
                self.wraps.setdefault(name, m['wraps'].get(which, (0, 0)))

    def __contains__(self, name):
        return name in self.plain

    def __missing__(self, name):
        picture = self.plain[name]
        h, w = picture['height'], picture['width']
        times = 2 if w <= LARGEST else 1, 2 if h <= LARGEST else 1
        if times != (1, 1):
            a = np.frombuffer(bytes(picture['rgba']), np.uint8).reshape(h, w, 4).astype(np.float32) / 255
            z = doubled(a, self.wraps.get(name, (0, 0)), times, name in self.cut)
            picture = dict(picture, width=z.shape[1], height=z.shape[0],
                           rgba=np.clip(np.round(z * 255), 0, 255).astype(np.uint8))
        self[name] = picture
        return picture
