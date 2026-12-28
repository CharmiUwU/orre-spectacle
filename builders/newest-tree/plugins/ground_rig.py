"""The plain model of sword.py and trinity.py as numpy arrays, posed the way the game poses the converted one.

Rig(model): joints parent first, points with their weights as the converter limits them, the parts a motion shows.
  .arrays(motion) -> Clip (scale, Euler rotation, position per frame and joint; which channels the clip names)
  .world(S, R, T) -> joint matrices (F, J, 3, 4); .skin(W) -> points (F, V, 3), centimetres
A joint keeps the scale gathered down its parents on its own axes, without shear; the converter divides the scale of a
joint with flag 1 by its parent's own.
"""
import numpy as np


def euler_matrix(r):
    """(..., 3) Euler angles, Rz Ry Rx -> (..., 3, 3)"""
    c, n = np.cos(r), np.sin(r)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = n[..., 0], n[..., 1], n[..., 2]
    R = np.empty(r.shape[:-1] + (3, 3))
    R[..., 0, 0] = cz * cy
    R[..., 1, 0] = sz * cy
    R[..., 2, 0] = -sy
    R[..., 0, 1] = cz * sx * sy - cx * sz
    R[..., 1, 1] = sz * sx * sy + cx * cz
    R[..., 2, 1] = cy * sx
    R[..., 0, 2] = cz * cx * sy + sx * sz
    R[..., 1, 2] = sz * cx * sy - sx * cz
    R[..., 2, 2] = cy * cx
    return R


def matrix_euler(M):
    """(..., 3, 3) -> Euler angles of the same rule"""
    y = np.arcsin(np.clip(-M[..., 2, 0], -1, 1))
    ok = np.abs(M[..., 2, 0]) < .999999
    x = np.where(ok, np.arctan2(M[..., 2, 1], M[..., 2, 2]), np.arctan2(-M[..., 1, 2], M[..., 1, 1]))
    z = np.where(ok, np.arctan2(M[..., 1, 0], M[..., 0, 0]), 0.0)
    return np.stack([x, y, z], -1)


def euler_quat(r):
    h = np.asarray(r) / 2
    c, s = np.cos(h), np.sin(h)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = s[..., 0], s[..., 1], s[..., 2]
    return np.stack([sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz - sx * sy * cz,
                     cx * cy * cz + sx * sy * sz], -1)


def quat_matrix(q):
    x, y, z, w = q[..., 0], q[..., 1], q[..., 2], q[..., 3]
    M = np.empty(q.shape[:-1] + (3, 3))
    M[..., 0, 0] = 1 - 2 * (y * y + z * z)
    M[..., 0, 1] = 2 * (x * y - z * w)
    M[..., 0, 2] = 2 * (x * z + y * w)
    M[..., 1, 0] = 2 * (x * y + z * w)
    M[..., 1, 1] = 1 - 2 * (x * x + z * z)
    M[..., 1, 2] = 2 * (y * z - x * w)
    M[..., 2, 0] = 2 * (x * z - y * w)
    M[..., 2, 1] = 2 * (y * z + x * w)
    M[..., 2, 2] = 1 - 2 * (x * x + y * y)
    return M


def quat_euler(q): return matrix_euler(quat_matrix(q))


def slerp(a, b, t):
    """a, b (..., 4), t broadcast over their leading axes"""
    t = np.asarray(t, float)[..., None]
    d = (a * b).sum(-1, keepdims=True)
    b = np.where(d < 0, -b, b)
    d = np.abs(d)
    th = np.arccos(np.clip(d, 0, 1))
    s = np.sin(th)
    near = s < 1e-4
    wa = np.where(near, 1 - t, np.sin((1 - t) * th) / np.where(near, 1, s))
    wb = np.where(near, t, np.sin(t * th) / np.where(near, 1, s))
    q = a * wa + b * wb
    return q / np.maximum(np.linalg.norm(q, axis=-1, keepdims=True), 1e-12)


class Clip:
    """S, R, T (F, J, 3): Euler R, continuous from frame to frame; named (J, 3): which of scale, rotation, position
    the clip has"""
    def __init__(s, S, R, T, named, name=''): s.S, s.R, s.T, s.named, s.name = S, R, T, named, name
    @property
    def n(s): return len(s.T)


def one_root(skeleton):
    root = skeleton[0]['name']
    return [dict(b, parent=b['parent'] or (root if i else '')) for i, b in enumerate(skeleton)]


class Rig:
    def __init__(s, model):
        sk = model['skeleton']
        if any(not b['parent'] for b in sk[1:]): sk = one_root(sk)
        at = {}
        for i, b in enumerate(sk): at.setdefault(b['name'], i)
        s.names = [b['name'] for b in sk]
        s.at = at
        s.parent = np.array([at.get(b['parent'], -1) if b['parent'] and at.get(b['parent']) != i else -1
                             for i, b in enumerate(sk)])
        s.comp = np.array([bool(b.get('flags', 0) & 1) for b in sk])
        s.bs = np.array([b['scale'] for b in sk], float)
        s.br = np.array([b['rotation'] for b in sk], float)
        s.bt = np.array([b['translation'] for b in sk], float)
        order, seen = [], set()
        def walk(i):
            while i not in seen and s.parent[i] >= 0 and s.parent[i] not in seen: walk(s.parent[i])
            if i not in seen:
                seen.add(i)
                order.append(i)
        for i in range(len(sk)): walk(i)
        s.order = order
        s.top = [i for i in range(len(sk)) if s.parent[i] == 0]  # (joints on the root, which the game places itself)
        s._points(model)
        W = np.zeros((len(sk), 4, 4))  # (the bind pose as the converter works it out: plain products)
        L = np.zeros((len(sk), 4, 4))
        L[:, :3, :3] = euler_matrix(s.br) * s.bs[:, None, :]
        L[:, :3, 3] = s.bt
        L[:, 3, 3] = 1
        for i in order: W[i] = L[i] if s.parent[i] < 0 else W[s.parent[i]] @ L[i]
        s.inv = np.linalg.pinv(W)[:, :3]

    def _points(s, model):
        P, J, X, s.parts = [], [], [], []
        n = 0
        for mesh in model['meshes']:
            m = (model.get('materials') or {}).get(mesh['material']) or {}
            if m.get('skip') or (mesh.get('skip') and not mesh.get('_appear')) or not mesh['triangles']:
                continue
            v = np.asarray(mesh['positions'], float)
            w = mesh['weights']
            idx = np.zeros((len(v), 4), int)
            wt = np.zeros((len(v), 4))
            for i, ws in enumerate(w):
                ws = sorted(((b, x) for b, x in ws if x > 0), key=lambda p: -p[1])[:4] or [(0, 1.0)]
                t = sum(x for _b, x in ws)
                q = [(b, round(x / t / .1) * .1) for b, x in ws]
                q = [(b, x) for b, x in q if x > 0] or [(ws[0][0], 1.0)]
                q[0] = (q[0][0], q[0][1] + 1 - sum(x for _b, x in q))
                for k, (b, x) in enumerate(q):
                    idx[i, k] = b
                    wt[i, k] = x
            used = np.zeros(len(v), bool)
            t = np.asarray(mesh['triangles'], int).reshape(-1, 3)
            t = t[(t < len(v)).all(1)]
            used[t.ravel()] = True
            P.append(v)
            J.append(idx)
            X.append(wt)
            s.parts.append(dict(name=mesh['name'], a=n, b=n + len(v), appear=bool(mesh.get('_appear')),
                                idle=bool(mesh.get('_idle', True)), used=used, tris=t + n))
            n += len(v)
        s.P = np.concatenate(P) if P else np.zeros((1, 3))
        s.J = np.concatenate(J) if J else np.zeros((1, 4), int)
        s.W = np.concatenate(X) if X else np.tile([1., 0, 0, 0], (1, 1))

    def shown(s, mot=None, frame=0):
        """the points drawn at a frame of a motion, without the parts it hides"""
        ok = np.zeros(len(s.P), bool)
        vis = (mot or {}).get('visibility') or {}
        for p in s.parts:
            v = vis.get(p['name'])
            on = v[min(int(frame), len(v) - 1)] if v else (p['idle'] if p['appear'] else True)
            if on: ok[p['a']:p['b']] = p['used']
        return ok if ok.any() else np.ones(len(s.P), bool)

    def arrays(s, mot, frames=None, name=''):
        """a motion's tracks as a Clip, `frames`: the (fractional) frames to take, all of them by default"""
        n = int(mot['frames']) + 1
        T_ = np.arange(n, dtype=float) if frames is None else np.asarray(frames, float)
        F = len(T_)
        S = np.repeat(s.bs[None], F, 0)
        R = np.repeat(s.br[None], F, 0)
        T = np.repeat(s.bt[None], F, 0)
        named = np.zeros((len(s.names), 3), bool)
        for nm, mb in mot['bones'].items():
            i = s.at.get(nm)
            if i is None: continue
            tr = mb['tracks']
            rot = None
            key = [_keys(x) for x in tr]
            for c in range(9):
                if key[c] is None: continue
                named[i, c // 3] = True
                if 3 <= c < 6 and not mb.get('is_axis_angle') and key[3] and key[4] and key[5]:
                    rot = True
                    continue
                (S, R, T)[c // 3][:, i, c % 3] = np.interp(T_, *key[c])
            if rot:
                f = key[3][0]
                e = np.stack([key[c][1] if len(key[c][0]) == len(f) else np.interp(f, *key[c]) for c in (3, 4, 5)],
                             1)
                q = euler_quat(e)
                j = np.clip(np.searchsorted(f, T_, side='right') - 1, 0, len(f) - 1)
                k = np.minimum(j + 1, len(f) - 1)
                d = np.where(k > j, f[k] - f[j], 1)
                t = np.clip((T_ - f[j]) / d, 0, 1)
                R[:, i] = np.where((t < 1e-9)[:, None], e[j], quat_euler(slerp(q[j], q[k], t)))
        return Clip(S, R, T, named, name)

    def world(s, S, R, T):
        F, B = T.shape[:2]
        W = np.zeros((F, B, 3, 4))
        own = S.copy()
        acc = [None] * B
        Rm = euler_matrix(R)
        for i in s.order:
            p = s.parent[i]
            if p >= 0 and s.comp[i]:
                d = S[:, p]
                own[:, i] = np.where(np.abs(d) > 1e-4, S[:, i] / np.where(np.abs(d) > 1e-4, d, 1), S[:, i])
            ps = acc[p] if p >= 0 else None
            acc[i] = own[:, i] * ps if ps is not None else own[:, i]
            L = Rm[:, i] * own[:, i][:, None, :]
            if ps is not None:
                L = L * (ps[:, None, :] * _recip(ps)[:, :, None])
                G = W[:, p]
                W[:, i, :, :3] = G[:, :, :3] @ L
                W[:, i, :, 3] = np.einsum('fij,fj->fi', G[:, :, :3], T[:, i]) + G[:, :, 3]
            else:
                W[:, i, :, :3] = L
                W[:, i, :, 3] = T[:, i]
        return W

    def skin(s, W, pick=None):
        """points of every frame of W; pick: an index array or mask of points"""
        P, J, X = (s.P, s.J, s.W) if pick is None else (s.P[pick], s.J[pick], s.W[pick])
        M = np.empty_like(W)
        M[..., :3] = W[..., :3] @ s.inv[None, :, :, :3]
        M[..., 3] = np.einsum('fbij,bj->fbi', W[..., :3], s.inv[:, :, 3]) + W[..., 3]
        out = np.zeros((len(W), len(P), 3))
        H = np.concatenate([P, np.ones((len(P), 1))], 1)
        for k in range(4):
            w = X[:, k]
            on = np.nonzero(w)[0]
            if len(on):
                out[:, on] += np.einsum('fvij,vj->fvi', M[:, J[on, k]], H[on]) * w[on][None, :, None]
        return out

    def points(s, clip, frames=None, pick=None):
        f = slice(None) if frames is None else np.asarray(frames, int)
        return s.skin(s.world(clip.S[f], clip.R[f], clip.T[f]), pick)


def _keys(t):
    """a track's (frames, values)"""
    if t is None or len(t) == 0: return None
    return np.array([k[0] for k in t], float), np.array([k[1] for k in t], float)


def _recip(x): return np.where(np.abs(x) < 1e-10, 0.0, 1.0 / np.where(np.abs(x) < 1e-10, 1.0, x))


def tracks(rig, clip):
    """a Clip as a plain motion ('frames', 'bones'): every joint the clip names, or that leaves its bind pose"""
    out = {}
    F = clip.n
    bind = (rig.bs, rig.br, rig.bt)
    for i, nm in enumerate(rig.names):
        if rig.at[nm] != i: continue
        t = [[] for _ in range(9)]
        any_ = False
        for g, A in enumerate((clip.S, clip.R, clip.T)):
            v = A[:, i]
            if not (clip.named[i, g] or np.abs(v - bind[g][i]).max() > 1e-6): continue
            any_ = True
            for c in range(3): t[g * 3 + c] = [(f, float(x), 0.0) for f, x in enumerate(v[:, c])]
        if any_: out[nm] = {'is_axis_angle': False, 'tracks': t}
    return {'frames': F - 1, 'loop': False, 'bones': out, 'visibility': {}, 'constants': {}, 'uv': {}}
