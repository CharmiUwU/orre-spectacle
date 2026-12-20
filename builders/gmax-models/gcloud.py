import os
"""gcloud.py: Sword's red Gigantamax cloud (bin/archive/g_effect/g_effect.gfpak: the model with 33 puff meshes, material
G_poke_Cloud_MT / FxGpokeCloudShader, and its 150-frame motion eg_cmn_cloud01), posed at a frame of its motion:
cloud_meshes(frame) -> [(positions in cloud space, normals, triangles)], each puff skinned to one joint.
As a script: gcloud.py OUT.png [FRAME]: top and side views of the posed cloud (points), for judging."""
import math, struct, sys
import gfpak, sword
from fb import T
G = os.path.join(os.environ['SWORD_BIN'],'archive/g_effect/g_effect.gfpak')
MODEL_INDEX, MOTION_INDEX = 7, 1      # (g_effect's file order: 7 = the cloud model, 1 = eg_cmn_cloud01; 11/3 the _crw copies)
CLOUD_RGB = (1.0, 0.0, 0.0089)        # G_poke_Cloud_MT ConstantColor01
SHADOW_RGB = (0.1286, 0.0715, 0.0549)  # its Shadow_Color
RIM_RGB = (2.5371, 0.0, 0.1706)       # its RimColor (RimPower 5, RimStrength 2)


def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return (aw*bx + ax*bw + ay*bz - az*by, aw*by - ax*bz + ay*bw + az*bx, aw*bz + ax*by - ay*bx + az*bw, aw*bw - ax*bx - ay*by - az*bz)


def qrot(q, v):
    x, y, z, w = q; vx, vy, vz = v
    t = (2*(y*vz - z*vy), 2*(z*vx - x*vz), 2*(x*vy - y*vx))
    return (vx + w*t[0] + y*t[2] - z*t[1], vy + w*t[1] + z*t[0] - x*t[2], vz + w*t[2] + x*t[1] - y*t[0])


def e2q(e):
    cx, sx = math.cos(e[0]/2), math.sin(e[0]/2); cy, sy = math.cos(e[1]/2), math.sin(e[1]/2)
    cz, sz = math.cos(e[2]/2), math.sin(e[2]/2)
    return (sx*cy*cz - cx*sy*sz, cx*sy*cz + sx*cy*sz, cx*cy*sz - sx*sy*cz, cx*cy*cz + sx*sy*sz)


_cache = {}


def _load():
    if 'm' not in _cache:
        g = gfpak.GFPak(G)
        _cache['m'] = sword.read_model(g.read_index(MODEL_INDEX))
        d = g.read_index(MOTION_INDEX)
        r = T.root(d); frames = r.table(0).sc(1, 'I')
        vec = lambda b, o: struct.unpack_from('<3f', b, o)
        q = lambda b, o: sword.quat(*struct.unpack_from('<3H', b, o))
        tracks = {}
        for bt in (r.table(1).vtables(0) if r.has(1) else []):
            tracks[bt.str(0)] = (sword._track(bt.table(2) if bt.has(2) else None, bt.sc(1, 'B'), frames, vec, 12),
                                 sword._track(bt.table(4) if bt.has(4) else None, bt.sc(3, 'B'), frames, q, 6),
                                 sword._track(bt.table(6) if bt.has(6) else None, bt.sc(5, 'B'), frames, vec, 12))
        _cache['t'], _cache['frames'] = tracks, frames
    return _cache['m'], _cache['t'], _cache['frames']


def world(frame):
    """each bone's (rotation quat, translation, scale) in cloud space at a frame (scale inherited multiplicatively);
    frame None: the bind pose"""
    m, tracks, frames = _load()
    sk = m['skeleton']; W = {}
    f = frame % frames if frame is not None else 0
    for i, b in enumerate(sk):
        t = tracks.get(b['name']) if frame is not None else None
        loc = t[2][f] if t and t[2] else tuple(b['translation'])
        rot = t[1][f] if t and t[1] else e2q(b['rotation'])
        scl = t[0][f] if t and t[0] else tuple(b.get('scale') or (1.0, 1.0, 1.0))
        pi = b['parent_index']
        if 0 <= pi < len(sk) and pi != i:
            pq, pp, ps = W[pi]
            sl = tuple(loc[k] * ps[k] for k in range(3))
            W[i] = (qmul(pq, rot), tuple(pp[k] + qrot(pq, sl)[k] for k in range(3)), tuple(ps[k] * scl[k] for k in range(3)))
        else:
            W[i] = (rot, tuple(loc), tuple(scl))
    return W


def unbind(B, bi, v, n):
    """a bind-pose point and normal into the joint's own space (the inverse of its bind world transform)"""
    q, t, s = B[bi]
    qi = (-q[0], -q[1], -q[2], q[3])
    lv = qrot(qi, tuple(v[k] - t[k] for k in range(3)))
    return tuple(lv[k] / (s[k] or 1.0) for k in range(3)), qrot(qi, n[:3])


def cloud_meshes(frame=0):
    m, _t, _f = _load()
    W = world(frame); B = world(None)
    out = []
    for me in m['meshes']:
        pos, nrm = [], []
        for v, n, w in zip(me['positions'], me['normals'], me['weights']):
            p = [0.0, 0.0, 0.0]; nn = [0.0, 0.0, 0.0]
            for bi, wt in w:
                q, t, s = W[bi]
                lv, ln = unbind(B, bi, v, n)
                sp = qrot(q, (lv[0] * s[0], lv[1] * s[1], lv[2] * s[2]))
                sn = qrot(q, ln)
                for k in range(3):
                    p[k] += wt * (sp[k] + t[k]); nn[k] += wt * sn[k]
            l = math.sqrt(sum(x * x for x in nn)) or 1.0
            pos.append(tuple(p)); nrm.append(tuple(x / l for x in nn))
        out.append({'name': me['name'], 'positions': pos, 'normals': nrm, 'faces': me.get('faces') or me.get('triangles_list'),
                    'raw': me})
    return out


