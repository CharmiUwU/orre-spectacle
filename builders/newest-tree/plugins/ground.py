"""Where a look stands, flies and falls.

install() changes the plain model just before it is written (switch2pkx.convert_pair), so boxes and both skins follow:
  1. looks built round their hover point are raised to the height the games give them (ground_heights.json);
  2. the faint ends down on the floor, at rest (ground_faint.py, limp.py, limp.c);
  3. joints a clip leaves out carry on the idle's movement instead of standing in the bind pose.
It is the first plug-in: the later ones wrap convert_pair outside it, so what they add (passes of light, strengths, hidden
parts) is there when the faint is made anew. Everything kept per frame is taken along, and the new faint carries
'_ground': {'how', 'src': the frame of the look's own faint each of its frames shows, 'rest'}.

How far a look is raised: as high as its game lets it fly or swim, where ground_heights.json has nothing else for it: lift
(cm; the game's height would put it through the floor, or higher than .9 of its body, or the game says nothing) or like
([game, model]: the height another game has for it). ground_looks.json: looks whose faint needs a hint: how (own: keep its
own clip, fall: let the body go), limp (false: nothing gives way), rigid (joints that never bend, * = all), loose (joints
that carry something it lets go of), fold (false: wings are not folded as in its sleep), flat (false: too round or too wide
to count as lying, however it falls).
ground_drawn.json: looks that keep the fall chosen here (newest-corrections makes the others again), and the share of the skin
it draws out. How a body rolls hangs on the last digits of the arithmetic: on another processor it may end torn or upright,
and then another fall is taken (ground_faint.finish).
"""
import copy
import functools
import json
import os
from pathlib import Path

import numpy as np

import ground_faint as GF
from ground_rig import Clip, Rig, euler_quat, quat_euler, slerp, tracks
from limp import prepare  # (the looks' builder calls it once, before the first look)
from looks import LOOK

SRC = {}  # (how to read more clips of the model being loaded)
FPS = 30.0
SEE = .005  # (a joint left out is worth filling when the skin moves this share of the body's height)
DIP = .06  # (a move may put this share of the body under the floor)
# (Wiglett, Wugtrio: half of their rock is in the floor, and stays there in the faint)
ROOTED = ('base/960', 'base/961')


# ---- reading more clips

def game_height(fs, folder, model_id, motions):
    """how high its game lets a model fly (cm): a field of its .trpokecfg, one for the air, one for the water"""
    from fb import T
    from stances import one_set
    field = {'20': 12, '10': 10}.get(setof(one_set(motions)['idle'][0][0]))
    data = fs.read(folder + model_id + '.trpokecfg') if field else None
    if not data: return 0.0
    t = T.root(data)
    return round(round(t.sc(field, 'f'), 4) * 100, 2) if t.has(field) else 0.0


def readers():
    """notes, as a model is loaded, how its other clips are read, and how high it flies"""
    import gfpak
    import run_trinity
    import sources
    import sword
    import trinity
    inner, load, sload = trinity.load_motions, trinity.load, sword.load
    def load_motions(read, model_id, table):
        SRC.update(read=lambda n: read('%s_%s.tranm' % (model_id, n)),
                   parse=lambda d: trinity.read_motion(d, unit=trinity.CM), kind='trinity')
        return inner(read, model_id, table)
    def tload(fs, folder, model_id, *a, **k):
        SRC.clear()
        m = load(fs, folder, model_id, *a, **k)
        m['_clips'] = dict(SRC)
        row = table('ground_heights.json').setdefault(LOOK['sub'], {})
        if 'lift' not in row:
            if 'like' in row:
                game, model_id = row['like']
                fs, folder = sources.files(game, model_id), run_trinity.where(game, model_id)[0]
            row['lift'] = game_height(fs, folder, model_id, m['motions'])
        return m
    def swload(pak_path, model_id, *a, **k):
        m = sload(pak_path, model_id, *a, **k)
        base = 'bin/pokemon/%s/anm/%s_' % (model_id, model_id)
        held = []
        def read(n):
            if not held: held.append(gfpak.GFPak(pak_path))
            return held[0].read(base + n + '.gfbanm')
        m['_clips'] = dict(read=read, parse=sword.read_motion, kind='sword')
        return m
    trinity.load_motions, trinity.load, sword.load = load_motions, tload, swload


def clip(model, name):
    """a clip of the model by its name (several joined by +), or None"""
    import trinity
    c = model.get('_clips')
    if not c: return None
    out = []
    for n in name.split('+'):
        try: d = c['read'](n)
        except Exception: d = None
        if not d: return None
        out.append(c['parse'](d))
    return trinity.chain(out)


DOWN = ('520_down01_start+521_down01_loop', '280_sleep01_start+281_sleep01_loop',
        '270_rest01_start+271_rest01_loop', '510_stun01_start+511_stun01_loop')


def more_clips(model):
    """every clip that may lie down: {name: motion}"""
    kind = (model.get('_clips') or {}).get('kind')
    names = []
    if kind == 'trinity':
        names = ['+'.join(p + x for x in n.split('+')) for p in ('00', '20', '10', '30') for n in DOWN]
    elif kind == 'sword':
        names = ['ba41_down01', 'kw21_sleepA01', 'kw21_sleepB01', 'kw20_drowseA01', 'kw20_drowseB01',
                 'kw20_drowseC01']
    out = {}
    for n in names:
        m = clip(model, n)
        if m: out[n] = m
    return out


# ---- joints a clip leaves out

def lid(name):
    n = name.lower()
    return any(x in n for x in ('eye', 'pupil', 'iris', 'lash', 'brow'))


def gaps(rig, idle, c):
    """(joints x scale, turn, place) that the idle holds or moves away from the bind pose and the clip does not
    name"""
    away = np.stack([np.abs(A - b).max((0, 2)) > 1e-3
                     for A, b in zip((idle.S, idle.R, idle.T), (rig.bs, rig.br, rig.bt))],
                    1) & idle.named & ~c.named
    away[rig.top] = False
    away[0] = False
    return away


def left_out(rig, idle, c):
    """joints the idle turns and the clip says nothing about (lids and the heads of the skeleton not counted)"""
    a = idle.named[:, 1] & ~c.named[:, 1] & (np.abs(idle.R - rig.br).max((0, 2)) > 1e-3)
    a[rig.top] = False
    a[0] = False
    return a & ~np.array([lid(x) for x in rig.names])


def filled(rig, idle, c, h, low):
    """the clip with its gaps filled by the idle's own movement, stretched to end where the idle begins; None when
    nobody would see it"""
    m = gaps(rig, idle, c)
    if not m.any(): return None
    n = max(1, idle.n - 1)
    L = max(1, c.n - 1)
    f = (np.arange(c.n) * (max(1, round(L / n)) * n / L)) % n
    a = f.astype(int)
    b = np.minimum(a + 1, idle.n - 1)
    t = (f - a)[:, None, None]
    S, R, T = c.S.copy(), c.R.copy(), c.T.copy()
    named = c.named | m
    eyes = np.array([lid(x) for x in rig.names])
    for g, (A, I) in enumerate(((S, idle.S), (R, idle.R), (T, idle.T))):
        # (lids stay as the idle opens them: no blink in a blow)
        for sel, still in ((m[:, g] & ~eyes, False), (m[:, g] & eyes, True)):
            j = np.nonzero(sel)[0]
            if not len(j): continue
            if still:
                A[:, j] = I[0][j]
                continue
            p, q = I[a][:, j], I[b][:, j]
            if g == 1:
                A[:, j] = quat_euler(slerp(euler_quat(p), euler_quat(q), np.broadcast_to(t[:, :, 0], p.shape[:2])))
            else: A[:, j] = p * (1 - t) + q * t
    d = Clip(S, R, T, named, c.name)
    k = np.unique(np.linspace(0, c.n - 1, 5).astype(int))
    e = float(np.linalg.norm(rig.points(d, k, low.pick) - rig.points(c, k, low.pick), axis=2).max()) / max(h, 1e-6)
    return d if e >= SEE else None


# ---- one look

_T = {}


def table(name):
    """a table beside this file; it is kept, so a later plug-in can add rows to it"""
    if name not in _T: _T[name] = json.loads(Path(__file__).with_name(name).read_text())
    return _T[name]


def setof(name): return name[:2] if name[:2].isdigit() else 'sw'


def higher(rig, L):
    """the rig with everything on its root raised by L"""
    r = copy.copy(rig)
    r.bt = rig.bt.copy()
    r.bt[rig.top, 1] += L
    r.P = rig.P + np.array([0, L, 0])
    r.inv = rig.inv.copy()
    k = [i for i in range(len(rig.names)) if i != 0 and rig.parent[i] >= 0]
    r.inv[k, :, 3] -= rig.inv[k][:, :, 1] * L
    return r


def lids_of(rig, done, raw):
    """the joints that shut the eyes in the look's own faint, which the converter puts in, and how they stand when
    shut"""
    if raw is None or raw.n != done.n: return None
    j = [i for i in range(len(rig.names)) if lid(rig.names[i])
         and max(np.abs(A[-1, i] - B[-1, i]).max() for A, B in zip((done.S, done.R, done.T), (raw.S, raw.R, raw.T)))
         > 1e-4]
    return (np.array(j, int), done.S[-1, j], done.R[-1, j], done.T[-1, j]) if j else None


def look_at(rig, motions, more, key, report=None):
    """(Look for ground_faint, how high it is raised, {(kind, index): clip with its gaps filled})"""
    H = table('ground_heights.json').get(key) or {}
    L = float(H.get('lift') or 0)
    O = {k: v for k, v in (table('ground_looks.json').get(key) or {}).items() if k != 'why'}
    rig2 = higher(rig, L) if L else rig
    iname, imot = motions['idle'][0]
    air = setof(iname)
    nm = (motions.get('faint') or [(None, None)])[0]
    fb = str((report or {}).get('faint', '')).startswith(('fallback', 'missing')) or nm[1] is None
    if nm[1] is None: nm = (motions.get('damage') or motions['idle'])[0]
    def arr(name, mot):
        c = rig.arrays(mot, name=name)
        # (clips of the idle's set are raised with it; another set stands on the floor)
        if setof(name) == air: c.T[:, rig.top, 1] += L
        return c
    idle = arr(iname, imot)
    low = GF.Low(rig2)
    on = low.shown(imot, np.arange(1))[0]
    p = low.points(idle, [0])[0][on]
    h = float(np.ptp(p[:, 1]))
    fills = {}
    for kind, lst in motions.items():
        if kind == 'idle': continue
        for i, (n, m) in enumerate(lst):
            f = filled(rig2, idle, arr(n, m), h, low)
            if f: fills[kind, i] = f
    own = fills[('faint', 0)] if ('faint', 0) in fills else arr(*nm)
    own.left = left_out(rig2, idle, arr(*nm))
    M = {}
    for n, m in more.items():
        c = arr(n, m)
        f = filled(rig2, idle, c, h, low)
        M[n] = f if f else c
        M[n].left = left_out(rig2, idle, c)
    raw = arr(nm[0], more[nm[0]]) if nm[0] in more else None
    lids = lids_of(rig, arr(*nm), raw)
    folded = None
    if air == '20' and any('wing' in n.lower() for n in rig.names) and O.get('fold', True):
        z = next((M[n] for n in M if n.startswith('00280')), None)
        if z is not None: folded = z
    if folded is not None: folded = GF.take(folded, [folded.n - 1])
    lk = GF.Look(rig2, idle, own, nm[1], M, lids, fallback=fb, folded=folded, flies=air == '20', **O)
    lk.idle_mot = imot
    lk.clips = functools.cache(functools.partial(clips, lk, rig, motions, L))
    drawn = table('ground_drawn.json').get(key)
    lk.most = None if drawn is None else max(GF.DRAWN, 1.25 * drawn)  # (a quarter more than here is no fault)
    return lk, L, fills


def clips(look, rig, motions, lift):
    """every clip of a look, as the joints have it"""
    air = setof(motions['idle'][0][0])
    seen = {motions['idle'][0][0], (motions.get('faint') or motions.get('damage') or motions['idle'])[0][0]}
    out = [look.idle, look.own]
    for moves in motions.values():
        for name, mot in moves:
            if name in seen: continue
            seen.add(name)
            c = rig.arrays(mot, name=name)
            if setof(name) == air: c.T[:, rig.top, 1] += lift
            out.append(c)
    return out + [look.more[n] for n in look.more if n not in seen] + ([look.folded] if look.folded is not None else [])


# ---- writing it back

def continuous(R):
    """Euler angles (F, J, 3) without jumps from frame to frame: of the two triples for a turn, and their whole turns,
    the nearest"""
    R = R.copy()
    two = 2 * np.pi
    for f in range(1, len(R)):
        p = R[f - 1]
        a = R[f]
        b = np.stack([a[:, 0] + np.pi, np.pi - a[:, 1], a[:, 2] + np.pi], 1)
        a = a - two * np.round((a - p) / two)
        b = b - two * np.round((b - p) / two)
        R[f] = np.where((np.abs(b - p).sum(1) < np.abs(a - p).sum(1) - 1e-9)[:, None], b, a)
    return R


def retime(mot, src):
    """what a motion keeps per frame beside its joints (hidden parts, light strengths, sliding pictures, faces), taken
    at the frames `src`"""
    n = int(mot['frames']) + 1
    src = np.clip(np.asarray(src, float), 0, n - 1)
    near = np.round(src).astype(int)
    out = {}
    def step(v):
        v = np.asarray(v)
        return v[np.minimum(near, len(v) - 1)]
    def glide(v):
        v = np.asarray(v, float)
        s = np.minimum(src, len(v) - 1)
        a = np.floor(s).astype(int)
        b = np.minimum(a + 1, len(v) - 1)
        t = (s - a).reshape((-1,) + (1,) * (v.ndim - 1))
        jump = np.abs(v[b] - v[a]) > .06
        return np.where(jump, v[np.minimum(near, len(v) - 1)], v[a] * (1 - t) + v[b] * t)
    if mot.get('visibility'):
        out['visibility'] = {k: [bool(x) for x in step(v)] for k, v in mot['visibility'].items()}
    if mot.get('glow'):
        out['glow'] = {k: np.interp(src, np.arange(len(v)), v) for k, v in mot['glow'].items()}
    if mot.get('slide'):
        out['slide'] = {k: (glide(u), glide(v)) for k, (u, v) in mot['slide'].items()}
    if mot.get('_face'):
        out['_face'] = {k: ((step(u), step(v), c) if c else (glide(u), glide(v), c))
                        for k, (u, v, c) in mot['_face'].items()}
    if mot.get('_eye'):
        def held(keys):
            q = []
            keys = sorted(keys)
            for i, f in enumerate(src):
                v = keys[0][1]
                for kf, kv in keys:
                    if kf <= f + 1e-6: v = kv
                if not q or q[-1][1] != v: q.append((float(i), v))
            return q
        out['_eye'] = {k: {c: held(t) for c, t in tr.items()} for k, tr in mot['_eye'].items()}
    return out


def lifted_tracks(mot, names, L, bind, raise_=None):
    """a motion with its root joints' heights raised: every key by L, and by raise_ (a value a frame) where given"""
    new = dict(mot, bones=dict(mot['bones']))
    n = int(mot['frames']) + 1
    for nm in names:
        b = mot['bones'].get(nm)
        t = list(b['tracks']) if b else [[] for _ in range(9)]
        if raise_ is None:
            if not t[7]: continue  # (not named: it follows the raised bind pose)
            t[7] = [(k[0], k[1] + L) + tuple(k[2:]) for k in t[7]]
        else:
            f = np.arange(n, dtype=float)
            v = np.interp(f, [k[0] for k in t[7]], [k[1] for k in t[7]]) if t[7] else np.full(n, bind[nm])
            t[7] = [(int(i), float(x), 0.0) for i, x in enumerate(v + L + raise_)]
        new['bones'][nm] = dict(b or {'is_axis_angle': False}, tracks=t)
    return new


def raises(low, c, mot, h, floor, start=False):
    """how much a move has to come up, frame by frame, so that no more than DIP of the body goes under the floor; 0 at
    both ends (start: it may begin raised, as the hurt does, which starts inside the flinch), sooner there when it
    dives at once"""
    y, _p, _o = low.curve(c, mot)
    need = np.maximum(0, -y - max(DIP * h, -floor + .02 * h))
    n = c.n
    if need.max() < .015 * h: return None
    w = 5
    m = np.array([need[max(0, i - w):i + w + 1].max() for i in range(n)])
    m = np.maximum(GF.smooth(m, w), need)
    i = np.arange(n)
    at = np.nonzero(need > .25 * need.max())[0]
    a, b = np.clip([at[0], n - 1 - at[-1]], 2, 7)
    return m * (1 if start else GF.ease(i / a)) * GF.ease((n - 1 - i) / b)


def changed(model, key):
    """a new plain model (the given one is left as it is): raised, filled, with its new faint -> (model, timing or
    None)"""
    from stances import one_set
    rig = Rig(model)
    motions = one_set(model['motions'])
    more = more_clips(model)
    names = rig.names
    lk, L, fills = look_at(rig, motions, more, key, model.get('motion_report'))
    new = {}
    air = setof(motions['idle'][0][0])
    top = [names[i] for i in rig.top]
    bind = {names[i]: rig.bt[i, 1] for i in rig.top}
    flat = np.abs(rig.br[0]).max() < 1e-6 and np.abs(rig.bs[0] - 1).max() < 1e-6
    if L and not flat:
        raise ValueError('the root is turned or scaled: %s %s' % (rig.br[0], rig.bs[0]))
    low = lk.low
    h = lk.h
    idle_low = float(low.curve(lk.idle, lk.idle_mot)[0].min())
    # every motion: raised, its gaps filled, and brought up where it still goes through the floor
    for kind, lst in motions.items():
        for i, (n, m) in enumerate(lst):
            if kind == 'faint' and i == 0: continue
            LL = L if setof(n) == air else 0.0
            f = fills.get((kind, i))
            out = m
            up = None
            if kind not in ('idle', 'faint') and air in ('20', '10'):
                c = f if f else rig.arrays(m, name=n)
                if not f: c.T[:, rig.top, 1] += LL
                up = raises(low, c, m, h, min(0, idle_low), kind == 'damage')
            if LL or up is not None: out = lifted_tracks(out, top, LL, bind, up)
            elif L and LL == 0:
                out = lifted_tracks(out, top, 0.0, bind, np.zeros(int(m['frames']) + 1))
            if f: out = with_gaps(out, rig, lk.idle, m, f)
            if kind not in ('idle', 'faint') and air not in ('20', '10'):
                c = f if f else rig.arrays(m, name=n)
                if not f: c.T[:, rig.top, 1] += LL
                t = GF.trail(lk, c, m)  # (standing on the floor it cannot be raised: what hangs is laid along it)
                if t: out = turned(out, rig, *t)
            if out is not m: new[id(m)] = out
    # the faint
    timing = None
    made = GF.build(lk)
    made = rooted(lk, made) if key in ROOTED else made
    if motions.get('faint'):
        n, m = motions['faint'][0]
        f = fills.get(('faint', 0))
        if made.how == 'own' and same(made, lk):
            # (its own clip already lies on the floor: only what the lift and the gaps ask for)
            out = lifted_tracks(m, top, L if setof(n) == air else 0.0, bind) if L else m
            if f: out = with_gaps(out, rig, lk.idle, m, f)
            if out is not m: new[id(m)] = out
        else:
            c = made.clip
            c.R = continuous(c.R)
            r2 = lk.rig
            out = tracks(r2, c)
            out.update(retime(m, made.src))
            out['_ground'] = dict(how=made.how, src=[round(float(x), 3) for x in made.src], rest=made.rest, clip=n)
            for k in ('constants', 'uv'):
                if m.get(k): out[k] = m[k]
            new[id(m)] = out
            lie = made.rest / FPS + .1
            timing = (lie + 76 / 60., lie + 99 / 60.)
    if not new and not L: return model, None
    out = dict(model, motions={k: [(n, new.get(id(m), m)) for n, m in v] for k, v in model['motions'].items()})
    if L:
        up = {i for i, b in enumerate(model['skeleton']) if i and (b['parent'] == names[0] or not b['parent'])}
        out['skeleton'] = [dict(b, translation=[b['translation'][0], b['translation'][1] + L, b['translation'][2]])
                           if i in up else b for i, b in enumerate(model['skeleton'])]
        out['meshes'] = [dict(m, positions=[(p[0], p[1] + L) + tuple(p[2:]) for p in m['positions']])
                         for m in model['meshes']]
    return out, timing


def rooted(lk, made):
    """a faint made from the look's own clip, at the height that clip has instead of up on the floor"""
    c = made.clip
    T = c.T.copy()
    T[:, lk.rig.top] = GF.take(lk.own, made.src, lk.rig.parent).T[:, lk.rig.top]
    made.clip = type(c)(c.S, c.R, T, c.named, c.name)
    made.state_(lk)
    return made


def same(made, lk):
    """the look's own faint came out as it was"""
    c, o = made.clip, lk.own
    if c.n != o.n or np.abs(made.src - np.arange(c.n)).max() > 1e-6: return False
    return np.abs(c.T - o.T).max() < .004 * lk.h and np.abs(c.S - o.S).max() < 1e-6 and np.abs(c.R
            - o.R).max() < 1e-6


def with_gaps(mot, rig, idle, old, c):
    """the motion with tracks for the joints its clip leaves out (c: the clip with them filled)"""
    m = gaps(rig, idle, rig.arrays(old))
    new = dict(mot, bones=dict(mot['bones']))
    for i in np.nonzero(m.any(1))[0]:
        nm = rig.names[i]
        if rig.at[nm] != i: continue
        b = new['bones'].get(nm)
        t = list(b['tracks']) if b else [[] for _ in range(9)]
        for g, A in enumerate((c.S, continuous(c.R[:, [i]])[:, 0] if m[i, 1] else c.R, c.T)):
            if not m[i, g]: continue
            v = A if g == 1 else A[:, i]
            for x in range(3): t[g * 3 + x] = [(f, float(q), 0.0) for f, q in enumerate(v[:, x])]
        new['bones'][nm] = dict(b or {'is_axis_angle': False}, tracks=t)
    return new


def turned(mot, rig, c, joints):
    """the motion with the turns of some joints as the clip c has them"""
    new = dict(mot, bones=dict(mot['bones']))
    for i in joints:
        nm = rig.names[i]
        if rig.at[nm] != i: continue
        b = new['bones'].get(nm)
        t = list(b['tracks']) if b else [[] for _ in range(9)]
        v = continuous(c.R[:, [i]])[:, 0]
        for x in range(3): t[3 + x] = [(f, float(q), 0.0) for f, q in enumerate(v[:, x])]
        new['bones'][nm] = dict(b or {}, is_axis_angle=False, tracks=t)
    return new


def install():
    import switch2pkx as S
    readers()
    C = S.C
    pair = S.convert_pair
    def convert_pair(model, shiny_textures, name, out_dir, *a, **k):
        model, timing = changed(model, '/'.join(os.path.normpath(out_dir).split(os.sep)[-2:]))
        keep = C.FAINT_HIT, C.FAINT_END  # (the vanishing begins when it lies still)
        if timing: C.FAINT_HIT, C.FAINT_END = max(keep[0], timing[0]), max(keep[1], timing[1])
        try: return pair(model, shiny_textures, name, out_dir, *a, **k)
        finally: C.FAINT_HIT, C.FAINT_END = keep
    S.convert_pair = convert_pair
