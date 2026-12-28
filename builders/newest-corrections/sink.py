"""How high a body lies in its faint, set in the finished files. Only the height track of the joints under the root changes: a new one is put behind the data.

Two rules. `floor`: at the end 2 % of the surface that is seen lies under the floor; the way down belongs to the fall. `own`: the body lies as high as in the game's
own clip in the same pose, in every frame; `own+floor` goes on from there by the first rule where the body still hangs."""
import json
import os
from pathlib import Path
import struct
import numpy as np
import hsd_read
import hsdpose
import look3d
import model as MM
from archive import Arc, a32, nodes

TABLE = {k: rule for rule, looks in json.loads((Path(__file__).resolve().parent / 'sink.json').read_text()).items() for k in looks}
FILES = ('model.pkx', 'model-shiny.pkx')
FLOOR = .02            # this share of the surface may lie under the floor
DEPTH = .04            # what is under it goes no deeper than this share of the body's length
HEIGHT = 6             # the track of a joint's height
LINEAR, SHORTS = 2, 0x20


def packed(keys, frac):
    """straight keys (frame, value) as the game reads them: 16 bit numbers with `frac` binary places, each with the frames to the next key"""
    n = len(keys)
    c = n - 1
    out = bytearray([LINEAR | (c & 7) << 4 | (0x80 if c >> 3 else 0)])
    c >>= 3
    while c:
        out.append(c & 0x7F | (0x80 if c >> 7 else 0))
        c >>= 7
    for i, (f, v) in enumerate(keys):
        out += struct.pack('<h', int(np.clip(round(v * (1 << frac)), -32768, 32767)))
        w = keys[i + 1][0] - f if i + 1 < n else 0
        while True:
            b = w & 0x7F
            w >>= 7
            out.append(b | (0x80 if w else 0))
            if not w:
                break
    return bytes(out)


def thinned(v, tol):
    """as few keys of a curve given frame by frame as straight lines need to stay within tol"""
    keep, todo = [0, len(v) - 1], [(0, len(v) - 1)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        x = np.arange(a, b + 1)
        e = np.abs(v[a:b + 1] - (v[a] + (v[b] - v[a]) * (x - a) / (b - a)))
        i = int(e.argmax())
        if e[i] > tol:
            keep.append(a + i)
            todo += [(a, a + i), (a + i, b)]
    return [(int(i), float(v[i])) for i in sorted(keep)]


def lowered(b, look, i, curve):
    """a model file's bytes with everything on the root lowered by curve[f] at frame f of motion i"""
    dat = struct.unpack_from('>I', b, 0)[0]
    a = b[0x40:0x40 + dat]
    behind = b[0x40 + a32(dat):]
    A, m = Arc(a), look.m
    if A.out() != a:
        raise ValueError('the archive does not come out as it went in')
    motions = A.u(A.u(A.u(hsd_read.Archive(a).public['scene_data'])) + 4)
    node = nodes(A, A.u(motions + 4 * i), [])
    if len(node) != len(m.joints):
        raise ValueError('the motion has another number of joints')
    parent = [j.parent for j in m.joints]
    used = set()
    for me, _k, _T, (first, last) in look.parts:
        used |= {me.joint} | set(np.unique(look.J[first:last][look.W[first:last] > 0]).tolist())

    def under(j, top):
        while j >= 0 and j != top:
            j = parent[j]
        return j == top

    done = 0
    for t in [j for j in range(len(parent)) if parent[j] == 0]:
        if not any(under(j, t) for j in used):
            continue
        done += 1
        obj = A.u(node[t] + 8)
        anim = m.animations[i].joints.get(t)
        old = next((x for x in anim.tracks if x.kind == HEIGHT), None) if anim else None
        n = len(curve)
        y = np.array([MM.track_value(old, f) for f in range(n)]) if old is not None and old.keys else np.full(n, float(m.joints[t].pos[1]))
        v = y - curve
        frac = int(min(15, np.floor(np.log2(32767 / max(1e-6, float(np.abs(v).max()))))))
        keys = packed(thinned(v, 1.01 / (1 << frac) + 2e-4 * look.h), frac)
        data = A.add(keys)
        track = A.u(obj + 8) if obj else 0
        while track and A.d[track + 12] != HEIGHT:
            track = A.u(track)
        shared = sum(1 for r in A.rel if A.u(r) == obj) > 1 if obj else False
        if track:
            if shared or sum(1 for r in A.rel if A.u(r) == track) != 1:
                raise ValueError('shared track at ' + str(m.joints[t].name))
            A.w(track + 4, len(keys))
            struct.pack_into('>f', A.d, track + 8, 0.)
            A.d[track + 13] = SHORTS | frac
            A.d[track + 14] = SHORTS | frac if A.d[track + 14] else 0
            A.pointer(track + 16, data)
            continue
        if shared:
            raise ValueError('shared motion at ' + str(m.joints[t].name))
        new = A.add(struct.pack('>IIfBBBBI', 0, len(keys), 0., HEIGHT, SHORTS | frac, 0, 0, 0))
        A.pointer(new + 16, data)
        if obj:
            if A.u(obj + 8):
                A.pointer(new, A.u(obj + 8))
            A.pointer(obj + 8, new)
        else:
            like = next((A.u(o + 8) for o in node if A.u(o + 8)), 0)
            flags, end = struct.unpack_from('>If', A.d, like) if like else (0, n - 1.)
            obj = A.add(struct.pack('>IfII', flags, end, 0, 0))
            A.pointer(obj + 8, new)
            A.pointer(node[t] + 8, obj)
    if not done:
        raise ValueError('nothing hangs on the root')
    new = A.out()
    head = bytearray(b[:0x40])
    struct.pack_into('>I', head, 0, len(new))
    return bytes(head) + new + bytes(a32(len(new)) - len(new)) + behind


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def surface(L, i, f, P):
    """heights and areas of small pieces of every triangle that is drawn"""
    ys, areas = [], []
    for me, k, T, _range in L.parts:
        if L.alpha(me, k, i, f) <= .02:
            continue
        a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
        ar = .5 * np.linalg.norm(np.cross(b - a, c - a), axis=1)
        ok = np.isfinite(ar)
        for u, v, w in ((.6, .2, .2), (.2, .6, .2), (.2, .2, .6), (1 / 3, 1 / 3, 1 / 3)):
            ys.append((a * u + b * v + c * w)[ok, 1])
            areas.append(ar[ok] / 4)
    return np.concatenate(ys), np.concatenate(areas)


def seen(L, i, n):
    """for every frame: the heights under which .5 %, 2 % and half of the surface lie, in heights of the body at rest"""
    out = np.zeros((n, 3))
    for f in range(n):
        q, _n, _ok = L.skin(i, f)
        y, a = surface(L, i, f, q)
        o = np.argsort(y)
        c = np.cumsum(a[o]) / a.sum()
        y = y[o]
        out[f] = [y[int(np.searchsorted(c, s))] for s in (.005, FLOOR, .5)]
    return out / L.h


def opened(b):
    L = look3d.Look(b)
    y, _a = surface(L, L.idle, 0, L.skin(L.idle, 0)[0])
    L.h = float(np.ptp(y))
    return L


def floor_rule(L, i):
    """frame by frame, how far the body has to come down (in the model's units) until 2 % of what is seen lies under the floor"""
    n = int(round(float(L.end(i)))) + 1
    S = seen(L, i, n)
    q, _n, _ok = L.skin(i, n - 1)
    vis = np.zeros(len(q), bool)
    for me, k, T, _range in L.parts:
        if L.alpha(me, k, i, n - 1) > .02:
            vis[np.unique(T)] = True
    length = float(max(np.ptp(q[vis][:, 0]), np.ptp(q[vis][:, 2]))) / L.h
    down = min(S[-1, 1], S[-1, 0] + DEPTH * length)
    first, last = float(np.median(S[:4, 2])), float(S[-1, 2])
    fall = first - last
    if fall > .12:                       # the way down belongs to the fall; a hop before it does not count
        p = np.minimum.accumulate(((first - S[:, 2]) / fall)[::-1])[::-1]
        f0, f1 = int(np.argmax(p > .3)), int(np.argmax(p > .88))
    else:
        f1 = int(np.argmax(np.abs(np.maximum.accumulate((np.abs(S[::-1, 2] - last)))[::-1]) < .04))
        f0 = max(0, f1 - 14)
    f1 = max(f1, f0 + 8, 10)
    f1 = min(f1, n - 2)
    f0 = max(0, min(f0, f1 - 8))
    c = down * smooth((np.arange(n) - f0) / max(1, f1 - f0))
    room = np.maximum(0, S[:, 1] + .012)      # never further than the body has room under it in that frame
    c = np.minimum(c, np.where(np.arange(n) >= f0, steadied(np.minimum(room, down)), 0))
    c[:f0] = 0
    return c * L.h


def steadied(v):
    return np.convolve(np.pad(v, 2, mode='edge'), np.ones(5) / 5, 'valid')


def over_own(L, i, own):
    """frame by frame, how much higher the body lies than in the game's own clip in the same pose (in heights of the rig)"""
    at = {j.name: n for n, j in enumerate(L.m.joints)}
    use = [n for n, x in enumerate(own['names']) if x in at and own['weight'][n] > 0]
    joints = [at[own['names'][n]] for n in use]
    w = own['weight'][use] / own['weight'][use].sum()
    src, rest = own['clip'][:, use], own['rest'][use]
    n = int(round(float(L.end(i)))) + 1
    done = np.stack([hsdpose.pose(L.m, L.m.animations[i], f)[joints, :3, 3] for f in range(n)])
    base = hsdpose.pose(L.m, L.m.animations[L.idle], 0)[joints, :3, 3]
    done = done / float(np.linalg.norm(base - base.mean(0)) / np.linalg.norm(rest - rest.mean(0)))
    dy, x = np.zeros(n), 0
    for f in range(n):
        e = done[f][None] - src
        off = (e * w[None, :, None]).sum(1, keepdims=True)
        r = np.sqrt((w[None, :, None] * (e - off) ** 2).sum((1, 2))) / own['height'] + 2e-4 * np.abs(np.arange(len(src)) - x)
        x = int(r.argmin())
        o = np.argsort(e[x, :, 1])
        dy[f] = e[x, o, 1][np.searchsorted(np.cumsum(w[o]), .5)]
    return dy / own['height']


def curve(L, i, rule, own=None):
    """how far everything goes down in each frame of motion i, in the model's units"""
    if rule == 'floor':
        return floor_rule(L, i)
    dy = over_own(L, i, own)
    c = steadied(np.maximum(0, dy))
    c[0] = min(c[0], max(0, dy[0]))
    if rule == 'own+floor':
        rest = floor_rule(L, i) / L.h
        c = np.maximum(c, rest) if rest[-1] <= c[-1] else c + (rest[-1] - c[-1]) * rest / rest[-1]
    return c * L.h


def correct(plain, shiny, rule, own=None):
    """both files' bytes with the faint lowered"""
    L = opened(plain)
    i = look3d.motion(plain)
    c = curve(L, i, rule, own)
    return lowered(plain, L, i, c), lowered(shiny, opened(shiny), i, c)


def sink(source, target):
    """the two files of a folder with the faint lowered by the floor rule, written into another folder"""
    source, target = Path(source), Path(target)
    target.mkdir(parents=True, exist_ok=True)
    for f, b in zip(FILES, correct(*((source / f).read_bytes() for f in FILES), 'floor')):
        (target / (f + '.new')).write_bytes(b)
        os.replace(target / (f + '.new'), target / f)
