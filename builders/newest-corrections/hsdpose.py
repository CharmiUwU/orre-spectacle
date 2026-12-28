"""The world matrices of a model's joints as the game itself builds them: a joint without the classical scaling flag keeps the scale gathered from its parents on its
own axes, so nothing is sheared. poses(model, motion, frames) -> (frames, joints, 3, 4)."""
import numpy as np
import model as M

ROT, TRA, SCA = M.J_ROTX, M.J_TRAX, M.J_SCAX
CLASSICAL = 8


def srt(model, anim, T):
    """each joint's scale, turn and place at every frame: (joints, frames, 3) each"""
    J = model.joints
    s = np.empty((len(J), len(T), 3))
    r = np.empty_like(s)
    p = np.empty_like(s)
    for i, x in enumerate(J):
        s[i], r[i], p[i] = x.scale, x.rot, x.pos
        a = anim.joints.get(i) if anim else None
        if not a:
            continue
        for tr in a.tracks:
            if not tr.keys:
                continue
            for d, first in ((r, ROT), (p, TRA), (s, SCA)):
                if first <= tr.kind <= first + 2:
                    d[i, :, tr.kind - first] = [M.track_value(tr, min(float(t), a.end)) for t in T]
    return s, r, p


def recip(x):
    small = np.abs(x) < 1e-10
    return np.where(small, 0.0, 1.0 / np.where(small, 1.0, x))


def poses(model, anim, T):
    s, r, p = srt(model, anim, T)
    J = model.joints
    W = np.zeros((len(J), len(T), 3, 4))
    gathered = [None] * len(J)
    c, n = np.cos(r), np.sin(r)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = n[..., 0], n[..., 1], n[..., 2]
    R = np.empty((len(J), len(T), 3, 3))
    R[..., 0, 0] = cz * cy
    R[..., 1, 0] = sz * cy
    R[..., 2, 0] = -sy
    R[..., 0, 1] = cz * sx * sy - cx * sz
    R[..., 1, 1] = sz * sx * sy + cx * cz
    R[..., 2, 1] = cy * sx
    R[..., 0, 2] = cz * cx * sy + sx * sz
    R[..., 1, 2] = sz * cx * sy - sx * cz
    R[..., 2, 2] = cy * cx
    for i, x in enumerate(J):
        q = x.parent
        ps = gathered[q] if q >= 0 else None
        if x.flags & CLASSICAL:
            gathered[i] = ps
        else:
            gathered[i] = s[i] * ps if ps is not None else s[i]
        L = R[i] * s[i][:, None, :]
        if ps is not None:
            L = L * (ps[:, None, :] * recip(ps)[:, :, None])
        if q >= 0:
            P = W[q]
            W[i, :, :, :3] = P[:, :, :3] @ L
            W[i, :, :, 3] = np.einsum('fij,fj->fi', P[:, :, :3], p[i]) + P[:, :, 3]
        else:
            W[i, :, :, :3] = L
            W[i, :, :, 3] = p[i]
    return W.transpose(1, 0, 2, 3)


def pose(model, anim, frame):
    return poses(model, anim, [frame])[0]
