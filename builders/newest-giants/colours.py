"""Sword's colours: a material's layers mixed as its numbers say, over a whole picture or at single points of a mesh."""
import numpy as np

import swordfix
from swordfix import back_x, back_y, fold, put_x, put_y


def linear(x):
    return np.where(x <= .04045, x / 12.92, ((np.maximum(x, 0) + .055) / 1.055) ** 2.4)


def display(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= .0031308, x * 12.92, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - .055)


def across(box, w):
    """Sword's u for every column of a picture whose left and right edge lie at the box's"""
    return box[0] * (np.arange(w) + .5) / w + box[1]


def down(box, h):
    return box[2] * (np.arange(h) + .5) / h + box[3]


def compose(source, layers, n, box, w, h, state=None):
    """(linear colour, opacity, light) of a material over a converted picture. box: (scale and start of Sword's u across the
    picture, the same of its v down). state: (how much of the second picture, light, added colour x3, set colour), else the idle's"""
    info, look = source.info, source.info.look(n)
    state = look['rest'] if state is None else state
    sheet = info.sheet(n) if info.steps(n) else None
    lead = sheet['lead'] if sheet else swordfix.lead_of(info, look, state)
    place, wrap = swordfix.space(look, lead)
    xs, ys = put_x(place, across(box, w)), put_y(place, down(box, h))
    home_x, home_y = xs, ys                              # (what lies still while the sheet steps on is read where the mesh is at rest)
    if sheet:
        steps, (lo, hi) = info.cells(n), source.extent(n, place)

        def home(axis, at, size):
            moves = sorted({step[1] if axis else -step[0] for step in steps}, key=abs)
            rest = swordfix.home(lo[axis], hi[axis], moves, size, wrap[axis])
            return rest[np.minimum((fold(at, wrap[axis]) * size).astype(int), size - 1)]
        home_x, home_y = home(0, xs, w), home(1, ys, h)

    def at(layer, to):
        moves = layer == lead or not sheet or sheet['both']
        return put_x(to, back_x(place, xs if moves else home_x)), put_y(to, back_y(place, ys if moves else home_y))
    where, (share, light, *added, _tint) = at('c', look['C']), state
    a = swordfix.read(layers.colour(n), *where, look['wc'])
    rgb, opacity, shine = a[:, :, :3], a[:, :, 3], np.zeros((h, w), np.float32)
    if info.shows(look, state):
        b = swordfix.read(layers.colour(n, 'LyCol0Tex'), *at('l', look['L']), look['wl'])
        second = b[:, :, :3] + np.array(added, np.float32)
        if look['prio']:                                 # (the first one lies on the second)
            rgb = second + (rgb - second) * (opacity * share)[:, :, None]
            opacity = b[:, :, 3]
        else:
            rgb = rgb + (second - rgb) * (b[:, :, 3] * share)[:, :, None]
    if light:
        shine = swordfix.read(layers.light(n), *where, look['we'])[:, :, 0] * light
    return rgb, opacity, shine


def sample(a, x, y, wrap):
    """a picture at points, smoothly"""
    h, w = a.shape[:2]
    x, y = fold(x, wrap[0]) * w - .5, fold(y, wrap[1]) * h - .5
    i, j = np.floor(x).astype(int), np.floor(y).astype(int)
    f, g = (x - i)[:, None], (y - j)[:, None]

    def at(p, q):
        return a[np.clip(q, 0, h - 1), np.clip(p, 0, w - 1)]
    return (at(i, j) * (1 - f) + at(i + 1, j) * f) * (1 - g) + (at(i, j + 1) * (1 - f) + at(i + 1, j + 1) * f) * g


def layer(a, look, which, u, v):
    """a picture of a material at points of its mesh; which: C or L, where its first or its second one lies"""
    return sample(a, put_x(look[which], u), put_y(look[which], v), look['w' + which.lower()])


def at_points(source, n, uv):
    """a material's colour in the idle at points of its mesh (linear), without its light"""
    look = source.info.look(n)
    rgb, state = layer(source.plain.colour(n), look, 'C', uv[:, 0], uv[:, 1])[:, :3], look['rest']
    if source.info.shows(look, state):
        b = layer(source.plain.colour(n, 'LyCol0Tex'), look, 'L', uv[:, 0], uv[:, 1])
        rgb = rgb + (b[:, :3] + state[2:5] - rgb) * (b[:, 3] * state[0])[:, None]
    return rgb


def light_at_points(source, n, uv):
    """how much a material shines by itself in the idle at points of its mesh"""
    look = source.info.look(n)
    where = put_x(look['C'], uv[:, 0]), put_y(look['C'], uv[:, 1])
    return sample(source.plain.light(n), *where, look['we'])[:, 0] * look['rest'][1]


def blur(a, r):
    """twice the mean of the 2r + 1 texels round each one, along both axes"""
    for axis in (0, 1):
        n = a.shape[axis]
        i = np.arange(n)
        shape = [1] * a.ndim
        shape[axis] = -1
        first, last = np.maximum(i - r, 0), np.minimum(i + r + 1, n)
        for _ in range(2):
            c = np.cumsum(a, axis, dtype=np.float64)
            c = np.concatenate([np.zeros_like(np.take(c, [0], axis)), c], axis)
            a = (np.take(c, last, axis) - np.take(c, first, axis)) / (last - first).reshape(shape)
    return a


def spill(total, count, reaches):
    """sums that fell on some texels only: one that got none takes its neighbours'"""
    for r in reaches:
        none, a, k = count <= 0, blur(total, r), blur(count, r)
        total, count = np.where(none, a, total), np.where(none, k, count)
    return (total / np.maximum(count, 1e-9)).astype(np.float32)
