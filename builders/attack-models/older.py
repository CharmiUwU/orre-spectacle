"""Seismic Toss's beam once more, in a section that has the older moves' models: its see-through materials exactly as their programs have them.

autospec.py keeps one picture of such a material and counts a second one on other coordinates with its mean. The beam fades to nothing by its second picture: without
it, it ends in a hard rim. Here the whole program, with both pictures and the vertices' colours, is worked out over the mesh's own layout into one picture; the wandering
one keeps its way. (Only for programs whose other numbers stand still.)"""
import numpy as np

import autospec
import matspec as ms
import remat
from matspec import enc, tone
from section import Sec, write_section

BEAM = 'ew069_beam'
VEILS = 'M_beam_add', 'M_beam_normal', 'M_beam_head'
SIZE = 256


def shine(look, p, uv, colours):
    """the program's colour and alpha at points with these coordinates (by set) and vertex colours, in autospec's light"""
    h, v = autospec.AT_LIGHT
    light, n = 2 * h - 1, len(colours)
    fixed = {'Normal': (0., 0., 1.), 'Np': (0., 0., 1.), 'L': (-(1 - light * light) ** .5, 0., -light), 'Eye': (0., 1000 * (1 - v * v) ** .5, 1000 * v),
             'WorldPosition': (0., 0., 0.), 'Tangent': (1., 0., 0., 1.)}
    seen, memo = {}, {}

    def leaf(x):
        name, c = p.kind(x)
        c = 'xyzw'.index(c)
        if name in uv:
            return uv[name][:, c] if c < 2 else np.zeros(n)
        if name == 'colour':
            return colours[:, c]
        if name in fixed:
            return fixed[name][c] if c < len(fixed[name]) else 1.
        return .5 if name == 'VsOutPosition' else 0.

    def picture(e):
        key = e.v[0], id(e.a[0]), id(e.a[1])
        if key not in seen:
            at = [np.broadcast_to(np.asarray(autospec.value(a, leaf, picture, memo), float), (n,)) for a in e.a[:2]]
            seen[key] = ms.sample(look.picture(e), *at, e.v[0].endswith('CLAMP'))
        return seen[key][..., 'xyzw'.index(e.v[1])]
    return np.stack([np.broadcast_to(np.asarray(autospec.value(t, leaf, picture, memo), float), (n,)) for t in p.all], -1)


def layout(points, triangles):
    """for each texel of a picture over these coordinates: its own ones, the triangle it lies in or nearest to, and the shares of that one's corners"""
    low = points.min(0)
    size = np.maximum(points.max(0) - low, 1e-4)
    texels = (np.stack(np.meshgrid(np.arange(SIZE), np.arange(SIZE)), -1).reshape(-1, 2) + .5) / SIZE * size + low
    best, which, shares = np.full(len(texels), 1e9), np.zeros(len(texels), int), np.zeros((len(texels), 3))
    for i, corners in enumerate(triangles):
        a, b, c = points[corners]
        sides = np.array([b - a, c - a]).T
        if abs(np.linalg.det(sides)) < 1e-12:
            continue
        q = (texels - a) @ np.linalg.inv(sides).T
        w = np.c_[1 - q.sum(1), q]
        inside = np.clip(w, 0, 1)
        inside /= inside.sum(1, keepdims=True)
        far = np.where(np.maximum(-w.min(1), 0) > 0, np.linalg.norm((inside @ points[corners] - texels) / size, axis=1), 0.)
        nearer = far < best
        best[nearer], which[nearer], shares[nearer] = far[nearer], i, inside[nearer]
    return low, size, texels, triangles[which], shares


def spec(look):
    """a see-through material (autospec.Material) as one picture over the coordinates that make its opacity"""
    programs = [look.program(f) for f in range(look.frames if look.moving else 1)]
    first = programs[0]
    lead, = {way for _, way, _ in first.pictures([first.a])} or {way for _, way, _ in first.pictures(first.rgb)}
    sets = dict(look.uv, uv2=look.uv['uv1'])
    starts = np.cumsum([0] + [len(me['positions']) for me in look.meshes])
    triangles = np.concatenate([np.array(me['triangles'], int) + start for me, start in zip(look.meshes, starts)])
    low, size, texels, corners, shares = layout(sets[lead], triangles)
    there = lambda values: (values[corners] * shares[:, :, None]).sum(1)
    rgba = shine(look, first, {name: texels if name == lead else there(uv) for name, uv in sets.items()}, there(look.colours))
    opacity = autospec.laid_over(rgba)[1]
    colour = np.clip(enc(tone(np.maximum(rgba[:, :3], 0))) / np.maximum(opacity, 1e-3)[:, None], 0, 1)
    rule = np.array([[1 / size[0], 0, -low[0] / size[0]], [0, 1 / size[1], -low[1] / size[1]]])
    out = dict(F=None, blend='alpha', tex=ms.dec(colour).reshape(SIZE, SIZE, 3), alpha=opacity.reshape(SIZE, SIZE), uv=rule, wrap=(0, 0), uv1=lead != 'uv0', size=SIZE,
               baked=dict(A=[], B=[], kA=0, kN=0, slope=None, size=(4, 4), step=1))
    ways = [next(way for _, name, way in p.pictures([p.a]) + p.pictures(p.rgb) if name == lead) for p in programs]
    moved = np.array([np.linalg.solve(way[:, :2], way[:, 2] - ways[0][:, 2]) for way in ways])
    if np.abs(moved).max() > 1e-4:
        out['track'] = [rule + np.c_[np.zeros((2, 2)), step / size] for step in moved]
        out['wrap'] = tuple(int(np.abs(moved[:, i]).max() > 1e-4) for i in (0, 1))
    return out


def use(data):
    """the section with it"""
    sec, model, tracks = Sec(data), ms.read(BEAM), autospec.constants([BEAM])
    looks = autospec.spec_of(BEAM, [BEAM], exact=True)
    looks.update({name: spec(autospec.Material(BEAM, model, model['materials'][name], True, tracks.get(name, {}), True)) for name in VEILS})
    for i in range(sec.nm):
        if sec.name(i).split('@')[0] == BEAM:
            sec.models[i], sec.lowpart[i], sec.gxpart[i] = remat.rebuild(BEAM, sec.models[i], sec.lowpart[i], looks, model['meshes'])
    return write_section(sec)
