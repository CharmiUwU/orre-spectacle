"""What Sword and Shield's own materials say and the shared converter leaves out.

install() touches only Sword looks, and of those only the pictures whose materials ask for it (why).
  place   a picture lies at scale x (uv - shift) + base (without the base mouths are missing or misplaced);
  sheets  every material whose picture the clips move in steps (eyes, mouths, cheeks, lights) gets its cells in all
          motions, across (the second column: the fierce looks) as well as down, resting where the idle holds it. A blink
          uses the cells the game's own table of faces (eye01, one every 10 frames) shows as half shut and shut;
  layers  the second picture lies as the material says: SwitchPriority 0 over the colour by its own alpha, 1 under the
          colour by the colour's alpha, times Layer1OverLerpValue, mixed in linear light;
  light   EmissionMaskTex x EmissionMaskVal: that much of the colour shines on top of its shade;
  shade   sheets are shaded like the skin round them (left bare, they stood out as light squares);
  passes  what a motion turns on, off or changes (lights, second pictures, colours): the changed picture laid over the same
          triangles at the motion's strength, through the material's alpha track (as glow does for the newer games);
  slides  where a second picture covers a part wholly and the clips slide it (Orbeetle's light bands), the picture slides.
A picture is only split where two materials that share it really look different on the same texels.
"""
import copy
import math
import struct

import numpy as np

GLOW = .6  # (bake3's share of a light laid on its own colour)
LAMP = .8, .26  # (a part that shines by itself: its brightness turned from the key light, and what facing it adds)
LONG = 75  # (frames an idle needs for a blink of its own; the game plays its blink part by itself too)
ROOM = .4  # (the game's own light on a part, for the dark rim of one that shines by itself)
SEEN = .04  # (a change of a texel nobody sees)
MOST = 3  # (passes a material)
LIFT = .0008  # (a pass lies this share of the body's size in front)
HALF_AT, SHUT_AT = 15, 25  # (eye01's frames of the half shut and the shut cell)
# (Stakataka's third row is its red glowing eye, the second the dark one)
BLINK = {('pm0884_00', 'Eye'): ((0.0, 0.0), (0.0, .25))}
# (Dhelmise: the glass over the compass, which hides its red slit; and shells that show nothing but a sphere map,
#  drawn here with an empty picture: Morelull, Xurkitree, Galarian Rapidash)
OUT = {('pm0857_00', 'BodyAEnvVco'), ('pm0803_00', 'BodyCIncNon'), ('pm0878_00', 'GlowInc00Non'),
       ('pm0878_00', 'GlowInc01Non'), ('pm0078_00_31', 'BodyCIncNon')}
# (drawn solid in their own colours, as the icons do: Celebi's and Nincada's wings, Pheromosa's veil, Galarian
#  Corsola's and Cursola's ghost branches; None: all of the look's see-through parts)
SOLID = {'pm0251_00': ('BodyRediba_WingVco00', 'BodyRediba_WingVco01'),
         'pm0290_00': ('BodyRediba00', 'BodyRediba01'), 'pm0879_00': ('Body01', 'Body02'), 'pm0222_00_31': None,
         'pm0947_00_31': None}
# (thin wings let the light through, yet turned from it they came out dark grey: these shine by themselves, from the
#  material's own shade, ConstantColorSd0, to its full colour; False: without that shade's hue, cream on Celebi)
THIN = {'pm0251_00': False, 'pm0290_00': True}
TINT = {'pm0947_00_31'}  # (Cursola's branches are white in a lilac shade, ConstantColorSd0: the icon's lilac)
# (Ninjask's wings, thin plates: light passes through them, so neither side is ever dark: drawn in their own colour,
#  without the light)
SAIL = {('pm0291_00', 'BodyBKurumiru')}
KINDS = ('idle', 'physical', 'special', 'damage', 'faint', 'roar')
LUT = np.array([(v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4) for v in (i / 255 for i in range(256))],
               np.float32)
PLAN, CUR = {}, {}  # (what was decided on the normal look, for its shiny; what is asked while a look is written)


# ---- the files ----

def tracks(d):
    """a gfbanm's material numbers and colours: ({(material, name): [(frame at 30 a second, value)]}, frames)"""
    from fb import T
    r = T.root(d)
    info = r.table(0)
    step = (info.sc(2, 'I') or 30) / 30.0
    n = max(1, int(((info.sc(1, 'I') or 1) - 1) / step) + 1)
    out = {}
    if not r.has(2): return out, n
    for m in r.table(2).vtables(0):
        for fld in (2, 3):
            if not m.has(fld): continue
            k, fmt = (1, '<%df') if fld == 2 else (3, None)
            for v in m.vtables(fld):
                if not v.has(2): continue
                typ, t = v.sc(1, 'B'), v.table(2)
                vec = lambda p, c: list(struct.unpack_from('<%df' % c, d,
                                                           p)) if k == 1 else [struct.unpack_from('<3f', d,
                            p + 12 * i) for i in range(c)]
                try:
                    if typ == 1:
                        if k == 1: keys = [(0, t.sc(0, 'f', 0.0))]
                        else:
                            o = t.struct_at(0)
                            keys = [(0, struct.unpack_from('<3f', d, o))] if o else []
                    elif typ == 2:
                        c, p = t.vec(0)
                        keys = list(enumerate(vec(p, c)))
                    else:
                        c, p = t.vec(0)
                        c2, p2 = t.vec(1)
                        keys = list(zip(struct.unpack_from('<%dH' % c, d, p) if typ == 3 else tuple(d[p:p + c]),
                                        vec(p2, c2)))
                except Exception: continue
                if keys: out[(m.str(0), v.str(0))] = [(f / step, x) for f, x in keys]
    return out, n


def stepped(keys, f):
    v = keys[0][1]
    for a, b in keys:
        if a <= f + 1e-6: v = b
    return v


def ramp(keys, n):
    x = np.arange(n, dtype=float)
    f = [k[0] for k in keys]
    a = np.array([k[1] for k in keys], float)
    return np.interp(x, f, a) if a.ndim == 1 else np.stack([np.interp(x, f, a[:, q]) for q in range(a.shape[1])], 1)


# ---- a look's materials ----

class Info:
    """what a look's materials say at rest (the battle idle's values over the file's) and what its clips do to them"""
    def __init__(s, model, pak, mid):
        import gfpak
        s.mid = mid
        s.mats = {n: dict(m, values=dict(m['values'])) for n, m in model['materials'].items()}
        s.idle = (model['motions'].get('idle') or [('ba10_waitA01', None)])[0][0]
        s.used = []
        s.full = {}
        for n, m in s.mats.items():
            t = model['texture_data'].get(m['maps'].get('LyCol0Tex'))
            s.full[n] = bool(t) and min(bytes(t['rgba'])[3::4]) >= 250
        for kind in KINDS:
            for name, _m in model['motions'].get(kind, [])[:4]:
                if name not in s.used: s.used.append(name)
        p = gfpak.GFPak(pak)
        s.clips = {}
        for n in s.used + ['eye01']:
            d = p.read('bin/pokemon/%s/anm/%s_%s.gfbanm' % (mid, mid, n))
            if d: s.clips[n] = tracks(d)
        s._look, s._sheet = {}, {}

    def keys(s, clip, n, p): return (s.clips.get(clip) or ({}, 1))[0].get((n, p))

    def rest(s, n, p, d=0.0):
        k = s.keys(s.idle, n, p)
        if k: return k[0][1]
        v = s.mats[n]['values'].get(p)
        if v is None: v = s.mats[n]['colours'].get(p)
        return d if v is None else v

    def look(s, n):
        """a material's pictures, their places and its state: (layer, light, added colour x3, set colour)"""
        if n in s._look: return s._look[n]
        m = s.mats[n]
        g = lambda p, d=0.0: s.rest(n, p, d)
        sw = lambda p: m['switches'].get(p) or 0
        pl = lambda a: (g(a + 'UVScaleU', 1.0) or 1.0, g(a + 'UVScaleV', 1.0) or 1.0, g(a + 'UVTranslateU'),
                        g(a + 'UVTranslateV'), g(a + 'BaseU'), g(a + 'BaseV'))
        o = dict(name=n, col=m['maps'].get('Col0Tex'), wc=tuple(m['wraps'].get('Col0Tex') or (0, 0)), C=pl('Color'),
                 prio=int(sw('SwitchPriority')), lay=m['maps'].get('LyCol0Tex') if sw('Layer1Enable')
                 and 'dummy' not in (m['maps'].get('LyCol0Tex') or 'dummy') else None,
                 wl=tuple(m['wraps'].get('LyCol0Tex') or (0, 0)), L=pl('Layer1'),
                 emi=m['maps'].get('EmissionMaskTex') if sw('EmissionMaskUse')
                 and 'dummy' not in (m['maps'].get('EmissionMaskTex') or 'dummy') else None,
                 we=tuple(m['wraps'].get('EmissionMaskTex') or (0, 0)), euv=sw('SwitchEmissionMaskTexUV'),
                 const=tuple(g('ConstantColor', (1, 1, 1))[:3]), shader=m['shader'])
        o['rest'] = np.array(s.state(o, lambda p, d: g(p, d)), float)
        s._look[n] = o
        return o

    def state(s, o, g):
        """(layer, light, added colour x3, set colour), what the material cannot show left at 0"""
        L = float(g('Layer1OverLerpValue', 0.0)) if o['lay'] else 0.0
        E = float(g('EmissionMaskVal', 0.0)) if o['emi'] else 0.0
        a = float(g('L1AddColor0Val', 0.0)) if o['lay'] else 0.0
        c = g('L1AddColor0', (0, 0, 0)) if a else (0, 0, 0)
        k = float(g('ConstantColorVal', 1.0)) if min(o['const']) < .995 else 0.0
        return (L, E, float(c[0]) * a, float(c[1]) * a, float(c[2]) * a, k)

    def curve(s, n, clip, frames):
        """the state in every frame of a clip"""
        o = s.look(n)
        out = np.zeros((frames, 6))
        one = {}
        def g(p):
            if p not in one:
                k = s.keys(clip, n, p)
                one[p] = ramp([(f, v[:3] if isinstance(v, (tuple, list)) else v) for f, v in k],
                              frames) if k else None
            return one[p]
        vals = {p: g(p) for p in ('Layer1OverLerpValue', 'EmissionMaskVal', 'L1AddColor0Val', 'L1AddColor0',
                                  'ConstantColorVal')}
        for f in range(frames):
            out[f] = s.state(o, lambda p, d: (vals[p][f] if vals.get(p) is not None else s.rest(n, p, d)))
        return out

    def shows(s, o, st):
        """whether the second picture is seen in a state"""
        return bool(o['lay']) and (o['prio'] == 1 or st[0] > .01)

    def slides(s, n, st):
        """whether a state shows nothing but the second picture and a clip slides that smoothly: the finished picture
        can then slide itself"""
        o = s.look(n)
        if not (o['lay'] and o['prio'] == 0 and st[0] > .99 and s.full.get(n)): return False
        return any(k and max(abs(v - o['L'][2 + q]) for _f, v in k) > .1
                   and max(abs(v * 4 - round(v * 4)) for _f, v in k) > .02 for c in s.used
                   for q, k in enumerate((s.keys(c, n, 'Layer1UVTranslateU'), s.keys(c, n, 'Layer1UVTranslateV'))))

    def sheet(s, n):
        """how the clips move a material's picture in steps: {'lead': c or l (which picture), 'par', 'scale', 'rest'},
        or None; free: it slides"""
        if n in s._sheet: return s._sheet[n]
        o = s.look(n)
        s._sheet[n] = None
        got = {}
        for lead, a, P in (('c', 'Color', o['C']), ('l', 'Layer1', o['L'])):
            if lead == 'l' and not o['lay']: continue
            far, steps = 0.0, True
            for c in s.clips:
                for q, ax in enumerate('UV'):
                    for _f, v in s.keys(c, n, a + 'UVTranslate' + ax) or ():
                        far = max(far, abs(v - P[2 + q]))
                        steps = steps and abs(v * 4 - round(v * 4)) < .02
            if far > .1 and steps:
                got[lead] = dict(lead=lead, par=a + 'UVTranslate', scale=P[:2], rest=P[2:4])
        if 'c' in got:
            # (the second picture steps along, also one that only a motion shows)
            r = got['c']
            r['both'] = 'l' in got
        elif 'l' in got and s.shows(o, o['rest']):
            r = got['l']
            r['both'] = False
        else:
            r = dict(lead='l', par='Layer1UVTranslate', scale=o['L'][:2], rest=o['L'][2:4], both=False,
                     free=True) if s.slides(n, o['rest']) else None
        s._sheet[n] = r
        return r

    def steps(s, n):
        """a sheet the clips move in steps, not one that slides"""
        r = s.sheet(n)
        return bool(r) and not r.get('free')

    def shift(s, n, clip, f=None):
        """a sheet's keys in a clip as the pack takes them (taken from the coordinates): ([(frame, u)], [(frame, v)]),
        or its place at a frame"""
        r = s.sheet(n) or dict(par='Layer1UVTranslate', scale=s.look(n)['L'][:2], rest=s.look(n)['L'][2:4])
        out = []
        for q, ax in enumerate('UV'):
            k = s.keys(clip, n, r['par'] + ax) or [(0.0, r['rest'][q])]
            k = [(a, float(r['scale'][q] * (v - r['rest'][q]))) for a, v in k]
            out.append(k if f is None else stepped(k, f))
        return tuple(out)

    def blink(s, n):
        """a sheet's half shut and shut cells, None for one that never shuts (a mouth, a cheek)"""
        if not s.steps(n) or 'eye01' not in s.clips: return None
        r = BLINK.get((s.mid, n))
        if r: return tuple(tuple(x) for x in r)
        h, c = s.shift(n, 'eye01', HALF_AT), s.shift(n, 'eye01', SHUT_AT)
        return None if max(map(abs, h + c)) < .1 else (h, c)

    def cells(s, n):
        """every place a sheet takes, its rest first"""
        out = [(0.0, 0.0)]
        if not s.steps(n): return out
        def add(u, v):
            t = (round(u, 3), round(v, 3))
            if t not in out: out.append(t)
        for c in s.used:
            if c not in s.clips: continue
            U, V = s.shift(n, c)
            for f in sorted({a for a, _x in U + V}): add(stepped(U, f), stepped(V, f))
        for t in s.blink(n) or (): add(*t)
        return out

    def changes(s, n):
        """the states the clips take a material to beside its rest: ([state], {clip: strengths, frames x states})"""
        o = s.look(n)
        st = {}
        if not (o['lay'] or o['emi'] or min(o['const']) < .995): return [], {}
        for c in s.used:
            if c in s.clips: st[c] = s.curve(n, c, s.clips[c][1])
        r = o['rest']
        every = np.concatenate(list(st.values())) if st else np.zeros((0, 6))
        ext = []
        left = every[np.abs(every - r).max(1) > .06] if len(every) else every
        while len(left) and len(ext) < MOST:
            far = left[np.abs(left - r).sum(1).argmax()]
            ext.append(far)
            d = far - r
            t = np.clip((left - r) @ d / float(d @ d), 0, 1)
            left = left[np.abs(left - r - t[:, None] * d).max(1) > .2]
        if not ext: return [], {}
        power = {}
        for c, a in st.items():
            T, E = [], []
            for x in ext:
                d = x - r
                t = np.clip((a - r) @ d / float(d @ d), 0, 1)
                T.append(t)
                E.append(np.abs(a - r - t[:, None] * d).max(1))
            T, E = np.stack(T, 1), np.stack(E, 1)
            best = E.argmin(1)
            w = np.zeros_like(T)
            i = np.arange(len(a))
            w[i, best] = T[i, best]
            power[c] = w
        return ext, power


# ---- places ----
# (a place is (scale u, scale v, shift u, shift v, base u, base v); v counts from the picture's top here, from its
#  bottom in the files)

def put_x(P, u): return P[0] * (u - P[2]) + P[4]
def put_y(P, v): return P[1] * v + (1 - P[1]) + P[1] * P[3] - P[5]
def back_x(P, x): return (x - P[4]) / P[0] + P[2]
def back_y(P, y): return (y - (1 - P[1]) - P[1] * P[3] + P[5]) / P[1]
def shift_of(P): return (P[0], P[1], -P[0] * P[2] + P[4], (1 - P[1]) + P[1] * P[3] - P[5])


def fold(x, mode):
    if mode == 2:
        x = np.mod(x, 2.0)
        return np.where(x > 1, 2 - x, x)
    return np.clip(x, 0, 1) if mode in (1, 3) else np.mod(x, 1.0)


def whole(a, b):
    r = abs(a / b)
    return r > .99 and abs(r - round(r)) < 1e-3


def lead_of(info, o, st):
    """the space a material's picture is made in: its colour's (c), its second picture's (l) or the mesh's own (r)"""
    sh = info.sheet(o['name'])
    if sh and (info.steps(o['name']) or info.slides(o['name'], st)): return sh['lead']
    if not info.shows(o, st): return 'c'
    C, L = o['C'], o['L']
    same = o['wc'] == o['wl']
    if same and whole(L[0], C[0]) and whole(L[1], C[1]): return 'c'
    if same and whole(C[0], L[0]) and whole(C[1], L[1]): return 'l'
    return 'r'


def space(o, lead):
    return {'c': (o['C'], o['wc']), 'l': (o['L'], o['wl']), 'r': ((1.0, 1.0, 0.0, 0.0, 0.0, 0.0), (2, 0))}[lead]


# ---- pictures ----

def dec(t):
    a = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4)
    return np.concatenate([LUT[a[:, :, :3]], a[:, :, 3:].astype(np.float32) / 255], 2)


def enc(rgb, alpha=None):
    x = np.clip(rgb, 0, 1)
    s = np.where(x <= .0031308, x * 12.92, 1.055 * np.power(np.maximum(x, 1e-9), 1 / 2.4) - .055)
    a = np.ones(x.shape[:2], np.float32) if alpha is None else np.clip(alpha, 0, 1)
    return (np.concatenate([s, a[:, :, None]], 2) * 255 + .5).astype(np.uint8)


def _ix(i, n, mode):
    if mode == 2:
        i = np.mod(i, 2 * n)
        return np.where(i >= n, 2 * n - 1 - i, i)
    return np.clip(i, 0, n - 1) if mode in (1, 3) else np.mod(i, n)


def read(a, x, y, wrap):
    """a picture at the columns x and rows y (its own coordinates), smoothly; shrunk first where it is finer than
    asked"""
    for ax, q in ((1, x), (0, y)):
        step = float(np.median(np.abs(np.diff(q)))) if len(q) > 1 else 0.0
        while a.shape[ax] >= 8 and a.shape[ax] % 2 == 0 and step * a.shape[ax] > 1.9:
            a = (a[:, 0::2] + a[:, 1::2]) / 2 if ax else (a[0::2] + a[1::2]) / 2
    h, w = a.shape[:2]
    X, Y = x * w - .5, y * h - .5
    i, j = np.floor(X + 1e-4).astype(int), np.floor(Y + 1e-4).astype(int)
    f = np.clip(X - i, 0, 1).astype(np.float32)[None, :, None]
    g = np.clip(Y - j, 0, 1).astype(np.float32)[:, None, None]
    p, q, r, s = _ix(i, w, wrap[0]), _ix(i + 1, w, wrap[0]), _ix(j, h, wrap[1]), _ix(j + 1, h, wrap[1])
    top, low = a[r], a[s]
    return (top[:, p] * (1 - f) + top[:, q] * f) * (1 - g) + (low[:, p] * (1 - f) + low[:, q] * f) * g


def home(lo, hi, moves, n, mode):
    """for each texel of a line, the place (unfolded) where the mesh reads it at rest, once a step has moved it
    there"""
    c = (np.arange(n) + .5) / n
    out = c.copy()
    done = np.zeros(n, bool)
    for pad in (0.0, 3.0 / n):
        for t in moves:
            x = np.linspace(lo - pad, hi + pad, max(8, int((hi - lo + 2 * pad) * n * 4)))
            i = np.minimum((fold(x + t, mode) * n).astype(int), n - 1)
            new = ~done[i]
            out[i[new]] = x[new]
            done[i[new]] = True
    return out


class Pic:
    """one picture for several materials of a look that read it in the same space"""
    def __init__(s, key, lead, place, wrap):
        s.key, s.lead, s.place, s.wrap = key, lead, place, wrap
        s.mats, s.states = [], []
        s.box = (0.0, 0.0, 1.0, 1.0)
        s.sel = s.S = s.size = None
        s.see = s.lamp = s.add = s.free = s.thin = False


def drawn(model):
    out = {}
    for me in model['meshes']:
        if me.get('skip') and not me.get('_appear') or not me['triangles'] or not me.get('uv0'):
            continue
        out.setdefault(me['material'], []).append(me)
    return out


def corners(me, P):
    """(triangles, corners, 2): where a mesh reads a picture placed by P"""
    U = np.array([q[:2] for q in me['uv0']], float)
    T = np.array(me['triangles'], int).reshape(-1, 3)
    return np.stack([put_x(P, U[:, 0]), put_y(P, U[:, 1])], 1)[T]


def spread(UV, W, H, most=96):
    """points spread over triangles, about one a texel, group by group: (which triangles, the points' shares of the
    corners)"""
    size = np.ceil(np.maximum((UV[:, :, 0].max(1) - UV[:, :, 0].min(1)) * W,
                              (UV[:, :, 1].max(1) - UV[:, :, 1].min(1)) * H) * 1.2).astype(int)
    step = np.array([s for s in (1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256) if s <= most])
    size = step[np.minimum(np.searchsorted(step, np.clip(size, 1, most)), len(step) - 1)]
    for n in np.unique(size):
        ix = np.nonzero(size == n)[0]
        b = np.array([(a, q, n - a - q) for a in range(n + 1) for q in range(n + 1 - a)], float) / n
        many = max(1, 400000 // len(b))
        for k in range(0, len(ix), many): yield ix[k:k + many], b


def cover(lst, W, H, wrap):
    """the texels these triangles use"""
    out = np.zeros((H, W), bool)
    for UV in lst:
        for j, b in spread(UV, W, H, 256):
            q = np.einsum('kc,tcx->tkx', b, UV[j])
            out[np.minimum((fold(q[:, :, 1], wrap[1]) * H).astype(int), H - 1),
                np.minimum((fold(q[:, :, 0], wrap[0]) * W).astype(int), W - 1)] = True
    return out


def grown(m, n):
    for _ in range(n):
        q = m.copy()
        q[1:] |= m[:-1]
        q[:-1] |= m[1:]
        q[:, 1:] |= m[:, :-1]
        q[:, :-1] |= m[:, 1:]
        m = q
    return m


class Maker:
    """one load (normal or shiny) of a look"""
    def __init__(s, model, info, plan, first):
        s.model, s.info, s.plan, s.first, s.T, s.M = model, info, plan, first, model['texture_data'], model[
                'materials']
        s.by = drawn(model)
        s.seen = {}

    def tex(s, n, which):
        k = s.M[n]['maps'].get(which)
        if k not in s.seen: s.seen[k] = dec(s.T[k]) if k in s.T else None
        return s.seen[k]

    def tris(s, n, P, box=None, cells=((0.0, 0.0),)):
        out = []
        for me in s.by.get(n, []):
            q = corners(me, P)
            for u, v in cells: out.append(q + np.array([-u, v]))
        if box:
            out = [(q - np.array(box[:2])) / np.array([box[2] - box[0], box[3] - box[1]]) for q in out]
        return out

    def compose(s, n, st, pic, W, H):
        """(colour, opacity, light) of a material in a state, over the whole of a picture of W x H texels"""
        info = s.info
        o = info.look(n)
        sh = info.sheet(n) if info.steps(n) else None
        P, wrap = space(o, pic.lead)
        x0, y0, x1, y1 = pic.box
        xs, ys = x0 + (np.arange(W) + .5) / W * (x1 - x0), y0 + (np.arange(H) + .5) / H * (y1 - y0)
        hx, hy = xs, ys
        if sh:
            cs = info.cells(n)
            q = np.concatenate([c.reshape(-1, 2) for c in s.tris(n, P)]) if s.by.get(n) else np.array([[0, 0],
                        [1, 1]])
            lo, hi = q.min(0), q.max(0)
            hx = home(lo[0], hi[0], sorted({-c[0] for c in cs}, key=abs), W, wrap[0])
            hy = home(lo[1], hi[1], sorted({c[1] for c in cs}, key=abs), H, wrap[1])
        def at(which, P2):
            go = which == pic.lead or not sh or sh['both']
            X, Y = (xs, ys) if go else (hx, hy)
            return put_x(P2, back_x(P, X)), put_y(P2, back_y(P, Y))
        cc = at('c', o['C'])
        c = read(s.tex(n, 'Col0Tex'), *cc, o['wc'])
        rgb, al = c[:, :, :3], c[:, :, 3]
        L, E, *add, k = st
        cl = at('l', o['L']) if o['lay'] else cc
        if info.shows(o, st) and s.tex(n, 'LyCol0Tex') is not None:
            l = read(s.tex(n, 'LyCol0Tex'), *cl, o['wl'])
            lr = l[:, :, :3] + np.array(add, np.float32)
            if o['prio']:
                w = (al * L)[:, :, None]
                rgb = lr + (rgb - lr) * w
                al = l[:, :, 3]
            else:
                w = (l[:, :, 3] * L)[:, :, None]
                rgb = rgb + (lr - rgb) * w
        if k: rgb = rgb * (1 + (np.array(o['const'], np.float32) - 1) * k)
        e = np.zeros((H, W), np.float32)
        m = s.tex(n, 'EmissionMaskTex') if E and o['emi'] else None
        if m is not None: e = read(s.raw(n), *(cl if o['euv'] else cc), o['we'])[:, :, 0] * E
        if m is not None and pic.free:
            a = s.raw(n)[:, :, 0]
            c = cover(s.tris(n, o['L' if o['euv'] else 'C']), a.shape[1], a.shape[0], o['we'])
            e[:] = float(np.median(a[c])) * E
        return rgb, al, e

    def raw(s, n):
        k = ('raw', s.M[n]['maps']['EmissionMaskTex'])
        if k not in s.seen:
            t = s.T[k[1]]
            s.seen[k] = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4)[:, :,
                    :1].astype(np.float32) / 255
        return s.seen[k]

    def fits(s, pic, n):
        """the size (texels) at which a material's pictures lose nothing in this space, 512 at most, 1024 where the
        colour is that large"""
        o = s.info.look(n)
        P = space(o, pic.lead)[0]
        w = h = 8.0
        top = 512
        for which, P2, seen in (('Col0Tex', o['C'], not pic.free),
                                ('LyCol0Tex', o['L'], bool(o['lay'])
                                 and any(s.info.shows(o, st) for m, st, _x in pic.states if m == n))):
            t = s.T.get(s.M[n]['maps'].get(which)) if seen else None
            if not t: continue
            if which == 'Col0Tex' and max((t.get('source') or (0, 0))[:2]) >= 1024: top = 1024
            if t['width'] <= 8 and t['height'] <= 8: continue
            w = max(w, t['width'] * abs(P2[0] / P[0]) * (pic.box[2] - pic.box[0]))
            h = max(h, t['height'] * abs(P2[1] / P[1]) * (pic.box[3] - pic.box[1]))
        f = lambda x: int(min(top, 2 ** math.ceil(math.log2(max(8.0, x)) - .05)))
        return f(w), f(h)

    def shade(s, pic, W, H, only=False):
        """the skins' own form shading for these meshes, every step of a sheet with them; only: how far each point
        faces the key light, 0..1"""
        import skinbake as SB
        if pic.free: return np.full((H, W, 1), .6 if only else 1.0, np.float32)
        lst = []
        wrap = pic.wrap if pic.box == (0.0, 0.0, 1.0, 1.0) else (1, 1)
        for n in pic.mats:
            P = space(s.info.look(n), pic.lead)[0]
            cs = s.info.cells(n)
            for me in s.by.get(n, []):
                if me.get('skip'): continue
                U = np.array([q[:2] for q in me['uv0']], float)
                x = put_x(P, U[:, 0])
                y = put_y(P, U[:, 1])
                for u, v in cs:
                    X = (x - u - pic.box[0]) / (pic.box[2] - pic.box[0])
                    Y = (y + v - pic.box[1]) / (pic.box[3] - pic.box[1])
                    lst.append({'positions': me['positions'], 'normals': me['normals'],
                                'uv0': list(zip(X.tolist(), Y.tolist())), 'triangles': me['triangles']})
        if not lst: return np.ones((H, W, 1), np.float32)
        L = SB.LIGHT
        job = bytearray(struct.pack('<6I', 0x31424B53, W, H, W, H, 1 | 32))
        job += struct.pack('<3f6f', *SB.KEY, L['key_strength'], 0.0 if only else L['fill_strength'],
                           0.0 if only else L['ambient'], L['detail'], 1.0 if only else L['form'], L['ao'])
        job += struct.pack('<4f2I', 1.0, 1.0, 0.0, 0.0,
                           *(w if w in (1, 2) else 1 if w == 3 else 0 for w in wrap)) + bytes(64
                + 80) + b''.join(SB._tex_bytes(None) for _ in range(5)) + SB._tri_bytes(lst)
        t, _i = SB.run(bytes(job), W, H)
        a = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(H, W, 4)
        return LUT[a[:, :, :1]] * 2.0

    def lamp(s, pic, keep=None):
        """whether all a picture's triangles show is light, or as good as black round it: it then shines by itself,
        where the skins' own light would darken it on a face turned down (Kabuto's eyes under its shell)"""
        W, H = pic.size
        w = np.zeros(W * H)
        wrap = pic.wrap if pic.box == (0.0, 0.0, 1.0, 1.0) else (1, 1)
        lit = np.zeros((H, W), bool)
        dark = np.zeros((H, W), bool)
        if pic.thin:
            c = np.array(s.M[pic.mats[0]]['colours']['ConstantColorSd0'][:3], np.float32)
            c = c if THIN[s.info.mid] else c * 0 + c.max()
            pic.G = (c + (1 - c) * np.clip(s.shade(pic, W, H, True), 0, 1)) ** 2.2
            return True
        if not any(st[1] > .3 for _n, st, _c in pic.states) or (pic.see and not pic.add):
            return False
        for k, (n, st, _c) in enumerate(pic.states):
            rgb, _a, e = s.compose(n, st, pic, W, H)
            m = np.ones((H, W), bool) if pic.sel is None else pic.sel == k
            lit |= m & (e > .5)
            dark |= m & (rgb.max(2) < .13)
        for n in pic.mats:
            P = space(s.info.look(n), pic.lead)[0]
            for me in s.by.get(n, []):
                UV = (corners(me, P) - np.array(pic.box[:2])) / np.array([pic.box[2] - pic.box[0],
                            pic.box[3] - pic.box[1]])
                T = np.array(me['triangles'], int).reshape(-1, 3)
                X = np.array([q[:3] for q in me['positions']], float)[T]
                A = np.linalg.norm(np.cross(X[:, 1] - X[:, 0], X[:, 2] - X[:, 0]), axis=1)
                if keep is not None: A = A * keep.get(me['name'], 0)
                for j, b in spread(UV, W, H, 48):
                    q = np.einsum('kc,tcx->tkx', b, UV[j])
                    at = np.minimum((fold(q[:, :, 1], wrap[1]) * H).astype(int),
                                    H - 1) * W + np.minimum((fold(q[:, :, 0], wrap[0]) * W).astype(int), W - 1)
                    w += np.bincount(at.ravel(), np.repeat(A[j] / len(b), len(b)), W * H)
        w = w.reshape(H, W) / max(w.sum(), 1e-9)
        if round(float(w[lit].sum()), 3) <= .25 or round(float(w[~lit & ~dark].sum()), 3) >= .06:
            return False
        G = s.shade(pic, W, H, True)
        pic.G = (LAMP[0] + LAMP[1] * np.clip(G, 0, 1)) ** 2.2
        return True

    def full(s, pic, n, st, W, H, S):
        """a finished picture (linear) of a material in a state: its colour in the shade, and its light"""
        rgb, al, e = s.compose(n, st, pic, W, H)
        q = np.minimum(e, 1.0)[:, :, None]
        e = e[:, :, None]
        if s.info.mid in TINT and s.M[n].get('_sfsolid'):
            c = np.array(s.M[n]['colours']['ConstantColorSd0'][:3], np.float32)
            c = (c / c.max()) ** 2.2
            rgb = rgb * (c + (1 - c) * np.clip((S[:, :, :1] - .8) / .48, 0, .15))
        v = rgb * pic.G if pic.thin else rgb * (S * ROOM * (1 - q) + pic.G * q + GLOW * np.maximum(e - 1,
                    0)) if pic.lamp else rgb * (S * (1 - q) + q + GLOW * e)
        # (past full brightness half of it keeps its hue, half burns out to white)
        x = np.maximum(v.max(2, keepdims=True), 1.0)
        return (np.minimum(v, 1) + v / x) / 2, al

    def write(s, pic):
        """makes the picture and stores it under its key"""
        W, H = pic.size
        out = al = None
        for k, (n, st, _x) in enumerate(pic.states):
            v, a = s.full(pic, n, st, W, H, pic.S)
            if out is None: out, al = v, a
            else:
                m = pic.sel == k
                out = np.where(m[:, :, None], v, out)
                al = np.where(m, a, al)
        a = enc(out, al if pic.see and not pic.add else None)
        name = pic.key + ('' if s.first else '_rare')
        s.T[name] = {'name': name, 'width': W, 'height': H, 'rgba': a.tobytes(), 'source': (W, H, None)}
        return a

    def black(s, n):
        p = s.T[s.M[n]['maps']['Col0Tex']]['rgba']
        return max(max(p[0::4]), max(p[1::4]), max(p[2::4])) <= 8

    def dark(s, n):
        """a shell that is only light: a black picture lit through its sphere map (the shared baker leaves those out
        of sight)"""
        return bool(s.M[n]['switches'].get('SphereMapEnable')) and s.black(n)

    # ---- which materials share a picture (decided on the normal look, kept for the shiny) ----
    def see(s, n):
        import bake3
        m = s.M[n]
        if any(c in (x['maps'].get('Col0Tex') or '') for x in s.M.values() for c in bake3.CLOSED):
            return False
        return bool(m.get('_blend'))

    def thin(s, n): return bool(s.info.mid in THIN and s.M[n].get('_sfsolid'))

    def boxed(s, pic):
        """the part of the space the meshes use, where they stay in one tile and use little of it (else all of it)"""
        q = [c for n in pic.mats for c in s.tris(n, space(s.info.look(n), pic.lead)[0])]
        if not q or pic.free or any(s.info.steps(n) for n in pic.mats): return (0.0, 0.0, 1.0, 1.0)
        q = np.concatenate(q).reshape(-1, 2)
        lo, hi = q.min(0), q.max(0)
        if (np.floor(lo + 1e-4) != np.floor(hi - 1e-4)).any() or ((hi - lo) > .5).all():
            return (0.0, 0.0, 1.0, 1.0)
        pad = np.maximum((hi - lo) * .03, 1e-3)
        lo, hi = lo - pad, hi + pad
        return tuple(float(x) for x in (*lo, *hi))

    def sort(s, names):
        """the pictures a group of materials needs"""
        info = s.info
        pics = []
        order = sorted(names, key=lambda n: -sum(len(m['triangles']) for m in s.by.get(n, [])))
        for n in order:
            o = info.look(n)
            lead = lead_of(info, o, o['rest'])
            P, wrap = space(o, lead)
            see = s.see(n)
            done = False
            free = bool(info.sheet(n)) and not info.steps(n)
            for p in pics:
                if p.free or free or p.lead != lead or p.see != see or p.wrap != wrap or lead != 'c' and tuple(
                        np.round(p.place, 4)) != tuple(np.round(P, 4)):
                    continue
                k = s.joins(p, n, o)
                if k:
                    done = True
                    break
            if done: continue
            p = Pic('sf_' + n, lead, P, wrap)
            p.see = see
            p.free = free
            p.thin = s.thin(n)
            p.mats = [n]
            p.add = see and s.black(n)
            p.states = [(n, tuple(o['rest']), s.cov(p, n))]
            pics.append(p)
        return pics

    def cov(s, p, n, W=256, H=256):
        return cover(s.tris(n, space(s.info.look(n), p.lead)[0], None, s.info.cells(n)), W, H, p.wrap)

    def joins(s, p, n, o):
        """puts a material into a picture unless it looks different there on texels they share"""
        mine = s.cov(p, n)
        a = b = None
        for m, st, c in p.states:
            if s.like(m, n, st, o['rest']):
                p.mats.append(n)
                c |= mine
                return True
        a = s.compose(n, tuple(o['rest']), p, 256, 256)
        for m, st, c in p.states:
            both = c & mine
            if not both.any(): continue
            b = s.compose(m, st, p, 256, 256)
            d = np.abs(a[0] * (1 + GLOW * a[2][:, :, None]) - b[0] * (1 + GLOW * b[2][:, :, None])).max(2)
            if (d[both] > SEEN).sum() > max(12, .004 * mine.sum()): return False
        p.mats.append(n)
        p.states.append((n, tuple(o['rest']), mine))
        return True

    def like(s, a, b, sa, sb):
        x, y = s.info.look(a), s.info.look(b)
        if np.abs(np.array(sa) - np.array(sb)).max() > .01 or any(x[k] != y[k]
                for k in ('col', 'lay', 'emi', 'prio', 'euv')):
            return False
        if s.info.shows(x, sa) and (np.abs(np.array(x['C']) - np.array(y['C'])).max() > 1e-3
                                    or np.abs(np.array(x['L']) - np.array(y['L'])).max() > 1e-3):
            return False
        return bool(s.info.sheet(a)) == bool(s.info.sheet(b)) or not s.info.shows(x, sa)

    def finish(s, p):
        """its size, shade and which state each texel takes"""
        p.box = s.boxed(p)
        z = [s.fits(p, n) for n in p.mats]
        p.size = (max(a for a, _b in z), max(b for _a, b in z))
        W, H = p.size
        p.S = s.shade(p, W, H)
        if len(p.states) > 1:
            p.sel = np.zeros((H, W), int)
            taken = np.zeros((H, W), bool)
            cs = []
            for k, (n, st, _c) in enumerate(p.states):
                same = [m for m in p.mats if m == n or s.like(n, m, st, s.info.look(m)['rest'])]
                cs.append(cover([q for m in same for q in s.tris(m, space(s.info.look(m), p.lead)[0], p.box,
                                    s.info.cells(m))], W, H, p.wrap))
            for k, c in enumerate(cs):
                p.sel[c & ~taken] = k
                taken |= c
            for k, c in enumerate(cs):
                if k:
                    g = grown(c, 3) & ~taken
                    p.sel[g] = k
                    taken |= g
        p.lamp = s.lamp(p)


def place(m, pic, P):
    """tells the converter where a material reads its new picture"""
    a, b, c, d = shift_of(P)
    x0, y0, x1, y1 = pic.box
    w, h = x1 - x0, y1 - y0
    whole_ = pic.box == (0.0, 0.0, 1.0, 1.0)
    m['values'].update(ColorUVScaleU=a / w, ColorUVScaleV=b / h, ColorUVTranslateU=(c - x0) / w,
                       ColorUVTranslateV=(d - y0) / h)
    m['_sflamp'] = pic.lamp
    m['_sfadd'] = pic.add
    m['maps'] = dict(m['maps'], Col0Tex=pic.key)
    m['wraps'] = dict(m['wraps'], Col0Tex=pic.wrap if whole_ else (1, 1))


# ---- passes ----

def _signature(C, names, weights):
    lw = C.limit_weights([(b, w) for b, w in weights if w > 0], names)
    return lw[0][0] if len(lw) == 1 and lw[0][1] >= .999 else None


def pass_mesh(C, me, keep, gname, mat, names, lift):
    """a copy of a mesh's kept triangles, a hair in front of it (its points tied to the bones as the whole mesh's
    are)"""
    T = np.array(me['triangles'], int).reshape(-1, 3)[keep]
    used = np.unique(T)
    at = {int(v): i for i, v in enumerate(used)}
    P = np.array([p[:3] for p in me['positions']], float)
    N = np.array([me['normals'][v][:3] if v < len(me['normals']) else (0.0, 1.0, 0.0) for v in range(len(P))],
                 float)
    _u, same = np.unique(P.round(4), axis=0, return_inverse=True)
    same = same.reshape(-1)
    M = np.stack([np.bincount(same, N[:, q])[same] for q in range(3)], 1)
    l = np.linalg.norm(M, axis=1)
    M[l < .2] = N[l < .2]
    M /= np.maximum(np.linalg.norm(M, axis=1), 1e-9)[:, None]
    pick = [int(v) for v in used]
    mine = {_signature(C, names, me['weights'][v]) for v in pick}
    if len(mine) == 1 and None not in mine:
        other = next((v for v, w in enumerate(me['weights']) if _signature(C, names, w) not in mine), None)
        if other is not None: pick.append(other)
    q = P + lift * M
    return {'name': gname, 'material': mat, 'bone': me['bone'],
            'positions': [tuple(float(x) for x in q[v]) for v in pick],
            'normals': [tuple(me['normals'][v]) if v < len(me['normals']) else (0.0, 1.0, 0.0) for v in pick],
            'uv0': [tuple(me['uv0'][v]) for v in pick], 'uv1': [], 'colors': [],
            'weights': [me['weights'][v] for v in pick], 'triangles': [tuple(at[int(v)] for v in t) for t in T],
            '_pass': True}


def look_up(a, pic, P, q):
    """a finished picture at points of the mesh's own coordinates, read through a place P"""
    x0, y0, x1, y1 = pic.box
    h, w = a.shape[:2]
    W = pic.wrap if pic.box == (0.0, 0.0, 1.0, 1.0) else (1, 1)
    x, y = put_x(P, q[:, :, 0]), put_y(P, q[:, :, 1])
    return a[np.minimum((fold((y - y0) / (y1 - y0), W[1]) * h).astype(int), h - 1),
             np.minimum((fold((x - x0) / (x1 - x0), W[0]) * w).astype(int), w - 1)]


def passes(mk, base):
    """what the motions change: pictures of the changed states, and which triangles carry them"""
    info, plan = mk.info, mk.plan
    done = {}
    for n in sorted(mk.by):
        o = info.look(n)
        if n not in base: continue
        ext, power = info.changes(n)
        for k, st in enumerate(ext):
            st = tuple(float(x) for x in st)
            free = info.slides(n, st)
            lead = 'l' if free else lead_of(info, o, st)
            P, wrap = space(o, lead)
            sig = (o['col'], o['lay'], o['emi'], lead, tuple(np.round(P, 3)) if lead != 'c' else None,
                   tuple(np.round(st, 2)), info.steps(n), free)
            pic = done.get(sig)
            if pic is None:
                pic = Pic('sfp_%s_%d' % (n, k), lead, P, wrap)
                pic.states = [(n, st, None)]
                pic.mats = [n]
                pic.free = free
                done[sig] = pic
            else: pic.mats.append(n)
            plan['passes'].append(dict(base=n, k=k, pic=pic, place=P, power={c: w[:, k] for c, w in power.items()}))
    for pic in done.values():
        pic.box = mk.boxed(pic)
        z = [mk.fits(pic, n) for n in pic.mats]
        pic.size = (max(a for a, _b in z), max(b for _a, b in z))
        pic.S = mk.shade(pic, *pic.size)
        pic.done = mk.write(pic)
        keep = {}
        for p in plan['passes']:
            if p['pic'] is pic:
                p['keep'] = kept(mk, p, base[p['base']])
                keep.update(p['keep'])
        pic.lamp = mk.lamp(pic, keep)
        if pic.lamp: pic.done = mk.write(pic)
    return list(done.values())


def kept(mk, p, bp):
    """the triangles whose picture a state really changes"""
    info = mk.info
    n = p['base']
    pic = p['pic']
    P, B = p['place'], space(info.look(n), bp.lead)[0]
    out = {}
    for me in mk.by[n]:
        U = np.array([q[:2] for q in me['uv0']], float)
        T = np.array(me['triangles'], int).reshape(-1, 3)
        keep = np.zeros(len(T), bool)
        Q = U[T]
        for u, v in info.cells(n):
            for j, b in spread(corners(me, P), *pic.size, 24):
                q = np.einsum('kc,tcx->tkx', b, Q[j])
                a, z = look_up(pic.done, pic, P, q + _step(P, u, v)), look_up(bp.done, bp, B, q + _step(B, u, v))
                keep[j] |= (np.abs(LUT[a[:, :, :3]] - LUT[z[:, :, :3]]).max(2) > SEEN).any(1)
        out[me['name']] = keep
    return out


def carry(model, mk):
    """the passes' meshes and strengths"""
    import switch2pkx as S
    C = S.C
    plan, info = mk.plan, mk.info
    names = [b['name'] for b in model['skeleton']]
    hide = set(model.get('_hideable') or ())
    ends = np.array([f(np.array(m['positions'], float)[:, :3], 0) for l in mk.by.values() for m in l
                     for f in (np.min, np.max)])
    lift = LIFT * float(np.linalg.norm(ends.max(0) - ends.min(0)))
    count = 0
    for p in plan['passes']:
        n = p['base']
        pic = p['pic']
        P = p['place']
        gm = '%s_sf%d' % (n, p['k'])
        for me in mk.by[n]:
            keep = p['keep'][me['name']]
            if not keep.any(): continue
            gname = 'sf%d_%s' % (count, me['name'])
            count += 1
            new = pass_mesh(C, me, keep, gname, gm, names, lift)
            model['meshes'].append(new)
            hide.add(gname)
            for kind in KINDS:
                for name, mot in model['motions'].get(kind, []):
                    total = int(mot['frames']) + 1
                    w = p['power'].get(name)
                    v = np.zeros(total) if w is None else w[np.minimum(np.arange(total), len(w) - 1)].copy()
                    on = (mot.get('visibility') or {}).get(me['name'])
                    if on and me['name'] in (model.get('_hideable') or ()):
                        v *= np.array([1.0 if on[min(f, len(on) - 1)] else 0.0 for f in range(total)])
                    mot.setdefault('glow', {})[gname] = v
                    mot.setdefault('visibility', {})[gname] = [False] * total
                    if kind == 'faint':
                        model.setdefault('_sf_ends', {}).setdefault(name, {})[gname] = float(v[-1])
        if not any(k.any() for k in p['keep'].values()): continue
        m = copy.deepcopy(model['materials'][n])
        m['name'] = gm
        m['_blend'] = 0
        m['_sfpass'] = True
        place(m, pic, P)
        model['materials'][gm] = m
        if info.steps(n) or pic.free: plan['sheets'].append((gm, n))
    for n in sorted(mk.by):  # (parts that come and go by their own alpha)
        a0 = float(info.rest(n, 'ConstantAlpha', 1.0))
        ks = {c: info.keys(c, n, 'ConstantAlpha') for c in info.used}
        if not any(k and max(abs(v - 1) for _f, v in k) > .02 for k in ks.values()) and a0 > .98:
            continue
        if not mk.M[n].get('_blend'): continue
        for me in mk.by[n]:
            was = me['name'] in hide
            hide.add(me['name'])
            for kind in KINDS:
                for name, mot in model['motions'].get(kind, []):
                    total = int(mot['frames']) + 1
                    k = ks.get(name)
                    v = np.full(total, a0) if not k else ramp(k, total)
                    on = (mot.get('visibility') or {}).get(me['name']) if was else None
                    if on:
                        v = v * np.array([1.0 if on[min(f, len(on) - 1)] else 0.0 for f in range(total)])
                    mot.setdefault('glow', {})[me['name']] = v
                    mot.setdefault('visibility', {})[me['name']] = [bool(x > .02) for x in v]
    model['_hideable'] = hide


def _step(P, u, v):
    """a sheet's step as a move of the mesh's own coordinates"""
    return np.array([-u / P[0], v / P[1]])


# ---- the look as a whole ----

def why(mk, n):
    """what this material says that the shared converter does not do (None: nothing)"""
    info = mk.info
    o = info.look(n)
    m = mk.M[n]
    if not m['shader'].startswith('PokeDefaultShader') or o['col'] not in mk.T: return None
    if info.sheet(n): return 'sheet'
    if info.shows(o, o['rest']): return 'layer'
    if o['emi'] and o['rest'][1] > 0 and o['emi'] in mk.T and max(mk.T[o['emi']]['rgba'][0::4]) > 12:
        return 'light'
    if any(abs(x - round(x)) > 1e-3 for x in shift_of(o['C'])[2:]): return 'place'
    if 'eye' in (o['col'] or '').lower() and o['C'][0] != 1.0: return 'place'
    if info.changes(n)[0]: return 'pass'
    return None


def dress(model):
    """makes a look's own pictures; the names of its materials the shared baker no longer needs to do"""
    info, first = model['_sf'], model['_sf_first']
    plan = PLAN[model['_sf_key']]
    if first: plan.update(pics=[], passes=[], sheets=[], late=[])
    mk = Maker(model, info, plan, first)
    if first:
        groups = {}
        for n in mk.by:
            if n in mk.M and mk.M[n]['maps'].get('Col0Tex') in mk.T:
                groups.setdefault(mk.M[n]['maps']['Col0Tex'], []).append(n)
        for col, names in groups.items():
            slim = [n for n in names if mk.thin(n)]
            names = [n for n in names if n not in slim]
            for p in mk.sort(slim):
                mk.finish(p)
                plan['pics'].append(p)
            if not any(why(mk, n) for n in names): continue
            names = [n for n in names if mk.M[n]['shader'].startswith('PokeDefaultShader') and not mk.dark(n)]
            for p in mk.sort(names):
                mk.finish(p)
                plan['pics'].append(p)
    base = {}
    for p in plan['pics']:
        p.done = mk.write(p)
        for n in p.mats: base[n] = p
    if first:
        plan['late'] = passes(mk, base)
        plan['maker'] = mk
    else:
        for p in plan['late']: mk.write(p)
    for n, p in base.items(): place(mk.M[n], p, space(info.look(n), p.lead)[0])
    return set(base)


def faces(model):
    """every sheet's cells in every motion, and what a blink shows"""
    info = model['_sf']
    ids, states, blinks = {}, {}, set()
    for i, me in enumerate(model['meshes']):
        n = me['material']
        if n in info.mats and info.sheet(n) and n not in getattr(info, 'still', ()):
            ids.setdefault(n, []).append('%s_%d' % (me['name'], i))
    if not ids: return
    for n in ids:
        b = info.blink(n)
        states[n] = {'half': b[0] if b else (0.0, 0.0), 'shut': b[1] if b else (0.0, 0.0), 'mirror': (0.0, 0.0)}
        if b: blinks.add(n)
    for kind in KINDS:
        lst = model['motions'].get(kind, [])
        for k, (name, mot) in enumerate(lst):
            if kind == 'faint' and 'down' not in name:
                mot = dict(mot, visibility=dict(mot.get('visibility') or {}))
                lst = list(lst)
                lst[k] = (name, mot)
            last = int(mot.get('frames') or 1)
            eye = {}
            for n in ids:
                U, V = info.shift(n, name) if name in info.clips else ([(0, 0.0)], [(0, 0.0)])
                own = max(abs(x) for _f, x in U + V) > .01
                b = states[n]
                h, c = b['half'], b['shut']
                if kind == 'faint' and 'down' not in name:
                    U, V = [(0, 0.0)], [(0, 0.0)]
                    own = False
                if not own and n in blinks and (kind == 'idle' and last >= LONG or kind == 'faint'):
                    a = [(last // 2 - 2, h), (last // 2, c), (last // 2 + 3, h),
                         (last // 2 + 5, (0.0, 0.0))] if kind == 'idle' else [(int(last * .35), h),
                            (int(last * .35) + 2, c)]
                    U, V = [(0, 0.0)] + [(f, x[0]) for f, x in a], [(0, 0.0)] + [(f, x[1]) for f, x in a]
                eye[n] = {'u': U, 'v': V}
            mot['_eye'] = eye
        if lst: model['motions'][kind] = lst
    model['_sword_eyes'] = ids
    model['_eye_states'] = states
    model['_sf_blinks'] = blinks


def install():
    import sword, skinbake as SB, switch2pkx as S, run_sword, legs_fix
    C = S.C
    # what the materials say, once a look is read
    load = sword.load
    def read_look(pak_path, model_id, max_texture=256, shiny=False):
        model = load(pak_path, model_id, max_texture, shiny)
        key = (pak_path, model_id)
        for n, m in model['materials'].items():
            if (model_id, n) in SAIL: m['_sfsail'] = True
        if not shiny:
            PLAN.clear()
            for me in model['meshes']:
                if (model_id, me['material']) in OUT:
                    me['skip'] = True
                    me['_appear'] = False
            info = Info(model, pak_path, model_id)
            mk = Maker(model, info, {}, True)
            need = any(n in mk.M and mk.M[n]['maps'].get('Col0Tex') in mk.T and why(mk, n)
                       for n in mk.by) or any(m == model_id for m, _n in OUT)
            PLAN[key] = {'info': info, 'need': need}
        plan = PLAN.get(key)
        if plan and plan['need']:
            model['_sf'] = plan['info']
            model['_sf_first'] = not shiny
            model['_sf_key'] = key
        return model
    sword.load = read_look
    blend = SB._sword_blend
    def _sword_blend(model, pak_path, model_id, shiny):
        blend(model, pak_path, model_id, shiny)
        for n, m in model['materials'].items() if model_id in SOLID else ():
            if m.get('_blend') and (SOLID[model_id] is None or n in SOLID[model_id]):
                m['_blend'] = 0
                m['_sfsolid'] = True
    SB._sword_blend = _sword_blend
    # the shared steps, left out for a look done here
    def instead(name, mine):
        old = getattr(SB, name)
        setattr(SB, name, lambda model, *a, **k: mine(model, *a, **k) if '_sf' in model else old(model, *a, **k))
    instead('_sword_eye_iris', lambda model, *a: None)
    instead('_sword_eye_tracks', lambda model, *a: faces(model) if model['_sf_first'] else None)
    instead('open_sword_eyes', lambda model: 0)
    instead('_sword_eye_pivot', lambda model: None)
    bake = SB.bake_sword
    def bake_sword(model, log=None):
        if '_sf' not in model: return bake(model, log)
        own = dress(model)
        rest = {n: m for n, m in model['materials'].items() if n not in own}
        for n, m in rest.items():
            o = model['_sf'].look(n)
            if o['col'] in model['texture_data'] and m['shader'].startswith('PokeDefaultShader'):
                a, b, c, d = shift_of(o['C'])
                m['values'].update(ColorUVTranslateU=c, ColorUVTranslateV=d - (1 - b))
        bake(dict(model, materials=rest), log)
        if model['_sf_first']:
            plan = PLAN[model['_sf_key']]
            carry(model, plan['maker'])
            follow(model, plan)
        return model
    SB.bake_sword = bake_sword
    # how the passes are drawn
    mats = run_sword.materials
    def materials(model):
        out = mats(model)
        for n, m in model['materials'].items():
            if m.get('_sfpass'):
                out[n].update(translucent=True, kind='over', cull=True, no_depth=True, last=True, sfpass=True)
            if m.get('_sflamp') or m.get('_sfsail'): out[n]['sflamp'] = True
            if m.get('_sfadd'):
                # (black on purpose: its light is added to what is behind)
                out[n].update(translucent=True, kind='add', no_depth=True, last=True, sfpass=True)
        return out
    run_sword.materials = materials
    mk = S._material
    def _material(mat, *a, **k):
        out = mk(mat, *a, **k)
        if mat and mat.get('sfpass'): out._sfpass = True
        if mat and mat.get('sflamp'): out.lighting = S.LightingModel.UNLIT
        return out
    S._material = _material
    shows = S._shows
    S._shows = lambda mat, hide: mat if getattr(mat, '_sfpass', False) else shows(mat, hide)
    # the passes' strengths and the sheets' steps along each motion's own timeline (the hurt motion is drawn out)
    sample = C._sample_animations
    def sampled(skel, order, fields, unique, parsed, used, geometry, hideable, hit_motion=None):
        legs_fix.LAST.pop('timeline', None)
        out = sample(skel, order, fields, unique, parsed, used, geometry, hideable, hit_motion=hit_motion)
        if not CUR.get('own'): return out
        _s, tr, _l, lines = out
        again = legs_fix.LAST.get('timeline')
        ids = {f['id']: mn for mn, _m, f in geometry}
        for i in used:
            mot = parsed[i]
            line = np.array(again if again is not None and i == hit_motion else lines[i], float)
            g = mot.get('glow') or {}
            for t in tr.get(i, ()):
                v = g.get(ids.get(t.material_mesh_name))
                if v is None or not t.alpha: continue
                k = np.interp(line, np.arange(len(v)), v)
                t.alpha = [C.IRKeyframe(frame=float(f), value=(1.0 - float(k[f])) / 255.0,
                                        interpolation=C.Interpolation.LINEAR) for f in C.thin([float(x) for x in k],
                            .008)]
            if mot.get('_eye') and (len(line) != int(mot['frames']) + 1
                                    or np.abs(line - np.arange(len(line))).max() > .01):
                def along(keys):
                    return [(f, stepped(keys, x)) for f, x in enumerate(np.round(line, 3).tolist())]
                parsed[i] = dict(mot, frames=len(line) - 1,
                                 _eye={n: {q: along(w) for q, w in e.items()} for n, e in mot['_eye'].items()})
        return out
    C._sample_animations = sampled
    # outside the shared eye steps, which are put in with the first look
    eyes = SB._install_sword_eyes
    def install_eyes():
        eyes()
        if getattr(S, '_sf_eyes', False): return
        S._sf_eyes = True
        build, model_, across = S.build, S.IRModel, SB.EYE_USE_U
        def build_own(model, *a, **k):
            CUR['own'] = '_sf' in model
            CUR['blinks'] = model.get('_sf_blinks')
            SB.EYE_USE_U = across or '_sf' in model
            if '_sf' in model: ends(model)
            try: return build(model, *a, **k)
            finally:
                CUR.clear()
                SB.EYE_USE_U = across
        def ir_model(*a, **k):
            ctx = SB._eye_ctx
            if not CUR.get('own') or 'meshes' not in ctx: return model_(*a, **k)
            every = ctx['meshes']
            some = {n: l for n, l in every.items() if n in (CUR['blinks'] or ()) and l}
            if some: ctx['meshes'] = some
            else: del ctx['meshes']
            try: return model_(*a, **k)
            finally: ctx['meshes'] = every
        S.build, S.IRModel = build_own, ir_model
    SB._install_sword_eyes = install_eyes


def ends(model):
    """a faint the ground module makes anew stops somewhere in the look's own clip: lying still, it gets the cells and
    lights that clip ends with (eyes shut, lights out)"""
    info, like, far = model['_sf'], model.get('_sf_like') or {}, model.get('_sf_ends') or {}
    for name, mot in model['motions'].get('faint', []):
        g = mot.get('_ground')
        # (without a faint of its own its eyes are shut already)
        if not g or mot.get('_sf_ended') or name not in info.clips or 'down' not in name: continue
        mot['_sf_ended'] = True
        n1 = info.clips[name][1] - 1
        at = max(4, int(g['rest']))
        for gm, tr in (mot.get('_eye') or {}).items():
            n = like.get(gm, gm)
            if n not in info.mats or not info.steps(n): continue
            U, V = info.shift(n, name)
            cell = lambda f: (stepped(U, f), stepped(V, f))
            now = (stepped(tr['u'], at), stepped(tr['v'], at))
            last = cell(n1)
            f = n1
            if max(abs(a - b) for a, b in zip(now, last)) < .05: continue
            while f > 0 and max(abs(a - b) for a, b in zip(cell(f), last)) < .05: f -= 1
            # (half shut on the way, where its own clip does so)
            way = [(at - 3, cell(f))] if max(abs(a - b) for a, b in zip(now, cell(f))) > .05 else []
            for q, ax in enumerate('uv'):
                tr[ax] = [k for k in tr[ax] if k[0] < (way or [(at, 0)])[0][0]] + [(float(a), c[q])
                        for a, c in way + [(at, last)]]
        for gname, v in list((mot.get('glow') or {}).items()):
            e = (far.get(name) or {}).get(gname)
            if e is None or abs(v[min(at, len(v) - 1)] - e) < .05: continue
            t = np.clip((np.arange(len(v)) - (at - 6)) / 6.0, 0, 1)
            mot['glow'][gname] = np.asarray(v, float) * (1 - t) + e * t


def follow(model, plan):
    """a pass over a sheet takes the sheet's steps"""
    info = model['_sf']
    model['_sf_like'] = dict(plan['sheets'])
    for gm, n in plan['sheets']:  # (a pass that slides over a part that does not)
        if n in (model.get('_sword_eyes') or {}) or info.sheet(n): continue
        ids = ['%s_%d' % (me['name'], i) for i, me in enumerate(model['meshes']) if me['material'] == gm]
        if not ids: continue
        model.setdefault('_sword_eyes', {})[gm] = ids
        model.setdefault('_eye_states', {})[gm] = {'half': (0.0, 0.0), 'shut': (0.0, 0.0), 'mirror': (0.0, 0.0)}
        model.setdefault('_sf_blinks', set())
        for kind in KINDS:
            for name, mot in model['motions'].get(kind, []):
                U, V = info.shift(n, name) if name in info.clips else ([(0, 0.0)], [(0, 0.0)])
                mot.setdefault('_eye', {})[gm] = {'u': U, 'v': V}
    for gm, n in plan['sheets']:
        if n not in (model.get('_sword_eyes') or {}): continue
        ids = ['%s_%d' % (me['name'], i) for i, me in enumerate(model['meshes']) if me['material'] == gm]
        if not ids: continue
        model['_sword_eyes'][gm] = ids
        model['_eye_states'][gm] = model['_eye_states'][n]
        if n in model['_sf_blinks']: model['_sf_blinks'].add(gm)
        for kind in KINDS:
            for _name, mot in model['motions'].get(kind, []):
                if n in (mot.get('_eye') or {}): mot['_eye'][gm] = mot['_eye'][n]
