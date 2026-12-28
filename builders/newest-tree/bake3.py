"""The skins of the newer games (Scarlet, Legends: Arceus, Legends: Z-A), baked with all their materials say. install() puts
this over the bake of the shared skinbake module; the pixels are made by skin3 (skin3.c).

What it reads beyond the shared bake:
  - the idle's own material values: a glow is what the battle idle really holds it at;
  - solid parts are solid: an 'Opaque' material's texture alpha is left over from elsewhere (Zekrom's wings and tail), and an
    eye's is never its opacity;
  - the fifth colour layer (BaseColorLayer5 through OpacityMap1), each layer's strength (LayerMaskScaleN), the masks' own
    placement (UVScaleOffsetLayerMask, UVScaleOffset5), the material's own BaseColor;
  - EnableLerpBaseColorEmission: a glow takes the colour's place by its share, it is not added on top;
  - the see-through share: texture alpha x BaseColor alpha x the facing Fresnel share, and in 'BlendPreMultiAlpha' the glow
    counts though the texture is clear (Solosis's jelly); 'Add' is light added to what is behind;
  - the clear coat's highlight on an eye that has one (EnableHighlight with its own light, EmissionIntensityLayer5).
A body whose picture is a mirrored half (UVScaleOffset 2,1) often has its occlusion, sometimes its colour mask (Croconaw's
belly), laid out over the whole of it. The skin is baked in the picture's space, or in the whole body's where a colour mask
needs it (materials.space_of)."""
import copy
import math
import os
import struct
import sys

import numpy as np

import encoders
import eyes
import finish
import sheets
from eyes import _lid_parts
from materials import DARK, IDENT, LID_AT, _covers, _flat, _is, _reads, _rel, gain, is_eye, lift_of, opacity, params, rim_share, shader, space_of, unused
from materials import turned as _turned
from named import (BARE, BURN, CLIP, CLOSED, DOME, EYEBALLS, FIRST, FLAME, FLAME_RARE, GLEAM, GONE, GROUND, HOLD, ICON, LAID, LAMP, LIFT, LIGHT, MATT,
                   NOSPOT, ON_IRIS, ONCE, OVER, PART, PROBE, RIMMED, ROUND, SAIL, SHADED, SHARE, SHELL, SPREAD, STEADY, STEEL, STRIPS, TUCK, UNDER, WHITE)
from sheets import raise_flames as _raise

GLOW_ADD = 1.0                        # (a glow added on top)
# (an iris is metal in these games: it shows a third of its colour by the room it mirrors, the rest is its own glow. Read off
# the icons: Deerling's near black, Cottonee's orange, Sprigatito's red)
EYE_METAL = 0.35
GLOWS = 0.6                           # (a part whose picture is this much its own glow is drawn without the light)
BEHIND = (.18, .18, .18)              # (what is usually behind a see-through part, in light: a body of middling colour, the ground of an arena)
EYE_SEEN = .7                         # (an eye with fewer texels than this for each point of the screen, its Pokemon filling it, may be made finer)
LID_STEP = .02                        # (how finely an eyelid's weights are kept)
ORIG = {}                             # (the shared functions this module stands before)
PLAIN = {}                            # ({picture: its values are light, not sRGB})
CLEAR = set()                         # (a Sword model's see-through materials)
FORCE, OWN_SIZE = [], {}
_cut = finish.cut


# ---- the idle's values ----
def apply_idle(mats, tracks, frames, base=None, own=()):
    """puts what the idle holds each parameter at (its mean; a moving picture's first frame) into the materials.
    base: the normal look's materials; a colour the idle repeats unchanged says nothing about the shiny's.
    own: (material, parameter)s a colour variant sets: the shared clip holds the first variant's (Ogerpon's green)"""
    import mattracks as K
    step = max(1, int(frames) // 32)
    F = list(range(0, max(1, int(frames) + 1), step))
    for name, ps in tracks.items():
        m = mats.get(name)
        if not m:
            continue
        b = (base or mats).get(name) or m
        for p, ch in ps.items():
            if (name, p) in own:
                continue
            if is_eye(m) and (p in LID_AT or p.startswith('UVRotation')):
                s = m['vec4'].get(p) or IDENT
                m.setdefault('_held', {})[p] = tuple(K.at(c, 0, d) for c, d in zip(ch, s)) if p in LID_AT else K.at(ch[0], 0, 0.0)
                continue
            if p in m['floats'] or p.startswith(('EmissionIntensity', 'LayerMaskScale')):
                if p.startswith('UVRotation'):
                    continue
                m['floats'][p] = sum(K.at(ch[0], f, m['floats'].get(p) or 0.0) for f in F) / len(F)
            elif p in m['vec4']:
                s = b['vec4'].get(p) or m['vec4'][p]
                if p.startswith('UVScaleOffset'):
                    if is_eye(m):                                    # (a glance: the eyes look straight ahead)
                        continue
                    v = tuple(K.at(c, 0, d) for c, d in zip(ch, s))
                    if p != 'UVScaleOffset' or not any(abs(x - y) > 1e-3 for x, y in zip(v[:2], s[:2])):
                        m['vec4'][p] = v
                    continue
                v = tuple(sum(K.at(c, f, d) for f in F) / len(F) for c, d in zip(ch, s))
                if any(abs(x - y) > .004 for x, y in zip(v, s)):
                    m['vec4'][p] = v


# ---- pictures and the space they are baked in ----
def _size(t):
    return (t.get('source') or (t['width'], t['height']))[:2] if t else (0, 0)


def _plain(t):
    """a picture of one colour"""
    if not t or max(_size(t)) <= 32:
        return True
    px = t['rgba']
    return px[:4] * (len(px) // 4) == bytes(px) if len(px) <= 1 << 16 else False


def _folds(meshes, sp):
    """whether the meshes run past the baked picture's edge (its texels then belong to more than one place)"""
    key = 'uv1' if sp[0] else 'uv0'
    a, b, c, d = sp[1]
    us = [u[0] * a + c for me in meshes for u in me.get(key) or ()]
    vs = [u[1] * b + d for me in meshes for u in me.get(key) or ()]
    return bool(us) and (max(us) - min(us) > 1.02 or max(vs) - min(vs) > 1.02 or
                         math.floor(min(us) + .02) != math.floor(max(us) - .02) or math.floor(min(vs) + .02) != math.floor(max(vs) - .02))


def _edges(meshes, sp):
    """(across, down): the meshes stay inside the picture, so what lies past its edge is that edge, not its far side
    (a pale line down Gengar's front)"""
    key = 'uv1' if sp[0] else 'uv0'
    a, b, c, d = sp[1]
    out = []
    for k, s, o in ((0, a, c), (1, b, d)):
        q = [u[k] * s + o for me in meshes for u in me.get(key) or ()]
        out.append(bool(q) and min(q) > -.002 and max(q) < 1.002)
    return tuple(out)


def _texels(meshes, sp, w, h):
    """how many texels of a picture w x h a unit of the meshes' surface has"""
    a = s = 0.0
    su, sv = sp[1][:2]
    for me in meshes:
        uv = me.get('uv%d' % sp[0])
        if not uv or not me['triangles']:
            continue
        P, U, T = np.array([p[:3] for p in me['positions']], float), np.array([z[:2] for z in uv], float) * (su, sv), np.array(me['triangles'], int).reshape(-1, 3)
        s += float(np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1).sum())
        x, y = U[T[:, 1]] - U[T[:, 0]], U[T[:, 2]] - U[T[:, 0]]
        a += float(np.abs(x[:, 0] * y[:, 1] - x[:, 1] * y[:, 0]).sum())
    return math.sqrt(a * w * h / s) if s > 0 else 0.0


def _gain(a, b):
    """the share of a finer picture b that lies more than 16 of 255 off the coarser a as the console's card enlarges it"""
    A, B = (np.frombuffer(bytes(t['rgba']), np.uint8).reshape(t['height'], t['width'], 4).astype(np.float32) for t in (a, b))
    fy, fx = B.shape[0] // A.shape[0], B.shape[1] // A.shape[1]
    for ax, f in ((0, fy), (1, fx)):
        if f == 1:
            continue
        n = A.shape[ax]
        x = (np.arange(n * f) + .5) / f - .5
        i = np.floor(x).astype(int)
        w = (x - i).astype(np.float32).reshape((-1, 1, 1) if ax == 0 else (1, -1, 1))
        A = np.take(A, i % n, ax) * (1 - w) + np.take(A, (i + 1) % n, ax) * w
    return float((np.abs(A[:, :, :3] - B[:, :, :3]).max(2) > 16).mean())


def _tri_bytes(meshes, SB):
    """skinbake's vertices, each with its second UV behind it"""
    d = SB._tri_bytes(meshes)
    out = bytearray(d[:4])
    at = 4
    for me in meshes:
        if not me['uv0'] or not me['normals']:
            continue
        U = me.get('uv1') or me['uv0']
        for tri in me['triangles']:
            for v in tri:
                out += d[at:at + 36] + struct.pack('<2f', U[v][0], U[v][1])
                at += 36
    assert at == len(d)
    return bytes(out)


# ---- the colours of the layers ----
def _shown(alb, msk, meshes, reads, wraps):
    """[the colour, in light, that most of the body has in the picture where layer 1..4 is the uppermost]; None for a layer that
    is nowhere. Read where the body uses its pictures, each triangle by its size"""
    at, by = {0: [], 1: []}, []
    for me in meshes:
        if not me['triangles'] or not me.get('uv0'):
            continue
        T, P = np.array(me['triangles']), np.array(me['positions'], float)
        s = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1)
        for w in ((1 / 3, 1 / 3, 1 / 3), (.7, .15, .15), (.15, .7, .15), (.15, .15, .7)):
            by.append(s)
            for k in (0, 1):
                q = np.array([u[:2] for u in me.get('uv%d' % k) or me['uv0']], float)
                at[k].append(sum(q[T[:, j]] * w[j] for j in range(3)))
    if not by:
        return [None] * 4
    at = {k: np.concatenate(v) for k, v in at.items()}
    by = np.concatenate(by)

    def read(t, rd, wrap):
        k, (a, b, c, d) = rd
        h, w = t['height'], t['width']
        ix = []
        for q, n, e in ((at[k][:, 0] * a + c, w, wrap[0]), (at[k][:, 1] * b + d, h, wrap[1])):
            q = np.clip(q, 0, 1 - 1e-6) if e == 1 else 1 - np.abs(q % 2 - 1) if e == 2 else q % 1
            ix.append(np.minimum((q * n).astype(int), n - 1))
        return np.frombuffer(bytes(t['rgba']), np.uint8).reshape(h, w, 4)[ix[1], ix[0]] / 255.0
    a, k = read(alb, reads['base'], wraps.get('BaseColorMap') or (0, 0))[:, :3], read(msk, reads['mask'], wraps.get('LayerMaskMap') or (0, 0))
    a = np.where(a <= .04045, a / 12.92, ((a + .055) / 1.055) ** 2.4)
    out = []
    for i in range(4):
        q = k[:, i].copy()
        for j in range(i + 1, 4):
            q *= 1 - k[:, j]
        on = q > .5
        w = by[on]
        if w.sum() < .002 * by.sum():
            out.append(None)
            continue
        mid = []
        for c in range(3):
            o = np.argsort(a[on, c])
            mid.append(float(a[on, c][o][np.searchsorted(np.cumsum(w[o]), w.sum() / 2)]))
        out.append(tuple(mid))
    return out


def _alike(t, c):
    """(a picture has a layer's hue, the picture is grey)"""
    return max(abs(x / max(max(t), 1e-6) - y / max(max(c[:3]), 1e-6)) for x, y in zip(t, c)) < .25, min(t) > .7 * max(t)


def _true_colours(m, colours, alb, msk, meshes, decode):
    """a layer's colour is the colour the game shows: the menu icons have it to the digit (Ogerpon's greens, Munkidori's blue,
    Arceus's gold), however dark a grey picture lies under it. The picture gives its detail, not its level: multiplied, greys
    darkened it and a picture in the layer's own colour doubled it (Bellibolt's belly). A white layer, or one over a picture of
    another colour (the red in Hisuian Zoroark's mane), leaves the picture as it is. A FresnelBlend shows its picture and turns
    to its second colour towards the rim: multiplied, the magenta chains of the Loyal Three and Quaxwell's head were all but
    black"""
    V, maps = m['vec4'], m['maps']
    w = rim_share(m['floats']) if shader(m) == 'FresnelBlend' else 0.0
    seen = [None] * 4
    if alb and not _covers(m) and (m.get('_model'), m['name']) not in UNDER:      # (without a picture a FresnelBlend still turns to its second colour: Mega Golurk's flames)
        seen = _shown(alb, msk, meshes, _reads(m), m.get('_wraps') or {})
        o = m.get('_twin_map') if m.get('_rare') else None
        o = decode(o) if o and o != maps.get('BaseColorMap') else None
        if o:
            # (a shiny is measured by the normal one's picture: where its own is darker, or lilac, it is meant so, Hisuian Zoroark's
            # legs, Jumpluff's wool; not where it has its layer's own colour again, nor where the normal one's layer is white and
            # leaves its picture alone: shiny Carkol's blue under a grey layer)
            first = _shown(o, msk, meshes, _reads(m), m.get('_wraps') or {})
            was = [(m.get('_twin') or {}).get('BaseColorLayer%d' % (k + 1)) for k in range(4)]
            seen = [t if not f0 or not c or min(c[:3]) > .97 or not q or min(q[:3]) > .97 or (t and _alike(t, c)[0] and not _alike(t, c)[1]) else f0
                    for t, f0, c, q in zip(seen, first, colours, was)]
    same = [c[:3] for c in colours[:4] if c]                         # (one grey in all four layers dims the picture, it is no colour)
    dim = len(same) == 4 and all(max(abs(x - y) for x, y in zip(c, same[0])) < .01 for c in same) and max(same[0]) - min(same[0]) < .1
    for k in range(4):
        c, r, t = colours[k] and colours[k][:3], w and V.get('BaseColorLayer%d' % (k + 6)), seen[k]
        if not c:
            continue
        t = tuple(max(x, .03) for x in t) if t and min(t) <= .97 else None
        hue, grey = _alike(t, c) if t and min(c) <= .97 and not dim else (False, False)
        if not (r or hue or grey):
            continue
        t = t or (1.0, 1.0, 1.0)
        if not (hue or grey):
            c = tuple(x * y for x, y in zip(c, t))
        elif r and hue:
            c = t
        if r:
            c = tuple(x + (y - x) * w for x, y in zip(c, r[:3]))
        colours[k] = tuple(min(4.0, x / y) for x, y in zip(c, t)) + (1.0,)


def _flame(m, basec, colours, layered, msk):
    """a flame's colour is its light, as far as its strongest layer is bright: Ponyta's says 5, its icon shows 2.5, the dark blue
    of the shiny's all 5"""
    e = m['floats'].get('EmissionIntensity')
    e = 1.0 if e is None else e
    if e > 2.5:
        top = max([max(c[:3]) for k, c in enumerate(colours[:4]) if c and (not layered or max(msk['rgba'][k::4]) > 8)] or [1.0])
        e = min(e, max(2.5, 1.2 / max(top, .01)))
    e /= FLAME.get(m.get('_model'), 1.0)

    def fire(c, k):
        return tuple(x * k for x in c[:3])
    if m.get('_model') in BURN and not m.get('_rare'):
        fire = finish.burnt
    if m.get('_rare') and m.get('_model') in FLAME_RARE:
        e = m['floats']['EmissionIntensity']

        def fire(c, k):
            return tuple(min(1.0, x * k) ** 2 for x in c[:3])
    return tuple(x * e for x in basec[:3]) + (basec[3],), [fire(c, e) + (1.0,) if c else None for c in colours]


# ---- one texture ----
def bake_texture(mats, meshes, decode, target, log=None):
    """_bake, and where the picture comes out under 512 a finer one, 512 at most, if that shows. The colours' own pictures are not
    all that a material shows: its normal and shadow maps may be larger (Bidoof's fur: 256 against 512), and a mask times a scale
    and cut at 1 has edges finer than its texels, which the games work out afresh at each point of the screen (the outline of an
    iris). An eye only where it is seen large: without smaller copies of a picture for the distance (mipmaps), one with two texels
    and more for a point of the screen flickers in the usual view of a battle.
    Only the model's own bake decides (it is given a log): glow and expr bake the same material in its other states, and `_fine`,
    which their copies share with it, gives those the very same size"""
    m = mats[0]
    mine = [x['_fine'] for x in mats if '_fine' in x]
    if log is None or os.environ.get('SKIN_SIZE') != 'auto':
        return _bake(mats, meshes, decode, target, log)
    for h in mine:
        h.clear()
    t = _bake(mats, meshes, decode, target, log)
    own = OWN_SIZE.get('own')
    while 16 <= max(t['width'], t['height']) < 512:
        if is_eye(m) and not 0 < _texels(meshes, m.get('_space') or (0, (1, 1, 0, 0)), t['width'], t['height']) * (m.get('_high') or 0) / 1440.0 < EYE_SEEN:
            break
        FORCE.append(2 * max(t['width'], t['height']))
        try:
            u = _bake(mats, meshes, decode, target, log)
        finally:
            FORCE.pop()
        if _gain(t, u) < .004:
            break
        t = u
        for h in mine:
            h.update(own=own, size=max(t['width'], t['height']))
    return t


def _bake(mats, meshes, decode, target, log=None):
    import skinbake as SB
    m = mats[0]
    s, p, maps, V, f = shader(m), params(m), m['maps'], m['vec4'], m['floats']
    key = (m.get('_model'), m['name'])
    raw = decode

    def decode(name):
        t = raw(name)
        return finish.to_curve(name, t) if t and PLAIN.get(name) and name in (maps.get('BaseColorMap'), maps.get('BaseColorMap1'), maps.get('EmissionColorMap')) else t
    alb = decode(maps.get('BaseColorMap')) if p.get('EnableBaseColorMap', 'True') == 'True' else None
    msk = decode(maps.get('LayerMaskMap'))
    nrm = decode(maps.get('NormalMap'))
    ao = decode(maps.get('AOMap') or maps.get('OcclusionMap'))
    if ao and max(ao['rgba'][0::4]) < 8:
        ao = None                                                    # (an all-black map is a placeholder, not occlusion)
    emt = decode(maps.get('EmissionColorMap')) if p.get('EnableEmissionColorMap') == 'True' else None
    eye = is_eye(m)
    ik = s in ('IkCharacter', 'IkCharacterTransparent')
    layered = bool(msk) and (eye or int(p.get('NumMaterialLayer', '1') or 1) > 1 or s == 'IkCharacter')
    toon = ik and not eye
    gem = s == 'FresnelEffect'
    alb2 = decode(maps.get('BaseColorMap1')) if gem else None
    # the colour under the layers (a shader that reads its picture and does not say it multiplies keeps a grey default)
    basec = tuple(V.get('BaseColor') or (1.0, 1.0, 1.0, 1.0))
    if not (gem or p.get('BaseColorMultiply') == 'True' or p.get('EnableBaseColorMap') == 'False'):
        basec = (1.0, 1.0, 1.0, basec[3])
    inner = (0.0, 0.0, 0.0, 0.0)
    if gem:
        c = V.get('BaseColorLayer1') or (0, 0, 0)
        al = f.get('FresnelAlphaMin')
        al = 1.0 if al is None else al
        e1 = f.get('EmissionIntensityLayer1')
        e1 = 1.0 if e1 is None else e1
        k = ICON.get(key, 1.0)
        basec = tuple(x * k for x in basec[:3]) + (basec[3],)
        inner = tuple(x * k for x in c[:3])
        w = al * e1 * (1.0 - (f.get('Metallic') or 0.0))
        if (f.get('Metallic') or 0.0) >= 0.95 and (f.get('LocalSpecularProbeIntensity') or 0.0) >= 1.5:      # (ice, all metal: shiny Spoink's black pearl is not)
            basec = tuple(x * PROBE[0] for x in basec[:3]) + (basec[3],)
            w = PROBE[1]
        inner += (w,)
    op1 = decode(maps.get('OpacityMap1')) if layered and V.get('BaseColorLayer5') and maps.get('OpacityMap1') else None
    colours = [V.get('BaseColorLayer%d' % k) for k in range(1, 6)]
    if not op1:
        colours[4] = None
    if layered and not (ik or eye or gem or s == 'Unlit' or key in LAID) and any(colours[:4]):
        _true_colours(m, colours, alb, msk, meshes, decode)
    shadows = [None] * 6
    if ik:
        shadows = [V.get('ShadowingColor')] + [V.get('ShadowingColorLayer%d' % k) for k in range(1, 6)]
        for k in range(5):
            if unused(m, k + 1):
                colours[k] = None
                shadows[1 + k] = None
    if s == 'Unlit':
        basec, colours = _flame(m, basec, colours, layered, msk)
    flags = 1024 | (16 if layered else 0)
    metal = [0.0] * 5
    if toon:
        flags |= 64
        colours = [gain(c, SB.IK_GAIN) if c else None for c in colours]
        if not _is(basec[:3], (1.0, 1.0, 1.0)):
            basec = gain(basec, SB.IK_GAIN)
        for k in range(5):
            mt = f.get('MetallicLayer%d' % (k + 1), 0.0) or 0.0
            if colours[k] and mt >= 0.5 and key not in MATT:
                metal[k] = min(1.0, mt / 0.65)
        if any(metal):
            flags |= 256
    dark = DARK.get(m.get('_game'), 1.0) if s != 'Unlit' else 1.0
    up = LIFT.get(key, 1.0)
    dark *= up[bool(m.get('_rare'))] if isinstance(up, tuple) else up
    if dark != 1.0:
        basec = tuple(x * dark for x in basec[:3]) + (basec[3],)
        colours = [tuple(x * dark for x in c[:3]) + (1.0,) if c else None for c in colours]
    white = WHITE.get(m.get('_model')) if not m.get('_rare') else None
    if white:
        def is_white(c):
            return c and max(abs(x - y) for x, y in zip(c, white[0])) < .01
        colours = [tuple(x * white[1] for x in c[:3]) + (1.0,) if c and is_white(V.get('BaseColorLayer%d' % (k + 1))) else c for k, c in enumerate(colours)]
    if s != 'Unlit' and not _flat(m):
        if not eye:
            flags |= 3 if ao else 1
        elif layered:
            flags |= 512
    # where each map lies, and the space to bake in
    reads = _reads(m)
    has = {'base': not _plain(alb), 'mask': bool(msk and layered and not _plain(msk)), 'op1': bool(op1 and not _plain(op1)), 'alb2': not _plain(alb2)}
    sp = m.get('_space')
    if sp is None:
        sp = space_of(m, reads, has, meshes)
        for x in mats:
            x['_space'] = sp
    folds = _folds(meshes, sp)
    edge = _edges(meshes, sp)
    for x in mats:
        x['_edge'] = edge
    # the glow (an eye's takes its colour's place by its share, whether the shader says so or not: Naclstack's grey base under an
    # orange light, Duskull's pink one under a red, Cottonee's cream under orange)
    iris = s in ('Eye', 'EyeClearCoat')
    lerp = p.get('EnableLerpBaseColorEmission') == 'True' or iris
    share = 1.0 if lerp else GLOW_ADD
    own = [1.0] * 6
    if iris:
        for k in range(1, 6):                                        # (a metal layer without any glow keeps its own colour: Bronzor's yellow eyes)
            if (f.get('EmissionIntensityLayer%d' % k) or 0.0) > .02:
                own[k] = 1.0 - min(1.0, f.get('MetallicLayer%d' % k) or 0.0) * (1.0 - EYE_METAL)
    elif key in STEEL:
        for k in range(1, 6):
            own[k] = max(.3, 1.0 - 1.4 * (f.get('MetallicLayer%d' % k) or 0.0))
    lift = 1.0 if s == 'Unlit' else lift_of(m, SB.IK_GAIN if eye and str(m.get('_game') or '').startswith('za') else 1.0)
    emis = [(0.0, 0.0, 0.0, 0.0)] * 6
    if s == 'FresnelBlend' and max(f.get('EmissionIntensityLayer%d' % k) or 0.0 for k in range(1, 5)) >= .5:
        lerp, share = True, .5                                       # (the same colour twice, once as light: added up, Terapagos's yellow fur turned cream)
    if m.get('_model') in ONCE and not eye:
        lerp, share = True, ONCE[m['_model']]
    if eye:
        share *= SHARE.get(key, 1.0)
    more = (LAMP if eye else LIGHT).get(m.get('_model'), 1.0)
    ec = V.get('EmissionColor', (1.0, 1.0, 1.0, 1.0))
    ei = f.get('EmissionIntensity', 0.0) or 0.0
    if ei > 0 and (emt or p.get('EnableEmissionColorMap') == 'True'):
        emis[0] = (ec[0], ec[1], ec[2], ei * share)
    if layered:
        for k in range(1, 6):
            li = f.get('EmissionIntensityLayer%d' % k, 0.0) or 0.0
            lc = V.get('EmissionColorLayer%d' % k)
            if k == 5 and (eye or not op1):                          # (an eye's fifth light is its highlight)
                continue
            if li > 0 and lc:
                emis[k] = (lc[0] * more, lc[1] * more, lc[2] * more, li * share)
    if any(e[3] for e in emis):
        flags |= 4
    # size: 1024 where the colour's source is 1024, 512 elsewhere, never upscaled; a picture placed at 2,1 covers half
    srcs = [t for t in (alb, msk, nrm, ao) if t]
    colour = []
    for t, k in ((alb, 'base'), (msk if layered else None, 'mask'), (op1, 'op1'), (alb2, 'alb2')):
        if t and has.get(k):
            w, h = _size(t)
            a, b = _rel(reads[k], sp)[:2] if reads[k][0] == sp[0] else (1.0, 1.0)
            colour.append((w * max(1.0, abs(a)), h * max(1.0, abs(b))))
    lids = eyes.lids_seen(m, meshes, decode) if eye else []
    for t, name, *_x in lids:
        if 'Color' in name and t:
            w, h = _size(t)
            colour.append((min(w, 512), min(h, 512)))
    if os.environ.get('SKIN_SIZE') == 'auto':
        src = max([max(c) for c in colour] or [max(max(_size(t)) for t in (alb, msk) if t) if alb or msk else 512])
        target = 1024 if src >= 1024 else int(min(512, src))
        if src < 64 and (nrm or ao):
            target = 256                                             # (a plain 2 x 2 colour still takes its shading)
        if key in GLEAM:
            target = 512
        fine = m.get('_fine') or {}
        OWN_SIZE['own'] = target
        target = FORCE[-1] if FORCE else fine['size'] if fine.get('own') == target else target
    work = min(SB.WORK_MAX, max([max(t['width'], t['height']) for t in srcs] + [target]))
    W = H = work
    if colour:
        w, h = max(colour, key=lambda c: c[0] * c[1])
        r = w / h
        r = 2.0 ** round(math.log2(r))
        if r > 1:
            H = max(8, int(work / r))
        elif r < 1:
            W = max(8, int(work * r))
    ow, oh = max(1, W * target // work), max(1, H * target // work)
    over = OVER.get(key)
    kind, alpha = opacity(m, own=True)
    mode = (1 if lerp else 0) | (2 if kind == 'pre' else 0) | (0 if kind == 'solid' else 4) | (16 if gem else 0) | 64
    if _covers(m):
        mode |= 32
    if op1 and not eye:
        mode |= 128                                                  # (a layer with a picture of its own lies over the colour: Cutiefly's white mask)
    if lift != 1.0 or min(own) < 1.0:
        flags |= 4096
    how = 3 if over else None if kind in ('solid', 'cut') else 1 if kind == 'add' else 0
    if how is not None:
        flags |= 8192
    if kind not in ('solid', 'cut'):
        basec = basec[:3] + (basec[3] * alpha,)                      # (a cut-out's number is where it is cut, not how much it covers)
    if kind == 'cut' and alb:
        alb = finish.cut(alb, alpha)
    # an eye's highlight on its clear coat, where the shader draws one
    coat, groups = None, []
    li5 = f.get('EmissionIntensityLayer5', 0.0) or 0.0
    c5 = V.get('EmissionColorLayer5')
    if eye and p.get('EnableHighlight') == 'True' and not maps.get('HighlightMaskMap') and li5 > 0 and c5 and max(c5[:3]) > 0:
        coat = decode(maps.get('NormalMap1'))
        groups = eyes.spots(meshes)
    if li5 * max((c5 or (0,))[:3]) < .05 or m.get('_model') in NOSPOT:       # (Croagunk's kin: the file's own light is all but black)
        groups = []
    if coat and groups:
        mode |= 8
    # what skin3 reads (skin3.c)
    L = SB.LIGHT
    turn = {0: 0, 1: 1, 2: 2, 3: 1}                                  # (repeat, clamp, mirror)
    wraps = m.get('_wraps') or {}

    def four(c):
        return struct.pack('<4f', *(tuple(c[:3]) + (1.0,))) if c else bytes(16)

    def two(q):
        return struct.pack('<2I', turn.get(q[0], 0), turn.get(q[1], 0))
    job = bytearray(struct.pack('<6I', 0x31424B53, ow, oh, W, H, flags))
    job += struct.pack('<3f6f', *SB.KEY, L['key_strength'], L['fill_strength'], L['ambient'], L['detail'], L['form'], L['ao'])
    job += struct.pack('<4f', *sp[1]) + struct.pack('<2I', *(2 if x == 2 else 0 for x in sp[2]))
    for c in colours[:4]:
        job += four(c)
    for e in emis[:5]:
        job += struct.pack('<4f', *e)
    if flags & 64:
        for c in shadows[:5]:
            job += four(c)
    if flags & 256:
        job += struct.pack('<4f', *metal[:4])
    job += struct.pack('<5f', *(1.0 if f.get('LayerMaskScale%d' % k) is None else float(f['LayerMaskScale%d' % k]) for k in range(1, 6)))
    order = (('base', 'BaseColorMap'), ('mask', 'LayerMaskMap'), ('normal', 'NormalMap'), ('ao', 'AOMap' if maps.get('AOMap') else 'OcclusionMap'),
             ('emt', 'EmissionColorMap'), ('op1', 'OpacityMap1'), ('coat', 'NormalMap1'), ('alb2', 'BaseColorMap1'))
    place, wrap, where = [], [], []
    for k, mn in order:
        rd = reads.get(k)
        if k == 'coat' or rd is None:
            place.append(IDENT)
            wrap.append((0, 0))
            where.append(0)
            continue
        rel = _rel(rd, sp) if rd[0] == sp[0] else None
        wm = wraps.get(mn) or (0, 0)
        if rel is not None and (_is(rel, IDENT) or (not folds and k != 'normal')):
            place.append(rel)
            wrap.append(tuple(1 if e else x for x, e in zip(sp[2], edge)) if _is(rel, IDENT) else wm)
            where.append(0)
        else:
            place.append(rd[1])
            wrap.append(wm)
            where.append(2 if rd[0] else 1)
    for q in place[:7]:
        job += struct.pack('<4f', *q)
    for q in wrap[:7]:
        job += two(q)
    job += four(colours[4]) + struct.pack('<4f', *emis[5]) + four(shadows[5]) + struct.pack('<f', metal[4])
    job += struct.pack('<I', mode) + struct.pack('<4f', *basec)
    if mode & 8:
        # (as bright as the file says: Zygarde's and Garganacl's are hardly there)
        top = max(c5[:3])
        glint = len(job) + 16
        job += struct.pack('<f', math.cos(math.radians(13.0))) + struct.pack('<4f', *(x / top for x in c5[:3]), min(1.0, li5 * top))
        job += struct.pack('<I', len(groups))
        wide = SPREAD.get(m.get('_model'), 1.0)
        for end, d, co in groups:
            job += struct.pack('<I4f', end, *d, co if wide == 1.0 else math.cos(math.acos(co) * wide))
    else:
        job += struct.pack('<f4fI', 1.0, 0, 0, 0, 0, 0)
    job += struct.pack('<I8I', sp[0], *where) + struct.pack('<4f', *place[7]) + two(wrap[7]) + struct.pack('<4f', *inner)
    if flags & 4096:
        job += struct.pack('<7f', lift, *own)
    if flags & 8192:
        job += struct.pack('<3fI', *(m.get('_behind') or BEHIND), how)
    # (left out: InsideEmissionParallaxIntensityMap, sparks deep inside the Iron Pokemon's panels; the panel itself glows evenly)
    for t in (alb, msk, nrm, ao, emt, op1, coat if mode & 8 else None, alb2):
        job += SB._tex_bytes(t)
    job += _tri_bytes(meshes, SB)
    tex, info = SB.run(bytes(job), ow, oh)
    if mode & 8 and m.get('_model') in RIMMED | ON_IRIS:             # (the same without the light: what lies under it)
        bare = bytearray(job)
        bare[glint:glint + 4] = bytes(4)
        bare = SB.run(bytes(bare), ow, oh)[0]
        if m['_model'] in ON_IRIS:
            eyes.off_ground(tex, bare)
        else:
            eyes.in_rim(tex, bare, [x / top for x in c5[:3]])
    if how == 0:
        finish.steps(tex, m.get('_model') in STEADY)
    for x in mats:
        x['_glow'] = float(info[2]) if len(info) > 2 else 0.0
    hl = decode(maps.get('HighlightMaskMap')) if eye and p.get('EnableHighlight') == 'True' else None
    if hl and min(hl['rgba'][0::4]) < 250:                           # (a mask that is white all over is a placeholder: Magearna's megas had white eyes)
        eyes.shine(tex, hl)
    if key in GLEAM and nrm:
        finish.gleam(tex, nrm, place[2], inner, GLEAM[key], meshes, sp)
    if lids:
        eyes.draw_lids(tex, m, meshes, sp, lids)
    if p.get('EnableMGUpwordNoise') == 'True':
        finish.upward(tex, m, meshes, sp)
    tex['source'] = alb['source'] if alb else (msk['source'] if msk else None)
    return tex


# ---- a model's textures ----
def _signature(m):
    eye = is_eye(m)                                                  # (a pair of eyes differs by a hair in its lids' and glance's places: one picture)
    v = tuple(sorted((k, tuple(round(x, 2) + 0.0 for x in c)) for k, c in m['vec4'].items()
                     if k.startswith(('BaseColor', 'Shadowing', 'Emission')) or (k.startswith('UVScaleOffset') and (not eye or k == 'UVScaleOffset'))))
    f = tuple(sorted((k, round(x or 0.0, 2)) for k, x in m['floats'].items() if k.startswith(('Emission', 'LayerMask', 'Metallic', 'FresnelAlpha', 'Discard'))))
    i = tuple(sorted((k, x) for k, x in (m.get('_ints') or {}).items() if k.startswith('UVIndex')))
    k = (m.get('_model'), m.get('name'))
    return (shader(m), m.get('alpha_type'), opacity(m), OVER.get(k), _covers(m), _flat(m), LIFT.get(k), ICON.get(k), k in LAID, k in MATT, SHARE.get(k),
            m.get('_behind'), tuple(sorted((k, n) for k, n in m['maps'].items())), v, f, i, m.get('_wrap'),
            tuple((n, tuple(round(x, 2) + 0.0 for x in q), round(r, 2) + 0.0) for n, q, r, _w, _c in _lid_parts(m)))


def bake_model(model, read_map, log=None):
    """as skinbake.bake_model, but materials that share a picture and differ in what they make of it get one each"""
    if not model.get('_trinity'):
        return ORIG['bake_model'](model, read_map, log)
    PLAIN.clear()
    # (the body's own shape: vines and other things put away for now would count as its height)
    drawn = [me for me in model['meshes'] if me['triangles'] and not me.get('skip')]
    ps = [p for me in [me for me in drawn if '_body_' in str(me.get('shape') or me.get('name'))] or drawn for p in me['positions']]
    if ps:                                                           # (its height when it fills a screen of 4 to 3)
        lo, hi = [min(p[i] for p in ps) for i in range(3)], [max(p[i] for p in ps) for i in range(3)]
        high = max(hi[1] - lo[1], .75 * (hi[0] - lo[0]), .75 * (hi[2] - lo[2]))
        for k in ('materials_raw', 'rare_materials_raw'):
            for x in (model.get(k) or {}).values():
                x['_high'] = high

    def read_noted(n):
        d = read_map(n)
        at = d.find(b'BRTI') if d else -1
        if at >= 0:
            PLAIN[n] = (struct.unpack_from('<I', d, at + 0x1C)[0] & 0xFF) != 6
        return d
    groups = {}
    for n in sorted(model['material_textures']):
        a, b = model['materials_raw'].get(n), model['rare_materials_raw'].get(n)
        if a is not None:
            groups.setdefault((model['material_textures'][n], _signature(a), _signature(b) if b else None), []).append(n)
    seen = {}
    for (key, _a, _b), ns in sorted(groups.items(), key=lambda g: g[1][0]):
        i = seen.get(key, 0)
        seen[key] = i + 1
        if not i:
            continue
        for tk, dk in (('material_textures', 'texture_data'), ('shiny_material_textures', 'shiny_texture_data')):
            for n in ns:
                old = model[tk].get(n)
                if old not in model[dk]:
                    continue
                new = '%s_%s' % (old, ns[0])
                if new not in model[dk]:
                    model[dk][new] = dict(model[dk][old], name=model[dk][old]['name'] + '_' + ns[0] if 'rare' not in model[dk][old]['name'] else new + '_rare')
                model[tk][n] = new
    return ORIG['bake_model'](model, read_noted, log)


# ---- a Sword model's clear parts ----
def _clear_parts(model):
    """a Sword model's see-through materials (its own flag); each gets a picture of its own where solid parts use the same
    one, whose clear texels are only a mask to them (Blacephalon's white, Anorith's shine)"""
    M, T = model['materials'], model['texture_data']
    out = {n for n, m in M.items() if m.get('_blend') and m['maps'].get('Col0Tex') in T}
    if any(c in (m['maps'].get('Col0Tex') or '') for m in M.values() for c in CLOSED):
        for n in out:
            M[n]['_blend'] = 0
        return set()
    solid = {m['maps'].get('Col0Tex') for n, m in M.items() if n not in out}
    for n in out:
        k = M[n]['maps']['Col0Tex']
        if k not in solid:
            continue
        new = k[:-5] + '_clear_rare' if k.endswith('_rare') else k + '_clear'
        T.setdefault(new, dict(T[k], name=new))
        M[n]['maps'] = dict(M[n]['maps'], Col0Tex=new)
    return out


def _sword(SB):
    """Sword: what its see-through parts leave clear stays clear; clear eyeballs show only their far inside (EYEBALLS)"""
    import sword
    load, bake_with, bake_sword = sword.load, SB._bake_with, SB.bake_sword

    def load_clear(pak, model_id, *a, **k):
        encoders.ON['newer'] = False
        model = load(pak, model_id, *a, **k)
        front, back = EYEBALLS.get(model_id, (None, None))
        for me in model['meshes'] if front else ():
            if me['material'] == front:
                me['skip'] = True
            elif me['material'] == back:
                me['triangles'] = [(a, c, b) for a, b, c in me['triangles']]
                me['normals'] = [tuple(-x for x in n) for n in me['normals']]
        return model

    def keep_alpha(mats, meshes, alb, target, log):
        t = bake_with(mats, meshes, alb, target, log)
        a = finish.alpha_at(alb, t['width'], t['height']) if mats[0]['name'] in CLEAR else None
        if a is None:
            return t
        px = bytearray(t['rgba'])
        px[3::4] = a
        return dict(t, rgba=bytes(px))

    def sword_model(model, log=None):
        CLEAR.clear()
        CLEAR.update(_clear_parts(model))
        return bake_sword(model, log)
    sword.load, SB._bake_with, SB.bake_sword = load_clear, keep_alpha, sword_model


# ---- a model as it is read ----
def _all_wraps(data, mats):
    """every map's own sampler modes (0 repeat, 1 clamp, 2 mirror), the material's whole numbers, which side of it is drawn"""
    import trinity
    for t in trinity.T.root(data).vtables(1):
        m = mats.get(t.str(0))
        if m is None:
            continue
        out = {}
        try:
            smp = t.vtables(3)
            for x in t.vtables(2):
                i = x.sc(2, 'I') if x.has(2) else 0
                if i >= len(smp):
                    continue

                def md(f):                                           # (1 repeats: ice at 4 x 4, gems over 3.8 of a picture)
                    return {6: 2, 7: 1}.get(smp[i].sc(f, 'I') if smp[i].has(f) else 0, 0)
                out[x.str(0)] = (md(9), md(10))
        except Exception:
            pass
        m['_wraps'] = out
        try:
            m['_ints'] = {q.str(0): (struct.unpack('<i', struct.pack('<I', q.sc(1, 'I')))[0] if q.has(1) else 0) for q in t.vtables(9)}
        except Exception:
            m['_ints'] = {}
        try:                                                         # (0 both sides, 1 the inside only, absent the outside)
            r = t.table(14) if t.has(14) else None
            m['_cull'] = {0: 'none', 1: 'front'}.get(r.sc(1, 'I')) if r is not None and r.has(1) else None
        except Exception:
            m['_cull'] = None


def _variant(mats, fs, folder, layout, model_id):
    """the (material, parameter)s a model's colour table sets, where this look was loaded with a colour variant"""
    out = {(n, p) for n, m in mats.items() for p, c in (m.get('_file') or {}).items() if m['vec4'].get(p) != c}
    if not out:
        return out
    try:
        import variants
        d = fs.read(folder + (layout['mdl'] if layout else '') + model_id + '.trmmt')
        for entry in ('normal', 'rare'):
            out |= {(n, p) for n, ps in variants.colour_variants(d, entry).items() for p in ps}
    except Exception:
        pass
    return out


def _spare_own():
    """a colour variant keeps its own colours in the battle motions too: the clips it shares with the first variant hold that
    one's, which glow took for a light that comes on (Ogerpon's red cloak went green) and expr for a face's"""
    for mod, what in (('glow', 'moves'), ('expr', 'study')):
        g = sys.modules.get(mod)
        f = getattr(g, what, None)
        if f is None or not hasattr(g, '_clip') or getattr(f, '_own', False):
            continue

        def own_moves(model, src, g=g, f=f):
            own = model.get('_own')
            if not own:
                return f(model, src)
            clip = g._clip

            def spared(*a):
                c = clip(*a)
                return c and ({m: {p: ch for p, ch in ps.items() if (m, p) not in own} for m, ps in c[0].items()},) + tuple(c[1:])
            g._clip = spared
            try:
                return f(model, src)
            finally:
                g._clip = clip
        own_moves._own = True
        setattr(g, what, own_moves)


def _keep_light():
    """parts draws a part that some motion hides with the plain mixing, for its alpha to hide it. One that is only light
    keeps its own (its alpha takes that away as well): its picture is black where it gives none (Regieleki's sparks)"""
    import switch2pkx as S
    shows = getattr(S, '_shows', None)
    if shows is None or getattr(shows, '_light', False):
        return

    def with_light(mat, hide):
        own = mat.fragment_blending if getattr(mat, '_light', False) else None
        out = shows(mat, hide)
        if own is not None:
            out.fragment_blending = own
        return out
    with_light._light = True
    S._shows = with_light


def _stand(model, mats, idle):
    """where each corner of a body lit from below is as it stands ready, not in its bind pose"""
    if not any(params(m).get('EnableMGUpwordNoise') == 'True' for m in mats.values()):
        return
    import ground_rig
    rig = ground_rig.Rig(model)
    P = rig.points(rig.arrays(idle, [0]), [0])[0]
    n = 0
    for me in model['meshes']:
        if me.get('skip') or not me['triangles']:
            continue
        me['_stand'] = [tuple(x) for x in P[n:n + len(me['positions'])].tolist()]
        n += len(me['positions'])


def _idle_values(model, fs, folder, layout, model_id):
    """the materials as the battle idle holds them"""
    import mattracks
    normal, rare = model['materials_raw'], model['rare_materials_raw']
    idle = (model['motions'].get('idle') or [(None, None)])[0][0]
    d = None
    for clip in idle.split('+') if idle else ():
        try:
            d = fs.read(folder + (layout['anm'] if layout else '') + '%s_%s.tracm' % (model_id, clip))
        except Exception:
            d = None
        if d:
            break
    if d:
        tr, fr, _fps = mattracks.tracks(d)
        base = copy.deepcopy(normal)
        own = [_variant(ms, fs, folder, layout, model_id) for ms in (normal, rare)]
        apply_idle(normal, tr, fr, None, own[0])
        apply_idle(rare, tr, fr, base, own[1])
        model['_own'] = own[0] | own[1]


def _parts_of_their_own(model, model_id):
    """parts taken out of a material they share with something see-through (PART)"""
    normal, rare = model['materials_raw'], model['rare_materials_raw']
    for (mid, name), word in PART.items():
        if mid != model_id or name not in normal:
            continue
        new = name + '_part'
        for me in model['meshes']:
            if me['material'] == name and word in (me.get('shape') or ''):
                me['material'] = new
        for ms in (normal, rare):
            if name in ms:
                ms[new] = dict(copy.deepcopy(ms[name]), name=new)
        for k in ('material_textures', 'shiny_material_textures'):
            if name in model.get(k, {}):
                model[k][new] = model[k][name]


def _with_values(load):
    """trinity.load, with everything said above read into the materials and the meshes made ready for it"""
    def load_values(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, *a, **k):
        encoders.ON['newer'] = True
        _keep_light()
        _spare_own()
        model = load(fs, folder, model_id, max_texture, motion_names, layout, *a, **k)
        model['_trinity'] = True
        if model['rare_materials_raw'] is model['materials_raw']:
            model['rare_materials_raw'] = copy.deepcopy(model['materials_raw'])
        normal, rare = both = model['materials_raw'], model['rare_materials_raw']
        for ms in both:
            for m in ms.values():
                m['_fine'] = {}
        _idle_values(model, fs, folder, layout, model_id)
        _turned(normal)
        _turned(rare)
        # (each game keeps its models in a folder of its own)
        game = 'arceus' if layout else 'za' if folder.startswith('ik_pokemon') else 'scarlet'
        for ms, other in ((normal, rare), (rare, normal)):
            for n, m in ms.items():
                o = other.get(n) or {}
                m['_twin'] = {k: v for k, v in o.get('vec4', {}).items() if k.startswith('BaseColorLayer')}
                m['_twin_map'] = (o.get('maps') or {}).get('BaseColorMap')
                m['_model'], m['_game'], m['_rare'] = model_id, game, ms is rare
        for ms in both:
            for (mid, name), v in SHELL.items():
                if mid == model_id and len(v) > 1 and name in ms:
                    ms[name]['_cull'] = v[1]
            for (mid, name), v in HOLD.items():
                if mid == model_id and name in ms:
                    ms[name]['floats'].update(v)
            for mid, name in list(CLIP) + [DOME]:
                if mid == model_id and name in ms:
                    ms[name]['_cull'] = None
        _raise(model, normal, fs, folder, layout)
        sheets.bring_out(model, model_id)
        if model['motions'].get('idle'):
            _stand(model, normal, model['motions']['idle'][0][1])
        for (mid, name), (other, key) in {**OVER, **GROUND}.items():
            for ms in both:
                if mid == model_id and name in ms and (key is None or other in ms):
                    ms[name]['_behind'] = other if key is None else tuple((ms[other]['vec4'].get(key) or (0, 0, 0))[:3])
        sheets.add_far(model, both, fs, folder, layout)
        model['meshes'] = [me for me in model['meshes'] if (model_id, me['material']) not in GONE]
        sheets.add_backs(model, normal)
        for me in model['meshes']:
            if (model_id, me['material']) in SAIL and me.get('normals'):
                me['normals'] = [sheets.bent(n) for n in me['normals']]
        _parts_of_their_own(model, model_id)
        for me in model['meshes']:
            if (normal.get(me['material']) or {}).get('_cull') == 'front':
                # (only its far inside is drawn, behind what it holds: Gastly's gas round its face)
                me['triangles'] = [(a, c, b) for a, b, c in me['triangles']]
                me['normals'] = [sheets.turned_round(n) if (model_id, me['material']) in ROUND else tuple(-x for x in n) for n in me['normals']]
        for me in model['meshes']:
            if STRIPS.get((model_id, me['material']), '-') in (me.get('shape') or ''):
                sheets.drop_strips(me)
            if model_id in TUCK and 'eye' in me['material'] and is_eye(normal.get(me['material']) or {}):
                sheets.tuck(me, TUCK[model_id])
        if any(mid == model_id for mid, _n in FIRST):
            model['meshes'] = sorted(model['meshes'], key=lambda me: (model_id, me['material']) not in FIRST)
        return model
    return load_values


# ---- how a baked material is drawn ----
def _drawn(run_trinity):
    """what is solid, clear or only light, and which side of it shows"""
    first, first_clear = run_trinity.materials, run_trinity.see_through

    def materials(raw, keys):
        out = first(raw, keys)
        for name, m in raw.items():
            kind = opacity(m)[0]
            key = (m.get('_model'), name)
            o = out[name]
            o['translucent'] = kind in ('straight', 'pre', 'add')
            o['kind'] = kind
            # (a flame shines by itself, as does an eye or a panel that is mostly glow)
            o['unlit'] = (shader(m) == 'Unlit' or kind == 'add' or (_flat(m) and key not in ROUND) or key in BARE or (is_eye(m) and m.get('_model') in LAMP)
                          or ((m.get('_glow') or 0.0) >= GLOWS and not (m.get('_model') in SHADED and name.startswith('body_a'))))
            if m.get('_cull') == 'none':                             # (a wing or a veil: seen from both sides)
                o['cull'] = False
            if key in FIRST:
                o['first'] = True
            if o.get('skip') and kind == 'solid' and params(m).get('EnableDisplacementMap') == 'True':
                o.pop('skip')                                        # (Torkoal's cloud, Basculegion's spirits: a body raised by its map, not a veil)
            if m.get('_space'):
                o['uv_transform'] = m['_space'][1]
                o['wrap'] = tuple(1 if e else 2 if x == 2 else 0 for x, e in zip(m['_space'][2], m.get('_edge') or (False, False)))
        return out

    def see_through(model, fs, folder, layout=None):
        for name, m in model['materials_raw'].items():
            mat = model['materials'].get(name)
            t = model['texture_data'].get(model['material_textures'].get(name)) if mat and opacity(m)[0] in ('straight', 'pre') else None
            if t and min(t['rgba'][3::4]) >= 245:
                mat['translucent'] = False
                mat['kind'] = 'solid'
        # (an aura drawn only through its displacement mask: the shared rule, on just those materials)
        some = {n: m for n, m in model['materials_raw'].items() if (model['materials'].get(n) or {}).get('skip')}
        masks = run_trinity._unlit_masks
        if some:
            run_trinity._unlit_masks = lambda *a: []
            try:
                first_clear(dict(model, materials_raw=some), fs, folder, layout)
            finally:
                run_trinity._unlit_masks = masks
        masks(model, fs, folder, layout)
    run_trinity.materials, run_trinity.see_through = materials, see_through


def _blending(S):
    """the converter's materials: light without the light, light added to what is behind it, a first part that hides nothing"""
    make = S._material

    def _material(mat, textures, images, max_size, log):
        out = make(mat, textures, images, max_size, log)
        if mat and mat.get('unlit'):
            out.lighting = S.LightingModel.UNLIT
        if mat and mat.get('first') and not out.is_translucent:
            # (solid, in the first round with the other solid parts, and no depth written: only its blending record may say so, the
            # engine stops at a solid part whose mode does)
            out.fragment_blending = S.FragmentBlending(effect=S.OutputBlendEffect.ALPHA_BLEND, source_factor=S.BlendFactor.SRC_ALPHA,
                                                       dest_factor=S.BlendFactor.INV_SRC_ALPHA, alpha_test_threshold_0=7, alpha_test_threshold_1=7, alpha_test_op=0, depth_compare=3)
            out.fragment_blending.no_depth_update = True
        if mat and mat.get('kind') == 'add' and out.is_translucent:
            out.fragment_blending = S.FragmentBlending(effect=S.OutputBlendEffect.ADDITIVE_ALPHA, source_factor=S.BlendFactor.SRC_ALPHA,
                                                       dest_factor=S.BlendFactor.ONE, alpha_test_threshold_0=4, alpha_test_threshold_1=7, alpha_test_op=0, depth_compare=3)
            out.fragment_blending.no_depth_update = True
            out.no_depth_update = True
            out._light = True
        return out
    S._material = _material


def install(exe):
    """exe: the compiled skin3"""
    import fixes4
    import run_trinity
    import skinbake as SB
    import switch2pkx as S
    import trinity
    ORIG['bake_model'] = SB.bake_model
    SB.EXE = exe
    _sword(SB)
    SB.bake_model, SB.bake_texture = bake_model, bake_texture
    SB._animated_glow = lambda read_map, model_id: set()             # (its names alone lit layers the idle holds dark)
    for k in ('pm0940_00_00', 'pm0128_13_51', 'pm0128_12_51', 'pm1131_00_00', 'pm0938_12_00'):
        fixes4.FIXES.pop(k, None)                                    # (what those corrected is read from the files here)
    read = trinity.read_materials

    def read_materials(data):
        mats = read(data)
        _all_wraps(data, mats)
        for m in mats.values():
            m['_file'] = dict(m['vec4'])                             # (what the file itself says, before a colour variant)
        return mats
    trinity.read_materials = read_materials
    trinity.load = _with_values(trinity.load)
    _drawn(run_trinity)
    # (the converter rounds every vertex's weights to tenths: a lid then stops short of the eye or stands through it. Finer on
    # the lids alone)
    limit = S.C.limit_weights

    def limit_weights(weights, bone_names, most=4, step=0.1):
        lid = any(x > 0 and 0 <= b < len(bone_names) and 'eyelid' in bone_names[b].lower() for b, x in weights)
        return limit(weights, bone_names, most, LID_STEP if lid else step)
    S.C.limit_weights = limit_weights
    encoders.install(S.C.shared.texture_encoder, S.C.textures, exe)
    _blending(S)
