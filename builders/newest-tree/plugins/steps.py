"""Parts of a Switch look that shoot, flash or go missing in a motion.

install() wraps the converter's sampler and touches only keys of joint tracks, only where the drawn part is visibly off (SEE
body sizes and more) from the game's own pose.

The faults. The converter keeps 30 frames a second and joins them with straight lines, value by value; the port draws 60 (or
120) pictures a second, so every second picture lies half way along those lines. That is wrong
  - where a joint and its neighbour swap sizes: a joint that is not scaled with its parent is written as its own scale over
    the parent's (.01 and 1 become .01 and 100). Half way from .01 x 100 to 1 x 1 the lines give .5 x 50 = 25: the part
    shoots through the picture;
  - where a part's place is written in a parent that shrinks or grows at the same moment, for the same reason;
  - where a part leaves its hiding place, or flips over, between two pictures of the game: half way it is seen in flight;
  - where a turn's three angles go another way than the turn itself (near the pole, or past half a circle);
  - where the joints of a tail or a whip each turn a long way, so that half way it stands far beside both frames.
And on whole frames, from the same arithmetic:
  - the writer keeps a scale of at most 1 in steps of 1/128: a parent of .001 becomes 0, and what hangs on it (x 1000) is
    gone; .02 becomes .023, a sixth too big;
  - the hurt motion is drawn out to 84 frames, so its frames lie between the game's: a part that jumps was drawn on its way,
    for up to four pictures.

The cure.
  refit   whole frames, from FIT body sizes on: a joint above is written with a value the writer can hold, and the joint
          below with what makes up for it; a jumping part of the drawn-out hurt motion stands on the side of the jump it is on
  hold    a gap: the old value until the next frame (HSD's CON), for the scales and places of all joints whose scales hang
          together; 'hold+' their turns too
  bend    a gap: a curve (HSD's SPL) through the game's own half frame: exact at 60 pictures a second
  still   a gap for which the game has no half frame (Sword's clips, chains the converter swings itself): the part waits for
          the next frame, as on 'hold'
  all     where neither is enough, and where other parts of the body are off the game's half frame in the same gap: the same
          for every joint they hang on
Every candidate is drawn at 1/4, 1/2 and 3/4 and held against the game's own pose there (its clips have the half frame: 60 a
second; Sword's have 30); the nearest one is kept. A look without such a place comes out byte for byte as without this
module. Joints another module has changed keep all their whole frames (only 'still' may fill a gap between two of them in
another way).
"""
import numpy as np

import steps_src as Q

SEE = .05  # (body sizes: a smaller mistake with a joint's scale, for one picture, is left alone)
FIT = .015  # (the same for whole frames, which last)
# (in a gap that is cured, every part this far off the game's half frame goes along: what was together stays together)
TOGETHER = .03
SPIN = .12  # (the same for turns: below it a fast turn looks right between its two frames)
# (a turn of this much within half a frame, 60 degrees, is a step; in a clip of 30 frames a second twice that)
FLIP = 1.05
LEAP = .15  # (a joint the game puts this far away within half a frame is held, not drawn on its way ...)
FLY = .12  # (... if that shows it this far from every place the game has it)
AT = np.array([.25, .5, .75])
# (what a mistake at 1/4 and 3/4 counts: only the 120-picture option shows those, for half as long; .3 there is as bad
#  as SEE, .12 beside the way)
QUARTER = .17
KEY = '_steps_src'  # (what a motion carries: its clips' bytes)
KINDS = ('scale', 'rotation', 'location')


# ---- the clips, kept with the motions read from them ----

def readers():
    import sword, trinity

    def keeping(inner):
        def read_motion(data, fps_out=30, unit=1.0):
            m = inner(data, fps_out, unit)
            if fps_out == 30: m[KEY] = [(data, unit, 0)]
            return m
        return read_motion
    same = trinity.read_motion is sword.read_motion
    sword.read_motion = keeping(sword.read_motion)
    trinity.read_motion = sword.read_motion if same else keeping(trinity.read_motion)
    inner = trinity.chain

    def chain(motions):
        out = inner(motions)
        if len(motions) > 1 and all(KEY in m for m in motions):
            out[KEY] = []
            start = 0
            for m in motions:
                out[KEY] += [(d, u, o + start + (1 if start else 0)) for d, u, o in m[KEY]]
                start += m['frames'] + (1 if start else 0)
        return out
    trinity.chain = chain


# ---- one look: joints and points ----

class Rig:
    """joints in the model's order, and the drawn points hung on them (metres)"""
    gc = 10.0  # (the model's units in a metre: the writer rounds places in the model's units)

    def __init__(s, skel, order, fields, names, geometry, unit):
        s.unit = unit
        s.joints(skel, order, fields)
        s.stand = [np.array([f[k] for f in fields], float) for k in ('scale', 'rotation', 'position')]
        inv = np.array([f['inverse_bind_matrix'] for f in fields], float)[:, :3]
        at = {nm: i for i, nm in enumerate(names)}
        hang = {}
        s.parts = []
        s.points = 0
        for _mn, _mat, f in geometry:
            V = np.array(f['vertices'], float).reshape(-1, 3)
            w = f['bone_weights']
            a = s.points
            s.points += len(V)
            s.parts.append((f['id'], a, s.points))
            if w.bone_name is not None and not w.assignments:
                pairs = {at[w.bone_name]: (np.arange(len(V)), np.ones(len(V)))}
            else:
                l = {}
                for vi, ws in w.assignments or ():
                    for nm, x in ws: l.setdefault(at[nm], []).append((vi, x))
                pairs = {j: (np.array([v for v, _x in q], int), np.array([x for _v, x in q])) for j, q in l.items()}
            for j, (vi, x) in pairs.items(): hang.setdefault(j, []).append((vi + a, x, V[vi]))
        s.binds = []
        total = np.zeros(max(1, s.points))
        for j, l in hang.items():
            ix, x, V = (np.concatenate([q[c] for q in l]) for c in range(3))
            s.binds.append((j, ix, (np.concatenate([V, np.ones((len(V), 1))],
                                                   1) @ np.concatenate([inv[j], [[0, 0, 0, 1]]]).T * x[:, None]).T))
            np.add.at(total, ix, x)
        s.total = np.maximum(total, 1e-6)
        s.twice = {j: len(np.unique(ix)) != len(ix) for j, ix, _H in s.binds}

    def joints(s, skel, order, fields):
        s.bones = [skel[o] for o in order]
        s.n = len(order)
        s.parent = [-1 if f['parent_index'] is None else f['parent_index'] for f in fields]
        s.below = [[] for _ in range(s.n)]
        s.comp = [bool(b.get('flags', 0) & 1) and p >= 0 for b, p in zip(s.bones, s.parent)]
        for i, p in enumerate(s.parent):
            if p >= 0: s.below[p].append(i)

    def place(s, W):
        """(times, points, 3)"""
        out = np.zeros((W.shape[1], 3, max(1, s.points)))
        for j, ix, H in s.binds:
            if s.twice[j]: np.add.at(out, (slice(None), slice(None), ix), W[j] @ H)
            else: out[:, :, ix] += W[j] @ H
        return (out / s.total).transpose(0, 2, 1)

    def carriers(s, hit):
        """the joints that carry some of these points, and all joints above them"""
        c = np.zeros((s.n,) + hit.shape[:-1], bool)
        for j, ix, _H in s.binds: c[j] = hit[..., ix].any(-1)
        for j in range(s.n - 1, -1, -1):
            if s.parent[j] >= 0: c[s.parent[j]] |= c[j]
        return c

    def pile(s, w):
        """written scales multiplied down from the root, axis by axis (what the game's HSD_JObj does with them)"""
        out = w.copy()
        for j, p in enumerate(s.parent):
            if p >= 0: out[j] *= out[p]
        return out


def linked(rig, moves, need):
    """the joints whose written scales hang together where the joints `moves` change theirs, from those in question
    (need): up and down along every joint that is not scaled with a changing parent. Returns (all of them, those
    written inside a changing parent)"""
    waiting, all_, inner = list(need), set(need), set()
    while waiting:
        j = waiting.pop()
        p = rig.parent[j]
        if p >= 0 and moves[p] and (rig.comp[j] or p in all_):
            inner.add(j)
            if p not in all_:
                all_.add(p)
                waiting.append(p)
        if moves[j]:
            for c in rig.below[j]:
                inner.add(c)
                if c not in all_:
                    all_.add(c)
                    waiting.append(c)
    return list(all_), list(inner)


# ---- one motion as the game has it ----

def series(track, n, rest):
    """a clip's track at every whole frame"""
    if len(track) == n + 1 and track[0][0] == 0 and track[-1][0] == n:
        return np.fromiter((x[1] for x in track), float, n + 1)
    import gfmotion
    return np.array(gfmotion.evaluate_timeline(track, [float(f) for f in range(n + 1)], rest), float)


class Clip:
    """a motion as the converter was given it, on a half-frame grid: whole frames from the motion itself, the half
    frames from the game's clip wherever the clip still agrees with the motion on both sides (another module may have
    changed it), else half way"""
    def __init__(s, rig, mot, size):
        n = s.n = max(1, int(mot['frames']))
        J = rig.n
        G = 2 * n + 1
        s.S = np.empty((J, G, 3))
        s.Q = np.empty((J, G, 4))
        s.T = np.empty((J, G, 3))
        s.scaled = np.zeros(J, bool)
        s.ok = True
        # (the half frame is known; a gap of a clip that has 30 frames a second)
        s.half = np.zeros((J, n), bool)
        s.slow = np.zeros((J, n), bool)
        for j, b in enumerate(rig.bones):
            mb = mot['bones'].get(b['name'])
            tr = mb['tracks'] if mb else [[]] * 9
            if mb and mb.get('is_axis_angle'): s.ok = False
            s.scaled[j] = bool(tr[0] or tr[1] or tr[2])
            e = np.empty((n + 1, 3))
            for c in range(3):
                s.S[j, ::2, c] = series(tr[c], n, b['scale'][c]) if tr[c] else b['scale'][c]
                e[:, c] = series(tr[3 + c], n, b['rotation'][c]) if tr[3 + c] else b['rotation'][c]
                s.T[j, ::2, c] = series(tr[6 + c], n, b['translation'][c]) if tr[6 + c] else b['translation'][c]
            s.Q[j, ::2] = Q.quat(e)
        s.S[:, 1::2] = (s.S[:, :-1:2] + s.S[:, 2::2]) / 2
        s.T[:, 1::2] = (s.T[:, :-1:2] + s.T[:, 2::2]) / 2
        s.Q[:, 1::2] = Q.slerp(s.Q[:, :-1:2], s.Q[:, 2::2], .5)
        for data, unit, off in mot.get(KEY) or ():
            c = Q.clip(data, unit)
            st = c['step']
            last = max(1, int((c['n'] - 1) / st) + 1) - 1
            if st not in (1, 2) or last < 1 or off + last > n: continue
            st = int(st)
            k = np.arange(last)
            a, b = st * k, st * k + st
            o = 2 * (off + k)
            for j, bone in enumerate(rig.bones):
                v = c['bones'].get(bone['name'])
                if v is None: continue
                got = np.ones(last, bool)
                if v[0] is not None:
                    got &= (np.abs(s.S[j, o] - v[0][a]).max(1) < 1e-4) & (np.abs(s.S[j, o + 2] - v[0][b]).max(1)
                            < 1e-4)
                if v[1] is not None:
                    got &= (np.abs((s.Q[j, o] * v[1][a]).sum(1)) > 1
                            - 1e-6) & (np.abs((s.Q[j, o + 2] * v[1][b]).sum(1)) > 1 - 1e-6)
                if v[2] is not None:
                    d = s.T[j, o] - v[2][a]
                    got &= np.abs(d - (s.T[j, o + 2] - v[2][b])).max(1) < 1e-3
                if st == 1:
                    s.slow[j, (off + k)[got]] = True
                    continue
                h = (2 * k + 1)[got]
                to = (o + 1)[got]
                s.half[j, (off + k)[got]] = True
                if v[0] is not None: s.S[j, to] = v[0][h]
                if v[1] is not None: s.Q[j, to] = v[1][h]
                if v[2] is not None: s.T[j, to] = v[2][h] + d[got]
        s.jumps(rig, size)

    def jumps(s, rig, size):
        """joints shown or hidden, put elsewhere or turned over within half a frame: (joints, half gaps) switch, leap,
        flip; snap: with all joints that hang together with them"""
        n = s.n
        J = rig.n
        none = np.zeros((J, 1))
        s.snap = np.zeros((J, 2 * n), bool)

        def tests(S, T, R):
            d = np.abs(S[:, 1:] - S[:, :-1])
            a = np.abs(S)
            lo, hi = np.minimum(a[:, 1:], a[:, :-1]), np.maximum(a[:, 1:], a[:, :-1])
            return d.max(2), ((lo < .15) & (hi > 4 * lo) & (hi > .05)).any(2), np.linalg.norm(T[:, 1:] - T[:, :-1],
                    axis=2) * rig.unit, 2 * np.arccos(np.clip(np.abs((R[:, 1:] * R[:, :-1]).sum(2)), 0, 1))
        # (the other half of the same gap: much slower)
        ds, big, far, rot = tests(s.S, s.T, s.Q)
        known = np.repeat(s.half, 2, 1)
        other = np.arange(2 * n) ^ 1
        s.switch = known & big & (ds[:, other] < ds / 3)
        s.leap = known & (far > LEAP * size) & (far[:, other] < far / 3)
        s.flip = known & (rot > FLIP) & (rot[:, other] < rot / 7)
        # (30 frames a second: the game shows nothing between two frames; a jump is a gap unlike the ones around it)
        if s.slow.any():
            ds, big, far, rot = tests(s.S[:, ::2], s.T[:, ::2], s.Q[:, ::2])
            side = lambda x: np.maximum(np.concatenate([none, x[:, :-1]], 1), np.concatenate([x[:, 1:], none], 1))
            a, b, c = s.slow & big & (side(ds) < ds / 4), s.slow & (far > LEAP * size) & (side(far)
                    < far / 4), s.slow & (rot > 2 * FLIP) & (side(rot) < rot / 4)
            for k in np.nonzero((a | b | c).any(0))[0]:
                j = list(set(linked(rig, s.scaled & (ds[:, k] > .01), np.nonzero(a[:, k])[0])[0])
                         | set(np.nonzero(b[:, k] | c[:, k])[0]))
                for v in (s.S, s.T, s.Q): v[j, 2 * k + 1] = v[j, 2 * k]
            s.switch[:, 1::2] |= a
            s.leap[:, 1::2] |= b
            s.flip[:, 1::2] |= c
        for g in np.nonzero((s.switch | s.leap | s.flip).any(0))[0]:
            a = np.abs(s.S[:, g + 1] - s.S[:, g]).max(1) > .01
            s.snap[linked(rig, s.scaled & a, np.nonzero(s.switch[:, g])[0])[0], g] = True
            s.snap[s.leap[:, g] | s.flip[:, g], g] = True

    def at(s, t, plain=False):
        """scale, turn, place at the times t (the motion's own frames), a jump at its middle; plain: from the whole
        frames alone, half way along"""
        t = np.clip(np.asarray(t, float), 0, s.n)
        if plain:
            a = np.minimum(np.floor(t + 1e-9).astype(int), s.n - 1)
            f = t - a
            a, b = 2 * a, 2 * a + 2
        else:
            a = np.minimum(np.floor(2 * t + 1e-9).astype(int), 2 * s.n - 1)
            b = a + 1
            f = 2 * t - a
        f = np.broadcast_to(np.clip(f, 0, 1), (len(s.Q), len(t)))
        if not plain: f = np.where(s.snap[:, a], (f >= .5) * 1.0, f)
        w = f[:, :, None]
        return s.S[:, a] * (1 - w) + s.S[:, b] * w, Q.slerp(s.Q[:, a], s.Q[:, b], f), s.T[:, a] * (1 - w) + s.T[:,
                b] * w

    def within(s, line, x):
        """for every gap between two frames of the line: the joints marked in x (joints, half gaps) somewhere in it"""
        lo, hi = np.minimum(line[:-1], line[1:]), np.maximum(line[:-1], line[1:])
        a = np.clip(np.floor(2 * lo + 1e-6).astype(int), 0, 2 * s.n - 1)
        b = np.clip(np.ceil(2 * hi - 1e-6).astype(int), 1, 2 * s.n)
        c = np.concatenate([np.zeros((len(x), 1), int), np.cumsum(x, 1)], 1)
        return (c[:, np.maximum(b, a)] - c[:, a] > 0) & (hi > lo + 1e-6)


def written(rig, clip, S):
    """the scales as the converter writes them: a joint that is not scaled with its parent, its own over its parent's
    (convert._sample_animations)"""
    out = S.copy()
    for j, p in enumerate(rig.parent):
        if rig.comp[j] and clip.scaled[p]:
            q = S[p]
            ok = np.abs(q) > 1e-4
            out[j] = np.where(ok, S[j] / np.where(ok, q, 1.0), S[j])
    return out


def angles(q, near):
    """the x, y, z angles of a turn that lie nearest to three given ones"""
    e = Q.euler(q)
    best = None
    for c in (e, np.stack([e[..., 0] + np.pi, np.pi - e[..., 1], e[..., 2] + np.pi], -1)):
        c = c + 2 * np.pi * np.round((near - c) / (2 * np.pi))
        d = ((c - near) ** 2).sum(-1, keepdims=True)
        if best is None: best, bd = c, d
        else:
            best = np.where(d < bd, c, best)
            bd = np.minimum(d, bd)
    return best


# ---- the same motion as it is written ----

LINE, HOLD, BEND = 0, 1, 2


def held(values, factor=1.0):
    """numbers as the writer keeps them (its own choice of format for a track, asked anew: detailfix gives it
    another), and its smallest step"""
    from exporter.phases.compose.helpers.animations import _pick_quantization
    v = [float(x) * factor for x in values]
    frac, kind = _pick_quantization(v)
    if kind == 'float': return np.array([float(np.float32(x)) for x in v]) / factor, 0.0
    n = 1 << (frac & 31)
    return np.array([round(x * n) / n for x in v]) / factor, 1.0 / n / factor


class Motion:
    """a motion as it will be drawn, beside the game's"""
    def __init__(s, rig, mot, tracks, frames, line, shown, size=None):
        s.rig, s.L, s.shown = rig, frames, shown
        s.line = np.arange(frames, dtype=float) if line is None else np.asarray(line, float)
        s.tracks = {t.bone_index: t for t in tracks}
        t = np.arange(frames, dtype=float)
        s.V = [np.repeat(r[:, None], frames, 1) for r in rig.stand]
        s.keyed = np.zeros((3, rig.n, 3), bool)
        for j, tr in s.tracks.items():
            for g, kind in enumerate(KINDS):
                for c, keys in enumerate(getattr(tr, kind)):
                    if keys:
                        s.V[g][j, :, c] = np.interp(t, [k.frame for k in keys],
                                                    held([k.value for k in keys], rig.gc if g == 2 else 1.0)[0])
                        s.keyed[g, j, c] = all(k.interpolation.name == 'LINEAR' for k in keys)
        s.settle(mot, size)

    def settle(s, mot, size=None):
        rig = s.rig
        s.size = size or s.stands()
        s.clip = Clip(rig, mot, s.size)
        P = s.clip.at(s.line, True)
        S = written(rig, s.clip, P[0])
        top = np.maximum(1.0, np.abs(S).max(2, keepdims=True))
        # joints something else has changed since (another module, or an angle taken apart in another way): the
        # converter's word for them stands
        d = np.maximum(np.abs(Q.turn(Q.quat(s.V[1])) * s.V[0][:, :, None] - Q.turn(P[1]) * S[:, :, None]).max((2,
                        3)), np.abs(s.V[0] - S).max(2)) / top[..., 0]
        s.other = (d > .03).any(1) | (np.abs(s.V[2] - P[2] * rig.unit) > .15 * rig.unit).any((1, 2))
        # the drawn-out hurt motion has frames between the game's: a jumping part belongs on one side
        k = np.minimum(np.floor(s.line + 1e-9).astype(int), s.clip.n - 1)
        s.caught = (s.clip.snap[:, 2 * k] | s.clip.snap[:, 2 * k + 1]) & (np.abs(s.line - np.round(s.line)) > 1e-6)
        if s.caught.any():
            X = s.clip.at(s.line)
            P = [np.where(s.caught[:, :, None], x, p) for x, p in zip(X, P)]
        s.W = P
        s.switch, s.leap, s.flip = (s.clip.within(s.line, x) for x in (s.clip.switch, s.clip.leap, s.clip.flip))
        # gaps for which the game has no half frame of a joint (30 frames a second, two clips joined, swinging chains
        # worked out by the converter, joints changed by another module); still: those where the joint waits for the
        # next frame, because the way there would show it somewhere else (bulges)
        s.blind = s.other[:, None] | s.clip.within(s.line, np.repeat(~s.clip.half, 2, 1))
        s.still = np.zeros((rig.n, max(0, s.L - 1)), bool)

    def stands(s):
        """the longest side of the body on the motion's first frame"""
        p = s.rig.place(s.world((s.V[0][:, :1], Q.turn(Q.quat(s.V[1][:, :1])), s.V[2][:, :1])))[0]
        v = s.shown[0]
        q = p[v] if v.any() else p
        return max(1e-6, float((q.max(0) - q.min(0)).max()))

    def game(s, ks, q, plain=False):
        """scales as written, turns, places at ks + q: the game's own pose there; plain: the way its engine goes
        between the two frames written"""
        if plain:
            S, T = (s.W[x][:, ks] * (1 - q) + s.W[x][:, np.minimum(ks + 1, s.L - 1)] * q for x in (0, 2))
            R = Q.slerp(s.W[1][:, ks], s.W[1][:, np.minimum(ks + 1, s.L - 1)], q) if q else s.W[1][:, ks]
        else: S, R, T = s.clip.at(s.line[ks] * (1 - q) + s.line[ks + 1] * q)
        out = [written(s.rig, s.clip, S), Q.turn(R), T * s.rig.unit]
        if s.other.any():
            d = s.drawn(ks, q)
            out = [np.where(s.other.reshape((-1,) + (1,) * (x.ndim - 1)), y, x) for x, y in zip(out, d)]
        if not plain and s.still[:, ks].any():
            d = s.drawn(ks, 0.0)
            out = [np.where(s.still[:, ks].reshape((s.rig.n, len(ks)) + (1,) * (x.ndim - 2)), y, x)
                   for x, y in zip(out, d)]
        return out

    def drawn(s, ks, q, mode=None, lift=None):
        """the joints' values as the model draws them at ks + q; mode, lift: how each value's gap is filled (a bent
        one: how far off the middle half way, and how much sooner than later)"""
        out = []
        for g in range(3):
            a, b = s.V[g][:, ks], s.V[g][:, np.minimum(ks + 1, s.L - 1)]
            v = a + (b - a) * q
            if mode is not None:
                v = np.where(mode[g] == HOLD, a, v)
                m = mode[g] == BEND
                if m.any(): v = np.where(m, bent(a, b, q, lift[g]), v)
            out.append(v)
        return out[0], Q.turn(Q.quat(out[1])), out[2]

    def world(s, x): return Q.world(x[0], x[1], x[2], s.rig.parent)

    def seen(s, ks): return s.shown[ks] | s.shown[ks + 1]


def bent(a, b, q, lift):
    """a bent gap at q: the cubic from a to b that is lift[0] off the middle half way; lift[1] moves its first and its
    last quarter against each other"""
    return a + (b - a) * q + 4 * lift[..., 0] * q * (1 - q) + lift[..., 1] * q * (q - .5) * (q - 1)


def apart(A, B): return np.linalg.norm(A - B, axis=-1)


def off_way(X, A, B):
    """how far points are from the straight way between two places"""
    d = B - A
    u = np.clip(((X - A) * d).sum(-1) / np.maximum((d * d).sum(-1), 1e-18), 0, 1)
    return apart(X, A + d * u[..., None])


# ---- whole frames ----

def refit(m):
    """whole frames drawn visibly off the frames the converter was given: m.V put right. Returns (kind, joint, axis)
    of every track rewritten"""
    rig = m.rig
    J = rig.n
    ks = np.arange(m.L)
    g = m.game(ks, 0.0, True)
    B = rig.place(m.world(g))
    caught = m.caught[:, :, None, None]
    def off(V):
        # (all other turns as they should be: only thinned a little)
        return apart(rig.place(m.world((V[0], np.where(caught, Q.turn(Q.quat(V[1])), g[1]), V[2]))),
                     B) * m.shown / m.size
    err = off(m.V)
    worst = err.max(1)
    if worst.max() <= FIT: return []
    carry = rig.carriers((err > .5 * FIT) & (worst > FIT)[:, None]).any(1)
    I = rig.pile(g[0])
    D = np.empty_like(I)
    new = [v.copy() for v in m.V]
    hit = np.zeros((3, J, 3), bool)
    moved = np.zeros(J, bool)
    one = np.ones((m.L, 3))
    deep = np.zeros_like(I)  # (the largest size of anything that hangs on it: from .01 on something is seen)
    for j in range(J - 1, 0, -1):
        if rig.parent[j] >= 0:
            deep[rig.parent[j]] = np.maximum(deep[rig.parent[j]], np.maximum(deep[j], np.abs(I[j])))
    deep = deep > .01
    for j, p in enumerate(rig.parent):
        up, ip = (D[p], I[p]) if p >= 0 else (one, one)
        ok = np.abs(up) > 1e-9
        div = np.where(ok, up, 1.0)
        if (carry[j] or (p >= 0 and moved[p])) and not m.other[j]:
            for c in range(3):
                now = new[0][j, :, c] * up[:, c]
                gone = (np.abs(now) < 1e-6) & (np.abs(I[j, :, c]) > 1e-5) & ok[:, c] & deep[j, :, c]
                if gone.any() or np.abs(now - I[j, :, c]).max() > .01:
                    if not m.keyed[0, j, c]: continue
                    v, step = held(np.where(ok[:, c], I[j, :, c] / div[:, c], g[0][j, :, c]))
                    lost = (v == 0) & (np.abs(I[j, :, c]) > 1e-5) & deep[j, :, c]
                    new[0][j, :, c] = np.where(lost, step, v)
                    hit[0, j, c] = moved[j] = True
                want = np.where(ok[:, c], g[2][j, :, c] * ip[:, c] / div[:, c], g[2][j, :, c])
                far = np.abs(want - new[2][j, :, c]) * np.abs(up[:, c]) > .3 * FIT * m.size
                if far.any():
                    if not m.keyed[2, j, c]: continue
                    new[2][j, :, c] = np.where(far, want, new[2][j, :, c])
                    hit[2, j, c] = True
            if m.caught[j].any():
                a = Q.quat(m.V[1][j])
                b = m.W[1][j]
                far = m.caught[j] & (2 * np.arccos(np.clip(np.abs((a * b).sum(-1)), 0, 1)) > .03)
                if far.any() and m.keyed[1, j].all():
                    new[1][j] = np.where(far[:, None], angles(b, m.V[1][j]), m.V[1][j])
                    hit[1, j] = True
        D[j] = new[0][j] * up
    after = off(new).max(1)
    if after.max() > .8 * worst.max() and after.sum() > .8 * worst.sum(): return []
    m.V = new
    return [tuple(int(z) for z in x) for x in np.argwhere(hit)]


# ---- between two frames ----

def bulges(m):
    """m.wide: how far beside its way between the two whole frames a part is drawn half way, where the game's half
    frame is not there either (body sizes; for the gaps where the joints of a chain turn by more than 60 degrees
    together, or something grows by a fifth); m.bulge: the most of it. Where the game has no half frame of the joints
    that carry such a part, they are to wait for the next frame (m.still)"""
    n = m.L - 1
    rig = m.rig
    m.wide = np.zeros((n, max(1, rig.points)))
    q = Q.quat(m.V[1])
    own = 2 * np.arccos(np.clip(np.abs((q[:, :-1] * q[:, 1:]).sum(2)), 0, 1))
    s = np.abs(m.V[0])
    g = (np.abs(s[:, 1:] - s[:, :-1]) > .2 * np.maximum(s[:, 1:], s[:, :-1])).any(2)
    t = own.copy()
    far = np.linalg.norm(m.V[2][:, 1:] - m.V[2][:, :-1], axis=2) / m.size
    for j, p in enumerate(rig.parent):
        if p >= 0: t[j] += t[p]
    ks = np.nonzero((t > 1.05).any(0) | g.any(0))[0]
    if len(ks):
        A, B = (rig.place(m.world((m.V[0][:, k], Q.turn(Q.quat(m.V[1][:, k])), m.V[2][:, k])))
                for k in (ks, ks + 1))
        X = rig.place(m.world(m.drawn(ks, .5)))
        out = np.minimum(apart(X, (A + B) / 2) - .6 * apart(A, B), off_way(X, A, B)) * m.seen(ks) / m.size
        hot = np.nonzero(out.max(1) > WHY['bulge'])[0]
        if len(hot):
            # (where the game has no half frame of anything: all of it waits)
            K = ks[hot]
            go = ((own > .03) | g | (far > .02))[:, K]
            all_ = (m.blind[:, K] | ~go).all(0)
            m.still[:, K] = (rig.carriers(out[hot] > .6 * WHY['bulge']) | all_) & m.blind[:, K] & go
            m.wide[K] = np.minimum(out[hot], apart(X[hot], rig.place(m.world(m.game(K, .5)))) / m.size)
    m.bulge = m.wide.max(1)


def find(m):
    """the gaps to look at: (gaps, {reason (WHY): how wrong each is drawn, in body sizes}). scale and turn: against
    the way the game's engine goes between the same two frames, so only the converter's own arithmetic counts; switch,
    leap, flip: a joint that the game shows or hides, puts elsewhere or turns over within half a frame, and that the
    lines would show on its way; bulge: a part beside its way, and beside the game's half frame"""
    rig = m.rig
    n = m.L - 1
    none = (np.array([], int), None)
    if n < 1 or not m.clip.ok: return none
    ks = np.arange(n)
    g = m.game(ks, .5, True)
    v = (m.V[0][:, :-1] + m.V[0][:, 1:]) / 2
    m.ds = np.where(m.other[:, None], 0, (np.abs(v - g[0]) / np.maximum(np.abs(g[0]), 1e-3)).max(2))
    m.da = np.where(m.other[:, None], 0,
                    2
                    * np.arccos(np.clip(np.abs((Q.quat((m.V[1][:, :-1] + m.V[1][:, 1:]) / 2)
                                                * Q.slerp(m.W[1][:, :-1], m.W[1][:, 1:], .5)).sum(-1)), 0, 1)))
    sw, lp, fl = (x & ~m.other[:, None] for x in (m.switch, m.leap, m.flip))
    bulges(m)
    look = np.nonzero(((m.ds > .03) | (m.da > .05) | sw | lp | fl).any(0) | (m.bulge > WHY['bulge']))[0]
    if not len(look): return none
    on = m.seen(look)
    K = len(look)
    e = {x: np.zeros(K) for x in WHY}
    m.err = np.zeros((K, max(1, rig.points)))
    far_off = lambda A, B: apart(rig.place(m.world(A)), rig.place(m.world(B))) * on / m.size
    for q in AT:
        d, g = m.drawn(look, q), m.game(look, q, True)
        for x, A in (('scale', (d[0], g[1], d[2])), ('turn', (g[0], d[1], g[2]))):
            z = far_off(A, g)
            e[x] = np.maximum(e[x], z.max(1))
            m.err = np.maximum(m.err, z)
    h, d = m.game(look, .5), m.drawn(look, .5)
    if sw[:, look].any():
        s = sw[:, look][:, :, None]
        z = far_off((np.where(s, d[0], h[0]), h[1], h[2]), h)
        e['switch'] = z.max(1)
        m.err = np.maximum(m.err, z)
    al = (sw | lp | fl)[:, look]
    if al.any():
        s = al[:, :, None]
        z = far_off((np.where(s, d[0], h[0]), np.where(s[..., None], d[1], h[1]), np.where(s, d[2], h[2])), h)
        e['leap'] = z.max(1)
        m.err = np.maximum(m.err, z)
    if fl[:, look].any():
        s = fl[:, look][:, :, None, None]
        z = far_off((h[0], np.where(s, d[1], h[1]), h[2]), h)
        e['flip'] = z.max(1)
        m.err = np.maximum(m.err, z)
    e['bulge'] = m.bulge[look]
    m.err = np.maximum(m.err, np.where(m.wide[look] > WHY['bulge'] * .6, m.wide[look], 0))
    bad = np.any([e[x] > WHY[x] for x in WHY], 0)
    m.err = m.err[bad]
    return look[bad], {x: y[bad] for x, y in e.items()}


WHY = {'scale': SEE, 'turn': SPIN, 'switch': SEE, 'leap': FLY, 'flip': FLY, 'bulge': .11}
ORDER = ('line', 'still', 'hold', 'turn', 'hold, turn', 'hold+', 'hold+, turn', 'bend', 'bend, turn', 'turn hold',
         'hold+, turn hold')


def cure(m, ks, e):
    """(mode, lift) for the gaps ks: each value's way through the gap"""
    rig = m.rig
    J, K = rig.n, len(ks)
    on = m.seen(ks)
    a = [v[:, ks] for v in m.V]
    b = [v[:, ks + 1] for v in m.V]
    ends = [rig.place(m.world((x[0], Q.turn(Q.quat(x[1])), x[2]))) for x in (a, b)]
    own = [m.game(ks, q) for q in AT]
    side = [rig.place(m.world(x)) for x in own]
    H = side[1]
    turns_ = [m.clip.at(m.line[ks] * (1 - q) + m.line[ks + 1] * q)[1] for q in AT]
    still = m.still[:, ks][:, :, None]
    may = [np.abs(y - x) > t for x, y, t in zip(a, b, (1e-4, 1e-4, 1e-6))]
    moved = [x & k[:, None] & ~m.other[:, None, None] & ~still for x, k in zip(may, m.keyed)]
    wait = [x & k[:, None] & still for x, k in zip(may, m.keyed)]
    I = [rig.pile(x[0]) for x in own]

    def lifts(mode):
        """how every bent value runs (bent()): through the game's half frame, its quarters as near the game's as a
        cubic can, all made up for what the joints above are drawn with"""
        def run(a, b, goal):
            l = np.zeros(a.shape + (2,))
            l[..., 0] = goal(1, (a + b) / 2) - (a + b) / 2
            P = [bent(a, b, q, l) for q in AT]
            k = ((goal(0, P[0]) - P[0]) - (goal(2, P[2]) - P[2])) / .09375
            most = 10 * (np.abs(l[..., 0]) + np.abs(b - a))
            l[..., 1] = np.clip(k, -most, most)
            return l
        out = [np.zeros((J, K, 3, 2)) for _ in range(3)]
        out[1] = run(a[1], b[1], lambda i, near: np.where(m.other[:, None, None], near, angles(turns_[i], near)))
        D = [np.empty_like(x) for x in I]
        for j, p in enumerate(rig.parent):
            up = [D[i][p] if p >= 0 else np.ones((K, 3)) for i in range(3)]
            ok = [np.abs(x) > 1e-9 for x in up]
            div = [np.where(o, x, 1.0) for o, x in zip(ok, up)]
            out[0][j] = run(a[0][j], b[0][j], lambda i, _n: np.where(ok[i], I[i][j] / div[i], own[i][0][j]))
            out[2][j] = run(a[2][j], b[2][j], lambda i, _n: own[i][2][j] * np.where(ok[i],
                        (I[i][p] if p >= 0 else 1.0) / div[i], 1.0))
            for i, q in enumerate(AT):
                D[i][j] = np.where(mode[0][j] == HOLD, a[0][j],
                                   np.where(mode[0][j] == BEND, bent(a[0][j], b[0][j], q, out[0][j]),
                                            a[0][j] + (b[0][j] - a[0][j]) * q)) * up[i]
        return out

    def judge(mode, lift, points=False):
        """(where the game never has the part, away from the game's half frame) for each gap (points: for each point);
        points not drawn wrong count with what a cure adds only"""
        X = [rig.place(m.world(m.drawn(ks, q, mode, lift))) for q in AT]
        t = apart(X[1], H)
        wild = np.minimum(t, np.minimum(*(apart(X[1], P) for P in ends)))
        for x, g, q in ((X[0], side[0], .25), (X[2], side[2], .75)):
            w = np.minimum(apart(x, g), np.minimum(off_way(x, ends[0], H), off_way(x, H, ends[1])))
            out = np.minimum(apart(x, ends[0] + (ends[1] - ends[0]) * q) - .6 * step, off_way(x, *ends))
            wild = np.maximum(wild, np.maximum(QUARTER * w, .42 * np.minimum(w, out)))
        x = np.stack([wild, t]) * on / m.size
        if not base: base.append(x)
        x = np.where(sick, x, np.maximum(0, x - base[0]))
        return x if points else x.max(2)
    step = apart(*ends)
    # the joints that carry what is drawn wrong, and theirs
    none = [np.zeros((J, K, 3), np.int8) for _ in range(3)]
    tries = {'line': (none, [np.zeros((J, K, 3, 2))] * 3)}
    sick = m.err > .5 * SEE
    base = []
    judge(*tries['line'])
    sick = sick | (base[0][1] > TOGETHER)
    carry = rig.carriers(sick)
    ring = np.zeros((J, K), bool)
    inner = np.zeros((J, K), bool)
    turns = np.zeros((J, K), bool)
    for i, k in enumerate(ks):
        if e['scale'][i] > SEE or e['switch'][i] > SEE:
            need = [int(j) for j in np.nonzero(((m.ds[:, k] > .03) | (m.switch[:, k] & ~m.other)) & carry[:, i])[0]]
            s = m.V[0][:, k:k + 2]
            w = m.W[0][:, k:k + 2]
            moves = ((np.abs(w[:, 1] - w[:, 0]) > .01 * np.maximum(1e-3, np.abs(w).min(1))).any(1)
                     & m.clip.scaled) | (np.abs(s[:, 1] - s[:, 0]) > .01 * np.maximum(1e-3,
                        np.abs(s).min(1))).any(1) & (m.ds[:, k] > .03)
            if need:
                x, y = linked(rig, moves, need)
                ring[x, i] = True
                inner[y, i] = True
        if e['turn'][i] > SPIN: turns[:, i] = (m.da[:, k] > .035) & carry[:, i]
        for w in ('leap', 'flip'):
            if e[w][i] > FLY:
                x = (m.leap | m.switch | m.flip if w == 'leap' else m.flip)[:, k] & ~m.other & carry[:, i]
                ring[x, i] = True
                inner[x, i] = True

    def want(name, *how):
        mode = [x.copy() for x in none]
        for g, sel, x in how: mode[g][sel[:, :, None] & moved[g]] = x
        for x, w in zip(mode, wait): x[w] = HOLD
        tries[name] = (mode, lifts(mode) if any((x == BEND).any() for x in mode) else tries['line'][1])
    R, I_, T = ring, inner, turns & ~ring
    if still.any(): want('still')
    if R.any():
        want('hold', (0, R, HOLD), (2, I_, HOLD))
        want('hold+', (0, R, HOLD), (1, R, HOLD), (2, R, HOLD))
        want('bend', (0, R, BEND), (1, R, BEND), (2, R, BEND))
    if turns.any():
        want('turn', (1, turns, BEND))
        want('turn hold', (1, turns, HOLD))
    if R.any() and turns.any():
        want('hold, turn', (0, R, HOLD), (2, I_, HOLD), (1, turns, BEND))
        want('hold+, turn', (0, R, HOLD), (1, R, HOLD), (2, R, HOLD), (1, T, BEND))
        want('bend, turn', (0, R, BEND), (1, R | turns, BEND), (2, R, BEND))
        want('hold+, turn hold', (0, R, HOLD), (1, R | turns, HOLD), (2, R, HOLD))
    names = [x for x in ORDER if x in tries]
    got = np.stack([judge(*tries[x]) for x in names])

    def pick(i):
        wild, away = got[:, 0, i], got[:, 1, i]
        fit = np.nonzero(wild <= max(SEE, 1.2 * wild.min()))[0]
        best = away[fit].min()
        return int(next(x for x in fit if away[x] <= best + .03))
    c = [pick(i) for i in range(K)]
    poor = lambda x, i: got[x, 0, i] > SEE or got[x, 1, i] > SEE + TOGETHER
    if any(poor(x, i) for i, x in enumerate(c)):  # (last: everything the parts hang on)
        small = (.003, .003, .05 * rig.unit)

        def whole(keep):
            mode = [np.where(h == HOLD, HOLD, np.where(carry[:, :, None] & x, BEND, 0))
                    for h, x in zip(keep, moved)]
            mode = [np.where((y == BEND) & (np.abs(x[..., 0]) <= t), 0, y).astype(np.int8)
                    for x, y, t in zip(lifts(mode), mode, small)]
            return mode, lifts(mode)
        for again in (True, False):
            tries['all bend'] = whole([np.where(w, HOLD, 0) for w in wait])
            # (and joints below them that made up for them on the line)
            more = rig.carriers(judge(*tries['all bend'], True)[0] > .5 * SEE) & ~carry
            if not again or not more.any(): break
            carry = carry | more
        tries['all hold'] = ([np.where(w | carry[:, :, None] & x & (np.abs(q - p) > 2 * t), HOLD, 0).astype(np.int8)
                              for x, p, q, t, w in zip(moved, a, b, small, wait)], tries['line'][1])
        more = ['all bend', 'all hold']
        for x in ('hold', 'hold+'):
            if x in tries:
                more.append(x + ', all bend')
                tries[more[-1]] = whole(tries[x][0])
        names += more
        got = np.concatenate([got, np.stack([judge(*tries[x]) for x in more])])
        c = [pick(i) if poor(x, i) else x for i, x in enumerate(c)]
    mode = [x.copy() for x in none]
    lift = [np.zeros((J, K, 3, 2)) for _ in range(3)]
    for i, x in enumerate(c):
        for g in range(3):
            mode[g][:, i] = tries[names[x]][0][g][:, i]
            lift[g][:, i] = tries[names[x]][1][g][:, i]
    return mode, lift


# ---- writing it down ----

def rekey(C, keys, marks, lift, new=None):
    """a track with some one-frame gaps filled in another way: a key on both sides of each (on the line that is
    there), nothing else moved; new: the value of every whole frame, where those have changed"""
    I = C.Interpolation
    old = {k.frame: k.value for k in keys}
    ends = {float(k) for k in marks} | {float(k + 1) for k in marks}
    if new is None:
        fr = sorted(old)
        va = [old[f] for f in fr]
        need = sorted(set(fr) | ends)
        val = {f: old[f] if f in old else float(np.interp(f, fr, va)) for f in need}
    else:
        need = sorted({float(f) for f in C.thin([float(v) for v in new], 1e-7)} | ends)
        val = {f: float(new[int(f)]) for f in need}
    # HSD's curve through a gap: its slope at the start is the slope_in of the key that ends it (a key of its own,
    # HSD's SLP, where it is not the slope of the key before), its slope at the end that key's slope_out. A bent gap
    # that is followed by a line or a held value ends in two keys on the same frame
    out = []
    before = None
    for f in need:
        kind = marks.get(int(f), LINE)
        ending = before
        key = lambda how, **x: C.IRKeyframe(frame=f, value=val[f], interpolation=how, **x)
        d = val.get(f + 1, val[f]) - val[f]
        l, k = lift[int(f)] if kind == BEND else (0.0, 0.0)
        before = (d + 4 * l + k / 2, d - 4 * l + k / 2) if kind == BEND else None
        if ending: out.append(key(I.BEZIER, slope_in=ending[0], slope_out=ending[1]))
        elif kind == BEND: out.append(key(I.BEZIER, slope_in=0.0, slope_out=before[0]))
        if kind != BEND: out.append(key(I.CONSTANT if kind == HOLD else I.LINEAR))
    return out


def visible(rig, tracks, frames):
    """(frames, points) bool: the part is drawn"""
    out = np.ones((frames, max(1, rig.points)), bool)
    by = {t.material_mesh_name: t.alpha for t in tracks or () if t.alpha}
    for i, a, b in rig.parts:
        if i in by:
            k = by[i]
            out[:, a:b] = (1 - np.interp(np.arange(frames), [x.frame for x in k], [x.value for x in k]) * 255
                           > .02)[:, None]
    return out


def treat(m):
    """what is to be written of one motion: {(kind, joint, axis): (marks, lifts, new values or None)}"""
    fit = refit(m)
    ks, e = find(m)
    waiting = {c: [{}, {}, m.V[c[0]][c[1], :, c[2]]] for c in fit}
    if len(ks):
        mode, lift = cure(m, ks, e)
        for g in range(3):
            for j, i, c in np.argwhere(mode[g]):
                t = waiting.setdefault((g, int(j), int(c)), [{}, {}, None])
                t[0][int(ks[i])] = int(mode[g][j, i, c])
                t[1][int(ks[i])] = lift[g][j, i, c].tolist()
    return waiting


def work(C, skel, order, fields, names, parsed, used, geometry, out, hurt, again):
    sampled, mats, lengths, lines = out
    rig = Rig(skel, order, fields, names, geometry, C.UNIT)
    size = None
    write = []
    for i in used:
        frames = lengths[i]
        line = np.array(again if again is not None and i == hurt else lines[i], float)
        if len(line) != frames: line = np.arange(frames, dtype=float)
        m = Motion(rig, parsed[i], sampled.get(i, []), frames, line, visible(rig, mats.get(i), frames), size)
        size = m.size
        write.append((m, treat(m)))
    for m, waiting in write:
        for (g, j, c), (marks, lift, new) in waiting.items():
            ch = list(getattr(m.tracks[j], KINDS[g]))
            ch[c] = rekey(C, ch[c], marks, lift, new)
            setattr(m.tracks[j], KINDS[g], ch)


def install():
    import switch2pkx as S, legs_fix
    C = S.C
    readers()
    sample = C._sample_animations

    def sampled(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable, hit_motion=None):
        legs_fix.LAST.pop('timeline', None)
        out = sample(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable,
                     hit_motion=hit_motion)
        work(C, gf_skel, order, bone_fields, unique_names, parsed, used, geometry, out, hit_motion,
             legs_fix.LAST.get('timeline'))
        return out
    C._sample_animations = sampled
