"""What a material of the newer games says about itself: its shader and settings, how it covers what is behind it, where it
reads its pictures."""
from named import CLIP, COVER, FLAT, LAID, OVER, SHELL, SOLID

IDENT = (1.0, 1.0, 0.0, 0.0)          # (a placement: scale across and down, offset across and down)
FACING = 0.30                         # (the mean of 1 - facing over a round part seen from the front)
# (Scarlet's colours are lifted as Z-A's are by IK_GAIN: its menu icons are 1.67 times our skins in light, Z-A's 1.44. Up to
# white, the hue kept: skin3's knee)
LIFTS = {'scarlet': 1.25}
# (Legends: Arceus keeps its colours darker than the later games and lights its world brighter: its menu icons are 2.43 times
# our skins in light, Z-A's 1.57 times, alike in every colour)
DARK = {'arceus': 1.7}
LID_AT = ('UVScaleOffset2', 'UVScaleOffset3', 'UVScaleOffset4')      # (the eyelids' own placements: eyes.lid_parts)


def shader(m):
    return m['shader'][0][0] if m['shader'] else ''


def params(m):
    return dict(sum((list(p.items()) for _n, p in m['shader']), []))


def is_eye(m):
    return shader(m) in ('Eye', 'EyeClearCoat') or params(m).get('EnableEyeOptions') == 'True'


def lift_of(m, other=1.0):
    """how much brighter a game shows its colours than its numbers say"""
    game = str(m.get('_game') or '')
    return next((v for g, v in LIFTS.items() if game.startswith(g)), other)


def _covers(m):
    """whether a material's layers lie over its picture instead of colouring it (COVER)"""
    eye = is_eye(m)
    return any(a == m.get('_model') and (b in m['name'] if eye else b == m['name']) for a, b in COVER)


def _flat(m):
    return (m.get('_model'), m.get('name')) in FLAT or str(m.get('name')).endswith('_far')


def opacity(m, own=False):
    """(kind, share): solid; cut at `share`; straight: blended by its alpha; pre: premultiplied (glow counts); add.
    own: as the game draws it, though it is made solid here (OVER)"""
    kind = (m.get('alpha_type') or 'Opaque').lower()
    p, f, me = params(m), m['floats'], (m.get('_model'), m.get('name'))
    if me in CLIP:
        return 'cut', CLIP[me]
    if shader(m) in ('Eye', 'EyeClearCoat') or me in SOLID or (not own and me in OVER):
        return 'solid', 1.0
    if kind == 'opaque':
        return ('cut', f.get('DiscardValue') or 0.5) if p.get('EnableAlphaTest') == 'True' else ('solid', 1.0)
    lo, hi = f.get('FresnelAlphaMin'), f.get('FresnelAlphaMax')
    k = 1.0 if lo is None or hi is None else min(1.0, max(0.0, lo + (hi - lo) * FACING))
    k = SHELL.get(me, (k,))[0]
    if me in LAID:
        return 'straight', k
    return ('add' if kind == 'add' else 'pre' if 'premulti' in kind else 'straight'), k


def rim_share(f):
    """how much of a FresnelBlend's rim colour a round part shows on average, seen from the front"""
    lo, hi, p = f.get('FresnelAlphaMin') or 0.0, f.get('FresnelAlphaMax') or 0.0, f.get('FresnelPower') or 1.0
    return max(0.0, min(1.0, lo + (hi - lo) * 2.0 / ((p + 1) * (p + 2))))


def gain(c, k):
    """brighter by k, or as far as its strongest channel goes: past it a pale colour turned white (Igglybuff)"""
    t = max(c[:3])
    k = min(k, 1.0 / t) if t > 1e-6 else 1.0
    return tuple(x * max(1.0, k) for x in c[:3]) + tuple(c[3:])


def unused(m, k):
    """a layer black in its colour and its shadow: a slot left empty (Mega Alakazam's materials share one mask), or
    truly black (Swablu's eyes)?"""
    c, s = m['vec4'].get('BaseColorLayer%d' % k), m['vec4'].get('ShadowingColorLayer%d' % k)
    if not c or tuple(c[:3]) != (0.0, 0.0, 0.0) or (s and tuple(s[:3]) != (0.0, 0.0, 0.0)):
        return False
    if is_eye(m):
        return False                                                 # (a pupil, the ring round it: Kyogre's, Swampert's)
    o = (m.get('_twin') or {}).get('BaseColorLayer%d' % k)
    if o and 0 < max(o[:3]) < .1:
        return False                                                 # (all but black in the other colouring: inside Pinsir's mouth)
    e = m['vec4'].get('EmissionColorLayer%d' % k)
    return not e or tuple(round(x, 2) for x in e[:3]) == (1.0, 1.0, 1.0)


# ---- placements ----
def _is(a, b):
    return all(abs(x - y) < 1e-3 for x, y in zip(a, b))


def _over(a, b):
    """the placement b applied to what a gives"""
    return (a[0] * b[0], a[1] * b[1], a[2] * b[0] + b[2], a[3] * b[1] + b[3])


def _rel(read, sp):
    """a map's placement seen from the baked space"""
    (a, b, c, d), (su, sv, ou, ov) = sp[1], read[1]
    return (su / a, sv / b, ou - c * su / a, ov - d * sv / b)


def _reads(m):
    """{map: (UV set 0/1, placement)} for one material. UVIndexLayerMask, UVIndexAO, UVIndexLayer5: -1 as the colour picture,
    0 the mesh's first UV set as it is, 1 its second"""
    V, p, ix = m['vec4'], params(m), m.get('_ints') or {}

    def fix(q):
        return (q[0] or 1.0, q[1] or 1.0, q[2], q[3])
    base = fix(V.get('UVScaleOffset') or IDENT)
    out = {'base': (0, base), 'normal': (0, fix(V['UVScaleOffsetNormal']) if p.get('EnableUVScaleOffsetNormal') == 'True' and V.get('UVScaleOffsetNormal') else IDENT)}

    def own(idx, place):
        if idx is None or idx == -1:
            return (0, _over(base, place) if place else base)
        return (1 if idx == 1 else 0, place or IDENT)
    mt = fix(V['UVScaleOffsetLayerMask']) if p.get('EnableLayerMaskUVTransform') == 'True' and V.get('UVScaleOffsetLayerMask') else None
    out['mask'] = own(ix.get('UVIndexLayerMask'), mt)
    ao = ix.get('UVIndexAO', 0)
    out['ao'] = (0, base) if ao == -1 else (1 if ao == 1 else 0, IDENT)
    out['op1'] = own(ix.get('UVIndexLayer5', 0), fix(V['UVScaleOffset5']) if V.get('UVScaleOffset5') else None)
    out['emt'] = (0, base)
    if shader(m) == 'FresnelEffect':
        # (the surface: colour and relief, on the body's own layout; the inner picture on the gem's)
        k = 1 if ix.get('UVIndexLayer1') == 1 else 0
        out['base'] = (k, base)
        out['normal'] = (k, IDENT)
        out['alb2'] = (0, fix(V['UVScaleOffset1']) if V.get('UVScaleOffset1') else IDENT)
    return out


def space_of(m, reads, has, meshes=None):
    """the space a material is baked in: (UV set, placement, wrap modes). has: {map: whether it has a picture of its own}"""
    wraps = m.get('_wraps') or {}
    name = {'base': 'BaseColorMap', 'mask': 'LayerMaskMap', 'op1': 'OpacityMap1', 'alb2': 'BaseColorMap1'}
    if shader(m) == 'FresnelEffect':
        q = reads['alb2']
        return q + ((wraps.get('BaseColorMap1') or (0, 0)) if has.get('alb2') else (0, 0),)
    c = [k for k in ('base', 'mask', 'op1') if has.get(k) and reads[k][0] == 0]
    if any(has.get(k) and reads[k][0] for k in ('mask', 'op1')) and not _is(reads['base'][1], IDENT):
        return (0, IDENT, (0, 0))                                    # (a mask on the second layout, over a mirrored half)
    if not c:
        return reads['base'] + (wraps.get('BaseColorMap') or m.get('_wrap') or (0, 0),)
    k = min(c, key=lambda k: abs(reads[k][1][0] * reads[k][1][1]))
    # (the wrap is the picture's own: a plain colour map beside it often says "repeat" where the mask is mirrored, and one half
    # of the body then read the wrong layers: Toucannon's beak, Mega Diancie's ribbons)
    own = {q: tuple(wraps.get(name[q]) or (q == 'base' and m.get('_wrap')) or (0, 0)) for q in c if _is(reads[q][1], reads[k][1])}
    if len(set(own.values())) > 1:
        a, b, u, v = reads[k][1]
        past = [False, False]
        for ax, s, o in ((0, a, u), (1, b, v)):
            q = [t[ax] * s + o for me in meshes or () for t in me.get('uv0') or ()]
            past[ax] = bool(q) and (min(q) < -.01 or max(q) > 1.01)
        if any(past[ax] and len({w[ax] for w in own.values()}) > 1 for ax in (0, 1)):
            return (0, IDENT, (0, 0))
    return reads[k] + (own.get('base') or own[k],)


def turned(mats):
    """every placement as (scale, offset) alone: its centre worked in, its offset scaled. A placement moves the picture by its
    offset (up and to the right) and scales it round its centre: (uv - centre - offset) x scale + centre on the games' own
    axes, + offset on the turned V; the centre is UVCenterN where the file names one (eyes: 0.5), 0 elsewhere"""
    for m in mats.values():
        V = m['vec4']
        if params(m).get('UVTransformMode') == 'T' and V.get('UVScaleOffset'):
            V['UVScaleOffset'] = (1.0, 1.0) + tuple(V['UVScaleOffset'][2:])   # (moved only: the scale is not used)
        for k, c in list(V.items()):
            if not k.startswith('UVScaleOffset') or len(c) != 4 or k in LID_AT:
                continue
            e = V.get('UVCenter' + (k[13:] or '0')) or (0.0, 0.0)
            a, b = c[0] or 1.0, c[1] or 1.0
            V[k] = (c[0], c[1], (-c[2] - e[0]) * a + e[0], (c[3] - e[1]) * b + e[1])
