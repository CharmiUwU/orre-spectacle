"""The shades Sword and Shield paint on their Pokemon, in two pictures the shared baker leaves out.

 - NormalMapTex: directions in the body's own space (x, y, z straight, V upwards, the material's NormalMapUVScale): they
   agree with the mesh's normals to .995 in the middle, and differ where the games' artists drew the light otherwise:
   ribs, scales, folds, feathers;
 - AmbientTex, green, in the colour picture's space: parts that are always in the shade (under a chin, inside an ear). A
   shaded place shows its colour times ConstantColorSd0, a factor of light.
Both go into the colour picture before anything else is baked: relief as the baker does it for the other games, the painted
shade by the material's own shade colour, less where the body turns from the light by itself (the game's own light darkens
it there already).
"""
import numpy as np

import swordfix as F

AGREE = .3  # (a painted direction whose cosine to the surface's own is less is another part's)
KEY, FILL, L = (0.0, 0.75, 0.66), (0.0, 0.2, -1.0), dict(key=1.0, fill=0.5, ambient=0.78, detail=0.9, form=0.55)


def factor(model, key, names, cells):
    """what the colour picture `key` is multiplied by (in light), (H, W, 3), or None; cells(material): every place its
    motions move an eye sheet to"""
    T, M = model['texture_data'], model['materials']
    t = T[key]
    W, H = t['width'], t['height']
    pix = lambda k: np.frombuffer(bytes(T[k]['rgba']), np.uint8).reshape(T[k]['height'], T[k]['width'], 4)
    unit = lambda a: a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-9)
    ky, fl = unit(np.array(KEY)), unit(np.array(FILL))
    wr = lambda n, l: np.maximum((n @ l + .35) / 1.35, 0)
    S0 = np.zeros(W * H)
    S1 = np.zeros(W * H)
    C = np.zeros(W * H)
    D = np.zeros((W * H, 3))
    some = False
    for me in model['meshes']:
        if me['material'] not in names or not me['triangles'] or not me.get('normals'): continue
        m = M[me['material']]
        v = m['values']
        g = lambda p, d=0.0: v.get(p, d) if v.get(p) is not None else d
        mp = m['maps']
        sw = m.get('switches') or {}
        P = (g('ColorUVScaleU', 1.0) or 1.0, g('ColorUVScaleV', 1.0) or 1.0, g('ColorUVTranslateU'),
             g('ColorUVTranslateV'), g('ColorBaseU'), g('ColorBaseV'))
        Q = (g('NormalMapUVScaleU', 1.0) or 1.0, g('NormalMapUVScaleV', 1.0) or 1.0, 0.0, 0.0, 0.0, 0.0)
        nm = pix(mp['NormalMapTex']) if sw.get('NormalMapEnable') and mp.get(
                'NormalMapTex') in T and 'dummy' not in mp['NormalMapTex'] else None
        am = pix(mp['AmbientTex']) if sw.get('AmbientMapEnable') and mp.get(
                'AmbientTex') in T and 'dummy' not in mp['AmbientTex'] else None
        if nm is None and am is None: continue
        some = True
        UV = F.corners(me, P)
        UN = F.corners(me, Q)
        I = np.array(me['triangles'], int).reshape(-1, 3)
        N = np.array([q[:3] for q in me['normals']], float)[I]
        wrap = m.get('wraps', {}).get('Col0Tex', (0, 0))
        sd = np.array((m.get('colours') or {}).get('ConstantColorSd0', (1, 1, 1))[:3], float)
        for j, b in F.spread(UV, W, H, 48):
            q = np.einsum('kc,tcx->tkx', b, UV[j]).reshape(-1, 2)
            n = unit(np.einsum('kc,tcx->tkx', b, N[j]).reshape(-1, 3))
            lg = wr(n, ky)
            s0 = L['ambient'] + (1 - L['ambient']) * (L['form'] * lg + 1 - L['form'])
            s1 = s0
            if nm is not None:
                h, w = nm.shape[:2]
                z = np.einsum('kc,tcx->tkx', b, UN[j]).reshape(-1, 2)
                wn = m.get('wraps', {}).get('NormalMapTex', (0, 0))
                d = unit(nm[np.minimum((F.fold(z[:, 1], wn[1]) * h).astype(int), h - 1),
                            np.minimum((F.fold(z[:, 0], wn[0]) * w).astype(int), w - 1)][:, :3] / 127.5 - 1)
                d = np.where(((d * n).sum(1) < AGREE)[:, None], n, d)
                ln = wr(d, ky)
                s1 = s0 + (L['detail'] * L['key'] * (ln - lg) + L['fill'] * (wr(d, fl) - wr(n, fl)) * .3)
            for u, v_ in cells(me['material']):
                x, y = F.fold(q[:, 0] - u, wrap[0]), F.fold(q[:, 1] + v_, wrap[1])
                at = np.minimum((y * H).astype(int), H - 1) * W + np.minimum((x * W).astype(int), W - 1)
                S0 += np.bincount(at, s0, W * H)
                S1 += np.bincount(at, s1, W * H)
                C += np.bincount(at, minlength=W * H)
                if am is not None:
                    h, w = am.shape[:2]
                    a = am[np.minimum((y * h).astype(int), h - 1), np.minimum((x * w).astype(int), w - 1),
                           1] / 255.0 * np.clip(lg, 0, 1)
                    for c in range(3): D[:, c] += np.bincount(at, a * (1 - sd[c]), W * H)
    if not some: return None
    on = C > 0
    f = np.ones((W * H, 3))
    f[on] = (np.clip(S1[on] / np.maximum(S0[on], 1e-6), .2, 1.25))[:, None] * (1 - D[on] / C[on, None])
    f = f.reshape(H, W, 3)
    on = on.reshape(H, W)
    for _ in range(6):  # (carried out over the edges, as the baker does)
        s = np.zeros((H, W, 3))
        k = np.zeros((H, W))
        q = np.where(on[:, :, None], f, 0)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                s += np.roll(q, (dy, dx), (0, 1))
                k += np.roll(on, (dy, dx), (0, 1))
        new = ~on & (k > 0)
        f[new] = s[new] / k[new][:, None]
        on = on | new
    return f


def paint(model):
    """a look's colour pictures with both shades in them"""
    T, M = model['texture_data'], model['materials']
    by = {}
    info = model.get('_sf') or next((p['info'] for p in F.PLAN.values()), None)
    cells = info.cells if info else lambda n: [(0.0, 0.0)]
    for n, m in M.items():
        k = m['maps'].get('Col0Tex')
        eye = 'Eye' in n or 'Iris' in n or n in (model.get('_sword_eyes') or ())
        if k in T and 'dummy' not in k and m['shader'].startswith('PokeDefaultShader') and (info or not eye):
            by.setdefault(k, []).append(n)  # (skin round an eye is often part of the eye's picture)
    for k, names in by.items():
        f = factor(model, k, set(names), cells)
        if f is None: continue
        t = T[k]
        a = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4).copy()
        c = a[:, :, :3] / 255.0
        lin = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
        for n in names:  # (what shines keeps its light)
            m = M[n]
            e = T.get(m['maps'].get('EmissionMaskTex')) if (m.get('switches')
                                                            or {}).get('EmissionMaskEnable') else None
            if e and e['width'] > 32:
                q = np.frombuffer(bytes(e['rgba']), np.uint8).reshape(e['height'], e['width'], 4)[:, :, 0] / 255.0
                q = q[np.arange(t['height']) * e['height'] // t['height']][:,
                        np.arange(t['width']) * e['width'] // t['width']]
                f = f + (1 - f) * q[:, :, None]
        lin = np.clip(lin * f, 0, 1)
        a[:, :, :3] = np.clip(np.where(lin <= .0031308, lin * 12.92, 1.055 * lin ** (1 / 2.4) - .055) * 255 + .5, 0,
                              255).astype(np.uint8)
        T[k] = dict(t, rgba=a.tobytes())


def install():
    import skinbake as SB
    bake = SB.bake_sword
    def bake_sword(model, log=None):
        paint(model)
        return bake(model, log)
    SB.bake_sword = bake_sword
