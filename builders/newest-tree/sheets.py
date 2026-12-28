"""What is done to a model's meshes before its skins are baked: flames raised by their map, the inside of clear skins, sheets
that show from both sides, eyes moved back under their lids."""
import copy
import math

import numpy as np

from materials import IDENT, opacity, params, shader
from named import FAR, OUT

OPEN = 1.2                            # (free edges against a piece's size: a sheet has many, a body's hole few)


def picture(fs, folder, name, layout):
    """one of a model's pictures, at 512 at most"""
    import bntx
    try:
        d = fs.read(folder + (layout['mdl'] if layout else '') + name)
    except Exception:
        d = None
    if not d:
        return None
    w, h, px = bntx.decode(bntx.textures(d)[0], 512)
    return {'width': w, 'height': h, 'rgba': px}


def _welded(P, step):
    """(corner number of each vertex by its place, how many places)"""
    u, at = np.unique(step(P), axis=0, return_inverse=True)
    return at.reshape(-1), len(u)


def _joined(W, n):
    """the piece each welded corner belongs to: triangles joined over corners"""
    root = np.arange(n)
    while True:
        low = root[W].min(1)
        new = root.copy()
        for c in range(3):
            np.minimum.at(new, W[:, c], low)
        new = new[new]
        if (new == root).all():
            return root
        root = new


# ---- normals ----
def turned_round(n, up=1.05):
    """a normal turned half round the upright axis, so that it faces whoever looks at the inside from any side, and lifted
    towards the sky, so that the foot of a clear ball is a little darker, not black"""
    x, y, z = -n[0], n[1] + up, -n[2]
    k = 1 / max(1e-6, math.sqrt(x * x + y * y + z * z))
    return (x * k, y * k, z * k)


def bent(n):
    """a normal of something light passes through: neither side is ever dark"""
    x, y, z = .5 * n[0], abs(n[1]) + .6, .5 * n[2]
    l = (x * x + y * y + z * z) ** .5
    return (x / l, y / l, z / l) + tuple(n[3:])


# ---- shapes ----
def raise_flames(model, mats, fs, folder, layout):
    """flames, smoke and slime stand out from their mesh by their DisplacementMap (its height in metres), along the normal"""
    for name, m in mats.items():
        h = m['floats'].get('DisplacementHeight') or 0.0
        pic = m['maps'].get('DisplacementMap')
        if not h or not pic or params(m).get('EnableDisplacementMap') != 'True':
            continue
        t = picture(fs, folder, pic, layout)
        if not t:
            continue
        W, H = t['width'], t['height']
        px = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(H, W, 4)[:, :, 0].astype(np.float32) / 255
        if px.max() < .02:
            continue
        q = m['vec4'].get('UVScaleOffset3') or IDENT
        key = 'uv1' if (m.get('_ints') or {}).get('UVIndexLayer3') == 1 else 'uv0'
        for me in model['meshes']:
            if me['material'] != name or not me.get(key) or not me.get('normals'):
                continue
            P, N, U = np.array(me['positions'], float), np.array(me['normals'], float)[:, :3], np.array([u[:2] for u in me[key]], float)
            x, y = (U[:, 0] - q[2]) * (q[0] or 1) * W - .5, (U[:, 1] + q[3]) * (q[1] or 1) * H - .5
            i, j = np.floor(x).astype(int), np.floor(y).astype(int)
            a, b = x - i, y - j
            v = (px[j % H, i % W] * (1 - a) + px[j % H, (i + 1) % W] * a) * (1 - b) + (px[(j + 1) % H, i % W] * (1 - a) + px[(j + 1) % H, (i + 1) % W] * a) * b
            red = [c[0] for c in me.get('colors') or ()]
            if len(red) == len(v):                                   # (the mesh's own red says where: none round Muk's eyes)
                v = v * np.clip(np.array(red, float) / (255.0 if max(red) > 1.5 else 1.0), 0, 1)
            same, n = _welded(P, lambda P: P.round(3))
            c = np.bincount(same, minlength=n)
            v = (np.bincount(same, v, n) / c)[same]
            N = np.stack([np.bincount(same, N[:, k], n)[same] for k in range(3)], 1)
            l = np.linalg.norm(N, axis=1, keepdims=True)
            N = np.where(l > 1e-6, N / np.maximum(l, 1e-6), 0)
            P += N * (v * h * 100.0)[:, None]
            me['positions'] = [tuple(p) for p in P.tolist()]


def add_far(model, sets, fs, folder, layout):
    """the far inside of a clear skin, as a solid part of its own (FAR); where the skin itself is solid, none is needed"""
    for (mid, name), how in FAR.items():
        if name not in sets[0] or sets[0][name].get('_model') != mid:
            continue
        new = name + '_far'
        add = []
        m = sets[0][name]
        pic = m['maps'].get('BaseColorMap')
        t = picture(fs, folder, pic, layout) if pic else None
        q = m['vec4'].get('UVScaleOffset') or IDENT
        for me in model['meshes']:
            if me['material'] != name or not me['triangles']:
                continue
            T = np.array(me['triangles'])
            take = np.ones(len(T), bool)
            if t:
                U = np.array([u[:2] for u in me['uv0']], float)[T].mean(1)
                W, H = t['width'], t['height']
                A = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(H, W, 4)[:, :, 3]
                take = A[np.floor((U[:, 1] * q[1] + q[3]) % 1 * H).astype(int).clip(0, H - 1), np.floor((U[:, 0] * q[0] + q[2]) % 1 * W).astype(int).clip(0, W - 1)] < 235
            if not take.any():
                continue
            used, idx = np.unique(T[take], return_inverse=True)
            idx = idx.reshape(-1, 3)
            n = len(me['positions'])
            x = {k: ([v[i] for i in used.tolist()] if isinstance(v, (list, tuple)) and len(v) == n and k != 'triangles' else v) for k, v in me.items()}
            x.update(material=new, name=me['name'] + '_far', triangles=[(a, c, b) for a, b, c in idx.tolist()])
            for k in ('normals', 'tangents', 'binormals'):
                if x.get(k):
                    x[k] = [tuple(-c for c in v[:3]) + tuple(v[3:]) for v in x[k]]
            add.append(x)
        if not add:
            continue
        model['meshes'] = list(model['meshes']) + add
        for ms in sets:
            m = ms[name]
            m['_cull'] = None
            own = ms.get(how['behind'][0])
            if own and own['vec4'].get(how['behind'][1]):
                m['_behind'] = tuple(own['vec4'][how['behind'][1]][:3])
            m = ms[new] = dict(copy.deepcopy(m), name=new, alpha_type='Opaque')
            m.pop('_behind', None)
            m['vec4']['BaseColor'] = tuple((m['vec4'].get('BaseColor') or (1, 1, 1))[:3]) + (1.0,)
        for k in ('material_textures', 'shiny_material_textures'):
            if name in model.get(k, {}):
                model[k][new] = model[k][name]


def bring_out(model, model_id):
    """small loose things brought from inside a solid cloud to its surface (OUT): each moved straight away from the middle of
    the cloud piece it is in, until half of it stands out"""
    def pieces(me):
        P, T = np.array(me['positions'], float), np.array(me['triangles'])
        at, n = _welded(P, lambda P: P.round(2))
        W = at[T]
        root = _joined(W, n)
        return P, T, root[W[:, 0]], root[at]
    for (mid, name), cloud in OUT.items():
        if mid != model_id:
            continue
        C = []
        for me in model['meshes']:
            if me['material'] != cloud:
                continue
            P, T, tp, _v = pieces(me)
            for q in np.unique(tp):
                X = P[T[tp == q]]
                C.append(((X.reshape(-1, 3).min(0) + X.reshape(-1, 3).max(0)) / 2, X))
        for me in model['meshes']:
            if me['material'] != name or not (C or isinstance(cloud, float)):
                continue
            P, T, _t, vp = pieces(me)
            for q in np.unique(vp):
                k = vp == q
                p = P[k]
                c = (p.min(0) + p.max(0)) / 2
                if isinstance(cloud, float):
                    d = c * (1.0, 0.0, 1.0)
                    P[k] += d / max(1e-6, np.linalg.norm(d)) * cloud
                    continue
                middle, X = min(C, key=lambda x: np.linalg.norm(x[0] - c))
                d = c - middle
                l = np.linalg.norm(d)
                d = d / l if l > 1e-6 else np.array([0.0, 0.0, 1.0])
                # (how far a ray from the middle runs until it leaves the cloud)
                e1, e2 = X[:, 1] - X[:, 0], X[:, 2] - X[:, 0]
                h = np.cross(d, e2)
                a = (e1 * h).sum(1)
                ok = np.abs(a) > 1e-9
                f = 1 / np.where(ok, a, 1)
                s = middle - X[:, 0]
                u = f * (s * h).sum(1)
                qv = np.cross(s, e1)
                v = f * (qv @ d)
                t = f * (e2 * qv).sum(1)
                ok &= (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0)
                if ok.any() and t[ok].max() > l:
                    P[k] += d * (t[ok].max() - l)
            me['positions'] = [tuple(x) for x in P.tolist()]


def add_backs(model, mats):
    """a wing, a petal, a ribbon: one sheet the games draw from both sides. With one set of normals its far side is lit as if
    it were the near one (Beedrill's wings dark grey from behind). Each open sheet gets a back of its own: the same triangles
    turned round, their normals too. A closed part never shows its inside and stays as it is"""
    done = set()
    for me in model['meshes']:
        m = mats.get(me['material']) or {}
        if m.get('_cull') != 'none' or me.get('skip') or not me['triangles'] or not me.get('normals') or shader(m) == 'Unlit':
            continue
        kind = opacity(m)[0]
        if kind == 'add':                                            # (light has no sides)
            continue
        P, T = np.array(me['positions'], float), np.array(me['triangles'])
        size = float(np.ptp(P, axis=0).max()) or 1.0
        at, corners = _welded(P, lambda P: np.round(P / size * 4000).astype(np.int64))
        W = at[T]
        good = (W[:, 0] != W[:, 1]) & (W[:, 1] != W[:, 2]) & (W[:, 0] != W[:, 2])
        piece = _joined(W, corners)[W[:, 0]]
        E = np.sort(np.concatenate([W[:, [0, 1]], W[:, [1, 2]], W[:, [2, 0]]]), axis=1)
        live = np.tile(good, 3)
        code = E[:, 0].astype(np.int64) * (corners + 1) + E[:, 1]
        _c, inv, n = np.unique(code[live], return_inverse=True, return_counts=True)
        free = np.zeros(len(code), bool)
        free[live] = n[inv.reshape(-1)] == 1
        twin = {}                                                    # (a triangle that is there already, turned round)
        for i, t in enumerate(np.sort(W, axis=1).tolist()):
            twin.setdefault(tuple(t), []).append(i)
        double = np.zeros(len(W), bool)
        for v in twin.values():
            if len(v) > 1:
                double[v] = True
        take = np.zeros(len(T), bool)
        for q in np.unique(piece):
            k = (piece == q) & good
            n = int(k.sum())
            if not n:
                continue
            edges = free[np.tile(k, 3) & live].sum() / max(1.0, n ** .5)
            if edges < OPEN or double[k].mean() >= .5 or n > 1500:   # (more: a body with loose ends, Chien-Pao's)
                continue
            if kind in ('straight', 'pre'):                          # (see-through: a flat sheet has two sides; a dome's inside would only lie over its front)
                g = np.cross(P[T[k][:, 1]] - P[T[k][:, 0]], P[T[k][:, 2]] - P[T[k][:, 0]])
                if np.linalg.norm(g.sum(0)) < .8 * np.linalg.norm(g, axis=1).sum():
                    continue
            take |= k
        if not take.any():
            continue
        used, idx = np.unique(T[take], return_inverse=True)
        base = len(P)
        idx = idx.reshape(-1, 3) + base
        wing = 'wing' in (me.get('shape') or '').lower()
        for key, v in list(me.items()):
            if not isinstance(v, (list, tuple)) or len(v) != base or key == 'triangles':
                continue
            add = [v[i] for i in used.tolist()]
            if key in ('normals', 'tangents', 'binormals'):          # (the relief stands out on one side and in on the other)
                add = [tuple(-x for x in a) for a in add]
            v = list(v)
            if wing and key == 'normals':                            # (light passes through an insect's wing)
                for i in used.tolist():
                    v[i] = bent(v[i])
                add = [bent(a) for a in add]
            me[key] = v + add
        me['triangles'] = list(me['triangles']) + [(a, c, b) for a, b, c in idx.tolist()]
        done.add(me['material'])
    # (each side now shows only from its own. A closed see-through part too: its inside would lie over its front, unsorted: Rabsca's
    # ball, Toedscool's domes)
    done |= {name for name, m in mats.items() if m.get('_cull') == 'none' and opacity(m)[0] in ('straight', 'pre')}
    for name in done:
        for ms in (model['materials_raw'], model['rare_materials_raw']):
            if name in ms:
                ms[name]['_cull'] = None


def drop_strips(me):
    """a mesh without its level faces at the very front"""
    P, T = np.array(me['positions'], float), np.array(me['triangles'])
    e = P[T]
    n = np.cross(e[:, 1] - e[:, 0], e[:, 2] - e[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]
    gone = (np.abs(n[:, 1]) > .95) & (e.mean(1)[:, 2] > .75 * P[:, 2].max())
    me['triangles'] = [t for t, g in zip(me['triangles'], gone) if not g]


def tuck(me, by):
    """a mesh moved back by so much, against the mean of its normals"""
    n = np.array(me['normals'], float)[:, :3].mean(0)
    n *= by / max(float(np.linalg.norm(n)), 1e-9)
    me['positions'] = [tuple(float(p[q]) - float(n[q]) for q in range(3)) + tuple(p[3:]) for p in me['positions']]
