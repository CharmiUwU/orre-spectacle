"""The eyes of the newer games: their lids, drawn over the finished eye, and the light on their clear coat."""
import math

import numpy as np

from materials import DARK, IDENT, gain, is_eye, lift_of, params, shader

TURN = math.radians(57.29578)                    # (a lid's UVRotationN is in radians: Whirlipede, Malamar)
SPOT_WIDE = math.radians(30.0)                   # (an eye that turns this far, or further, has the whole light)
RIM, BITE = .24, .01                             # (how far within its iris's edge a light begins, in radii of the iris; how much of the iris it may take there)
LIDS = (('EyelidShadowMaskMap', 3, 6, ('Upper', 'All')), ('UpperEyelidColorMap', 2, 7, ('Upper', 'All')), ('LowerEyelidColorMap', 4, 8, ('Lower', 'All')))


def _linear(x):
    return np.where(x <= .04045, x / 12.92, ((x + .055) / 1.055) ** 2.4)


# ---- lids ----
def _lid_parts(m):
    """[(picture, placement, turn, wrap, colour)] of an eye's lids, lowest first; the first may be the upper lid's shadow"""
    if not is_eye(m) or not any('yelidColor' in x for x in m['maps']):
        return []
    kind = params(m).get('EyelidType', 'None')
    V, h, w = m['vec4'], m.get('_held') or {}, m.get('_wraps') or {}
    out = []
    for name, k, c, on in LIDS:
        at = 'UVScaleOffset%d' % k
        col = V.get('BaseColorLayer%d' % c)
        if kind not in on or not m['maps'].get(name) or not col:
            continue
        r = h.get('UVRotation%d' % k)
        r = m['floats'].get('UVRotation%d' % k) if r is None else r
        out.append((name, tuple(h.get(at) or V.get(at) or IDENT), r or 0.0, w.get(name) or (0, 0), tuple(col[:3])))
    return out


def _lid_read(t, place, turn, wrap, u, v):
    """a lid's picture at the eye's own coordinates"""
    a = turn * TURN
    ca, sa = math.cos(a), math.sin(a)
    x, y = u - .5, v - .5
    x, y = x - place[2], y + place[3]                                # (an offset moves the picture: up and to the right)
    x, y = x * ca - y * sa, x * sa + y * ca
    W, H = t['width'], t['height']
    px = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(H, W, 4).astype(np.float32) / 255

    def fold(q, w, n):
        q = q * n - .5
        i = np.floor(q).astype(np.int64)
        f = (q - i).astype(np.float32)

        def at(j):
            if w == 1:
                return np.clip(j, 0, n - 1)
            j = j % (2 * n if w == 2 else n)
            return np.where(j >= n, 2 * n - 1 - j, j)
        return at(i), at(i + 1), f
    x0, x1, fx = fold(x * place[0] + .5, wrap[0], W)
    y0, y1, fy = fold(y * place[1] + .5, wrap[1], H)
    fx, fy = fx[..., None], fy[..., None]
    return (px[y0, x0] * (1 - fx) + px[y0, x1] * fx) * (1 - fy) + (px[y1, x0] * (1 - fx) + px[y1, x1] * fx) * fy


def lids_seen(m, meshes, decode):
    """the lids that cover any of the eye as the battle idle holds them"""
    P = _lid_parts(m)
    if not P:
        return []
    at = []
    for me in meshes:
        if not me.get('uv0') or not me['triangles']:
            continue
        q = np.array([u[:2] for u in me['uv0']])
        T = np.array(me['triangles'])
        for w in ((1 / 3, 1 / 3, 1 / 3), (.7, .15, .15), (.15, .7, .15), (.15, .15, .7)):
            at.append(sum(q[T[:, k]] * w[k] for k in range(3)))
    if not at:
        return []
    q = np.concatenate(at)
    out = []
    for part in P:
        t = decode(m['maps'][part[0]])
        if not t:
            continue
        a = _lid_read(t, *part[1:4], q[:, 0], q[:, 1])[..., 0 if 'Shadow' in part[0] else 3]
        if a.mean() > .01:
            out.append((t,) + part)
    return out if any('Color' in o[1] for o in out) else []


def _knee(x, g):
    """skin3's knee: how much brighter a colour gets whose strongest channel is x"""
    if g <= 1:
        return np.ones_like(x)
    top = .8
    x0 = top / g
    h = 1 - x0
    m0, m1 = min(g * h, 3 * (1 - top)), .25 * h
    t = np.clip((x - x0) / h, 0, 1)
    y = (2 * t ** 3 - 3 * t ** 2 + 1) * top + (t ** 3 - 2 * t ** 2 + t) * m0 + 3 * t ** 2 - 2 * t ** 3 + (t ** 3 - t ** 2) * m1
    return np.where(x <= x0, g, np.where(x >= 1, 1, np.minimum(y, 1)) / np.maximum(x, 1e-5))


def draw_lids(tex, m, meshes, sp, seen):
    """a brow, a socket: the lids drawn over the finished eye"""
    import skinbake as SB
    W, H = tex['width'], tex['height']
    a, b, c, d = sp[1]

    def cells(k, s, o, n, w):
        q = [u[k] * s + o for me in meshes for u in me.get('uv0') or ()]
        cell = math.floor((min(q) + max(q)) / 2)
        x = (np.arange(n) + .5) / n
        return (cell + (1 - x if w == 2 and cell % 2 else x) - o) / s
    u, v = np.meshgrid(cells(0, a, c, W, sp[2][0]), cells(1, b, d, H, sp[2][1]))
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, W, 4).copy()
    out = _linear(px[:, :, :3].astype(np.float32) / 255)
    k = (SB.IK_GAIN if shader(m) == 'IkCharacter' else 1.0) * DARK.get(m.get('_game'), 1.0)
    lift = lift_of(m)
    for t, name, place, turn, wrap, col in seen:
        q = _lid_read(t, place, turn, wrap, u, v)
        if 'Shadow' in name:
            out = out * (1 - q[..., :1] * (1 - np.array(col, np.float32)))
            continue
        skin = _linear(q[..., :3]) * np.array(gain(col, k), np.float32)
        out = out * (1 - q[..., 3:]) + skin * _knee(skin.max(-1, keepdims=True), lift) * q[..., 3:]       # (as bright as the skin round them: Bellibolt's face)
    out = np.clip(out, 0, 1)
    px[:, :, :3] = np.where(out <= .0031308, out * 12.92, 1.055 * out ** (1 / 2.4) - .055) * 255 + .5
    tex['rgba'] = px.tobytes()


# ---- the light on the clear coat ----
def spots(meshes):
    """each eye's own light: up and a little to the middle of where that eye looks, so a pair of eyes agree; no wider than a
    third of the eye (Croagunk's lies flat under its lids: a light 13 degrees round filled it)"""
    out, end = [], 0
    for me in meshes:
        if not me.get('uv0') or not me.get('normals'):
            continue
        end += len(me['triangles'])
        P, N, T = np.array(me['positions'], float), np.array([n[:3] for n in me['normals']], float), np.array(me['triangles']).reshape(-1, 3)
        A = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1)
        w = np.zeros(len(P))
        for c in range(3):
            np.add.at(w, T[:, c], A)
        d = (N * w[:, None]).sum(0)
        d /= np.linalg.norm(d) or 1.0
        up = np.array([0.0, 1.0, 0.0])
        up -= d * (d @ up)
        up /= np.linalg.norm(up) or 1.0
        a = np.arccos(np.clip(N @ d / np.maximum(np.linalg.norm(N, axis=1), 1e-9), -1, 1))
        o = np.argsort(a)
        q = np.cumsum(w[o])
        wide = float(a[o][min(len(o) - 1, int(np.searchsorted(q, .9 * q[-1])))]) if len(o) else 1.0
        k = min(1.0, max(wide, .01) / SPOT_WIDE)
        v = d + .42 * k * up
        v /= np.linalg.norm(v) or 1.0
        out.append((end, [float(x) for x in v], math.cos(math.radians(13.0) * k)))
    return out


def off_ground(tex, bare):
    """an eye's light where the picture is not its ground (the commonest colour), and there alone"""
    W, H = tex['width'], tex['height']
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, W, 4).copy()
    T, U = px[:, :, :3].astype(np.float32), np.frombuffer(bytes(bare['rgba']), np.uint8).reshape(H, W, 4)[:, :, :3].astype(np.float32)
    q = U.astype(np.int64) // 8
    k = q[:, :, 0] * 1024 + q[:, :, 1] * 32 + q[:, :, 2]
    v, n = np.unique(k, return_counts=True)
    ground = np.median(U[k == v[n.argmax()]], 0)
    w = np.clip((np.abs(U - ground).max(2) - 24) / 40, 0, 1)
    for k in range(max(1, round(W / 85))):                           # (and it begins a little within the edge: a hair of white was left there)
        w = np.minimum.reduce([w] + [np.roll(w, d, x) for d in (1, -1) for x in (0, 1)] + ([np.roll(np.roll(w, d, 0), e, 1) for d in (1, -1) for e in (1, -1)] if k % 2 else []))
    px[:, :, :3] = np.clip(U + (T - U) * w[:, :, None] + .5, 0, 255)
    tex['rgba'] = px.tobytes()


def in_rim(tex, bare, colour):
    """a light that runs from an iris onto the white round it is lost on the white and takes a bite out of the iris (Dusclops's
    round pink one). There the rim stays whole and the light begins within it, as the menu icons draw it"""
    W, H = tex['width'], tex['height']
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, W, 4)
    T, U = px[:, :, :3].astype(np.float32), np.frombuffer(bytes(bare['rgba']), np.uint8).reshape(H, W, 4)[:, :, :3].astype(np.float32)
    c = np.array([255 * (12.92 * x if x <= .0031308 else 1.055 * x ** (1 / 2.4) - .055) for x in colour], np.float32)
    pale = np.abs(U - c).max(2) < 60
    white = float(pale.sum())
    lit = (np.abs(T - U).max(2) > 24) & ~pale
    if white < 16 or not lit.any():
        return

    def near(q):
        return q | np.roll(q, 1, 0) | np.roll(q, -1, 0) | np.roll(q, 1, 1) | np.roll(q, -1, 1)
    out, left, done = T.copy(), lit.copy(), False
    while left.any():
        y, x = np.argwhere(left)[0]
        iris = np.zeros((H, W), bool)
        iris[y, x] = True
        n = 0
        while iris.sum() != n:                                       # (the iris this light lies on: all that hangs together)
            n = iris.sum()
            for _k in range(8):
                iris = near(iris) & ~pale
        left &= ~iris
        r = RIM * math.sqrt(min(float(n), white) / math.pi)
        if n < 16 or r < 1:
            continue
        depth = np.zeros((H, W), np.float32)
        inner = iris
        for k in range(int(math.ceil(r)) + 1):                       # (how far each of its texels is from the edge)
            depth += inner
            q = ~near(~inner)
            if k % 2:
                q &= ~(np.roll(np.roll(~inner, 1, 0), 1, 1) | np.roll(np.roll(~inner, 1, 0), -1, 1) | np.roll(np.roll(~inner, -1, 0), 1, 1) | np.roll(np.roll(~inner, -1, 0), -1, 1))
            inner = inner & q
        if (lit & iris & (depth <= r)).sum() < BITE * n:
            continue
        w = np.where(iris, np.clip((depth - .6 * r) / max(.4 * r, 1), 0, 1), 1)[:, :, None]
        out = U + (out - U) * w
        done = True
    if done:
        px = px.copy()
        px[:, :, :3] = np.clip(out + .5, 0, 255)
        tex['rgba'] = px.tobytes()


def shine(tex, hl):
    """the eye's shine where the game keeps it in a mask of its own"""
    W, H, hw, hh = tex['width'], tex['height'], hl['width'], hl['height']
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, W, 4).copy()
    q = np.frombuffer(bytes(hl['rgba']), np.uint8).reshape(hh, hw, 4)[:, :, 0]
    a = q[np.arange(H) * hh // H][:, np.arange(W) * hw // W].astype(np.int32)[:, :, None]
    px[:, :, :3] = px[:, :, :3] + (255 - px[:, :, :3].astype(np.int32)) * a // 255
    tex['rgba'] = px.tobytes()
