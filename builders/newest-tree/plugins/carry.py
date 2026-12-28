"""Corrections made by hand in single looks. Every look not named here comes out byte for byte as without this module.

  Mega Tatsugiri (forms 1 Curly, 2 Droopy, 3 Stretchy): the three are ONE model, pm1056_51_00, with three bodies that sit at
  the same place in the file, their roe crowns hidden; the game places them by form. The form that Mega Evolved sits in the
  middle wearing its crown, the other two beside it beyond the spike rows. Its leaves are HOME's green, not neon.
  Mega Rayquaza: Z-A draws its sea green, mid grey and salmon by its own lights as emerald, black and orange; the numbers are
  tuned to HOME's picture. The rings' two layers fill the picture between them, so nothing white is left under them.
  Mega Heatran: the lava that shines through arms, feet and belly is a picture of its own
  (InsideEmissionParallaxIntensityMap, second UV set) shown where ParallaxMap says; without it they are plain red.
  Mega Dragalge's orbs: a glass ball round a red one; solid here, each point of the ball painted with what lies behind it seen
  level: violet above, red where the inner ball is.
  Mega Glimmora: the glass over its spike hid the red eyes: left out; spike pale steel as on HOME's picture, eyes the red of
  their light, no white sheen on the bulbs and leaves.
  Mega Baxcalibur and Mega Crabominable: the ice as bright as on HOME's picture. Baxcalibur's inner ice picture lies where its
  outer one does (mirrored, twice across), so that the purple is at the tips. Crabominable's mask is not dark from the shade
  of its mouth.
  Mega Golurk: bands and flames in the colours of Z-A's own icon.
  Mega Magearna: its picture named "black_msk" is white in the file, and the eyes' shine was painted all over them with it.
"""
import os

import numpy as np

from looks import LOOK

TATSU = 'pm1056_51_00'
SIDE_X, SIDE_Z = 24.0, 8.0  # (cm; measured against HOME's pictures)
# (the body in the middle, the one to its right (-x), to its left (+x))
LAYOUT = {'mega/978-1': ('c', 'a', 'b'), 'mega/978-2': ('b', 'c', 'a'), 'mega/978-3': ('a', 'b', 'c')}


def _place(model):
    """the two bodies at the sides moved out to them"""
    _mid, right, left = LAYOUT[LOOK['sub']]
    bones = model['skeleton']
    idx = {b['name']: i for i, b in enumerate(bones)}
    def under(i, root):
        while i >= 0:
            if i == root: return True
            p = bones[i]['parent_index']
            i = p if p != i else -1
        return False
    for letter, (X, Z) in {right: (-SIDE_X, SIDE_Z), left: (SIDE_X, -SIDE_Z)}.items():
        r = idx['root_waist_' + letter]
        b = bones[r]
        w = bones[b['parent_index']]
        if w['name'] != 'waist' or abs(w['rotation'][2] - 1.5708) > 1e-3:
            raise ValueError('Tatsugiri: the waist is not turned as it was')
        # (the waist is turned 90 degrees about z)
        t = b['translation']
        b['translation'] = (t[0], t[1] - X, t[2] + Z)
        sub = {i for i in range(len(bones)) if under(i, r)}
        for me in model['meshes']:
            new = []
            for p, ws in zip(me['positions'], me['weights']):
                f = sum(q for j, q in ws if j in sub) / (sum(q for _j, q in ws) or 1.0)
                new.append((p[0] + X * f, p[1], p[2] + Z * f) if f else p)
            me['positions'] = new


# ---- Mega Rayquaza ----
RQ = 'pm0384_51_00'
RQ_TUNE = [  # (materials, the layer's own colour, the new one; linear)
    (('body_a_00', 'body_b_00'), (0.066, 0.33, 0.198), (0.022, 0.225, 0.055)),  # body: emerald
    (('body_a_00', 'body_b_00'), (0.085, 0.1, 0.091), (0.0135, 0.016, 0.0145)),  # black sections
    (('body_a_00', 'body_b_00'), (0.068, 0.068, 0.08), (0.012, 0.012, 0.014)),  # shiny body: black
    (('body_a_00', 'body_b_00'), (0.06, 0.048, 0.06), (0.010, 0.008, 0.010)),  # shiny dark sections
    (('body_a_00', 'body_b_00'), (0.65, 0.098, 0.19), (0.68, 0.024, 0.041)),  # shiny trim: red
    (('body_b_01',), (0.8, 0.32, 0.16), (0.83, 0.09, 0.017)),  # orbs along the body: red-orange
    (('beam_a', 'beam_b'), (1.0, 0.371, 0.258), (0.955, 0.262, 0.013)),  # whisker rings: orange
    (('beam_a', 'beam_b'), (0.847, 0.305, 0.105), (0.85, 0.26, 0.03))]


def _rayquaza(model):
    for ms in _sets(model):
        for names, old, new in RQ_TUNE:
            for m in (ms[x] for x in names if x in ms):
                for k in range(1, 7):
                    c = m['vec4'].get('BaseColorLayer%d' % k)
                    if c and all(abs(a - b) < .0015 for a, b in zip(c[:3], old)):
                        m['vec4']['BaseColorLayer%d' % k] = tuple(new) + (1.0,)
                        if m['vec4'].get('ShadowingColorLayer%d' % k):
                            m['vec4']['ShadowingColorLayer%d' % k] = tuple(x * .55 for x in new) + (0.0,)
        for x in ('beam_a', 'beam_b'):  # (yellow and orange share the picture out between them: no white under them)
            if x in ms and ms[x]['vec4'].get('BaseColorLayer1'):
                ms[x]['vec4']['BaseColor'] = ms[x]['vec4']['BaseColorLayer1']
                ms[x]['shader'] = [(q, dict(p, BaseColorMultiply='True')) for q, p in ms[x]['shader']]


# ---- Mega Heatran ----
LAVA = ('pm0485_51_00', 'magma')


def _lava(tex, meshes, mask, lava):
    """the lava painted over the finished picture (first UV set), unshaded: black in its picture is no lava, its dark
    rims half of it"""
    N, H = tex['width'], tex['height']
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, N, 4).copy()
    pic = lambda t: np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4)[:, :,
            :3].astype(float)
    M, L = pic(mask), pic(lava)
    def read(P, u, v):
        h, w = P.shape[:2]
        x, y = (u % 1.) * w - .5, (v % 1.) * h - .5
        x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
        a, b = (x - x0)[:, None], (y - y0)[:, None]
        g = lambda i, j: P[j % h, i % w]
        return (g(x0, y0) * (1 - a) + g(x0 + 1, y0) * a) * (1 - b) + (g(x0, y0 + 1) * (1 - a)
                + g(x0 + 1, y0 + 1) * a) * b
    q = L.reshape(-1, 3)[::7]
    q = q[q.sum(1) > 48] // 8
    u, c = np.unique(q, axis=0, return_counts=True)
    ground = float((u[c.argmax()] * 8 + 4).max())
    lin = lambda c: np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
    srgb = lambda c: np.where(c <= .0031308, c * 12.92, 1.055 * np.clip(c, 1e-9, None) ** (1 / 2.4) - .055)
    done = np.zeros((H, N), bool)
    lit = np.zeros((H, N))
    new = np.zeros((H, N, 3))
    for me in meshes:
        A, B = me.get('uv0'), me.get('uv1')
        if not A or not B: continue
        for t in me['triangles']:
            p = np.array([A[i][:2] for i in t], float)
            p -= np.floor(p.min(0))
            r = np.array([B[i][:2] for i in t], float)
            w = p * (N, H)
            d = (w[1, 1] - w[2, 1]) * (w[0, 0] - w[2, 0]) + (w[2, 0] - w[1, 0]) * (w[0, 1] - w[2, 1])
            if abs(d) < 1e-9: continue
            x0, y0 = np.maximum(w.min(0) - 1.5, 0).astype(int)
            x1, y1 = np.minimum(w.max(0) + 1.5, (N - 1, H - 1)).astype(int)
            if x1 < x0 or y1 < y0: continue
            Y, X = np.mgrid[y0:y1 + 1, x0:x1 + 1]
            X, Y = X.ravel(), Y.ravel()
            cx, cy = X + .5, Y + .5
            a = ((w[1, 1] - w[2, 1]) * (cx - w[2, 0]) + (w[2, 0] - w[1, 0]) * (cy - w[2, 1])) / d
            b = ((w[2, 1] - w[0, 1]) * (cx - w[2, 0]) + (w[0, 0] - w[2, 0]) * (cy - w[2, 1])) / d
            c = 1 - a - b
            # (a texel and a half of margin round each piece, so that no seam shows)
            size = max(np.ptp(w[:, 0]), np.ptp(w[:, 1]), 1.)
            e = -1.5 / size
            k = (a >= e) & (b >= e) & (c >= e)
            inside = (a >= -1e-3) & (b >= -1e-3) & (c >= -1e-3)
            k &= inside | ~done[Y, X]
            if not k.any(): continue
            X, Y, a, b, c, inside = X[k], Y[k], a[k], b[k], c[k], inside[k]
            s = read(M, (X + .5) / N, (Y + .5) / H)[:, 0] / 255
            col = read(L, a * r[0, 0] + b * r[1, 0] + c * r[2, 0], a * r[0, 1] + b * r[1, 1] + c * r[2, 1])
            cov = np.clip(col.max(1) / ground, 0, 1)
            lit[Y, X] = np.where(cov > .02, s * cov, 0)
            new[Y, X] = np.clip(col / np.maximum(cov, .02)[:, None], 0, 255)
            done[Y, X] |= inside
    k = lit > .004
    base = lin(px[k][:, :3] / 255.)
    px[k, :3] = np.clip(srgb(base + (lin(new[k] / 255.) - base) * lit[k][:, None]) * 255 + .5, 0,
                        255).astype(np.uint8)
    return dict(tex, rgba=px.tobytes())


# ---- Mega Tatsugiri's leaves, Mega Glimmora ----
GLIMMORA = 'pm1071_51_00'
# (HOME, in light: 81 192 95, foot 79 200 131)
LEAVES = {'BaseColorLayer1': (0.10, 0.60, 0.25, 1.0), 'BaseColorLayer2': (0.07, 0.46, 0.105, 1.0)}
# (HOME: 111 138 172, its light side 157 188 216; the file says dark teal and leaves the rest to its mirror)
SPIKE = (0.21, 0.31, 0.46, 1.0)


def _sets(model):
    return list({id(x): x for x in (model['materials_raw'], model['rare_materials_raw'])}.values())


def _leaves(model):
    for ms in _sets(model): ms['body_e']['vec4'].update(LEAVES)


def _glimmora(model):
    for ms in _sets(model):
        ms['body_a_00']['vec4']['BaseColorLayer1'] = SPIKE
        # (nine times over, its red came out pink)
        for n in ('l_eye', 'r_eye'): ms[n]['floats']['EmissionIntensityLayer1'] = 1.0


# ---- Mega Golurk, Mega Crabominable, Mega Baxcalibur ----
GOLURK, CRAB, BAX = 'pm0623_51_00', 'pm0860_51_00', 'pm1055_51_00'
# (the bands and the flames by their own light; icon 255 227 129, 183 102 197)
GOLURK_TUNE = (((0.78, 0.491, 0.17), (0.78, 0.55, 0.17)), ((0.293, 0.102, 0.34), (0.33, 0.095, 0.39)))
# (the darkest the mouth's shade may make the mask in it, of 255: its icon shows it as bright as the crystals)
SHADE = 190


def _golurk(model):
    for ms in _sets(model):
        for m in ms.values():
            for k in range(1, 6):
                for q in ('BaseColorLayer%d' % k, 'EmissionColorLayer%d' % k):
                    for old, new in GOLURK_TUNE:
                        if m['vec4'].get(q) and all(abs(a - b) < .0015 for a, b in zip(m['vec4'][q][:3], old)):
                            m['vec4'][q] = new + tuple(m['vec4'][q][3:])
                            break


def _baxcalibur(model):
    for ms in _sets(model):
        for x in ('body_b_00', 'body_b_02'):
            m = ms[x]
            if m['maps']['BaseColorMap1'] != m['maps']['BaseColorMap']:
                raise ValueError('Baxcalibur: two different ice pictures')
            m['vec4']['UVScaleOffset1'] = m['vec4']['UVScaleOffset']
            if m.get('_wraps'):
                m['_wraps'] = dict(m['_wraps'], BaseColorMap1=m['_wraps']['BaseColorMap'])


def _less_shade(m, decode):
    """the reader of its pictures, with no shade deeper than SHADE"""
    name = m['maps'].get('OcclusionMap')
    def light(n):
        t = decode(n)
        if n != name or not t: return t
        px = bytearray(t['rgba'])
        for i in range(0, len(px), 4):
            if px[i] < SHADE: px[i] = px[i + 1] = px[i + 2] = SHADE
        return dict(t, rgba=bytes(px))
    return light


# ---- Mega Magearna's eyes ----
MAGEARNA = ('pm0882_51_00', 'pm0882_52_00')


def _no_shine(mats, decode):
    """a shine mask that is white all over is no shine"""
    q = mats[0]['maps'].get('HighlightMaskMap')
    t = decode(q) if q else None
    if t and min(t['rgba'][0::4]) > 250:
        for m in mats: m['maps'] = {k: v for k, v in m['maps'].items() if k != 'HighlightMaskMap'}


# ---- Mega Dragalge's orbs ----
DRAGALGE, SHELL, CORE = 'pm0710_51_00', 'body_b_02', 'body_b_03'
# (cm; how much of what is seen is the ball's own colour, and the inner one's)
ORB_DEEP, ORB_SHELL, ORB_CORE = 30.0, .45, .95


def _orbs(model):
    """what each point of the glass ball shows of the ball in it, painted on it"""
    raw = model['materials_raw']
    place = lambda n: raw[n].get('_space') or (0, (1.0, 1.0, 0.0, 0.0), (0, 0))
    def corners(name):
        sp = place(name)
        a, b, c, d = sp[1]
        P, N, U = [], [], []
        for me in model['meshes']:
            if me['material'] != name or me.get('skip'): continue
            T = np.array(me['triangles'])
            P.append(np.array(me['positions'], float)[T])
            N.append(np.array(me['normals'], float)[T])
            U.append(np.array([u[:2] for u in me['uv1' if sp[0] else 'uv0']], float)[T] * (a, b) + (c, d))
        return np.concatenate(P), np.concatenate(N), np.concatenate(U)
    (P, N, U), (Q, _n, V) = corners(SHELL), corners(CORE)
    e1, e2 = Q[:, 1] - Q[:, 0], Q[:, 2] - Q[:, 0]
    done = set()
    for td, mt in ((model['texture_data'], model['material_textures']),
                   (model.get('shiny_texture_data') or {}, model.get('shiny_material_textures') or {})):
        a, b = mt.get(SHELL), mt.get(CORE)
        if a not in td or b not in td or (id(td), a) in done: continue
        pic = lambda t: np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4)
        A, B = pic(td[a]).copy(), pic(td[b])[:, :, :3].astype(float)
        H, W = A.shape[:2]
        h, w = B.shape[:2]
        src = A[:, :, :3].astype(float)
        state = np.zeros((H, W), np.uint8)
        for p, n, u in zip(P, N, U):
            q = (u - np.floor(u.min(0))) * (W, H)
            D = (q[1, 1] - q[2, 1]) * (q[0, 0] - q[2, 0]) + (q[2, 0] - q[1, 0]) * (q[0, 1] - q[2, 1])
            if abs(D) < 1e-9: continue
            x0, y0 = np.floor(q.min(0) - 1.5).astype(int)
            x1, y1 = np.ceil(q.max(0) + 1.5).astype(int)
            Y, X = np.mgrid[y0:y1 + 1, x0:x1 + 1]
            X, Y = X.ravel(), Y.ravel()
            cx, cy = X + .5, Y + .5
            l0 = ((q[1, 1] - q[2, 1]) * (cx - q[2, 0]) + (q[2, 0] - q[1, 0]) * (cy - q[2, 1])) / D
            l1 = ((q[2, 1] - q[0, 1]) * (cx - q[2, 0]) + (q[0, 0] - q[2, 0]) * (cy - q[2, 1])) / D
            L = np.stack([l0, l1, 1 - l0 - l1], 1)
            m = L.min(1)
            X, Y = X % W, Y % H
            k = (m >= -.05) & ((state[Y, X] == 0) | ((m >= 0) & (state[Y, X] == 1)))
            if not k.any(): continue
            # (level, as the battle cameras look)
            X, Y, L, m = X[k], Y[k], L[k], m[k]
            o = L @ p
            d = -(L @ n)
            d[:, 1] = 0
            d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
            hv = np.cross(d[:, None], e2[None])
            det = (hv * e1).sum(2)
            ok = np.abs(det) > 1e-9
            f = 1 / np.where(ok, det, 1)
            s = o[:, None] - Q[None, :, 0]
            uu = f * (s * hv).sum(2)
            qv = np.cross(s, e1[None])
            vv = f * (qv * d[:, None]).sum(2)
            t = f * (qv * e2).sum(2)
            ok &= (uu >= 0) & (vv >= 0) & (uu + vv <= 1) & (t > 0) & (t <= ORB_DEEP)
            t = np.where(ok, t, 1e9)
            i = t.argmin(1)
            r = np.arange(len(i))
            hit = ok[r, i]
            uu, vv = uu[r, i], vv[r, i]
            c = V[i, 0] * (1 - uu - vv)[:, None] + V[i, 1] * uu[:, None] + V[i, 2] * vv[:, None]
            core = B[np.floor(c[:, 1] % 1 * h).astype(int).clip(0, h - 1),
                     np.floor(c[:, 0] % 1 * w).astype(int).clip(0, w - 1)]
            own = src[Y, X]
            k = 1 - ORB_SHELL
            new = own * (ORB_SHELL + k * (1 - ORB_CORE)) + core * k * ORB_CORE
            A[Y, X, :3] = np.where(hit[:, None], new, own).round().clip(0, 255).astype(np.uint8)
            state[Y, X] = np.where(m >= 0, 2, 1)
        A[:, :, 3] = 255
        td[a] = dict(td[a], rgba=A.tobytes(), kind='solid')
        done.add((id(td), a))
    for n in (SHELL, CORE):
        if model['materials'].get(n) is not None:
            model['materials'][n]['translucent'] = False
            model['materials'][n].pop('alpha', None)
    model['meshes'] = [me for me in model['meshes'] if me['material'] != CORE]


# ---- rows for the skins' own tables (named.py): brighter, and what is left out, dull or solid ----
LIGHT = {GOLURK: 1.75}
ICON = {**{(BAX, n): 1.6 for n in ('body_b_00', 'body_b_01', 'body_b_02')},
        **{(CRAB, n): 1.3 for n in ('body_a_01', 'body_b_01')}}
GONE = {(GLIMMORA, 'body_a_02')}
MATT = {(GLIMMORA, n) for n in ('body_a_00', 'body_a_01', 'body_b')}
SOLID = {(DRAGALGE, SHELL), (DRAGALGE, CORE)}


def install():
    import bake3, named, parts, run_trinity, skinbake, trinity
    named.LIGHT.update(LIGHT)
    named.ICON.update(ICON)
    for own, more in ((named.GONE, GONE), (named.MATT, MATT), (named.SOLID, SOLID)):
        own.update(more)
    attach = parts.attach
    def crowned(model, *a, **k):
        attach(model, *a, **k)
        if LOOK['sub'] in LAYOUT:
            want = '%s_ikura_%s_mesh_shape' % (TATSU, LAYOUT[LOOK['sub']][0])
            got = [m for m in model['meshes'] if m.get('shape') == want]
            if not got: raise ValueError('Tatsugiri: no roe crown ' + want)
            for m in got:
                m.pop('skip', None)
                m.pop('_appear', None)
    parts.attach = crowned
    load = trinity.load
    def placed(fs, folder, model_id, *a, **k):
        model = load(fs, folder, model_id, *a, **k)
        for mid, change in ((TATSU, _leaves), (GLIMMORA, _glimmora), (RQ, _rayquaza), (GOLURK, _golurk),
                            (BAX, _baxcalibur)):
            if model_id == mid: change(model)
        if LOOK['sub'] in LAYOUT: _place(model)
        return model
    trinity.load = placed
    bake = skinbake.bake_texture
    def bake_texture(mats, meshes, decode, target, log=None):
        m = mats[0]
        if m.get('_model') in MAGEARNA: _no_shine(mats, decode)
        if (m.get('_model'), m.get('name')) == (CRAB, 'body_b_00'):
            return bake(mats, meshes, _less_shade(m, decode), target, log)
        if (m.get('_model'), m.get('name')) != LAVA: return bake(mats, meshes, decode, target, log)
        # (the lava's own size: the body's own pictures are 32 and 128; and its belly is dark because the picture
        #  under the layer is: HOME shows it so)
        size, shown = os.environ['SKIN_SIZE'], bake3._shown
        os.environ['SKIN_SIZE'] = '1024'
        bake3._shown = lambda *a: [None] * 4
        try: tex = bake(mats, meshes, decode, 1024, log)
        finally: os.environ['SKIN_SIZE'], bake3._shown = size, shown
        return _lava(tex, meshes, decode(m['maps']['ParallaxMap']),
                     decode(m['maps']['InsideEmissionParallaxIntensityMap']))
    skinbake.bake_texture = bake_texture
    see = run_trinity.see_through
    def see_through(model, *a, **k):
        r = see(model, *a, **k)
        if LOOK['model'] == DRAGALGE: _orbs(model)
        return r
    run_trinity.see_through = see_through
