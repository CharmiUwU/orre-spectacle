"""Which texels a giant's parts read, and which places of Sword's pictures lie there."""
import numpy as np

import colours
import swordfix
from giant import EDGE
from swordfix import fold, put_x, put_y


def edges(texture):
    """how a picture goes on past its edges, in Sword's numbers"""
    return EDGE[texture.wrap_s], EDGE[texture.wrap_t]


def texels(xy, w, h, wrap):
    """the number of the texel at every place"""
    x, y = fold(xy[..., 0], wrap[0]), fold(xy[..., 1], wrap[1])
    return np.minimum((y * h).astype(int), h - 1) * w + np.minimum((x * w).astype(int), w - 1)


def cover(giant, parts, w, h):
    """the texels that parts read in any motion"""
    return swordfix.cover([giant.corners(p, s) for p in parts for s in giant.shifts(p)], w, h, edges(parts[0].texture))


def cells(giant, part, w, h):
    """where a part reads its picture: {(column, row) of the picture repeated on and on: its area on each texel}. A mirrored
    picture is read backwards in odd columns"""
    texture, points, out = part.texture, giant.points[part.triangles], {}
    area = np.linalg.norm(np.cross(points[:, 1] - points[:, 0], points[:, 2] - points[:, 0]), axis=1) / 2
    for shift in giant.shifts(part):
        corners, weight = giant.corners(part, shift), 1.0 if shift == (0.0, 0.0) else .25
        for j, b in swordfix.spread(corners, w, h, 128):
            q = np.einsum('kc,tcx->tkx', b, corners[j])
            c = np.floor(q).astype(int)
            f = q - c
            for axis, wrap in ((0, texture.wrap_s), (1, texture.wrap_t)):
                if wrap == 2:
                    f[:, :, axis] = np.where(c[:, :, axis] & 1, 1 - f[:, :, axis], f[:, :, axis])
                else:
                    c[:, :, axis] = 0
                    if wrap == 0:
                        f[:, :, axis] = np.clip(q[:, :, axis], 0, 1)
            at = np.minimum((f[:, :, 1] * h).astype(int), h - 1) * w + np.minimum((f[:, :, 0] * w).astype(int), w - 1)
            x0, y0 = c[:, :, 0].min(), c[:, :, 1].min()
            key = (c[:, :, 0] - x0) * 1000 + c[:, :, 1] - y0
            share = np.repeat(area[j] / len(b) * weight, len(b)).reshape(len(j), -1)
            for k in np.unique(key):
                on = key == k
                cell = int(k // 1000 + x0), int(k % 1000 + y0)
                out[cell] = out.get(cell, 0) + np.bincount(at[on], share[on], w * h).reshape(h, w)
    return out


def same(source, n, a, b):
    """whether two boxes hold the same picture: whole steps of a material's pictures apart, or mirrored twice"""
    if a == b:
        return True
    look, t = source.info.look(n), np.array((.13, .37, .71))
    for which in 'CL' if source.info.shows(look, look['rest']) else 'C':
        place, wrap = look[which], look['w' + which.lower()]
        (xa, ya), (xb, yb) = ((fold(put_x(place, z[0] * t + z[1]), wrap[0]), fold(put_y(place, z[2] * t + z[3]), wrap[1])) for z in (a, b))
        if np.abs(xa - xb).max() > 1e-3 or np.abs(ya - yb).max() > 1e-3:
            return False
    return True


def boxes(giant, n, parts, w, h):
    """[[box, the area it is read with on each texel]]: the places of Sword's uv that parts of a material read"""
    out = []
    for part in parts:
        (a, b, c, d), _miss = giant.fit(part)
        for (kx, ky), area in cells(giant, part, w, h).items():
            back = part.texture.wrap_s == 2 and kx & 1
            box = [round(x, 4) for x in ((-a, b + a * (kx + 1)) if back else (a, b + a * kx)) + (c, d + c * ky)]
            known = next((o for o in out if same(giant.source, n, o[0], box)), None)
            if known:
                known[1] = known[1] + area
            else:
                out.append([box, area])
    return out


def shines(giant, n, given=None):
    """whether a part shows light alone, or as good as black round it: it then shines by itself. given: the answer where it is
    known"""
    if given is not None:
        return given
    source = giant.source
    if source.info.look(n)['rest'][1] <= .3:
        return False
    lit = other = area = 0.0
    for box, weight in boxes(giant, n, giant.shown(giant.made_of(n)), 256, 256):
        rgb, _opacity, light = colours.compose(source, source.plain, n, box, 256, 256)
        area += weight.sum()
        lit += weight[light > .5].sum()
        other += weight[(light <= .5) & (rgb.max(2) >= .13)].sum()
    return bool(lit / area > .25 and other / area < .06)
