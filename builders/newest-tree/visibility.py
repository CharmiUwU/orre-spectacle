"""Which parts of a model a motion shows: the games' own visibility tracks, as one value a frame at 30 a second."""
import struct

from fb import T


def _table(t, i):
    """a table inside a union field"""
    p = t.pos + t.off(i)
    return T(t.b, p + struct.unpack_from('<I', t.b, p)[0])


def shown(kind, c):
    """a true or false track as a function of the frame. kind: 1 one value, 2 one a frame, 3 and 4 values at given frames.
    The values are bits, lowest first; past the last byte the last one holds"""
    if kind == 1:
        v = bool(c.has(0) and c.sc(0, 'B'))
        return lambda f: v

    def bits(i):
        return [b >> k & 1 == 1 for b in (c.vsc(i, 'B') if c.has(i) else []) for k in range(8)]
    if kind == 2:
        values = bits(0)
        return lambda f: values[min(f, len(values) - 1)] if values else True
    keys = list(c.vsc(0, 'H' if kind == 3 else 'B')) if c.has(0) else []
    values = bits(1)
    if not keys or not values:
        return lambda f: values[0] if values else True
    values = (values + [values[-1]] * len(keys))[:len(keys)]

    def at(f):
        v = values[0]
        for a, b in zip(keys, values):
            if a > f:
                break
            v = b
        return v
    return at


def _frames(info, rate=30):
    """(frames of the clip, its frames for one of ours, our frames)"""
    frames, fps = info.sc(1, 'I'), info.sc(2, 'I') or 30
    return frames, fps / rate


def tracm(d):
    """{mesh shape: [shown, one a frame]}, frames: the material motions of Scarlet, Legends: Arceus and Legends: Z-A"""
    r = T.root(d)
    frames, step = _frames(r.table(0))
    frames = frames or 1
    n = max(1, int((frames - 1) / step) + 1)
    out = {}
    for t in r.vtables(1):
        if not t.has(5):
            continue
        a = _table(t, 5)
        if not a.has(2):
            continue
        b = _table(a, 2)
        if not b.has(0) or not b.has(1):
            continue
        at = shown(t.b[b.pos + b.off(0)], _table(b, 1))
        out[t.str(0)] = [at(min(frames - 1, int(round(k * step)))) for k in range(n)]
    return out, n


def gfbanm(d):
    """{joint a group of meshes hangs on: [shown, one a frame]}, frames: a motion of Sword"""
    r = T.root(d)
    frames, step = _frames(r.table(0))
    n = max(1, int((frames - 1) / step) + 1)
    out = {}
    if r.has(3):
        for t in r.table(3).vtables(0):
            if not t.has(2):
                continue
            at = shown(t.sc(1, 'B'), t.table(2))
            out[t.str(0)] = [at(min(frames - 1, int(round(k * step)))) for k in range(n)]
    return out, n
