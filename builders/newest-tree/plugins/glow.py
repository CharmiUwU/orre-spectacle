"""The body lights the newer games (Scarlet, Legends: Arceus, Legends: Z-A) turn on, off or pulse during battle motions.

Pikachu's cheeks, Zekrom's tail, Miraidon's stripes, the lures of Chinchou and Lanturn that go out in a faint. The baked skin
holds what the battle idle shows and stays as it is. install() adds, only to models whose motions change it:
  - after a model is read: every material value its battle motions move (the .tracm files), at 30 values a second;
  - before it is written: for each material whose picture visibly changes, the changed picture baked the same way as the
    skin (normal and shiny each their own), and only its difference from the skin put into a small picture, drawn as a
    second pass over just the triangles that change: same points, same bones, no depth written, after the solid parts;
  - in the motions: that pass's strength, frame by frame, through the material's alpha track (value 0 shown, 1/255 hidden).
A light that only adds is added to the body (4 bits a texel, smooth); one that takes a colour's place, goes out or drowns
the shade is laid over it: each pass is measured against the game's look in full light and in shade. A light that runs along
the skin (bands in Aurorus's sails, up Xerneas's antlers) is a pass whose own mask slides. A pass must be worth its triangles
(COST). Without any extra triangles:
  - a part that fades in by its own alpha (Xerneas's and Zygarde's fields, Mimikyu's claws), of which the idle shows nothing,
    is baked at its strongest, and its own alpha driven;
  - a part only some motions show is baked as it looks there, not as the idle leaves it;
  - a flame, smoke or bolt whose picture slides (UVScaleOffset) slides by texture tracks;
  - a flame that only stands out in an attack (Blaziken's wrists, Greavard's candle) gets its height there;
  - a part that is all light (the Iron Pokemon's panels, the faces cut into Pumpkaboo and Gourgeist) shines by itself instead
    of darkening where it turns from the light.
"""
import bisect
import math

import numpy as np

import expr

# (a change nobody sees: under SEEN of full brightness on under AREA of the body; one over STRONG counts from a
#  quarter of that share)
SEEN, AREA, STRONG = 0.06, 0.01, 0.30
MAX_PASSES = 3
# (a pass lies this share of the body's size in front of the skin it lights: strips turn a triangle's corners about,
#  so the very same points could still come out a hair behind)
LIFT = 0.0008
SMALL = 128  # (the size at which the motions' states are compared)
COST = 0.045  # (a pass's visible change, over the body, against its share of the body's triangles)
FIRST = 0.03  # (the same for the first pass of a material: without it its light does not show at all)
KEEP = 0.045  # (a triangle is drawn again where a pass changes it by more than this)
AGAIN = 0.025  # (the same for a second or third pass over the same skin, as a mean over all the motions)
LEAST = 0.0006  # (the least visible change, over the body, any pass brings)
# (a material's first pass may be a small one, Pawmo's cheeks or one more of Regigigas's dots: from this share of the
#  body, or this share strongly, this visible change; and free of the cost rule up to this share of the triangles)
SPOT = (.003, .0004, .00025, .06)
PUMPKINS = ('pm0735', 'pm0736')
# (Cresselia's veils: as large as the source's own picture, or their fine rings are gone while they light up)
FINE = {('pm0488_00_00', 'eff_body_c'): 256}
# (how much of a step of alpha is let go: .5 on those veils, or a clear hem that hardly changes got a whole step of
#  its own dark grey)
EDGE = [.05]
# (Iron Treads, Hands, Jugulis, Valiant, Leaves, Boulder, whose coloured panels go dark in the faint: the dark lay
#  over the bright colour as a cover of six sevenths and of seven, each rounded its own way, so a panel had two tones,
#  purple and olive, in squares. There a cover of a half or more is whole: one tone, in the finer colours of a texel
#  without clearness)
PANELS = {'pm1090_00_00', 'pm1093_00_00', 'pm1094_00_00', 'pm1097_00_00', 'pm1091_00_00', 'pm1129_00_00'}
WHOLE = [False]
# (Iron Leaves, Aurorus, Pyroar f: whose lights the skin came through where a joint bends far)
HELD = {'pm1091_00_00', 'pm0740_00_00', 'pm0705_01_00'}
# (Heat Rotom has one outline for its door shut and one for it open, which the game's clips show from the first few
#  degrees on: the bends of that one round the handle cross the window as a thin red line. It is shown only once the
#  door stands open by so many degrees)
DOOR = {'pm0479_12_00': ('feeler_a', 'aura_a', 'aura_b', 15.)}
# (Minior's core: four materials are one skin whose light moves as one. Each gets the same two passes, drawn the same
#  way, or the marks stand out as squares)
ONE_SKIN = {'pm0824_12_00'}
LAMP = 0.08  # (a material this far from the game in shade, and three times nearer when it shines by itself, does)
SHADE = 0.62  # (how bright the engine draws a skin turned from its light: a pass must come out right there too)
WATCH = {'names': set(), 'ctx': None}  # (the materials whose bake is kept, and what is kept of it)
LAMPS = {}  # ({material: how far from the game it is in shade})

FLOATS = ('EmissionIntensity', 'LayerMaskScale', 'FresnelAlpha')
VECS = ('EmissionColor', 'BaseColor')
PLACES = ('UVScaleOffset5', 'UVScaleOffsetLayerMask')
SLIDE = 'UVScaleOffset'
FIFTH = ('UVScaleOffset5', 'LayerMaskScale5', 'BaseColorLayer5', 'EmissionColorLayer5', 'EmissionIntensityLayer5')
NOT_BODY = ('eye', 'mouth')
MAPS = ('BaseColorMap', 'LayerMaskMap', 'NormalMap', 'AOMap', 'OcclusionMap', 'EmissionColorMap', 'BaseColorMap1',
        'OpacityMap1', 'NormalMap1', 'HighlightMaskMap')


def _relevant(p):
    return p.startswith(FLOATS) or p.startswith(VECS) or p in PLACES


def _face(name, m):
    import bake3
    n = name.lower()
    return any(x in n for x in NOT_BODY) or bake3.is_eye(m) or (m.get('_model'), name) in expr.FACES


def _dot(name, m):
    """an eye by its shader alone, a part of the body by its place: Regigigas's dots, Flutter Mane's beads"""
    import bake3
    return (bake3.is_eye(m) and not any(x in name.lower() for x in NOT_BODY)
            and (m.get('_model'), name) not in expr.FACES)


def _mine(name, m, tracks, read=None):
    """whether a material's lights are carried here. Those of a face go with expr, which bakes them into the face's
    own pictures (read: what it has put on the model). Only a _dot whose light changes and whose picture stays is one
    here too: baked into the skin its light would be shaded like skin. (Spiritomb's face, where only a layer grows
    stronger, stays there.)"""
    if not _face(name, m): return True
    if name not in ((read or {}).get('mats') or ()) or not _dot(name, m): return False
    moved = lambda what: any(p.startswith(what) and any(c and max(k[1] for k in c) - min(k[1] for k in c) > .02
                                                        for c in ch) for t in tracks for p, ch in t.items())
    return moved(('EmissionIntensity', 'EmissionColor')) and not moved(('UVScaleOffset', 'UVRotation', 'FlipBook'))


# ---- what the motions do to the materials ----
def _tracks(d):
    """what mattracks.tracks reads, and with every key whether it goes to the next in a straight line (1) or holds its
    value (0)"""
    from fb import T
    r = T.root(d)
    cfg = r.table(0)
    out = {}
    def keys(k):
        return sorted(((z.sc(0, 'f', 0.0), z.sc(1, 'f', 0.0), z.sc(4, 'I', 0)) for z in k.vtables(0)),
                      key=lambda z: z[0]) if k is not None and k.has(0) else []
    for t in r.vtables(1):
        x = t.table(4) if t.has(4) else None
        if x is None or not x.has(2): continue
        for m in x.vtables(2):
            for q in (m.vtables(1) if m.has(1) else []):  # (single numbers)
                try: out.setdefault(m.str(0), {})[q.str(0)] = [keys(q.table(1))]
                except Exception: pass
            for q in (m.vtables(2) if m.has(2) else []):
                c = q.table(1)
                out.setdefault(m.str(0), {})[q.str(0)] = [keys(c.table(k) if c is not None and c.has(k) else None)
                                                          for k in range(4)]
    return out, cfg.sc(1, 'I') or 1, cfg.sc(2, 'I') or 30


def _clip(fs, folder, layout, mid, n):
    try: d = fs.read(folder + (layout['anm'] if layout else '') + '%s_%s.tracm' % (mid, n))
    except Exception: d = None
    if not d: return None
    tr, frames, fps = _tracks(d)
    step = fps / 30.0
    return tr, frames, step, max(1, int((frames - 1) / step) + 1)


def _turn(m, p, c):
    """a placement as bake3._turned leaves it"""
    import bake3
    if p == 'UVScaleOffset' and bake3.params(m).get('UVTransformMode') == 'T':
        c = (1.0, 1.0) + tuple(c[2:])
    e = m['vec4'].get('UVCenter' + (p[13:] or '0')) or (0.0, 0.0)
    a, b = c[0] or 1.0, c[1] or 1.0
    return (c[0], c[1], (-c[2] - e[0]) * a + e[0], (c[3] - e[1]) * b + e[1])


def _unturn(m, p, v):
    e = m['vec4'].get('UVCenter' + (p[13:] or '0')) or (0.0, 0.0)
    a, b = v[0] or 1.0, v[1] or 1.0
    return (v[0], v[1], -((v[2] - e[0]) / a + e[0]), (v[3] - e[1]) / b + e[1])


def _at(ch, frames, default):
    """a channel's values at the frames"""
    if not ch: return [default] * len(frames)
    F = [k[0] for k in ch]
    out = []
    i = 0
    for f in frames:
        while i + 1 < len(F) and F[i + 1] <= f: i += 1
        if f < F[0]:
            out.append(ch[0][1])
            continue
        if i >= len(ch) - 1:
            out.append(ch[-1][1])
            continue
        (a, x, line), (b, y, _l) = ch[i], ch[i + 1]
        out.append(x if not line and b > a else x + (y - x) * (f - a) / (b - a) if b > a else y)
    return out


def _breaks(ch, frames):
    """after which of the frames a channel jumps: a held value gives way to another before the next frame"""
    out = np.zeros(len(frames), bool)
    for (_a, x, line), (b, y, _l) in zip(ch or (), (ch or ())[1:]):
        if not line and x != y:
            j = bisect.bisect_left(frames, b) - 1
            if j >= 0: out[j] = True
    return out


def moves(model, src):
    """(gather, used): gather(want) gives {material: {'params': [(name, rest as a tuple)], 'values': {motion index:
    array frames x channels}, 'rest', 'far'}} of the parameters want(name) picks, only what moves, beside the model's
    own (idle) values"""
    import switch2pkx as S, bake3
    fs, folder, layout, mid = src
    parsed, _slots, used = S._motions(model)
    names = {id(m): n for lst in model['motions'].values() for n, m in lst}
    used = [i for i in used if id(parsed[i]) in names]
    raw = model.get('materials_raw') or {}
    clips = {}
    for i in used:
        for c in names[id(parsed[i])].split('+'):
            if c not in clips: clips[c] = _clip(fs, folder, layout, mid, c)
    inside = {x for c in clips.values() if c for x in c[0]}

    ours = {}
    def take(name, mat):
        if name not in ours:
            ours[name] = _mine(name, raw[name], [c[0].get(mat) or {} for c in clips.values() if c],
                               model.get('_faces'))
        return ours[name]

    def gather(want, least=.02):
        keys, out = {}, {}
        for c in clips.values():
            for mat, ps in (c[0] if c else {}).items():
                for name in (mat, mat + '_part'):
                    if name in raw and take(name, mat):
                        for p, ch in ps.items():
                            if want(p) and any(ch): keys.setdefault(name, {}).setdefault(p, len(ch))
        for name, ps in keys.items():
            m = raw[name]
            own = name[:-5] if name.endswith('_part') and name not in inside else name
            hold = bake3.HOLD.get((mid, own)) or {}
            params = []
            for p, n in sorted(ps.items()):
                if n == 1:
                    r = m['floats'].get(p)
                    if r is None: r = 1.0 if p.startswith('LayerMaskScale') else 0.0
                    params.append((p, (float(r),)))
                else:
                    r = m['vec4'].get(p)
                    if r is None: continue
                    params.append((p, tuple(_unturn(m, p, r)) if p in PLACES or p == SLIDE else tuple(r)))
            values, jumps = {}, {}
            for i in used:
                total = int(parsed[i]['frames']) + 1
                cs = names[id(parsed[i])].split('+')
                known = sum(clips[c][3] for c in cs if clips[c])
                lost = sum(1 for c in cs if not clips[c])
                cuts = []
                gap = max(1, (total - known) // lost) if lost else 0
                rows = []
                for c in cs:
                    t = clips[c]
                    k = t[3] if t else gap
                    tr = (t[0].get(own) or {}) if t else {}
                    block = np.zeros((k, sum(len(r) for _p, r in params)))
                    cut = np.zeros(block.shape, bool)
                    at = 0
                    for p, r in params:
                        ch = tr.get(p)
                        for q in range(len(r)):
                            keyed = ch[q] if ch and q < len(ch) else None
                            if keyed:
                                F = [min(t[1] - 1, f * t[2]) for f in range(k)]
                                block[:, at] = _at(keyed, F, r[q])
                                cut[:, at] = _breaks(keyed, F)
                            else: block[:, at] = r[q]
                            at += 1
                    rows.append(block)
                    cuts.append(cut)
                a = np.concatenate(rows) if rows else np.zeros((0, 0))
                z = np.concatenate(cuts) if cuts else np.zeros((0, 0), bool)
                if len(a) < total:
                    z = np.concatenate([z, np.zeros((total - len(a), z.shape[1]), bool)])
                    a = np.concatenate([a, np.repeat(a[-1:], total - len(a), 0)])
                values[i] = a[:total]
                jumps[i] = z[:total]
            at = 0
            # (a light bake3 holds on, or at another strength, though the battle idle has it lower)
            for p, r in params:
                if p in hold and len(r) == 1:
                    own_rest = float(np.mean(values[0][:, at])) if 0 in values else 0.0
                    for i in values:
                        values[i][:, at] = _held(values[i][:, at], own_rest, float(hold[p]))
                at += len(r)
            c = _curve(params, values, jumps)
            if c and (c['far'] > least).any(): out[name] = c
        return out
    return gather, used


def _held(v, rest, held):
    """a light's strengths where bake3 holds its resting level at another value: as much weaker as the game has it,
    and in an attack stronger by two fifths of what the game adds (Coalossal's coals: 0.3-0.5 while it stands, 1 in
    attacks, out in the faint); a light the game has off while it stands stays on (Magnezone's magnets)"""
    if rest < .05 * max(held, 1e-6): return np.maximum(v, held)
    x = v / rest
    return held * np.where(x < 1, x, 1 + (x - 1) * .4)


def _curve(params, values, jumps=None):
    rest = np.array([x for _p, r in params for x in r])
    every = np.concatenate(list(values.values())) if values else np.zeros((0, len(rest)))
    return {'params': params, 'rest': rest, 'values': values, 'jumps': jumps,
            'far': np.abs(every - rest).max(0)} if len(every) else None


def _at_rest(model, name):
    """whether anything of the material is drawn while the model stands"""
    return any(bool(me.get('_idle')) if me.get('_appear') else not me.get('skip') for me in model['meshes']
               if me['material'] == name and me['triangles'])


def _shown(model, name, parsed, i, n):
    """the frames of a motion that show any of the material's meshes"""
    out = np.zeros(n, bool)
    for me in model['meshes']:
        if me['material'] != name or not me['triangles'] or (me.get('skip') and not me.get('_appear')):
            continue
        v = (parsed[i].get('visibility') or {}).get(me['name']) if me['name'] in (model.get('_hideable')
                or ()) else None
        if v is None: out[:] = True
        else: out |= np.array([bool(v[min(f, len(v) - 1)]) for f in range(n)])
    return out


def _rebase(model, name, c, row):
    """the material held at the values row from now on: what the bake sees as its rest"""
    n, r = model['materials_raw'][name], model['rare_materials_raw'].get(name)
    before = dict(n, floats=dict(n['floats']), vec4=dict(n['vec4']))
    for m, base in ((n, None), (r, before)):
        if m is None or (m is n and base is not None): continue
        x = _state(m, base, c['params'], row)
        m['floats'].update(x['floats'])
        m['vec4'].update(x['vec4'])
    at, params = 0, []
    for p, q in c['params']:
        params.append((p, tuple(float(x) for x in row[at:at + len(q)])))
        at += len(q)
    return _curve(params, c['values'], c.get('jumps'))


def plan(model, src):
    """what is to be done for this model, None when nothing of its body moves: light {material: curve} for the passes,
    fade {material: {motion: strength}} for its own alpha, slide {material: {motion: offsets}} for its picture, both
    {material: curve} the light and the slide together. Raw materials and meshes are set to what is to be baked"""
    import switch2pkx as S, bake3
    gather, used = moves(model, src)
    parsed = S._motions(model)[0]
    raw = model.get('materials_raw') or {}
    light, slide = gather(_relevant), gather(lambda p: p == SLIDE)
    tall = gather(lambda p: p == 'DisplacementHeight')
    did = False
    for name in list(tall):
        if _raised(model, name, tall[name], parsed, src): did = True
    fade = {}
    for name in sorted(light):
        c = light[name]
        m = raw[name]
        kind = bake3.opacity(m)[0]
        at, al, em = 0, None, []
        for p, r in c['params']:
            if p == 'BaseColor' and len(r) == 4: al = at + 3
            if p.startswith('EmissionIntensity'): em.append(at)
            at += len(r)
        if al is not None and c['far'][al] > .02 and kind in ('straight', 'pre', 'add'):
            every = np.concatenate([v[_shown(model, name, parsed, i, len(v))] if not _at_rest(model, name) else v
                                    for i, v in c['values'].items()])
            if not len(every):
                del light[name]
                continue
            glow = every[:, em].sum(1) if em and kind == 'add' and c['far'][em].max() > .02 else np.ones(len(every))
            best = int(np.argmax(every[:, al] * glow))
            top = every[best]
            f = {}
            for i, v in c['values'].items():
                k = v[:, al] / max(top[al], 1e-3)
                if em and kind == 'add' and c['far'][em].max() > .02:
                    k = k * v[:, em].sum(1) / max(top[em].sum(), 1e-3)
                f[i] = np.clip(k, 0, 1)
            _rebase(model, name, c, top)
            fade[name] = f
            del light[name]
            continue
        if not _at_rest(model, name):
            rows = [v[_shown(model, name, parsed, i, len(v))] for i, v in c['values'].items()]
            rows = np.concatenate(rows) if rows else np.zeros((0, 1))
            if not len(rows):
                del light[name]
                continue
            pick = rows[::max(1, len(rows) // 300)]
            far = np.maximum(np.abs(rows - rows[0]).max(0), 1e-6)
            far[far < .02] = 1e9
            row = pick[int(np.argmin([(np.abs(pick - q) / far).sum() for q in pick]))]
            for i in c['values']:  # (what it does while nobody sees it does not count)
                v = c['values'][i].copy()
                s = _shown(model, name, parsed, i, len(v))
                v[~s] = row
                c['values'][i] = v
            c = _rebase(model, name, c, row)
            did = True
            if (c['far'] > .02).any(): light[name] = c
            else: del light[name]
    both = {}
    S_ = {}
    J_ = {}
    for name in sorted(slide):
        m = raw[name]
        hidden = not _at_rest(model, name)
        if hidden:
            # (relief and shade that stay where they are while the picture slides: left out of a part no still look
            #  shows)
            for ms in (raw, model['rare_materials_raw']):
                x = ms.get(name)
                if x and bake3.shader(x) != 'Unlit':
                    x['maps'] = {k: v for k, v in x['maps'].items()
                                 if k not in ('AOMap', 'OcclusionMap', 'NormalMap')}
        S_[name] = _offsets(m, slide[name])
        J_[name] = {i: z[:, 2:4] for i, z in (slide[name].get('jumps') or {}).items()}
        if max(float(np.abs(d).max()) for d in S_[name].values()) < .002:
            # (whole turns only)
            del S_[name]
            continue
        if name in light or not hidden:
            both[name] = gather(lambda p: _relevant(p) or p == SLIDE).get(name)
    if not (light or fade or S_ or did): return None
    return {'curves': light, 'fade': fade, 'slide': S_, 'jump': J_, 'both': both, 'ctx': {}}


def _offsets(m, c, p=SLIDE, of='BaseColorMap'):
    """how far each motion moves the picture from its place, in the picture: whole turns taken out of its jumps, so a
    repeating picture goes on and on"""
    wraps = (m.get('_wraps') or {}).get(of) or (m.get('_wrap') if of == 'BaseColorMap' else None) or (0, 0)
    rest = _turn(m, p, tuple(c['rest']))
    out = {}
    for i, v in c['values'].items():
        d = np.array([_turn(m, p, tuple(r)) for r in v])[:, 2:4] - np.array(rest[2:4])
        for k in (0, 1):
            if wraps[k] == 1: continue
            n = 2.0 if wraps[k] == 2 else 1.0
            d[:, k] -= np.round(d[0, k] / n) * n
            j = np.diff(d[:, k])
            d[1:, k] -= np.cumsum(np.where(np.abs(j) > .5 * n + 1e-6, np.round(j / n) * n, 0.0))
        out[i] = d
    return out


def _raised(model, name, c, parsed, src):
    """a flame the idle hides and whose height only an attack gives it: raised as it is. One that burns in the idle
    already is left alone: there the game makes it flicker by sliding the height picture, and one frozen copy of that
    is a dent"""
    import bake3
    m = model['materials_raw'][name]
    h0 = float(c['rest'][0])
    top = max(float(v.max()) for v in c['values'].values())
    fs, folder, layout, _mid = src
    if top - h0 < .02 or h0 > .5 * top or bake3.params(m).get('EnableDisplacementMap') != 'True' or _at_rest(model,
            name):
        return False
    lift = {name: dict(m, floats=dict(m['floats'], DisplacementHeight=top - h0))}
    mine = [me for me in model['meshes'] if me['material'] == name and me['triangles']
            and not (me.get('skip') and not me.get('_appear'))]
    if not mine: return False
    bake3._raise({'meshes': mine}, lift, fs, folder, layout)
    for me in mine:
        for i, v in c['values'].items():
            up = v[:, 0] >= h0 + .4 * (top - h0)
            old = (parsed[i].get('visibility') or {}).get(me['name'])
            if old is not None:
                up = up & np.array([bool(old[min(f, len(old) - 1)]) for f in range(len(up))])
            parsed[i].setdefault('visibility', {})[me['name']] = [bool(x) for x in up]
    return True


# ---- pictures ----
class _Quick:
    """bake3's per-mesh work kept between bakes of the same meshes"""
    def __enter__(s):
        import bake3 as B
        s.B, s.old, memo = B, (B._tri_bytes, B._folds, B._edges), {}
        def keep(f, nk):
            def g(meshes, *a):
                k = (nk, id(meshes)) + tuple(repr(x) for x in a[:1] if nk)
                if k not in memo: memo[k] = f(meshes, *a)
                return memo[k]
            return g
        B._tri_bytes, B._folds, B._edges = keep(s.old[0], 0), keep(s.old[1], 1), keep(s.old[2], 2)
        return s
    def __exit__(s, *a): s.B._tri_bytes, s.B._folds, s.B._edges = s.old


def _less(t, n):
    """a picture at most n across, each channel by itself"""
    if not t: return t
    w, h = t['width'], t['height']
    k = 1
    while max(w, h) // k > n and w // k > 1 and h // k > 1 and w % (2 * k) == 0 and h % (2 * k) == 0:
        k *= 2
    s = tuple(max(1, x // k) for x in (t.get('source') or (w, h))[:2]) + tuple((t.get('source')
                or (w, h, None))[2:])
    if k == 1: return t
    a = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(h, w, 4).astype(np.float32).reshape(h // k, k, w // k, k,
            4).mean((1, 3))
    return dict(t, width=w // k, height=h // k, rgba=(a + .5).astype(np.uint8).tobytes(), source=s)


WHITE = {'width': 8, 'height': 8, 'rgba': b'\xff' * 256, 'source': (8, 8, None)}


def _plain(m):
    """a gem or pearl that a motion lights as a whole (Palkia's shoulders, Dialga's diamond, Ampharos's orb): the
    light's strength is 0 at rest, its colour the part's own, no picture says where. The skin's bake counts a
    material's light only where one does, so it gets a white one"""
    import bake3
    c = m['vec4'].get('EmissionColor')
    return bake3.shader(m) in ('Standard', 'FresnelEffect',
                               'Transparent') and not m['maps'].get('EmissionColorMap') and bake3.params(m).get(
            'EnableEmissionColorMap') != 'True' and bool(c) and .02 < max(c[:3]) and min(c[:3]) < .98


def _state(m, base, params, v):
    """a copy of the material with the values v in it. base: the normal look's material when m is the shiny's: a
    colour the motion leaves as the normal look has it says nothing about the shiny"""
    x = dict(m, floats=dict(m['floats']), vec4=dict(m['vec4']))
    at = 0
    for p, r in params:
        n = len(r)
        q = tuple(float(y) for y in v[at:at + n])
        at += n
        if n == 1:
            if abs(q[0] - r[0]) > 1e-4: x['floats'][p] = q[0]
        elif max(abs(a - b) for a, b in zip(q, r)) > 1e-4:
            if p in PLACES or p == SLIDE:
                x['vec4'][p] = _turn(m, p, q)
                continue
            own = m['vec4'].get(p)
            if base is not None and own is not None and max(abs(a - b) for a, b in zip(own, r)) > .01:
                k = min(1.0, max(abs(a - b) for a, b in zip(q[:3], r[:3])) / .25)
                q = tuple(o + (y - o) * k for o, y in zip(own, q))
            x['vec4'][p] = q
    if not (m['floats'].get('EmissionIntensity') or 0) and (x['floats'].get('EmissionIntensity')
            or 0) > .02 and any(p == 'EmissionIntensity' and r[0] < .02 for p, r in params) and _plain(m):
        x['maps'] = dict(x['maps'], EmissionColorMap='#white')
        x['shader'] = [(n, dict(q, EnableEmissionColorMap='True')) for n, q in x['shader']]
    return x


def _bake(m, ctx, decode):
    import bake3 as B
    t = B.bake_texture([m], ctx['meshes'], decode, ctx['target'], None)
    return np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4).astype(np.float32) / 255


def _dim(m, ctx):
    """(the material, its pictures) with the skin's own colour as it is drawn in shade (SHADE of its value) and its
    light as bright as ever; None where the shader mixes them another way"""
    import bake3 as B
    s = B.shader(m)
    if s in ('Unlit', 'FresnelEffect'): return None
    own = m['maps'].get('BaseColorMap') if B.params(m).get('EnableBaseColorMap', 'True') == 'True' else None
    k = SHADE ** 2.2
    v, f, maps = dict(m['vec4']), dict(m['floats']), dict(m['maps'])
    if own and not ctx['maps'].get(own): own = None
    plain = B.PLAIN
    # (a skin that shines in its own colour)
    same = B.params(m).get('EnableEmissionColorMap') == 'True' and not maps.get('EmissionColorMap')
    if own:  # (every layer's colour is multiplied by the picture)
        if same:
            maps['EmissionColorMap'] = own + '#lit'
            if plain.get(own): plain[own + '#lit'] = plain[own]
    else:
        for p in v:
            if p.startswith('BaseColor') or p.startswith('ShadowingColor'):
                v[p] = tuple(x * k for x in v[p][:3]) + tuple(v[p][3:])
        if same and f.get('EmissionIntensity'): f['EmissionIntensity'] = f['EmissionIntensity'] / k
    def read(n):
        if n and n.endswith('#lit'): return ctx['maps'].get(n[:-4])
        t = ctx['maps'].get(n)
        if not t or n != own: return t
        if 'dim' not in ctx:
            a = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(-1, 4).copy()
            a[:, :3] = (a[:, :3] * (k if plain.get(own) else SHADE) + .5).astype(np.uint8)
            ctx['dim'] = dict(t, rgba=a.tobytes())
        return ctx['dim']
    return dict(m, vec4=v, floats=f, maps=maps), read


def _shade(m, x, r0, D, dull):
    """the difference a light makes in shade where `_dim` cannot bake it (FresnelEffect): light adds up before a
    picture is encoded, so what it adds in full light it adds in shade. A channel that is cut at 1 in full light says
    only 'at least'; a plain light's own numbers say how much. (Laid on top with the full light's difference, Mega
    Dragonite's orb got a red edge and Diancie turned lilac: only the uncut channels grew.)"""
    import bake3 as B
    r = r0[:, :, :3]
    k = r * dull[:3]
    L = np.clip(r + D[:, :, :3], 0, 1) ** 2.2 - r ** 2.2
    i = x['floats'].get('EmissionIntensity') or 0
    if x['maps'].get('EmissionColorMap') == '#white' and i > 0 and B.params(m).get(
            'EnableLerpBaseColorEmission') != 'True':
        L = np.where(np.abs(D[:, :, :3]).max(2)[:, :, None] > .012,
                     np.maximum(L, np.array([max(0.0, float(c)) for c in x['vec4']['EmissionColor'][:3]],
                                            np.float32) * i * B.GLOW_ADD), L)
    T = np.where(L > 0, np.clip(k ** 2.2 + L, 0, 1) ** (1 / 2.2), k + D[:, :, :3] * dull[:3])
    return np.concatenate([T - k, D[:, :, 3:]], 2).astype(np.float32)


def _fold(x, mode):
    """a coordinate as the wrap mode reads it, in 0..1"""
    if mode in (1, 3): return np.clip(x, 0, 1)
    if mode == 2:
        y = np.mod(x, 2.0)
        return np.where(y > 1, 2 - y, y)
    return x - np.floor(x)


BARY = np.array([(a, b, 7 - a - b) for a in range(8) for b in range(8 - a)], float)
BARY = (BARY + 1 / 3) / 8


def _geometry(meshes, place, key='uv0'):
    """[(mesh, triangles, area of each, (U, V) of each corner in the picture)]"""
    out = []
    su, sv, tu, tv = place
    for me in meshes:
        T = np.array(me['triangles'], np.int64).reshape(-1, 3)
        P = np.array(me['positions'], float)[:, :3]
        U = np.array([u[:2] for u in me.get(key) or me['uv0']], float)
        T = T[(T.max(1) < min(len(P), len(U)))] if len(T) else T
        if not len(T): continue
        A = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1) / 2
        out.append((me, T, A, np.stack([U[T][:, :, 0] * su + tu, U[T][:, :, 1] * sv + tv], 2)))
    return out


def _share(geo, wrap, H, W):
    """how much of the body's surface each texel holds"""
    w = np.zeros(H * W)
    for _me, _T, A, UV in geo:
        q = np.einsum('kc,tcx->tkx', BARY, UV)
        x = np.minimum((_fold(q[:, :, 0], wrap[0]) * W).astype(int), W - 1)
        y = np.minimum((_fold(q[:, :, 1], wrap[1]) * H).astype(int), H - 1)
        w += np.bincount((y * W + x).ravel(), np.repeat(A / len(BARY), len(BARY)), H * W)
    return w.reshape(H, W)


# ---- the passes of one material ----
def _seen(d, w, body):
    """(share of the body that changes by SEEN or more, share that changes strongly), of a difference picture"""
    m = np.abs(d[:, :, :3]).max(2)
    return float(w[m >= SEEN].sum() / body), float(w[m >= STRONG].sum() / body)


def _worth(s, first=False):
    return s[0] >= (SPOT[0] if first else AREA) or s[1] >= (SPOT[1] if first else AREA / 4)


def _points(values, rest, far):
    """for each motion the frames where the values bend, enough of them that a straight line between two is right"""
    import switch2pkx as S
    out = {}
    k = far > .02
    scale = np.maximum(far, 1e-6)
    for i, a in values.items():
        x = (a[:, k] - rest[k]) / scale[k]
        keep = {0, len(x) - 1}
        for c in range(x.shape[1]): keep.update(S.C.thin(list(x[:, c]), 1 / 30))
        P = sorted(keep)
        full = []
        for p, q in zip(P, P[1:] + P[-1:]):
            full.append(p)
            n = int(min(q - p, math.ceil(np.abs(x[q] - x[p]).max() * 5)))
            full += [p + (q - p) * j // n for j in range(1, n)]
        out[i] = sorted(set(full))
    return out


def _fit(E, D, W):
    """each state's strengths (0..1) of the passes D that come nearest to its difference E"""
    n = len(D)
    Dv = np.stack([d.reshape(-1) for d in D])
    w = np.repeat(W.reshape(-1), D[0].shape[2])
    G = (Dv * w) @ Dv.T
    B = np.stack([(e.reshape(-1) * w) @ Dv.T for e in E])
    K = np.zeros((len(E), n))
    for _ in range(60 if n > 1 else 1):
        for j in range(n):
            K[:, j] = np.clip((B[:, j] - K @ G[:, j] + K[:, j] * G[j, j]) / max(G[j, j], 1e-12), 0, 1)
    return K


def _under(P):
    """colours as they add up: times their own alpha, the alpha beside them"""
    return np.concatenate([P[:, :, :3] * P[:, :, 3:], P[:, :, 3:]], 2)


def _spread_out(Z, close=.07, most=56):
    """a few of the points, far from the first (rest, 0) and from each other, until every point is close to one"""
    d = np.abs(Z).max(1)
    out = []
    while len(out) < most and len(d) and d.max() > close:
        k = int(d.argmax())
        out.append(k)
        d = np.minimum(d, np.abs(Z - Z[k]).max(1))
    return out


def _between(Z, S, K):
    """the strengths at the points Z from those of the states S: along the line through the two states nearest"""
    out = np.zeros((len(Z), K.shape[1]))
    for k, z in enumerate(Z):
        d = ((S - z) ** 2).sum(1)
        a = int(d.argmin())
        best, val = d[a], K[a]
        for b in np.argsort(d)[1:7]:
            u = S[b] - S[a]
            l = float((u * u).sum())
            if l < 1e-9: continue
            t = float(np.clip(((z - S[a]) * u).sum() / l, 0, 1))
            e = float(((S[a] + t * u - z) ** 2).sum())
            if e < best - 1e-9: best, val = e, K[a] * (1 - t) + K[b] * t
        out[k] = val
    return out


def _sight(e, w, body):
    """how much of a change is seen: its visible part, meant over the body (1: all of it from black to white)"""
    return float((w * np.maximum(np.abs(e[:, :, :3]).max(2) - SEEN / 2, 0)).sum() / body)


def study(m, c, ctx, geo, wrap, body, total, even=False):
    """the passes a material needs: [(state, strengths of the earlier passes in it)], and {motion: strength of each
    pass per frame}. None when nothing visible changes. total: the body's triangles"""
    small = {}
    def dec(n):
        if n not in small: small[n] = _less(ctx['maps'].get(n), SMALL)
        return small[n]
    pts = _points(c['values'], c['rest'], c['far'])
    use = c['far'] > .02
    at = [(i, f) for i, fr in pts.items() for f in fr]
    V = np.array([c['values'][i][f] for i, f in at])
    Z = (V - c['rest'])[:, use] / c['far'][use]
    ks = _spread_out(Z)
    R = _under(_bake(_state(m, None, c['params'], c['rest']), ctx, dec))
    W = _share(geo, wrap, *R.shape[:2])
    X = [np.zeros_like(R)] + [_under(_bake(_state(m, None, c['params'], V[k]), ctx, dec)) - R
                              for k in ks]
    S = np.concatenate([np.zeros((1, Z.shape[1])), Z[ks]])
    extra = {}
    keys = [c['rest']] + [V[k] for k in ks]
    def shine(k):  # (the shiny's change in state k)
        if not extra:
            mr, base, cr = c['rare']
            less = {}
            def des(n):
                if n not in less: less[n] = _less(cr['maps'].get(n), SMALL)
                return less[n]
            extra['bake'] = lambda v: _under(_bake(_state(mr, base, c['params'], v), cr, des))
            extra['R'] = extra['bake'](c['rest'])
        x = extra['bake'](keys[k]) - extra['R']
        return x if x.shape == R.shape else np.zeros_like(R)
    def strongest(dead=()):  # (the furthest state from rest that changes the normal's skin at all)
        o = [k for k in range(1, len(X)) if k not in dead and np.abs(X[k][:, :, :3]).max() > SEEN]
        return max(o, key=lambda k: np.abs(S[k]).max()) if o and c.get('rare') else None
    if not any(_worth(_seen(x, W, body), True) for x in X):
        k = strongest()
        if k is None or not _worth(_seen(shine(k), W, body), True): return None
    ks = list(range(len(X)))
    D, T, inner = [], [], []
    near, top = [0.0] * len(X), [0.0] * len(X)
    own = np.abs(Z[:, None] - S[None]).max(2).argmin(1)
    long = {}
    for i, fr in pts.items():  # (how many frames each state stands for)
        for a, b in zip(fr, fr[1:] + [fr[-1] + 1]): long[(i, a)] = b - a
    for q, (i, f) in zip(own, at):
        w = c.get('weight', {}).get(i, 1.0)
        near[q] += long[(i, f)] * w
        top[q] = max(top[q], w)
    sides = 1 if c.get('one', True) else 2
    dead = set()
    N = max(1e-9, sum(near))
    cost = lambda d: sides * sum(int(_kept(UV, wrap, np.abs(d[:, :, :3]).max(2) > KEEP).sum())
                                 for _me, _T, _A, UV in geo) / max(total, 1)
    rest = lambda K: [x - sum(k * d for k, d in zip(row, D)) for x, row in zip(X, K)]
    mean = lambda l: sum(_sight(e, W, body) * near[k] for k, e in zip(ks, l)) / N
    left = X
    now = mean(X)
    while len(D) < (2 if even else MAX_PASSES) and len(dead) < 4:
        score = [_sight(e, W, body) * top[k] * (min(1.0, near[k] / 8.0) if D else 1.0) if q not in dead
                 and _worth(_seen(e, W, body), not D) else 0.0 for q, (k, e) in enumerate(zip(ks, left))]
        j = int(np.argmax(score))
        first = not D
        shy = None
        share = cost(left[j])
        # (the shiny's own change may be the greater one: Archaludon's tips, yellow and orange, both pale yellow when
        #  lit)
        if first and c.get('rare') and (score[j] <= 0 or score[j] < max(LEAST, FIRST * share)):
            k = j if score[j] > 0 else strongest(dead)
            if k is not None:
                shy = shine(k)
                j = k
                share = cost(np.maximum(np.abs(left[j]), np.abs(shy)))
        if score[j] <= 0 and (shy is None or not _worth(_seen(shy, W, body), first)): break
        seen = score[j] if shy is None else max(score[j], _sight(shy, W, body) * top[j])
        inner.append(_fit([X[j]], D, W)[0] if D else np.zeros(0))
        D.append(left[j])
        T.append(keys[j])
        after = rest(_fit(X, D, W))
        then = mean(after)
        # (one more pass over the same skin must pay over the whole time it is there)
        ok = even or seen >= (max(SPOT[2], FIRST * (share - SPOT[3])) if first
                              else max(LEAST, COST * share)) and (first or now - then >= AGAIN * share)
        if ok: left, now = after, then
        else:
            dead.add(j)
            inner.pop()
            D.pop()
            T.pop()
    if not D: return None
    K = _fit(X, D, W)
    P = dict(zip(at, _between(Z, S, K)))
    out = {}
    for i, fr in pts.items():
        a = np.array([P[(i, f)] for f in fr])
        n = len(c['values'][i])
        out[i] = np.stack([np.interp(np.arange(n), fr, a[:, j]) for j in range(len(D))], 1)
    return {'states': T, 'inner': inner, 'strength': out, 'area': [_seen(d, W, body) for d in D]}


def running(m, rare, c, ctx, cx, meshes, body, total, weight):
    """a light that runs along the skin: the fifth layer's mask, out of sight at rest, slid over it (up Xerneas's
    antlers, the bands in Aurorus's sails). Fixed pictures could only fade it in and out; here its own mask slides, in
    its own colour. None where there is none, else {'curve': what is left of the material's (None: nothing), 'lights':
    [...], 'geo', 'wrap'}"""
    import bake3
    at, q = {}, 0
    for p, r in c['params']:
        at[p] = (q, q + len(r))
        q += len(r)
    name = m['maps'].get('OpacityMap1')
    t = ctx['maps'].get(name) if name else None
    if 'UVScaleOffset5' not in at or not t or not m['vec4'].get('BaseColorLayer5'): return None
    a, b = at['UVScaleOffset5']
    if c['far'][a + 2:b].max() < .25 or c['far'][a:a + 2].max() > .01: return None
    M = np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4)[:, :,
            0].astype(np.float32) / 255
    H, W = M.shape
    uv, place = bake3._reads(m)['op1']
    wrap = (m.get('_wraps') or {}).get('OpacityMap1') or (0, 0)
    geo = _geometry(meshes, place, 'uv1' if uv else 'uv0')
    if not geo: return None
    x = m['floats'].get('LayerMaskScale5')
    scale = 1.0 if x is None else float(x)
    P = np.concatenate([np.einsum('kc,tcx->tkx',
                                  np.array([(.6, .2, .2), (.2, .6, .2), (.2, .2, .6), (1 / 3, 1 / 3, 1 / 3)]), UV)
                        for _me, _T, _A, UV in geo])
    A = np.repeat(np.concatenate([x[2] for x in geo]) / 4, 4).reshape(-1, 4)
    def shows(d, k):  # (the share of the body it lies over)
        x = np.minimum((_fold(P[:, :, 0] + d[0], wrap[0]) * W).astype(int), W - 1)
        y = np.minimum((_fold(P[:, :, 1] + d[1], wrap[1]) * H).astype(int), H - 1)
        return float((np.minimum(M[y, x] * k, 1) * A).sum() / body)
    if shows((0.0, 0.0), scale) > AREA / 4: return None  # (seen at rest: part of the skin)
    off = _offsets(m, {'rest': c['rest'][a:b], 'values': {i: v[:, a:b] for i, v in c['values'].items()}},
                   'UVScaleOffset5', 'OpacityMap1')
    size = {i: v[:, at['LayerMaskScale5'][0]] if 'LayerMaskScale5' in at else np.full(len(v), scale)
            for i, v in c['values'].items()}
    seen = {i: np.array([shows(d, k) for d, k in zip(off[i], size[i])]) for i in off}
    # its colour, frame by frame: the skin as if the layer covered all of it, against the skin without it
    white = {'width': 8, 'height': 8, 'rgba': b'\xff' * 256, 'source': (8, 8, None)}
    small = {}
    def look(x, z, dim=False):
        def dec(n):
            if n == '#white': return white
            if (id(z), n) not in small: small[(id(z), n)] = _less(z['maps'].get(n), SMALL // 2)
            return small[(id(z), n)]
        r = _dim(x, z) if dim else None
        T = _under(_bake(r[0], z, lambda n: white if n == '#white' else _less(r[1](n), SMALL // 2)) if r
                   else _bake(x, z, dec))
        sp = m.get('_space') or (0, (1, 1, 0, 0), (0, 0))
        w = _share(_geometry(meshes, sp[1]), sp[2], *T.shape[:2])
        return (T[:, :, :3] * w[:, :, None]).sum((0, 1)) / max(w.sum(), 1e-9)
    def tints(mm, z, base, row, dim=False):  # (with it, without it, whether it shines by itself in shade)
        x = _state(mm, base, c['params'], row)
        full = dict(x, floats=dict(x['floats'], LayerMaskScale5=1.0), maps=dict(x['maps'], OpacityMap1='#white'))
        T, U = look(full, z), look(dict(x, floats=dict(x['floats'], LayerMaskScale5=0.0)), z)
        D = look(full, z, True) if dim else T
        return T, U, float(np.abs(D - T).max()) <= float(np.abs(D - T * SHADE).max())
    hue = [z for p in FIFTH[2:] if p in at for z in range(*at[p])]
    rows = {}
    made = []
    for i, v in c['values'].items():
        for f in np.nonzero(seen[i] > .002)[0]:
            rows.setdefault(tuple(np.round(v[f, hue], 1)), []).append((i, int(f)))
    for fr in rows.values():
        i, f = max(fr, key=lambda x: seen[x[0]][x[1]])
        row = c['values'][i][f]
        T, U, _own = tints(m, ctx, None, row)
        made.append({'frames': fr, 'row': row, 'g': T - U,
                     'much': sum(seen[i][f] * weight.get(i, 1.0) for i, f in fr) * float(np.abs(T - U).max())})
    # rows of one hue are one light, weaker or stronger
    lights = []
    made = [r for r in made if np.abs(r['g']).max() > .03]
    while made and len(lights) < 3:
        lead = max(made, key=lambda r: r['much'])
        like = lambda r: float(r['g'] @ lead['g']) / max(float(np.linalg.norm(r['g']) * np.linalg.norm(lead['g'])),
                1e-9) > .93
        mine = [r for r in made if r is lead or like(r)]
        made = [r for r in made if not any(r is x for x in mine)]
        big = max(mine, key=lambda r: float(np.linalg.norm(r['g'])) * (1 if len(r['frames']) > 2 or r is lead
                    else .5))
        both = [tints(m, ctx, None, big['row'], True), tints(rare or m, cx or ctx, m if rare else None, big['row'])]
        lights.append({'tint': [x[0] for x in both], 'under': [x[1] for x in both], 'unlit': both[0][2],
                       'parts': [(r['frames'],
                                  float(np.clip((r['g'] @ big['g']) / max(float(big['g'] @ big['g']), 1e-9), 0, 1)))
                                 for r in mine], 'contrast': max(float(np.abs(x[0] - x[1]).max()) for x in both)})
    N = max(1e-9, sum(len(v) * weight.get(i, 1.0) for i, v in c['values'].items()))
    good = []
    for l in lights:
        st = {i: np.zeros(len(v)) for i, v in c['values'].items()}
        for fr, k in l['parts']:
            for i, f in fr: st[i][f] = k
        keep = []
        for _me, T, _A, UV in geo:
            k = np.zeros(len(T), bool)
            for i, x in st.items():
                for f in np.nonzero(x > .1)[0][::3]:
                    if not k.all(): k[~k] |= _kept(UV[~k] + off[i][f], wrap, M * size[i][f] > KEEP)
            keep.append(k)
        share = sum(int(k.sum()) for k in keep) / max(total, 1)
        peak = max(float((seen[i] * x).max()) * weight.get(i, 1.0) for i, x in st.items()) * l['contrast']
        mean = sum(float((seen[i] * x).sum()) * weight.get(i, 1.0) for i, x in st.items()) * l['contrast'] / N
        if share <= 0 or peak < max(LEAST, COST * share) or mean < AGAIN / 3 * share: continue
        d, pics = {}, []
        for i, x in st.items():  # (while it is out of sight its picture waits where it will be needed)
            f = np.nonzero(x)[0]
            d[i] = off[i][f[np.clip(np.searchsorted(f, np.arange(len(x))), 0,
                                    len(f) - 1)]] if len(f) else np.zeros((len(x), 2))
        # (the game mixes light, this engine what light looks like: the mask's middle values change)
        for T, U in zip(l['tint'], l['under']):
            lin = lambda x: np.clip(x, 0, 1) ** 2.2
            z = np.linspace(0, 1, 256)[:, None]
            g = T - U
            big = np.abs(g) > .02
            mix = (lin(U) * (1 - z) + lin(T) * z) ** (1 / 2.2)
            lut = np.clip(((mix - U)[:, big] / g[big] * np.abs(g[big])).sum(1) / np.abs(g[big]).sum(), 0,
                          1) if big.any() else z[:, 0]
            pics.append(np.interp(np.minimum(M * (scale or 1.0), 1), z[:, 0], lut))
        good.append(dict(l, strength=st, off=d, keep=keep, pics=pics))
    if not good: return None
    left = [k for k, (p, _r) in enumerate(c['params']) if p not in FIFTH]
    rest = None
    if left:
        cols = [z for k in left for z in range(*at[c['params'][k][0]])]
        rest = dict(c, params=[c['params'][k] for k in left], rest=c['rest'][cols],
                    values={i: v[:, cols] for i, v in c['values'].items()}, far=c['far'][cols])
        rest = rest if (rest['far'] > .02).any() else None
    return {'curve': rest, 'lights': good, 'geo': geo, 'wrap': wrap}


def _pot(n, most): return int(min(most, max(8, 2 ** math.ceil(math.log2(max(1.0, n * .75))))))


def _resize(a, w, h):
    from PIL import Image
    return np.stack([np.asarray(Image.fromarray(a[:, :, q].astype(np.float32), 'F').resize((w, h),
                        Image.BOX if a.shape[1] >= w and a.shape[0] >= h else Image.BILINEAR))
                     for q in range(a.shape[2])], 2)


def _cover(picked, wrap, H, W):
    """the texels of the whole picture that the triangles in use lie over"""
    from PIL import Image, ImageDraw
    im = Image.new('L', (W, H))
    draw = ImageDraw.Draw(im)
    def tiles(x, mode):
        if mode in (1, 3): return [0]
        a = int(math.floor(x.min() + 1e-4))
        return range(a, max(a + 1, int(math.ceil(x.max() - 1e-4))))
    def inside(x, k, mode): return 1 - (x - k) if mode == 2 and k % 2 else x - k
    for _me, _T, UV, keep in picked:
        for t in UV[keep]:
            U, V = tiles(t[:, 0], wrap[0]), tiles(t[:, 1], wrap[1])
            if len(U) * len(V) > 16: return np.ones((H, W), np.float32)
            for a in U:
                for b in V:
                    draw.polygon([(float(x) * W - .5, float(y) * H - .5)
                                  for x, y in zip(inside(t[:, 0], a, wrap[0]), inside(t[:, 1], b, wrap[1]))],
                                 fill=1, outline=1)
    return np.asarray(im, np.float32)


def _shrinker(cov, tw, th, loop):
    """what brings a picture to tw x th: from the texels in use alone, their values carried out over the ones beside
    them, so that no seam shows what lies between the islands of the picture. loop: which ways (across, down) it
    repeats"""
    if cov is None or cov.all(): return lambda a: _resize(a, tw, th)
    own = _resize(cov[:, :, None], tw, th)[:, :, 0] > .04
    have = own.copy()
    iy, ix = np.mgrid[0:th, 0:tw]
    e = np.pad(cov, 1, 'edge')
    e = np.minimum(np.minimum(e[1:-1, 1:-1], np.minimum(e[:-2, 1:-1], e[2:, 1:-1])),
                   np.minimum(e[1:-1, :-2], e[1:-1, 2:]))
    # (an island's outermost texels often hold some of what lies beside it)
    k = .97 * e + .03 * cov
    w = _resize(k[:, :, None], tw, th)[:, :, 0]
    for _ in range(6):
        was = have.copy()
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            h = np.roll(was, (dy, dx), (0, 1))
            if dx and not loop[0]: h[:, 0 if dx > 0 else -1] = False
            if dy and not loop[1]: h[0 if dy > 0 else -1] = False
            n = h & ~have
            if n.any():
                iy[n] = np.roll(iy, (dy, dx), (0, 1))[n]
                ix[n] = np.roll(ix, (dy, dx), (0, 1))[n]
                have |= n
    def go(a):
        return np.where(own[:, :, None], _resize(a * k[:, :, None], tw, th) / np.maximum(w, 1e-3)[:, :, None],
                        _resize(a, tw, th))[iy, ix]
    return go


def _spread(c, m, n=4):
    """colours carried out over the clear texels beside them"""
    c = c.copy()
    have = m > 0
    for _ in range(n):
        s, k = np.zeros_like(c), np.zeros(m.shape)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            h = np.roll(have, (dy, dx), (0, 1))
            s += np.roll(c, (dy, dx), (0, 1)) * h[:, :, None]
            k += h
        new = ~have & (k > 0)
        c[new] = s[new] / k[new][:, None]
        have |= new
    return c


def _levels(m, need):
    """a pass's alpha on the console's eight steps, without ragged borders between them (in shade they showed as grey
    blotches in Minior's lit core): evened out over the neighbouring texels, and what is nearly solid made solid, cut
    off where the fewest texels lie"""
    on = m > 0
    if not on.any(): return m
    if min(m.shape) >= 32:
        box = lambda a: sum(np.pad(a, 1, 'edge')[1 + y:1 + y + a.shape[0], 1 + x:1 + x + a.shape[1]]
                            for y in (-1, 0, 1) for x in (-1, 0, 1))
        a, w = m, on.astype(m.dtype)
        for _ in range(2 if min(m.shape) >= 128 else 1):
            a = np.where(on, box(a * w) / np.maximum(box(w), 1), 0)
        m = np.where(on, np.clip(np.maximum(a, need - .06), 0, 1), 0)
    cuts = np.arange(.90, .69, -.02)
    v = m[on]
    t = cuts[int(np.argmin([(np.abs(v - x) < .03).sum() for x in cuts]))]
    if WHOLE[0]: t = .5
    return np.where(m >= t, 1, np.ceil(m * 7 - .05) / 7)


def _one_tone(c, full):
    """colours moved by less than half a step, each channel by one amount, to where the fewest texels lie between two
    steps: an even panel stays even"""
    if not full.any(): return c
    c = c.copy()
    for q in range(3):
        v = c[:, :, q][full] * 31
        o = min(np.arange(-5, 6) * .09, key=lambda o: (int((np.abs((v + o) % 1 - .5) < .17).sum()), abs(o)))
        c[:, :, q] = np.where(full, np.clip(c[:, :, q] + o / 31, 0, 1), c[:, :, q])
    return c


def picture(R, D, E, form, own=SHADE):
    """the pass's picture (float RGBA) from the skin R (colour x alpha, alpha), the difference D it makes in full
    light and E, the one it makes in shade (None: not known); own: how bright the skin is drawn there (1: it shines by
    itself). 'add': light on top; 'over': laid over, shining by itself; 'lit': laid over, shaded as skin"""
    if form == 'add':
        a = np.clip(D[:, :, :3] if E is None else np.maximum(D[:, :, :3], (D[:, :, :3] + E[:, :, :3]) / 2), 0, 1)
        a[a.max(2) < .012] = 0
        return np.concatenate([a, np.ones(a.shape[:2] + (1,), a.dtype)], 2)
    T = np.clip(R + D, 0, 1)
    ra, ta = R[:, :, 3], T[:, :, 3]
    r = R[:, :, :3]
    d = T[:, :, :3] - r
    big = np.abs(d).max(2) if E is None else np.maximum(np.abs(d), np.abs(E[:, :, :3])).max(2)
    if (ra > .98).all():
        m = need = np.where(d > 0, d / np.maximum(1 - r, 1e-4), -d / np.maximum(r, 1e-4)).max(2)
        if E is not None and form == 'over' and own < 1:
            # (what is left of the light's hold on it)
            m = np.maximum(m, 1 - ((d - E[:, :, :3]) + r * (1 - own)).sum(2) / np.maximum((r * (1 - own)).sum(2),
                        .02))
        m = np.clip(m, 0, 1)
        m[big < .012] = 0
        m = _levels(m, need)
        c = r + d / np.maximum(m, 1e-4)[:, :, None]
    else:
        m = np.clip(1 - (1 - ta) / np.maximum(1 - ra, 1e-3), 0, 1)
        need = np.where(d > 0, d / np.maximum(1 - r, 1e-4), -d / np.maximum(r, 1e-4)).max(2)
        m = np.maximum(m, np.clip(need, 0, 1))
        m[big < .012] = 0
        m = np.ceil(m * 7 - EDGE[0]) / 7
        c = (T[:, :, :3] - r * (1 - m[:, :, None])) / np.maximum(m, 1e-4)[:, :, None]
    c = np.where((m > 0)[:, :, None], np.clip(c, 0, 1), 0)
    n = np.where(m > .99, 31, 15)[:, :, None]
    if WHOLE[0]: c = _one_tone(c, m > .99)
    return np.concatenate([np.round(_spread(c, m) * n) / n, m[:, :, None]], 2)


def _drawn(R, P, form, s, own):
    """what the engine shows of the skin R, drawn own bright, under the pass P in light s"""
    r = R[:, :, :3] * own
    if form == 'add': return np.clip(r + P[:, :, :3], 0, 1)
    a = P[:, :, 3:]
    return r * (1 - a) + P[:, :, :3] * a * (s if form == 'lit' else 1)


def _best(pair, w, down, own, dot=False):
    """how a pass is drawn, and how far from the game that is: [(mean error, share of its skin that is clearly wrong)]
    of each way"""
    if any(E is None for _R, _D, E in pair): return ('add' if down else 'over'), {}
    out = {}
    for form in ('add', 'over', 'lit') if down else ('over', 'lit'):
        e = 0.0
        bad = 0.0
        for R, D, E in pair:
            on = (np.maximum(np.abs(D[:, :, :3]), np.abs(E[:, :, :3])).max(2) > KEEP) * w
            P = picture(R, D, E, form, own)
            t = max(float(on.sum()), 1e-9)
            for s, o, T in ((1.0, 1.0, R[:, :, :3] + D[:, :, :3]), (SHADE, own, R[:, :, :3] * own + E[:, :, :3])):
                x = np.abs(_drawn(R, P, form, s, o) - np.clip(T, 0, 1)).max(2)
                e += float((x * on).sum()) / t / 2 / len(pair)
                bad += float(((x > .12) * on).sum()) / t / 2 / len(pair)
        out[form] = (round(e, 4), round(bad, 4))
    # (light on top is the finer picture and the cheaper one)
    return min(out, key=lambda f: sum(out[f]) - .04 * (f == 'add' and not dot)), out


def _signature(C, names, weights):
    lw = C.limit_weights([(b, w) for b, w in weights if w > 0], names)
    return lw[0][0] if len(lw) == 1 and lw[0][1] >= .999 else None


def _normals(me):
    """each point's normal, the mean of all that lie on the same spot (so a lifted skin keeps its seams shut)"""
    P = np.array(me['positions'], float)[:, :3]
    N = np.array([me['normals'][v][:3] if v < len(me['normals']) else (0.0, 1.0, 0.0) for v in range(len(P))],
                 float)
    _u, same = np.unique(P.round(4), axis=0, return_inverse=True)
    same = same.reshape(-1)
    M = np.stack([np.bincount(same, N[:, q])[same] for q in range(3)], 1)
    l = np.linalg.norm(M, axis=1)
    bad = l < .2
    M[bad] = N[bad]
    l = np.linalg.norm(M, axis=1)
    return M / np.maximum(l, 1e-9)[:, None]


def _rims(me, T):
    """for each point how far (0..1), and which way, the surface ends there: at an open edge or a sharp fold all its
    triangles lie to one side. A lifted pass is drawn a hair past it, or the dark skin shows as a line round a lit
    sail"""
    P = np.array(me['positions'], float)[:, :3]
    _u, same = np.unique(P.round(4), axis=0, return_inverse=True)
    same = same.reshape(-1)
    out = np.zeros_like(P)
    if not len(T): return out
    mid = P[T].mean(1)
    n = np.zeros(same.max() + 1)
    acc = np.zeros((same.max() + 1, 3))
    for c in range(3):
        a, b = P[T[:, (c + 1) % 3]] - P[T[:, c]], P[T[:, (c + 2) % 3]] - P[T[:, c]]
        la, lb = np.linalg.norm(a, axis=1), np.linalg.norm(b, axis=1)
        w = np.arccos(np.clip((a * b).sum(1) / np.maximum(la * lb, 1e-12), -1, 1)) * (la > 1e-9) * (lb > 1e-9)
        d = P[T[:, c]] - mid
        d /= np.maximum(np.linalg.norm(d, axis=1), 1e-9)[:, None]
        np.add.at(acc, same[T[:, c]], d * w[:, None])
        np.add.at(n, same[T[:, c]], w)
    acc /= np.maximum(n, 1e-9)[:, None]
    l = np.linalg.norm(acc, axis=1)
    return (acc / np.maximum(l, 1e-9)[:, None] * np.clip((l - .35) / .2, 0, 1)[:, None])[same]


def _fronts(me, T):
    """each triangle's own normal on the side it is drawn from (0 0 0 for one without area)"""
    P = np.array(me['positions'], float)[:, :3]
    if not len(T): return np.zeros((0, 3))
    F = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    N = np.array([me['normals'][v][:3] if v < len(me['normals']) else (0.0, 0.0, 0.0) for v in range(len(P))],
                 float)
    way = -1.0 if float((F * N[T].mean(1)).sum()) < 0 else 1.0
    l = np.linalg.norm(F, axis=1)
    return F * (way * (l > 1e-12) / np.maximum(l, 1e-12))[:, None]


def _pass_mesh(C, me, T, keep, UV, gname, mat, names, lift, both, root=False):
    """a copy of a mesh with only the triangles kept, its picture coordinates UV, lifted a hair along its normals (a
    skin seen from both sides: a copy for each) and in front of its own triangle at every corner: where sheets meet
    back to back or a fold is sharp the points' mean normal can lead behind it, and dark splinters of the skin stood
    in the light; its points tied to their bones as the whole mesh's are, all to one bone rigidly or through weights,
    so both move the very same way"""
    at, pos, nor, uv, wt, tri = {}, [], [], [], [], []
    N = _normals(me)
    O = _rims(me, T) * 2.5
    F = _fronts(me, T)
    src = []
    for side in (1, -1) if both else (1,):
        for t in np.nonzero(keep)[0]:
            f = []
            for c in range(3):
                v = int(T[t, c])
                off = side * N[v] + O[v]
                s = side * float(off @ F[t])
                # (sheets back to back and sharp folds: the points' mean normal leads behind the skin there, and
                #  splinters of it stood in the light)
                if s < .8 and F[t].any(): off = off + side * F[t] * (.8 - s)
                k = (v, round(float(UV[t, c, 0]), 6), round(float(UV[t, c, 1]), 6),
                     side) + tuple(np.round(off, 2).tolist())
                if k not in at:
                    p, n = me['positions'][v], me['normals'][v] if v < len(me['normals']) else (0.0, 1.0, 0.0)
                    at[k] = len(pos)
                    src.append((v, side) + tuple(off))
                    pos.append(tuple(float(p[q]) + lift * float(off[q]) for q in range(3)))
                    nor.append(tuple(side * x for x in n[:3]))
                    uv.append((k[1], k[2]))
                    wt.append(me['weights'][v])
                f.append(at[k])
            tri.append(tuple(f) if side > 0 else (f[0], f[2], f[1]))
    mine = {_signature(C, names, w) for w in wt}
    if len(mine) == 1 and None not in mine:
        other = next((v for v, w in enumerate(me['weights']) if _signature(C, names, w) not in mine), None)
        if other is not None:
            pos.append(me['positions'][other])
            nor.append(me['normals'][other] if other < len(me['normals']) else (0.0, 1.0, 0.0))
            uv.append((0.0, 0.0))
            wt.append(me['weights'][other])
        elif root:
            # (a point no triangle uses, on another bone: the mesh is drawn from the root then)
            b = wt[0][0][0]
            pos.append(pos[0])
            nor.append(nor[0])
            uv.append((0.0, 0.0))
            wt.append([(0 if b else 1, 1.0)])
    return {'name': gname, 'material': mat, 'positions': pos, 'normals': nor, 'uv0': uv, 'uv1': [], 'colors': [],
            'weights': wt, 'tangents': [], 'binormals': [], 'triangles': tri, 'shape': me.get('shape'),
            '_glow': True, '_lift': (lift, src)}


def _lead(G, T, src, off, need=.15, most=2.2):
    """lifts (one a point) moved until each leads by `need` before all its triangles in all poses: G[pose, triangle,
    corner] is what a lift is measured along there. (A longer one, or one that also has to reach past the skin's edge
    in every pose, showed more of the skin beside the cover than it hid)"""
    same, users = {}, {}
    for u in range(len(off)):
        same.setdefault((int(src[u][0]), int(src[u][1])) + tuple(off[u].round(2)), []).append(u)
    for t in range(len(T)):
        for c in range(3): users.setdefault(int(T[t, c]), []).append((t, c))
    new = off.copy()
    for us in same.values():
        tc = [x for u in us for x in users.get(u, ())]
        if not tc: continue
        g = np.concatenate([G[:, t, c] for t, c in tc])
        g = g[np.abs(g).max(1) > 1e-6]
        o = off[us[0]].copy()
        r = g @ o
        l0 = max(most, float(np.linalg.norm(o)))
        if not len(r) or r.min() >= need: continue
        best = (float(r.min()), o)
        for _ in range(200):
            r = g @ o
            j = int(r.argmin())
            if r[j] > best[0]: best = (float(r[j]), o.copy())
            if r[j] >= need: break
            o = o + (need * 1.1 - r[j]) * g[j] / max(float(g[j] @ g[j]), .05)
            l = float(np.linalg.norm(o))
            if l > l0: o *= l0 / l
        new[us] = best[1]
    return new


def _hold(model, parsed, used):
    """the covers lifted anew, for the models in HELD: a lift worked out in the resting pose turns round where a joint
    bends far, and the skin came through its light. Each point's lift is moved, by as little as will do, until it
    leads before every triangle of the cover it belongs to in the poses that show the cover"""
    import ground_rig
    for me in [m for m in model['meshes'] if m.get('_lift')]:
        lift, src = me['_lift']
        A = np.array(src, float)
        n = len(A)
        off = A[:, 2:]
        base = np.array(me['positions'], float)[:, :3].copy()
        if '_flat' not in me: me['_flat'] = base[:n] - lift * off
        base[:n] = me['_flat']
        rig = ground_rig.Rig(dict(model, meshes=[dict(me, positions=[tuple(x) for x in base], skip=False)]))
        T = np.array(me['triangles'], int)
        def normals(q):
            f = np.cross(q[:, T[:, 1]] - q[:, T[:, 0]], q[:, T[:, 2]] - q[:, T[:, 0]])
            l = np.linalg.norm(f, axis=2)
            return f / np.maximum(l, 1e-12)[:, :, None] * (l > 1e-9)[:, :, None]
        # (triangle, corner: what the lift is measured along)
        F0 = normals(base[None])[0]
        way = np.sign((F0[:, None] * off[T]).sum(2).sum(1))
        way[way == 0] = 1
        G = [(F0 * way[:, None])[None, :, None].repeat(3, 2)]
        for i in used:
            v = (parsed[i].get('glow') or {}).get(me['name'])
            on = np.nonzero(np.asarray(v) > .05)[0] if v is not None else []
            if not len(on): continue
            on = np.unique(on[np.linspace(0, len(on) - 1, min(len(on), 16)).round().astype(int)])
            c = rig.arrays(parsed[i], frames=on)
            W = rig.world(c.S, c.R, c.T)
            M = W[..., :3] @ rig.inv[None, :, :, :3]
            B = sum(M[:, rig.J[:n, k]] * rig.W[None, :n, k, None, None] for k in range(4))
            f = normals(rig.skin(W)) * way[None, :, None]
            G.append(np.einsum('ftcji,ftj->ftci', B[:, T], f))
        base[:n] = me['_flat'] + lift * _lead(np.concatenate(G), T, A[:, :2].astype(int), off)
        me['positions'] = [tuple(float(y) for y in x) for x in base]


def _door(model, parsed, used, bone, shut, open_, least):
    """the outline for the open door taken back for the one of the shut door in every frame in which the door hardly
    stands open"""
    import ground_rig
    rig = ground_rig.Rig(model)
    j = rig.at[bone]
    M0 = ground_rig.euler_matrix(rig.br)[j]
    a, b = [[m['name'] for m in model['meshes'] if k in (m.get('shape') or '')] for k in (shut, open_)]
    for i in used:
        vis = parsed[i].get('visibility') or {}
        if not all(x in vis for x in a + b): continue
        M = ground_rig.euler_matrix(rig.arrays(parsed[i]).R[:, j])
        t = np.degrees(np.arccos(np.clip((np.einsum('fij,ij->f', M, M0) - 1) / 2, -1, 1)))
        for f in range(len(vis[b[0]])):
            if vis[b[0]][f] and t[min(f, len(t) - 1)] < least:
                for x in a: vis[x][f] = True
                for x in b: vis[x][f] = False


def _low(me, T, keep, lift):
    """the lift of a stud: no more than a thirtieth of its triangles' sides, or its sunk rim comes out as a ring round
    it"""
    P = np.array(me['positions'], float)[:, :3][T[keep]]
    e = np.linalg.norm(P - np.roll(P, 1, 1), axis=2)
    return min(lift, float(np.median(e)) / 30) if e.size else lift


def _kept(UV, wrap, M):
    """the triangles over any texel of the mask M"""
    H, W = M.shape
    keep = np.zeros(len(UV), bool)
    size = np.ceil(np.maximum((UV[:, :, 0].max(1) - UV[:, :, 0].min(1)) * W,
                              (UV[:, :, 1].max(1) - UV[:, :, 1].min(1)) * H) / 1.5).astype(int)
    size = np.clip(size, 1, 48)
    step = np.array([1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48])
    size = step[np.searchsorted(step, size)]
    for n in np.unique(size):
        ix = np.nonzero(size == n)[0]
        b = np.array([(a, q, n - a - q) for a in range(n + 1) for q in range(n + 1 - a)], float) / n
        for s in range(0, len(ix), max(1, 200000 // len(b))):
            j = ix[s:s + max(1, 200000 // len(b))]
            q = np.einsum('kc,tcx->tkx', b, UV[j])
            x = np.minimum((_fold(q[:, :, 0], wrap[0]) * W).astype(int), W - 1)
            y = np.minimum((_fold(q[:, :, 1], wrap[1]) * H).astype(int), H - 1)
            keep[j] = M[y, x].any(1)
    return keep


def _local(UV, mode):
    """(coordinates inside one tile, whether every triangle lies in one)"""
    if mode in (1, 3): return UV, True
    lo = np.floor(UV.min(1) + 1e-4)
    ok = bool((UV.max(1) <= lo + 1 + 2e-3).all())
    x = np.clip(UV - lo[:, None], 0, 1)
    if mode == 2: x = np.where((np.mod(lo, 2) == 1)[:, None], 1 - x, x)
    return x, ok


def _fine(pics, tw, th):
    """the size a pass's picture needs: halved while nothing of it goes"""
    while max(tw, th) > 16:
        w, h = max(8, tw // 2), max(8, th // 2)
        bad = 0.0
        for a in pics:
            full = _resize(a, tw, th)
            e = np.abs(_resize(_resize(a, w, h), tw, th) - full)[:, :, :3].max(2)
            on = np.abs(full[:, :, :3]).max(2) > .02
            bad = max(bad, float(np.percentile(e[on], 97)) if on.any() else 0.0)
        if bad > .045: break
        tw, th = w, h
    return tw, th


def _sharp_enough(pair, box, form, own, cov, loop, size, limit):
    """(tw, th) and the pictures of that size: enlarged where the light would hide details of the skin that a small
    picture loses (more than 1 % of what it covers more than a tenth off)"""
    x0, y0, x1, y1 = box
    cut = [tuple(None if a is None else a[y0:y1, x0:x1] for a in t) for t in pair]
    H, W = y1 - y0, x1 - x0
    shown = lambda p, R: p[:, :, :3] if form == 'add' else p[:, :, :3] * p[:, :, 3:] + R[:, :,
            :3] * (1 - p[:, :, 3:])
    best = []
    for R, D, E in cut:
        q = picture(R, D, E, form, own)
        on = (q[:, :, :3].max(2) > .02) if form == 'add' else q[:, :, 3] > 0
        best.append((shown(q, R), on if cov is None else on & (cov > 0)))
    def make(w, h):
        less = _shrinker(cov, w, h, loop)
        P = [picture(less(R), less(D), None if E is None else less(E), form, own) for R, D, E in cut]
        off = 0.0
        for p, (R, _D, _E), (b, on) in zip(P, cut, best):
            if on.any():
                e = np.abs(shown(_resize(p, W, H) if (w, h) != (W, H) else p, R) - b).max(2)[on]
                off = max(off, float((e > .1).mean()), float((e > .035).mean()) / 4 if max(w, h) < 64 else 0.0)
        return off, P
    (w, h), (off, P) = size, make(*size)
    while off > .01:
        more = [(a, b) for a, b in ((2 * w, h), (w, 2 * h), (2 * w, 2 * h)) if a <= limit[0] and b <= limit[1]]
        if not more: break
        tries = [(make(a, b), (a, b)) for a, b in more]
        good = [t for t in tries if t[0][0] <= .01]
        t = good[0] if good else min(tries, key=lambda t: t[0][0] + .004 * t[1][0] * t[1][1] / 65536)
        if t[0][0] > .7 * off: break
        (off, P), (w, h) = t
    return w, h, P


def _moves_whole(m, ctx, geo, wrap):
    """how much of the picture would wrongly move along if it slid as it is: relief and shade that keep their place"""
    import bake3
    reads = bake3._reads(m)
    fixed = [k for k, n in (('ao', ('AOMap', 'OcclusionMap')), ('normal', ('NormalMap',)),
                            ('mask', ('LayerMaskMap',)), ('op1', ('OpacityMap1',)))
             if any(m['maps'].get(x) for x in n) and not bake3._is(reads[k][1], reads['base'][1])]
    if bake3.shader(m) == 'Unlit': fixed = [k for k in fixed if k not in ('ao', 'normal')]
    if not fixed: return 0.0
    if 'mask' in fixed or 'op1' in fixed: return 1.0
    small = {}
    def dec(n):
        if n not in small: small[n] = _less(ctx['maps'].get(n), SMALL)
        return small[n]
    a = _under(_bake(m, ctx, dec))
    b = _under(_bake(dict(m, maps={k: v for k, v in m['maps'].items()
                                   if k not in ('AOMap', 'OcclusionMap', 'NormalMap')}), ctx, dec))
    if a.shape != b.shape: return 1.0
    w = _share(geo, wrap, *a.shape[:2])
    return float((w * np.abs(a - b)[:, :, :3].max(2)).sum() / max(w.sum(), 1e-9))


def dress(model, shiny, g):
    """the model with its light passes: new meshes, materials and pictures; each motion's strengths in mot['glow'],
    its picture offsets in mot['slide']"""
    import switch2pkx as S, bake3
    C = S.C
    mats = model['materials']
    drawn, body = {}, 0.0
    for me in model['meshes']:
        mat = mats.get(me['material']) or {}
        if mat.get('skip') or (me.get('skip')
                               and not me.get('_appear')) or not me['triangles'] or not me.get('uv0'):
            continue
        drawn.setdefault(me['material'], []).append(me)
    for l in drawn.values():
        for _m, _T, A, _U in _geometry([m for m in l if not m.get('_appear') or m.get('_idle')], (1, 1, 0, 0)):
            body += float(A.sum())
    body = max(body, 1e-9)
    total = sum(len(m['triangles']) for l in drawn.values() for m in l)
    parsed, _slots, used = S._motions(model)
    names = [b['name'] for b in model['skeleton']]
    ends = np.array([f(np.array(m['positions'], float)[:, :3], 0) for l in drawn.values() for m in l
                     for f in (np.min, np.max)]) if drawn else np.zeros((1, 3))
    lift = LIFT * float(np.linalg.norm(ends.max(0) - ends.min(0)))
    new = dict(model, meshes=list(model['meshes']), materials=dict(mats), texture_data=dict(model['texture_data']))
    shiny = dict(shiny)
    old = set(model.get('_hideable') or ())
    hide = set(old)
    count = spent = 0
    # The console draws solid parts, then see-through ones that write depth (glass), then those that do not, each in
    # the order of the list. A light on solid skin goes with the glass and before it, or it is lost behind it (Inkay's
    # spots under its mantle) (studs, gems and pearls, set into the skin)
    dots = {n for n, c in g['curves'].items() if _dot(n, model['materials_raw'][n])
            or (_plain(model['materials_raw'][n])
                and any(p == 'EmissionIntensity' and r[0] < .02 for p, r in c['params']))}
    glass = [me for l in drawn.values() for me in l if mats[me['material']].get('translucent')
             and not mats[me['material']].get('no_depth') and mats[me['material']].get('kind') != 'add']
    at_root = any(len({_signature(C, names, w) for w in me['weights']}) != 1
                  or None in {_signature(C, names, w) for w in me['weights'][:1]} for me in glass)
    first = []
    def under(name): return bool(glass) and not mats[name].get('translucent')
    def put(name, mesh): (first if under(name) else new['meshes']).append(mesh)
    def seen(mot, name, n):
        v = (mot.get('visibility') or {}).get(name) if name in old else None
        return np.ones(n) if v is None else np.array([1.0 if v[min(f, len(v) - 1)] else 0.0 for f in range(n)])
    # parts that come and go by their own alpha
    for name, f in g['fade'].items():
        if name not in drawn: continue
        new['materials'][name] = dict(new['materials'][name], glow=True)
        for me in drawn[name]:
            hide.add(me['name'])
            for i in used:
                n = int(parsed[i]['frames']) + 1
                k = f.get(i)
                k = (k if k is not None else np.zeros(n)) * seen(parsed[i], me['name'], n)
                parsed[i].setdefault('glow', {})[me['name']] = k
                parsed[i].setdefault('visibility', {})[me['name']] = [bool(x > .02) for x in k]
    # parts whose picture slides
    curve = dict(g['curves'])
    whole = {}
    for name, off in g['slide'].items():
        mat = mats.get(name)
        if name not in drawn or not mat or not mat.get('albedo'): continue
        ctx = g['ctx'].get(('n', name))
        m = model['materials_raw'][name]
        if not ctx: continue
        geo = _geometry(drawn[name], mat.get('uv_transform', (1, 1, 0, 0)))
        hidden = not _at_rest(model, name)
        wrap = mat.get('wrap', (0, 0))
        if not geo: continue
        sp = m.get('_space')
        same = sp and sp[0] == 0 and bake3._is(sp[1], bake3._reads(m)['base'][1])
        wrong = _moves_whole(m, ctx, geo, wrap) if same else 1.0
        if not same or (wrong > .035 and not hidden):
            c = g['both'].get(name)
            if c is not None: curve[name] = c
            continue
        w = list(wrap)
        add = [0.0, 0.0]
        for k in (0, 1):
            if max(np.abs(d[:, k]).max() for d in off.values()) < .002: continue
            w[k] = sp[2][k]
            # (HSD adds a mirrored layer's scale to its V, which an animation's keys must hold)
            if k == 1 and w[k] == 2: add[1] = 1.0
        new['materials'][name] = dict(new['materials'][name], wrap=tuple(w))
        whole[name] = (off, add, g['jump'].get(name))
        if new['materials'][name].get('kind') == 'add': new['materials'][name]['glow'] = True
        for me in drawn[name]: _slides(parsed, used, me['name'], *whole[name])
    # the light passes (a light in an attack before one that goes out in a faint)
    weight = {i: .6 for k in ('damage', 'faint') for i in S.KIND_INDEX[k]}
    late = []
    with _Quick():
        for name in sorted(curve):
            mat = mats.get(name)
            if name not in drawn or not mat or not mat.get('albedo') or mat.get('skip'): continue
            geo = _geometry(drawn[name], mat.get('uv_transform', (1, 1, 0, 0)))
            wrap = new['materials'][name].get('wrap', (0, 0))
            raw = model['materials_raw'][name]
            ctx = g['ctx'].get(('n', name))
            if not geo or not ctx: continue
            rare = model['rare_materials_raw'].get(name)
            run = running(raw, rare, curve[name], ctx, g['ctx'].get(('r', name)), drawn[name], body, total,
                          weight) if name not in whole else None
            c = run['curve'] if run else curve[name]
            still = (lambda x: dict(x, floats=dict(x['floats'], LayerMaskScale5=0.0))) if run else lambda x: x
            if run: late.append((name, run))
            if c is None: continue
            c = dict(c, one=mat.get('cull', True), weight=weight, rare=(still(rare), raw, g['ctx'][('r', name)])
                     if rare is not None and rare is not raw and g['ctx'].get(('r', name)) else None)
            even = raw.get('_model') in ONE_SKIN and name.startswith('body_a')
            s = study(still(raw), c, ctx, geo, wrap, body, total, even)
            if not s: continue
            # the full pictures: skin and changed states, both looks
            looks = []
            for which, own, tex in (('n', model['materials_raw'], new['texture_data']),
                                    ('r', model['rare_materials_raw'], shiny)):
                cx = g['ctx'].get((which, name)) or ctx
                m = still(own.get(name) or raw)
                base = raw if which == 'r' else None
                skin = tex[mat['albedo']]
                R = _under(np.frombuffer(bytes(skin['rgba']), np.uint8).reshape(skin['height'], skin['width'],
                            4).astype(np.float32) / 255)
                r0 = _under(cx['skin'])
                Ds, Es = [], []
                q0 = _dim(m, cx) if float(r0[:, :, 3].min()) > .98 else None
                own = 1.0 if mat.get('unlit') else SHADE
                dull = np.array([own] * 3 + [1.0], np.float32)
                # (the skin at rest in shade as the game has it: a light that is always on is as bright there)
                if q0: q0 = _under(_bake(q0[0], cx, q0[1]))
                for v, inner in zip(s['states'], s['inner']):
                    x = _state(m, base, c['params'], v)
                    D = _under(_bake(x, cx, cx['maps'].get)) - r0
                    E = None
                    if q0 is not None:
                        E = _dim(x, cx)
                        E = _under(_bake(E[0], cx, E[1]))
                        go = E - q0
                        far = np.maximum(np.abs(D[:, :, :3]), np.abs(go[:, :, :3])).max(2)[:, :, None]
                        # (where the light hardly changes only the change; where it does, all of it)
                        E = go + (q0 - r0 * dull) * np.clip(far / .2, 0, 1) * (far > .012)
                    elif float(r0[:, :, 3].min()) > .98 and bake3.shader(m) == 'FresnelEffect' and all(
                            p.startswith('Emission') for p, _r in c['params']):
                        # (a channel full in the light may get in full what it needs in shade: it is cut there anyway,
                        #  and the facets of a crystal stay)
                        E = _shade(m, x, r0, D, dull)
                        D[:, :, :3] = np.where((r0 + D)[:, :, :3] > .996, np.maximum(D, E)[:, :, :3], D[:, :, :3])
                    for k, d, e in zip(inner, Ds, Es):
                        D = D - k * d
                        E = E - k * e if E is not None else None
                    Ds.append(D)
                    Es.append(E)
                if R.shape != r0.shape: R = r0
                looks.append((R, Ds, Es))
            # (a shiny picture of another size, Iron Crown's: both as large as the smaller one)
            if len({x[0].shape for x in looks}) > 1:
                h, w = min((x[0].shape[:2] for x in looks), key=lambda x: x[0] * x[1])
                fit = lambda a: a if a is None or a.shape[:2] == (h, w) else _resize(a, w, h).astype(np.float32)
                looks = [(fit(R), [fit(d) for d in Ds], [fit(e) for e in Es]) for R, Ds, Es in looks]
            # one more material and set of triangles a pass
            for j in range(len(s['states'])):
                pair = [(R, Ds[j], Es[j]) for R, Ds, Es in looks]
                H, W = pair[0][1].shape[:2]
                EDGE[0] = .5 if (raw.get('_model'), name) in FINE else .05
                WHOLE[0] = raw.get('_model') in PANELS
                if any(D.shape[:2] != (H, W) for _R, D, _E in pair): continue
                amount = np.maximum.reduce([np.abs(x[:, :, :3]).max(2) for _R, D, E in pair for x in (D, E)
                                            if x is not None])
                up = sum(float(D[:, :, :3].clip(0).sum()) for _R, D, _E in pair)
                down = sum(float((-D[:, :, :3]).clip(0).sum()) for _R, D, _E in pair)
                only = down < .04 * up and all(np.abs(D[:, :, 3]).max() < .05 or mat.get('kind') in ('pre', 'add')
                                               for _R, D, _E in pair)
                form, ways = _best(pair, _share(geo, wrap, H, W), only, own, name in dots)
                form = 'over' if even else form
                k = max(1, max(H, W) // 256)
                P = amount[:H // k * k, :W // k * k].reshape(H // k, k, W // k, k).max((1, 3)) > KEEP
                near = P.copy()
                for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                    near |= np.roll(P, (dy, dx), (0, 1))
                picked = [(me, T, UV, _kept(UV, wrap, near)) for me, T, _A, UV in geo]
                picked = [p for p in picked if p[3].any()]
                if not picked: continue
                every = np.concatenate([UV[keep] for _me, _T, UV, keep in picked])
                rect = []
                ink = amount > .012
                for ax, n in ((0, W), (1, H)):
                    loc, ok = _local(every[:, :, ax], wrap[ax])
                    if not ok or name in whole:
                        rect.append((0, n, False))
                        continue
                    line = np.nonzero(ink.any(0 if ax == 0 else 1))[0]
                    lo, hi = loc.min(), loc.max()
                    a = max(line.min() if len(line) else 0, int(math.floor(lo * n)) - 1)
                    b = min((line.max() if len(line) else n - 1) + 1, int(math.ceil(hi * n)) + 1)
                    pad = max(2, (b - a) // 48)
                    rect.append((max(0, a - pad), min(n, b + pad), True) if b > a else (0, n, False))
                (x0, x1, cu), (y0, y1, cv) = rect
                most = 512 if form == 'add' else 256
                tw, th = _pot(x1 - x0, most) if cu else min(most, W), _pot(y1 - y0, most) if cv else min(most, H)
                tw, th = _fine([x[y0:y1, x0:x1] for _R, D, E in pair for x in (D, E) if x is not None], tw, th)
                least = FINE.get((raw.get('_model'), name), 0)
                tw, th = max(tw, min(least, W)), max(th, min(least, H))
                key = 'glow_%s_%d' % (name, j)
                gm = '%s_glow%d' % (name, j)
                top = 512 if form == 'add' or s['area'][j][0] > .04 and spent < 1 << 20 else 256
                tw, th, pics = _sharp_enough(pair, (x0, y0, x1, y1), form, own, None if name in whole
                                                   else _cover(picked, wrap, H, W)[y0:y1, x0:x1], (not cu, not cv),
                                                   (tw, th), (max(tw, min(top, _pot(x1 - x0, top))),
                                                              max(th, min(top, _pot(y1 - y0, top)))))
                spent += tw * th * (1 if form == 'add' else 4) // 2
                if max(float((a[:, :, :3].max(2) if form == 'add' else a[:, :, 3]).max()) for a in pics) < .03:
                    continue
                for a, tex, tag in zip(pics, (new['texture_data'], shiny), ('', '_rare')):
                    tex[key] = {'name': key + tag, 'width': tw, 'height': th,
                                'rgba': (a * 255 + .5).astype(np.uint8).tobytes(), 'source': (tw, th, None)}
                new['materials'][gm] = {'albedo': key, 'uv_transform': (1.0, 1.0, 0.0, 0.0),
                                        'wrap': (1 if cu else wrap[0], 1 if cv else wrap[1]), 'translucent': True,
                                        'kind': 'add' if form == 'add' else 'over', 'unlit': form != 'lit' if ways
                                        else up >= down, 'cull': True, 'no_depth': not under(name),
                                        'last': not under(name), 'under': under(name), 'glow': True}
                for me, T, UV, keep in picked:
                    gname = 'glow%d_%s' % (count, me['name'])
                    count += 1
                    q = UV.copy()
                    for ax, (a, b, crop), n in ((0, rect[0], W), (1, rect[1], H)):
                        if crop: q[:, :, ax] = (_local(UV[:, :, ax], wrap[ax])[0] * n - a) / (b - a)
                    pm = _pass_mesh(C, me, T, keep, q, gname, gm, names, _low(me, T, keep, lift) if name in dots
                                    else lift, not mat.get('cull', True), under(name) and at_root
                                    and me['name'] not in old)
                    put(name, pm)
                    hide.add(gname)
                    if name in whole: _slides(parsed, used, gname, *whole[name])
                    for i in used:
                        mot = parsed[i]
                        n = int(mot['frames']) + 1
                        st = s['strength'].get(i)
                        v = (st[:, j].copy() if st is not None else np.zeros(n)) * seen(mot, me['name'], n)
                        mot.setdefault('glow', {})[gname] = v
                        mot.setdefault('visibility', {})[gname] = [False] * n
    # the lights that run, over the others: white pictures with an opacity of their own (8 bits of it), coloured by
    # the material
    for name, run in late:
        mat = mats[name]
        wrap = run['wrap']
        add = [0.0, 1.0 if wrap[1] == 2 else 0.0]
        for j, l in enumerate(run['lights']):
            key = 'run_%s_%d' % (name, j)
            gm = '%s_run%d' % (name, j)
            H, W = l['pics'][0].shape
            tw, th = _fine([np.repeat(p[:, :, None], 3, 2) for p in l['pics']], W, H)
            for p, t, tex, tag in zip(l['pics'], l['tint'], (new['texture_data'], shiny), ('', '_rare')):
                px = np.full((th, tw, 4), 255, np.uint8)
                px[:, :, 3] = (np.clip(_resize(p[:, :, None], tw, th)[:, :, 0], 0, 1) * 254 + .5).astype(np.uint8)
                tex[key] = {'name': key + tag, 'width': tw, 'height': th, 'rgba': px.tobytes(),
                            'source': (tw, th, None), 'tint': tuple(float(x) for x in np.clip(t, 0, 1))}
            new['materials'][gm] = {'albedo': key, 'uv_transform': (1.0, 1.0, 0.0, 0.0), 'wrap': wrap,
                                    'translucent': True, 'kind': 'over', 'unlit': l['unlit'], 'cull': True,
                                    'no_depth': not under(name), 'last': not under(name), 'under': under(name),
                                    'glow': True}
            for (me, T, _A, UV), keep in zip(run['geo'], l['keep']):
                if not keep.any(): continue
                gname = 'glow%d_%s' % (count, me['name'])
                count += 1
                pm = _pass_mesh(C, me, T, keep, UV, gname, gm, names, 1.6 * lift, not mat.get('cull', True),
                                under(name) and at_root and me['name'] not in old)
                put(name, pm)
                hide.add(gname)
                _slides(parsed, used, gname, l['off'], add)
                for i in used:
                    mot = parsed[i]
                    n = int(mot['frames']) + 1
                    v = l['strength'].get(i)
                    mot.setdefault('glow', {})[gname] = (v if v is not None else np.zeros(n)) * seen(mot,
                            me['name'], n)
                    mot.setdefault('visibility', {})[gname] = [False] * n
    new['_hideable'] = hide
    if first:
        k = next((i for i, me in enumerate(new['meshes'])
                  if (new['materials'].get(me['material']) or {}).get('translucent')), len(new['meshes']))
        new['meshes'][k:k] = first
    return new, shiny


def _slides(parsed, used, mesh, off, add, jump=None):
    """a mesh's texture translation in every motion (the engine keeps a texture's place until another motion names
    it)"""
    for i in used:
        n = int(parsed[i]['frames']) + 1
        d = off.get(i)
        d = np.zeros((n, 2)) if d is None else d
        parsed[i].setdefault('slide', {})[mesh] = (-d[:, 0] + add[0], d[:, 1] + add[1])
        # (apart: ground takes the two above as a pair)
        if jump and i in jump: parsed[i].setdefault('slide_jumps', {})[mesh] = jump[i]


def _uv_keys(C, v, line, held=None):
    """keys of a sliding picture: straight lines, a jump from cell to cell held to its frame"""
    d = np.diff(v)
    n = len(v)
    jump = np.zeros(max(n - 1, 1), bool)
    for k in range(n - 1):
        a = abs(d[k])
        if a < .06: continue
        like = any(0 <= q < n - 1 and d[q] * d[k] > 0 and .4 <= abs(d[q]) / a <= 2.5 for q in (k - 1, k + 1))
        jump[k] = a > .3 or not like or (held is not None and len(held) == n and bool(held[k]))
    V, cut = [], []
    for z, f in enumerate(line):
        f = min(float(f), n - 1)
        a = int(f)
        b = min(a + 1, n - 1)
        V.append(float(v[a]) if a == b or jump[min(a, n - 2)] else float(v[a] + (v[b] - v[a]) * (f - a)))
        if z + 1 < len(line):
            g = min(float(line[z + 1]), n - 1)
            cut.append(bool(jump[a:max(a + 1, int(math.ceil(g)))].any()) if n > 1 else False)
    last = len(V) - 1
    keys = []
    s = 0
    while s <= last:
        e = s
        while e < last and not cut[e]: e += 1
        part = V[s:e + 1]
        if max(part) - min(part) < 1e-4: keys.append((s, part[0], True))
        else: keys += [(s + k, part[k], s + k == e) for k in C.thin(part, .002)]
        s = e + 1
    if len(keys) < 2 or keys[-1][0] < last: keys.append((max(last, keys[-1][0] + 1), V[-1], True))
    return [C.IRKeyframe(frame=float(f), value=float(x), interpolation=C.Interpolation.CONSTANT if hold
                         else C.Interpolation.LINEAR) for f, x, hold in keys]


def lamp(m, meshes, decode, target, bake):
    """how far from the game a material's look is in shade: (shaded as skin, shining by itself), a mean over its
    surface. The Iron Pokemon's panels and Gourgeist's cut-out face are all light: shaded as skin they go brown where
    they turn from it"""
    import bake3
    if bake3.is_eye(m) or bake3.shader(m) in ('Unlit', 'FresnelEffect') or bake3.opacity(m)[0] != 'solid' or max(
            [v or 0 for k, v in m['floats'].items() if k.startswith('EmissionIntensity')] or [0]) < .05:
        return None
    small = {}
    def dec(n):
        if n not in small: small[n] = _less(decode(n), SMALL)
        return small[n]
    arr = lambda t: np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'],
            4).astype(np.float32)[:, :, :3] / 255
    maps = {n: dec(n) for n in map(m['maps'].get, MAPS) if n}
    q = _dim(m, {'maps': maps})
    on = arr(bake([dict(m)], meshes, dec, target, None))
    off = arr(bake([dict(q[0])], meshes, q[1], target, None))
    geo = _geometry(meshes, (m.get('_space') or (0, (1, 1, 0, 0)))[1])
    if not geo or on.shape != off.shape: return None
    w = _share(geo, (m.get('_space') or (0, 0, (0, 0)))[2], *on.shape[:2])
    w /= max(w.sum(), 1e-9)
    return round(float((np.abs(on * SHADE - off).max(2) * w).sum()),
                 4), round(float((np.abs(on - off).max(2) * w).sum()), 4)


def _is_lamp(x, name, model):
    """the panels, and the pumpkins' faces (other parts that are all light in their game, Xerneas's antlers or
    Golett's seals, would look different at rest)"""
    import bake3
    m = (model.get('materials_raw') or {}).get(name)
    if not x or not m or not (x[0] > LAMP and x[1] < x[0] / 3): return False
    return bake3.shader(m).startswith('InsideEmissionParallax') or (m.get('_model') or '')[:6] in PUMPKINS


def _sharp(m):
    """a cut-out part the cut is already made for (_cut_first): bake3 also thins it by the threshold it is cut at
    (Archaludon's lightning came out at .37 of its strength)"""
    m['floats']['DiscardValue'] = 1.0
    return m


def _cut_first(m, decode):
    import bake3
    own = m['maps'].get('BaseColorMap')
    at = m.setdefault('_cut_at', m['floats'].get('DiscardValue') or .5)
    at = at if at < 1 else .5
    return lambda n: bake3._cut(decode(n), at) if n and n == own and decode(n) else decode(n)


def _image(S, t, n, max_size):
    """a pass's picture: see-through in eight steps however few soft texels it has (the converter gives such a picture
    one bit of it, which cost thin lines their light and drew dark borders)"""
    import dataclasses
    C = S.C
    im = C._make_ir_image(S._tex(t), n, max_size)
    if C.ALPHA_KIND.get((im.name, im.image_id)) == 'cut' and im.gx_format_override == C.GXTextureFormat.AUTO:
        C.ALPHA_KIND[(im.name, im.image_id)] = 'blend'
        im = dataclasses.replace(im, gx_format_override=C.GXTextureFormat.RGB5A3)
    return im


def install():
    import trinity, switch2pkx as S, skinbake as SB, legs_fix, bake3
    C = S.C
    # what the motions move, once the model is read
    load = trinity.load
    def load_moves(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, *a, **k):
        model = load(fs, folder, model_id, max_texture, motion_names, layout, *a, **k)
        WATCH.update(names=set(), ctx=None, sharp=set())
        LAMPS.clear()
        g = plan(model, (fs, folder, layout, model_id))
        read = model.get('_faces')
        for n in [n for n in (read or {}).get('mats') or () if g
                  and any(n in g[k] for k in ('curves', 'fade', 'slide', 'both'))
                  and _dot(n, model['materials_raw'][n])]:
            del read['mats'][n]  # (one of the two draws it)
        if read and not read.get('mats'): del model['_faces']
        model['_glow_on'] = True
        if g:
            model['_glow'] = g
            WATCH.update(names=set(g['curves']) | set(g['slide']), ctx=g['ctx'], model=model,
                         sharp={n for n in set(g['slide']) | set(g['fade'])
                                if bake3.opacity(model['materials_raw'][n])[0] == 'cut'})
        return model
    trinity.load = load_moves
    # the skin's own bake: its pictures and meshes kept for the materials that move
    bake = SB.bake_texture
    def bake_texture(mats, meshes, decode, target, log=None):
        if len(mats) == 1 and mats[0]['name'] in WATCH.get('sharp', ()):
            mats, decode = [_sharp(mats[0])], _cut_first(mats[0], decode)
        t = bake(mats, meshes, decode, target, log)
        for m in mats:
            if m['name'] not in LAMPS: LAMPS[m['name']] = lamp(m, meshes, decode, target, bake)
        if WATCH['ctx'] is not None:
            for m in mats:
                n = m['name']
                if n in WATCH['names']:
                    raw = WATCH['model']['materials_raw'].get(n)
                    which = 'n' if raw is m else 'r' if WATCH['model']['rare_materials_raw'].get(n) is m else None
                    if which:
                        WATCH['ctx'][(which, n)] = {'meshes': meshes, 'target': target,
                                                    'maps': dict({x: decode(x) for x in map(m['maps'].get, MAPS)
                                                                  if x}, **{'#white': WHITE}),
                                                    'skin': np.frombuffer(bytes(t['rgba']),
                                    np.uint8).reshape(t['height'], t['width'], 4).astype(np.float32) / 255}
        return t
    SB.bake_texture = bake_texture
    # the passes, just before the model is written
    pair = S.convert_pair
    def convert_pair(model, shiny_textures, *a, **k):
        if not model.get('_glow_on'): return pair(model, shiny_textures, *a, **k)  # (Sword's)
        g = model.get('_glow')
        shine = [n for n, x in LAMPS.items() if _is_lamp(x, n, model) and n in model['materials']
                 and not model['materials'][n].get('unlit')]
        if shine:
            model = dict(model, materials=dict(model['materials'],
                                               **{n: dict(model['materials'][n], unlit=True) for n in shine}))
        if g:
            model, shiny_textures = dress(model, shiny_textures, g)
            WATCH.update(names=set(), ctx=None, model=None)
        return pair(model, shiny_textures, *a, **k)
    S.convert_pair = convert_pair
    moves = S._motions
    def motions(model):  # (asked last by the writer itself, when every plug-in has had the motions)
        out = moves(model)
        if any(m.get('_glow') and m.get('_lift') for m in model['meshes']) and any(r.get('_model') in HELD
                for r in (model.get('materials_raw') or {}).values()):
            _hold(model, out[0], out[2])
        for k in {r.get('_model') for r in (model.get('materials_raw') or {}).values()} & set(DOOR):
            _door(model, out[0], out[2], *DOOR[k])
        return out
    S._motions = motions
    # a pass adds its light, or lies over the body
    mk = S._material
    def _material(mat, textures, images, max_size, log):
        t = textures.get(mat.get('albedo')) if mat and mat.get('glow') else None
        if t and t['name'].startswith('glow_') and t['name'].lower() not in images:
            images[t['name'].lower()] = _image(S, t, 0x7000 + len(images), max_size)
        out = mk(mat, textures, images, max_size, log)
        if mat and mat.get('glow'): out._glow = True
        if mat and mat.get('under'):  # (drawn with the glass, but writing no depth itself)
            if out.fragment_blending is None:
                out.fragment_blending = S.FragmentBlending(effect=S.OutputBlendEffect.ALPHA_BLEND,
                                                           source_factor=S.BlendFactor.SRC_ALPHA,
                                                           dest_factor=S.BlendFactor.INV_SRC_ALPHA,
                                                           alpha_test_threshold_0=4, alpha_test_threshold_1=7,
                                                           alpha_test_op=0, depth_compare=3)
            out.no_depth_update = False
            out.fragment_blending.no_depth_update = True
        t = textures.get(mat.get('albedo')) if mat else None
        # (it goes with the picture, so the shiny has its own)
        if t and t.get('tint'): out.diffuse_color = tuple(t['tint']) + (1.0,)
        return out
    S._material = _material
    shows = S._shows
    S._shows = lambda mat, hide: mat if getattr(mat, '_glow', False) else shows(mat, hide)
    # its strength in each motion
    sample = C._sample_animations
    def sampled(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable, hit_motion=None):
        legs_fix.LAST.pop('timeline', None)
        out = sample(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable,
                     hit_motion=hit_motion)
        _s, tracks, _l, lines = out
        again = legs_fix.LAST.get('timeline')
        ids = {f['id']: mn for mn, _m, f in geometry}
        for i in used:
            glow = parsed[i].get('glow') or {}
            slide = parsed[i].get('slide') or {}
            line = again if again is not None and i == hit_motion else lines[i]
            made = {}
            for mn, _mat, f in geometry:
                if mn not in slide: continue
                u, v = slide[mn]
                z = (parsed[i].get('slide_jumps') or {}).get(mn)
                k = (u.tobytes(), v.tobytes(), None if z is None else z.tobytes())
                if k not in made:
                    made[k] = (_uv_keys(C, u, line, None if z is None else z[:, 0]),
                               _uv_keys(C, v, line, None if z is None else z[:, 1]))
                tracks.setdefault(i, []).append(C.IRMaterialTrack(material_mesh_name=f['id'], alpha=[],
                            loop=i in C.IDLE_SLOTS, texture_uv_tracks=[C.IRTextureUVTrack(texture_index=0,
                                    translation_u=list(made[k][0]), translation_v=list(made[k][1]))]))
            for t in tracks.get(i, ()):
                v = glow.get(ids.get(t.material_mesh_name))
                if v is None or not t.alpha: continue
                k = np.interp(np.array(line, float), np.arange(len(v)), v)
                t.alpha = [C.IRKeyframe(frame=float(f), value=(1.0 - float(k[f])) / 255.0,
                                        interpolation=C.Interpolation.LINEAR) for f in C.thin([float(x) for x in k],
                            .008)]
        return out
    C._sample_animations = sampled
