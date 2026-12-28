"""Touches on a picture before and after it is baked: its curve, its cut, the console's few steps, light the bake has no rule for."""
import math

import numpy as np
from PIL import Image

UPWARD = 0.42                         # (as much of a light from below as Mega Gengar's hands have on the menu icon)
_curved = {}


def to_curve(name, t):
    """a colour picture stored as plain numbers, put on the sRGB curve the bake reads (Graveler-Alola's eyes, Glalie's ice)"""
    k = (name, t['width'], t['height'], hash(bytes(t['rgba'][:4096])))
    if k not in _curved:
        if len(_curved) > 8:
            _curved.clear()
        lut = bytes(int(255 * (12.92 * v if v <= .0031308 else 1.055 * v ** (1 / 2.4) - .055) + .5) for v in (i / 255 for i in range(256)))
        px = bytearray(t['rgba'])
        for q in range(3):
            px[q::4] = px[q::4].translate(lut)
        _curved[k] = dict(t, rgba=bytes(px))
    return _curved[k]


def cut(alb, at):
    """alpha as the shader tests it: all or nothing at its own threshold"""
    lim = int(at * 255 + .5)
    lut = bytes(255 if a >= lim else 0 for a in range(256))
    px = bytearray(alb['rgba'])
    px[3::4] = px[3::4].translate(lut)
    return dict(alb, rgba=bytes(px))


def alpha_at(t, W, H):
    """a picture's opacity at another size, None where it has none"""
    a = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4)[:, :, 3]
    if a.min() >= 250:
        return None
    return a.tobytes() if a.shape == (H, W) else np.asarray(Image.fromarray(a).resize((W, H), Image.BILINEAR)).tobytes()


def steps(tex, steady=False):
    """a see-through picture is kept with 8 steps of alpha and 16 of each colour (32 where it is solid), cut off, not rounded:
    rounded here, the colour's steps broken up by a fine even pattern (Malamar's arms: a pink band). skin3 has put the alpha
    on its steps already, and the colour that goes with each. steady: no pattern where all but nothing is see-through"""
    W, H = tex['width'], tex['height']
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, W, 4).astype(np.float32)
    B = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32)
    t = (((B + .5) / 16 - .5)[np.arange(H) % 4][:, np.arange(W) % 4])[:, :, None]
    a = np.round(px[:, :, 3] / 255 * 7)
    c = px[:, :, :3]
    out = np.empty((H, W, 4), np.uint8)
    out[:, :, 3] = np.where(a >= 7, 255, np.floor(a * 32 + a * 4 + a / 2))
    if steady and ((a > 0) & (a < 7)).sum() <= W * H // 100:
        out[:, :, :3] = c
    else:
        four = np.floor(c / 17 + .5 + t * .8).clip(0, 15) * 17
        five = np.floor(c * 31 / 255 + .5 + t * .5).clip(0, 31)
        five = np.floor(five * 8 + five / 4)
        out[:, :, :3] = np.where((a >= 7)[:, :, None], five, four)
    tex['rgba'] = out.tobytes()


def burnt(c, k):
    """a flame's light as a filmic camera keeps it: what is too much red spills into the green, and orange comes of it"""
    def f(x):
        return (x * (x + .0245786) - .000090537) / (x * (.983729 * x + .432951) + .238081)
    r, g, b = c[:3]
    r, y = f(.59719 * r + .35458 * g + .04823 * b), f(.076 * r + .90834 * g + .01566 * b)
    return (min(1.0, c[0] * k), max(0.0, 1.10813 * y - .10208 * r), b * k)


def _facets(meshes, sp, W, H, wide=1.1):
    """where a cut stone's flat faces meet, as lines in its picture"""
    out = np.zeros((H, W), np.float32)
    a, b, c, d = sp[1]
    key = 'uv1' if sp[0] else 'uv0'
    for me in meshes:
        P, T = np.array(me['positions'], float), np.array(me['triangles'])
        U = np.array([u[:2] for u in me[key]], float) * (a, b) + (c, d)
        n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        _u, at = np.unique(P.round(2), axis=0, return_inverse=True)
        at = at.reshape(-1)
        E = {}
        for i, t in enumerate(T.tolist()):
            for x, y in ((0, 1), (1, 2), (2, 0)):
                E.setdefault(tuple(sorted((at[t[x]], at[t[y]]))), []).append((i, t[x], t[y]))
        for v in E.values():
            if len(v) < 2 or not .05 < math.acos(max(-1.0, min(1.0, float(n[v[0][0]] @ n[v[1][0]])))) < 1.2:
                continue
            for _i, p, q in v:
                k = np.floor((U[p] + U[q]) / 2)
                s, e = (U[p] - k) * (W, H) - .5, (U[q] - k) * (W, H) - .5
                x0, y0 = np.floor(np.minimum(s, e) - 2).astype(int).clip(0)
                x1, y1 = np.ceil(np.maximum(s, e) + 3).astype(int)
                x1, y1 = min(x1, W), min(y1, H)
                if x1 <= x0 or y1 <= y0:
                    continue
                x, y = np.meshgrid(np.arange(x0, x1), np.arange(y0, y1))
                g = e - s
                t = np.clip(((x - s[0]) * g[0] + (y - s[1]) * g[1]) / max(float(g @ g), 1e-9), 0, 1)
                r = np.hypot(x - s[0] - t * g[0], y - s[1] - t * g[1])
                out[y0:y1, x0:x1] = np.maximum(out[y0:y1, x0:x1], np.clip(wide + .5 - r, 0, 1))
    return out


def gleam(tex, nrm, place, colour, k, meshes, sp):
    """the slopes of a relief picture lit up, and the edges between flat faces"""
    W, H, w, h = tex['width'], tex['height'], nrm['width'], nrm['height']
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, W, 4).copy()
    n = np.frombuffer(bytes(nrm['rgba']), np.uint8).reshape(h, w, 4)[:, :, :2].astype(np.float32) / 127.5 - 1
    s = np.clip(np.sqrt((n ** 2).sum(2)) * 1.6 - .25, 0, 1)
    u, v = np.meshgrid((np.arange(W) + .5) / W, (np.arange(H) + .5) / H)
    s = s[np.floor((v * place[1] + place[3]) % 1 * h).astype(int).clip(0, h - 1), np.floor((u * place[0] + place[2]) % 1 * w).astype(int).clip(0, w - 1)]
    s = np.maximum(s, _facets(meshes, sp, W, H))[:, :, None] * k
    c = np.array([255 * (12.92 * x if x <= .0031308 else 1.055 * x ** (1 / 2.4) - .055) for x in colour[:3]], np.float32)
    px[:, :, :3] = np.clip(px[:, :, :3] * (1 - s) + c * s, 0, 255)
    tex['rgba'] = px.tobytes()


def upward(tex, m, meshes, sp):
    """light that rises round a body from the ground in clouds and fades on its way up (Mega Gengar's magenta)"""
    W, H = tex['width'], tex['height']
    a, b, c, d = sp[1]
    key = 'uv1' if sp[0] else 'uv0'
    f = m['floats']
    col = m['vec4'].get('NoiseBaseColor') or (0, 0, 0)
    lo, hi = (f.get('NoiseFadeStart') or 0.0) * 100, (f.get('NoiseFadeEnd') or 1.0) * 100
    at = np.zeros((H, W, 3))                                         # (where on the body each texel is)
    n = np.zeros((H, W))
    for me in meshes:
        U = np.array([u[:2] for u in me[key]], float) * (a, b) + (c, d)
        P = np.array(me.get('_stand') or me['positions'], float)
        for ax in (0, 1):
            if sp[2][ax] == 2:
                q = U[:, ax] % 2
                U[:, ax] = np.where(q > 1, 2 - q, q)
        for t in np.array(me['triangles']):
            q = U[t]
            k = np.floor(q.mean(0))
            q = (q - k) * (W, H) - .5
            x0, y0 = np.floor(q.min(0)).astype(int).clip(0)
            x1, y1 = np.ceil(q.max(0)).astype(int) + 1
            x1, y1 = min(x1, W), min(y1, H)
            if x1 <= x0 or y1 <= y0:
                continue
            e1, e2 = q[1] - q[0], q[2] - q[0]
            z = e1[0] * e2[1] - e1[1] * e2[0]
            if abs(z) < 1e-9:
                continue
            x, y = np.meshgrid(np.arange(x0, x1) - q[0, 0], np.arange(y0, y1) - q[0, 1])
            v = (x * e2[1] - y * e2[0]) / z
            w = (y * e1[0] - x * e1[1]) / z
            s = .75 / abs(z) ** .5
            on = (v > -s) & (w > -s) & (v + w < 1 + s)
            at[y0:y1, x0:x1][on] += P[t[0]] + v[on][:, None] * (P[t[1]] - P[t[0]]) + w[on][:, None] * (P[t[2]] - P[t[0]])
            n[y0:y1, x0:x1][on] += 1
    if not n.any():
        return
    for _k in range(6):                                              # (a few texels past each edge)
        gap = n == 0
        for ax, s in ((0, 1), (0, -1), (1, 1), (1, -1)):
            q, r = np.roll(at, s, ax), np.roll(n, s, ax)
            k = gap & (n == 0) & (r > 0)
            at[k] = (q / np.maximum(r, 1)[:, :, None])[k]
            n[k] = 1
    X = at / np.maximum(n, 1)[:, :, None]
    k = np.clip((hi - X[:, :, 1]) / max(hi - lo, 1e-3), 0, 1) * (n > 0)
    q = np.abs(X) / 100 * 2 * math.pi * (f.get('NoiseScale') or 1.0) * (1.6, 1.0, 1.6)
    cloud = .5 + .5 * np.sin(q[:, :, 0] * 1.9 + 1.3 * np.sin(q[:, :, 1] * 2.3 + .7)) * np.sin(q[:, :, 2] * 2.1 + 1.1 * np.sin(q[:, :, 1] * 1.7 + 2.0) + .5)
    low = f.get('NoiseLightMin') or 0.0
    k = (k * (low + (1 - low) * cloud) * (f.get('NoiseIntensity') or 0.0) * UPWARD)[:, :, None]
    px = np.frombuffer(bytes(tex['rgba']), np.uint8).reshape(H, W, 4).copy()
    c = px[:, :, :3].astype(np.float32) / 255
    c = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4) + k * np.array(col[:3], np.float32)
    c = c / np.maximum(1, c.max(2, keepdims=True))
    px[:, :, :3] = np.where(c <= .0031308, c * 12.92, 1.055 * np.maximum(c, 1e-9) ** (1 / 2.4) - .055) * 255 + .5
    tex['rgba'] = px.tobytes()
