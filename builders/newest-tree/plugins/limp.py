"""A posed model as solid bodies joined at its joints, let go and falling on the floor (limp.c), and back to joint turns.

  B = Bodies(rig, clip, ref=frame)          the bodies, measured from the skin in a frame of the clip
  X, Q, hit, bad = B.fall(clip, go, ...)    the clip is followed up to frame `go`, then the bodies are free
  B.pose(clip, X, Q)                        the clip with the bodies' turns put in
"""
import ctypes
import os
from pathlib import Path
import subprocess

import numpy as np

from ground_rig import Clip, euler_quat, quat_euler

_lib = None


def prepare(folder, ctx):
    """compile limp.c into the folder of built tools"""
    subprocess.run(['cc', '-O2', '-shared', '-fPIC', '-o', str(Path(folder) / 'limp.so'),
                    str(Path(__file__).with_name('limp.c')), '-lm'], check=True)


def lib():
    global _lib
    if _lib is None:
        _lib = ctypes.CDLL(os.path.join(os.environ['NEWEST_TOOLS'], 'limp.so'))
        _lib.limp.restype = ctypes.c_int
    return _lib


def _d(a): return np.ascontiguousarray(a, np.float64)
def _pd(a): return a.ctypes.data_as(ctypes.POINTER(ctypes.c_double))
def _pi(a): return a.ctypes.data_as(ctypes.POINTER(ctypes.c_int))


def qmul(a, b):
    ax, ay, az, aw = np.moveaxis(a, -1, 0)
    bx, by, bz, bw = np.moveaxis(b, -1, 0)
    return np.stack([aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz], -1)


def qinv(a): return a * np.array([-1., -1, -1, 1])


def qrot(q, v):
    u = q[..., :3]
    t = 2 * np.cross(u, v)
    return v + t * q[..., 3:] + np.cross(u, t)


def matrix_quat(M):
    """a proper turn (3, 3) -> quaternion"""
    t = np.trace(M)
    K = np.array([[M[0, 0] - M[1, 1] - M[2, 2], M[1, 0] + M[0, 1], M[2, 0] + M[0, 2], M[2, 1] - M[1, 2]],
                  [M[1, 0] + M[0, 1], M[1, 1] - M[0, 0] - M[2, 2], M[2, 1] + M[1, 2], M[0, 2] - M[2, 0]],
                  [M[2, 0] + M[0, 2], M[2, 1] + M[1, 2], M[2, 2] - M[0, 0] - M[1, 1], M[1, 0] - M[0, 1]],
                  [M[2, 1] - M[1, 2], M[0, 2] - M[2, 0], M[1, 0] - M[0, 1], t]]) / 3
    w, v = np.linalg.eigh(K)
    return v[:, -1]


def spread(rig, S, R, T):
    """world turns (F, J, 4), scales down the chain (F, J, 3) and places (F, J, 3) by the game's rule"""
    F, J = T.shape[:2]
    ql = euler_quat(R)
    q = np.zeros((F, J, 4))
    a = np.zeros((F, J, 3))
    x = np.zeros((F, J, 3))
    own = S.copy()
    for i in rig.order:
        p = rig.parent[i]
        if p >= 0 and rig.comp[i]:
            d = S[:, p]
            own[:, i] = np.where(np.abs(d) > 1e-4, S[:, i] / np.where(np.abs(d) > 1e-4, d, 1), S[:, i])
        if p < 0: q[:, i], a[:, i], x[:, i] = ql[:, i], own[:, i], T[:, i]
        else:
            q[:, i] = qmul(q[:, p], ql[:, i])
            a[:, i] = own[:, i] * a[:, p]
            x[:, i] = x[:, p] + qrot(q[:, p], a[:, p] * T[:, i])
    return q, a, x, ql


def areas(rig, P=None):
    P = rig.P if P is None else P
    a = np.zeros(len(P))
    for p in rig.parts:
        t = p['tris']
        x = np.linalg.norm(np.cross(P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]), axis=1) / 6
        for k in range(3): np.add.at(a, t[:, k], x)
    return a


def _ball(n=42):
    i = np.arange(n) + .5
    f = np.arccos(1 - 2 * i / n)
    t = np.pi * (1 + 5 ** .5) * i
    return np.stack([np.cos(t) * np.sin(f), np.cos(f), np.sin(t) * np.sin(f)], 1)


class Bodies:
    def __init__(s, rig, clip, ref=-1, shown=None, most=30, least=.006, hold=(), rigid=()):
        """hold: joints that always start a body; rigid: joints that never do"""
        s.rig = rig
        J = len(rig.names)
        f = [ref % clip.n]
        P = rig.points(clip, f)[0]
        ok = np.ones(len(P), bool) if shown is None else shown
        area = areas(rig, P) * ok
        s.P, s.ok, s.area = P, ok, area
        s.h = float(np.ptp(P[ok][:, 1]))
        s.size = float(np.sort(np.ptp(P[ok], 0))[1:].mean())
        own = np.zeros(J)
        for k in range(4): np.add.at(own, rig.J[:, k], rig.W[:, k] * area)
        own /= max(own.sum(), 1e-9)
        under = own.copy()
        for i in reversed(rig.order):
            if rig.parent[i] >= 0: under[rig.parent[i]] += under[i]
        # the trunk: the lowest joint that carries nearly all of the skin
        t = 0
        while True:
            c = [i for i in range(J) if rig.parent[i] == t and under[i] > .9]
            if not c or own[t] > .12: break
            t = c[0]
        s.trunk = t
        above = set()
        i = t
        while i >= 0:
            above.add(i)
            i = rig.parent[i]
        hold = set(hold) | s._floating(own, under, above)
        while True:
            acc = own.copy()
            to = np.arange(J)
            for i in reversed(rig.order):
                if i == t or i in above or rig.parent[i] < 0: continue
                if i in rigid or acc[i] < least and i not in hold:
                    to[i] = rig.parent[i]
                    acc[rig.parent[i]] += acc[i]
            n = sum(1 for i in range(J) if to[i] == i and acc[i] > 0)
            if n <= most or least > .5: break
            least *= 1.25
        for i in rig.order: to[i] = to[to[i]] if to[i] != i else i
        q, a, x, _ql = spread(rig, clip.S[f], clip.R[f], clip.T[f])
        q, x = q[0], x[0]
        for i in above - {t}:  # (what hangs on the joints above the trunk goes with the trunk)
            if to[i] == i: to[i] = -1
        body = [i for i in rig.order if to[i] == i and (acc[i] > 0 or i == t)]
        while len(body) > 1 and acc[t] < .04:  # (a trunk without skin of its own takes its nearest heavy part)
            c = [i for i in body if i != t and s._up(i, to) == t]
            if not c: break
            c = max(c, key=lambda i: acc[i] / (1 + (np.linalg.norm(x[i] - x[t]) / s.size) ** 2))
            to[to == c] = t
            acc[t] += acc[c]
            body.remove(c)
        s.to = to
        s.joint = body
        s.n = len(body)
        at = {j: k for k, j in enumerate(body)}
        s.at = at
        s.par = np.array([-1 if j == t else at.get(s._up(j, to), -1 if to[t] != t else at[t]) for j in body],
                         np.int32)
        own_b = np.array([at.get(k, -1) if k >= 0 else -1 for k in to])
        s.of = own_b
        s._measure(q, x)

    def _floating(s, own, under, above):
        """joints whose skin no triangle joins to the rest, with a gap between: magnets, spoons, floating hands"""
        rig, P, area = s.rig, s.P, s.area
        J = len(rig.names)
        some = [i for i in rig.order if .0025 < under[i] < .6 and i not in above]
        if not some or len(some) > 400: return set()
        kids = np.eye(J, dtype=bool)
        for i in reversed(rig.order):
            if rig.parent[i] >= 0: kids[rig.parent[i]] |= kids[i]
        used = np.nonzero(area > 0)[0]
        tris = np.concatenate([p['tris'] for p in rig.parts])
        tris = tris[(area[tris] > 0).any(1)]
        out = set()
        done = np.zeros(J, bool)
        for i in some:
            if done[i]: continue
            m = ((rig.W > .02) & kids[i][rig.J]).any(1)
            a = m[tris]
            if (a.any(1) & ~a.all(1)).any() or (((rig.W > .02) & ~kids[i][rig.J]).any(1) & m)[used].any():
                continue
            mine, his = P[used[m[used]]], P[used[~m[used]]]
            if not len(mine) or not len(his): continue
            mine, his = mine[::max(1, len(mine) // 200)], his[::max(1, len(his) // 900)]
            if np.sqrt(((mine[:, None] - his[None]) ** 2).sum(-1)).min() <= .05 * s.size: continue
            # (the joint that carries the skin: a chain of bare joints above it says nothing)
            j = i
            while own[j] < 1e-6:
                c = [k for k in range(J) if rig.parent[k] == j and under[k] > .98 * under[j]]
                if not c: break
                j = c[0]
            out.add(j)
            done |= kids[i]
            if len(out) >= 20: break
        return out

    def _up(s, i, to):
        p = s.rig.parent[i]
        while p >= 0 and to[p] != p: p = to[p] if to[p] >= 0 else -1
        return p

    def _measure(s, q, x):
        rig, P, area = s.rig, s.P, s.area
        n = s.n
        wb = np.zeros((len(P), n))
        for k in range(4):
            b = s.of[rig.J[:, k]]
            g = b >= 0
            np.add.at(wb, (np.nonzero(g)[0], b[g]), rig.W[g, k])
        s.wb = wb
        top = wb.argmax(1)
        s.com = np.zeros((n, 3))
        s.qpa = np.zeros((n, 4))
        s.cj = np.zeros((n, 3))
        ext = np.zeros((n, 3))
        s.share = np.zeros(n)
        cb, cp = [], []
        D, D2 = _ball(), _ball(150)
        for b, j in enumerate(s.joint):
            w = wb[:, b] * area
            t = w.sum()
            if t <= 1e-9:
                s.com[b] = x[j]
                s.qpa[b] = [0, 0, 0, 1]
                ext[b] = s.size * .02
                continue
            c = (P * w[:, None]).sum(0) / t
            d = P - c
            K = (d * w[:, None]).T @ d / t
            e, V = np.linalg.eigh(K)
            V = V if np.linalg.det(V) > 0 else V * [1, 1, -1]
            s.com[b] = c
            s.share[b] = t / max(area.sum(), 1e-9)
            ext[b] = np.maximum(np.sqrt(np.maximum(e, 0) * 3), s.size * .012)
            qb = matrix_quat(V)
            s.qpa[b] = qmul(qinv(q[j]), qb)
            s.cj[b] = qrot(qinv(q[j]), c - x[j])
            # (skin shared half and half meets the floor with both)
            m = np.nonzero(((top == b) | (wb[:, b] >= .4)) & (area > 0))[0]
            if len(m):
                r = d[m] @ V
                pick = np.unique((r @ (D2 if s.share[b] > .1 else D).T).argmax(0))
                cb += [b] * len(pick)
                cp.append(r[pick])
        for b in np.nonzero(s.share <= 0)[0]: s.cj[b] = 0
        vol = 4 / 3 * np.pi * ext.prod(1)
        vol = np.maximum(vol, vol.sum() * .002)
        s.mass = vol / vol.sum()
        for b in reversed(range(n)):  # (no light body between heavy ones)
            p = s.par[b]
            if p >= 0:
                s.mass[p] = max(s.mass[p], s.mass[b] / 12)
                s.mass[b] = max(s.mass[b], s.mass[p] / 60)
        s.mass /= s.mass.sum()
        L = (ext + s.size * .02) ** 2
        s.ine = s.mass[:, None] / 5 * np.stack([L[:, 1] + L[:, 2], L[:, 0] + L[:, 2], L[:, 0] + L[:, 1]], 1)
        s.cb = np.array(cb, np.int32)
        s.cp = np.concatenate(cp) if cp else np.zeros((0, 3))
        s.under = s.mass.copy()
        s.ucom = s.com * s.mass[:, None]
        for b in reversed(range(n)):
            if s.par[b] >= 0:
                s.under[s.par[b]] += s.under[b]
                s.ucom[s.par[b]] += s.ucom[b]
        s.ucom /= s.under[:, None]
        s.piv = x[s.joint]
        s.rc = qrot(qinv(s.qpa), -s.cj)
        # parts that float beside what they hang on
        s.loose = np.zeros(n, bool)
        used = np.nonzero(area > 0)[0]
        link = np.zeros((n, n), bool)
        on = wb > .02
        for p in rig.parts:  # (joined by any triangle, or by any point that follows both: not loose)
            t = p['tris']
            t = t[(area[t] > 0).any(1)]
            if len(t):
                m = on[t].any(1)
                link |= (m.T.astype(np.int64) @ m.astype(np.int64)) > 0
        kids = np.eye(n, dtype=bool)
        for b in reversed(range(n)):
            if s.par[b] >= 0: kids[s.par[b]] |= kids[b]
        for b in range(n):
            p = s.par[b]
            if p < 0 or link[kids[b]][:, ~kids[b]].any(): continue
            mine, his = P[used[kids[b][top[used]]]], P[used[~kids[b][top[used]]]]
            if not len(mine) or not len(his): continue
            mine, his = mine[::max(1, len(mine) // 200)], his[::max(1, len(his) // 900)]
            s.loose[b] = np.sqrt(((mine[:, None] - his[None]) ** 2).sum(-1)).min() > .05 * s.size

    def still(s, clip, go, but=()):
        """joints that are part of a body hold still in it from frame `go` on (a body is rigid); only small stirrings
        go on"""
        rig = s.rig
        c = Clip(clip.S, clip.R.copy(), clip.T.copy(), clip.named.copy(), clip.name)
        x = spread(rig, clip.S[[go]], clip.R[[go]], clip.T[[go]])[2][0]
        far = np.zeros(len(s.to))
        for i in reversed(rig.order):  # (how far the skin of a joint reaches, by its joints)
            p = rig.parent[i]
            if p >= 0 and i not in s.at: far[p] = max(far[p], far[i] + np.linalg.norm(x[i] - x[p]))
        far = far + .05 * s.size
        q = euler_quat(clip.R[go:])
        turn = 2 * np.arccos(np.clip(np.abs((q * q[:1]).sum(-1)), 0, 1)).max(0)
        move = np.linalg.norm(clip.T[go:] - clip.T[go], axis=2).max(0)
        for i in range(len(s.to)):
            if i in s.at or i in but or turn[i] * far[i] + move[i] < .02 * s.size: continue
            c.R[go:, i] = c.R[go, i]
            c.T[go:, i] = c.T[go, i]
            c.named[i, 1:] = True
        return c

    def follow(s, clip):
        """where the clip puts the bodies: kx, kq, and what the joints want"""
        q, a, x, ql = spread(s.rig, clip.S, clip.R, clip.T)
        j = s.joint
        F = clip.n
        kq = qmul(q[:, j], np.broadcast_to(s.qpa, (F, s.n, 4)))
        kx = x[:, j] + qrot(q[:, j], np.broadcast_to(s.cj, (F, s.n, 3)))
        p = np.maximum(s.par, 0)
        rp = qrot(qinv(kq[:, p]), x[:, j] - kx[:, p])
        qt = qmul(qinv(kq[:, p]), kq)
        return kx, kq, rp, qt

    def fall(s, clip, go, soft, lim, kd, damp, g, push=None, mu=.6, bounce=.2, steps=20, free=None, keep=None,
             own=None):
        """go: frame of letting go; soft (F, n) torque a radian, lim (n), kd (F), damp (F, n); push (n, 6);
        free: bodies with no joint; keep: bodies that stay with the clip; own: (how many, from where, turns, radians) of
        limp.c's rn, ro, rq, rm"""
        kx, kq, rp, qt = s.follow(clip)
        F = clip.n
        drive = np.zeros((F, s.n))
        drive[:go] = 1
        if keep is not None: drive[:, keep] = 1
        par = s.par.copy()
        if free is not None and len(free):  # (what is let go keeps the clip's speed, but is not hurled away)
            par[free] = -1
            v = (kx[go] - kx[max(0, go - 1)])[free] * 30
            most = 1.1 * np.sqrt(g * s.size)
            m = np.maximum(np.linalg.norm(v, axis=1), 1e-9)
            push = np.zeros((s.n, 6)) if push is None else push.copy()
            push[free, :3] -= v * np.maximum(0, 1 - most / m)[:, None]
        X = np.zeros((F, s.n, 3))
        Q = np.zeros((F, s.n, 4))
        hit = np.zeros(F)
        A = [_d(v) for v in (1 / s.mass, 1 / s.ine, rp, s.rc, qt, soft, lim, kd, damp, s.cp, drive, kx, kq,
                             np.zeros((s.n, 6)) if push is None else push)]
        y = kx[go][s.cb][:, 1] + qrot(kq[go][s.cb], s.cp)[:, 1]
        dip = _d(np.maximum(0, -y))
        C = ctypes.c_double
        par = np.ascontiguousarray(par, np.int32)
        cb = np.ascontiguousarray(s.cb, np.int32)
        im, ii, rp_, rc, qt_, k_, lim_, kd_, dm, cp, dr, kx_, kq_, pu = A
        near = (None,) * 4 if own is None else (_pi(own[0]), _pi(own[1]), _pd(own[2]), _pd(own[3]))
        bad = lib().limp(s.n, F, steps, C(30.), C(g), C(mu), C(bounce), _pi(par), _pd(im), _pd(ii), _pd(rp_),
                         _pd(rc), _pd(qt_), _pd(k_), _pd(lim_), _pd(kd_), _pd(dm), len(cb), _pi(cb), _pd(cp),
                         _pd(dip), _pd(dr), _pd(kx_), _pd(kq_), _pd(pu), _pd(X), _pd(Q), _pd(hit),
                         *near)
        s.freed = par < 0
        return X, Q, hit, bad

    def pose(s, clip, X, Q, start=0):
        """the clip with the bodies' turns (and, for bodies without a joint, places) from frame `start` on"""
        rig = s.rig
        F = clip.n
        q0, a, x0, ql = spread(rig, clip.S, clip.R, clip.T)
        S, R, T = clip.S.copy(), clip.R.copy(), clip.T.copy()
        q = np.zeros_like(q0)
        x = np.zeros_like(x0)
        named = clip.named.copy()
        # the joints on the root go where the trunk goes, so that nothing hanging above the trunk stays behind
        tk = s.joint.index(s.trunk) if s.trunk in s.joint else 0
        j = s.joint[tk]
        whole = s.par[tk] < 0
        if whole:
            D = qmul(Q[:, tk], qinv(qmul(q0[:, j], np.broadcast_to(s.qpa[tk], (F, 4)))))
            c0 = x0[:, j] + qrot(q0[:, j], np.broadcast_to(s.cj[tk], (F, 3)))
        for i in rig.order:
            p = rig.parent[i]
            if p < 0:
                q[:, i], x[:, i] = q0[:, i], x0[:, i]
                continue
            b = s.at.get(i)
            if whole and p == 0 and b is None:
                q[:, i] = qmul(D, q0[:, i])
                w = X[:, tk] + qrot(D, x0[:, i] - c0)
                l = qmul(qinv(q[:, p]), q[:, i])
                e = quat_euler(l)
                v = qrot(qinv(q[:, p]), w - x[:, p]) / np.where(np.abs(a[:, p]) > 1e-6, a[:, p], 1)
                R[start:, i] = e[start:]
                T[start:, i] = v[start:]
                named[i, 1:] = True
                q[:, i] = qmul(q[:, p], euler_quat(R[:, i]))
                x[:, i] = x[:, p] + qrot(q[:, p], a[:, p] * T[:, i])
                continue
            if b is None:
                q[:, i] = qmul(q[:, p], ql[:, i])
                x[:, i] = x[:, p] + qrot(q[:, p], a[:, p] * T[:, i])
                continue
            q[:, i] = qmul(Q[:, b], np.broadcast_to(qinv(s.qpa[b]), (F, 4)))
            l = qmul(qinv(q[:, p]), q[:, i])
            l[:start] = ql[:start, i]
            e = quat_euler(l)
            R[start:, i] = e[start:]
            named[i, 1] = True
            if s.freed[b]:
                w = X[:, b] - qrot(q[:, i], np.broadcast_to(s.cj[b], (F, 3)))
                t = qrot(qinv(q[:, p]), w - x[:, p]) / np.where(np.abs(a[:, p]) > 1e-6, a[:, p], 1)
                T[start:, i] = t[start:]
                named[i, 2] = True
            q[:, i] = qmul(q[:, p], euler_quat(R[:, i]))
            x[:, i] = x[:, p] + qrot(q[:, p], a[:, p] * T[:, i])
        return Clip(S, R, T, named, clip.name)
