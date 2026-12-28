"""The converter's exact convex hull (3ds2pkx/boundbox.py), with the search for the faces a point can see done by numpy.
A round part, such as Gastly's gas, has nearly every point on its hull, which takes the plain version half a minute."""
import math

import numpy as np


def hull(pts):
    n = len(pts)
    if n <= 32:
        return pts
    A = np.asarray(pts, np.float64)
    a, b = int(A[:, 0].argmin()), int(A[:, 0].argmax())
    if a == b:
        return pts
    d = A[b] - A[a]
    d2 = float(d @ d)
    if d2 < 1e-18:
        return pts
    c = np.cross(d, A - A[a])
    c = (c * c).sum(1)
    k = int(c.argmax())
    if c[k] <= 0 or c[k] < 1e-18 * d2:
        return pts
    nn = np.cross(d, A[k] - A[a])
    ln = float(np.linalg.norm(nn))
    if ln < 1e-12:
        return pts
    nn /= ln
    s = (A - A[a]) @ nn
    j = int(np.abs(s).argmax())
    if abs(s[j]) < 1e-7:
        return pts
    first = (a, k, b, j) if s[j] > 0 else (a, b, k, j)
    eps = 1e-7 * max(math.sqrt(d2), abs(float(s[j])), 1.0)
    cap = 40 * n + 256
    F = np.zeros((cap, 4))                                           # (each face's normal and distance)
    V = np.zeros((cap, 3), np.int64)
    live = np.zeros(cap, bool)
    out = {}                                                         # ({face: the points outside of it})
    nf = 0

    def add(tri):
        """new faces of these point numbers; None when one is degenerate, or when rounding keeps splitting nearly flat
        patches for ever (the plain version then gives up too, after 2n turns)"""
        nonlocal nf
        m = len(tri)
        if nf + m > cap:
            return None
        p = A[tri]
        c = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        l = np.sqrt((c * c).sum(1))
        if (l < 1e-15).any():
            return None
        c /= l[:, None]
        F[nf:nf + m, :3] = c
        F[nf:nf + m, 3] = (c * p[:, 0]).sum(1)
        V[nf:nf + m] = tri
        live[nf:nf + m] = True
        nf += m
        return np.arange(nf - m, nf)

    def share(ids, faces):
        """each point goes to the first of these faces it lies outside of"""
        if not len(ids):
            return
        h = A[ids] @ F[faces, :3].T - F[faces, 3] > eps
        w = h.any(1)
        g = h.argmax(1)
        for i in np.unique(g[w]):
            out[int(faces[i])] = ids[w & (g == i)]

    a, b, c, d = first
    f = add(np.array([(a, b, c), (a, c, d), (a, d, b), (b, d, c)]))
    if f is None:
        return pts
    rest = np.ones(n, bool)
    rest[[a, b, c, d]] = False
    share(np.nonzero(rest)[0], f)
    work = list(out)
    turns = 0
    while work and turns < 2 * n:
        x = work.pop()
        if not live[x] or x not in out:
            continue
        turns += 1
        ids = out[x]
        apex = int(ids[(A[ids] @ F[x, :3]).argmax()])
        see = np.nonzero(live[:nf] & (F[:nf, :3] @ A[apex] - F[:nf, 3] > eps))[0]
        if not len(see):
            out.pop(x)
            continue
        live[see] = False
        e = np.concatenate([V[see][:, [0, 1]], V[see][:, [1, 2]], V[see][:, [2, 0]]])
        key = e[:, 0] * n + e[:, 1]
        back = e[:, 1] * n + e[:, 0]
        e = e[~np.isin(key, back)]
        old = [out.pop(int(i)) for i in see if int(i) in out]
        new = add(np.column_stack([e, np.full(len(e), apex)]))
        if new is None:
            return pts
        if old:
            ids = np.concatenate(old)
            share(ids[ids != apex], new)
            work += [int(i) for i in new if int(i) in out]
    if turns >= 2 * n:
        return pts
    return [pts[i] for i in np.unique(V[:nf][live[:nf]])]


def install():
    import boundbox
    boundbox._convex_hull_points = hull
