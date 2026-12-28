"""A faint that ends down on the floor, at rest, from the best source a look has.

build(look) -> Made: the new clip (every frame), which frame of the look's own faint each of its frames shows (for eyes,
lights and hidden parts), the frame it lies still from, and how it was made:
  own    the look's own clip already lies down: only brought to the floor
  sleep  its own clip's stagger, then its lying-down clip, played as a fall
  fall   its own clip's stagger, then the body let go limp (limp.py): the skin itself meets the floor; of several falls the
         one that lies best, and one that draws the skin out, or does not lie, only when no other is left
Units: centimetres, 30 frames a second.
"""
import numpy as np
import limp
from limp import qmul, qinv, qrot, spread
from ground_rig import Clip, euler_quat, quat_euler, slerp

BALL = limp._ball(400)
HOLD = 8  # (frames of lying still at the end; the game holds the last one)
LONGEST = 105
PACE = 3.2  # (at most so many frames of a lying-down clip in one)
DRAWN = .0045  # (the share of its skin that a fall may draw out)
BEHIND = 1000  # (added to the score of a fall that draws out more, or does not lie: it comes behind every other)


# ---- where the skin is

class Low:
    """the points that can be lowest: each joint's outermost ones"""
    def __init__(s, rig):
        top = rig.J[np.arange(len(rig.P)), rig.W.argmax(1)]
        used = np.zeros(len(rig.P), bool)
        s.part = np.full(len(rig.P), -1)
        for k, p in enumerate(rig.parts):
            used[p['a']:p['b']] = p['used']
            s.part[p['a']:p['b']] = k
        pick = set()
        D = limp._ball(26)
        for j in np.unique(top[used]):
            for k in np.unique(s.part[(top == j) & used]):
                i = np.nonzero((top == j) & used & (s.part == k))[0]
                pick.update(i[np.unique((rig.P[i] @ D.T).argmax(0))].tolist())
        s.pick = np.array(sorted(pick))
        s.joint = top[s.pick]
        s.part = s.part[s.pick]
        s.rig = rig

    def without(s, joints):
        """leave the points of some joints out (bits that drop away through the floor)"""
        keep = ~np.isin(s.joint, joints)
        if keep.any(): s.pick, s.joint, s.part = s.pick[keep], s.joint[keep], s.part[keep]

    def points(s, clip, frames=None): return s.rig.points(clip, frames, s.pick)

    def shown(s, mot, frames):
        """(frames, points): drawn in that frame of a motion"""
        vis = (mot or {}).get('visibility') or {}
        out = np.ones((len(frames), len(s.pick)), bool)
        for k, p in enumerate(s.rig.parts):
            v = vis.get(p['name'])
            on = np.array([bool(v[min(int(f), len(v) - 1)]) for f in frames]) if v else np.full(len(frames),
                    p['idle'] if p['appear'] else True)
            out[:, s.part == k] = on[:, None]
        out[~out.any(1)] = True
        return out

    def curve(s, clip, mot=None, frames=None, src=None):
        """the lowest drawn point of each frame; src: the motion's frame each one shows"""
        P = s.points(clip, frames)
        f = np.arange(clip.n) if frames is None else frames
        on = s.shown(mot, f if src is None else src)
        return np.where(on, P[:, :, 1], 1e9).min(1), P, on


def smooth(x, w):
    if w < 1: return x
    k = np.hanning(2 * w + 3)[1:-1]
    k /= k.sum()
    return np.convolve(np.pad(x, w, mode='edge'), k, mode='valid')


def ease(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def take(c, f, parent=None):
    """a clip at fractional frames; parent (each joint's): a part hidden, shown or swapped by its size within one
    frame is not caught half way"""
    f = np.clip(np.asarray(f, float), 0, c.n - 1)
    a = np.floor(f).astype(int)
    b = np.minimum(a + 1, c.n - 1)
    t = f - a
    if (t < 1e-9).all():
        return Clip(c.S[a].copy(), c.R[a].copy(), c.T[a].copy(), c.named.copy(), c.name)
    R = quat_euler(slerp(euler_quat(c.R[a]), euler_quat(c.R[b]), np.broadcast_to(t[:, None], c.R[a].shape[:2])))
    same = np.abs(c.R[a] - c.R[b]).max(-1) < 1e-9
    R[same] = c.R[a][same]
    R[t < 1e-9] = c.R[a][t < 1e-9]
    w = np.broadcast_to(t[:, None], R.shape[:2]).copy()
    j = swaps(c.S[a], c.S[b])
    if parent is not None and j.any(): j |= j[:, np.maximum(parent, 0)] & (parent >= 0)[None]
    j |= np.linalg.norm(c.T[b] - c.T[a], axis=2) > .5 * max(np.linalg.norm(c.T[0], axis=1).max(), 1e-6)
    w[j] = np.round(w[j])
    w = w[..., None]
    return Clip(c.S[a] * (1 - w) + c.S[b] * w, R, c.T[a] * (1 - w) + c.T[b] * w, c.named.copy(), c.name)


def swaps(A, B, much=1.6):
    """joints whose size differs so much between two poses that one of them hides or swaps a part"""
    A, B = np.abs(A), np.abs(B)
    hi = np.maximum(A, B)
    return ((hi / np.maximum(np.minimum(A, B), 1e-4)).max(-1) > much) & (hi.max(-1) > .05)


def blend(a, b, w):
    """a to b by w (one value a frame, or frames x joints)"""
    w = np.asarray(w, float)
    w = np.broadcast_to(w[:, None] if w.ndim == 1 else w, a.R.shape[:2])
    v = w[..., None]
    R = quat_euler(slerp(euler_quat(a.R), euler_quat(b.R), w))
    R = np.where(v <= 0, a.R, np.where(v >= 1, b.R, R))
    # (a part one of the two hides goes in one step)
    j = swaps(a.S, b.S, 3.0)
    v = np.where(j[..., None], (v >= .5) * 1.0, v)
    return Clip(a.S * (1 - v) + b.S * v, R, a.T * (1 - v) + b.T * v, a.named | b.named, a.name)


def raised(rig, c, dy):
    """the clip with everything on the root moved up by dy (a value a frame)"""
    T = c.T.copy()
    n = c.named.copy()
    dy = np.broadcast_to(np.asarray(dy, float), (c.n,))
    for i in rig.top:
        T[:, i, 1] += dy
        n[i, 2] = True
    return Clip(c.S, c.R, T, n, c.name)


# ---- how a pose lies

def lows(B):
    """the lowest drawn point of each body"""
    low = np.full(B.n, 1e9)
    np.minimum.at(low, B.wb.argmax(1)[B.ok], B.P[B.ok][:, 1])
    return low


def head(rig):
    """the head's joint, by its name"""
    if not hasattr(rig, 'head_'):
        c = [i for i, n in enumerate(rig.names) if n.lower() in ('head', 'head_01', 'head01', 'neck_head')] or [i
                for i, n in enumerate(rig.names) if n.lower().startswith('head')]
        rig.head_ = c[0] if c else None
    return rig.head_


def under_(rig, i, j):
    """joint i is j or hangs on it"""
    while i >= 0:
        if i == j: return True
        i = rig.parent[i]
    return False


def main_parts(B):
    """the bodies that make up the trunk: what is light enough to give way (arms, wings, tails, leaves) left out"""
    m = np.zeros(B.n, bool)
    for b in range(B.n):
        m[b] = B.joint[b] == B.trunk or B.under[b] >= .25 or (B.mass[b] >= .12 and B.par[b] >= 0 and m[B.par[b]])
    return m


class State:
    """a pose measured: centre and lowest point, the lowest its centre could rest at, the trunk's height, tilt and
    belly"""
    def __init__(s, rig, clip, f, ok, idle=None, bodies=None):
        B = s.B = bodies or limp.Bodies(rig, clip, f, ok, most=40, least=.004)
        p = B.P[B.ok]
        s.com = (B.com * B.mass[:, None]).sum(0)
        q = p - s.com
        q = q[np.unique((q @ BALL.T).argmax(0))]
        s.rest = float((q @ BALL.T).max(0).min())
        s.lo = float(p[:, 1].min())
        s.hi = float(p[:, 1].max())
        s.at = float(s.com[1]) - s.lo
        s.q = spread(rig, clip.S[[f]], clip.R[[f]], clip.T[[f]])[0][0, B.trunk]
        s.low = lows(B)
        s.main = main_parts(B)
        s.h = s.hi - s.lo
        i = idle or s
        body = float(s.low[s.main].min())  # (light parts under the floor do not carry it: they will lie on it)
        if s.lo < -.03 * i.h and idle is not None and body > s.lo + .02 * i.h:
            s.lo = min(body, 0.0)
            s.at = float(s.com[1]) - s.lo
        t = B.joint.index(B.trunk) if B.trunk in B.joint else 0
        s.belly = float(min(s.low[t], min((s.low[b] for b in np.nonzero(s.main)[0] if B.mass[b] >= .12),
                                          default=1e9))) - s.lo
        hd = head(rig)
        j = [b for b in range(B.n) if hd is not None and under_(rig, B.joint[b], hd)]
        j = [b for b in j if B.share[b] > 0]
        s.top = float((B.com[j, 1] * B.mass[j]).sum() / B.mass[j].sum()) - s.lo if j else float(np.percentile(p[:,
                        1], 92)) - s.lo
        s.H = s.top / max(i.top, 1e-6)
        s.F = s.at / max(i.at, 1e-6)
        s.G = s.at / max(s.rest, 1e-6)
        s.b = s.belly / max(i.h, 1e-6)
        up = qrot(qmul(s.q, qinv(i.q)), np.array([0, 1., 0]))
        s.tilt = float(np.degrees(np.arccos(np.clip(up[1], -1, 1))))

    def down(s):
        """lying: rolled over, or low with the belly on the floor"""
        return (s.tilt >= 45 and s.G <= 1.4 and s.b < .12) or (s.F <= .5 and s.b < .14
                and s.H <= .62) or (s.F <= .64 and s.G <= 1.45 and s.b < .1 and s.H <= .56) or (s.F <= .82
                and s.G <= 1.15 and s.b < .06 and s.H <= .5)


def loop_start(c):
    """where a clip's closing loop begins: the frame that looks like the last one"""
    n = c.n
    if n < 40: return n - 1
    a, b = int(n * .3), n - 24
    q = euler_quat(c.R)
    d = 1 - np.abs((q * q[-1]).sum(-1))
    e = d[a:b].sum(1) + (np.abs(c.T[a:b] - c.T[-1]).sum(-1) / (np.abs(c.T).max() + 1)).sum(1) * .5
    return a + int(e.argmin())


def debris(rig, idle, own, h, trunk):
    """small joints that leave the body in the faint (sparks, drops, iron filings)"""
    f = np.unique(np.linspace(0, idle.n - 1, 9).astype(int))
    xi = spread(rig, idle.S[f], idle.R[f], idle.T[f])[2]
    xo = spread(rig, own.S, own.R, own.T)[2]
    di = np.linalg.norm(xi - xi[:, [trunk]], axis=2).max(0)
    do = np.linalg.norm(xo - xo[:, [trunk]], axis=2).max(0)
    a = np.zeros(len(rig.names))
    ar = limp.areas(rig)
    np.add.at(a, rig.J[np.arange(len(rig.P)), rig.W.argmax(1)], ar)
    a /= max(a.sum(), 1e-9)
    drop = (xo[:, :, 1] - xo[:1, :, 1]).min(0)
    bits = {j for j in range(len(a)) if 0 < a[j] < .02
            and (do[j] > 1.5 * di[j] + .35 * h or a[j] < .006 and drop[j] < -.6 * h
                 and xo[:, j, 1].min() < -.25 * h)}
    more = True  # (a joint that carries nothing but such bits goes with them)
    while more:
        more = False
        for j in range(len(a)):
            if j in bits or a[j] > 1e-6: continue
            c = [k for k in range(len(a)) if rig.parent[k] == j]
            if c and all(k in bits for k in c):
                bits.add(j)
                more = True
    return np.array(sorted(bits), int)


PART = ('eye', 'pupil', 'lash', 'wing', 'head', 'jaw', 'ear', 'tooth', 'tongue')
LIMB = ('foot', 'feet', 'toe', 'leg', 'thigh', 'crotch', 'arm', 'hand', 'shoulder')


def props(rig, idle, own, size, trunk, but=()):
    """things a Pokemon holds: skin joined to nothing else that its clips move about beside the joint it hangs on
    (drum sticks, a leek, a mask, a hammer)"""
    J = len(rig.names)
    a = limp.areas(rig)
    skin = np.zeros(J)
    for k in range(4): np.add.at(skin, rig.J[:, k], rig.W[:, k] * a)
    skin /= max(skin.sum(), 1e-9)
    under = skin.copy()
    kids = np.eye(J, dtype=bool)
    for i in reversed(rig.order):
        p = rig.parent[i]
        if p >= 0:
            under[p] += under[i]
            kids[p] |= kids[i]
    way = np.linalg.norm(np.ptp(np.concatenate([idle.T, own.T]), 0), axis=1) / size
    other = {n.lower(): i for i, n in enumerate(rig.names)}
    for i, n in enumerate(rig.names):  # (what one hand holds, the other does too)
        k = other.get(n.lower().replace('left_', 'right_')) if n.lower().startswith('left_') else None
        if k is not None: way[i] = way[k] = max(way[i], way[k])
    tris = np.concatenate([p['tris'] for p in rig.parts])
    out = []
    done = np.zeros(J, bool)
    on = rig.W > .02
    for i in rig.order:
        if done[i] or i in but or way[i] < (.5 if any(x in rig.names[i].lower() for x in LIMB)
                                            else .25) or not .003 < under[i] < .5 or kids[i][
                trunk] or i in rig.top or any(x in rig.names[i].lower() for x in PART):
            continue
        m = (on & kids[i][rig.J]).any(1)
        t = m[tris]
        if (t.any(1) & ~t.all(1)).any() or ((on & ~kids[i][rig.J]).any(1) & m).any(): continue
        j = i
        while skin[j] < 1e-6:  # (the joint that carries it: a bare chain above says nothing)
            c = [k for k in range(J) if rig.parent[k] == j and under[k] > .98 * under[j]]
            if not c: break
            j = c[0]
        out.append(j)
        done |= kids[i]
    return out


def kept_on(look, clip):
    """those bits stay where the first frame has them (in a fall that is not the look's own they would fly off
    sideways)"""
    if not len(look.debris): return clip
    c = Clip(clip.S.copy(), clip.R.copy(), clip.T.copy(), clip.named, clip.name)
    j = look.debris
    c.S[:, j], c.R[:, j], c.T[:, j] = look.own.S[0, j], look.own.R[0, j], look.own.T[0, j]
    return c


# ---- the makers

class Made:
    """a new faint: its clip, the frame of the look's own faint each frame shows, the frame it rests from, how, its
    end"""
    def __init__(s, clip, src, rest, how):
        s.clip, s.src, s.rest, s.how, s.state = clip, np.asarray(src, float), int(rest), how, None

    def state_(s, look):
        s.state = State(look.rig, s.clip, s.clip.n - 1, look.shown_at(s.src[-1]), look.idle_state)
        return s.state


def drawn_out(look, m):
    """the share of the skin that a faint draws out to more than 1.6 times what any of the look's own clips does"""
    rig = look.rig
    T = np.concatenate([p['tris'] for p in rig.parts])
    T = T[look.shown_at(0)[T].all(1)]
    def edges(clip, frames):
        P = rig.points(clip, frames)[:, T]
        return P, np.linalg.norm(P - np.roll(P, -1, 2), axis=3)
    if not hasattr(look, 'longest'):
        every = look.clips()
        n = max(2, min(5, round(36 / len(every))))
        look.longest = np.max([edges(c, np.unique(np.linspace(0, c.n - 1, n).astype(int)))[1].max(0) for c in every], 0)
    end = min(m.rest, m.clip.n - 1)
    P, long = edges(m.clip, sorted({min(end, m.go + i) for i in (6, 12, 18, 26)} | {(m.go + end) // 2, end}))
    area = np.linalg.norm(np.cross(P[:, :, 1] - P[:, :, 0], P[:, :, 2] - P[:, :, 0]), axis=2)
    out = ((long > 1.6 * look.longest) & (long > look.longest + .004 * look.size)).any(2)
    return float(((area * out).sum(1) / np.maximum(area.sum(1), 1e-9)).max())


def heights(look, c):
    """the height of the body's middle in every frame (heavy joints only)"""
    q, a, x, _l = spread(look.rig, c.S, c.R, c.T)
    B = look.base
    j = B.joint
    return ((x[:, j] + qrot(q[:, j], np.broadcast_to(B.cj, (c.n, B.n, 3))))[:, :, 1] * B.mass).sum(1)


def reel(look):
    """the stagger: the look's own faint up to where the body gives way -> (frames of it to show, frame of letting
    go)"""
    c = look.own
    n1 = look.own_end
    y = heights(look, c)
    top = y[:max(2, n1)].max()
    drop = np.nonzero(y[:n1 + 1] < y[0] - .1 * max(look.idle_state.at, 1e-6))[0]
    s1 = int(np.clip(drop[0] - 1 if len(drop) else n1 * .6, 12, 34))
    s1 = min(s1, n1)
    go = int(np.clip(round(s1 / 1.45), 12, 21))
    return s1, go


def closing(look, clip, a, b):
    """the lids fall shut between two frames and stay so"""
    if look.lids is None or not len(look.lids[0]): return clip
    j, S, R, T = look.lids
    w = ease((np.arange(clip.n) - a) / max(1, b - a))
    c = Clip(clip.S.copy(), clip.R.copy(), clip.T.copy(), clip.named.copy(), clip.name)
    was = [A[:, j].copy() for A in (c.S, c.R, c.T)]
    v = w[:, None, None]
    c.S[:, j] = was[0] * (1 - v) + S * v
    c.T[:, j] = was[2] * (1 - v) + T * v
    c.R[:, j] = quat_euler(slerp(euler_quat(was[1]), np.broadcast_to(euler_quat(R), was[1].shape[:2] + (4,)),
                                 np.broadcast_to(w[:, None], was[1].shape[:2])))
    c.named[j] = True
    return c


def settle(look, clip, src, contact, rest, how, loose=True, left=None):
    """on the floor: from the first contact on the lowest drawn point is the floor; what hangs through it lies on
    it"""
    rig = look.rig
    F = clip.n
    low, P, on = look.low.curve(clip, look.own_mot, src=src)
    base = -low[-1] if low[-1] > 0 or how != 'own' else 0.0
    # (light parts give way when they are under the floor)
    B = limp.Bodies(rig, clip, -1, look.shown_at(src[-1]), most=44, least=.0025, rigid=look.rigid)
    ylow = lows(B)
    heavy = main_parts(B)
    floor = ylow[heavy].min() if heavy.any() else ylow.min()
    lowest = ylow.min()
    tol = .025 * look.h
    slack = np.zeros(B.n, bool)
    if left is not None and look.limp_ok:  # (light chains the clip says nothing about hang and lie by themselves)
        for b in range(B.n): slack[b] = left[B.joint[b]] and not heavy[b]
    if loose and lowest < floor - tol and look.limp_ok:
        dy = -min(floor, lowest + .5 * look.h if floor - lowest > .5 * look.h else floor)
    else:
        dy = -lowest
        loose = bool(slack.any()) and look.limp_ok
    # up or down to the floor: falling, never through it
    if how == 'own':
        a, b = contact
        t = np.clip((np.arange(F) - a) / max(1, b - a), 0, 1)
        fall = dy * t * t
    else:
        a, b = contact
        t = np.clip((np.arange(F) - a) / max(1, b - a), 0, 1)
        fall = dy * (t * t if how == 'sleep' and dy < -.15 * look.h else ease(t))
    c = raised(rig, clip, fall)
    if loose:
        fixed = drape(look, c, B, ylow + dy, tol, a, src, slack)
        if fixed is not None: c = fixed
    low, _P, _o = look.low.curve(c, look.own_mot, src=src)
    need = np.maximum(0, -low - .004 * look.h)
    need[:max(0, a - 2)] = 0 if how != 'own' else need[:max(0, a - 2)]
    if need.max() > .003 * look.h:
        w = 2
        m = np.array([need[max(0, i - w):i + w + 1].max() for i in range(F)])
        m = np.maximum(smooth(m, 2), need)
        m[0] = min(m[0], need[0])
        c = raised(rig, c, m)
    low, _P, _o = look.low.curve(c, look.own_mot, src=src)
    if how == 'own' and rest < F - 1:  # (it stays on the floor while it goes on breathing)
        e = np.where(np.arange(F) >= rest, -smooth(low, 3), 0) * ease((np.arange(F) - rest) / 8)
        c = raised(rig, c, e)
    end = -float(look.low.curve(c, look.own_mot, frames=np.array([F - 1]), src=src[-1:])[0][0])
    c = raised(rig, c, end * ease((np.arange(F) - a) / max(1, b - a)))
    if how != 'fall' and dy < -.15 * look.h:  # (what comes down out of the air rebounds once)
        up = min(-.08 * dy, .07 * look.h)
        n = int(np.clip(round(2 * np.sqrt(2 * up / (981 * (look.size / 100) ** .5)) * 30), 5, 12))
        more = max(0, b + n + 3 - F)
        if more:
            k = np.minimum(np.arange(F + more), F - 1)
            c = take(c, k)
            src = np.asarray(src, float)[k]
            F += more
        u = np.clip((np.arange(F) - b) / n, 0, 1)
        c = raised(rig, c, 4 * up * u * (1 - u))
        rest = min(F - 2, max(rest, b + n))
    return Made(c, src, rest, how)


def drape(look, clip, B, ylow, tol, start, src, slack):
    """parts that would hang through the floor go limp from `start` on and lie on it; the rest follows the clip"""
    sink = [b for b in range(B.n) if ylow[b] < -tol and B.par[b] >= 0]
    if not sink and not slack.any(): return None
    free = slack.copy()
    main = main_parts(B)
    for b in sink:
        if main[b]: continue
        i = b
        while B.par[i] >= 0 and not main[B.par[i]]: i = B.par[i]
        free[i] = True
    for b in range(B.n):
        if B.par[b] >= 0 and free[B.par[b]]: free[b] = True
    if not free.any(): return None
    F = clip.n
    g = 981 * (B.size / 100) ** .5
    L = np.linalg.norm(B.ucom - B.piv, axis=1) + .05 * B.size
    soft = np.tile(np.where(slack, .35, 1.6) * B.under * g * L, (F, 1))
    lim = np.full(B.n, 1.5)
    kd = np.full(F, 8.)
    damp = np.tile(np.interp(np.arange(F), [start, F * .6, F * .8, F], [1.5, 5, 25, 60])[:, None], (1, B.n))
    go = max(1, min(start, F - 20))
    X, Q, _hit, bad = B.fall(clip, go, soft, lim, kd, damp, g, mu=.4, bounce=.0, keep=np.nonzero(~free)[0])
    if bad or not np.isfinite(Q).all(): return None
    c = B.pose(clip, X, Q, go)
    w = ease((np.arange(F) - go) / 4.)
    return blend(clip, c, w)


SOFT = ('hair', 'tail', 'feeler', 'ribbon', 'mane', 'whisker', 'beard', 'cloth', 'scarf', 'string', 'skirt')


def strands(look):
    """long thin hanging parts: chains of at least three joints of hair, tails, ribbons, with little of the skin;
    parents first"""
    if hasattr(look, '_strands'): return look._strands
    rig = look.rig
    n = len(rig.names)
    soft = [any(x in m.lower() for x in SOFT) for m in rig.names]
    kids = [[] for _ in range(n)]
    run = [0] * n
    for i in rig.order:
        if rig.parent[i] >= 0: kids[rig.parent[i]].append(i)
    for i in reversed(rig.order):
        if soft[i]: run[i] = 1 + max([run[k] for k in kids[i] if soft[k]] or [0])
    ar = limp.areas(rig)
    top = rig.J[np.arange(len(rig.P)), rig.W.argmax(1)]
    own = np.bincount(top, ar, minlength=n)
    out = set()
    for i in rig.order:
        if not soft[i] or run[i] < 3 or (rig.parent[i] >= 0 and soft[rig.parent[i]]): continue
        t = [i]
        for j in t: t.extend(kids[j])
        if own[t].sum() < .12 * own.sum(): out.update(t)
    look._strands = [i for i in rig.order if i in out]
    look._top = top
    return look._strands


def trail(look, c, mot):
    """hair, ribbons and thin tails that a move on the ground pushes through the floor are laid along it, joint by
    joint -> (clip, the joints turned)"""
    J = strands(look)
    rig = look.rig
    h = look.h
    if J and not hasattr(look, '_clear'):
        # (where they dip in the idle already the moves keep to it)
        look._clear = True
        look._clear = trail(look, look.idle, look.idle_mot) is None
    if not J or not look._clear: return None
    pts = np.nonzero(np.isin(look._top, J) & rig.shown(mot, 0))[0]
    if not len(pts) or (rig.points(c, None, pts)[:, :, 1].min(1) < -.05 * h).sum() < 2: return None
    q, a, x, ql = spread(rig, c.S, c.R, c.T)
    R, named = c.R.copy(), c.named.copy()
    F = c.n
    mine = set(J)
    done = []
    for i in J:
        p = rig.parent[i]
        q[:, i] = qmul(q[:, p], ql[:, i])
        x[:, i] = x[:, p] + qrot(q[:, p], a[:, p] * c.T[:, i])
        m = pts[look._top[pts] == i]
        r = [qrot(np.broadcast_to(q[:, i, None], (F, len(m), 4)),
                  a[:, i, None] * (rig.P[m] @ rig.inv[i, :, :3].T + rig.inv[i, :, 3])[None])] if len(m) else []
        r += [qrot(q[:, i], a[:, i] * c.T[:, k])[:, None] for k in J if rig.parent[k] == i]
        if not r: continue
        r = np.concatenate(r, 1)
        under = x[:, i, 1][:, None] + r[:, :, 1] < 0
        if not under.any(): continue
        d = r.mean(1) * [1, 0, 1]
        L = np.linalg.norm(d, axis=1)
        d = d / np.maximum(L, 1e-9)[:, None]
        rr = (r * d[:, None]).sum(2)
        N = np.maximum(np.hypot(rr, r[:, :, 1]), 1e-9)
        th = np.where(under & (rr > 0), np.arcsin(np.clip(-x[:, i, 1][:, None] / N, -1, 1)) - np.arctan2(r[:, :, 1],
                    rr), 0).max(1)
        th = np.clip(np.where(L > 1e-6, th, 0), 0, 1.2)
        th = smooth(np.array([th[max(0, f - 1):f + 2].max() for f in range(F)]), 2)
        if th.max() < .01: continue
        dq = np.concatenate([np.stack([-d[:, 2], np.zeros(F), d[:, 0]], 1) * np.sin(th / 2)[:, None],
                             np.cos(th / 2)[:, None]], 1)
        q[:, i] = qmul(dq, q[:, i])
        e = quat_euler(qmul(qinv(q[:, p]), q[:, i]))
        on = th > 1e-4
        R[on, i] = e[on]
        named[i, 1] = True
        done.append(i)
    return (Clip(c.S, R, c.T, named, c.name), done) if done else None


def own_clip(look):
    """the look's own faint, brought to the floor"""
    c = look.own
    n1 = look.own_end
    F = min(c.n, LONGEST)
    y = heights(look, c)
    s1, _g = reel(look)
    end = y[n1]
    hit = n1
    for f in range(s1, n1 + 1):
        if y[f] - end < .06 * look.idle_state.at:
            hit = f
            break
    f = np.arange(F, dtype=float)
    if c.n > F or look.restless:  # (cut, or flapping on: it comes to a stop)
        stop = min(n1 + (4 if look.restless else 22), F - HOLD)
        k = np.arange(F, dtype=float)
        f = np.where(k < stop - 8, k, stop - 8 + 8 * (1 - (1 - np.clip((k - stop + 8) / 16, 0, 1)) ** 2))
        F = min(F, stop + 8 + HOLD)
        f = f[:F]
    clip = take(c, f, look.rig.parent)
    clip = closing(look, clip, s1, max(s1 + 6, hit))
    return settle(look, clip, f, (s1, max(s1 + 6, hit)), min(max(n1, hit), F - 1), 'own',
                  left=getattr(c, 'left', None))


def sleep_clip(look, name):
    """the stagger, then the look's lying-down clip played as a fall"""
    rig = look.rig
    sl = look.more[name]
    n2 = loop_start(sl)
    y = heights(look, sl)
    s1, go = reel(look)
    g = 981 * (look.size / 100) ** .5
    a = 0
    while a < n2 - 8 and y[a] > y[0] - .03 * (y[0] - y[n2] + 1e-6): a += 1
    a = max(0, a - 2)
    h = np.minimum.accumulate(y[a:n2 + 1])
    drop = max(h[0] - h[-1], 1e-6)
    Tf = 1.75 * np.sqrt(2 * drop / g) * 30
    s = [float(a)]
    t = 0
    while s[-1] < n2 - .05 and t < 60:
        t += 1
        want = h[0] - drop * min(1, t / Tf) ** 2
        k = int(np.searchsorted(-h, -want))
        goal = a + min(k, n2 - a) if t < Tf else n2
        s.append(min(n2, s[-1] + np.clip(goal - s[-1], .8, PACE)))
    s = smooth(np.array(s + [n2] * 6, float), 2)
    F = go + len(s) + HOLD
    k = np.arange(F)
    first = kept_on(look, take(look.own, np.interp(k, [0, go, go + 12], [0, s1, min(look.own_end, s1 + 12)]),
                               rig.parent))
    second = take(sl, np.interp(k - go, np.arange(len(s)), s), rig.parent)
    w = ease((k - go + 4) / 11.)
    c = blend(first, second, w)
    c = closing(look, c, go - 2, go + 8)
    src = np.interp(k, [0, go, go + len(s)], [0, s1, look.own_end])
    rest = go + int(np.nonzero(s < n2 - .5)[0][-1]) + 2
    return settle(look, c, src, (go, min(rest, F - 2)), rest, 'sleep', left=getattr(sl, 'left', None))


def feet(B):
    """bodies that carry the weight: those with a foot on the floor, and what joins them to the trunk"""
    top = B.wb.argmax(1)
    low = np.full(B.n, 1e9)
    np.minimum.at(low, top[B.ok], B.P[B.ok][:, 1])
    out = np.zeros(B.n, bool)
    n = 0
    for b in range(B.n):
        if low[b] < min(low.min(), 0) + .05 * B.h and B.par[b] >= 0:
            i = b
            n += 1
            while i >= 0 and B.par[i] >= 0:
                out[i] = True
                i = B.par[i]
    return out, n


def fall_clip(look, late=False, fold=True, again=False):
    """the stagger, then the body let go: several ways of falling tried, the one that lies best kept (again: eight more,
    pushed otherwise)"""
    rig = look.rig
    s1, go = reel(look)
    n1 = look.own_end
    if late:
        # (its own clip leans or curls up in the air first)
        s1 = n1
        go = int(np.clip(round(n1 / 1.6), 16, 34))
    F = go + 78
    k = np.arange(F)
    f = np.interp(k, [0, go, go + max(6, (n1 - s1) / 1.7)], [0, s1, n1])
    clip = kept_on(look, take(look.own, f, rig.parent))
    clip = closing(look, clip, go, go + 9)
    if look.folded is not None and fold:  # (wings and legs as the look folds them when it sleeps)
        clip = blend(clip, take(look.folded, np.zeros(F)), ease((k - go) / 14.) * .85)
    low = look.low.curve(clip, look.own_mot, frames=np.arange(go + 2), src=f[:go + 2])[0]
    need = np.maximum(0, -low)
    if need.max() > .003 * look.h:
        need = np.maximum.accumulate(need[::-1])[::-1] if need[-1] >= need.max() * .8 else need
        e = np.zeros(F)
        e[:go + 2] = np.maximum(smooth(need, 2), need) * ease(np.arange(go + 2) / 6.)
        e[go + 2:] = e[go + 1]
        clip = raised(rig, clip, e)
    B = limp.Bodies(rig, clip, go, look.shown_at(f[go]), most=30, hold=look.props, rigid=look.rigid)
    B.loose |= np.isin(B.joint, look.props)
    clip = B.still(clip, go, look.lidj)
    base = clip
    sup, nf = feet(B)
    size = B.size
    g = 981 * (size / 100) ** .5
    tau = np.sqrt(size / g)
    com = (B.com * B.mass[:, None]).sum(0)
    Hc = max(com[1], .05 * size)
    up = nf == 0 or com[1] - B.P[B.ok][:, 1].min() > 0 and B.P[B.ok][:, 1].min() > .06 * look.h
    L = np.linalg.norm(B.ucom - B.piv, axis=1) + .05 * size
    t = np.clip((k - go) / (tau * 30), 0, 12)
    soft = (look.stiff * B.under * g * L) * np.interp(t, [0, 1, 3], [2., 1., .6])[:, None]
    if not up:
        soft[:, sup] = (.45 * look.stiff * g * Hc * np.interp(t, [0, .8, 2.0], [1, .6, .06]))[:, None]
    lim = np.where(sup, .9, .7)
    kd = np.interp(t, [0, 2, 4], [2., 6, 12])
    calm = np.interp(t, [0, 2.2, 3.2, 4.2, 5.4], [.2, .8, 4, 16, 70])
    damp = np.tile(calm[:, None], (1, B.n))
    damp[:, B.loose] = damp[:, B.loose] * 1.5 + np.interp(t, [0, 1.6, 2.4], [0, 1, 5])[:, None]
    ext = np.ptp(B.P[B.ok], 0)
    long_ = nf >= 4 or ext[2] > 1.25 * max(ext[1], 1e-6)
    D = dict(s=(0, 0, 1.), r=(0, 0, -1.), f=(1., 0, 0), b=(-1., 0, 0), d=(.7, 0, .7), e=(.7, 0, -.7),
             c=(-.7, 0, .7), a=(-.7, 0, -.7))
    roomy = max(.8, 1 / max(look.idle_state.G, .5) + .1)
    ways = look.ways or ('srde' if long_ else 'fdebsr')
    P0 = com.copy()
    tries = []
    waiting = [(w, force, 0) for w in ways for force in ((.33, .6) if not up else (.18, .45))]
    round_ = 0
    if again: waiting, round_ = [(w, force, 0) for w in ways[:4] for force in ((.24, .8) if not up else (.12, .7))], 2
    flat = None
    while waiting:
        w, force, bind = waiting.pop(0)
        clip = base
        if bind:  # (towards the straight pose the model was made in)
            if flat is None:
                flat = blend(base, Clip(base.S, np.broadcast_to(rig.br, base.R.shape), base.T, base.named, ''),
                             (ease((k - go) / 10.) * .8)[:, None]
                             * np.array([i in B.at and i != B.trunk for i in range(len(rig.names))])[None])
            clip = flat
        om = np.array(D[w]) * force / tau * np.sqrt(size / Hc) * (1 if not up else min(1, Hc / size))
        push = np.zeros((B.n, 6))
        push[:, 3:] = om
        push[:, :3] = np.cross(om, B.com - (com if up else np.array([com[0], 0, com[2]])))
        X, Q, _hit, bad = B.fall(clip, go, soft, lim, kd, damp, g, push, mu=.7, bounce=.2,
                                 free=np.nonzero(B.loose)[0] if B.loose.any() else None)
        if bad or not np.isfinite(X).all() or not np.isfinite(Q).all(): continue
        p = X[-1][B.cb] + qrot(Q[-1][B.cb], B.cp)
        y = p[:, 1]
        c1 = (X[-1] * B.mass[:, None]).sum(0)
        q = p - c1
        rest = max(float((q @ BALL.T).max(0).min()), 1e-6)
        tr = B.joint.index(B.trunk) if B.trunk in B.joint else 0
        u = qrot(qmul(Q[-1][tr], qinv(Q[0][tr])), np.array([0, 1., 0]))
        tilt = np.degrees(np.arccos(np.clip(u[1], -1, 1)))
        par = np.maximum(B.par, 0)
        _kx, _kq, _rp, qt = s_follow(B, clip)
        e = qmul(qinv(Q[-1][par]), Q[-1])
        ang = 2 * np.arccos(np.clip(np.abs((e * qt[-1]).sum(-1)), 0, 1))
        strain = float((np.maximum(ang - .5, 0) * (B.par >= 0) * np.sqrt(B.under)).sum())
        hd = head(rig)
        hb = [b for b in range(B.n) if hd is not None and B.share[b] > 0 and under_(rig, B.joint[b], hd)]
        Hz = (float((X[-1][hb, 1] * B.mass[hb]).sum() / B.mass[hb].sum()) - y.min()) / max(look.idle_state.top,
                1e-6) if hb else 0
        still = float(np.abs(X[-6] - X[-1]).max()) / size
        Fz = (c1[1] - y.min()) / max(look.idle_state.at, 1e-6)
        G = (c1[1] - y.min()) / rest
        far = float(np.linalg.norm((c1 - P0)[[0, 2]])) / size
        # low and rolled over is good; a strained joint, sliding far, still moving or standing upright is not
        score = (Fz + .5 * max(0, G - 1.1) + (.5 * max(0, Hz - .5) if tilt < 50 else 0) + .22 * strain
                 + .35 * max(0, far - .55) + 3 * still
                 + max(.35 if tilt < 35 and (not look.flies or Fz > .8) else 0,
                       .35 * float(np.clip((Fz - roomy) / .12, 0, 1)) if tilt < 70 else 0)
                 + (.004 * max(0, tilt - 105) if look.flies else 0)
                 + {'s': 0, 'r': .01, 'd': .02 if long_ else 0, 'e': .03 if long_ else .01, 'f': .03, 'b': .05,
                    'c': .06, 'a': .07}[w]
                 + (.04 if force in (.6, .45) else .16 if force >= 1.4 else .08 if force >= .9 else 0))
        tries.append((score + (.05 if bind else 0), w, force, X, Q, tilt, Fz, G, strain, clip, Hz))
        if not waiting and tries and round_ < 2:
            round_ += 1
            b = min(tries, key=lambda x: x[0])
            if round_ == 1:
                bs = finish(look, B, b, f, go, F, size).state
                bG = max(b[7], bs.G)
            if round_ == 1 and (b[5] < 35 and bG > 1.12 or b[5] < 50 and max(b[6], bs.F) > .8 or bG > 1.22
                                or b[5] < 30 and max(b[6], b[10]) > .7):
                # (still upright, or higher than it could lie: pushed harder)
                waiting = [(w, f_, 0) for w in ways[:4] for f_ in ((1.0, 1.5) if not up else (.9, 1.4))]
            elif round_ == 1: round_ = 2
            if round_ == 2 and bG > 1.22:
                waiting = [(w, f_, 1) for w in ways[:4] for f_ in ((.33, .6) if not up else (.18, .45))]
    if not tries: return None
    tries.sort(key=lambda x: x[0])
    best = None
    seen = 0
    for x in tries[:14]:  # (the best few are put on the skin and judged by it)
        if best is not None and best.score < BEHIND and (seen >= 5 or x[0] > best.score + .25): break
        m = finish(look, B, x, f, go, F, size)
        seen += 1
        if best is None or m.score < best.score: best = m
    return best


def best_fall(look):
    """falls with the wings folded and with the wings as they are: the one that lies better"""
    a = fall_clip(look)
    if look.folded is None: return a
    b = fall_clip(look, fold=False)
    return a if b is None or a is not None and a.score <= b.score + .02 else b


def finish(look, B, x, f, go, F, size):
    """a simulated fall put on the skin, stopped when it lies still, set on the floor and judged"""
    score, _way, _force, X, Q, _tilt, Fz, G, _strain, clip, _Hz = x
    c = B.pose(clip, X, Q, go)
    move = np.abs(np.diff(X, axis=0)).max((1, 2)) / size
    busy = np.nonzero(move > .004)[0]
    rest = min(F - 2, (int(busy[-1]) + 2) if len(busy) else go + 20)
    end = min(F, rest + 1 + HOLD)
    f2 = np.minimum(np.arange(end), rest)
    c = take(c, f2)
    src = f[f2]
    m = settle(look, c, src, (go, min(rest, end - 2)), rest, 'fall', loose=False)
    s = m.state_(look)
    m.score = score + (s.F - Fz) + .5 * (max(0, s.G - 1.1) - max(0, G - 1.1)) + (.4 * max(0, s.H - .75)
            if s.tilt < 75 or s.G > 1.15 else 0) + .3 * max(0, s.h / max(look.h, 1e-6) - .75)
    m.go = go
    if look.most is not None:  # (how much of its skin may be drawn out)
        drawn, up = drawn_out(look, m), look.flat and not m.state.down()
        if up or drawn > look.most: m.score += BEHIND + 20 * drawn + .3 * up
    return m


def s_follow(B, clip):
    k = getattr(B, '_f', None)
    if k is None or k[0] is not clip: B._f = (clip, B.follow(clip))
    return B._f[1]


def let_drop(look, m):
    """a thing it held that its own clip leaves hovering beside the fallen body (a flower, a tool) drops to the
    floor"""
    rig = look.rig
    c = m.clip
    n = c.n
    P = rig.points(c, [n - 1])[0]
    ok = look.shown_at(m.src[-1]) & (limp.areas(rig, P) > 0)
    for j in look.props:
        kids = [i for i in range(len(rig.names)) if under_(rig, i, j)]
        mine = (np.isin(rig.J, kids) & (rig.W > .3)).any(1) & ok
        his = P[ok & ~mine]
        if not mine.any() or not len(his) or P[mine][:, 1].min() < .15 * look.h: continue
        a = P[mine][::max(1, int(mine.sum()) // 80)]
        gap = np.sqrt(((a[:, None] - his[::max(1, len(his) // 3000)][None]) ** 2).sum(-1)).min()
        if gap < .15 * look.size: continue
        low = rig.points(c, None, np.nonzero(mine)[0])[:, :, 1].min(1)
        y = heights(look, c)
        go = int(np.nonzero(y < y[0] - .3 * (y[0] - y[-1]))[0][0]) if y[-1] < y[0] else m.rest
        g = 981 * (look.size / 100) ** .5
        t = np.maximum(np.arange(n) - go, 0) / 30.
        want = np.minimum(low, np.maximum(0, low[go] - .5 * g * t * t))
        hit = int(np.nonzero(want <= 0)[0][0]) if (want <= 0).any() else n - 1
        dy = want - low
        q, a_, x, _l = spread(rig, c.S, c.R, c.T)
        p = rig.parent[j]
        S, R, T, named = c.S.copy(), c.R.copy(), c.T.copy(), c.named.copy()
        v = np.zeros((n, 3))
        v[:, 1] = dy
        T[:, j] += qrot(qinv(q[:, p]), v) / np.where(np.abs(a_[:, p]) > 1e-6, a_[:, p], 1)
        for i in kids: S[hit:, i], R[hit:, i] = S[hit, i], R[hit, i]
        for i in kids[1:]: T[hit:, i] = T[hit, i]
        for f in range(hit, n):  # (it lies where it fell)
            w = x[hit, j] + [0, dy[hit], 0]
            T[f, j] = qrot(qinv(q[f, p]), w - x[f, p]) / np.where(np.abs(a_[f, p]) > 1e-6, a_[f, p], 1)
        named[kids] = True
        c = Clip(S, R, T, named, c.name)
        m.clip = c
    return m


def eased_in(look, m):
    """a clip that leaps away from the idle's pose within its first frame takes four for it"""
    P = look.low.points(m.clip, np.array([0, 1]))
    step = float(np.percentile(np.linalg.norm(P[1] - P[0], axis=1), 60)) / max(look.h, 1e-6)
    away = float(np.percentile(np.linalg.norm(P[0] - look.low.points(look.idle, np.array([0]))[0], axis=1),
                               75)) / max(look.h, 1e-6)
    if away > .05:
        # (a hurt clip in its place begins inside the flinch)
        m.clip = blend(take(look.idle, np.zeros(m.clip.n)), m.clip, ease(np.arange(m.clip.n) / 5.))
    elif step > .2:
        m.clip = blend(take(m.clip, np.zeros(m.clip.n)), m.clip, ease(np.arange(m.clip.n) / 4.))
    return m


def build(look):
    m = build_(look)
    if m.how != 'fall' and look.props and look.limp_ok: m = let_drop(look, m)
    return eased_in(look, m)


def build_(look):
    """the faint of a look by the way that suits it"""
    own = State(look.rig, look.own, look.own_end, look.shown_at(look.own_end), look.idle_state)
    want = look.want
    names = []
    for n in look.more:
        if ('sleep' in n or 'rest' in n) and look.more[n].n >= 20:
            e = State(look.rig, look.more[n], loop_start(look.more[n]), look.shown_at(look.own_end),
                      look.idle_state)
            if e.down() and ('rest' not in n or e.tilt >= 60):
                # (a rest is awake: only when it lies on its side)
                names.append((e.F + (.12 if 'rest' in n else 0), n))
    names.sort()
    how = want or ('own' if own.down() and not look.fallback else 'sleep' if names and names[0][0] < own.F - .08
                   else 'fall')
    made = own_clip(look) if how == 'own' else sleep_clip(look, names[0][1]) if how == 'sleep' else best_fall(look)
    if how == 'fall' and made is not None and own.tilt >= 35 and (own.G > 1.3
            or own.b > .1) and (made.state.tilt < 45 or made.state.G > 1.2):
        m2 = fall_clip(look, late=True)
        if m2 is not None and m2.score < made.score - .05: made = m2
    if how == 'fall' and made is not None and made.score >= BEHIND:  # (none lies with its skin whole)
        m2 = fall_clip(look, again=True)
        if m2 is not None and m2.score < made.score: made = m2
    if made is None: made = own_clip(look)
    made.state_(look)
    if (how == 'fall' and not want and not look.fallback and made.state.tilt < 30 and made.state.F > own.F - .08
            and own.G < 1.25):
        made = own_clip(look)  # (it cannot tip over)
        made.state = own
    return made


class Look:
    """what a faint is made from: the rig, already raised, and its clips as arrays, all standing where the game puts
    them"""
    def __init__(s, rig, idle, own, own_mot, more, lids=None, fallback=False, **k):
        s.rig, s.idle, s.own, s.own_mot, s.more, s.lids, s.fallback = rig, idle, own, own_mot, more, lids, fallback
        s.want, s.ways, s.stiff, s.limp_ok, s.folded = (k.get('how'), k.get('ways'), k.get('stiff', 1.0),
                                                        k.get('limp', True), k.get('folded'))
        s.flies, s.flat = bool(k.get('flies')), k.get('flat', True)
        s.most = None  # (the share of its skin that a fall may draw out: set in ground.look_at for looks of ground_drawn.json)
        s.rigid = [i for i, n in enumerate(rig.names) if k.get('rigid') == '*' or n in k.get('rigid', ())]
        s.lidj = {i for i, n in enumerate(rig.names)
                  if any(x in n.lower() for x in ('eye', 'pupil', 'iris', 'lash', 'brow'))}
        s.low = Low(rig)
        s.own_end = loop_start(own)
        ok = s.shown_at(0)
        s.idle_state = State(rig, idle, 0, ok)
        s.base = s.idle_state.B
        s.h = s.idle_state.h
        s.size = s.base.size
        s.debris = debris(rig, idle, own, s.h, s.base.trunk) if not fallback else np.zeros(0, int)
        if len(s.debris): s.low.without(s.debris)
        s.props = (props(rig, idle, own, s.size, s.base.trunk, set(s.debris.tolist())) if not fallback else []) + [i
                for i, n in enumerate(rig.names) if n in k.get('loose', ())]
        tail = s.low.points(own, np.unique(np.linspace(s.own_end, own.n - 1, 8).astype(int)))
        s.sway = float(np.ptp(tail, axis=0).max()) / max(s.h, 1e-6)
        s.restless = s.sway > .22

    def shown_at(s, f):
        return s.rig.shown(s.own_mot, min(int(round(float(f))), int(s.own_mot['frames'])))
