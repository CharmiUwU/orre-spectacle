"""The games' own clips, read at their own rate: a clip of 60 frames a second has the pose between two frames the converter
keeps. All as arrays: scale, turn (quaternion x y z w) and place of every joint at every source frame."""
import numpy as np

FPS = 30.0


def quats(a):
    """the 48-bit quaternions of the clips (sword.quat), all at once"""
    a = a.astype(np.uint64)
    pack = (a[:, 2] << np.uint64(32)) | (a[:, 1] << np.uint64(16)) | a[:, 0]
    ex = lambda s: ((pack >> np.uint64(s)) & np.uint64(0x7FFF)).astype(float) / 0x7FFF * (np.pi / 2) - np.pi / 4
    q = np.stack([ex(3), ex(18), ex(33)], 1)
    big = np.sqrt(np.maximum(0.0, 1 - (q * q).sum(1)))
    i = (pack & np.uint64(3)).astype(int)
    out = np.empty((len(a), 4))
    for k in range(4):
        s = i == k
        rest = [c for c in range(4) if c != k]
        out[np.ix_(s, rest)] = q[s]
        out[s, k] = big[s]
    return out / np.linalg.norm(out, axis=1, keepdims=True)


def track(t, kind, n, width):
    """every frame's value of one track (sword._track): kind 1 fixed, 2 one per frame, 3 and 4 framed; width 3 floats,
    or 4 for a quaternion"""
    if not kind or t is None: return None
    b = t.b
    quat = width == 4
    def read(o, c):
        if quat: return quats(np.frombuffer(b, '<u2', 3 * c, o).reshape(c, 3))
        return np.frombuffer(b, '<f4', 3 * c, o).reshape(c, 3).astype(float)
    if kind == 1: return np.repeat(read(t.struct_at(0), 1), n, 0)
    if kind == 2:
        c, p = t.vec(0)
        v = read(p, c)
        return v[np.minimum(np.arange(n), c - 1)]
    fr = np.array(t.vsc(0, 'H' if kind == 3 else 'B'), int)
    c, p = t.vec(1)
    v = read(p, c)
    m = min(len(fr), c)
    fr, v = fr[:m], v[:m]
    # (a frame given twice: the later one, as the reader's dict)
    fr, first = np.unique(fr[::-1], return_index=True)
    v = v[::-1][first]
    f = np.arange(n)
    hi = np.clip(np.searchsorted(fr, f), 0, len(fr) - 1)
    lo = np.clip(np.searchsorted(fr, f, 'right') - 1, 0, len(fr) - 1)
    a = np.where(hi != lo, (f - fr[lo]) / np.maximum(1, fr[hi] - fr[lo]), 0.0)[:, None]
    va, vb = v[lo], v[hi]
    if quat: vb = np.where(((va * vb).sum(1) < 0)[:, None], -vb, vb)
    out = va + (vb - va) * a
    return out / np.maximum(1e-12, np.linalg.norm(out, axis=1, keepdims=True)) if quat else out


def clip(data, unit=1.0):
    """{'n': source frames, 'step': source frames for one of the converter's, 'bones': {name: (scale, turn, place) or
    None each}}"""
    from fb import T
    r = T.root(data)
    info = r.table(0)
    n, fps = info.sc(1, 'I'), info.sc(2, 'I') or 30
    out = {}
    for t in (r.table(1).vtables(0) if r.has(1) else []):
        s = track(t.table(2) if t.has(2) else None, t.sc(1, 'B'), n, 3)
        q = track(t.table(4) if t.has(4) else None, t.sc(3, 'B'), n, 4)
        p = track(t.table(6) if t.has(6) else None, t.sc(5, 'B'), n, 3)
        out[t.str(0)] = (s, q, None if p is None else p * unit)
    return {'n': n, 'step': fps / FPS, 'bones': out}


def euler(q):
    """sword.quat_to_euler, all at once"""
    x, y, z, w = np.moveaxis(q, -1, 0)
    sy = -2 * (x * z - w * y)
    up = np.abs(sy) >= .999999
    a = np.arctan2(2 * (y * z + w * x), 1 - 2 * (x * x + y * y))
    b = np.arcsin(np.clip(sy, -1, 1))
    c = np.arctan2(2 * (x * y + w * z), 1 - 2 * (y * y + z * z))
    a = np.where(up, np.arctan2(-2 * (y * z - w * x), 1 - 2 * (x * x + z * z)), a)
    b = np.where(up, np.copysign(np.pi / 2, sy), b)
    return np.stack([a, b, np.where(up, 0.0, c)], -1)


def quat(e):
    """turns given as x, y, z angles (Rz Ry Rx) as quaternions"""
    c, s = np.cos(e / 2), np.sin(e / 2)
    cx, cy, cz = np.moveaxis(c, -1, 0)
    sx, sy, sz = np.moveaxis(s, -1, 0)
    return np.stack([sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz - sx * sy * cz,
                     cx * cy * cz + sx * sy * sz], -1)


def slerp(a, b, t):
    """between two turns the short way; t broadcasts over all but the last axis"""
    d = (a * b).sum(-1, keepdims=True)
    b = np.where(d < 0, -b, b)
    d = np.clip(np.abs(d), 0, 1)
    t = np.asarray(t, float)[..., None] if np.ndim(t) else t
    th = np.arccos(d)
    s = np.sin(th)
    near = d > .9995
    s = np.where(near, 1.0, s)
    v = np.where(near, a + (b - a) * t, (np.sin((1 - t) * th) * a + np.sin(t * th) * b) / s)
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


def turn(q):
    """3x3 matrices of quaternions"""
    x, y, z, w = np.moveaxis(q, -1, 0)
    R = np.empty(q.shape[:-1] + (3, 3))
    R[..., 0, 0] = 1 - 2 * (y * y + z * z)
    R[..., 0, 1] = 2 * (x * y - w * z)
    R[..., 0, 2] = 2 * (x * z + w * y)
    R[..., 1, 0] = 2 * (x * y + w * z)
    R[..., 1, 1] = 1 - 2 * (x * x + z * z)
    R[..., 1, 2] = 2 * (y * z - w * x)
    R[..., 2, 0] = 2 * (x * z - w * y)
    R[..., 2, 1] = 2 * (y * z + w * x)
    R[..., 2, 2] = 1 - 2 * (x * x + y * y)
    return R


def recip(x):
    z = np.abs(x) < 1e-10
    return np.where(z, 0.0, 1.0 / np.where(z, 1.0, x))


def world(s, R, p, parents):
    """world matrices (joints, times, 3, 4), as baselib builds them (HSD_MtxSRT with the parents' scale undone)"""
    n, F = s.shape[:2]
    W = np.empty((n, F, 3, 4))
    acc = np.empty_like(s)
    for i in range(n):
        o = parents[i]
        L = R[i] * s[i][:, None, :]
        if o is None or o < 0:
            acc[i] = s[i]
            W[i, :, :, :3] = L
            W[i, :, :, 3] = p[i]
            continue
        ps = acc[o]
        acc[i] = s[i] * ps
        P = W[o]
        W[i, :, :, :3] = P[:, :, :3] @ (L * (ps[:, None, :] * recip(ps)[:, :, None]))
        W[i, :, :, 3] = (P[:, :, :3] @ p[i][:, :, None])[:, :, 0] + P[:, :, 3]
    return W
