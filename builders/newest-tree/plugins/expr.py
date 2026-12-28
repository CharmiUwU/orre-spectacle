"""The faces of the newer looks (Scarlet, Legends: Arceus, Legends: Z-A) change in battle as in their games.

Eyes shut when hurt and fainted, attack faces, blinks, mouths, pupils that shrink, eyes whose light goes out. The baked
skin holds one eye picture, the battle idle's; the games move that picture, and its drawn lids, colours and lights, in the
motions' material tracks (the .tracm files). install() adds, only to models whose motions change a face:
  - after a model is read: every value its battle motions give its eye and mouth materials, at 30 a second;
  - 'slide': where only the picture's place moves (a sheet's cells, a rolling iris), the baked picture as it is, moved by
    texture translation tracks;
  - 'stack': where lids, colours, lights, sizes change too, the eye baked in each state its motions need (bake3's own
    bake), one beside the other in one picture, the first cell the eye at rest with the very same texels; the tracks pick
    the cell;
  - a blink in the middle of an idle that has none of its own, from the blink motion eye01, with the parts it swaps
    (Weavile's shut lashes); the engine's own falling asleep, waking and blinking (convert.EYE_ACTIONS);
  - bone lids the idle holds shut or half shut stay so (skinbake.apply_eyes_moving wrote its blink over them);
  - the bones of a very small Pokemon are placed more finely, or its eyes come through its shut lids (Flabebe).
Every motion names every moving picture: the engine keeps a texture animation on until another names it.
"""
from bisect import bisect_right
import json
import math

import numpy as np

# (a jump this large between two keys more than two frames apart is a change of cell, not a slide: such a parameter
#  holds its value until the next key. Smooth curves are keyed every frame or two wherever they move)
CELL, GAP = .12, 2.01
PLACE = 'UVScaleOffset'
LID_PLACES = ('UVScaleOffset2', 'UVScaleOffset3', 'UVScaleOffset4')
LID_TURNS = ('UVRotation2', 'UVRotation3', 'UVRotation4')
OTHER_PLACES = ('UVScaleOffset5', 'UVScaleOffsetLayerMask')
NUMBERS = ('EmissionIntensity',) + tuple('EmissionIntensityLayer%d' % k
                                         for k in range(1, 6)) + tuple('LayerMaskScale%d' % k for k in range(1, 6))
COLOURS = ('EmissionColor', 'BaseColor') + tuple('EmissionColorLayer%d' % k
        for k in range(1, 6)) + tuple('BaseColorLayer%d' % k for k in range(1, 9))
BLINKS = ('08', '28', '18', '00', '20')
# (faces that are part of a body: Spinarak's on its back, Kleavor's)
FACES = {('pm0167_00_00', 'body_a_01'), ('pm1002_00_00', 'body_a_03'), ('pm1002_00_00', 'body_b_03')}
HELD = .1  # (lids this far from eye01's open place, of the whole way to shut, are held there on purpose)
# (a Pokemon under 25 cm keeps its bones' places to 1/2000 of its height, not to the half millimetre that does for the
#  others: on Flabebe's 19 cm the eyes came through the shut lids)
TINY, FINE = .25, 5e-4
SAME = 2.0 / 255  # (two states of an eye nearer than this, a mean over it, are one)
FAR = 10.0  # (an eye this far, of 255, from the state it should be in is seen to be)
SMALL = 64
WHITE = '*white'  # (the name of a plain white picture, for _state)
_WHITE = {'width': 8, 'height': 8, 'rgba': b'\xff' * 256, 'source': (8, 8, None)}
MOST = 16
# (the converter draws the hurt motion out to this many frames: each of the game's 25 lasts that much longer)
DRAWN = 84.0
CTX = {}  # (what the wrapped functions of one conversion hand to one another)


def _face(mid, name, m):
    import bake3
    n = name.lower()
    return 'eye' in n or 'mouth' in n or bake3.is_eye(m) or (mid, name) in FACES


def _unlit(m):
    """an eye with no colour picture, lit through its opacity masks (run_trinity._unlit_masks)"""
    import bake3
    return bake3.shader(m) == 'Unlit' and not m['maps'].get('BaseColorMap') and bool(m['maps'].get('OpacityMap'))


# ---- what the motions do ----
def _clip(src, n):
    """(tracks, frames, frames a 1/30 s, length at 30) of a motion's material file"""
    import mattracks
    fs, folder, layout, mid = src
    try: d = fs.read(folder + (layout['anm'] if layout else '') + '%s_%s.tracm' % (mid, n))
    except Exception: d = None
    if not d: return None
    tr, frames, fps = mattracks.tracks(d)
    step = fps / 30.0
    return tr, frames, step, max(1, int((frames - 1) / step) + 1)


def _steps(ch):
    return any(b[0] - a[0] > GAP and abs(b[1] - a[1]) >= CELL for a, b in zip(ch, ch[1:]))


def _at(ch, frames, default, step):
    """a channel's values at the frames"""
    if not ch: return [default] * len(frames)
    F = [k[0] for k in ch]
    out = []
    for f in frames:
        i = bisect_right(F, f) - 1
        if i < 0:
            out.append(ch[0][1])
            continue
        if i >= len(ch) - 1:
            out.append(ch[-1][1])
            continue
        (a, x), (b, y) = ch[i], ch[i + 1]
        out.append(x if step and abs(y - x) >= CELL else x + (y - x) * (f - a) / (b - a) if b > a else y)
    return out


def _wanted(m):
    """the parameters that change what this material shows"""
    import bake3
    if _unlit(m):
        return (PLACE, 'UVScaleOffset1', 'FlipBookFrame', 'EmissionIntensity', 'LayerMaskScale1', 'BaseColor')
    out = (PLACE,) + NUMBERS + COLOURS + OTHER_PLACES
    return out + LID_PLACES + LID_TURNS if bake3._lid_parts(m) else out


def study(model, src):
    """what the motions do to the model's face materials: {'mats': {name: {'params': [(parameter, from, to)], 'file':
    its own values, 'moves': {motion index: array frames x values}, 'blink': array}}, 'idle': ...}. None if nothing
    moves"""
    import switch2pkx as S
    C = S.C
    raw = model.get('materials_raw') or {}
    mid = src[3]
    parsed, _slots, used = S._motions(model)
    names = {id(m): n for lst in model['motions'].values() for n, m in lst}
    used = [i for i in used if id(parsed[i]) in names]
    mats = {n: m for n, m in raw.items() if _face(mid, n, m)}
    if not used or not mats: return None
    fs, folder, layout, _m = src
    eye = _eye01(src)
    clips = {}
    for c in [c for i in used for c in names[id(parsed[i])].split('+')] + ([eye] if eye else []):
        if c not in clips: clips[c] = _clip(src, c)
    out = {}
    for name, m in mats.items():
        own = name[:-5] if name.endswith('_part') and not any(c and name in c[0] for c in clips.values()) else name
        tr = {c: v[0].get(own) or {} for c, v in clips.items() if v}
        # Sinistcha's eyes are drawn on the upper lid's picture and only the third place moves: it is the lid's (all
        # other looks move the second and the third alike, so the bake's reading of the second is as good)
        if 'UVScaleOffset3' in _wanted(m) and not any('UVScaleOffset2' in x for x in tr.values()):
            tr = {c: dict(x, UVScaleOffset2=x['UVScaleOffset3']) if 'UVScaleOffset3' in x else x
                  for c, x in tr.items()}
        params, file, at, stepped = [], [], 0, {}
        raw4, rawf = m.get('_raw4') or m['vec4'], m.get('_rawf') or m['floats']
        for p in _wanted(m):
            chs = [t[p] for t in tr.values() if p in t and any(t[p])]
            if not chs: continue
            n = len(chs[0])
            if n == 1:
                d = rawf.get(p)
                d = (float(d) if d is not None else 1.0 if p.startswith('LayerMaskScale')
                     or (p == 'EmissionIntensity' and _unlit(m)) else 0.0,)
            else:
                d = raw4.get(p)
                if d is None: d = (1.0, 1.0, 0.0, 0.0) if p.startswith(PLACE) else None
                if d is None: continue
                d = tuple(d)[:4] + (0.0,) * (4 - len(tuple(d)[:4]))
            params.append((p, at, at + n))
            file += list(d[:n])
            at += n
            stepped[p] = p == 'FlipBookFrame' or (p.startswith('UVScaleOffset')
                                                  and any(_steps(x) for ch in chs for x in ch))
        if not params: continue
        file = np.array(file, float)
        def rows(c, n=None):
            t = clips.get(c)
            k = t[3] if t else n
            b = np.tile(file, (k, 1))
            if t:
                f = [min(t[1] - 1, j * t[2]) for j in range(k)]
                for p, a, z in params:
                    ch = tr[c].get(p)
                    if ch:
                        for q in range(z - a):
                            if q < len(ch) and ch[q]:
                                b[:, a + q] = _at(ch[q], f, file[a + q], stepped[p] or p == 'FlipBookFrame')
            return b
        moves = {}
        for i in used:
            total = int(parsed[i]['frames']) + 1
            cs = names[id(parsed[i])].split('+')
            known = sum(clips[c][3] for c in cs if clips[c])
            lost = sum(1 for c in cs if not clips[c])
            gap = max(1, (total - known) // lost) if lost else 0
            a = np.concatenate([rows(c, gap) for c in cs])
            moves[i] = np.concatenate([a, np.repeat(a[-1:], total - len(a), 0)]) if len(a) < total else a[:total]
            # (a loop's last frame leads into its first: Iron Hands' dark eyes light up again in it. The faint stops
            #  there)
            if i == 17 and total > 4 and np.abs(moves[i][-2] - moves[i][-3]).max() < 1e-3 and np.abs(moves[i][-1]
                    - moves[i][-2]).max() >= CELL:
                moves[i][-1] = moves[i][-2]
        out[name] = {'params': params, 'file': file, 'moves': moves, 'blink': rows(eye) if eye and clips[eye]
                     else None}
    if not out: return None
    for name, t in out.items():
        every = np.concatenate(list(t['moves'].values()) + ([t['blink']] if t['blink'] is not None else []))
        t['far'] = np.abs(every - every[0]).max(0)
    if not any((t['far'] > .004).any() for t in out.values()): return None
    _blink_idle(out, parsed, [i for i in used if i in C.IDLE_SLOTS])
    _faint_lids(out, parsed)
    return {'mats': out, 'used': used, 'parsed': {i: parsed[i] for i in used}, 'id': mid}


def _own(t, name):
    """the columns of a parameter"""
    return next(((a, z) for p, a, z in t['params'] if p == name), None)


def _enough(t, p, x, z):
    """how far a parameter moves in a blink at least. A drawn lid whose whole way is short (Dudunsparce's and
    Wo-Chien's: .06): most of it"""
    if p in LID_PLACES: return min(.1, max(.03, .6 * float(t['far'][x:z].max())))
    return (.2 if p == PLACE else .15 if p in LID_TURNS else .9 if p == 'FlipBookFrame' else .3 if p in NUMBERS
            else .45 if p == 'BaseColor' else 9)


def _shuts(t, a):
    """whether the values a change the eye as a blink does: another cell, a lid that moves, a light that goes"""
    d = np.abs(a - a[0]).max(0)
    for p, x, z in t['params']:
        q = d[x:z].max()
        if q >= _enough(t, p, x, z): return True
    return False


def _start(mot, n):
    """where a blink of n frames goes in an idle: its middle, as apply_eyes_moving puts the bone lids'"""
    return max(0, (int(mot['frames']) - n) // 2)


def _shut_columns(t):
    """the columns in which eye01 changes the eye as a blink does, a glance's left out"""
    out = np.zeros(len(t['file']), bool)
    if t['blink'] is None: return out
    d = np.abs(t['blink'] - t['blink'][0]).max(0)
    for p, x, z in t['params']:
        q = _enough(t, p, x, z)
        out[x:z] = d[x:z] >= q
    return out


def _blink_idle(mats, parsed, idles):
    """eye01 put once in the middle of each idle that never blinks by itself"""
    for i in idles:
        mot = parsed[i]
        if mot.get('_own_lids') or mot.get('_own_parts') or any(_shuts(t, t['moves'][i]) for t in mats.values()):
            continue
        shut = {n: _shut_columns(t) for n, t in mats.items()}
        if not any(c.any() for c in shut.values()): continue
        n = max(len(t['blink']) for t in mats.values() if t['blink'] is not None)
        total = int(mot['frames']) + 1
        start = _start(mot, n)
        if any(c.any() and (np.abs(mats[m]['blink'][0] - mats[m]['moves'][i][min(start, total - 1)])[c] > .1).any()
               for m, c in shut.items()):
            mot['_no_blink'] = True  # (the idle holds another face)
            continue
        for name, t in mats.items():
            b = t['blink']
            if b is None: continue
            k = min(len(b), total - start)
            a = t['moves'][i] = t['moves'][i].copy()
            a[start:start + k] += b[:k] - b[0]
            for p, x, z in t['params']:
                if p in NUMBERS: a[:, x:z] = np.maximum(a[:, x:z], 0)


def _faint_lids(mats, parsed):
    """a faint that ends with the eye drawn shut keeps its lids where the game has them (Froakie, Hypno, Heracross):
    the blink's shut lids, which the shared rule lays into every faint, would hide the drawn eye"""
    for mot in parsed.values():
        back = mot.pop('_lids_back', None)
        if back is None: continue
        i = next(k for k, m in parsed.items() if m is mot)
        if any(i in t['moves'] and _shuts(t, np.stack([t['moves'][min(t['moves'])][0], t['moves'][i][-1]]))
               for t in mats.values()):
            back(mot)


# ---- pictures ----
def _shrunk(t, n):
    """a picture at most n across"""
    if not t: return t
    w, h = t['width'], t['height']
    k = 1
    while max(w, h) // k > n and min(w, h) // k > 1 and w % (2 * k) == 0 and h % (2 * k) == 0:
        k *= 2
    if k == 1: return t
    a = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(h // k, k, w // k, k, 4).astype(np.float32).mean((1, 3))
    s = t.get('source') or (w, h, None)
    return dict(t, width=w // k, height=h // k, rgba=(a + .5).astype(np.uint8).tobytes(),
                source=(max(1, s[0] // k), max(1, s[1] // k)) + tuple(s[2:]))


def _px(t): return np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4)


def _sized(a, w, h):
    from PIL import Image
    if a.shape[:2] == (h, w): return a
    up = w >= a.shape[1] and h >= a.shape[0]
    return np.stack([np.asarray(Image.fromarray(a[:, :, q]).resize((w, h), Image.BILINEAR if up else Image.BOX))
                     for q in range(a.shape[2])], 2)


def _turn(m, p, c):
    """a placement as bake3._turned leaves it"""
    import bake3
    if p == PLACE and bake3.params(m).get('UVTransformMode') == 'T': c = (1.0, 1.0) + tuple(c[2:])
    e = m['vec4'].get('UVCenter' + (p[13:] or '0')) or (0.0, 0.0)
    a, b = c[0] or 1.0, c[1] or 1.0
    return (c[0], c[1], (-c[2] - e[0]) * a + e[0], (c[3] - e[1]) * b + e[1])


def _unturn(m, p, v):
    e = m['vec4'].get('UVCenter' + (p[13:] or '0')) or (0.0, 0.0)
    a, b = v[0] or 1.0, v[1] or 1.0
    return (v[0], v[1], -(v[2] - e[0]) / a - e[0], (v[3] - e[1]) / b + e[1])


def _rest(m, t):
    """the values the skin was baked with"""
    r = t['file'].copy()
    for p, a, z in t['params']:
        if p.startswith(PLACE) and p not in LID_PLACES:
            v = m['vec4'].get(p)
            if v is not None: r[a:z] = _unturn(m, p, v)
        elif p in LID_PLACES or p in LID_TURNS:
            v = (m.get('_held') or {}).get(p)
            if v is not None: r[a:z] = v
        elif z - a == 1:
            # (the bake leaves such a cover out)
            v = 0.0 if p == 'LayerMaskScale5' and not m['maps'].get('OpacityMap1') else m['floats'].get(p)
            if v is not None: r[a:z] = v
        else:
            v = m['vec4'].get(p)
            if v is not None: r[a:z] = tuple(v)[:z - a] + (0.0,) * (z - a - len(tuple(v)[:z - a]))
    return r


def _state(m, base, t, rest, v):
    """the material with the values v in it. base: the normal look's when m is the shiny's: a colour a motion leaves
    as the normal look has it says nothing about the shiny"""
    x = dict(m, floats=dict(m['floats']), vec4=dict(m['vec4']), _held=dict(m.get('_held') or {}))
    for p, a, z in t['params']:
        q = tuple(float(y) for y in v[a:z])
        r = rest[a:z]
        if max(abs(y - w) for y, w in zip(q, r)) < 1e-4: continue
        if p == PLACE or p in OTHER_PLACES: x['vec4'][p] = _turn(m, p, q)
        elif p in LID_PLACES: x['_held'][p] = q
        elif p in LID_TURNS: x['_held'][p] = q[0]
        elif z - a == 1:
            x['floats'][p] = q[0]
            # (a fifth layer with no picture of its own lies over the whole eye: Vibrava's green lid, Sharpedo's
            #  dimmed eye)
            if p == 'LayerMaskScale5' and q[0] > .004 and not m['maps'].get('OpacityMap1'):
                x['maps'] = dict(m['maps'], OpacityMap1=WHITE)
        else:
            own = m['vec4'].get(p)
            if base is not None and own is not None and max(abs(y - w) for y, w in zip(own[:3], r[:3])) > .01:
                k = min(1.0, max(abs(y - w) for y, w in zip(q[:3], r[:3])) / .25)
                q = tuple(o + (y - o) * k for o, y in zip(own, q))
            x['vec4'][p] = q
    return x


def _uvs(meshes, place, key='uv0'):
    """the corners' places in a picture, U to the right and V down its rows (a mesh's V runs that way once skinbake
    has read it)"""
    su, sv, tu, tv = place
    q = np.concatenate([np.array([u[:2] for u in me.get(key) or me['uv0']],
                                 float)[np.unique(np.array(me['triangles'], int))] for me in meshes])
    return q[:, 0] * su + tu, q[:, 1] * sv + tv


def _box(meshes, place, key='uv0'):
    """(least and greatest U and V the meshes show of a picture)"""
    u, v = _uvs(meshes, place, key)
    return float(u.min()), float(u.max()), float(v.min()), float(v.max())


def _index(j, n, mode):
    if mode == 1: return np.clip(j, 0, n - 1)
    if mode == 2:
        j = np.mod(j, 2 * n)
        return np.where(j >= n, 2 * n - 1 - j, j)
    return np.mod(j, n)


def faded(t, p, v):
    """the picture p of an eye made of light alone (Cryogonal's, Zygarde's) as strong as the values v have it: its
    light goes out"""
    if not t.get('fade'): return p
    c, full = t['fade']
    k = float(v[c]) / full
    if k > .98: return p
    q = p[:, :, :3] / 255.0
    q = np.where(q <= .04045, q / 12.92, ((q + .055) / 1.055) ** 2.4) * k
    p = p.copy()
    p[:, :, :3] = np.clip(np.where(q <= .0031308, q * 12.92, 1.055 * np.maximum(q, 0) ** (1 / 2.4) - .055) * 255
                          + .5, 0, 255).astype(np.uint8)
    return p


def _cover(meshes, place, W, H, wrap, key='uv0'):
    """how much of the mesh each texel of a picture holds"""
    B = np.array([(a, b, 9 - a - b) for a in range(10) for b in range(10 - a)], float)
    B = (B + 1 / 3) / 10
    w = np.zeros(W * H)
    su, sv, tu, tv = place
    for me in meshes:
        T = np.array(me['triangles'], int)
        P = np.array(me['positions'], float)[:, :3]
        U = np.array([u[:2] for u in me.get(key) or me['uv0']], float)
        A = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1)
        q = np.einsum('kc,tcx->tkx', B, U[T])
        x = _index(np.floor((q[:, :, 0] * su + tu) * W).astype(int), W, wrap[0])
        y = _index(np.floor((q[:, :, 1] * sv + tv) * H).astype(int), H, wrap[1])
        w += np.bincount((y * W + x).ravel(), np.repeat(A, len(B)), W * H)
    return (w / max(w.sum(), 1e-12)).reshape(H, W)


def _content(m, decode):
    """the maps that make the eye's picture: {bake3's name for it: the file's}"""
    import bake3
    p = bake3.params(m)
    maps = m['maps']
    out = {}
    for q, n, on in (('base', 'BaseColorMap', True),
                     ('mask', 'LayerMaskMap', int(p.get('NumMaterialLayer') or 1) > 1),
                     ('op1', 'OpacityMap1', bool(m['vec4'].get('BaseColorLayer5'))),
                     ('emt', 'EmissionColorMap', p.get('EnableEmissionColorMap') == 'True')):
        if on and maps.get(n) and not bake3._plain(decode(maps[n])): out[q] = n
    return out


def _together(m, content):
    """whether the pictures that make up the eye all move with its place: one that does not (a pupil behind lids of
    its own: Slugma's) needs an eye baked in each state. (Pirouette Meloetta's lone picture is marked as fixed: moved
    all the same, as her other forme's)"""
    import bake3
    c = m['vec4'].get(PLACE)
    if c is None or len(content) < 2: return True
    x = dict(m, vec4=dict(m['vec4']))
    x['vec4'][PLACE] = (c[0], c[1], c[2] + .25, c[3] + .125)
    a, b = bake3._reads(m), bake3._reads(x)
    s = lambda q: tuple((b[q][1][2 + k] - a[q][1][2 + k]) / (b[q][1][k] or 1.0) for k in (0, 1))
    return len({(a[q][0],) + tuple(round(v, 3) for v in s(q)) for q in content}) == 1


def _wraps(m, wraps, box, content):
    """how the picture that makes the eye goes on past its edges. The skin is drawn with the colour map's way; where
    that is a plain one and the eye at rest lies inside, the layer mask's counts (Mr. Rime's shut eyes)"""
    if 'base' in content or not content: return wraps
    own = {(m.get('_wraps') or {}).get(n) for n in content.values()} - {None}
    own = own.pop() if len(own) == 1 else wraps
    return tuple(o if box[2 * k] > -.002 and box[2 * k + 1] < 1.002 else w
                 for k, (w, o) in enumerate(zip(wraps, own)))


# ---- where the picture goes, frame by frame ----
def _slide(t, place, meshes, wraps, edge, key='uv0'):
    """({motion: (T_u, T_v)}, wrap modes to draw with, (half, shut) offsets) for a picture moved as it is"""
    a, z = _own(t, PLACE)
    rest = t['rest'][a:z]
    box = _box(meshes, place, key)
    out = {i: [None, None] for i in t['moves']}
    blink = [None, None]
    mode = []
    for k in (0, 1):
        s = place[k] or 1.0
        lo, hi = box[2 * k], box[2 * k + 1]
        def shown(v):
            # (how far along the picture the mesh reads)
            return (-(v[:, a + 2 + k] - rest[2 + k]) if k == 0 else v[:, a + 2 + k] - rest[2 + k]) * s
        D = {i: shown(v) for i, v in t['moves'].items()}
        B = shown(t['blink']) if t['blink'] is not None else None
        w = wraps[k]
        every = [d for d in list(D.values()) + [B] if d is not None]
        if not any(np.abs(d).max() > .002 for d in every): every = [d * 0 for d in every]
        def inside(d):
            """the same places by whole turns, all with the mesh inside the picture; None if some cannot"""
            if w == 1: return d
            n = 2 if w == 2 else 1
            j = -np.floor((lo + d + 2e-3) / n) * n
            d = d + j
            return d if (lo + d > -.004).all() and (hi + d < 1.004).all() and not (np.abs(np.diff(j))
                    * (np.abs(np.diff(d - j)) < CELL)).any() else None
        got = [inside(d) for d in every] if edge[k] else [None]
        if all(g is not None for g in got):
            mode.append(1)
            every = got
        else: mode.append(w)
        # (HSD adds a mirrored layer's scale to its V, which an animation's keys must hold)
        add = 1.0 if k == 1 and mode[k] == 2 else 0.0
        it = iter(every)
        D = {i: next(it) for i in D}
        B = next(it) if B is not None else None
        for i in D: out[i][k] = (-D[i] if k == 0 else D[i]) + add
        blink[k] = (-B if k == 0 else B) + add if B is not None else None
        t.setdefault('zero', [0.0, 0.0])[k] = add
    return out, tuple(mode), blink


def _ends(t):
    """(the frame of eye01 with the eye half shut, with it shut)"""
    b = t['blink']
    if b is None or not _shuts(t, b): return None
    d = (np.abs(b - b[0]) / np.where(t['far'] > .004, t['far'], np.inf)).max(1)
    shut = int(np.argmax(d >= d.max() - .02))
    half = next((k for k in range(shut + 1) if d[k] >= .3 * d.max()), shut)
    return half, shut


def _keys(C, vals, line, cells):
    """a texture track's keys. vals: one a frame of the motion; line: the motion's frame at each frame played; cells:
    every change is a jump"""
    n = len(vals)
    out = []
    for f in line:
        f = min(float(f), n - 1)
        a = int(f + 1e-6)
        b = min(a + 1, n - 1)
        x, y = float(vals[a]), float(vals[b])
        out.append(x if cells or abs(y - x) >= CELL * .5 else x + (y - x) * (f - a))
    V = out
    last = len(V) - 1
    keys = []
    s = 0
    while s <= last:
        e = s
        while e < last and not (abs(V[e + 1] - V[e]) >= CELL * .5 or (cells and V[e + 1] != V[e])):
            e += 1
        part = V[s:e + 1]
        if max(part) - min(part) < 1e-4: keys.append((s, part[0], True))
        else:
            for k in C.thin(part, .0015): keys.append((s + k, part[k], s + k == e))
        s = e + 1
    if len(keys) < 2 or keys[-1][0] < last: keys.append((max(last, keys[-1][0] + 1), V[-1], True))
    return [C.IRKeyframe(frame=float(f), value=float(v), interpolation=C.Interpolation.CONSTANT if hold
                         else C.Interpolation.LINEAR) for f, v, hold in keys]


# ---- an eye in many states ----
def _pick(P, W, weight, most):
    """the states to keep, the first the rest: (their indices, for each state its place among them and its distance
    from it)"""
    n = len(P)
    X = P.reshape(n, -1, P.shape[-1]).astype(np.float32)
    w = W.reshape(-1).astype(np.float32)
    on = w > 0
    X, w = X[:, on], w[on] / w[on].sum()
    D = np.zeros((n, n), np.float32)
    for i in range(n): D[i] = (np.abs(X - X[i]).max(2) * w).sum(1)
    keep = [0]
    near = D[0].copy()
    while len(keep) < most:
        gain = [float((weight * np.maximum(near ** 2 - np.minimum(near, D[j]) ** 2, 0)).sum())
                if near[j] > SAME * 255 else 0.0 for j in range(n)]
        j = int(np.argmax(gain))
        if gain[j] <= 0: break
        keep.append(j)
        near = np.minimum(near, D[j])
    which = [int(np.argmin(D[i, keep])) for i in range(n)]
    return keep, which, [float(D[i, keep[k]]) for i, k in enumerate(which)]


def _sheets(w, h, limit=1024):
    """the pictures cells of w x h may lie in, the smallest first: (texels, columns, rows, width, height)"""
    out = []
    for a in (8, 16, 32, 64, 128, 256, 512, 1024):
        for b in (8, 16, 32, 64, 128, 256, 512, 1024):
            if a <= limit and b <= limit and a >= w and b >= h and max(a, b) <= 8 * min(a, b):
                out.append((a * b, abs(math.log2(a / b)), a // w, b // h, a, b))
    return [(o[0],) + o[2:] for o in sorted(out)]


def _grid(n, w, h):
    """(columns, rows, width, height) of the smallest picture that holds n cells"""
    return next((o[1:] for o in _sheets(w, h) if o[1] * o[2] >= n), None)


def _distinct(t):
    """the different states the motions and the blink ask for, the rest first: (values, frames each lasts, {motion:
    state of each frame}, state of each of eye01's frames)"""
    far = np.maximum(np.concatenate([np.abs(a - t['rest']) for a in list(t['moves'].values())
                                     + ([t['blink']] if t['blink'] is not None else [])]).max(0), 1e-6)
    live = far > .004
    step = np.where(live, far / 24.0, np.inf)
    key = lambda v: tuple(np.round((v - t['rest']) / step).astype(int))
    zero = tuple([0] * len(far))
    ids, held, long = {zero: 0}, [{}], [60.0]
    where = {}
    def put(a, w, end=0.0):
        out = []
        for f, v in enumerate(a):
            k = key(v)
            if k not in ids:
                ids[k] = len(held)
                held.append({})
                long.append(0.0)
            q = ids[k]
            x = w + (end if f == len(a) - 1 else 0.0)
            long[q] += x
            out.append(q)
            y = tuple(np.round(v, 4))
            held[q][y] = held[q].get(y, 0.0) + x
        return out
    for i, a in t['moves'].items():
        where[i] = put(a, .25 if i in (0, 1) else max(1.0, DRAWN / len(a)) if i == 16 else 1.0,
                       20.0 if i == 17 else 0.0)
    blink = put(t['blink'], 2.0) if t['blink'] is not None else None
    ends = _ends(t)
    if ends:
        for f, w in zip(ends, (10.0, 40.0)):
            long[blink[f]] += w
            y = tuple(np.round(t['blink'][f], 4))
            h = held[blink[f]]
            h[y] = h.get(y, 0.0) + w
    # (of values so near one another that one picture does for them, the one held longest: lids quite shut, not
    #  nearly)
    vals = [t['rest']] + [np.array(max(h, key=h.get), float) for h in held[1:]]
    return np.array(vals), np.array(long, np.float32), where, blink


def _layout(box, W, H):
    """the window cut out of a W x H picture round the meshes: (x0, y0, width, height), on whole blocks of 8 texels"""
    out = []
    for lo, hi, n in ((box[0], box[1], W), (box[2], box[3], H)):
        inside = lo > -.002 and hi < 1.002
        b8 = min(8, n)
        a, b = int(math.floor((lo * n - 1) / b8)) * b8, int(math.ceil((hi * n + 1) / b8)) * b8
        if inside: a, b = max(0, a), min(n, max(b, b8))
        out.append((a, b - a))
    return out[0][0], out[1][0], out[0][1], out[1][1]


def _home(place, box, wrap):
    """the placement moved by whole turns so that the meshes lie inside the picture, where they can"""
    t = list(place)
    for k in (0, 1):
        n = {0: 1, 2: 2}.get(wrap[k])
        if n: t[2 + k] -= math.floor((box[2 * k] + .002) / n) * n
    return tuple(t)


def _window(P, win, wrap):
    x0, y0, w, h = win
    H, W = P.shape[:2]
    return P[_index(np.arange(y0, y0 + h), H, wrap[1])][:, _index(np.arange(x0, x0 + w), W, wrap[0])]


def _lasting(where, left, near, n=3):
    """the largest distance from the right state that lasts n frames"""
    top = 0.0
    for i, a in where.items():
        e = [left[near[k]] for k in a]
        m = max(1, int(round(n * len(a) / DRAWN))) if i == 16 and len(a) < DRAWN else n
        for f in range(len(e) - m + 1): top = max(top, min(e[f:f + m]))
    return top


def _stacked(P, cover, weight, W, H, box, where, near, cap=4 * MOST):
    """(states kept, for each state its place among them, (the worst distance left, the worst that lasts), window,
    (columns, rows, width, height) of the sheet)"""
    win = _layout(box, W, H)
    fits = lambda room: max([o[1] * o[2] for o in _sheets(win[2], win[3]) if o[0] <= room] or [0])
    out = None
    # (512 x 1024 texels; twice that, and more cells, where an eye would else be seen in a wrong state for a while)
    for room, top in ((1 << 18, MOST), (1 << 19, MOST), (1 << 19, cap), (1 << 20, cap)):
        most = min(top, cap, fits(room))
        if most < 2 or (out and most <= len(out[0])): continue
        keep, which, left = _pick(P, cover, weight, most)
        if len(keep) < 2: return None
        g = _grid(len(keep), win[2], win[3])
        all_ = min(cap, g[0] * g[1])
        if all_ > len(keep): keep, which, left = _pick(P, cover, weight, all_)
        out = keep, which, (round(max(left), 1), round(_lasting(where, left, near), 1)), win, g
        if out[2][1] <= FAR * (.5 if room < 1 << 19 else 1): break
    return out


def _sheet(cells, win, grid, wrap):
    """the cells side by side; past the last one the first again"""
    cols, rows, sw, sh = grid
    out = np.empty((sh, sw, 4), np.uint8)
    out[:] = _window(cells[0], win, wrap)[-1, -1]
    for k in range(cols * rows):
        y, x = k // cols * win[3], k % cols * win[2]
        out[y:y + win[3], x:x + win[2]] = _window(cells[k if k < len(cells) else 0], win, wrap)
    return out


def _moved(place, win, grid, W, H):
    """a placement in the first cell of the sheet"""
    su, sv, tu, tv = place
    w, h = grid[2:]
    return (su * W / w, sv * H / h, (tu * W - win[0]) / w, (tv * H - win[1]) / h)


def _tracks(t, where, blink, cell, n, win, grid):
    cols, _r, w, h = grid
    T = np.array([(-(k % cols) * win[2] / w, (k // cols) * win[3] / h) for k in range(n)])
    t['cells'] = True
    t['T'] = {i: [T[[cell(s) for s in a], q] for q in (0, 1)] for i, a in where.items()}
    t['B'] = [T[[cell(s) for s in blink], q] for q in (0, 1)] if blink else [None, None]


def _some(vals, long, most=96):
    """(the states to try, for each state the nearest of them, their weights)"""
    first = sorted(range(1, len(vals)), key=lambda k: -long[k])[:most // 2]
    more = [k for k in range(1, len(vals)) if k not in first]
    waiting = [0] + sorted(first + more[::max(1, -(-len(more) // (most - most // 2)))])
    far = np.maximum(np.abs(vals - vals[0]).max(0), 1e-6)
    near = [int(np.argmin((np.abs(vals[waiting] - v) / far).sum(1))) for v in vals]
    w = np.zeros(len(waiting), np.float32)
    for k, q in enumerate(near): w[q] += long[k]
    return waiting, near, w


def stack(model, name, t, meshes, decode, target, memo):
    """an eye baked in the states its motions need, one cell each; false when nothing visible changes or its picture
    would be too large"""
    import skinbake as SB
    m = model['materials_raw'][name]
    rare = model['rare_materials_raw'].get(name)
    sp = m.get('_space') or (0, m['vec4'].get(PLACE) or (1.0, 1.0, 0.0, 0.0), m.get('_wrap') or (0, 0))
    key = 'uv1' if sp[0] else 'uv0'
    wrap = tuple(1 if e else x for x, e in zip(sp[2], m.get('_edge') or (False, False)))
    place = _home(sp[1], _box(meshes, sp[1], key), wrap)
    box = _box(meshes, place, key)
    vals, long, where, blink = _distinct(t)
    waiting, near, weight = _some(vals, long)
    small = {}
    def dec(n):
        if n not in small: small[n] = _shrunk(decode(n), SMALL)
        return small[n]
    c = _own(t, 'BaseColor')
    if c and m.get('alpha_type') == 'Add' and t['rest'][c[1]
            - 1] >= .5 and max(np.abs(a[:, c[1] - 1] - t['rest'][c[1] - 1]).max() for a in list(t['moves'].values())
                               + ([t['blink']] if t['blink'] is not None else [])) > .05:
        t['fade'] = (c[1] - 1, float(t['rest'][c[1] - 1]))
    def paint(mat, base, v, d):
        return faded(t, _px(SB.bake_texture([_state(mat, base, t, t['rest'], v)], meshes, d, target, None)), v)
    near0 = lambda x: json.dumps(json.loads(json.dumps(x, default=str),
                                            parse_float=lambda q: round(float(q), 4) + 0.0))
    same = (near0([m['maps'], sorted(m['vec4'].items()),
                   sorted((k, v) for k, v in m['floats'].items() if v is not None), m['shader'],
                   sorted((m.get('_held') or {}).items()), t['params'], (vals + 0.0).tolist()]), json.dumps(where),
            json.dumps(blink))
    if same in memo and memo[same] is None: return False
    if same not in memo:
        P = [paint(m, None, vals[k], dec) for k in waiting]
        H, W = max(p.shape[0] for p in P), max(p.shape[1] for p in P)
        P = np.stack([_sized(p, W, H) for p in P])
        cover = _cover(meshes, place, W, H, wrap, key)
        keep = _pick(P, cover, weight, 2)[0]
        memo[same] = None
        if len(keep) < 2: return False
    else: keep = memo[same][0]
    # (the size: the skin's own; lids drawn finer than a small one ask for more)
    skin = _px(model['texture_data'][model['material_textures'][name]])
    probe = paint(m, None, vals[waiting[keep[1]]], decode)
    W, H = max(skin.shape[1], min(probe.shape[1], 256)), max(skin.shape[0], min(probe.shape[0], 256))
    if memo[same] is None or _layout(box, W, H)[2:] != memo[same][3][2:]:
        if memo[same] is not None:
            P = [paint(m, None, vals[k], dec) for k in waiting]
            h, w = max(p.shape[0] for p in P), max(p.shape[1] for p in P)
            P = np.stack([_sized(p, w, h) for p in P])
            cover = _cover(meshes, place, w, h, wrap, key)
        memo[same] = _stacked(P, cover, weight, W, H, box, where, near)
        # (too large a picture for more than two or three states, and those far from what is wanted: better the eye at
        #  rest than one that jumps)
        if memo[same] is None or (len(memo[same][0]) < 4 and memo[same][2][1] > 2 * FAR):
            memo[same] = None
            model['_faces'].setdefault('no room', []).append(name)
    if memo[same] is None: return False
    keep, which, _left, _w, grid = memo[same]
    win = _layout(box, W, H)
    new = 'face_' + name
    out = {}
    for tag, mat, base, data, keys in (('', m, None, 'texture_data', 'material_textures'),
                                       ('_rare', rare or m, m if rare else None, 'shiny_texture_data',
                                        'shiny_material_textures')):
        old = model[data].get(model[keys].get(name)) or model['texture_data'][model['material_textures'][name]]
        px = _sheet([_sized(_px(old), W, H)] + [_sized(paint(mat, base, vals[waiting[q]], decode), W, H)
                                                for q in keep[1:]], win, grid, wrap)
        out[tag] = dict(old, name=new + tag, width=px.shape[1], height=px.shape[0], rgba=px.tobytes(),
                        source=(px.shape[1], px.shape[0]) + tuple((old.get('source') or (0, 0, None))[2:]))
    for tag, data, keys in (('', 'texture_data', 'material_textures'),
                            ('_rare', 'shiny_texture_data', 'shiny_material_textures')):
        model[data][new] = out[tag]
        model[keys][name] = new
    m['_face_place'], m['_face_wrap'] = _moved(place, win, grid, W, H), (1, 1)
    _tracks(t, where, blink, lambda s: which[near[s]], len(keep), win, grid)
    return True


def dress(model, read_map):
    """after the bake: how each face material moves, and the pictures of those that need more than one"""
    import skinbake as SB, bake3, bntx
    f = model.get('_faces')
    if not f: return
    cache = {}
    def decode(n):
        if not n: return None
        if n == WHITE: return _WHITE
        if n not in cache:
            d = read_map(n)
            if not d: cache[n] = None
            else:
                x = bntx.textures(d)[0]
                w, h, px = bntx.decode(x, SB.WORK_MAX)
                cache[n] = {'width': w, 'height': h, 'rgba': px, 'source': (x['width'], x['height'], x['format'])}
        return cache[n]
    by = f['by'] = {}
    for me in model['meshes']:
        if (not me.get('skip') or me.get('_appear')) and me['triangles'] and me.get('uv0'):
            by.setdefault(me['material'], []).append(me)
    memo = {}
    for name in sorted(f['mats']):
        t = f['mats'][name]
        m = model['materials_raw'][name]
        if name not in by: continue
        if _unlit(m):
            # (its picture is made later: lamps())
            t['how'] = 'unlit'
            continue
        t['rest'] = _rest(m, t)
        every = np.concatenate(list(t['moves'].values()) + ([t['blink']] if t['blink'] is not None else []))
        far = np.abs(every - t['rest']).max(0)
        place = _own(t, PLACE)
        if place and bake3.params(m).get('UVTransformMode') == 'T':  # (moved only: its scale is not used)
            for a in list(t['moves'].values()) + ([t['blink']] if t['blink'] is not None else []):
                a[:, place[0]:place[0] + 2] = t['rest'][place[0]:place[0] + 2]
            far[place[0]:place[0] + 2] = 0
        go = far > .004
        more = [p for p, a, z in t['params'] if p != PLACE and (far[a:z] > (.004 if 'UV' in p else .02)).any()]
        if place and go[place[0]:place[0] + 2].any(): more.append('scale')
        moved = bool(place) and bool(go[place[0] + 2:place[1]].any())
        content = _content(m, decode)
        if moved and not _together(m, content): more.append('apart')
        if model['material_textures'].get(name) not in model['texture_data'] or not (more or moved):
            continue
        if more:
            if stack(model, name, t, by[name], decode, SB.size(), memo):
                t['how'] = 'stack'
                continue
            if (name in f.get('no room', ()) and len(more) == 1 and more[0] in NUMBERS and not moved
                    and not m['maps'].get('OpacityMap1')
                    and veil(model, name, t, by[name], decode, SB.size(), more[0])):
                continue
        if not moved: continue
        sp = m.get('_space') or (0, m['vec4'].get(PLACE) or (1.0, 1.0, 0.0, 0.0), m.get('_wrap') or (0, 0))
        a = place[0]
        # (an idle that holds another cell than the file: that one is the eye at rest. Cramorant with its catch has a
        #  line for a pupil, as in its icon)
        i = next((i for i in (0, 1) if i in t['moves']), None)
        d = t['moves'][i][0, a + 2:a + 4] - t['rest'][a + 2:a + 4] if i is not None else np.zeros(2)
        if np.abs(d).max() > .24 and np.abs(d * 4 - np.round(d * 4)).max() < .02:
            t['rest'] = t['rest'].copy()
            t['rest'][a + 2:a + 4] += d
            m['_face_place'] = tuple(sp[1][:2]) + (sp[1][2] - d[0] * sp[1][0], sp[1][3] + d[1] * sp[1][1])
        key = 'uv1' if sp[0] else 'uv0'
        wraps = _wraps(m, sp[2], _box(by[name], sp[1], key), content)
        T, wrap, B = _slide(t, m.get('_face_place') or sp[1], by[name], wraps, m.get('_edge') or (False, False),
                            key)
        t['how'] = 'slide'
        t['T'], t['B'], t['on'] = T, B, wraps
        m['_face_wrap'] = wrap
    _share(model, f)
    _put(f)


def veil(model, name, t, meshes, decode, target, p):
    """a cover or a light that comes and goes over a face too large for pictures of its own (Spiritomb's goes dark
    when it faints, Hisuian Voltorb's eyes light up; p: the value that moves): the face's triangles once more in the
    covered colours, as strong at each frame as in the game. The glow module writes the strength"""
    import skinbake as SB
    m = model['materials_raw'][name]
    rare = model['rare_materials_raw'].get(name)
    a = _own(t, p)[0]
    pics = {}
    line = None
    every = np.concatenate([v[:, a] for v in t['moves'].values()])
    low = float(t['rest'][a])
    top = 1.0 if p == 'LayerMaskScale5' else float(every[np.abs(every - low).argmax()])
    if abs(top - low) < .02: return False
    for tag, mat, base, data, keys in (('', m, None, 'texture_data', 'material_textures'),
                                       ('_rare', rare or m, m if rare else None, 'shiny_texture_data',
                                        'shiny_material_textures')):
        skin = _px(model[data].get(model[keys].get(name))
                   or model['texture_data'][model['material_textures'][name]])
        H, W = skin.shape[:2]
        def at(k):
            v = t['rest'].copy()
            v[a] = low + k * (top - low)
            return _sized(_px(SB.bake_texture([_state(mat, base, t, t['rest'], v)], meshes, decode, target, None)),
                          W, H)[:, :, :3].astype(np.float32)
        full = at(1.0)
        R = skin[:, :, :3].astype(np.float32)
        if line is None:  # (the game mixes light, this engine what light looks like)
            d = full - R
            far = float((d * d).sum())
            ks = (.1, .25, .5, .75)
            line = [0.0] + [float(np.clip(((at(k) - R) * d).sum() / max(far, 1e-6), 0, 1)) for k in ks] + [1.0]
            ks = (0.0,) + ks + (1.0,)
        for n in (8, 4, 2, 1):  # (as small as it can be: only the shading is left in it)
            q = _sized(full.astype(np.uint8), max(8, W // n), max(8, H // n))
            if float(np.abs(_sized(q, W, H)[:, :, :3].astype(np.float32) - full).mean()) < 1.5:
                break
        pics[tag] = np.concatenate([q[:, :, :3], np.full(q.shape[:2] + (1,), 255, np.uint8)], 2)
    t['how'] = 'veil'
    t['veil'] = {'pics': pics, 'strength': {i: np.interp((v[:, a] - low) / (top - low), ks, line)
                                            for i, v in t['moves'].items()}}
    return True


def veiled(model, shiny):
    """the model with its covers: a mesh, a material and a picture more, and each motion's strengths in mot['glow']"""
    f = model.get('_faces') or {}
    waiting = [n for n, t in (f.get('mats') or {}).items() if t.get('how') == 'veil' and n in model['materials']]
    if not waiting: return model, shiny
    import switch2pkx as S, glow
    parsed, _slots, used = S._motions(model)
    names = [b['name'] for b in model['skeleton']]
    new = dict(model, meshes=list(model['meshes']), materials=dict(model['materials']),
               texture_data=dict(model['texture_data']))
    shiny = dict(shiny)
    hide = set(model.get('_hideable') or ())
    drawn = [me for me in model['meshes'] if me['triangles'] and not me.get('skip')
             and not (model['materials'].get(me['material']) or {}).get('skip')]
    P = np.concatenate([np.array(me['positions'], float)[:, :3] for me in drawn])
    lift = glow.LIFT * float(np.linalg.norm(P.max(0) - P.min(0)))
    for name in waiting:
        t = f['mats'][name]
        mat = model['materials'][name]
        key, gm = 'veil_' + name, name + '_veil'
        for tex, tag in ((new['texture_data'], ''), (shiny, '_rare')):
            p = t['veil']['pics'][tag]
            tex[key] = {'name': key + tag, 'width': p.shape[1], 'height': p.shape[0], 'rgba': p.tobytes(),
                        'source': (p.shape[1], p.shape[0], None)}
        new['materials'][gm] = {'albedo': key, 'uv_transform': (1.0, 1.0, 0.0, 0.0),
                                'wrap': mat.get('wrap', (0, 0)), 'translucent': True, 'kind': 'over',
                                'unlit': bool(mat.get('unlit')), 'cull': True, 'no_depth': True, 'last': True,
                                'glow': True}
        for k, (me, T, _A, UV) in enumerate(glow._geometry([me for me in drawn if me['material'] == name],
                    mat.get('uv_transform', (1, 1, 0, 0)))):
            gname = 'veil%d_%s' % (k, me['name'])
            new['meshes'].append(glow._pass_mesh(S.C, me, T, np.ones(len(T), bool), UV, gname, gm, names, lift,
                                                 not mat.get('cull', True)))
            hide.add(gname)
            for i in used:
                n = int(parsed[i]['frames']) + 1
                v = t['veil']['strength'].get(i)
                fr = (parsed[i].get('_face') or {}).get('*frame')
                q = np.zeros(n)
                if v is not None:
                    at = np.arange(n) if fr is None else np.asarray(fr[0], int)
                    at = np.minimum(np.concatenate([at, np.repeat(at[-1:], max(0, n - len(at)))])[:n], len(v) - 1)
                    q = v[at]
                parsed[i].setdefault('glow', {})[gname] = q
                parsed[i].setdefault('visibility', {})[gname] = [False] * n
    new['_hideable'] = hide
    return new, shiny


def _share(model, f):
    """two eyes with the same sheet keep one"""
    made = {}
    for name in sorted(f['mats']):
        if f['mats'][name].get('how') != 'stack': continue
        sig = tuple(bytes(model[d][model[k][name]]['rgba']) for d, k in (('texture_data', 'material_textures'),
                    ('shiny_texture_data', 'shiny_material_textures'))) + (
                model['texture_data'][model['material_textures'][name]]['width'],)
        if sig in made:
            for k in ('material_textures', 'shiny_material_textures'):
                model[k][name] = model[k][made[sig]]
        else: made[sig] = name


def _put(f):
    """each motion's tracks, and the engine's own eye actions"""
    act = {}
    for name, t in f['mats'].items():
        if t.get('how') == 'veil':  # (which of its frames is which, wherever a motion is made longer)
            for i, v in t['moves'].items():
                f['parsed'][i].setdefault('_face', {})['*frame'] = (np.arange(len(v)), np.arange(len(v)), True)
        if 'T' not in t: continue
        for i, (u, v) in t['T'].items():
            fs = f['parsed'][i].setdefault('_face', {})
            fs[name] = (u, v, bool(t.get('cells')))
            fs['*frame'] = (np.arange(len(u)), np.arange(len(u)), True)
        i = next((i for i in (0, 1) if i in t['T']), None)
        z = tuple(float(q[0]) for q in t['T'][i]) if i is not None else tuple(t.get('zero') or (0.0, 0.0))
        e = _ends(t)
        act[name] = {'rest': z, 'half': z, 'shut': z}
        if e and t['B'][0] is not None and not any(f['parsed'][q].get('_no_blink') for q in (0, 1)
                                                   if q in f['parsed']):
            for k, fr in zip(('half', 'shut'), e):
                act[name][k] = (float(t['B'][0][fr]), float(t['B'][1][fr]))
                act[name]['moves'] = True
    f['act'] = act if any(a.get('moves') for a in act.values()) else None


def _taps(t, x, y):
    """a mask's red channel at places in turns, 0 to 1"""
    p = _px(t)[:, :, 0].astype(np.float32) / 255
    H, W = p.shape
    x, y = x * W - .5, y * H - .5
    i, j = np.floor(x).astype(int), np.floor(y).astype(int)
    a, b = x - i, y - j
    at = lambda q, r: p[r % H, q % W]
    return (at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b


def lamps(model, fs, folder, layout):
    """the eyes lit through opacity masks (the Paradox Iron Pokemon's): their picture in each state, painted as
    run_trinity._unlit_masks paints it, the iris at its own place"""
    import bntx, trinity
    f = model.get('_faces')
    if not f: return []
    done = []
    cache = {}
    def decode(n):
        if n not in cache:
            raw = fs.read(folder + ((layout['mdl'] + n) if layout else n)) if n else None
            if raw:
                x = bntx.textures(raw)[0]
                w, h, px = bntx.decode(x, 512)
                cache[n] = {'width': w, 'height': h, 'rgba': px, 'source': (x['width'], x['height'], x['format'])}
            else: cache[n] = None
        return cache[n]
    srgb = np.array([trinity.to_srgb(k / 4095) for k in range(4096)], np.uint8)
    for name in sorted(f['mats']):
        t = f['mats'][name]
        if t.get('how') != 'unlit': continue
        m = model['materials_raw'][name]
        mat = model['materials'].get(name)
        op, op1 = decode(m['maps'].get('OpacityMap')), decode(m['maps'].get('OpacityMap1'))
        key0 = (mat or {}).get('albedo')
        if not op or key0 not in model['texture_data']: continue
        t['rest'] = _rest(m, t)
        place = _home(mat['uv_transform'], _box(f['by'][name], mat['uv_transform']), (0, 0))
        W, H = op['width'], op['height']
        col = lambda p, v: v[slice(*_own(t, p))] if _own(t, p) else None
        fl = lambda p, d: float(m['floats'].get(p) if m['floats'].get(p) is not None else d)
        cols, rows = max(1, int(fl('FlipBookWidth', 1))), max(1, int(fl('FlipBookHeight', 1)))
        su, sv, tu, tv = place
        def value(p, v, d):
            c = col(p, v)
            return float(c[0]) if c is not None else fl(p, d)
        def paint(base, v):
            x, y = np.meshgrid((np.arange(W) + .5) / W, (np.arange(H) + .5) / H)
            u, w = (x - tu) / su, (y - tv) / sv
            c = col(PLACE, v)
            a = _turn(m, PLACE, tuple(c)) if c is not None else tuple(m['vec4'].get(PLACE) or (1, 1, 0, 0))
            k = int(round(value('FlipBookFrame', v, 0)))
            A = _taps(op, u * a[0] + a[2] + (k % cols) / cols, w * a[1] + a[3] + (k // cols) / rows)
            B = 0
            if op1:
                c = col('UVScaleOffset1', v)
                b = _turn(m, 'UVScaleOffset1', tuple(c)) if c is not None else tuple(m['vec4'].get('UVScaleOffset1')
                        or (1, 1, 0, 0))
                B = _taps(op1, u * b[0] + b[2], w * b[1] + b[3]) * min(1.0, value('LayerMaskScale1', v, 1.0))
            e = value('EmissionIntensity', v, 1.0)
            q = col('BaseColor', v)
            q = tuple(q) if q is not None else tuple(base['vec4'].get('BaseColor') or (1.0, 1.0, 1.0, 1.0))
            out = np.zeros((H, W, 4), np.uint8)
            for z in range(3):
                g = min(1.0, q[z] * max(1.0, e))
                out[:, :, z] = srgb[(np.clip((g + (1 - g) * .6 * B) * min(1.0, max(e, 0.0)), 0, 1) * 4095
                                     + .5).astype(int)]
            out[:, :, 3] = (np.maximum(A, B) * 255 + .5).astype(np.uint8)
            return out
        vals, long, where, blink = _distinct(t)
        waiting, near, weight = _some(vals, long)
        full = [paint(m, vals[k]) for k in waiting]
        z = 4
        P = np.stack([(p.astype(np.float32) * np.where(np.arange(4) < 3, p[:, :, 3:] / 255, 1)).reshape(H // z, z,
                        W // z, z, 4).mean((1, 3)) for p in full])
        cover = _cover(f['by'][name], place, W // z, H // z, (0, 0))
        got = _stacked(P, cover, weight, W, H, _box(f['by'][name], place), where, near, 8)
        if got is None: continue
        keep, which, _left, win, grid = got
        new = 'face_' + name
        rare = model['rare_materials_raw'].get(name) or m
        own = lambda x: tuple((x['vec4'].get('BaseColor') or (1, 1, 1))[:3])
        for tag, base, data, keys in (('', m, 'texture_data', 'material_textures'),
                                      ('_rare', rare, 'shiny_texture_data', 'shiny_material_textures')):
            if tag and data not in model: continue
            px = _sheet([full[q] if base is m or own(base) == own(m) else paint(base, vals[waiting[q]]) for q in keep],
                        win, grid, (0, 0))
            old = model['texture_data'][key0]
            model[data][new] = dict(old, name=new + tag, width=px.shape[1], height=px.shape[0], rgba=px.tobytes(),
                                    source=(px.shape[1], px.shape[0]) + tuple(op['source'][2:]))
            model.setdefault(keys, {})[name] = new
        mat['albedo'] = new
        mat['uv_transform'] = _moved(place, win, grid, W, H)
        mat['wrap'] = (1, 1)
        _tracks(t, where, blink, lambda s: which[near[s]], len(keep), win, grid)
        t['how'] = 'stack'
        done.append(name)
    if done:
        _share(model, f)
        for name in f['mats']:
            if f['mats'][name].get('how') == 'stack' and name in model['materials'] and _unlit(
                    model['materials_raw'][name]):
                model['materials'][name]['albedo'] = model['material_textures'][name]
        _put(f)
    return done


# ---- lids ----
def _moving(tracks):
    return any(len(set(round(v, 4) for _f, v, _s in t)) > 1 for t in tracks if t)


def _pose(tr, f, rest):
    """a bone's scale, rotation and translation (nine numbers) at a frame of its tracks"""
    return [tr[c][min(f, len(tr[c]) - 1)][1] if tr[c] else rest[c] for c in range(9)]


def _off(a, b):
    """how far two poses of a bone are apart, a lid's usual way as the unit"""
    from legs_fix import _q_from_euler
    d = min(1.0, abs(sum(x * y for x, y in zip(_q_from_euler(a[3:6]), _q_from_euler(b[3:6])))))
    return 2 * math.acos(d) / .35 + math.dist(a[6:9], b[6:9]) / .5 + math.dist(a[:3], b[:3]) / .3


def _side(bone): return bone[0].lower() if bone[:1].lower() in ('l', 'r') else ''


def _toward(b, h):
    """the pose b with its turn written the way nearest to h's"""
    best = None
    for q in ((b[3], b[4], b[5]), (b[3] + math.pi, math.pi - b[4], b[5] + math.pi)):
        q = [x + 2 * math.pi * round((y - x) / (2 * math.pi)) for x, y in zip(q, h[3:6])]
        d = sum((x - y) ** 2 for x, y in zip(q, h[3:6]))
        if best is None or d < best[0]: best = (d, q)
    return list(b[:3]) + best[1] + list(b[6:9])


def lids(old, bind):
    """skinbake.apply_eyes_moving (its blink in the idle, its shut eyes in the faint), and then: where an idle or a
    faint holds the lids off eye01's open place (Hypno's and Cosmog's shut eyes, Throh's scowl), they stay as the game
    holds them, and an idle's blink shuts them from there. bind: the skeleton's own poses, for lids a motion does not
    name"""
    def apply_eyes_moving(motions, eye):
        tr = {n: b['tracks'] for n, b in eye['bones'].items() if _moving(b['tracks'])}
        every = [(k, m) for k in ('idle', 'faint') for _n, m in motions.get(k, [])]
        was = {id(m): {n: m['bones'].get(n) for n in tr} for _k, m in every}
        say = old(motions, eye)
        if not tr: return say
        n_eye = eye['frames'] + 1
        dev = [sum(abs(t[min(f, len(t) - 1)][1] - t[0][1]) for x in tr.values() for t in x if t)
               for f in range(n_eye)]
        closed = max(range(n_eye), key=lambda f: dev[f])
        base = {n: list(bind.get(n) or (1.0, 1.0, 1.0) + (0.0,) * 6) for n in tr}
        first = {n: _pose(x, 0, base[n]) for n, x in tr.items()}
        shut = {n: _pose(x, closed, base[n]) for n, x in tr.items()}
        full = {n: _off(first[n], shut[n]) for n in tr}
        for kind, m in every:
            own = was[id(m)]
            mine = [n for n in tr if own[n] and _moving(own[n]['tracks'])]
            still = [n for n in tr if n not in mine]
            hold = {n: _pose(own[n]['tracks'], 0, base[n]) if own[n] else base[n] for n in still}
            if kind == 'idle' and mine:
                free = sum(full[n] for n in mine if max(_off(_pose(own[n]['tracks'], f, base[n]),
                                                             _pose(own[n]['tracks'], 0, base[n]))
                                                        for f in range(int(m['frames']) + 1)) >= .5 * full[n])
                if free >= .25 * sum(full.values()): m['_own_lids'] = True
                else:  # (lids that only sway, Shellder's: the blink plays over them, as in the games)
                    start = _start(m, n_eye)
                    for n in mine:
                        o = own[n]['tracks']
                        new = [[] for _ in range(9)]
                        for k in range(int(m['frames']) + 1):
                            w = dev[k - start] / dev[closed] if start <= k < start + n_eye else 0.0
                            h = _pose(o, k, base[n])
                            b = _toward(shut[n], h) if w else h
                            for c in range(9):
                                if tr[n][c] or o[c]:
                                    new[c].append((k, h[c] + (b[c] - h[c]) * w, 0.0))
                        m['bones'][n] = dict(own[n], tracks=new)
            for side in {_side(n) for n in still}:
                group = [n for n in still if _side(n) == side]
                way = sum(full[n] for n in group)
                if way < .02 or sum(_off(first[n], hold[n]) for n in group) < HELD * way: continue
                for n in group:
                    if kind == 'faint':
                        if own[n]: m['bones'][n] = own[n]
                        else: m['bones'].pop(n, None)
                        continue
                    h = hold[n]
                    b = _toward(shut[n], h)
                    start = _start(m, n_eye)
                    new = [[] for _ in range(9)]
                    for k in range(int(m['frames']) + 1):
                        w = dev[k - start] / dev[closed] if start <= k < start + n_eye else 0.0
                        for c in range(9):
                            if tr[n][c] or (own[n] and own[n]['tracks'][c]):
                                new[c].append((k, h[c] + (b[c] - h[c]) * w, 0.0))
                    m['bones'][n] = {'is_axis_angle': False, 'tracks': new}
        for kind, m in every:
            if kind != 'faint' or not any(m['bones'].get(n) is not was[id(m)][n] for n in tr):
                continue
            def back(mot, own=was[id(m)]):  # (for _faint_lids: the lids as the game's own clip has them)
                mot['bones'] = dict(mot['bones'])
                for n in tr:
                    if own[n]: mot['bones'][n] = own[n]
                    else: mot['bones'].pop(n, None)
            m['_lids_back'] = back
        return say
    return apply_eyes_moving


# ---- parts ----
def _eye01(src):
    """the name of the model's blink motion, as trinity.load picks it"""
    fs, folder, layout, mid = src
    for p in BLINKS:
        try:
            if fs.read(folder + (layout['anm'] if layout else '') + '%s_%s000_eye01.tranm' % (mid, p)):
                return p + '000_eye01'
        except Exception: pass


def part_blinks(model, read, st):
    """the parts eye01 swaps (shut lashes for open ones) swapped in the idle's blink too. st: parts._states' list,
    written into. {part: shown at rest} of those that changed"""
    import switch2pkx as S, parts
    n = CTX.get('src') and _eye01(CTX['src'])
    got = parts._clips(read, [n]).get(n) if n else None
    out = {}
    if not st or not got: return out
    parsed, _s, used = S._motions(model)
    idles = {id(parsed[i]) for i in used if i in S.C.IDLE_SLOTS}
    swap = {p: list(a) for p, a in got[0].items() if len(set(a)) > 1}
    for mot, arr in st:
        if id(mot) not in idles: continue
        known = {p: a for p, a in swap.items() if p in arr}
        if any(len(set(arr[p])) > 1 for p in known):
            mot['_own_parts'] = True
            continue
        if mot.get('_own_lids'): continue
        start = _start(mot, got[1])
        for p, a in known.items():
            now = arr[p][0]
            if now not in (a[0], a[-1]): continue  # (Beldum's idle shows its shut eye always, behind the open one)
            if a[0] != now and a[1] == now: a = [now] + a[1:]
            new = [a[k - start] if start <= k < start + len(a) else x for k, x in enumerate(arr[p])]
            if new != arr[p]:
                arr[p] = new
                out[p] = now
    return out


def _at_rest(model, swapped, part_of, texture_of):
    """after parts.attach: a part only the blink shows is still one the idle hides (it adds no shade to the skin it
    shares)"""
    import parts
    fix = [m for m in model['meshes'] if m.get('_appear') and m.get('_idle') and swapped.get(part_of(m)) is False]
    for m in fix: m['_idle'] = False
    if not fix: return
    shown = {}
    for m in model['meshes']:
        if not m.get('skip') and (not m.get('_appear') or m['_idle']):
            shown.setdefault(texture_of(m), set()).update(parts._cells(m))
    for m in fix:
        own = shown.get(texture_of(m))
        c = parts._cells(m)
        if own and c and sum(1 for x in c if x in own) >= .8 * len(c): m['skip'] = True


def install():
    import trinity, switch2pkx as S, skinbake as SB, legs_fix, bake3, run_trinity, parts
    C = S.C
    # the materials' own values, before the idle's are put over them
    idle, turned = bake3.apply_idle, bake3._turned
    def keep(mats):
        for m in mats.values():
            if '_raw4' not in m: m['_raw4'], m['_rawf'] = dict(m['vec4']), dict(m['floats'])
    def apply_idle(mats, *a, **k):
        keep(mats)
        return idle(mats, *a, **k)
    def _turned(mats):
        keep(mats)
        return turned(mats)
    bake3.apply_idle, bake3._turned = apply_idle, _turned
    # the lids
    bind = {}
    skeleton = trinity.read_skeleton
    def read_skeleton(data):
        out = skeleton(data)
        bind.clear()
        bind.update({b['name']: tuple(b['scale']) + tuple(b['rotation']) + tuple(b['translation']) for b in out[0]})
        return out
    trinity.read_skeleton = read_skeleton
    old = SB.apply_eyes_moving
    SB.apply_eyes_moving = lids(old, bind)
    if trinity.apply_eyes is old: trinity.apply_eyes = SB.apply_eyes_moving
    # the parts a blink swaps
    states, attach = parts._states, parts.attach
    def blinking(model, read):
        st = states(model, read)
        if CTX.get('src'): CTX['swap'] = part_blinks(model, read, st)
        return st
    def attached(model, read, part_of, texture_of):
        CTX.pop('swap', None)
        attach(model, read, part_of, texture_of)
        swap = CTX.pop('swap', None)
        if swap: _at_rest(model, swap, part_of, texture_of)
    parts._states, parts.attach = blinking, attached
    # what the motions move
    load = trinity.load
    def load_faces(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, *a, **k):
        CTX['src'] = (fs, folder, layout, model_id)
        model = load(fs, folder, model_id, max_texture, motion_names, layout, *a, **k)
        try: f = study(model, (fs, folder, layout, model_id))
        finally: CTX.pop('src', None)
        if f: model['_faces'] = f
        return model
    trinity.load = load_faces
    through = run_trinity.see_through
    def see_through(model, fs, folder, layout=None):
        out = through(model, fs, folder, layout)
        return list(out or []) + lamps(model, fs, folder, layout)
    run_trinity.see_through = see_through
    # the pictures, once the skins are baked
    bake = SB.bake_model
    def bake_model(model, read_map, log=None):
        out = bake(model, read_map, log)
        dress(model, read_map)
        return out
    SB.bake_model = bake_model
    materials = run_trinity.materials
    def placed(raw, keys):
        out = materials(raw, keys)
        for name, m in raw.items():
            if m.get('_face_wrap'): out[name]['wrap'] = m['_face_wrap']
            if m.get('_face_place'): out[name]['uv_transform'] = m['_face_place']
        return out
    run_trinity.materials = placed
    # the tracks
    sample = C._sample_animations
    def sampled(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable, hit_motion=None):
        legs_fix.LAST.pop('timeline', None)
        usual = C.TOLERANCE['location']
        ys = [v[1] for _mn, _mat, f in geometry for v in f['vertices']] or [0.0, 1.0]
        tall = max(ys) - min(ys)
        if tall < TINY: C.TOLERANCE['location'] = min(usual, tall * FINE)
        try:
            out = sample(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable,
                         hit_motion=hit_motion)
        finally: C.TOLERANCE['location'] = usual
        _s, tracks, lengths, lines = out
        again = legs_fix.LAST.get('timeline')
        ids = {}
        for i in used:
            face = parsed[i].get('_face')
            if not face: continue
            line = again if again is not None and i == hit_motion else lines[i]
            made = {}
            for mn, mat, f in geometry:
                if mat not in face: continue
                if mat not in made:
                    u, v, cells = face[mat]
                    made[mat] = (_keys(C, u, line, cells), _keys(C, v, line, cells))
                ids[f['id']] = mat
                move = C.IRTextureUVTrack(texture_index=0, translation_u=list(made[mat][0]),
                                          translation_v=list(made[mat][1]))
                tracks.setdefault(i, []).append(C.IRMaterialTrack(
                    material_mesh_name=f['id'], alpha=[], loop=i in C.IDLE_SLOTS, texture_uv_tracks=[move]))
        if CTX.get('f') is not None: CTX['f']['ids'] = ids
        return out
    C._sample_animations = sampled
    # the engine's own three eye actions: falling asleep, waking, a blink
    build = S.build
    def build_faces(model, *a, **k):
        CTX.clear()
        CTX['f'] = model.get('_faces')
        try: return build(model, *a, **k)
        finally: CTX.clear()
    S.build = build_faces
    ir_model, package = S.IRModel, S.package_output
    def with_actions(name, bones, meshes, bone_animations, **kw):
        f = CTX.get('f') or {}
        act = f.get('act')
        ids = {i: m for i, m in (f.get('ids') or {}).items() if act and m in act}
        if act and ids and bones:
            b0 = bones[0]
            refs = []
            sets = list(bone_animations)
            for k, action in enumerate(C.EYE_ACTIONS):
                last = action[-1][0]
                at = lambda m, s: act[m]['half' if s == C.HALF_SHUT else 'shut' if s == C.SHUT else 'rest']
                hold = lambda rest: [[C.IRKeyframe(frame=float(q), value=float(x),
                                                   interpolation=C.Interpolation.LINEAR) for q in (0, last)]
                                     for x in rest]
                still = C.IRBoneTrack(bone_name=b0.name, bone_index=0, rotation=hold(b0.rotation),
                                      location=hold(b0.position), scale=hold(b0.scale),
                                      rest_local_matrix=b0.local_matrix, rest_rotation=b0.rotation,
                                      rest_position=b0.position, rest_scale=b0.scale, end_frame=float(last))
                refs.append(len(sets))
                sets.append(S.IRBoneAnimationSet(name='%s_%s' % (name, ('sleep', 'wake', 'blink')[k]),
                                                 tracks=[still], loop=False,
                                                 material_tracks=[ C.IRMaterialTrack(material_mesh_name=i, alpha=[],
                                    loop=False, texture_uv_tracks=[C.IRTextureUVTrack(texture_index=0,
                                    translation_u=C._uv_keys([(q, at(m, s)[0]) for q, s in action]),
                                    translation_v=C._uv_keys([(q, at(m, s)[1]) for q, s in action]))])
                                for i, m in ids.items()]))
            CTX['refs'] = refs
            bone_animations = sets
        return ir_model(name=name, bones=bones, meshes=meshes, bone_animations=bone_animations, **kw)
    def packed(dat, fname, a, log_, shiny_params=None, pkx_header=None):
        if CTX.get('refs') and pkx_header is not None:
            pkx_header.colo_part_anim_refs = list(CTX['refs'])
        return package(dat, fname, a, log_, shiny_params=shiny_params, pkx_header=pkx_header)
    S.IRModel, S.package_output = with_actions, packed
    pair = S.convert_pair
    def convert_pair(model, shiny_textures, name, out_dir, *a, **k):
        model, shiny_textures = veiled(model, shiny_textures)
        return pair(model, shiny_textures, name, out_dir, *a, **k)
    S.convert_pair = convert_pair
