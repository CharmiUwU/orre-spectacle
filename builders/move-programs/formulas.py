"""What the vertex programs of the effect system work out (NintendoWare VFX, resource version 22), as plain numpy, one particle a row.

Each quantity is compared with what a compiled program really hands on; that is how its numbers get their names (naming.py)."""
import math
import struct

import numpy as np

# flag bits of the block's word at 80; 4 pattern bits and 2 mirror bits for each picture slot
SINE, SAW, SQUARE = 0, 1, 2
FIT, HOLD, LOOP, RANDOM = 4, 5, 6, 7
REVERSE = 16
MIRROR = 19
LOOP_RANDOM = 25
# offsets of the key tables: colour 0, alpha 0, colour 1, alpha 1, size, param
KEYS = (960, 1088, 1216, 1344, 1536, 1664)


class Block:
    """the numbers of an emitter that its programs read"""

    def __init__(self, raw, newer):
        self.raw, self.newer = bytearray(raw), newer        # newer: Scarlet's and Z-A's programs, a little younger than Sword's

    def f(self, o, n=1):
        v = struct.unpack_from('<%df' % n, self.raw, o)
        return v[0] if n == 1 else np.array(v, np.float64)

    def i(self, o, n=1):
        v = struct.unpack_from('<%di' % n, self.raw, o)
        return v[0] if n == 1 else list(v)

    def setf(self, o, *v):
        struct.pack_into('<%df' % len(v), self.raw, o, *v)

    def seti(self, o, *v):
        struct.pack_into('<%di' % len(v), self.raw, o, *v)

    def bit(self, n):
        return bool(struct.unpack_from('<I', self.raw, 80)[0] >> n & 1)

    def common(self):
        """one random number for all picture slots"""
        return self.i(84) & 1


def unit(a):
    return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-30)


def curve(B, w, age, life, r0):
    """a key table at the age of each particle"""
    n, k = B.i(96 + 4 * w), B.f(KEYS[w], 32).reshape(8, 4)
    rate, rnd = (B.f(128 + 4 * w), B.f(148 + 4 * w)) if w < 5 else (0.0, 0.0)
    out = np.repeat(k[:1, :3], len(age), 0)
    if n <= 1:
        return out
    if rate > 0:
        t = (age + rnd * r0 * rate) / rate
        t = t - np.floor(t)
    else:
        t = age / np.trunc(life)
    for i in range(1, n):
        with np.errstate(all='ignore'):
            v = k[i - 1, :3] + (k[i, :3] - k[i - 1, :3]) * ((t - k[i - 1, 3]) / (k[i, 3] - k[i - 1, 3]))[:, None]
        out = np.where((t >= k[i - 1, 3])[:, None], v, out)
    return np.where((t >= k[n - 1, 3])[:, None], k[n - 1, :3], out)


def cell(B, s, age, life, rnd):
    """the cell of a picture that is an animation: column, row"""
    o = 272 + 144 * s
    num, every = int(B.f(o)), int(B.f(o + 4))
    r = rnd[:, 0 if B.common() else s]
    if B.newer and not B.common():
        r = r * (7.34549, 1.23456, 5.83927)[s]
        r = r - np.floor(r)
    ri = np.trunc(num * r).astype(int)
    f = np.trunc(age / max(every, 1e-30)).astype(int)
    k = np.zeros(len(age), int)
    if B.bit(FIT + 4 * s):
        k += np.trunc(np.float32(num) * np.float32(age) / np.float32(np.trunc(life))).astype(int)
    if B.bit(HOLD + 4 * s):
        k += np.where(f >= num, num - 1, f % num)
    if B.bit(LOOP + 4 * s):
        k += f + (ri if B.bit(LOOP_RANDOM + s) else 0)
    if B.bit(RANDOM + 4 * s):
        k += ri
    c = np.array(B.i(o + 16, 32))[np.clip(k % num, 0, 31)]
    wide = int(B.f(704 + 80 * s + 72))
    return c % wide, c // wide


def uv(B, s, base, mesh, age, life, rnd, switches):
    """picture coordinates of slot s. base: a card's corner (-0.5 .. 0.5, y up) or a mesh's own coordinates. A program leaves
    out the turn when that switch is off, and everything but the mirror and the cell size when all four are"""
    o = 704 + 80 * s
    scroll_add, scroll, scroll_rand, scale_add, scale, scale_rand = [B.f(o + 8 * k, 2) for k in range(6)]
    turn_add, turn0, turn_rand = B.f(o + 48, 3)
    k = B.f(o + 64, 2) / B.f(o + 72, 2)
    i = 0 if B.common() else s
    a = base.astype(np.float64).copy()
    for ax in range(2):
        if B.bit(MIRROR + 2 * s + ax):
            r = rnd[:, (0 + ax, 2 + ax, 1 + ax)[s]]
            a[:, ax] = np.where(r > 0.5, (1 - a[:, ax]) if mesh else -a[:, ax], a[:, ax])
    down = np.array([1.0, -1.0])
    if not any(switches[w] for w in ('pattern_type', 'scroll', 'rotate', 'scale')):
        return a * k if mesh else (a * down + 0.5) * k
    T = scroll + scroll_rand * (1 - 2 * rnd[:, ((0, 1), (1, 2), (2, 0))[i]]) + scroll_add * age[:, None]
    Z = scale + scale_rand * (1 + rnd[:, ((0, 1), (1, 2), (0, 1))[i]]) + scale_add * age[:, None]
    angle = -(turn0 + turn_rand * (1 + rnd[:, (2, 0, 1)[i]]) + turn_add * age) if switches['rotate'] else np.zeros(len(age))
    c, sn = np.cos(angle), np.sin(angle)
    col, row = cell(B, s, age, life, rnd) if switches['pattern_type'] else (np.zeros(len(age)),) * 2
    p = a * k - 0.5 if mesh else a
    q = np.stack([p[:, 0] * c - p[:, 1] * sn, p[:, 0] * sn + p[:, 1] * c], 1)
    at = np.stack([col, row], 1) * k
    if mesh:
        return q * Z + 0.5 + at - T
    return (down * q + 0.5) * k + at + down * q * (Z - 1) - T


def tiled(B, e, s, base, p, d):
    """a picture tiled in world units: its coordinates are multiplied by the particle's size on that axis first"""
    sm = e['samplers'][s]
    if sm['sphere_map'] or not (sm['density_fixed_u'] or sm['density_fixed_v']):
        return base
    z = size(B, e, p, d)
    return np.stack([base[:, 0] * (z[:, 0] if sm['density_fixed_u'] else 1),
                     base[:, 1] * (z[:, 1] if sm['density_fixed_v'] else 1)], 1)


def sphere(view, world, normal):
    """a mirror picture: the coordinates a vertex gets from its reflected view ray"""
    n = unit(normal @ view[:3, :3].T)
    n[:, 2] = np.clip(n[:, 2], 0.2, 1.0)                    # not made 1 long again
    d = unit(world @ view[:3, :3].T + view[:3, 3])
    R = d - 2 * np.sum(d * n, 1)[:, None] * n
    M = 2 * np.sqrt(R[:, 0] ** 2 + R[:, 1] ** 2 + (R[:, 2] + 1) ** 2)
    return np.stack([R[:, 0] / M + 0.5, 0.5 - R[:, 1] / M], 1)


def wave(B, ax, age, r0):
    """the fluctuation of size or alpha, a factor"""
    amp, cycle, phase_rand, phase = B.f(224 + 4 * ax), B.f(232 + 4 * ax), B.f(240 + 4 * ax), B.f(248 + 4 * ax)
    with np.errstate(all='ignore'):
        ph = (age + phase) / cycle + r0 * phase_rand
    fr = ph - np.floor(ph)
    out = np.zeros(len(age))
    if B.bit(SINE):
        out = out + 1 - amp * (0.5 + 0.5 * np.cos(2 * np.pi * ph))
    if B.bit(SAW):
        out = out + np.abs(1 - amp * fr)
    if B.bit(SQUARE):
        out = out + np.abs(1 - amp * (fr < 0.5))
    return out


def size(B, e, p, d):
    """the size of a card, or the factor of a mesh"""
    r0 = p['rnd'][:, 0]
    s = p['scale'] * curve(B, 4, p['age'], p['life'], r0) * d['scale']
    if e['fluc']['scale']:
        w = wave(B, 0, p['age'], r0)
        s = s * np.stack([w, wave(B, 1, p['age'], r0), np.ones(len(w))] if e['fluc']['scale_y'] else [w, w, w], 1)
    return s


def turned(ax, a):
    c, s, o, z = np.cos(a), np.sin(a), np.ones_like(a), np.zeros_like(a)
    m = {'x': [[o, z, z], [z, c, -s], [z, s, c]], 'y': [[c, z, s], [z, o, z], [-s, z, c]],
         'z': [[c, -s, z], [s, c, z], [z, z, o]]}[ax]
    return np.array(m).transpose(2, 0, 1)


def turn(B, e, p):
    """the particle's own turn, a matrix for column vectors"""
    n, r, pd = len(p['age']), p['rnd'], e['particle']
    M = np.tile(np.eye(3), (n, 1, 1))
    if not (pd['is_rotate_x'] or pd['is_rotate_y'] or pd['is_rotate_z']):
        return M
    slow = B.f(1836)
    with np.errstate(all='ignore'):
        A = p['age'] if abs(slow - 1) < 1e-6 else (1 - slow ** p['age']) / (1 - slow)
    speed = B.f(1824, 3) + B.f(1840, 3) * (np.stack([r[:, 0] + r[:, 1], r[:, 1] + r[:, 2], r[:, 2] + r[:, 0]], 1) - 1)
    sign = np.ones((n, 3))
    for a in range(3):
        if B.bit(REVERSE + a):
            sign[:, a] = np.where(r[:, (1, 2, 0)[a]] >= 0.5, -1.0, 1.0)
    angle = p['rot'] * sign + B.f(1808, 3) * (r[:, :3] - 0.5) + speed * sign * A[:, None]
    for q in {5: 'zyx', 6: 'yxz'}.get(pd['rot_type'], 'xzy'):
        M = M @ turned(q, angle[:, 'xyz'.index(q)])
    return M


def heading(B, e, p, full):
    """the way a particle flies in the world, which some cards lie along; full: the emitter's matrix with its scale"""
    def world(w):
        return np.einsum('nij,nj->ni', full, w)
    if e['info']['calc_type'] != 1:                         # the way of the last step; at rest it looks along the world's z
        return world(p['diff']) + np.array([0.0, 0.0, 1e-6])
    air, g = B.f(192), np.tile(B.f(176, 3) * B.f(188), (len(p['age']), 1))
    if e['emission']['world_gravity']:                      # a direction of the world, turned back by the rotation alone
        g = np.einsum('nij,ni->nj', full / np.linalg.norm(full, axis=1, keepdims=True), g)

    def way(t):
        """motion in closed form: the way since the birth"""
        if air == 1:
            return p['vel'] * t[:, None] + 0.5 * g * (t * t)[:, None]
        an = air ** t
        la = math.log(air) if air > 0 else -math.inf        # air 0: the velocity is gone at once
        return p['vel'] * ((1 - an) / (1 - air))[:, None] + g * ((t - (an - 1) / la) / (1 - air))[:, None]
    since = way(p['age'] + 1.0)
    w = since - way(p['age'])
    young = p['age'] < 0.001                                # just born: a hair along the start velocity
    w[young] = 0.001 * unit(p['vel'])[young]
    w = world(w)
    slow = np.linalg.norm(w, axis=1) < 0.001                # nearly standing: the whole way instead
    w[slow] = world(since)[slow]
    return w


def direction(B, e, p, d, v, centre, a):
    """a direction of the particle's own space in the world, by its kind of billboard and its turn"""
    n, kind = len(p['age']), e['particle']['billboard']
    cam, up = np.tile(v['back'], (n, 1, 1)), np.tile([0.0, 1.0, 0.0], (n, 1))
    own = e['info']['follow_type'] != 0
    E = p['mat'][:, :, :3] if own else np.tile(d['rt'][:3, :3], (n, 1, 1))
    if kind == 0:
        frame = cam
    elif kind in (3, 4):
        frame = E / np.linalg.norm(E, axis=1, keepdims=True)
    else:
        if kind == 1:
            Z = unit(v['eye'] - centre)
            X = unit(np.cross(cam[:, :, 1], Z))
            Y = np.cross(Z, X)
        else:
            Y, to = up, v['eye'] - centre if kind == 2 else cam[:, :, 2]
            if kind in (5, 6):
                way = heading(B, e, p, p['mat'][:, :, :3] if own else np.tile(d['srt'][:3, :3], (n, 1, 1)))
                Y = unit(way)
            if kind == 6:                                   # flying exactly along the emitter's y: that axis is tilted a hair
                to = unit(E[:, :, 1])
                along = np.float32(way[:, 2] * to[:, 1]) == np.float32(way[:, 1] * to[:, 2])
                to = to + 0.001 * unit(E[:, :, 2]) * along[:, None]
            X = unit(np.cross(Y, to))
            Z = np.cross(X, Y)
        frame = np.stack([X, Y, Z], 2)
    if kind == 4:                                           # it lies flat
        a = np.stack([a[:, 0], a[:, 2], -a[:, 1]], 1)
    M = turn(B, e, p)
    return unit(np.einsum('nij,nj->ni', M @ frame if kind in (2, 7) else frame @ M, a))


def distance(z, near, far):
    """a depth 0..1 as a distance along the view axis"""
    return near * far / (far - (far - near) * z)


def fresnel(B, N, V):
    """1 where a surface faces the camera, 0 at its edges"""
    f = B.f(1480, 2)
    x = np.clip((np.abs(np.sum(N * V, 1)) - f[0]) / (f[1] - f[0]), 0, 1)
    return x * x * (3 - 2 * x)


def fades(B, e, fade, away):
    """the emitter's fade with the ones near to and far from the camera"""
    if e['color']['near_alpha']:
        w = B.f(1488, 2)
        fade = fade * np.clip((away - w[0]) / (w[1] - w[0]), 0, 1)
    if e['color']['far_alpha']:
        w = B.f(1496, 2)
        fade = fade * (1 - np.clip((away - w[0]) / (w[1] - w[0]), 0, 1))
    return fade
