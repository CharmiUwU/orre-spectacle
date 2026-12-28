"""Faints made again, for looks that came out torn, standing or with a part in the air.

Stands where the plug-in `ground` stands and changes only the faint. Which clip it is made from, which way the body is
let go and what is held together was chosen from many tries; faints.json says it for each look:
  how      own: the look's own clip laid on the floor; sleep: its lying-down clip played as a fall; fall: the body let go
  clip     (sleep) how the clip's name begins
  way      (fall) s r: to a side, f b: forward and back, d e: forward to a side;  force: how hard it is pushed
  care     (fall) 0: joints give way as far as they like; 1: no further than in the look's own clips; 2: small parts are
           held as well; 3: the body stays in one piece
  open     (fall) the wings are not folded;  late: let go only at the end of the look's own clip;  bent: pulled towards the
           pose the model was made in
  held     (own, sleep) the face is one piece and what hangs turns no further than in the look's own clips;  near: only the
           second of the two
  shut     lids that fall shut in the stagger stay shut;  riders: what goes with another part than the one it hangs on
           (a catch in a beak, a ring on a wrist) stays on that
  rigid limp   as in ground_looks.json
and rarer ones, explained where they are read. lies.json says how each fall ended when it was chosen, so that a body that
rolls otherwise on another processor is noticed and let go again."""
import functools
import json
from pathlib import Path

import numpy as np

import ground
import ground_faint as GF
from ground_faint import blend, drawn_out, ease, head, kept_on, raised, settle, smooth, take, under_
from ground_rig import Clip, euler_quat, quat_euler, slerp
import limp
from limp import qinv, qmul, qrot, spread
import stances
from tools.common import require

LOOKS = json.loads(Path(__file__).with_name('faints.json').read_text(encoding='utf8'))
LIES = json.loads(Path(__file__).with_name('lies.json').read_text(encoding='utf8'))  # (what `lies` measured)
WAYS = dict(s=(0, 0, 1.), r=(0, 0, -1.), f=(1., 0, 0), b=(-1., 0, 0), d=(.7, 0, .7), e=(.7, 0, -.7))
# how far a joint may turn beyond the look's own clips: radians, share of its own range, radians at most
CARE = {1: (.05, .25, .26), 2: (.03, .12, .14), 3: (.03, .12, .14)}
HANG = (.05, .25, .35)
FACE = ('mouth', 'jaw', 'lip', 'tongue', 'cheek', 'teeth', 'tooth', 'beak', 'nose')
ON_HEAD = ('horn', 'frill', 'collar', 'shell', 'crest', 'helmet', 'mask')
LIMBS = ('spine', 'waist', 'hips', 'neck', 'head', 'tail', 'leg', 'thigh', 'shin', 'arm', 'body')
WINGS = ('wing', 'shoulder', 'fin')
EYES = ('eye', 'pupil', 'iris', 'lash', 'brow')
# the chosen push, and those tried when the body does not lie after it: how much harder, degrees turned
PUSHES = ((1, 0), (1.03, 0), (.97, 0), (1, 90), (1, 180), (.7, 0), (1.4, 20), (1.4, 0), (2.4, -60))
NEAR = .06                                              # as low as the chosen fall: no more than this higher (see `lies`)


def ranges(B, clips, small, share, most, fine=.05, cap=60):
    """the turns each body takes in its parent in the look's own clips, thinned out, and how far it may go beyond them
    (radians): small + share of its range, at most `most`"""
    turns = [[] for _ in range(B.n)]
    par = np.maximum(B.par, 0)
    for c in clips:
        _x, _q, _r, qt = B.follow(c)
        size = spread(B.rig, c.S, c.R, c.T)[1][:, np.array(B.joint)]
        seen = np.abs(size).max(2) > .05
        seen &= seen[:, par]
        for b in range(B.n): turns[b].append(qt[seen[:, b], b])
    count, first, kept, room = np.zeros(B.n, np.int32), np.zeros(B.n, np.int32), [], np.zeros(B.n)
    at = 0
    for b in range(B.n):
        q = np.concatenate(turns[b]) if turns[b] else np.zeros((0, 4))
        if B.par[b] < 0 or not len(q): continue
        r = fine
        q = q[::max(1, len(q) // 1500)]
        while True:  # (a few turns that lie no further than r from every other)
            left = q
            pick = []
            while len(left) and len(pick) <= cap:
                pick.append(left[0])
                left = left[2 * np.arccos(np.clip(np.abs(left @ left[0]), 0, 1)) > r]
            if len(pick) <= cap: break
            r *= 1.5
        pick = np.array(pick)
        wide = float(2 * np.arccos(np.clip(np.abs(pick @ pick.T), 0, 1)).max())
        count[b], first[b] = len(pick), at
        at += len(pick)
        kept.append(pick)
        room[b] = min(most, small + share * wide) + (r if r > fine * 1.01 else 0) * .5
    return count, first, np.ascontiguousarray(np.concatenate(kept) if kept else np.zeros((1, 4)), np.float64), room


# ---- what stays together

def eyes(look):
    """[(points of one eye with its lids and lashes, points of the skin round it)]"""
    rig = look.rig
    ok = look.shown_at(0)
    tris = np.concatenate([p['tris'] for p in rig.parts])
    used = np.zeros(len(rig.P), bool)
    used[tris[ok[tris].all(1)]] = True
    top = rig.J[np.arange(len(rig.P)), rig.W.argmax(1)]
    P = rig.points(look.idle, [0])[0]
    lids = np.array([any(x in n.lower() for x in EYES) for n in rig.names])[top]
    E = np.nonzero(used & lids)[0]
    O = np.nonzero(used & ~lids & ~np.isin(top, look.debris))[0]
    side = np.array([1 if n.lower().startswith(('left', 'l_')) else 2 if n.lower().startswith(('right', 'r_')) else 0
                     for n in rig.names])[top]
    out = []
    for k in (0, 1, 2):
        e = E[side[E] == k]
        e = e[::max(1, len(e) // 200)]
        if len(e) < 3 or not len(O): continue
        near = np.zeros(len(O), bool)
        c = P[e].mean(0)
        q = np.nonzero(np.linalg.norm(P[O] - c, axis=1)
                       < np.linalg.norm(P[e] - c, axis=1).max() + .05 * look.size)[0]
        for a in range(0, len(q), 400):
            d = ((P[O[q[a:a + 400]]][:, None] - P[e][None]) ** 2).sum(-1)
            near[q[a:a + 400]] = np.sqrt(d).min(1) < .045 * look.size
        r = O[near]
        r = r[::max(1, len(r) // 200)]
        if len(r) >= 6: out.append((e, r))
    return out


def on(rig, points, least):
    """the joints that carry at least a share of the skin of some points"""
    w = np.zeros(len(rig.names))
    np.add.at(w, rig.J[points].ravel(), rig.W[points].ravel())
    w /= max(w.sum(), 1e-9)
    return [int(i) for i in np.nonzero(w >= least)[0]]


def between(rig, joints):
    """the joints on the ways from some joints up to the one they all hang on"""
    ways = []
    for j in set(joints):
        w = [j]
        while rig.parent[w[-1]] >= 0: w.append(rig.parent[w[-1]])
        ways.append(w[::-1])
    if len(ways) < 2: return set()
    n = 0
    while all(len(w) > n and w[n] == ways[0][n] for w in ways): n += 1
    return {i for w in ways for i in w[n:]}


def one_piece(look):
    """joints that go with what they sit on: the face, all that lies between an eye and the skin round it, and what hangs
    on the head, but for long hair and big ears (option `head`: false leaves the last ones free)"""
    rig = look.rig
    names = [n.lower() for n in rig.names]
    area = limp.areas(rig) * look.shown_at(0)
    own = np.zeros(len(names))
    for k in range(4): np.add.at(own, rig.J[:, k], rig.W[:, k] * area)
    own /= max(own.sum(), 1e-9)
    out = {i for i, n in enumerate(names) if i in look.lidj or any(x in n for x in FACE) and own[i] < .12}
    for e, k in eyes(look): out |= between(rig, on(rig, e, .15) + on(rig, k, .08))
    hd = head(rig)
    if hd is not None and look.k.get('head', True):
        under = own.copy()
        for i in reversed(rig.order):
            if rig.parent[i] >= 0: under[rig.parent[i]] += under[i]
        big = {i for i in range(len(names)) if i != hd and rig.parent[i] == hd and under[i] >= .045
               and not any(x in names[i] for x in FACE + ON_HEAD)}
        out |= {i for i in range(len(names)) if i != hd and under_(rig, i, hd)
                and not any(under_(rig, i, b) for b in big)}
    return sorted(out)


def small_parts(look):
    """everything small, and all that is neither trunk, neck, limb nor tail; a big wing hangs from the joints that carry
    nearly all of it, its fingers are held (option `wings`: false holds all of it, "feelers" lets feelers hang as well)"""
    rig = look.rig
    B = limp.Bodies(rig, look.idle, 0, look.shown_at(0), most=60, hold=look.props, rigid=look.rigid)
    out = []
    for b, j in enumerate(B.joint):
        n = rig.names[j].lower()
        if B.par[b] >= 0 and (B.share[b] < .02 or not any(x in n for x in LIMBS)
                              or any(x in n for x in ('feeler',) + WINGS)):
            out.append(j)
    wings = look.k.get('wings', True)
    of = [sum(B.share[c] for c in range(B.n) if under_(rig, B.joint[c], j)) for j in B.joint]
    root = {}
    for b, j in enumerate(B.joint):
        p = B.par[b]
        n = rig.names[j].lower()
        if not wings or p < 0 or not any(x in n for x in WINGS + (('feeler',) if wings == 'feelers' else ())): continue
        r = root[b] = root.get(p, b)
        if j in out and of[r] >= .05 and of[b] >= .8 * of[r]: out.remove(j)
    return out + [i for i in range(len(rig.names)) if i not in B.at and rig.parent[i] >= 0]


def riders(look):
    """parts that hang on one joint but go with another in the look's own faint -> [(joint, holder)]"""
    if hasattr(look, '_riders'): return look._riders
    look._riders = out = []
    if not look.k.get('riders'): return out
    rig, c = look.rig, look.own
    n = len(rig.names)
    w = np.zeros(n)
    np.add.at(w, rig.J.ravel(), rig.W.ravel())
    w /= max(w.sum(), 1e-9)
    under = w.copy()
    for i in reversed(rig.order):
        if rig.parent[i] >= 0: under[rig.parent[i]] += under[i]
    e = min(look.own_end, c.n - 1) + 1
    q, _a, x, _l = spread(rig, c.S[:e], c.R[:e], c.T[:e])
    no = ('feeler', 'eye', 'pupil', 'lash', 'brow')
    heavy = [i for i in range(n) if w[i] > .003 and not any(k in rig.names[i].lower() for k in no)]
    done = set(np.asarray(look.debris).tolist())
    for j, h in look.k.get('rides', {}).items():  # (option `rides`: chosen, {joint: its holder})
        out.append((rig.names.index(j), rig.names.index(h)))
        done.add(out[-1][0])
    def loose(j, h):  # (how much it moves against that joint, in sizes of the body)
        r = qrot(qinv(q[:, h]), x[:, j] - x[:, h])
        t = qmul(qinv(q[:, h]), q[:, j])
        turn = 2 * np.arccos(np.clip(np.abs((t * t[:1]).sum(-1)), 0, 1))
        return float(np.linalg.norm(r - r[0], axis=1).max()) / look.size + .05 * float(turn.max())
    for j in rig.order:
        p = rig.parent[j]
        if (p < 0 or under[j] < .0008 or under[j] > (.5 if j in look.props else .25) or j in done
                or any(under_(rig, j, k) for k in done) or any(k in rig.names[j].lower() for k in no[1:])):
            continue
        v = loose(j, p)
        if v < .12: continue
        # (nothing rides on what rides itself)
        b = [(loose(j, h), h) for h in heavy if not under_(rig, h, j) and not any(under_(rig, h, a) for a, _h in out)]
        if not b: continue
        m = min(b)[0]
        if m > .08 or m > .35 * v: continue
        out.append((j, max((w[h], h) for d, h in b if d < m + .02)[1]))
        done.add(j)
    return out


def ridden(look, clip, go):
    """those parts stay from frame `go` on (the chosen ones all the time) where they are on what they go with"""
    if not riders(look) or go >= clip.n - 1: return clip
    rig = look.rig
    c = Clip(clip.S.copy(), clip.R.copy(), clip.T.copy(), clip.named.copy(), clip.name)
    q, a, x, _l = spread(rig, c.S, c.R, c.T)
    let_go = go
    for j, h in riders(look):
        go = 0 if rig.names[j] in look.k.get('rides', ()) else let_go
        p, F = rig.parent[j], c.n - go
        r = qrot(qinv(q[go, h]), x[go, j] - x[go, h])
        t = qmul(qinv(q[go, h]), q[go, j])
        xj = x[go:, h] + qrot(q[go:, h], np.broadcast_to(r, (F, 3)))
        qj = qmul(q[go:, h], np.broadcast_to(t, (F, 4)))
        ap = a[go:, p]
        ap = np.where(np.abs(ap) > 1e-6, ap, 1)
        c.T[go:, j] = qrot(qinv(q[go:, p]), xj - x[go:, p]) / ap
        c.R[go:, j] = quat_euler(qmul(qinv(q[go:, p]), qj))
        c.named[j, 1:] = True
        for i in range(len(rig.names)):
            if i != j and under_(rig, i, j):
                c.S[go:, i], c.R[go:, i], c.T[go:, i] = c.S[go, i], c.R[go, i], c.T[go, i]
                c.named[i] = True
    return c


# ---- the faint

def kept_shut(look, clip, f):
    """lids that fall shut in the stagger stay shut (the clip opens them again while the body comes to rest)"""
    names = look.rig.names
    j = np.array([i for i in sorted(look.lidj) if 'mesh' not in names[i].lower() and 'brow' not in names[i].lower()], int)
    asleep = ([look.more[k] for k in sorted(look.more) if 'sleep' in k and '+' in k]
              or [look.more[k] for k in sorted(look.more) if 'sleep' in k])[0]
    r = .03 * look.size
    q0 = euler_quat(look.idle.R[:1, j])
    def lids(c):
        q = euler_quat(c.R[:, j])
        q = q * np.where((q * q0).sum(-1) < 0, -1, 1)[..., None]
        return np.concatenate([2 * r * q, c.T[:, j], r * c.S[:, j]], 2).reshape(c.n, -1)
    awake = lids(look.idle)[0]
    d = lids(asleep)[-1] - awake
    shut = (lids(look.own) - awake) @ d / float(d @ d)  # (in every frame of its own faint: 0 as in the idle, 1 as asleep)
    n = min(look.own_end, look.own.n - 1)
    g = int(np.nonzero(shut[:n + 1] >= shut[:n + 1].max() - .1)[0][-1])
    a = np.nonzero(np.asarray(f) >= g - 1e-6)[0][0]
    c = Clip(clip.S.copy(), clip.R.copy(), clip.T.copy(), clip.named.copy(), clip.name)
    c.S[a:, j], c.R[a:, j], c.T[a:, j] = look.own.S[g, j], look.own.R[g, j], look.own.T[g, j]
    c.named[j] = True
    return c


def fall(look, harder, turned):
    """the look's own stagger, then the body let go, laid on the floor where it comes to rest; its push may be harder than
    faints.json says and turned by some degrees -> None when it flies apart"""
    rig, k, care = look.rig, look.k, look.k.get('care', 0)
    s1, go = GF.reel(look)
    n1 = look.own_end
    if k.get('late'): s1, go = n1, int(np.clip(round(n1 / 1.6), 16, 34))
    F = go + 78
    i = np.arange(F)
    f = np.interp(i, [0, go, go + max(6, (n1 - s1) / 1.7)], [0, s1, n1])
    clip = kept_on(look, take(look.own, f, rig.parent))
    if k.get('shut'): clip = kept_shut(look, clip, f)
    clip = GF.closing(look, clip, go, go + 9)
    if look.folded is not None and not k.get('open'):  # (wings and legs as the look folds them when it sleeps)
        clip = blend(clip, take(look.folded, np.zeros(F)), ease((i - go) / 14.) * .85)
    low = look.low.curve(clip, look.own_mot, frames=np.arange(go + 2), src=f[:go + 2])[0]
    need = np.maximum(0, -low)
    if need.max() > .003 * look.h:
        need = np.maximum.accumulate(need[::-1])[::-1] if need[-1] >= need.max() * .8 else need
        e = np.zeros(F)
        e[:go + 2] = np.maximum(smooth(need, 2), need) * ease(np.arange(go + 2) / 6.)
        e[go + 2:] = e[go + 1]
        clip = raised(rig, clip, e)
    # the body: what is one piece, what is loose, how far each joint may turn
    shown = look.shown_at(f[go])
    if care and riders(look):
        shown = shown & ~np.isin(rig.J[np.arange(len(rig.J)), rig.W.argmax(1)],
                                 [i for i in range(len(rig.names)) if any(under_(rig, i, j) for j, _h in riders(look))])
    held = look.rigid + small_parts(look) if care == 2 else list(range(len(rig.names))) if care == 3 else look.rigid
    B = limp.Bodies(rig, clip, go, shown, most=30, hold=look.props, rigid=held + (one_piece(look) if care else []))
    B.loose |= np.isin(B.joint, look.props)
    if care and not k.get('loose_parts'): B.loose[:] = False  # (option `loose_parts`: what floats is let go)
    own = ranges(B, look.clips(), *CARE[care]) if care else None
    clip = B.still(clip, go, look.lidj)
    if k.get('bent'):
        joints = np.array([i in B.at and i != B.trunk for i in range(len(rig.names))])
        clip = blend(clip, Clip(clip.S, np.broadcast_to(rig.br, clip.R.shape), clip.T, clip.named, ''),
                     (ease((i - go) / 10.) * .8)[:, None] * joints[None])
    # let go
    stand, feet = GF.feet(B)
    size = B.size
    g = 981 * (size / 100) ** .5
    tau = np.sqrt(size / g)
    com = (B.com * B.mass[:, None]).sum(0)
    high = max(com[1], .05 * size)
    low = B.P[B.ok][:, 1].min()
    up = feet == 0 or com[1] - low > 0 and low > .06 * look.h
    L = np.linalg.norm(B.ucom - B.piv, axis=1) + .05 * size
    t = np.clip((i - go) / (tau * 30), 0, 12)
    soft = (look.stiff * B.under * g * L) * np.interp(t, [0, 1, 3], [2., 1., .6])[:, None]
    if not up:
        soft[:, stand] = (.45 * look.stiff * g * high * np.interp(t, [0, .8, 2.0], [1, .6, .06]))[:, None]
    lim = np.where(stand, .9, .7)
    kd = np.interp(t, [0, 2, 4], [2., 6, 12])
    damp = np.tile(np.interp(t, [0, 2.2, 3.2, 4.2, 5.4], [.2, .8, 4, 16, 70])[:, None], (1, B.n))
    damp[:, B.loose] = damp[:, B.loose] * 1.5 + np.interp(t, [0, 1.6, 2.4], [0, 1, 5])[:, None]
    way, a = WAYS[k['way']], np.radians(turned)
    if turned: way = way[0] * np.cos(a) + way[2] * np.sin(a), 0, way[2] * np.cos(a) - way[0] * np.sin(a)
    turn = np.array(way) * (k['force'] * harder) / tau * np.sqrt(size / high) * (1 if not up else min(1, high / size))
    push = np.zeros((B.n, 6))
    push[:, 3:] = turn
    push[:, :3] = np.cross(turn, B.com - (com if up else np.array([com[0], 0, com[2]])))
    X, Q, _hit, bad = B.fall(clip, go, soft, lim, kd, damp, g, push, mu=.7, bounce=.2,
                             free=np.nonzero(B.loose)[0] if B.loose.any() else None, own=own)
    if bad or not np.isfinite(X).all() or not np.isfinite(Q).all(): return None
    # on the skin, stopped when it lies still, set on the floor
    c = B.pose(clip, X, Q, go)
    if care: c = ridden(look, c, go)
    busy = np.nonzero(np.abs(np.diff(X, axis=0)).max((1, 2)) / size > .004)[0]
    rest = min(F - 2, int(busy[-1]) + 2 if len(busy) else go + 20)
    end = min(F, rest + 1 + GF.HOLD)
    frames = np.minimum(np.arange(end), rest)
    m = settle(look, take(c, frames), f[frames], (go, min(rest, end - 2)), rest, 'fall', loose=False)
    m.go = go
    return m


def lies(look, m):
    """how a faint ends: height of its middle against the idle's and against the lowest it could rest at, height of the
    belly and of the head, degrees it is rolled over, share of the skin drawn out"""
    s = m.state_(look)
    return s.F, s.G, s.b, s.H, s.tilt, drawn_out(look, m)


def lying_fall(look):
    """a fall that ends lying. How a body rolls hangs on the last digits of the arithmetic, which are not the same on every
    processor: where it does not lie, nor as low as in the chosen fall (some are too round or too flat to tip over), or is
    drawn out though the chosen fall was not, it is let go again, pushed otherwise; when no push helps, the best is taken"""
    chosen, best = LIES[look.key], None
    for n, push in enumerate(PUSHES, 1):
        m = fall(look, *push)
        if m is None: continue
        *pose, drawn = lies(look, m)
        as_low = (all(a <= b + NEAR for a, b in zip(pose[:4], chosen))
                  and (pose[4] >= chosen[4] - 5 or chosen[4] < 45))  # (where it tipped over, it has to tip over again)
        over = max(0, drawn - (GF.DRAWN if chosen[5] <= GF.DRAWN else 1.25 * chosen[5]))
        rank = not (m.state.down() or as_low), over, pose[0] + pose[3]
        if best is None or rank < best[0]: best = rank, m
        if not any(rank[:2]): break
    require(best, 'A body flew apart in its fall')
    if n > 1: print(f'{look.key}: let go {n} times' + (', the best is taken' if any(best[0][:2]) else ''), flush=True)
    return best[1]


def calmed(look, m, n=12):
    """option `calm`: thin tails (by their first joints) that whip up into the air once more when the body has landed: from
    then on they come to rest, the swing they have dying away, and go the short way to where they lie at the end"""
    rig = look.rig
    c = m.clip
    y = GF.heights(look, c)
    hit = max(int(np.nonzero(y - y[-1] < .06 * look.idle_state.at)[0][0]), GF.reel(look)[1 if m.how == 'fall' else 0] + 1)
    j = np.array([i for i in range(len(rig.names)) if any(under_(rig, i, rig.names.index(r)) for r in look.k['calm'])], int)
    e = min(hit + n, c.n - 1)
    q = euler_quat(c.R[:, j])
    one, two = q[hit], q[hit - 1]
    d = qmul(one, qinv(two))
    d = d * np.where(d[:, 3:] < 0, -1, 1)
    w = np.minimum(2 * np.arccos(np.clip(d[:, 3], -1, 1)), .3)
    axis = d[:, :3] / np.maximum(np.linalg.norm(d[:, :3], axis=1), 1e-9)[:, None]
    k = np.arange(c.n - hit, dtype=float)
    h = .5 * w[None] * ((1 - np.exp(-.5 * k)) / .5)[:, None]
    a = qmul(np.concatenate([np.sin(h)[..., None] * axis[None], np.cos(h)[..., None]], -1),
             np.broadcast_to(one, (len(k),) + one.shape))
    t = np.broadcast_to(ease(k / max(1, e - hit))[:, None], a.shape[:2])
    R = c.R.copy()
    R[hit:, j] = quat_euler(slerp(a, np.broadcast_to(q[-1], a.shape), t))
    R[e:, j] = c.R[-1, j]
    m.clip = Clip(c.S, R, c.T, c.named, c.name)
    return m


def own_joints(look, m, words, frames):
    """joints whose names hold one of some words go on as in the look's own faint, at those frames of it"""
    c = m.clip
    j = np.array([i for i, n in enumerate(look.rig.names) if any(x in n.lower() for x in words) and 'mesh' not in n.lower()], int)
    o = take(look.own, frames, look.rig.parent)
    c = Clip(c.S.copy(), c.R.copy(), c.T.copy(), c.named.copy(), c.name)
    c.S[:, j], c.R[:, j], c.T[:, j] = o.S[:, j], o.R[:, j], o.T[:, j]
    c.named[j] = True
    m.clip = c
    return m


def gaze(look, c, most):
    """option `gaze`: eyeballs that turn about the middle of the head: where a move turns them further than `most` degrees
    from the idle, all their turns in it are made smaller, so that they stay in the socket -> (clip, the joints)"""
    R, named, done = c.R.copy(), c.named.copy(), []
    for i, n in enumerate(look.rig.names):
        if 'eyeball' not in n.lower() or 'root' in n.lower(): continue
        q = euler_quat(c.R[:, i])
        a = np.broadcast_to(euler_quat(look.idle.R[:1, i]), q.shape)
        w = np.degrees(2 * np.arccos(np.clip(np.abs((q * a).sum(1)), 0, 1))).max()
        if w > most:
            R[:, i] = quat_euler(slerp(a, q, np.full(len(q), most / w)))
            named[i, 1] = True
            done.append(i)
    return Clip(c.S, R, c.T, named, c.name), done


def build(look):
    """the faint of a look as faints.json says"""
    k = look.k
    if k['how'] == 'fall': m = lying_fall(look)
    else:
        keep = look.rigid
        if k.get('held'): look.rigid = keep + one_piece(look)
        m = GF.own_clip(look) if k['how'] == 'own' else GF.sleep_clip(look, next(n for n in look.more if n.startswith(k['clip'])))
        look.rigid = keep
        if look.props and look.limp_ok: m = GF.let_drop(look, m)
    if k.get('calm'): m = calmed(look, m)
    m = GF.eased_in(look, m)
    if k.get('mouth'):  # ([frame of its own faint, frame of this one]: until then jaw and tongue play the look's own clip)
        to, by = k['mouth']
        m = own_joints(look, m, ('tongue', 'jaw', 'teeth'), np.minimum(np.arange(m.clip.n) * to / by, to))
    if k.get('rooted'): m = ground.rooted(look, m)  # (part of it is in the floor in the game, and stays there)
    if k.get('eyes'): m = own_joints(look, m, EYES, m.src)
    if k.get('gaze'): m.clip = gaze(look, m.clip, k['gaze'])[0]
    return m


class Look(GF.Look):
    """what a faint is made from, with the options of faints.json"""
    def __init__(s, rig, idle, own, own_mot, more, lids=None, fallback=False, **k):
        if 'until' in k:  # (its own clip jumps after this frame: it stays as in it)
            left = own.left
            own = take(own, np.minimum(np.arange(own.n), k['until']))
            own.left = left
        # (own_lids: its lids stay as its own clip moves them)
        super().__init__(rig, idle, own, own_mot, more, None if k.get('own_lids') else lids, fallback, **k)
        s.k = k
        if k.get('end') == 'last':  # (its last frame lies, not one before; `restless`: it still flaps then, and comes to a stop)
            s.own_end = own.n - 1
            s.restless = bool(k.get('restless'))


def straight(rig, idle, c):
    """option `sticks`: soft chains, three joints and more in a row, that a clip names but keeps all the time as the model was
    built, a straight stick, though the idle bends them, count as left out (Suicune's right ribbon) -> the clip without them"""
    n = len(rig.names)
    still = (c.named[:, 1] & idle.named[:, 1] & (np.abs(c.R - rig.br).max((0, 2)) < 2e-3)
             & np.array([any(x in m.lower() for x in GF.SOFT) for m in rig.names]))
    turn = np.abs((euler_quat(idle.R) * euler_quat(rig.br)[None]).sum(-1))
    bent = np.degrees(2 * np.arccos(np.clip(turn, 0, 1))).min(0)
    named = c.named.copy()
    for i in np.nonzero(still)[0]:
        if rig.parent[i] >= 0 and still[rig.parent[i]]: continue
        chain = [i]
        for j in chain: chain.extend(k for k in range(n) if rig.parent[k] == j and still[k])
        if len(chain) >= 3 and bent[chain].sum() >= 60: named[chain, 1] = False
    return Clip(c.S, c.R, c.T, named, c.name)


def moves(look, motions):
    """what faints.json says about other motions: lowered to the floor (option `lower`: by a share of the body's height),
    eyeballs held -> {id of a motion: the new one}"""
    rig, k, new = look.rig, look.k, {}
    for name, by in k.get('lower', {}).items():
        kind, i = name.split()
        mot = motions[kind][int(i)][1]
        top = {rig.names[j]: rig.bt[j, 1] for j in rig.top}
        new[id(mot)] = ground.lifted_tracks(mot, list(top), 0., top, np.full(int(mot['frames']) + 1, -by * look.h))
    if k.get('gaze'):
        for kind, name, mot in ((kind, n, m) for kind, v in motions.items() for n, m in v if kind not in ('idle', 'faint')):
            clip, joints = gaze(look, rig.arrays(mot, name=name), k['gaze'])
            if joints: new[id(mot)] = ground.turned(mot, rig, clip, joints)
    return new


prepare = ground.prepare


def install():
    """`ground` with these faints"""
    stances.STIFF.clear()                               # (that is option `sticks` here)
    ground.table('ground_looks.json').clear()
    ground.table('ground_looks.json').update(LOOKS)
    now = {}
    look_at, changed, gaps, left_out = ground.look_at, ground.changed, ground.gaps, ground.left_out
    drape, first, soft, pace = GF.drape, GF.reel, GF.SOFT, GF.PACE

    def with_clips(rig, motions, more, key, report=None):
        require(key in LOOKS, 'faints.json has no row for ' + key)
        require(LOOKS[key]['how'] != 'fall' or key in LIES, 'lies.json has no row for ' + key)
        now.update(k=LOOKS[key])
        # (option `strands`: "limbs": in moves on the ground tails, legs and arms are laid along it as hair is)
        GF.SOFT = LIMBS if LOOKS[key].get('strands') == 'limbs' else soft
        GF.PACE = LOOKS[key].get('pace', pace)          # (how fast the lying-down clip may be played)
        look, lift, fills = look_at(rig, motions, more, key, report)
        look.key = key
        now.update(look=look)
        return look, lift, fills

    def with_moves(model, key):
        model, timing = changed(model, key)
        new = moves(now['look'], stances.one_set(model['motions']))
        return dict(model, motions={kind: [(n, new.get(id(m), m)) for n, m in v] for kind, v in model['motions'].items()}), timing

    def held(look, clip, B, *a):
        if look.k.get('held') or look.k.get('near'):
            B.fall = functools.partial(B.fall, own=ranges(B, look.clips(), *HANG))
        return drape(look, clip, B, *a)

    ground.look_at, ground.changed = with_clips, with_moves
    ground.gaps = lambda rig, idle, c: gaps(rig, idle, straight(rig, idle, c) if now['k'].get('sticks') else c)
    ground.left_out = lambda rig, idle, c: left_out(rig, idle, straight(rig, idle, c) if now['k'].get('sticks') else c)
    GF.Look, GF.build, GF.drape = Look, build, held
    # (option `stagger`: how many frames of its own clip are shown, and at which frame it is let go)
    GF.reel = lambda look: look.k.get('stagger') or first(look)
    ground.install()
