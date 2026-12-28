"""Motion kept as finely as the source has it.

 1. weights: the converter rounds a corner's hold on its joints to steps of .1 (convert.limit_weights). In motion the worst
    corner of a look then stands 15 of 1440 screen lines off in the middle, 55 at most: Pikachu's shut eyes show slits,
    Solosis's a ragged edge, mouths break. The game draws a list of triangles for every ten different sets of weights, so
    finer steps for all make 1.8 times as many lists. Instead corners share a set only where it does not show: a corner takes
    a set another one has if that moves it no more than SEEN lines of 1440 (the look filling the screen; LIDS on an eyelid's
    joints) at the moments looked at, in all the look's motions; else its own, exact.
 2. keys: a key is left out if the line between its neighbours is within KEY of the turn (radians), the place and the scale,
    and a track's numbers are packed so that none is more than PACK off. The errors add up along a chain of joints: in the
    converter's own steps Iron Bundle's tail stood 81 lines off.
"""
import math

import numpy as np

import ground_rig
from looks import LOOK

SEEN, LIDS = 4.0, 1.0
COARSE = {'form/77-1': 16.0}  # (SEEN for a look that would have far too many lists)
MOMENTS = 8  # (of each motion)
KEY = dict(rotation=.001, location=.0002, scale=.001)
PACK = .0005
SHARE = {}  # (what plan() found for the look being written)


def _key(ws): return tuple((n, round(float(x), 5)) for n, x in ws)


class Rig(ground_rig.Rig):
    """the joints alone"""
    def _points(s, model):
        s.P, s.J, s.W, s.parts = np.zeros((1, 3)), np.zeros((1, 4), int), np.tile([1., 0, 0, 0], (1, 1)), []


def plan(model, parsed, limit):
    """{set of weights: the set to use for it}. A corner that hangs on one joint alone in steps of .02 (from .99 on)
    keeps to that one, and no other is put on one alone: limit_weights then gives the same answer to that question
    before the plan is made and after (glow and swordfix ask it to know how a part will be drawn)"""
    seen = COARSE.get(LOOK.get('sub'), SEEN)
    names = [b['name'] for b in model['skeleton']]
    sets = {}
    pts = []
    own = []
    for me in model['meshes']:
        m = (model.get('materials') or {}).get(me['material']) or {}
        if m.get('skip') or (me.get('skip') and not me.get('_appear')) or not me['triangles']:
            continue
        for p, ws in zip(me['positions'], me['weights']):
            ws = [(names[b], x) for b, x in ws if x > 0 and 0 <= b < len(names)]
            if ws:
                own.append(sets.setdefault(_key(ws), len(sets)))
                pts.append(p[:3])
    if not pts: return {}
    rig = Rig(model)
    at = rig.at
    keys = list(sets)
    own = np.array(own)
    H = np.concatenate([np.array(pts, float), np.ones((len(pts), 1))], 1)
    J = np.zeros((len(keys), 4), int)
    X = np.zeros((len(keys), 4))
    N = []
    for i, k in enumerate(keys):  # (its four strongest joints, in the order of the skeleton)
        d = {}
        for n, x in k: d[n] = d.get(n, 0.0) + x
        top = sorted(d.items(), key=lambda q: -q[1])[:4]
        t = sum(x for _n, x in top)
        top = sorted((at.get(n, 0), n, x / t) for n, x in top)
        N.append(tuple(n for _j, n, _x in top))
        for c, (j, _n, x) in enumerate(top):
            J[i, c] = j
            X[i, c] = x
    Y = []
    size = None
    for mo in parsed:
        n = float(mo.get('frames') or 0)
        fr = np.unique(np.round(np.linspace(0, n, MOMENTS + 1)[:-1])) if n else np.array([0.])
        c = rig.arrays(mo, fr)
        W = rig.world(c.S, c.R, c.T)
        M = np.empty_like(W)
        M[..., :3] = W[..., :3] @ rig.inv[None, :, :, :3]
        M[..., 3] = np.einsum('fbij,bj->fbi', W[..., :3], rig.inv[:, :, 3]) + W[..., 3]
        # (moment, joint, corner, place)
        y = np.stack([np.einsum('fvij,vj->fvi', M[:, J[own, q]], H) for q in range(4)], 1).astype(np.float32)
        if size is None:
            q = np.einsum('kvi,vk->vi', y[0], X[own])
            size = float((q.max(0) - q.min(0)).max()) or 1.0
        Y.append(y)
    Y = np.concatenate(Y)
    order = np.argsort(own, kind='stable')
    first = np.searchsorted(own[order], np.arange(len(keys) + 1))
    out = {}
    have = {}
    for i in sorted(range(len(keys)), key=lambda i: first[i] - first[i + 1]):
        nm = N[i]
        k = len(nm)
        one = limit([(c, x) for c, (_n, x) in enumerate(keys[i])], [n for n, _x in keys[i]], 4, .02)
        if len(one) == 1:
            out[keys[i]] = one
            continue
        # (weights sum to 1: only how the joints part counts)
        v = order[first[i]:first[i + 1]]
        y = Y[:, :k, v]
        y = y - y[:, :1]
        cand = []
        for pick in range(1, 1 << k):  # (sets of the same joints, or of some of them)
            q = [c for c in range(k) if pick >> c & 1]
            if len(q) < 2: continue
            for w in have.get(tuple(nm[c] for c in q), ()):
                z = np.zeros(k)
                z[q] = w[:len(q)]
                cand.append(z)
        most = min(seen, LIDS) if any('eyelid' in n.lower() or '_lid' in n.lower() for n in nm) else seen
        w = X[i, :k]
        got = None
        if cand:
            C = np.array(cand)
            e = np.sqrt((np.einsum('fkvi,ck->cfvi', y, (C - w).astype(np.float32)) ** 2).sum(3)).max((1,
                        2)) * 1440.0 / size
            b = int(e.argmin())
            if e[b] <= most: got = C[b]
        if got is None:
            got = np.round(w, 4)
            got[int(got.argmax())] += 1 - got.sum()
            z = np.zeros(4)
            z[:k] = got
            have.setdefault(nm, []).append(z)
        out[keys[i]] = sorted([(n, round(float(x), 6)) for n, x in zip(nm, got) if x > 0], key=lambda q: -q[1])
    return out


def _packing(A, most):
    """the add-on's own choice where it is close enough; else the smallest kind of number that is; else a float"""
    own, kinds, whole = A._pick_quantization, A._QUANT_CANDIDATES, A.HSD_A_FRAC_FLOAT

    def pick(values, channel_type=None):
        v = [x for x in values if x is not None]
        if not v: return whole, 'float'
        flag, pack = own(v, channel_type)
        if pack == 'float': return flag, pack
        s = 1 << (flag & 0x1F)
        if max(abs(x - round(x * s) / s) for x in v) <= most: return flag, pack
        top = max(abs(x) for x in v)
        bits = math.ceil(math.log2(top + 1)) if top > 1e-6 else 0
        below = min(v) < -1e-6
        for kind, name, lo, hi in kinds:
            if lo >= 0 and below: continue
            f = A._usable_bits(lo, hi) - bits
            if not 0 <= f <= 31: continue
            s = 1 << f
            if all(lo <= round(x * s) <= hi and abs(x - round(x * s) / s) <= most for x in v):
                return kind | f, name
        return whole, 'float'
    return pick


def install():
    import switch2pkx as S
    import exporter.phases.compose.helpers.animations as A
    limit, motions = S.C.limit_weights, S._motions

    def _motions(model):
        r = motions(model)
        SHARE.clear()
        SHARE.update(plan(model, r[0].values(), limit))
        return r

    def limit_weights(weights, bone_names, most=4, step=0.1):
        got = SHARE.get(_key([(bone_names[b], x) for b, x in weights if x > 0 and 0 <= b < len(bone_names)]))
        return list(got) if got else limit(weights, bone_names, most, min(step, .02))
    S._motions, S.C.limit_weights = _motions, limit_weights
    S.C.TOLERANCE.update(KEY)
    A._pick_quantization = _packing(A, PACK)
